#ifndef OASIS_UPDATE_ONLINE_H
#define OASIS_UPDATE_ONLINE_H
/* The player checking for its own update over Wi-Fi, and downloading it (D336 to D339,
 * docs/FIRMWARE-UPDATES-ONLINE.md Task 4). One thread at a time does a check and what follows it; the interface reads a
 * snapshot and never waits on it. The thread never looks at Software update's files itself: when a download is whole
 * it says so (update_online_news), and the session looks again on its own thread, as after a sync (D330). */
#include "update_feed.h"
#include "update_fetch.h"
#include <stdbool.h>
#include <stddef.h>

#define ONLINE_ADDRESS "https://updates.hifioasis.com/firmware/stable.json" /* D338: the plain address, no code */
#define ONLINE_DAY (24LL * 3600)
#define ONLINE_SETTLE 30     /* seconds Wi-Fi is joined before a check by itself: ntpdate has had its say */
#define ONLINE_RETRY 3600    /* seconds before another check by itself after one that couldn't finish */
#define ONLINE_BATTERY_LEAST 20

enum {
    ONLINE_IDLE,        /* nothing yet this session */
    ONLINE_CHECKING,
    ONLINE_DOWNLOADING, /* got and of say how far */
    ONLINE_FOUND,       /* Check only: a newer one online, version and size said, Download to fetch it */
    ONLINE_DOWNLOADED,  /* whole and judged: the session looks again, and Software update offers it */
    ONLINE_NOTHING,     /* checked: nothing newer online */
    ONLINE_FAILED,      /* the service couldn't be reached, or answered wrongly */
    ONLINE_CLOCK,       /* the clock is earlier than this build: nothing connected to */
    ONLINE_NO_ROOM,     /* not enough room on the card: of says how much the file is */
    ONLINE_BATTERY,     /* below ONLINE_BATTERY_LEAST without the cable */
    ONLINE_STOPPED,     /* stopped: Wi-Fi went, the card was wanted, or Stop; the part is kept */
    ONLINE_NO_WIFI,     /* asked by hand with Wi-Fi not joined */
};
/* The Over Wi-Fi setting (D339), the first at first. */
enum { ONLINE_AUTO_DOWNLOAD, ONLINE_AUTO_CHECK, ONLINE_AUTO_NONE };
/* What the session is to tell, once (update_online_news). */
enum { ONLINE_NEWS_NONE, ONLINE_NEWS_DOWNLOADED, ONLINE_NEWS_FOUND };

typedef struct {
    int state;
    bool running;
    unsigned long got, of;  /* bytes, while downloading, and for FOUND and NO_ROOM */
    long long last_checked; /* the clock's time of the last check that finished, 0 for none */
    char version[68];       /* FOUND, DOWNLOADING, DOWNLOADED: the release's */
    char notes[FEED_NOTES];
    unsigned serial;        /* moves on every change */
} OasisOnline;

/* What the thread needs of the player, so that the tests can stand in for each. */
typedef struct {
    const char *card;            /* the card's root */
    const char *home;            /* Oasis's own folder on the player: update-online.txt is kept there */
    const char *address;         /* the feed's (update_online_address) */
    long long built;             /* this build's commit time: a clock earlier than it is wrong (D337) */
    bool release;                /* a release build: takes https:// only */
    bool (*wifi_joined)(void);
    bool (*card_free)(void);     /* there, not lent, no Wi-Fi sync under way */
    int (*battery)(bool *charging);
    long long (*now)(void);      /* the clock, seconds */
    long long (*uptime)(void);   /* seconds since the start, never set back */
    bool (*clock_sync)(int wait_s); /* asks the network's time and waits for it, true when it came */
    /* One whole small GET (the feed, its .sig), at most `limit` bytes, the body malloc'd; false when nothing came. */
    bool (*get_small)(const char *url, size_t limit, char **body, size_t *n, int *status);
    /* A ranged GET for the download: OasisFetchOps.get's form. */
    bool (*get_range)(void *ctx, const char *url, unsigned long from, unsigned long to, char **body, size_t *n, int *status);
    unsigned long long (*free_bytes)(void *ctx); /* NULL: the card's own */
} OasisOnlineHost;

/* The feed's address: a release's is ONLINE_ADDRESS; a development build's may be another, written in
 * <home>/update-address.txt by session.py update-address (D338), for a stand-in. */
void update_online_address(const char *home, bool release, char *out, size_t size);
/* Whether a build takes this address: https:// always, http:// a development build only. */
bool update_online_address_ok(const char *url, bool release);

/* Started on a player with Wi-Fi only (oasis_wifi): nothing here runs elsewhere. `host` lives as long as the program. */
void update_online_start(const OasisOnlineHost *host, int automatic);
void update_online_set_auto(int automatic);
int update_online_auto(void);
void update_online_get(OasisOnline *out);
/* Once a second or so, from the session's thread: a check by itself when one is due. Never blocks. */
void update_online_tick(void);
/* Check for updates, on the listener's word: false where one is running or none can start. */
bool update_online_check(bool by_hand);
/* Download, for what Check only found. */
bool update_online_download(void);
void update_online_stop(void);
/* Returns once no thread is using the card: before it is lent, and before a Wi-Fi sync takes it. */
void update_online_release_card(void);
/* ONLINE_NEWS_*, once each. */
int update_online_news(void);
/* Back to before update_online_start, for the tests. */
void update_online_reset(void);
#endif
