/* The look for changes a card is owed (D325): from when the card is lent to a computer until what came back on it has
 * been read. A mark on the card, beside the library the look is for, so a player that restarts in between, or the card
 * put in another, still looks. */
#ifndef OASIS_LOOK_OWED_H
#define OASIS_LOOK_OWED_H

#include <stdbool.h>

#define LOOK_OWED_NAME "look-owed"
#define LOOK_OWED_TRIES 3 /* starts that take it up before it is left to the listener: a look that ends the player every
                             time must not do so for ever */

/* Owed from now, none of its tries used. `dir` is Oasis's folder on the card. False when it could not be written. */
bool look_owed_mark(const char *dir);
/* At a start: whether one is owed, and one of its tries used. The last try used, the mark is taken away and it is not. */
bool look_owed_take(const char *dir);
/* Read: no longer owed. */
void look_owed_done(const char *dir);

#endif
