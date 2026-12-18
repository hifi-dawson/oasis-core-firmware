#include "clock_place.h"
#include "clock_zone.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "src/system/core/config.h"
#include "src/system/device/clock.h"
static char chosen[CLOCK_ZONE_NAME], chosen_name[CLOCK_PLACE_NAME];
/* The zone in force: the network's while the time is set automatically, or the place chosen. Empty for a fixed offset. */
static const char *in_force(void) {
    const char *found = clock_zone_name();
    return found[0] ? found : chosen;
}
static bool put(long long when) {
    char tz[CLOCK_ZONE_TZ];
    const char *zone = in_force(), *had = getenv("TZ");
    if (!clock_zone_tz(zone, when, tz, sizeof(tz)) || (had && !strcmp(had, tz)))
        return false; /* a zone not in the table: as Sonix has it */
    setenv("TZ", tz, 1);
    tzset();
    printf("OASIS_CLOCK zone %s TZ=%s\n", zone, tz);
    return true;
}
bool clock_place_keep(void) { return put(time(NULL)); }
void clock_place_start(void) {
    snprintf(chosen, sizeof(chosen), "%s", config_get("clock", "place", ""));
    if (!clock_zone_known(chosen)) /* none, or one from a newer Oasis: Sonix's offset, kept beside it, stands */
        chosen[0] = 0;
    snprintf(chosen_name, sizeof(chosen_name), "%s", chosen[0] ? config_get("clock", "place_name", "") : "");
    if (chosen[0] && !chosen_name[0])
        clock_zone_city(chosen, chosen_name, sizeof(chosen_name));
    clock_place_keep();
}
const char *clock_place_chosen_zone(void) { return chosen; }
const char *clock_place_chosen_name(void) { return chosen_name; }
/* Sonix's offset and switch as a zone has them now: what is left when the place goes, and what an older Oasis reads. */
static void as_offset(const char *zone) {
    long long now = time(NULL);
    int offset = clock_zone_offset(zone, now);
    bool summer = offset > clock_zone_standard(zone, now);
    clock_set_dst(summer);
    clock_set_utc_offset_minutes(offset - (summer ? 60 : 0)); /* the switch is always an hour */
}
static void keep_choice(const char *zone, const char *name) {
    snprintf(chosen, sizeof(chosen), "%s", zone);
    snprintf(chosen_name, sizeof(chosen_name), "%s", name);
    config_set("clock", "place", chosen);
    config_set("clock", "place_name", chosen_name);
    config_save();
}
void clock_place_choose(const char *zone, const char *name) {
    if (zone[0] && !clock_zone_known(zone))
        return;
    clock_set_auto(false); /* already so with Wi-Fi, where a place is offered only by hand */
    const char *from = zone[0] ? zone : chosen;
    if (from[0])
        as_offset(from);
    char city[CLOCK_PLACE_NAME] = "";
    if (zone[0] && !name[0])
        clock_zone_city(zone, city, sizeof(city));
    keep_choice(zone, name[0] && zone[0] ? name : city);
    clock_place_keep();
}
void clock_place_auto(bool on) {
    char found[CLOCK_ZONE_NAME];
    snprintf(found, sizeof(found), "%s", clock_zone_name()); /* none once it is off */
    clock_set_auto(on);
    if (!on && clock_zone_known(found)) {
        char city[CLOCK_PLACE_NAME];
        clock_zone_city(found, city, sizeof(city));
        as_offset(found);
        if (strcmp(found, chosen)) /* the same zone chosen before by another of its cities: that one */
            keep_choice(found, city);
    }
    clock_place_keep();
}
bool clock_place_set(int year, int month, int day, int hour, int minute) {
    struct tm t = {.tm_year = year - 1900, .tm_mon = month - 1, .tm_mday = day, .tm_hour = hour, .tm_min = minute};
    if (in_force()[0]) /* the rule as it is on that date, which may not be this year's */
        put(clock_zone_moment(in_force(), timegm(&t)));
    bool ok = clock_set(year, month, day, hour, minute);
    clock_place_keep();
    return ok;
}
