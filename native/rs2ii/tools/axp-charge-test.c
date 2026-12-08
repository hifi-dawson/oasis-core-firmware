/* The charge limit on the AXP2101 players (D341): Sonix's own axpcharge.c, as the session drives it, against a made-up
 * PMIC on a made-up I2C bus. The R1 went off when its cable came out on 2026-12-06: "Stop at 80 %" had put the charge
 * target (REG64h) at 4.20 V under a battery at 4.34 V, and the chip then opened its battery switch. The limit now never
 * puts the target below the battery: above about 4.15 V it keeps the stock target and switches charging off (REG18h
 * bit 1) instead. Built and run by tools/asan-check.sh:
 *
 *   gcc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I $SONIX tools/axp-charge-test.c \
 *       $SONIX/src/system/device/axpcharge.c -Wl,--wrap=open -Wl,--wrap=ioctl -Wl,--wrap=close -Wl,--wrap=fopen \
 *       -o axp-charge-test
 *   ./axp-charge-test /tmp/axp-charge
 *
 * The wraps answer axpcharge.c's I2C transfers from an array of registers and send its /sys/class/power_supply reads to
 * the test's directory. Each case runs in a child of its own, since axpcharge.c keeps what it found first. */
#include "src/system/device/axpcharge.h"
#include "src/system/device/sysinfo.h"
#include <assert.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define REG_POWER 0x00  /* bit 5: the cable's input good, bit 4: the battery switch on */
#define REG_STATUS 0x01 /* [2:0] 4 charge done, 5 not charging */
#define REG_CHARGE 0x18 /* bit 1: charging enabled */
#define REG_ADC 0x30    /* bit 0: the battery voltage's ADC channel */
#define REG_VBAT_H 0x34
#define REG_VBAT_L 0x35
#define REG_CURRENT 0x62
#define REG_TARGET 0x64 /* [2:0] 3 is 4.20 V, 5 is 4.40 V */
#define TARGET_CAP 3
#define TARGET_STOCK 5

static char root[200];
static uint8_t regs[256];
static const char *bus = "/dev/i2c-0";
static int bus_fd = -1;
static int vbat_mv; /* the battery as the test has it, for the check on every write */
/* Every write, in order: register and value. */
static struct {
    uint8_t reg, value;
} writes[64];
static int nwrites;

/* --- The made-up bus ------------------------------------------------------------------------------------------- */

int __real_open(const char *path, int flags, ...);
int __real_ioctl(int fd, unsigned long request, ...);
int __real_close(int fd);
FILE *__real_fopen(const char *path, const char *mode);

int __wrap_open(const char *path, int flags, ...) {
    mode_t mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = (mode_t)va_arg(ap, int);
        va_end(ap);
    }
    if (!strncmp(path, "/dev/i2c-", 9)) {
        if (strcmp(path, bus))
            return -1; /* another bus: nothing answers there */
        assert(bus_fd < 0);
        bus_fd = __real_open("/dev/null", O_RDWR);
        return bus_fd;
    }
    return __real_open(path, flags, mode);
}

int __wrap_close(int fd) {
    if (fd == bus_fd)
        bus_fd = -1;
    return __real_close(fd);
}

/* What a write may never do: put the target at the cap over a battery above it. */
static void check_write(uint8_t reg, uint8_t value) {
    if (reg == REG_TARGET && (value & 7) == TARGET_CAP && (regs[REG_TARGET] & 7) != TARGET_CAP)
        assert(vbat_mv < 4150);
    assert(nwrites < (int)(sizeof(writes) / sizeof(writes[0])));
    writes[nwrites].reg = reg;
    writes[nwrites++].value = value;
}

int __wrap_ioctl(int fd, unsigned long request, ...) {
    va_list ap;
    va_start(ap, request);
    void *arg = va_arg(ap, void *);
    va_end(ap);
    if (fd != bus_fd || fd < 0)
        return __real_ioctl(fd, request, arg);
    if (request == I2C_SLAVE_FORCE) {
        assert((long)arg == 0x34);
        return 0;
    }
    assert(request == I2C_SMBUS);
    struct i2c_smbus_ioctl_data *args = arg;
    assert(args->size == I2C_SMBUS_BYTE_DATA);
    if (args->read_write == I2C_SMBUS_READ) {
        args->data->byte = regs[args->command];
    } else {
        check_write(args->command, args->data->byte);
        regs[args->command] = args->data->byte;
    }
    return 0;
}

/* /sys/class/power_supply in the test's directory. */
FILE *__wrap_fopen(const char *path, const char *mode) {
    char at[400];
    if (!strncmp(path, "/sys/class/", 11)) {
        snprintf(at, sizeof(at), "%s%s", root, path);
        path = at;
    }
    return __real_fopen(path, mode);
}

/* --- What axpcharge.c needs of the rest of Sonix -------------------------------------------------------------------- */

static sysinfo_model_t model = {.name = "HiBy R1", .pmic_charger = true};
const sysinfo_model_t *sysinfo_model(void) { return &model; }

static long saved_current = -1;
long config_get_int(const char *section, const char *key, long fallback) {
    (void)section;
    return !strcmp(key, "axp_charge_current") && saved_current >= 0 ? saved_current : fallback;
}
bool config_get_bool(const char *section, const char *key, bool fallback) {
    (void)section, (void)key;
    return fallback;
}
void config_set_int(const char *section, const char *key, long value) {
    (void)section;
    if (!strcmp(key, "axp_charge_current"))
        saved_current = value;
}
bool config_save(void) { return true; }

/* --- The cases ------------------------------------------------------------------------------------------------ */

static void mkdirs(const char *path) {
    char dir[400];
    snprintf(dir, sizeof(dir), "%s", path);
    for (char *p = dir + 1; (p = strchr(p, '/')); p++) {
        *p = 0;
        mkdir(dir, 0755);
        *p = '/';
    }
}
/* The kernel's reading, in µV, or none when node is NULL. */
static void kernel_reads(const char *node, int mv) {
    char path[400], command[400];
    snprintf(command, sizeof(command), "rm -rf '%s/sys'", root);
    assert(!system(command));
    if (!node)
        return;
    snprintf(path, sizeof(path), "%s/sys/class/power_supply/%s/voltage_now", root, node);
    mkdirs(path);
    FILE *f = __real_fopen(path, "w");
    assert(f);
    fprintf(f, "%d\n", mv * 1000);
    fclose(f);
}
/* The battery at mv, read by the kernel's axp_battery node as on the R1. */
static void battery(int mv) {
    vbat_mv = mv;
    kernel_reads("axp_battery", mv);
}
/* The R1 as found on 2026-12-06: the driver's 4.40 V target, 500 mA (11), charging on, the cable in, the battery full
 * and the charge done. */
static void r1_full(void) {
    memset(regs, 0, sizeof(regs));
    regs[REG_POWER] = 0x28;
    regs[REG_STATUS] = 0x14;
    regs[REG_CHARGE] = 0x0a;
    regs[REG_ADC] = 0x02;
    regs[REG_CURRENT] = 0x0d;
    regs[REG_TARGET] = TARGET_STOCK;
    battery(4336);
}
static int target(void) { return regs[REG_TARGET] & 7; }
static bool charging_on(void) { return regs[REG_CHARGE] & 0x02; }
/* The other bits of REG18h, the gauge's among them, left alone. */
static void others_kept(void) { assert((regs[REG_CHARGE] & ~0x02) == 0x08); }
/* Where in this run's writes reg was last written, or -1. */
static int last_write(uint8_t reg) {
    for (int i = nwrites - 1; i >= 0; i--)
        if (writes[i].reg == reg)
            return i;
    return -1;
}

typedef void (*Case)(void);

/* The R1's case: the limit turned on over a full battery keeps the stock target and switches charging off. */
static void full_battery_held(void) {
    r1_full();
    axpcharge_set(true, false);
    assert(target() == TARGET_STOCK && !charging_on());
    others_kept();
    /* With the cable in it is held; the chip says "not charging" now. */
    regs[REG_STATUS] = 0x15;
    axpcharge_set(true, false);
    assert(axpcharge_holding());
    /* The cable out: not holding, still held off. */
    regs[REG_POWER] = 0x18;
    regs[REG_STATUS] = 0x45;
    axpcharge_set(true, false);
    assert(!axpcharge_holding() && target() == TARGET_STOCK && !charging_on());
}

/* Down from full: held to 4.150 V, capped below it, charging on only after the target is down. */
static void comes_down_then_capped(void) {
    r1_full();
    axpcharge_set(true, false);
    int down[] = {4300, 4200, 4160, 4150};
    for (size_t i = 0; i < sizeof(down) / sizeof(down[0]); i++) {
        battery(down[i]);
        axpcharge_set(true, false);
        assert(target() == TARGET_STOCK && !charging_on());
    }
    battery(4149);
    nwrites = 0;
    axpcharge_set(true, false);
    assert(target() == TARGET_CAP && charging_on());
    others_kept();
    assert(last_write(REG_TARGET) >= 0 && last_write(REG_TARGET) < last_write(REG_CHARGE));
}

/* Capped, it stays capped as the charge comes up to the cap and a little over (a reading under charge), and goes back
 * to the stock target with charging off only above 4.25 V: the stock target first, then charging off. */
static void capped_stays_then_leaves(void) {
    r1_full();
    battery(3900);
    axpcharge_set(true, false);
    assert(target() == TARGET_CAP && charging_on());
    int up[] = {4100, 4199, 4200, 4230, 4250};
    for (size_t i = 0; i < sizeof(up) / sizeof(up[0]); i++) {
        battery(up[i]);
        axpcharge_set(true, false);
        assert(target() == TARGET_CAP && charging_on());
    }
    /* Charge done at the cap: holding. */
    regs[REG_STATUS] = 0x14;
    axpcharge_set(true, false);
    assert(axpcharge_holding());
    battery(4251);
    nwrites = 0;
    axpcharge_set(true, false);
    assert(target() == TARGET_STOCK && !charging_on());
    assert(last_write(REG_TARGET) >= 0 && last_write(REG_TARGET) < last_write(REG_CHARGE));
}

/* The limit off: the stock target and charging back on, whatever the limit left, and from a run before this one too
 * (the cap in REG64h and charging off in REG18h: the stock target is then the driver's 4.40 V). */
static void off_puts_back(void) {
    r1_full();
    axpcharge_set(true, false);
    assert(!charging_on());
    axpcharge_set(false, false);
    assert(target() == TARGET_STOCK && charging_on());
    others_kept();
    assert(!axpcharge_holding());
}
static void off_after_an_earlier_run(void) {
    r1_full();
    regs[REG_TARGET] = TARGET_CAP;
    regs[REG_CHARGE] = 0x08;
    axpcharge_set(false, false);
    assert(target() == TARGET_STOCK && charging_on());
}

/* An earlier run left the cap over a full battery (the R1's state before the fix): the limit takes it back up. */
static void earlier_cap_over_full_battery(void) {
    r1_full();
    regs[REG_TARGET] = TARGET_CAP;
    axpcharge_set(true, false);
    assert(target() == TARGET_STOCK && !charging_on());
}

/* No reading at all: the stock target and charging on, never the cap. The PMIC's own ADC, switched on where it was
 * off, is read from then on. */
static void no_reading_then_adc(void) {
    r1_full();
    kernel_reads(NULL, 0);
    regs[REG_TARGET] = TARGET_CAP; /* even capped already: unknown is never left under the cap */
    axpcharge_set(true, false);
    assert(target() == TARGET_STOCK && charging_on());
    assert(regs[REG_ADC] == 0x03); /* its channel on, the TS pin's left as it was */
    vbat_mv = 4336;
    regs[REG_VBAT_H] = 4336 >> 8;
    regs[REG_VBAT_L] = 4336 & 0xff;
    axpcharge_set(true, false);
    assert(target() == TARGET_STOCK && !charging_on());
    vbat_mv = 4000;
    regs[REG_VBAT_H] = 0xc0 | (4000 >> 8); /* REG34h's top bits are another field */
    regs[REG_VBAT_L] = 4000 & 0xff;
    axpcharge_set(true, false);
    assert(target() == TARGET_CAP && charging_on());
}

/* The kernel's other node, and a reading that makes no sense taken as none. */
static void other_node_and_nonsense(void) {
    r1_full();
    vbat_mv = 4336;
    kernel_reads("battery", 4336);
    axpcharge_set(true, false);
    assert(target() == TARGET_STOCK && !charging_on());
    kernel_reads("axp_battery", 0);
    axpcharge_set(true, false);
    assert(target() == TARGET_STOCK && charging_on()); /* ADC channel off at first: no reading yet */
}

/* The 500 mA switch as before: lowered and kept in the config, put back when off; the limit's own bits untouched. */
static void current_switch(void) {
    r1_full();
    battery(3900);
    regs[REG_CURRENT] = 0x10; /* 1000 mA */
    axpcharge_set(false, true);
    assert((regs[REG_CURRENT] & 0x1f) == 11 && saved_current == 0x10);
    assert(target() == TARGET_STOCK && charging_on());
    axpcharge_set(false, false);
    assert((regs[REG_CURRENT] & 0x1f) == 0x10);
}

/* The M1 Plus's AXP2101 is on i2c-6. */
static void m1plus_bus(void) {
    model.name = "Shanling M1 Plus";
    model.pmic_bus = "/dev/i2c-6";
    bus = "/dev/i2c-6";
    r1_full();
    axpcharge_set(true, false);
    assert(target() == TARGET_STOCK && !charging_on());
    battery(4000);
    axpcharge_set(true, false);
    assert(target() == TARGET_CAP && charging_on());
}

int main(int argc, char **argv) {
    assert(argc == 2);
    snprintf(root, sizeof(root), "%s", argv[1]);
    mkdir(root, 0755);
    setvbuf(stdout, NULL, _IONBF, 0);
    static const struct {
        const char *name;
        Case run;
    } cases[] = {
        {"full battery held", full_battery_held},
        {"comes down, then capped", comes_down_then_capped},
        {"capped stays, then leaves", capped_stays_then_leaves},
        {"off puts back", off_puts_back},
        {"off after an earlier run", off_after_an_earlier_run},
        {"an earlier cap over a full battery", earlier_cap_over_full_battery},
        {"no reading, then the ADC", no_reading_then_adc},
        {"the other node, and nonsense", other_node_and_nonsense},
        {"the 500 mA switch", current_switch},
        {"the M1 Plus's bus", m1plus_bus},
    };
    int n = (int)(sizeof(cases) / sizeof(cases[0]));
    for (int i = 0; i < n; i++) {
        pid_t child = fork();
        assert(child >= 0);
        if (!child) {
            cases[i].run();
            _exit(0);
        }
        int status;
        assert(waitpid(child, &status, 0) == child);
        if (!WIFEXITED(status) || WEXITSTATUS(status)) {
            printf("axp-charge-test: %s failed\n", cases[i].name);
            return 1;
        }
    }
    printf("OASIS_AXP_CHARGE_TEST_OK %d cases\n", n);
    return 0;
}
