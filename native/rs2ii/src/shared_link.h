/* A shared library's listener (D327), the player's end of sync-spec/SHARING.md: the wire alone, with no screen and no
 * thread. The player opens the connection, pairs (six digits both screens show, confirmed on the computer), says hello
 * with ephemeral keys, and asks sealed requests one at a time. The frames, the key agreement and the sealing are Wi-Fi
 * sync's (wifi_sync_crypto.c) with SHARING.md's labels; the player takes the part the computer has there.
 *
 * Asked here: info (with this player's playerID), ping, watch, browse, search, art and estimate. Playing from a library
 * (stream, played, place) and copy are not: the player picks, and the computer's sync copies.
 *
 * The listener's key and ID, apart from Wi-Fi sync's, and the libraries paired are in the player's own storage (home),
 * never on the card: home/key, home/id.txt, home/libraries.txt.
 *
 * Every call that waits takes stop, looked at several times a second: once set, the call ends with SL_STOPPED. What a
 * library sends is bounded (a frame of SL_FRAME, SL_NODES values in it), whatever it says. */
#ifndef OASIS_SHARED_LINK_H
#define OASIS_SHARED_LINK_H
#include "shared_types.h"
#include "wifi_sync_crypto.h"
#include "ws_json.h"

#define SL_FRAME (1 << 20) /* a sealed frame taken: pages of rows and small covers are far under it */
#define SL_NODES 40000     /* the JSON values of one answer */

/* This player as a listener. */
typedef struct {
    char id[40];           /* its UUID, made once */
    char name[SL_NAME];    /* as the computer asks about it */
    char player_id[96];    /* device.json's, for info; "" to give none */
    WsKey *key;
} SlMe;
/* A library paired. */
typedef struct {
    char id[64]; /* its sharing ID */
    char name[SL_NAME], app[16];
    char host[64]; /* where it was last */
    int port;
    uint8_t key[WS_DER_LEN];
    long long paired;
} SlLibrary;

const char *sl_word(int result); /* for the log */

/* The identity and what was paired, read from home or made there. A damaged key is a new one, and nothing is paired. */
bool sl_load(const char *home, SlMe *me, SlLibrary *libraries, int *count, char *why, size_t size);
bool sl_save_libraries(const char *home, const SlLibrary *libraries, int count);

/* What a computer's offer did, for picking with no second code (WIFI.md, "The library, offered"; D332's plan).
 * Kept in home/offers.txt, apart from libraries.txt, whose format does not change: a folder without the file reads
 * as everything paired by code, which is what an older player's is.
 *
 * One record per computer and library the player has been offered or has forgotten. It says two things, which
 * WIFI.md's "Ending it" keeps apart, so they may disagree:
 *   rests   what the pairing with that library rests on: that computer's offer (SL_RESTS_OFFER), the six digits
 *           typed since or before (SL_RESTS_CODE), or nothing at all (SL_RESTS_NONE, as after a Forget)
 *   ended   whether `offer`, the last one that computer sent, is ended: refused for good, however often it comes
 * Forgetting the sync computer forgets the libraries its offers made AND ends the last offer for each, so a library
 * paired by code since stays (rests SL_RESTS_CODE) while its offer is ended -- the one state the single word this
 * file shipped with could not hold.
 *
 * A library forgotten before any offer came is kept ended with no computer: the first offer that comes for it is
 * ended as it comes. */
enum { SL_RESTS_NONE, SL_RESTS_OFFER, SL_RESTS_CODE };
typedef struct {
    char library[64];  /* the sharing ID it is about */
    char computer[64]; /* the Wi-Fi sync computer whose offer it was; "" where none is known */
    char offer[40];    /* that offer's UUID; "" where none is known */
    int rests;         /* SL_RESTS_* */
    bool ended;        /* whether that offer is ended */
} SlOffer;
#define SL_OFFERS 32

int sl_load_offers(const char *home, SlOffer *out, int max);
bool sl_save_offers(const char *home, const SlOffer *offers, int count);

/* "host:port" typed in; false when it isn't one. */
bool sl_parse_address(const char *text, char *host, size_t size, int *port);

/* Pairs. code is called once the six digits are known, with the library's name; then it waits for the computer's
 * answer, two minutes at most. On SL_OK out is the library. */
typedef void (*sl_code_cb)(void *user, const char *six, const char *library);
int sl_pair(const SlMe *me, const char *host, int port, sl_code_cb code, void *user, const volatile bool *stop, SlLibrary *out,
            char *why, size_t size);

typedef struct SlLink {
    int fd;
    uint8_t send_key[WS_KEY_LEN], receive_key[WS_KEY_LEN];
    uint64_t sent, received;
    long long next_id;
    Buf in, json;
    JW w;
    const volatile bool *stop;
    bool library_changed; /* the library event came; cleared by whoever acts on it */
} SlLink;
/* A connection to a paired library at host:port, its hello answered and the keys made. After anything but SL_OK, nothing
 * is open. */
int sl_open(SlLink *l, const SlMe *me, const SlLibrary *lib, const char *host, int port, const volatile bool *stop, char *why,
            size_t size);
void sl_close(SlLink *l); /* harmless twice, and on a link of zeros whose fd is -1 */

/* A request: sl_begin(l, "browse"), its fields written through the JW it gives, then sl_ask. On SL_OK *root is the
 * answer in d (j_free it after) and *data the bytes after its JSON, good until the next call. Otherwise why says it.
 * SL_MISSING, SL_REFUSED and SL_FAILED are the library's answers and the link goes on; after the rest it is closed. */
JW *sl_begin(SlLink *l, const char *op);
int sl_ask(SlLink *l, Doc *d, int *root, const uint8_t **data, size_t *dn, char *why, size_t size);
/* What waits to be read while nothing is asked: events taken in. False once the connection has ended (and is closed). */
bool sl_idle(SlLink *l);

int sl_info(SlLink *l, const SlMe *me, SlInfo *out, char *why, size_t size);
int sl_ping(SlLink *l, char *why, size_t size);
int sl_watch(SlLink *l, char *why, size_t size); /* the library event, from now on */
/* A cover: a JPEG of size pixels, SL_MISSING with none. *jpeg is good until the next call. */
int sl_art(SlLink *l, const char *art, int pixels, const uint8_t **jpeg, size_t *n, char *why, size_t size);

/* changes: the "add":{...},"remove":{...} of the picks file (picks_fields). */
int sl_estimate(SlLink *l, const SlMe *me, const char *card, const char *changes, size_t n, SlEstimate *out, char *why, size_t size);

#endif
