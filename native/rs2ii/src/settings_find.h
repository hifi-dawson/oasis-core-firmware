#ifndef OASIS_SETTINGS_FIND_H
#define OASIS_SETTINGS_FIND_H
#include "settings_words.h"
#include <stddef.h>
/* Settings' own search, apart from the library's (docs/superpowers/specs/2026-12-22-settings-redesign-design.md, "The
 * search"): every setting this player has, and which of them what was typed means. Plain C, as the map and the words:
 * tools/settings-map-test.c reads it for every player and language. */
/* The pages: settings_map.h's, then those that make their own rows. */
typedef enum {
    FIND_LIBRARY = SP_COUNT, FIND_ORGANIZE, FIND_DISPLAY, FIND_HOME, FIND_CONTROLS, FIND_QUICK, FIND_WIFI, FIND_BLUETOOTH, FIND_POWER,
    FIND_LANGUAGE, FIND_KEYBOARD, FIND_CLOCK, FIND_BACKUP, FIND_ABOUT, FIND_DAC, FIND_DARWIN, FIND_EQ, FIND_PEQ, FIND_MSEB, FIND_LIMIT,
    FIND_BALANCE, FIND_REPLAY_GAIN, FIND_CATEGORIES, FIND_PLAYLIST_ORDER, FIND_WIFI_SYNC, FIND_PICKS, FIND_TRANSFER, FIND_AIRPLAY,
    FIND_DLNA, FIND_USB_DAC, FIND_SCREEN_OFF, FIND_SAVER, FIND_LOGO, FIND_DOUBLE, FIND_LICENSES, FIND_STATISTICS, FIND_DUPLICATES,
    FIND_PAGES
} FindPage;
#define SET_ALSO 4
typedef struct {
    int page;                   /* the one it is on */
    int opens;                  /* the one it is, for a row that only opens a page; -1 for a setting */
    const char *caps, *section; /* the heading over it, as drawn and as its name; "" for none, or one that changes */
    const char *key, *title;
    const char *needs;          /* the row it is there with, on the same page; NULL for one always there */
    const SetWord *word;        /* its line and what its "i" says; NULL for nothing */
    const char *also[SET_ALSO]; /* other words people have for it on this player; the first NULL ends them */
} Findable;
#define FIND_MAX 224
/* Every setting there is: the first page's, then page by page. What it points at is good until the next call. */
int find_all(const SetFacts *f, Findable *out, int max);
typedef const char *(*FindWords)(const char *english); /* the language chosen: T() */
/* The places in all of what fits, the best first: 0 for nothing typed, or nothing like it. */
int find_settings(const Findable *all, int n, const char *typed, FindWords words, int *out, int max);
/* Where it is, in a few words: the page's name after that of the page it opens from, or on the first page the heading;
 * the heading too where the page has two of the name. */
void find_where(const Findable *all, int n, const Findable *f, FindWords words, char *out, size_t size);
/* Other words people have for a setting, where neither its name nor its line has them: how many on this player, as
 * some are of what only some players have (Buttons' "fn slider", the DAC page's "dre"). */
int set_also(const char *key, const SetFacts *f, const char **out, int max);
/* How a name in Chinese or Japanese sounds, in Latin letters with a space after each syllable or word: how many, as one
 * name may be in both. By the name itself, so that one translated anew has none till it is given one, which the test says. */
int set_sounds(const char *name, const char **out, int max);
#endif
