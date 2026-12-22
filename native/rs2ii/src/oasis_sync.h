/* DAP sync with Oasis Core on a computer (D220), the player's half: what was played here goes to the computer, and
 * what the computer has comes back. The files are those of the shared spec (Oasis-player-mac, sync-spec/README.md):
 *
 *   <card>/.oasis/device.json                     who this player is: model, player ID, firmware, and the Oasis it runs
 *   <card>/.oasis/sync/<player ID>-listening.json  what was played here: plays, favorites, places, history
 *   <card>/.oasis/sync/<player ID>-took-in.txt     the to-player.json last taken in (its "written")
 *   <card>/.oasis/sync/sync-request.json           Sync with Oasis (D224): the computer is asked to sync the card
 *   <card>/.oasis-sync/to-player.json              the computer's plays, favorites and places (read only)
 *   <card>/.oasis-sync/sync.json                   the computer's record: the folders its last sync changed, and the
 *                                                  request it answered with what it did (read only)
 *
 * The equalizer presets (D362) are oasis_presets.c's, written and taken in beside these:
 *
 *   <card>/.oasis/sync/<player ID>-presets.json          this player's user PEQ and graphic EQ presets, and its limits
 *   <card>/.oasis/sync/<player ID>-presets-took-in.txt   the presets.json last taken in (its "written")
 *   <card>/.oasis-sync/presets.json                      the computer's agreed presets and what to delete (read only)
 *
 * Oasis writes only under .oasis (D21). This file knows nothing of the library: the backend gives it what to write
 * and takes what is read through a callback. Paths here are from the card's root, with "/". */
#ifndef OASIS_SYNC_H
#define OASIS_SYNC_H
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    const char *path;
    int plays;              /* -1: not said */
    long long last_played;  /* seconds since the epoch, 0: not said */
    int favorite;           /* 1, 0, or -1: not said */
    int rating;             /* 1 to 5, 0: none, -1: not said */
    double position;        /* seconds into a book or episode, < 0: not said */
    int finished;           /* 1, 0, or -1: not said */
} OasisSyncTrack;

typedef struct {
    const char *path;
    long long when; /* seconds since the epoch */
} OasisSyncPlayed;

typedef struct {
    const char *player_id; /* letters, digits and '-' only (it names files) */
    const char *model;
    const char *firmware;
    const char *version, *program; /* which Oasis it is (D315), for a computer bringing updates (D330); NULL or "": not said */
} OasisSyncPlayer;

/* A player ID from what the player knows of itself: "RS2-II-<serial>". out is left empty when there is nothing. */
void oasis_sync_player_id(const char *product, const char *serial, char *out, size_t size);

/* Writes device.json and <id>-listening.json under <card>/.oasis, each to a ".part" first and then renamed into
 * place, so a card pulled out leaves the last good one. now: seconds since the epoch. */
bool oasis_sync_write(const char *card, const OasisSyncPlayer *who, const OasisSyncTrack *tracks, int count,
                      const OasisSyncPlayed *history, int history_count, long long now);

/* Reads to-player.json, unless it is the one taken in last time (<id>-took-in.txt), calling take for each track
 * (path, plays, last_played, favorite, rating, position, finished; -1 for what it doesn't say). Then calls all, once,
 * for what has to be kept before the file counts as taken in (the ratings, D439: a player that loses power there takes
 * the file in again), and notes it as taken in. Either may be NULL. Returns how many tracks were given; 0 when it was taken in before; -1 when there is none or it can't be
 * read. */
typedef void (*oasis_sync_take_cb)(const OasisSyncTrack *t, void *user);
int oasis_sync_take_in(const char *card, const char *player_id, oasis_sync_take_cb take, void (*all)(void *user), void *user);

/* The folders the computer's last sync changed (sync.json "changed"), and when it synced (seconds since the epoch,
 * 0 when not said). Returns how many were put in out, -1 when there is no record. */
int oasis_sync_changed(const char *card, long long *synced, char (*out)[256], int max);

/* Sync with Oasis (D224): asks Oasis Core on the computer to sync the card as it is set up there, with no click.
 * Writes sync-request.json ({"format":1,"playerID","written"}); "written", in UTC with milliseconds, is the request's
 * identity and is given back in written. now_ms: milliseconds since the epoch. */
bool oasis_sync_request(const char *card, const char *player_id, long long now_ms, char *written, size_t size);
/* The request gone: once the card is back, and before a plain share, so the computer never syncs uninvited. */
void oasis_sync_request_clear(const char *card);

/* sync.json read as the answer to a request: "answered" (the request's written), what the sync did ("last"; -1 for
 * what it doesn't say), the library's computer and name. */
typedef struct {
    char answered[64];
    char computer[128], library[128];
    int copied, replaced, removed, playlists, plays_in, favorites_in;
} OasisSyncAnswer;
/* Fills a and, as oasis_sync_changed does, the changed folders. Returns how many folders "changed" holds (more than
 * were put in out when over max), -1 when there is no record. */
int oasis_sync_answer(const char *card, OasisSyncAnswer *a, char (*changed)[256], int max);

/* What to read again after a sync that changed these folders (from the card's root). The music folders stay in
 * changed, cleaned (no "/" at either end, no "." parts) and in order, and their count is returned; the books folder
 * (Audiobooks, D67) and the podcasts' (D68) are taken out, as the library never reads them, with *books set when the
 * first changed. -1: look at the whole card instead (the root itself, a ".." or a path too long). */
int oasis_sync_rescan_plan(char (*changed)[256], int n, bool *books);

/* ISO 8601 ("2026-11-12T17:31:55Z", with or without fractions of a second, or an offset): seconds since the epoch,
 * or -1. And back, in UTC with no fractions. */
long long oasis_sync_parse_time(const char *text);
void oasis_sync_format_time(long long t, char *out, size_t size);

#endif
