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
/* Reset all settings (D432): this player's own copy of what the reset takes away, so that the next start does not bring it
 * back. The folders the library reads stay, as they do on the player. */
void settings_copy_forget(const char *data_dir);
/* After settings_copy_restore(): whether this is a new setup (D431), with no settings here before it, none brought back,
 * and no library of Oasis's on the card. */
bool settings_copy_new_setup(const char *data_dir);
#endif
