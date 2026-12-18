/* clock_zone.c on its own: every zone in the table against the C library of the computer running this, from October
 * 2026 to the end of 2037. Each way:
 *   - the zone's rule set as TZ, but for the zones with a spell their rule does not say;
 *   - the tz database's own file for the zone, where this computer has the release the table is from;
 *   - what clock_zone_tz() says to set as time goes by, looked at again each day and at each change as the player does
 *     each minute, and every string of it inside what the players' older C libraries read (an hour from 0 to 24). */
#define _GNU_SOURCE
#include "clock_zone.h"
#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define FROM 1790812800LL  /* 2026-10-01 */
#define UNTIL 2145916800LL /* 2038-01-01 */
#define DAY 86400LL
static long compared;
static void put(const char *tz) {
    setenv("TZ", tz, 1);
    tzset();
}
static int libc_offset(long long when) {
    time_t t = (time_t)when;
    struct tm l;
    assert(localtime_r(&t, &l));
    compared++;
    return (int)(l.tm_gmtoff / 60);
}
static void same(const char *zone, const char *how, long long when) {
    int ours = clock_zone_offset(zone, when), theirs = libc_offset(when);
    if (ours != theirs) {
        printf("%s (%s) at %lld: %d here, %d in the C library\n", zone, how, when, ours, theirs);
        exit(1);
    }
}
/* Each hour of a changeover is from 0 to 24, or the player's C library would cut or misread it. */
static void readable(const char *zone, const char *tz) {
    for (const char *p = strchr(tz, ','); p && (p = strchr(p, '/')); p++)
        if (!isdigit((unsigned char)p[1]) || atoi(p + 1) > 24) {
            printf("%s: TZ=%s\n", zone, tz);
            exit(1);
        }
    assert(strlen(tz) < CLOCK_ZONE_TZ - 1);
}
/* TZ as it is set already: every six hours, then each side of every change. */
static void against(const char *zone, const char *how) {
    for (long long s = FROM; s < UNTIL; s += 6 * 3600)
        same(zone, how, s);
    long long t = FROM, next;
    int by;
    while (clock_zone_next(zone, t, &next, &by) && next < UNTIL) {
        for (long long s = next - 2 * 3600; s <= next + 2 * 3600; s += 900)
            same(zone, how, s);
        same(zone, how, next - 1);
        t = next;
    }
}
static char tzdata_here[16];
static void look_for_tzdata(void) {
    FILE *f = fopen("/usr/share/zoneinfo/tzdata.zi", "r");
    if (f && fscanf(f, "# version %15s", tzdata_here) != 1)
        tzdata_here[0] = 0;
    if (f)
        fclose(f);
}
static long long at_utc(const char *text) { /* "2026-12-18 14:05" */
    struct tm t = {0};
    assert(strptime(text, "%Y-%m-%d %H:%M", &t));
    return timegm(&t);
}
/* What the player sets, day by day, and about each change the string there is just before it, as when it comes. */
static int as_set(const char *zone) {
    char tz[CLOCK_ZONE_TZ], had[CLOCK_ZONE_TZ] = "";
    for (long long t = FROM; t < UNTIL; t += DAY) {
        assert(clock_zone_tz(zone, t, tz, sizeof(tz)));
        if (strcmp(tz, had)) {
            readable(zone, tz);
            put(tz);
            snprintf(had, sizeof(had), "%s", tz);
        }
        same(zone, tz, t);
    }
    long long t = FROM, next;
    int by, n = 0;
    while (clock_zone_next(zone, t, &next, &by) && next < UNTIL) {
        assert(by && by == clock_zone_offset(zone, next) - clock_zone_offset(zone, next - 1));
        assert(clock_zone_tz(zone, next - 60, tz, sizeof(tz)));
        put(tz);
        for (long long s = next - 60; s < next; s += 20)
            same(zone, tz, s);
        assert(clock_zone_tz(zone, next, tz, sizeof(tz)));
        put(tz);
        for (long long s = next; s <= next + 7200; s += 900)
            same(zone, tz, s);
        /* The local times around it, and back: one skipped goes on by the gap, one said twice is the first. */
        int before = clock_zone_offset(zone, next - 1), after = clock_zone_offset(zone, next);
        assert(clock_zone_moment(zone, next + abs(by) * 60 + after * 60) == next + abs(by) * 60);
        if (by > 0) {
            assert(clock_zone_moment(zone, next - 60 + before * 60) == next - 60);
            assert(clock_zone_moment(zone, next + before * 60) == next);
        } else
            assert(clock_zone_moment(zone, next + after * 60) == next + by * 60);
        t = next;
        n++;
    }
    return n;
}
static void dates(void) {
    long long at, now = at_utc("2026-12-18 19:05");
    int by;
    /* New York, whose dates are the law's: the second Sunday of March and the first of November, at 2. */
    assert(clock_zone_offset("America/New_York", now) == -300 && clock_zone_standard("America/New_York", now) == -300);
    assert(clock_zone_next("America/New_York", now, &at, &by) && at == at_utc("2027-03-14 07:00") && by == 60);
    assert(clock_zone_offset("America/New_York", at) == -240 && clock_zone_standard("America/New_York", at) == -300);
    assert(clock_zone_next("America/New_York", at, &at, &by) && at == at_utc("2027-11-07 06:00") && by == -60);
    /* British Columbia stayed on summer time in 2026, and Cuba for that one winter. */
    assert(clock_zone_offset("America/Vancouver", now) == -420 && !clock_zone_next("America/Vancouver", now, &at, &by));
    assert(clock_zone_offset("America/Havana", now) == -240);
    assert(clock_zone_next("America/Havana", now, &at, &by) && at == at_utc("2027-11-07 05:00") && by == -60);
    /* Half an hour, two hours, and the south. */
    assert(clock_zone_next("Australia/Lord_Howe", now, &at, &by) && by == -30);
    assert(clock_zone_next("Antarctica/Troll", now, &at, &by) && by == 120);
    assert(clock_zone_offset("Australia/Sydney", now) == 660 && clock_zone_standard("Australia/Sydney", now) == 600);
    /* Dublin's winter is its standard time here, whichever way round the database says it. */
    assert(clock_zone_standard("Europe/Dublin", now) == 0 && clock_zone_offset("Europe/Dublin", at_utc("2027-07-01 00:00")) == 60);
}
static void places(void) {
    char city[CLOCK_PLACE_NAME], tz[CLOCK_ZONE_TZ];
    for (int i = 0; i < clock_place_count(); i++) {
        assert(clock_zone_known(clock_place_zone(i)) && isalpha((unsigned char)clock_place_name(i)[0]));
        assert(i == 0 || strcasecmp(clock_place_name(i - 1), clock_place_name(i)) < 0);
        assert(clock_place_find(clock_place_zone(i), clock_place_name(i)) == i);
    }
    clock_zone_city("America/Toronto", city, sizeof(city));
    assert(!strcmp(city, "Toronto"));
    assert(!strcmp(clock_place_name(clock_place_find("America/Toronto", "Montreal")), "Montreal"));
    assert(!strcmp(clock_place_name(clock_place_find("America/Toronto", "Gone by now")), "Toronto"));
    clock_zone_city("America/Argentina/Buenos_Aires", city, sizeof(city));
    assert(!strcmp(city, "Buenos Aires"));
    clock_zone_city("America/Made_Up", city, sizeof(city)); /* not in the table: as it is written */
    assert(!strcmp(city, "Made Up"));
    assert(!clock_zone_known("America/Made_Up") && !clock_zone_known("") && !clock_zone_known(NULL));
    assert(!clock_zone_tz("", 0, tz, sizeof(tz)) && clock_place_find("", "") == -1);
}
int main(void) {
    int by_file = 0, with_changes = 0;
    look_for_tzdata();
    bool files = !strcmp(tzdata_here, clock_zone_tzdata);
    for (int i = 0; i < clock_zone_count(); i++) {
        const char *zone = clock_zone_at(i);
        char path[128];
        assert(i == 0 || strcmp(clock_zone_at(i - 1), zone) < 0); /* as the look-up needs them */
        with_changes += as_set(zone) > 0;
        put(clock_zone_rule(zone));
        bool all = true;
        for (long long s = FROM; s < UNTIL && all; s += 6 * 3600)
            all = libc_offset(s) == clock_zone_offset(zone, s);
        if (all)
            against(zone, "its rule");
        else
            printf("%s: a spell its rule does not say\n", zone);
        snprintf(path, sizeof(path), "/usr/share/zoneinfo/%s", zone);
        if (files && !access(path, R_OK)) {
            snprintf(path, sizeof(path), ":%s", zone);
            put(path);
            against(zone, "its file");
            by_file++;
        }
    }
    dates();
    places();
    printf("OASIS_CLOCK_ZONE_TEST_OK %d zones, %d with changes ahead, %d by their files (tzdata %s%s), %d places, %ld offsets compared\n",
           clock_zone_count(), with_changes, by_file, clock_zone_tzdata, files ? "" : ", another here", clock_place_count(), compared);
    return 0;
}
