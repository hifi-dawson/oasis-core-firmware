#ifndef OASIS_UPDATE_FETCH_H
#define OASIS_UPDATE_FETCH_H
/* The player's update downloaded into Oasis's own folder on the card (D336, docs/FIRMWARE-UPDATES-ONLINE.md Task 2):
 * <card>/.oasis/firmware/<program>.bin, by ranges, as .bin.part until it is whole and judged, so that a download cut
 * off goes on where it stopped and nothing half-written is ever under the file's own name. */
#include "update_feed.h"
#include <stdbool.h>
#include <stddef.h>

#define FETCH_FOLDER ".oasis/firmware"
#define FETCH_SPARE (16UL << 20) /* free on the card beyond what is still to come, as the apps' Spare */
#define FETCH_PIECE (256UL << 10)

typedef struct {
    /* One GET of [from, to] (a Range), the body malloc'd into *body, the status into *status: false when nothing came
     * back at all. Sonix's http_request on a player; a stand-in in the tests. */
    bool (*get)(void *ctx, const char *url, unsigned long from, unsigned long to, char **body, size_t *n, int *status);
    bool (*go_on)(void *ctx);                      /* false: stop now (Wi-Fi gone, the card wanted, Stop) */
    unsigned long long (*free_bytes)(void *ctx);   /* the card's room; NULL: asked of the card itself */
    void (*progress)(void *ctx, unsigned long got, unsigned long of); /* may be NULL */
    void *ctx;
} OasisFetchOps;

enum {
    FETCH_DONE,     /* <program>.bin is the release's file, whole and judged good */
    FETCH_STOPPED,  /* go_on said stop: what came is kept for next time */
    FETCH_FAILED,   /* the network failed or answered wrongly: what came is kept for next time */
    FETCH_NO_ROOM,  /* not enough room on the card: nothing written */
    FETCH_BAD_FILE, /* whole, but not the file the feed names, or not one this player takes: nothing kept */
    FETCH_NO_CARD,  /* Oasis's folder on the card could not be made or written */
    FETCH_HAD,      /* <program>.bin was the release's file already: nothing asked of the network */
};

/* The file of `r`, which sits beside the feed at `feed_url`, into <card>/.oasis/firmware/<program>.bin. */
int update_fetch(const char *card, const char *feed_url, const OasisOnlineRelease *r, const OasisFetchOps *ops);

/* The downloaded file's path, and whether the file there is r's, by its size and SHA-256. */
void update_fetch_path(const char *card, char *out, size_t size);
bool update_fetch_has(const char *card, const OasisOnlineRelease *r);
/* The download and any part of one deleted: the feed offers nothing it is of (withdrawn, or this build is as new). */
void update_fetch_forget(const char *card);

/* An address as it may be written to the log or a screen: an access code (/a/<code>) and a user:password@ masked. */
void update_mask_address(const char *url, char *out, size_t size);
#endif
