/* The last sync, however it was done (D462). A sync over Wi-Fi is this player's own to tell of (wifi_sync.c); one made
 * straight to the card, by cable or in a card reader, is known by what the computer wrote on it, sync-spec/README.md's
 * .oasis-sync/sync.json: whose it was, when it ended (synced), and whether it is still under way (inProgress, copying).
 * Nothing there says how it was written. This player knows: it served a Wi-Fi sync itself, and marks the record that one
 * left; one that has changed since was written another way, by cable where the card was lent, else in a card reader.
 *
 * A card lent or put in starts Oasis again, so once at each start is enough: last_sync_look, which reads no file and
 * says whether the record is news, then last_sync_read on a thread, as the record is several megabytes on a full card.
 * What is known is kept in the player's own storage, never on the card. Everything here may be called from any thread. */
#ifndef OASIS_LAST_SYNC_H
#define OASIS_LAST_SYNC_H
#include <stdbool.h>
#include <stddef.h>

#define LAST_SYNC_NAME 96
#define LAST_SYNC_CARDS 40 /* cards remembered */

enum { LAST_SYNC_FINISHED, LAST_SYNC_STOPPED, LAST_SYNC_UNFINISHED }; /* stopped on the computer; under way, or cut off: the record is the same */
enum { LAST_SYNC_UNKNOWN, LAST_SYNC_WIFI, LAST_SYNC_CABLE, LAST_SYNC_READER };
typedef struct {
    char computer[LAST_SYNC_NAME]; /* "" where the record doesn't say */
    int state, how;
    long long ended; /* seconds since the epoch, 0 where it isn't known: one not finished */
} LastSyncOther;
/* The last sync over Wi-Fi, what is needed of it: NULL for none. */
typedef struct {
    const char *computer;
    long long started, ended;
    bool finished;
} LastSyncWifi;

/* As the interface asks (session.c's answer, NULL where there is none to give): one newer than the last over Wi-Fi, or
 * false; reading while the card's record is still being read, unread when it couldn't be. */
typedef bool (*LastSyncAsk)(LastSyncOther *out, bool *reading, bool *unread);
extern LastSyncAsk oasis_last_sync;

/* What is kept, read from file (which need not be there). Once, before the rest. */
void last_sync_open(const char *file);
/* The card as it is at this start, returned from a computer just now or not. True when its record is one not known,
 * and last_sync_read is to be called. */
bool last_sync_look(const char *card, bool returned);
void last_sync_read(const char *card, const LastSyncWifi *wifi, long long now);
/* The sync that came another way and is newer than wifi; false with none. */
bool last_sync_other(const LastSyncWifi *wifi, LastSyncOther *out);
/* The card has a record that couldn't be read. */
bool last_sync_unread(void);

/* A sync over Wi-Fi: begun; over; and the record it left on the card, one that changed nothing or was cut off too. */
void last_sync_wifi_began(const char *computer, long long now);
void last_sync_wifi_over(void);
void last_sync_wifi_left(const char *card, const char *computer, long long now);
/* One under way when Oasis last ended, as the player went off: told once, before the look at the card. */
bool last_sync_cut_off(char *computer, size_t size, long long *at);
#endif
