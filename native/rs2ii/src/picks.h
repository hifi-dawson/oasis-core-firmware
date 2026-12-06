/* Music picked on the player (D327): the files on the card, as sync-spec/README.md has them ("<player ID>-picks.json").
 *
 *   <card>/.oasis-sync/card.json            what is chosen (choices), whether this player may pick (options.playerPicks),
 *                                           and the picks files taken in (picksTaken): read only
 *   <card>/.oasis-sync/sync.json            the library it is synced from, and the tracks on it: read only, and
 *                                           sync-previous.json in its place where it is missing or doesn't read
 *   <card>/.oasis/sync/<player ID>-picks.json  written here: the changes picked, not the whole list
 *
 * The computer's sync takes the changes into choices; the player deletes its file once picksTaken has its written.
 * The files are read a piece at a time and what is kept of them is small (a track is 16 bytes), as sync.json is several
 * megabytes on a full card. Nothing here knows of the network. Not for more than one thread at a time. */
#ifndef OASIS_PICKS_H
#define OASIS_PICKS_H
#include <stdbool.h>
#include <stddef.h>

enum { PICK_ARTISTS, PICK_ALBUMS, PICK_GENRES, PICK_PLAYLISTS, PICK_TRACKS, PICK_LISTS };
#define PICKS_MOST 10000        /* IDs in a file (README.md, "Not trusted") */
#define PICKS_ID 1000           /* bytes in one */
#define PICKS_FILE (1024 * 1024) /* bytes in a file */

typedef struct Picks Picks;
/* Reads the card, for picking from library (its info's library.id). The changes of the player's own file come back as
 * they were, if it is this library's and wasn't taken in (one taken in is deleted). NULL only with no memory. */
Picks *picks_open(const char *card, const char *player_id, const char *library);
void picks_free(Picks *p);
/* Read again, the changes kept: after a sync. What it took in is no change any more; what was changed back here since
 * the file was written is one the other way. */
void picks_reload(Picks *p);

enum {
    PICKS_MAY,
    PICKS_NO_CARD,    /* no card.json: not set up on the computer, or a new card not synced yet */
    PICKS_BAD,        /* a card.json that doesn't read, or an ID of the player's that can't name a file */
    PICKS_OFF,        /* options.playerPicks is off */
    PICKS_OTHER,      /* synced from another library (or a record that doesn't read, which is as another's) */
    PICKS_EVERYTHING, /* everything is chosen for it */
    PICKS_NO_MUSIC    /* copyMusic is off */
};
int picks_may(const Picks *p);
const char *picks_card_id(const Picks *p);

enum { PICK_NO, PICK_CHOSEN, PICK_ADDED, PICK_REMOVED };
/* How an item stands in its own list: chosen already, or changed here. */
int picks_mark(const Picks *p, int list, const char *id);
/* Whether it will be chosen, the changes counted. */
bool picks_ticked(const Picks *p, int list, const char *id);
/* Whether the card has a copy of the track, by the last sync's record. */
bool picks_on_card(const Picks *p, const char *track);
enum { PICKS_DONE, PICKS_FULL, PICKS_UNFIT };
/* Ticks or unticks an item: PICKS_FULL when a file can't hold more, PICKS_UNFIT when its ID can't be in one. */
int picks_set(Picks *p, int list, const char *id, bool on);
int picks_changes(const Picks *p, int *added, int *removed); /* in all */
void picks_undo(Picks *p); /* no changes */
/* Whether what is changed here isn't what the file on the card says (so there is something to send), and whether there
 * is a file there that waits to be taken in. */
bool picks_unsent(const Picks *p);
bool picks_waiting(const Picks *p);

/* "add":{...},"remove":{...}, as they go in the file and in an estimate: *n bytes, to be freed. NULL with no memory. */
char *picks_fields(const Picks *p, size_t *n);
/* Writes the file whole, with a written of its own (or deletes it, with no changes left). now_ms: since the epoch. */
bool picks_write(Picks *p, long long now_ms);

/* After a sync, or the card's return: the player's file deleted if it was taken in. */
enum { PICKS_NONE, PICKS_TAKEN, PICKS_LEFT };
int picks_after_sync(const char *card, const char *player_id);

#endif
