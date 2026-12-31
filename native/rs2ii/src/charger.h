/* The charger's own figures on the players HiBy's axp2101.ko charges (D464): the RS2 II, R1, AP80 Pro Max and V1.
 *
 * The driver starts at 500 mA from the cable and 700 mA into the battery, and leaves the rest to HiBy's player app,
 * which raises both on a wall charger. Oasis stands in for that app, so it does the same, by the same two settings of
 * the driver's (power_supply/usb): charge_control_limit_max, what is taken from the cable, and
 * constant_charge_current_max, what goes into the battery, both in mA.
 *
 *   a wall charger   2000 from the cable, and the row's own current into the battery (device.h, charge_wall_ma)
 *   a computer       500 and 500, and the same until the cable has had time to show which of the two it is
 *   a warm battery   1000 and 1000 from 40 degrees where more was asked for, on the player whose HiBy app goes by the
 *                    temperature (charge_by_heat)
 *   a hot one        no charging from 50 degrees
 *
 * The steps are HiBy's, looked at every second as its app does, with no margin of Oasis's own (the user, 2026-12-23:
 * exactly as the stock firmware does). One thing is Oasis's, by the user's choice: 500 and 500 with no cable and until
 * the cable is known, where HiBy's app leaves the last cable's figures.
 *
 * "Charge at 500 mA" keeps the battery's current at 500 on any cable. "Stop at about 80%" stays Sonix's axpcharge.c's,
 * which this calls and never undoes: the driver switches charging on whenever what is taken from the cable is written,
 * so a hold found before such a write is put back after it.
 *
 * The R3 Pro II, whose charger is an MP2731, has another app's steps on another driver's file: mp2731_charge.h (D467).
 * What is on the cable is told the same way for both. */
#ifndef CHARGER_H
#define CHARGER_H
#include <stdbool.h>

/* How long a gadget must have been bound with the cable in, and no computer seen, before it is a wall charger: a
 * computer resets the bus within a second or two, and HiBy's app waits 5 s. */
#define CHARGER_SETTLE_MS 5000

/* Once, before the others. `root` is "" for the player's own /sys, a test's folder in a test. wall_ma 0 leaves the
 * driver's two settings alone, and only Sonix's limit is kept. by_level is the R3 Pro II's (device.h, charge_by_level).
 * `restore` queues a value for the guardian to write back however Oasis ends (rs2ii_lease_restore_file); NULL for
 * none. */
void charger_setup(const char *root, int wall_ma, bool by_heat, bool by_level,
                   bool (*restore)(const char *path, const char *value));
/* The two switches of the Power settings, when they change. */
void charger_switches(bool limit, bool slow);
/* Every second or so: `cable` is power on the cable, now_ms a clock that only goes forward. */
void charger_poll(bool cable, long long now_ms);
/* DAC mode is on and its switch says not to charge (D513): told before a poll. Held, a cable that is not a wall
 * charger's gives the battery nothing, by HiBy's own figures for it: 100 from the cable, which the driver takes as no
 * charging, and 0 into the battery; 10,000 uA on the R3 Pro II. */
void charger_dac_hold(bool hold);
/* A cable in and nothing going in: the heat's stop, or DAC mode's. */
bool charger_holding(void);
/* Whether the player runs on its battery, for the low battery's warning and the switch-off at empty: no cable, or a
 * cable in with nothing going in (D513). `supplied` is the battery's own word for a charger, `vbus` power on the cable. */
bool charger_on_battery(bool supplied, bool vbus);
/* After the setup: this player's charger can be held for DAC mode. */
bool charger_can_hold(void);
#endif
