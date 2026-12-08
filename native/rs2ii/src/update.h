#ifndef OASIS_UPDATE_H
#define OASIS_UPDATE_H
#include "update_state.h"
#include <stdbool.h>
#include <stddef.h>
/* Updating Oasis from a file on the card, with no computer and no flash (D107), signed (D315): at its top, or where a
 * computer's sync brings it (D330). */
/* What is installed, what it could go back to, and what the card has. */
void update_look(const char *card_root, OasisUpdateState *out);
/* How an update went, to tell as a session opens: "" for nothing. Known until it is up a minute. */
void update_outcome(const OasisUpdateState *state, char *out, size_t size);
/* One on the card to tell of, once for each file: "" for nothing. */
void update_news(const OasisUpdateState *state, const char *card_root, char *out, size_t size);
/* The file made whole and tried beside the one running, then swapped in one step; the
 * program stays as it was on any failure, and `why` says what to tell. */
bool update_install(const char *card_root, char *why, size_t size);
/* The one before back in place of this one. */
bool update_back(char *why, size_t size);
/* Up a minute: this version has started, so it stays. */
void update_proven(void);
/* Any update file judged as the card's are (UPDATE_READY: signed by a key this build trusts, this program, not older,
 * whole), keeping no note: a download, before it takes its name (D336). */
int update_judge_file(const char *path);
#endif
