/* A computer's shared library, for picking its music on the player (D327): what the pages read and drive. One thread
 * does all the waiting (shared_find.c to find, shared_link.c to pair and ask); everything here is for the interface
 * thread and returns at once.
 *
 * Nothing is held whole. A view (the albums, one artist) is known by how many rows it has, and its rows are kept a
 * page of SHARED_PAGE at a time, SHARED_PAGES of them for every view together, the ones looked at longest ago let go:
 * a library of tens of thousands of tracks takes what one of hundreds does. A row not there yet is asked for by being
 * looked at (shared_row). The pages make no use of covers: each would be a request of its own ahead of the rows, one at
 * a time on one connection, and a JPEG to decode for a list that is read by its names (D327). */
#ifndef OASIS_SHARED_LIBRARY_H
#define OASIS_SHARED_LIBRARY_H
#include "shared_types.h"
#include "wifi_sync_crypto.h" /* WS_DER_LEN: a library's and the listener's keys travel through here */

#include <stdint.h>

#define SHARED_PAGE 50
#define SHARED_PAGES 12
#define SHARED_VIEWS 8
#define SHARED_FOUND (SL_LIBRARIES + 16)
#define SHARED_ID 1001 /* an ID in choices is at most 1,000 bytes (README.md) */

/* A library on the page that lists them. */
typedef struct {
    char id[64], name[SL_NAME], app[16], edition[16];
    char host[64];
    int port;
    int tracks;    /* -1: not said */
    bool paired, here; /* here: found on the network now */
    long long when;    /* paired: seconds since the epoch */
} SharedLibrary;

enum { SHARED_CLOSED, SHARED_CONNECTING, SHARED_OPEN, SHARED_LOST };
enum { SHARED_PAIR_NONE, SHARED_PAIR_ASKING, SHARED_PAIR_CODE };
enum { SHARED_EST_NONE, SHARED_EST_ASKED, SHARED_EST_GOT, SHARED_EST_FAILED };
typedef struct {
    bool ready;          /* the listener's identity is there */
    char problem[160];   /* why it isn't */
    bool finding;
    int pairing;         /* SHARED_PAIR_*; CODE: the six digits show until the computer answers */
    char pair_name[SL_NAME], pair_code[8];
    unsigned pair_ended; /* moves as a pairing ends, with how */
    int pair_result;     /* SL_* */
    char pair_why[240];
    int phase;           /* SHARED_* of the library opened */
    char id[64], name[SL_NAME];
    int error;           /* SL_* of a LOST one */
    char why[240];
    SlInfo info;         /* of an OPEN one */
    int estimate;        /* SHARED_EST_* */
    SlEstimate room;
    int estimate_error;
    char estimate_why[240];
    bool collecting;     /* shared_collect's under way */
    unsigned serial;     /* moves with any of the above */
    unsigned rows;       /* moves as rows come, or go */
} SharedState;

enum { SHARED_HOME, SHARED_ALBUMS, SHARED_ARTISTS, SHARED_GENRES, SHARED_PLAYLISTS, SHARED_BOOKS, SHARED_PODCASTS, SHARED_ALBUM,
       SHARED_ARTIST, SHARED_GENRE, SHARED_PLAYLIST, SHARED_BOOK, SHARED_SHOW, SHARED_SEARCH };
enum { ROW_OTHER, ROW_PLACE, ROW_ALBUM, ROW_ARTIST, ROW_GENRE, ROW_PLAYLIST, ROW_TRACK, ROW_BOOK, ROW_SHOW };
typedef struct {
    int type;
    char id[SHARED_ID]; /* "" when it had none, or a longer one: such a row can't be picked */
    char title[200], subtitle[200];
    int count, duration; /* -1: not said */
} SharedRow;

/* The player's folder for the key and the libraries paired, how it is called, and its ID. False with why when the
 * identity can't be made; again at a later call. player_id and name may be given anew. */
bool shared_setup(const char *home, const char *name, const char *player_id, const char *interface, uint16_t mdns_port);
void shared_stop(void); /* every connection closed, the thread gone: waits for it, a second at most but for a name being looked up */
void shared_state(SharedState *out);

void shared_find(bool on);
int shared_libraries(SharedLibrary *out, int max); /* paired first, then found */
void shared_pair_found(const char *id);            /* one listed */
bool shared_pair_address(const char *text);        /* "host:port"; false when it isn't one */
void shared_pair_cancel(void);
void shared_forget(const char *id);

/* A computer's offer of its library, arriving inside the Wi-Fi sync connection (sync-spec/WIFI.md, "The library,
 * offered"): picking with no second code, where the sync pairing has already shown each end holds the other's key.
 * Called from wifi_sync.c's thread, which must not touch the listener's own files: everything here is behind this
 * module's lock, and the library is kept before the answer goes, so an answer lost on the way is made good by the
 * same offer at the next connection.
 *
 * True when the offer is taken, with the listener's part to answer with. False when it is refused, and the six
 * digits stay as they are for that library. */
typedef struct {
    char computer[64]; /* the Wi-Fi sync computer the offer came in from */
    char offer[40];    /* the offer's UUID, as the computer made it */
    char library[64];  /* its sharing ID */
    char name[SL_NAME], app[16], edition[16];
    uint8_t key[WS_DER_LEN]; /* the library's sharing public key */
} SharedOffer;
typedef struct {
    char listener_id[40], listener[SL_NAME];
    uint8_t key[WS_DER_LEN];
} SharedOfferAnswer;
bool shared_offer(const SharedOffer *in, SharedOfferAnswer *out);

/* A Wi-Fi sync computer forgotten there or here: the libraries its offers made go with it, as they rest on that
 * pairing and nothing else (the user, 2026-12-03). One paired by code since does not, and stays. Either way the last
 * offer that computer sent is ended, so the same one never pairs anything again.
 *
 * A sync pairing the player held that is no longer the one it holds counts as forgetting (WIFI.md, "Ending it"), so
 * wifi_sync.c calls this when a pairing completes with a computer it knew at another key, and when a computer is
 * dropped to make room for one. It is wired in as a function pointer (WifiSyncSetup's computer_unpaired), as the offer
 * itself is, so that wifi_sync.c keeps no link dependency on this file. */
void shared_forget_computer(const char *computer);

void shared_open(const char *id); /* a paired one: the views of another are let go */
void shared_leave(void);          /* the connection closed; what was read stays until another is opened */
void shared_info_again(void);

/* A view by what it shows: of is an item's ID, or the words searched for. The same view is the same token while it is kept. */
unsigned shared_view(int kind, const char *of);
/* How many rows it has: -1 not known yet, -2 it couldn't be read (why says it). title may be NULL. */
int shared_total(unsigned view, char *title, size_t title_size, char *why, size_t why_size);
/* A row: false while it isn't here (it is asked for). */
bool shared_row(unsigned view, int index, SharedRow *out);
void shared_again(unsigned view); /* after -2 */

/* Every track's ID of a book or a show (or any view of tracks), at most max of them: while collecting, then taken once
 * with shared_collected, its NUL-terminated texts one after another in *ids (free it), their number, or -1 with why. */
void shared_collect(int kind, const char *of, int max);
bool shared_collected(char **ids, int *count, char *why, size_t size);

/* Asked with the changes as the picks file has them; an answer to an older ask is not shown. */
void shared_estimate(const char *card, const char *changes, size_t n);
void shared_estimate_clear(void);

#endif
