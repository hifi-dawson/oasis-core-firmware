/* battery_voltage.c (D365) on the host: the curve, and the level shown through readings as the M1 Plus gives them.
 * tools/asan-check.sh runs it. */
#include "battery_voltage.h"

#include <stdio.h>
#include <stdlib.h>

static int checks, failed;
#define CHECK(cond, ...)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(cond)) {                                                                                                 \
            failed++;                                                                                                  \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                                \
            printf(__VA_ARGS__);                                                                                       \
            printf("\n");                                                                                              \
        }                                                                                                              \
    } while (0)

/* Readings every 5 s from `from` for `ms`, at one voltage; the last level. */
static int hold(BatteryVoltage *b, long long *now, long long ms, int mv, bool supplied, bool full) {
    int shown = -1;
    for (long long end = *now + ms; *now < end; *now += 5000)
        shown = battery_voltage_feed(b, mv, supplied, full, *now);
    return shown;
}

int main(void) {
    /* The curve. */
    CHECK(battery_voltage_percent(4330) == 100, "4330");
    CHECK(battery_voltage_percent(4400) == 100, "above the top");
    CHECK(battery_voltage_percent(3450) == 0, "3450");
    CHECK(battery_voltage_percent(3000) == 0, "below the bottom");
    CHECK(battery_voltage_percent(4130) == 85, "a point");
    CHECK(battery_voltage_percent(4144) == 86, "between two points, rounded down: %d", battery_voltage_percent(4144));
    CHECK(battery_voltage_percent(0) == -1 && battery_voltage_percent(-5) == -1, "no reading");
    int last = -1;
    for (int mv = 3300; mv <= 4450; mv++) {
        int p = battery_voltage_percent(mv);
        CHECK(p >= last && p >= 0 && p <= 100, "not rising at %d mV (%d after %d)", mv, p, last);
        last = p;
    }
    /* The case that started it: a night from a full charge. The gauge said 100 at every one of these. */
    CHECK(battery_voltage_percent(4323) < 100 && battery_voltage_percent(4323) >= 99, "4323: %d", battery_voltage_percent(4323));
    CHECK(battery_voltage_percent(4170) < 90, "4170: %d", battery_voltage_percent(4170));

    BatteryVoltage b;
    long long now = 1000;
    battery_voltage_init(&b);
    CHECK(battery_voltage_feed(&b, -1, false, false, now) == -1, "nothing before a reading");
    CHECK(battery_voltage_feed(&b, 4144, false, false, now) == 86, "the first reading is taken as it is");
    CHECK(battery_voltage_feed(&b, 3700, false, false, now + 1000) == 86, "a second later: not read again");
    CHECK(battery_voltage_feed(&b, -1, false, false, now + 6000) == 86, "no reading keeps the level");

    /* On the battery: a steady voltage, a load that pulls it down, then the load gone. */
    battery_voltage_init(&b);
    now = 0;
    int rest = hold(&b, &now, 10 * 60000LL, 4000, false, false);
    CHECK(rest == 71, "at rest at 4000 mV: %d", rest);
    int sag = hold(&b, &now, 5 * 60000LL, 3950, false, false);
    CHECK(sag == 65, "under a load at 3950 mV, followed down: %d", sag);
    int small = hold(&b, &now, 5 * 60000LL, 3960, false, false);
    CHECK(small == sag, "a two-point lift is not taken: %d", small);
    int back = hold(&b, &now, 5 * 60000LL, 4000, false, false);
    CHECK(back == 71, "the load gone, the level back: %d", back);
    int first = battery_voltage_feed(&b, 3800, false, false, now);
    CHECK(first > 40 && first < 71, "a sudden drop is smoothed, not taken at once: %d", first);

    /* Charging: the rise taken off, never falling, 99 until the charger says full, then 100. */
    battery_voltage_init(&b);
    now = 0;
    CHECK(hold(&b, &now, 60000, 3900, false, false) == 58, "before the cable");
    int in = hold(&b, &now, 60000, 3900 + BATTERY_VOLTAGE_CHARGE_RISE_MV, true, false);
    CHECK(in == 58, "the cable's rise taken off: %d", in);
    int dip = hold(&b, &now, 60000, 3950, true, false);
    CHECK(dip == 58, "never falls while charging: %d", dip);
    int cv = hold(&b, &now, 30 * 60000LL, 4350, true, false);
    CHECK(cv == 99, "at the charger's top, not full yet: %d", cv);
    CHECK(hold(&b, &now, 60000, 4350, true, true) == 100, "full when the charger says so");
    /* Unplugged after it: the voltage settles below the charger's top, and the level follows it down. */
    int off = hold(&b, &now, 5 * 60000LL, 4300, false, false);
    CHECK(off == 98, "off the cable after a full charge: %d", off);

    /* Asleep on the cable: the level never falls across the sleep, and at the top it gains the creep it slept through. */
    battery_voltage_init(&b);
    now = 0;
    int top = hold(&b, &now, 7 * 60000LL, 4370, true, false);
    CHECK(top == 97, "seven minutes at the top: %d", top);
    now += 11 * 60000LL;
    CHECK(battery_voltage_feed(&b, 4370, true, false, now) == 99, "after 11 minutes asleep at the top: %d", b.shown);
    battery_voltage_init(&b);
    now = 0;
    int mid = hold(&b, &now, 60000, 4000, true, false);
    now += BATTERY_VOLTAGE_GAP_MS + 1;
    CHECK(battery_voltage_feed(&b, 3990, true, false, now) == mid, "woken lower on the cable, not fallen: %d (%d)", b.shown, mid);
    now += BATTERY_VOLTAGE_GAP_MS + 1;
    CHECK(battery_voltage_feed(&b, 4350, true, true, now) == 100, "woken full: %d", b.shown);
    now += BATTERY_VOLTAGE_GAP_MS + 1;
    CHECK(battery_voltage_feed(&b, 4300, false, false, now) == 98, "woken off the cable, at rest: %d", b.shown);

    /* A sleep: the first reading after a long gap is taken as it is, up or down (a cell at rest reads true). */
    battery_voltage_init(&b);
    now = 0;
    hold(&b, &now, 5 * 60000LL, 3900, false, false);
    now += BATTERY_VOLTAGE_GAP_MS + 1;
    CHECK(battery_voltage_feed(&b, 3950, false, false, now) == 65, "after a sleep, at rest: %d", b.shown);
    now += BATTERY_VOLTAGE_GAP_MS + 1;
    CHECK(battery_voltage_feed(&b, 3845, false, false, now) == 50, "after a sleep, lower: %d", b.shown);
    /* A clock that went back is taken as a gap, never as a wait. */
    CHECK(battery_voltage_feed(&b, 3910, false, false, now - 100000) == 60, "the clock back: %d", b.shown);

    printf("%s %d checks\n", failed ? "OASIS_BATTERY_VOLTAGE_TEST_FAILED" : "OASIS_BATTERY_VOLTAGE_TEST_OK", checks);
    return failed ? 1 : 0;
}
