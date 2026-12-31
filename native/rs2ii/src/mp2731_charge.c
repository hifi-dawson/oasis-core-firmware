/* What the R3 Pro II takes from the cable, as HiBy's 1.6 sets it. See mp2731_charge.h. */
#include "mp2731_charge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SUPPLY "/sys/class/power_supply/"
#define EVERY_MS 3000        /* how often 1.6 looks at the battery, the first time 3 s into a charge */
#define DRIVER_UA 2000000    /* the driver's own, and a wall charger's */
#define USB_UA 500000
#define NO_CABLE_UA 10000
#define STEP_UA 100000       /* a smaller change is not written */
#define LEAVE (-1)
#define TOP_FROM_UV 4350000
#define TOP_UNTIL_UV 4200000
#define STOP_FROM 55         /* degrees */
#define HOT_FROM 44
#define HOT_UNTIL 42
#define COLD_UNDER 10
#define MOST_UA 1650000
#define SAID_MS 60000 /* the log's lines for a battery going back and forth by its heat alone */

static char limit_path[300], status_path[300], temp_path[300], level_path[300], voltage_path[300];
static bool managed, given_back; /* the driver's figure is queued for the end */
static ChargeCable cable_was;
static bool begun, cable_due; /* the cable's own figure is still to be written */
static bool held;             /* DAC mode's hold (D513): HiBy's 10,000 for it, on a cable not a wall charger's */
static long long charging_since, looked_at, said_at;
static int written = LEAVE;              /* the last figure by the battery, LEAVE for none since the charge began */
static int level = -1, degrees;          /* the last ones read, as 1.6 has them where a read fails */
static bool have_degrees;
static bool top, high, hot;              /* HiBy's three steps with a margin of their own */
static bool refusal_said;

static bool read_line(const char *path, char *out, size_t size) {
    FILE *f = fopen(path, "r");
    out[0] = 0;
    if (!f)
        return false;
    bool ok = fgets(out, (int)size, f) != NULL;
    fclose(f);
    out[strcspn(out, "\r\n")] = 0;
    return ok;
}
static bool read_int(const char *path, int *out) {
    char text[32];
    return read_line(path, text, sizeof(text)) && sscanf(text, "%d", out) == 1;
}
/* Not written when the file holds it already. */
static bool set(int want) {
    int have = -1;
    if (read_int(limit_path, &have) && have == want)
        return true;
    FILE *f = fopen(limit_path, "w");
    bool ok = f && fprintf(f, "%d\n", want) > 0;
    if (f && fclose(f)) /* a sysfs write's answer comes at the close */
        ok = false;
    if (!ok && !refusal_said)
        printf("OASIS_CHARGER input_current_limited refused %d, holding %d\n", want, have);
    refusal_said = !ok;
    return ok;
}

static int cable_figure(ChargeCable cable) {
    switch (cable) {
    case CHARGE_NO_CABLE: return given_back ? NO_CABLE_UA : DRIVER_UA;
    case CHARGE_WALL: return DRIVER_UA;
    default: return USB_UA;
    }
}
/* As 1.6 has it: what the driver says, and at 100 % no longer. Held at the 80 % limit the chip goes on saying Charging
 * (read on the player), so the steps go on too, with nothing going in. */
static bool charging(void) {
    char status[32];
    read_int(level_path, &level);
    return read_line(status_path, status, sizeof(status)) && !strcmp(status, "Charging") && level < 100;
}
/* 1.6's figure for the battery as it is, LEAVE for leaving what is set. In single precision, as it has it. */
static int battery_figure(void) {
    int uv;
    if (read_int(temp_path, &degrees))
        have_degrees = true;
    if (level < 0 || !have_degrees)
        return LEAVE;
    if (!read_int(voltage_path, &uv) || degrees >= STOP_FROM)
        return 0;
    top = uv >= TOP_FROM_UV || (top && uv >= TOP_UNTIL_UV);
    hot = degrees >= HOT_FROM || (hot && degrees >= HOT_UNTIL);
    if (top)
        return LEAVE;
    high = level >= 80 || (high && level >= 78);
    int ua = level < 50 ? 1670000 : high ? 1000000 : 1350000;
    float part = 1.0f;
    if (degrees < COLD_UNDER)
        part = degrees < -5 ? 0.3f : 1.0f - (0.7f - (float)(degrees + 5) * 0.02f);
    else if (hot) {
        part = 1.0f - (float)((degrees < HOT_FROM ? HOT_FROM : degrees) - 43) * 0.12f;
        if (part < 0.3f)
            part = 0.3f;
        if (level >= 81)
            part *= 0.5f;
    }
    ua = (int)((float)ua * part);
    return (ua > MOST_UA ? MOST_UA : ua) * 105 / 100;
}
static void follow_battery(ChargeCable cable, long long now) {
    int want = battery_figure(), have = -1;
    if (want == LEAVE)
        return;
    if (cable == CHARGE_COMPUTER && want > USB_UA)
        want = USB_UA;
    cable_due = false;
    if (written != LEAVE && (want || !written) && abs(want - written) < STEP_UA &&
        !(read_int(limit_path, &have) && have == DRIVER_UA))
        return;
    if (!set(want))
        return;
    bool by_heat = written != LEAVE && (hot || degrees < COLD_UNDER || degrees >= STOP_FROM);
    written = want;
    if (by_heat && now - said_at < SAID_MS)
        return;
    said_at = now;
    printf("OASIS_CHARGER %s: %d mA from the cable, the battery at %d %%, %d degrees\n",
           cable == CHARGE_COMPUTER ? "a computer" : "a wall charger", want / 1000, level, degrees);
}

bool mp2731_charge_setup(const char *root, bool (*restore)(const char *path, const char *value)) {
    int found = -1;
    snprintf(limit_path, sizeof(limit_path), "%s" SUPPLY "mp2731-charger/input_current_limited", root);
    snprintf(status_path, sizeof(status_path), "%s" SUPPLY "mp2731-charger/status", root);
    snprintf(temp_path, sizeof(temp_path), "%s" SUPPLY "mp2731-charger/temp", root);
    snprintf(level_path, sizeof(level_path), "%s" SUPPLY "battery/capacity", root);
    snprintf(voltage_path, sizeof(voltage_path), "%s" SUPPLY "battery/voltage_now", root);
    managed = !access(limit_path, W_OK) && read_int(limit_path, &found);
    if (!managed)
        return false;
    given_back = restore && restore(limit_path, "2000000\n"); /* the driver's own, never what an earlier run left */
    printf("OASIS_CHARGER found %d mA from the cable, restore=%d\n", found / 1000, given_back);
    return true;
}
bool mp2731_charge_can_hold(void) { return managed && given_back; }
bool mp2731_charge_holding(void) { return held; }
void mp2731_charge_poll(ChargeCable cable, bool hold, long long now) {
    if (!managed)
        return;
    hold = hold && given_back && (cable == CHARGE_COMPUTER || cable == CHARGE_CABLE_UNKNOWN);
    if (!begun || cable != cable_was || hold != held) {
        begun = cable_due = true;
        cable_was = cable;
        held = hold;
        written = LEAVE;
        looked_at = 0;
    }
    if (cable == CHARGE_NO_CABLE || !charging()) { /* 1.6 starts all over with the next charge */
        charging_since = looked_at = 0;
        written = LEAVE;
        top = high = hot = false;
    } else if (!charging_since) {
        charging_since = now;
    }
    if (!held && (cable == CHARGE_COMPUTER || cable == CHARGE_WALL) && charging_since && now - charging_since >= EVERY_MS &&
        (!looked_at || now - looked_at >= EVERY_MS)) {
        looked_at = now;
        follow_battery(cable, now);
    }
    if (cable_due && set(held ? NO_CABLE_UA : cable_figure(cable))) {
        cable_due = false;
        printf("OASIS_CHARGER %s: %d mA from the cable\n",
               held                      ? "DAC mode, not charging"
               : cable == CHARGE_NO_CABLE ? "no cable"
               : cable == CHARGE_COMPUTER ? "a computer"
               : cable == CHARGE_WALL     ? "a wall charger"
                                          : "a cable, not yet known",
               (held ? NO_CABLE_UA : cable_figure(cable)) / 1000);
    }
}
