/* A time zone chosen by its place, over Sonix's clock.c, which by hand knows only a fixed offset and a switch for
 * daylight saving. Oasis keeps the place (clock.place and clock.place_name in the same settings file) and puts its rule
 * in TZ, from clock_zone.c's table, so the C library changes over by itself with no network. The zone the network found
 * goes the same way, as Oasis's table may be newer than Sonix's. Sonix writes TZ only when it is called to, so every
 * such call is followed by clock_place_keep(), or made from here. All of it on the interface's thread. */
#ifndef OASIS_CLOCK_PLACE_H
#define OASIS_CLOCK_PLACE_H
#include <stdbool.h>
void clock_place_start(void); /* after clock_init() */
bool clock_place_keep(void);  /* TZ as it should be now; true when it was not */
/* The place chosen by hand; both empty with none, or while a fixed offset is what counts. */
const char *clock_place_chosen_zone(void);
const char *clock_place_chosen_name(void);
/* At once, the moment left as it is. An empty zone goes back to a fixed offset, the one in force now. */
void clock_place_choose(const char *zone, const char *name);
/* clock_set_auto(), the place the network found kept as the chosen one when it is turned off. */
void clock_place_auto(bool on);
/* clock_set(), in the chosen place's own time of that date. */
bool clock_place_set(int year, int month, int day, int hour, int minute);
#endif
