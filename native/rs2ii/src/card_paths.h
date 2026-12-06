/* A card from a player that mounts it somewhere else (D329): the HiBys have it at /mnt/sd_0, the Shanling M1 Plus at
 * /mnt/mmc, and the card's one library keeps every song by its full path. A look for changes judges only what is under
 * this player's own path, so each song was added again beside the other player's entry and every list had it twice. */
#ifndef OASIS_CARD_PATHS_H
#define OASIS_CARD_PATHS_H

/* Before the library is opened: whatever `data_dir` (Oasis's folder on the card) keeps under another player's path for
 * the card is moved to `root`, this player's, and where both have a song they become one entry. A card that has been in
 * no other player is only looked at. Returns the rows changed, 0 for none, or -1 when it could not be done: then the
 * library is as it was, and the next start tries again. */
int card_paths_follow(const char *root, const char *data_dir);

#endif
