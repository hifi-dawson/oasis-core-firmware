#include "axpcharge.h"

#include "src/system/core/config.h"
#include "src/system/device/sysinfo.h"

#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

#define MP2731_NODE "/sys/class/power_supply/mp2731-charger"

bool axpcharge_applies(void) {
	static int answer = -1;
	if (answer < 0) {
		const sysinfo_model_t *model = sysinfo_model();
		answer = model ? model->pmic_charger : access(MP2731_NODE, F_OK) != 0;
	}
	return answer != 0;
}

#ifdef HOST_BUILD

// The simulator has no PMIC: the switches are shown and saved, nothing more.
void axpcharge_set(bool limit_voltage, bool limit_current) {
	(void)limit_voltage;
	(void)limit_current;
}
void axpcharge_tick(void) {}
bool axpcharge_holding(void) { return false; }
bool axpcharge_reg_read(uint8_t reg, uint8_t *value) {
	(void)reg;
	(void)value;
	return false;
}
bool axpcharge_reg_write(uint8_t reg, uint8_t value) {
	(void)reg;
	(void)value;
	return false;
}

#else

#include "src/system/device/sysinfo.h"

#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <sys/ioctl.h>

// HiBy's PMIC bus; a model row names another (the M1 Plus's AXP2101 is on
// i2c-6, and i2c-0 there is the touch controller's bus, which a probe at 0x34
// every five seconds would only trouble).
#define AXP_BUS "/dev/i2c-0"
#define AXP_ADDR 0x34

static const char *axp_bus(void) {
	const sysinfo_model_t *model = sysinfo_model();
	return model && model->pmic_bus ? model->pmic_bus : AXP_BUS;
}

// REG00h bit 5: the cable's input is good.
#define AXP_REG_STATUS0 0x00
#define AXP_VBUS_GOOD 0x20u

// REG01h[2:0], charging status: 4 is "charge done".
#define AXP_REG_STATUS 0x01
#define AXP_STATUS_DONE 4

// REG18h bit 1: the cell is charged at all (the datasheet's "charging
// condition"). Back to 1 at every system reset.
#define AXP_REG_CHARGE_CTRL 0x18
#define AXP_CHARGE_ENABLE 0x02u

// REG30h bit 0, the battery voltage's ADC channel; its reading in mV in
// REG34h[5:0] and REG35h.
#define AXP_REG_ADC_CTRL 0x30
#define AXP_ADC_VBAT 0x01u
#define AXP_REG_VBAT_H 0x34
#define AXP_REG_VBAT_L 0x35

// REG62h[4:0], constant charge current: N*25 mA up to 8 (200 mA), then
// 200 + (N-8)*100 mA. 11 is 500 mA.
#define AXP_REG_CURRENT 0x62
#define AXP_CURRENT_MASK 0x1Fu
#define AXP_CURRENT_CAP 11u

// REG64h[2:0], charge target voltage: 1 4.00 V, 2 4.10 V, 3 4.20 V, 4 4.35 V,
// 5 4.40 V. The R1's axp2101.sh loads the driver with
// charge_voltage_limit=4400, which the driver writes here at every boot.
#define AXP_REG_VOLTAGE 0x64
#define AXP_VOLTAGE_MASK 0x07u
#define AXP_VOLTAGE_CAP 3u
#define AXP_VOLTAGE_STOCK 5u

// The target never goes below what the battery holds. With the battery above
// it, the AXP2101 stops charging ("not charging", REG01h 0x15) and leaves its
// battery switch open: on the R1, on 2026-12-06, at 4.34 V under a 4.20 V
// target, the player went off the moment the cable came out (REG21h 0x20,
// DCDC under-voltage). So the cap is set only below CAP_SET_MV; above it the
// stock target stays and charging is switched off instead (REG18h), until the
// battery has come down. A capped battery found above CAP_LEAVE_MV (charged
// past it by something else) goes back the same way.
#define CAP_SET_MV 4150
#define CAP_LEAVE_MV 4250

// The kernel's reading where there is one (HiBy's axp2101 driver), otherwise
// the PMIC's own ADC.
static const char *const VBAT_NODES[] = {
	"/sys/class/power_supply/axp_battery/voltage_now",
	"/sys/class/power_supply/battery/voltage_now",
};

// How often the tick re-asserts the switches, and retries after a failure.
#define REASSERT_MS 5000

// The charge current found before the cap first lowered it, kept in the
// config: after a restart with the cap on, the register holds the cap.
#define CURRENT_KEY "axp_charge_current"

static bool configured;
static bool want_voltage, want_current;
static bool holding;
// Charging switched off by the limit, the battery above the cap.
static bool held_off;
// What the limit last did, so the log says each change once.
enum { LIMIT_OFF, LIMIT_CAPPED, LIMIT_HELD, LIMIT_UNKNOWN };
static int limit_state = -1;
static long long next_ms;

// The voltage to go back to: the register as first found, unless it already
// held the cap, left there by an earlier run.
static uint8_t voltage_stock = AXP_VOLTAGE_STOCK;
static bool voltage_seen;

static long long now_ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

// One SMBus byte transfer. I2C_SLAVE_FORCE because the PMIC's own driver holds
// the address.
static bool xfer(uint8_t reg, uint8_t *value, bool write) {
	int fd = open(axp_bus(), O_RDWR);
	if (fd < 0) {
		return false;
	}
	bool ok = false;
	if (ioctl(fd, I2C_SLAVE_FORCE, AXP_ADDR) >= 0) {
		union i2c_smbus_data data;
		data.byte = write ? *value : 0;
		struct i2c_smbus_ioctl_data args = {
			.read_write = write ? I2C_SMBUS_WRITE : I2C_SMBUS_READ,
			.command = reg,
			.size = I2C_SMBUS_BYTE_DATA,
			.data = &data,
		};
		if (ioctl(fd, I2C_SMBUS, &args) >= 0) {
			if (!write) {
				*value = data.byte;
			}
			ok = true;
		}
	}
	close(fd);
	return ok;
}

static bool axp_read(uint8_t reg, uint8_t *value) { return xfer(reg, value, false); }
static bool axp_write(uint8_t reg, uint8_t value) { return xfer(reg, &value, true); }

// Writes `target` into the bits of `mask`, keeping the others, and reads it
// back.
static bool set_field(uint8_t reg, uint8_t mask, uint8_t target) {
	uint8_t v;
	if (!axp_read(reg, &v)) {
		return false;
	}
	if ((v & mask) == target) {
		return true;
	}
	if (!axp_write(reg, (uint8_t)((v & ~mask) | target)) || !axp_read(reg, &v)) {
		return false;
	}
	return (v & mask) == target;
}

static int current_ma(unsigned n) { return n <= 8 ? (int)n * 25 : 200 + ((int)n - 8) * 100; }

static bool plausible_mv(long mv) { return mv >= 2500 && mv <= 4600; }

// The battery's voltage in mV, or -1.
static int battery_mv(void) {
	for (size_t i = 0; i < sizeof(VBAT_NODES) / sizeof(VBAT_NODES[0]); i++) {
		FILE *f = fopen(VBAT_NODES[i], "r");
		if (!f) {
			continue;
		}
		long uv = -1;
		if (fscanf(f, "%ld", &uv) != 1) {
			uv = -1;
		}
		fclose(f);
		if (plausible_mv(uv / 1000)) {
			return (int)(uv / 1000);
		}
	}
	// Its ADC channel switched on where it was off: the reading comes at a
	// later tick.
	uint8_t adc, h, l;
	if (!axp_read(AXP_REG_ADC_CTRL, &adc)) {
		return -1;
	}
	if (!(adc & AXP_ADC_VBAT)) {
		axp_write(AXP_REG_ADC_CTRL, (uint8_t)(adc | AXP_ADC_VBAT));
		return -1;
	}
	if (!axp_read(AXP_REG_VBAT_H, &h) || !axp_read(AXP_REG_VBAT_L, &l)) {
		return -1;
	}
	int mv = ((h & 0x3F) << 8) | l;
	return plausible_mv(mv) ? mv : -1;
}

static void say_limit(int state, int mv) {
	if (state == limit_state) {
		return;
	}
	limit_state = state;
	static const char *const what[] = {
		"off: the stock target, charging on",
		"capped: target 4.20 V, charging on",
		"held: the battery is above the cap, the stock target kept and charging off",
		"unknown, the battery's voltage unread: the stock target, charging on",
	};
	if (mv >= 0) {
		printf("axpcharge: limit %s (battery %d mV)\n", what[state], mv);
	} else {
		printf("axpcharge: limit %s\n", what[state]);
	}
}

// The charge limit: capped while the battery is below the cap, held (stock
// target, charging off) while it is above, never a target below the battery.
// The target is written before charging is switched on, and the stock target
// before charging is switched off, so neither the capped battery charges
// towards the stock target nor the held one sits under the cap.
static bool apply_voltage(void) {
	uint8_t v;
	if (!axp_read(AXP_REG_VOLTAGE, &v)) {
		return false;
	}
	if (!voltage_seen) {
		voltage_seen = true;
		if ((v & AXP_VOLTAGE_MASK) != AXP_VOLTAGE_CAP) {
			voltage_stock = v & AXP_VOLTAGE_MASK;
		}
	}
	held_off = false;
	if (!want_voltage) {
		say_limit(LIMIT_OFF, -1);
		bool ok = set_field(AXP_REG_VOLTAGE, AXP_VOLTAGE_MASK, voltage_stock);
		return set_field(AXP_REG_CHARGE_CTRL, AXP_CHARGE_ENABLE, AXP_CHARGE_ENABLE) && ok;
	}

	int mv = battery_mv();
	bool capped = (v & AXP_VOLTAGE_MASK) == AXP_VOLTAGE_CAP;
	if (mv >= 0 && (capped ? mv <= CAP_LEAVE_MV : mv < CAP_SET_MV)) {
		say_limit(LIMIT_CAPPED, mv);
		bool ok = set_field(AXP_REG_VOLTAGE, AXP_VOLTAGE_MASK, AXP_VOLTAGE_CAP);
		return ok && set_field(AXP_REG_CHARGE_CTRL, AXP_CHARGE_ENABLE, AXP_CHARGE_ENABLE);
	}
	say_limit(mv < 0 ? LIMIT_UNKNOWN : LIMIT_HELD, mv);
	if (!set_field(AXP_REG_VOLTAGE, AXP_VOLTAGE_MASK, voltage_stock)) {
		return false;
	}
	held_off = mv >= 0;
	return set_field(AXP_REG_CHARGE_CTRL, AXP_CHARGE_ENABLE, held_off ? 0 : AXP_CHARGE_ENABLE);
}

// On: a current above the cap is saved, then lowered; one already at or below
// it is left. Off: only a register holding the cap is touched, and only put
// back to a saved value, so a player that never used the switch keeps its own.
static bool apply_current(void) {
	uint8_t v;
	if (!axp_read(AXP_REG_CURRENT, &v)) {
		return false;
	}
	unsigned field = v & AXP_CURRENT_MASK;
	long saved = config_get_int("power", CURRENT_KEY, -1);

	if (want_current) {
		if (field <= AXP_CURRENT_CAP) {
			return true;
		}
		if (saved != (long)field) {
			config_set_int("power", CURRENT_KEY, (long)field);
			config_save();
		}
		return set_field(AXP_REG_CURRENT, AXP_CURRENT_MASK, AXP_CURRENT_CAP);
	}

	if (field != AXP_CURRENT_CAP || saved <= (long)AXP_CURRENT_CAP || saved > (long)AXP_CURRENT_MASK) {
		return true;
	}
	return set_field(AXP_REG_CURRENT, AXP_CURRENT_MASK, (uint8_t)saved);
}

static bool apply(void) {
	bool ok = apply_voltage();
	ok = apply_current() && ok;

	uint8_t status, power;
	holding = want_voltage && axp_read(AXP_REG_STATUS, &status) &&
			  ((status & 7u) == AXP_STATUS_DONE ||
			   (held_off && axp_read(AXP_REG_STATUS0, &power) && (power & AXP_VBUS_GOOD)));
	return ok;
}

// What the PMIC holds, once, so the log says what the switches started from.
static void log_first_contact(void) {
	static bool done;
	if (done) {
		return;
	}
	done = true;
	uint8_t volt, cur, ctrl;
	if (!axp_read(AXP_REG_VOLTAGE, &volt) || !axp_read(AXP_REG_CURRENT, &cur) ||
		!axp_read(AXP_REG_CHARGE_CTRL, &ctrl)) {
		printf("axpcharge: the PMIC does not answer on %s at 0x%02x\n", axp_bus(), AXP_ADDR);
		return;
	}
	printf("axpcharge: found REG64h=0x%02x, REG62h=0x%02x (%d mA), REG18h=0x%02x\n", volt, cur,
		   current_ma(cur & AXP_CURRENT_MASK), ctrl);
}

void axpcharge_set(bool limit_voltage, bool limit_current) {
	if (!axpcharge_applies()) {
		return;
	}
	log_first_contact();
	configured = true;
	want_voltage = limit_voltage;
	want_current = limit_current;
	bool ok = apply();
	next_ms = now_ms() + REASSERT_MS;
	printf("axpcharge: charge limit %s, 500 mA limit %s%s\n", want_voltage ? "on" : "off",
		   want_current ? "on" : "off", ok ? "" : " (the PMIC did not take it, retrying)");
}

void axpcharge_tick(void) {
	if (!configured || now_ms() < next_ms) {
		return;
	}
	next_ms = now_ms() + REASSERT_MS;
	apply();
}

bool axpcharge_holding(void) { return holding; }

bool axpcharge_reg_read(uint8_t reg, uint8_t *value) { return axp_read(reg, value); }
bool axpcharge_reg_write(uint8_t reg, uint8_t value) { return axp_write(reg, value); }

#endif /* HOST_BUILD */
