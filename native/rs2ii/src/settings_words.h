#ifndef OASIS_SETTINGS_WORDS_H
#define OASIS_SETTINGS_WORDS_H
#include "settings_map.h"
/* What Settings says besides its names (docs/superpowers/specs/2026-12-22-settings-redesign-design.md, "The words"):
 * a short line under a name that doesn't say it all, and the rest behind its section's "i". English here; the pages say
 * it through T(). A section is named "page/Title": a page of settings_map.h by its row's key without the "p-", and the
 * pages that make their own rows by names of their own (settings_words.c). */
#define SET_ABOUT_TEXTS 4
typedef struct {
    const char *key, *name;            /* the row's, and its name as the row has it; key "" for the section itself */
    const char *text[SET_ABOUT_TEXTS]; /* paragraphs of up to 40 words, NULL after the last */
} SetAbout;
/* Everything said, a row to an entry, for the search, the tests and the two below. */
typedef struct {
    const char *section, *caps, *title, *key, *name, *line;
    const char *text[SET_ABOUT_TEXTS - 1];
} SetWord;
#define SET_WORDS 128
int set_words(const SetFacts *f, SetWord *out, int max);
/* Why the row does nothing, or can't be used, as things are; NULL when it does what it says. */
const char *set_why(const char *key, const SetFacts *f);
/* The line under the row's name: why it is off before what it does. NULL for none, and on the V1, whose rows are one
 * line, for any but why: the line is the first thing its "i" says there. */
const char *set_line(const char *key, const SetFacts *f);
/* What a section's "i" explains, only of rows that are there; 0 for a section with no "i". */
int set_about(const char *section, const SetFacts *f, SetAbout *out, int max);
#endif
