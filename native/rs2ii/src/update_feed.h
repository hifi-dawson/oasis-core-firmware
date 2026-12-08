#ifndef OASIS_UPDATE_FEED_H
#define OASIS_UPDATE_FEED_H
/* The firmware's feed, read on the player itself (D336, docs/FIRMWARE-UPDATES-ONLINE.md Task 1): the same
 * firmware/stable.json and .sig the apps read (the Mac's docs/UPDATES.md, "Firmware"), checked by the keys update_keys.h
 * trusts, as Windows' reader judges it. */
#include <stdbool.h>
#include <stddef.h>

#define FEED_LONGEST (64 * 1024) /* a feed keeps ten releases: anything longer is no feed, and is not read */
#define FEED_SIG_LONGEST 200
#define FEED_NOTES 401

typedef struct {
    char version[68];
    char name[201];   /* the file's name, beside the feed's own address */
    char sha256[65];
    char notes[FEED_NOTES]; /* the release's notes, cut at a character's end, "" with none */
    unsigned long size;
    unsigned long long build;
} OasisOnlineRelease;

enum {
    FEED_NEWER,       /* out holds the release to fetch */
    FEED_NOTHING,     /* a good feed, with nothing newer than this version for this program */
    FEED_UNSIGNED,    /* no signature, or not by a key this build trusts, or the feed changed after it */
    FEED_UNREADABLE,  /* not a feed, too long, or a field Windows' reader would refuse */
    FEED_OTHER_APP,   /* signed, but another app's */
    FEED_ROLLED_BACK, /* signed, but its newest build is below one taken before: an old feed again */
};

/* The feed's bytes and its .sig's (base64 of Ed25519 over the feed's exact bytes). `seen` is the highest build taken
 * before from this address, 0 for none, and is raised to this feed's when the feed is good. */
int update_feed_judge(const char *feed, size_t n, const char *sig, size_t sig_n, unsigned long long *seen,
                      OasisOnlineRelease *out);
#endif
