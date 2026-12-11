/* The battery's level from its voltage (D365): see battery_voltage.h. */
#include "battery_voltage.h"

#include <math.h>

/* A 4.35 V lithium cell's level at rest against its voltage, a typical one's: the M1 Plus's cell is charged to
 * 4.35 V (the AXP2101's REG64 at 4, as Shanling sets it). Between two points the level is a straight line. 0 % is
 * 3.45 V: Oasis switches off below 3.6 V at 1 % (EMPTY_MAX_MV, session.c), and the cell is all but spent there. */
static const struct {
    int mv, percent;
} CURVE[] = {
    {4330, 100}, {4250, 95}, {4190, 90}, {4130, 85}, {4080, 80}, {4030, 75}, {3990, 70}, {3950, 65},
    {3910, 60},  {3875, 55}, {3845, 50}, {3820, 45}, {3800, 40}, {3780, 35}, {3765, 30}, {3745, 25},
    {3725, 20},  {3700, 15}, {3670, 10}, {3620, 5},  {3450, 0},
};
#define CURVE_POINTS ((int)(sizeof(CURVE) / sizeof(CURVE[0])))
/* How long the smoothing takes to come most of the way to a new voltage. */
#define SMOOTH_MS 60000.0
/* On the battery the level rises again only by this much at once, so that the end of a load does not walk it up. */
#define RISE_STEP 3

void battery_voltage_init(BatteryVoltage *b) {
    b->shown = -1;
    b->mv = 0;
    b->at_ms = -1;
    b->supplied = false;
    b->crept_ms = -1;
}

int battery_voltage_percent(int mv) {
    if (mv <= 0)
        return -1;
    if (mv >= CURVE[0].mv)
        return 100;
    if (mv <= CURVE[CURVE_POINTS - 1].mv)
        return 0;
    for (int i = 1; i < CURVE_POINTS; i++) {
        if (mv >= CURVE[i].mv) {
            int hi_mv = CURVE[i - 1].mv, lo_mv = CURVE[i].mv, hi = CURVE[i - 1].percent, lo = CURVE[i].percent;
            /* Rounded down: a level is never shown above what the voltage holds. */
            return lo + (mv - lo_mv) * (hi - lo) / (hi_mv - lo_mv);
        }
    }
    return 0;
}

int battery_voltage_feed(BatteryVoltage *b, int mv, bool supplied, bool full, long long now_ms) {
    if (mv <= 0)
        return b->shown;
    bool fresh = b->at_ms < 0 || now_ms - b->at_ms >= BATTERY_VOLTAGE_GAP_MS || now_ms < b->at_ms;
    bool plug_changed = !fresh && supplied != b->supplied;
    if (!fresh && !plug_changed && now_ms - b->at_ms < BATTERY_VOLTAGE_EVERY_MS)
        return b->shown;
    /* The cable in or out moves the voltage at once by the charge's rise: smoothing across it would drag the level
     * through values that were never true, so it starts again from the reading. */
    if (fresh || plug_changed)
        b->mv = mv;
    else
        b->mv += (mv - b->mv) * (1.0 - exp(-(double)(now_ms - b->at_ms) / SMOOTH_MS));
    /* Asleep on the cable the whole gap: the charge went on, so the level is not to fall across it, and at the
     * charger's top it gains the points its creep would have given. */
    bool slept_charging = fresh && b->shown >= 0 && b->supplied && supplied && now_ms >= b->at_ms;
    long long gap_ms = now_ms - b->at_ms;
    b->at_ms = now_ms;
    b->supplied = supplied;

    int estimate;
    if (supplied && full)
        estimate = 100;
    else if (supplied) {
        estimate = battery_voltage_percent((int)lround(b->mv) - BATTERY_VOLTAGE_CHARGE_RISE_MV);
        if (estimate > 99)
            estimate = 99;
    } else
        estimate = battery_voltage_percent((int)lround(b->mv));

    if (!supplied || full || b->mv < BATTERY_VOLTAGE_TOP_MV)
        b->crept_ms = -1;
    if (slept_charging) {
        int kept = b->shown;
        if (!full && b->mv >= BATTERY_VOLTAGE_TOP_MV) {
            kept += (int)(gap_ms / BATTERY_VOLTAGE_CREEP_MS);
            if (kept > 99)
                kept = 99;
        }
        b->shown = full || estimate > kept ? estimate : kept;
    } else if (b->shown < 0 || fresh)
        b->shown = estimate;
    else if (supplied) {
        if (estimate > b->shown || full)
            b->shown = estimate;
        else if (b->mv >= BATTERY_VOLTAGE_TOP_MV && b->shown < 99) {
            if (b->crept_ms < 0)
                b->crept_ms = now_ms;
            else if (now_ms - b->crept_ms >= BATTERY_VOLTAGE_CREEP_MS) {
                b->shown++;
                b->crept_ms = now_ms;
            }
        }
    }
    else if (estimate < b->shown || estimate >= b->shown + RISE_STEP)
        b->shown = estimate;
    return b->shown;
}
