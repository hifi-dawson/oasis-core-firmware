/* clock_place.c over Sonix's own clock.c and config.c, with a clock of the test's: this computer's time, its RTC and the
 * network are never touched (time, settimeofday, open, system and access are wrapped). Argument: a folder for the settings file. */
#define _GNU_SOURCE
#include "clock_place.h"
#include "clock_zone.h"
#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "src/system/core/config.h"
#include "src/system/device/clock.h"
static time_t pretend;
static int sets;
time_t __wrap_time(time_t *out) {
    if (out)
        *out = pretend;
    return pretend;
}
int __wrap_settimeofday(const struct timeval *tv, const struct timezone *tz) {
    (void)tz;
    pretend = tv->tv_sec;
    sets++;
    return 0;
}
int __wrap_open(const char *path, int flags, ...) {
    (void)path, (void)flags;
    errno = ENOENT; /* only clock.c opens anything this way: the RTC */
    return -1;
}
int __wrap_system(const char *command) {
    (void)command;
    abort();
}
int __wrap_access(const char *path, int mode) {
    (void)path, (void)mode;
    errno = ENOENT;
    return -1;
}
bool http_get_ex(const char *url, const char *headers, bool body, char **out, size_t *length, size_t limit, int timeout, int *status) {
    (void)url, (void)headers, (void)body, (void)out, (void)length, (void)limit, (void)timeout, (void)status;
    abort();
}
static char file[512];
static time_t utc(const char *text) {
    struct tm t = {0};
    assert(strptime(text, "%Y-%m-%d %H:%M", &t));
    return timegm(&t);
}
static void shows(const char *want) { /* the status bar's own way */
    struct tm t;
    char text[32];
    localtime_r(&pretend, &t);
    strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &t);
    if (strcmp(text, want)) {
        printf("shows %s, not %s (TZ=%s)\n", text, want, getenv("TZ"));
        exit(1);
    }
}
/* As the player starts, with the settings given or, with none, those left by the run before. */
static void start(const char *settings, const char *now) {
    if (settings) {
        FILE *f = fopen(file, "w");
        assert(f && fputs(settings, f) >= 0 && !fclose(f));
    }
    if (now)
        pretend = utc(now);
    unsetenv("TZ");
    tzset();
    config_init(file);
    clock_init();
    clock_place_start();
}
int main(int argc, char **argv) {
    assert(argc == 2);
    snprintf(file, sizeof(file), "%s/config.ini", argv[1]);
    /* An update on a player with an offset and the switch: as it was, and nothing written. */
    start("[clock]\nautomatic = 0\nutc_offset_minutes = -300\ndst = 1\nconfigured = 1\n", "2026-12-18 19:05");
    shows("2026-12-18 15:05");
    assert(!clock_place_keep() && !clock_place_chosen_zone()[0] && !strcmp(config_get("clock", "place", "none"), "none"));
    /* New York chosen: the moment as it was, its own winter time, the change by itself to the second, and back. */
    clock_place_choose("America/New_York", "Boston");
    assert(!sets && !strcmp(clock_place_chosen_name(), "Boston"));
    shows("2026-12-18 14:05");
    pretend = utc("2027-03-14 06:59");
    shows("2027-03-14 01:59");
    pretend += 60;
    shows("2027-03-14 03:00");
    assert(!clock_place_keep()); /* the C library alone did it */
    pretend = utc("2027-11-07 06:00");
    shows("2027-11-07 01:00");
    /* Off and on again in the summer, the place kept. */
    start(NULL, "2027-07-01 12:00");
    shows("2027-07-01 08:00");
    assert(!strcmp(clock_place_chosen_zone(), "America/New_York") && !strcmp(clock_place_chosen_name(), "Boston"));
    /* Set by hand to a date on the other side of a change: that date's own offset. */
    assert(clock_place_set(2027, 12, 25, 9, 30) && sets == 1 && pretend == utc("2027-12-25 14:30"));
    assert(clock_place_set(2027, 8, 1, 9, 30) && pretend == utc("2027-08-01 13:30"));
    /* Back to a fixed offset in the summer: the same time of day, as an offset and the switch. */
    clock_place_choose("", "");
    shows("2027-08-01 09:30");
    assert(clock_utc_offset_minutes() == -300 && clock_dst_enabled() && !clock_place_chosen_zone()[0] && !clock_place_chosen_name()[0]);
    start(NULL, NULL);
    shows("2027-08-01 09:30");
    /* Half an hour of daylight saving, which the switch cannot say: the clock does not jump for it. */
    pretend = utc("2027-01-10 00:00");
    clock_place_choose("Australia/Lord_Howe", "Lord Howe");
    shows("2027-01-10 11:00");
    clock_place_choose("", "");
    shows("2027-01-10 11:00");
    /* Jerusalem, whose rule says hour 26: set as days, right on the day, and again the year after, at the minute's look. */
    pretend = utc("2027-01-10 00:00");
    clock_place_choose("Asia/Jerusalem", "Tel Aviv");
    assert(!strstr(getenv("TZ"), "/26"));
    pretend = utc("2027-03-25 23:59");
    shows("2027-03-26 01:59");
    pretend += 60;
    shows("2027-03-26 03:00");
    pretend = utc("2028-01-01 00:00");
    assert(clock_place_keep() && !clock_place_keep());
    pretend = utc("2028-03-24 00:00");
    shows("2028-03-24 03:00");
    /* A date years off, whose days are not this year's. */
    assert(clock_place_set(2030, 3, 29, 12, 0) && pretend == utc("2030-03-29 09:00"));
    assert(clock_place_set(2030, 3, 28, 12, 0) && pretend == utc("2030-03-28 10:00"));
    /* Havana's winter of 2026, spent on summer time. */
    pretend = utc("2026-12-18 19:05");
    clock_place_choose("America/Havana", "");
    assert(!strcmp(clock_place_chosen_name(), "Havana"));
    shows("2026-12-18 15:05");
    pretend = utc("2027-03-14 05:00"); /* and its rule from then on */
    assert(clock_place_keep());
    shows("2027-03-14 01:00");
    /* Automatic, the network having said Vancouver: Oasis's newer rule over Sonix's. */
    start("[clock]\nautomatic = 1\nzone = America/Vancouver\nzone_rule = PST8PDT,M3.2.0,M11.1.0\nconfigured = 1\n", "2026-12-18 19:05");
    shows("2026-12-18 12:05");
    /* Turned off: the place it was in stays, with nothing moved. On again: the network's. */
    clock_place_auto(false);
    shows("2026-12-18 12:05");
    assert(!strcmp(clock_place_chosen_zone(), "America/Vancouver") && !strcmp(clock_place_chosen_name(), "Vancouver"));
    clock_place_choose("America/Vancouver", "Victoria");
    clock_place_auto(true);
    clock_place_auto(false);
    assert(!strcmp(clock_place_chosen_name(), "Victoria"));
    clock_place_choose("Europe/Berlin", "Munich");
    shows("2026-12-18 20:05");
    clock_place_auto(true);
    shows("2026-12-18 12:05");
    /* Automatic with no zone found yet, by a place chosen before. */
    start("[clock]\nautomatic = 1\nplace = Europe/Berlin\nplace_name = Munich\nutc_offset_minutes = 60\nconfigured = 1\n", "2027-07-01 12:00");
    shows("2027-07-01 14:00");
    /* A place from a newer Oasis: the offset kept beside it. And one the table does not know is not taken. */
    start("[clock]\nautomatic = 0\nplace = Mars/Olympus\nplace_name = Olympus\nutc_offset_minutes = 120\nconfigured = 1\n", "2027-07-01 12:00");
    shows("2027-07-01 14:00");
    assert(!clock_place_chosen_zone()[0] && !clock_place_chosen_name()[0]);
    clock_place_choose("Mars/Olympus", "Olympus");
    shows("2027-07-01 14:00");
    /* A zone found that the table does not know: Sonix's own rule for it. */
    start("[clock]\nautomatic = 1\nzone = Mars/Olympus\nzone_rule = MMT-3\nconfigured = 1\n", "2027-07-01 12:00");
    shows("2027-07-01 15:00");
    puts("OASIS_CLOCK_PLACE_TEST_OK");
    return 0;
}
