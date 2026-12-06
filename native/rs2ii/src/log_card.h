/* The log kept on the card (D115): the last session's kept beside it at each start (D299), so that a player
 * forced off by its power key still leaves what it was doing. */
#ifndef OASIS_LOG_CARD_H
#define OASIS_LOG_CARD_H

#define LOG_CARD_NAME "oasis-log.txt"
#define LOG_CARD_PREVIOUS "oasis-log-previous.txt"
#define LOG_CARD_ROTATED "/tmp/oasis-log-rotated" /* in RAM: gone at the next start of the player */

/* Once a start of the player (not again when Oasis starts again in the same one, as after the card is taken back,
 * whose log goes on in the same file): `dir`'s oasis-log.txt becomes oasis-log-previous.txt, over any older one.
 * `marker` says it was done. 1 when it moved one, 0 when there was none or it was done already, -1 when the move
 * failed. */
int log_card_rotate(const char *dir, const char *marker);

#endif
