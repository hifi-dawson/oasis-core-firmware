/* Time zones by their names in the tz database ("America/New_York"): when each one's clocks change, worked out here so
 * that a place can be chosen with no network. The table is src/clock_zones.inc, made by tools/zones-gen.py; nothing
 * here reads or changes the process's own zone. Offsets are minutes east of UTC, moments seconds since 1970. */
#ifndef OASIS_CLOCK_ZONE_H
#define OASIS_CLOCK_ZONE_H
#include <stdbool.h>
#include <stddef.h>
#define CLOCK_ZONE_NAME 48
#define CLOCK_PLACE_NAME 48
#define CLOCK_ZONE_TZ 96
extern const char *const clock_zone_tzdata; /* the release the table is from, "2026f" */
bool clock_zone_known(const char *zone);
int clock_zone_offset(const char *zone, long long when);
int clock_zone_standard(const char *zone, long long when); /* without daylight saving */
/* The next change after `when`, within about two years: false for a zone that has none. `by`: minutes, forward or back. */
bool clock_zone_next(const char *zone, long long when, long long *at, int *by);
/* A local time, as seconds since 1970 read as if it were UTC, as a moment. One said twice is the first; one skipped
 * goes on by the gap. */
long long clock_zone_moment(const char *zone, long long local);
/* What to set TZ to for the C library to keep this zone's time around `when`; false for a zone not known. To be asked
 * again as time goes by: a rule the players' C libraries cannot read is written out for one year, and a spell no rule
 * says is a fixed offset while it lasts. */
bool clock_zone_tz(const char *zone, long long when, char *out, size_t size);
/* The places to choose from, A to Z. */
int clock_place_count(void);
const char *clock_place_name(int place);
const char *clock_place_zone(int place);
int clock_place_find(const char *zone, const char *name); /* that one, or the zone's own city; -1 for none */
void clock_zone_city(const char *zone, char *out, size_t size); /* the zone's own city, "New York" */
/* For the test: every zone in the table. */
int clock_zone_count(void);
const char *clock_zone_at(int i);
const char *clock_zone_rule(const char *zone);
#endif
