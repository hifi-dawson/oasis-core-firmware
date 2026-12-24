/* The card's layout (D321): Music, Audiobooks and Podcasts at its top, what every Oasis app agrees on. Music is read
 * from the music folder unless the listener chose other folders; books from Audiobooks; podcasts from Podcasts, or
 * Podcast where the card has that. Nothing here writes to the card. */
#ifndef OASIS_CARD_LAYOUT_H
#define OASIS_CARD_LAYOUT_H

#include <stdbool.h>
#include <stddef.h>

#define CARD_LAYOUT_MUSIC "Music"
#define CARD_LAYOUT_BOOKS "Audiobooks"
#define CARD_LAYOUT_PODCASTS "Podcasts"
#define CARD_LAYOUT_PODCAST "Podcast" /* as Sonix has it, read where the card has no Podcasts */

/* The folder at the card's top named name in any case (the card is blind to case): true, with its name as the card
 * has it in out. False, with name in out, when there is none. */
bool card_layout_find(const char *card, const char *name, char *out, size_t size);
/* Whether path, from the card's root, is one of the player's own folders at its top, Oasis Backups or .oasis, or in one
 * (D460). A computer writes card.json, which names folders to read and change: one of these is as none. */
bool card_layout_kept(const char *card, const char *path);
/* The music folder's name: the top folder of card.json's musicFolder (`.oasis-sync/card.json`, where Oasis on a
 * computer set the card up), else Music, also where that is one of the player's own; as the card has it when it is
 * there. True when it is there. */
bool card_layout_music(const char *card, char *out, size_t size);
/* The podcasts' folder: Podcasts, else an existing Podcast, else Podcasts. True when it is there. */
bool card_layout_podcasts(const char *card, char *out, size_t size);
/* Which of the three a path (a full one, under card) is in: CARD_LAYOUT_IN_*. */
enum { CARD_LAYOUT_IN_NONE, CARD_LAYOUT_IN_MUSIC, CARD_LAYOUT_IN_BOOKS, CARD_LAYOUT_IN_PODCASTS };
int card_layout_in(const char *card, const char *path);

#endif
