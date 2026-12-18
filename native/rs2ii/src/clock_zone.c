#include "clock_zone.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "clock_zones.inc"
#define DAY 86400LL
const char *const clock_zone_tzdata = ZONES_TZDATA;
enum { ZONE_COUNT = sizeof(ZONES) / sizeof(ZONES[0]), ONCE_COUNT = sizeof(ZONE_ONCE) / sizeof(ZONE_ONCE[0]),
       PLACE_COUNT = sizeof(PLACES) / sizeof(PLACES[0]) };
/* One change of a rule: the day, as "M3.2.0", "J60" or "59" says it, and the time of day, which may be past 24 hours or
 * before midnight. */
typedef struct {
    char kind; /* 'M', 'J' or 'n' */
    int month, week, day;
    long seconds;
} Change;
typedef struct {
    long standard, summer; /* seconds east of UTC */
    bool changes;
    Change start, end;
    int names; /* how much of the text is the names and offsets, before the days */
} Rule;
static int compare(const void *key, const void *entry) { return strcmp(key, ((const ZoneEntry *)entry)->zone); }
static int zone_find(const char *zone) {
    const ZoneEntry *found = zone && zone[0] ? bsearch(zone, ZONES, ZONE_COUNT, sizeof(ZONES[0]), compare) : NULL;
    return found ? (int)(found - ZONES) : -1;
}
static const char *skip_name(const char *p) {
    if (*p == '<') {
        while (*p && *p != '>')
            p++;
        return *p ? p + 1 : p;
    }
    while ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z'))
        p++;
    return p;
}
/* "5", "-3:30" or "+10:30:00", in seconds. */
static long read_time(const char **p) {
    long sign = 1, part[3] = {0};
    if (**p == '-' || **p == '+')
        sign = *(*p)++ == '-' ? -1 : 1;
    for (int i = 0; i < 3; i++) {
        char *end;
        part[i] = strtol(*p, &end, 10);
        *p = end;
        if (**p != ':')
            break;
        (*p)++;
    }
    return sign * (part[0] * 3600 + part[1] * 60 + part[2]);
}
static void read_change(const char **p, Change *c) {
    char *end;
    if (**p == ',')
        (*p)++;
    c->kind = **p == 'M' || **p == 'J' ? *(*p)++ : 'n';
    if (c->kind == 'M') {
        c->month = (int)strtol(*p, &end, 10);
        c->week = (int)strtol(end + 1, &end, 10);
        c->day = (int)strtol(end + 1, &end, 10);
    } else
        c->day = (int)strtol(*p, &end, 10);
    *p = end;
    c->seconds = 2 * 3600;
    if (**p == '/') {
        (*p)++;
        c->seconds = read_time(p);
    }
}
static Rule read_rule(const char *text) {
    Rule r = {0};
    const char *p = skip_name(text);
    r.standard = -read_time(&p);
    r.summer = r.standard;
    if (*p) {
        p = skip_name(p);
        r.summer = *p && *p != ',' ? -read_time(&p) : r.standard + 3600;
        r.names = (int)(p - text);
        r.changes = *p == ',';
        if (r.changes) {
            read_change(&p, &r.start);
            read_change(&p, &r.end);
        }
    }
    return r;
}
/* Days since 1970 of a date (Howard Hinnant's civil calendar). */
static long long days_of(int y, int m, int d) {
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
static long long day_of(long long seconds) { return seconds / DAY - (seconds % DAY < 0); }
static int year_of(long long seconds) {
    long long day = day_of(seconds);
    int y = (int)(1970 + day / 366); /* near it, then exactly */
    while (days_of(y + 1, 1, 1) <= day)
        y++;
    while (days_of(y, 1, 1) > day)
        y--;
    return y;
}
/* When a change falls in a year, in the local time before it. */
static long long change_in(const Change *c, int y) {
    long long first = days_of(y, 1, 1), day;
    if (c->kind == 'M') {
        first = days_of(y, c->month, 1);
        int weekday = (int)(((first + 4) % 7 + 7) % 7);
        day = first + (c->day - weekday + 7) % 7 + (c->week - 1) * 7;
        long long after = c->month == 12 ? days_of(y + 1, 1, 1) : days_of(y, c->month + 1, 1);
        while (day >= after)
            day -= 7;
    } else if (c->kind == 'J') /* never counts February 29 */
        day = first + c->day - 1 + (c->day >= 60 && days_of(y, 3, 1) - first == 60);
    else
        day = first + c->day;
    return day * DAY + c->seconds;
}
static long rule_offset(const Rule *r, long long when) {
    if (!r->changes)
        return r->standard;
    int y = year_of(when + r->standard);
    long long start = change_in(&r->start, y) - r->standard, end = change_in(&r->end, y) - r->summer;
    bool summer = start < end ? when >= start && when < end : when >= start || when < end;
    return summer ? r->summer : r->standard;
}
/* The spell a zone is in that its rule does not say, or NULL. */
static const ZoneOnce *once_at(int zone, long long when) {
    for (int i = 0; i < ONCE_COUNT; i++)
        if (ZONE_ONCE[i].zone == zone && when >= ZONE_ONCE[i].from && when < ZONE_ONCE[i].until)
            return &ZONE_ONCE[i];
    return NULL;
}
static long offset_at(int zone, const Rule *r, long long when) {
    const ZoneOnce *once = once_at(zone, when);
    return once ? once->minutes * 60L : rule_offset(r, when);
}
bool clock_zone_known(const char *zone) { return zone_find(zone) >= 0; }
int clock_zone_offset(const char *zone, long long when) {
    int z = zone_find(zone);
    if (z < 0)
        return 0;
    Rule r = read_rule(ZONE_RULES[ZONES[z].rule]);
    return (int)(offset_at(z, &r, when) / 60);
}
int clock_zone_standard(const char *zone, long long when) {
    int z = zone_find(zone);
    if (z < 0)
        return 0;
    Rule r = read_rule(ZONE_RULES[ZONES[z].rule]);
    return (int)((r.changes ? r.standard : offset_at(z, &r, when)) / 60);
}
bool clock_zone_next(const char *zone, long long when, long long *at, int *by) {
    int z = zone_find(zone);
    if (z < 0)
        return false;
    Rule r = read_rule(ZONE_RULES[ZONES[z].rule]);
    long long best = 0;
    int first = year_of(when) - 1;
    enum { YEARS = 4 };
    for (int i = 0; i < 2 * (YEARS + ONCE_COUNT); i++) {
        long long t;
        if (i < 2 * YEARS) {
            if (!r.changes)
                continue;
            t = i & 1 ? change_in(&r.end, first + i / 2) - r.summer : change_in(&r.start, first + i / 2) - r.standard;
        } else {
            const ZoneOnce *once = &ZONE_ONCE[i / 2 - YEARS];
            if (once->zone != z)
                continue;
            t = i & 1 ? once->until : once->from;
        }
        if (t > when && (!best || t < best) && offset_at(z, &r, t) != offset_at(z, &r, t - 1))
            best = t;
    }
    if (!best)
        return false;
    *at = best;
    *by = (int)((offset_at(z, &r, best) - offset_at(z, &r, best - 1)) / 60);
    return true;
}
long long clock_zone_moment(const char *zone, long long local) {
    int z = zone_find(zone);
    if (z < 0)
        return local;
    Rule r = read_rule(ZONE_RULES[ZONES[z].rule]);
    const long tries[] = {offset_at(z, &r, local - 2 * DAY), offset_at(z, &r, local), offset_at(z, &r, local + 2 * DAY)};
    for (int i = 0; i < 3; i++)
        if (offset_at(z, &r, local - tries[i]) == tries[i])
            return local - tries[i];
    return local - tries[0];
}
static int write_day(char *out, size_t size, long long local, int year) {
    long long day = day_of(local), rest = local - day * DAY;
    return snprintf(out, size, ",%d/%d:%02d:%02d", (int)(day - days_of(year, 1, 1)), (int)(rest / 3600), (int)(rest / 60 % 60),
                    (int)(rest % 60));
}
bool clock_zone_tz(const char *zone, long long when, char *out, size_t size) {
    int z = zone_find(zone);
    if (z < 0)
        return false;
    const ZoneOnce *once = once_at(z, when);
    if (once) { /* the sign turned about, as POSIX has it */
        int m = once->minutes, a = abs(m);
        snprintf(out, size, "<%c%02d%02d>%c%d:%02d", m < 0 ? '-' : '+', a / 60, a % 60, m < 0 ? '+' : '-', a / 60, a % 60);
        return true;
    }
    const char *text = ZONE_RULES[ZONES[z].rule];
    Rule r = read_rule(text);
    if (!r.changes || (r.start.seconds >= 0 && r.start.seconds <= DAY && r.end.seconds >= 0 && r.end.seconds <= DAY)) {
        snprintf(out, size, "%s", text);
        return true;
    }
    /* The C libraries of the players (glibc 2.16, 2.22, 2.28) cut the hour to 24: this year's days instead. */
    int year = year_of(when + offset_at(z, &r, when)), at = snprintf(out, size, "%.*s", r.names, text);
    at += write_day(out + at, size - (size_t)at, change_in(&r.start, year), year);
    write_day(out + at, size - (size_t)at, change_in(&r.end, year), year);
    return true;
}
int clock_place_count(void) { return PLACE_COUNT; }
const char *clock_place_name(int place) { return place >= 0 && place < PLACE_COUNT ? PLACES[place].name : ""; }
const char *clock_place_zone(int place) { return place >= 0 && place < PLACE_COUNT ? ZONES[PLACES[place].zone].zone : ""; }
int clock_place_find(const char *zone, const char *name) {
    int z = zone_find(zone), own = -1;
    for (int i = 0; z >= 0 && i < PLACE_COUNT; i++)
        if (PLACES[i].zone == z) {
            if (name && !strcmp(PLACES[i].name, name))
                return i;
            if (PLACES[i].own)
                own = i;
        }
    return own;
}
void clock_zone_city(const char *zone, char *out, size_t size) {
    int place = clock_place_find(zone, NULL);
    const char *last = strrchr(zone, '/');
    snprintf(out, size, "%s", place >= 0 ? PLACES[place].name : last ? last + 1 : zone);
    for (char *p = out; place < 0 && *p; p++)
        if (*p == '_')
            *p = ' ';
}
int clock_zone_count(void) { return ZONE_COUNT; }
const char *clock_zone_at(int i) { return ZONES[i].zone; }
const char *clock_zone_rule(const char *zone) {
    int z = zone_find(zone);
    return z < 0 ? NULL : ZONE_RULES[ZONES[z].rule];
}
