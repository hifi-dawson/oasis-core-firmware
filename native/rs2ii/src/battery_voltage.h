#ifndef OASIS_BATTERY_VOLTAGE_H
#define OASIS_BATTERY_VOLTAGE_H
/* The battery's level worked out from its voltage, on a player whose gauge cannot be believed (D365).
 *
 * The M1 Plus's AXP2101 is set to charge its cell to 4.35 V, but its own gauge treats about 4.2 V as full: after a
 * charge it says 100 % for many hours, then falls late and fast. Shanling's own player never reads that gauge; it
 * works the level out from the voltage, and so does this, on a profile that asks for it (battery_from_voltage).
 *
 * No hardware is touched here: the caller reads the voltage, whether a cable is supplying and whether the charger
 * says the charge is done, and hands them in with the time. The level shown follows the voltage smoothed over about
 * a minute; while on the battery it never rises by less than three points (a load lifting is not a charge), and
 * while charging it never falls, stopping at 99 until the charger says full. */
#include <stdbool.h>

typedef struct {
    int shown;        /* the level last given, -1 before the first reading */
    double mv;        /* the voltage smoothed */
    long long at_ms;  /* when the last reading was taken, -1 before the first */
    bool supplied;    /* the cable at the last reading */
    long long crept_ms; /* when the level last crept up at the charger's top, -1 for not yet */
} BatteryVoltage;

/* A fresh estimate: nothing read yet. */
void battery_voltage_init(BatteryVoltage *b);

/* The level of a 4.35 V cell at rest at this voltage, 0 to 100, from a fixed table between its points. -1 for none. */
int battery_voltage_percent(int mv);

/* One reading: the cell's voltage in mV (below 0 for none), whether a cable is supplying, whether the charger says
 * full, and the time in ms on a clock that keeps counting through a sleep. Returns the level to show, -1 while there
 * is none. Readings closer together than BATTERY_VOLTAGE_EVERY_MS are not taken again; the last level is returned. */
int battery_voltage_feed(BatteryVoltage *b, int mv, bool supplied, bool full, long long now_ms);

#define BATTERY_VOLTAGE_EVERY_MS 5000
/* The voltage while charging sits this far above the cell's resting voltage, at the M1 Plus's 1 A. */
#define BATTERY_VOLTAGE_CHARGE_RISE_MV 120
/* At the charger's top (constant voltage) the current tapers and the rise with it, so the voltage says nothing more:
 * from this voltage on, with the cable in, the level creeps up one point each BATTERY_VOLTAGE_CREEP_MS, to 99. */
#define BATTERY_VOLTAGE_TOP_MV 4320
#define BATTERY_VOLTAGE_CREEP_MS (3 * 60 * 1000)
/* A gap longer than this (a sleep, a long stop) starts the smoothing again from the reading. */
#define BATTERY_VOLTAGE_GAP_MS (10 * 60 * 1000)
#endif
