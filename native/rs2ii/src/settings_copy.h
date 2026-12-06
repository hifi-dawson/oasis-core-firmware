#ifndef OASIS_SETTINGS_COPY_H
#define OASIS_SETTINGS_COPY_H
#include <stdbool.h>
/* Oasis's settings on the card as well as in its own folder (D108). `data_dir` is
 * the card's .oasis. Sonix build only. */
/* The folder in `data_dir` that is this player's own copy (D172): "settings" unless told. Before anything else. */
void settings_copy_folder(const char *name);
/* At a start, before anything reads them: what is gone comes back from the card.
 * True if anything did. */
bool settings_copy_restore(const char *data_dir);
/* A start with no card, and so nothing to bring back from. If Oasis's settings are gone, it is
 * noted, so that the defaults this session makes do not go over the copy when the card comes. */
void settings_copy_no_card(void);
/* What has changed since the last time, to the card. Nothing touches the card if nothing has. */
void settings_copy_keep(const char *data_dir);
#endif
