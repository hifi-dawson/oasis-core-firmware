#ifndef OASIS_PREFS_H
#define OASIS_PREFS_H
/* Oasis's preferences as text, one "name=value" a line: layout, order,
 * Home and Music sections, and pins (by a key that outlives the run). */
#include <stdbool.h>
#include <stddef.h>
#include "model.h"
#define PREFS_MAX 8192
/* The model's preferences as text; the length, or -1 when they do not fit. */
int prefs_write(const Model *m, char *out, size_t size);
/* Alone (D72) the pins, which name what is on the card, are kept on it: read
 * with no card every one is gone, and the next save would lose them. */
extern bool prefs_pins_apart;
int prefs_write_pins(const Model *m, char *out, size_t size);
/* Applies what `text` holds to `m`; values it does not know or cannot use are
 * skipped, so a file from an older or newer Oasis still loads. */
void prefs_read(Model *m, const char *text);
bool prefs_load(Model *m, const char *path);
/* Atomically: a temporary file, synced, renamed over the old one. */
bool prefs_save(const char *text, const char *path);
#endif
