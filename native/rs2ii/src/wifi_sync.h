/* Wi-Fi sync (D297), the player's end of sync-spec/WIFI.md: the player serves its microSD card over the network as a
 * card, as Oasis Core Launcher serves its storage, and Oasis Core for Mac and for Windows sync it with the same rules
 * as a card in a reader (sync-spec/README.md). This file is only how the files travel and how the two ends trust each
 * other; what Oasis does with them (the snapshot, the take-in, the folders read again) is the player's, done on the
 * interface thread through WifiSyncMain.
 *
 *   found     DNS-SD `_oasis-sync._tcp` (wifi_sync_mdns.c), TXT v, id, model, name, storage, want, connect
 *   frames    a 4-byte big-endian length, then JSON (before the keys) or AES-256-GCM (after)
 *   pairing   once per computer, confirmed on the player's screen with six digits both show
 *   each      a hello with ephemeral keys; then sealed requests, one at a time, in order
 *
 * Reading may be anywhere on the card; changing only under .oasis-sync/, the music folder and the playlist folder
 * (card.json's, else the firmware profile's Music and Playlist). Never .oasis/, which is Oasis's own, nor Oasis Backups,
 * whatever card.json names: a settings backup the computer leaves in .oasis-sync/backups/ is moved there by the player
 * itself (take_backup, D460).
 *
 * The player keeps its key and the computers paired with it in its own storage (home), never on the card. Threads:
 * one listening, one for each connection (at most four at once); requests from every connection are answered one at
 * a time. Everything here may be called from the interface thread and returns at once, except wifi_sync_stop, which
 * waits a few seconds at most for the connections to end. */
#ifndef OASIS_WIFI_SYNC_H
#define OASIS_WIFI_SYNC_H
#include "shared_library.h" /* SharedOffer: the types an offer is answered with, no call made from here */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WIFI_SYNC_COMPUTERS 16
#define WIFI_SYNC_CHANGED 64 /* the changed folders done carries; more is the whole card */
#define WIFI_SYNC_NAME 96

typedef struct {
    const char *card;     /* the storage served: the card's mount point */
    const char *home;     /* the player's own folder for its key and computers (made if missing) */
    const char *player_id, *model, *name, *firmware;
    const char *version, *program; /* as device.json says them (D330) */
    const char *storage;  /* the card's volume ID ("9CE2-91D3"), as the TXT record and info say it */
    const char *format;   /* the card's file system: exfat, vfat */
    int port;             /* 0: any free port */
    const char *interface; /* mDNS's: NULL for the player's own (wlan0) */
    uint16_t mdns_port;   /* 0: 5353 */
    bool no_mdns;         /* not found by mDNS (the tests, a stand-in reached by its address) */
    bool test_pair_yes;   /* the tests and the stand-in: every pairing taken at once, its code in the log */
    /* A computer's offer of its shared library, so picking needs no second code (WIFI.md, "The library, offered").
     * Answered on the connection's thread, which is why shared_library.c does the deciding behind its own lock.
     * NULL where the player has no listener (the tests, a stand-in): every offer is then refused, and the six
     * digits stay, which is what an older player does anyway. */
    bool (*library_offered)(const SharedOffer *in, SharedOfferAnswer *out);
    /* A sync pairing the player held is no longer the one it holds, so what rested on it goes with it (WIFI.md,
     * "Ending it"). Called with that computerID in two cases, and in both before the new pairing is kept, so power
     * lost in between leaves the libraries gone and the old pairing still there, never a library resting on a key
     * the player no longer holds:
     *   - a computer it knew paired again at another key -- never one refused, given up, or at the key it knew;
     *   - a computer dropped to make room for a new pairing, which the player then knows nothing of at all.
     * NULL where the player has no listener: nothing was offered, so nothing rested on it. */
    void (*computer_unpaired)(const char *computer);
    /* A computer asks for the backup it left in .oasis-sync/backups/<name> to be taken in (WIFI.md, "Taking a backup in"):
     * true once it is in Oasis Backups, else false with why, one of backup.h's words, and nothing moved. Called on the
     * connection's thread. NULL where the player can't: info says nothing of it, and the request is one it doesn't know. */
    bool (*take_backup)(const char *name, char *why, size_t why_size);
    /* For the last sync, however it was done (last_sync.h, D462): a sync shown begun, and over; and a computer done with
     * a storage whose sync.json it wrote, or gone after writing it. NULL in the tests and a stand-in. */
    void (*sync_began)(const char *computer);
    void (*sync_over)(void);
    void (*record_left)(const char *computer);
} WifiSyncSetup;

/* A sync as it goes, for the screen and the notice at its end. Where it is, as its requests show it (the computer
 * doesn't say); finishing is this player's own work once the computer says done, in WIFI_SYNC_STEPS steps (D445). */
enum { WIFI_SYNC_STARTING, WIFI_SYNC_COPYING, WIFI_SYNC_REMOVING, WIFI_SYNC_PLAYLISTS, WIFI_SYNC_FINISHING };
#define WIFI_SYNC_STEPS 2 /* its plays and favorites taken in; the snapshot for its next sync written */
typedef struct {
    int plan_files, plan_removing; /* what the computer's plan said, -1 before it says */
    long long plan_bytes;
    int written, replaced, removed, playlists; /* music files new, music files over others, music files taken away */
    long long bytes;                           /* written, all files */
    char now[160];                             /* the folder being written, from the card's root */
    int stage, step;                           /* above; the step from 0 */
    int checked;                               /* files the computer has looked at since it connected */
    long long music_bytes;                     /* written to music files: what plan_bytes counts */
    long long started;                         /* seconds since the epoch, 0 with no sync */
    int seconds;                               /* since it started */
    long long rate;                            /* bytes of music a second over the copying so far, 0 before three seconds of it */
} WifiSyncProgress;
/* What came from the computer and was new here. */
typedef struct {
    int plays, favorites, places;
} WifiSyncTook;
/* The last sync, kept in home/sync-last.json so a restart leaves it (D445). */
/* Its done; the connection gone first; Disconnect there; and here; the player off before its end, of which nothing but
 * whose it was and when it began (ended) is known (D462). */
enum { WIFI_SYNC_DONE, WIFI_SYNC_STOPPED, WIFI_SYNC_BYE, WIFI_SYNC_PAUSED, WIFI_SYNC_CUT };
typedef struct {
    char computer[WIFI_SYNC_NAME];
    int outcome;
    long long ended; /* seconds since the epoch */
    int seconds;     /* it took */
    int tracks, removed;
    long long bytes; /* written, all files */
    WifiSyncTook took;
} WifiSyncLast;

typedef struct {
    bool running;                 /* listening */
    char error[160];              /* why it isn't, after it was asked to be */
    int port;
    char address[48];             /* the address mDNS answers with, "" while there is none */
    bool pairing;                 /* a computer asks to pair: its name and the code, on the screen until answered */
    char pair_computer[WIFI_SYNC_NAME], pair_code[8];
    int connected;                /* computers connected now */
    bool syncing;                 /* from a computer's plan, or its first change outside .oasis-sync, to its done */
    char computer[WIFI_SYNC_NAME]; /* the one syncing, or the last connected */
    WifiSyncProgress progress;
    char want[48];                /* Sync now's request, "" with none */
    unsigned serial;              /* moves with every change of the above */
} WifiSyncState;

enum { WIFI_SYNC_HERE, WIFI_SYNC_AWAY_COMPUTER, WIFI_SYNC_AWAY_PLAYER };
typedef struct {
    char id[64], name[WIFI_SYNC_NAME];
    int away;          /* WIFI_SYNC_AWAY_COMPUTER: disconnected there (bye); _PLAYER: disconnected here */
    long long paired;  /* seconds since the epoch */
    bool connected;
} WifiSyncComputer;

/* What the interface thread does for a connection, which waits for it. */
typedef struct {
    /* A hello: device.json and the listening snapshot written, so the computer reads what is current. */
    void (*snapshot)(void *user);
    /* A done: to-player.json taken in, the changed folders read again (n of them; -1: the whole card), the snapshot
     * written again, and what came of the sync told. In WIFI_SYNC_STEPS calls, step from 0, with time between for a
     * frame that says which: true while there is another. took is filled with what was new. */
    bool (*done)(void *user, const char *computer, char (*changed)[256], int n, const WifiSyncProgress *what, int step, WifiSyncTook *took);
    void *user;
} WifiSyncMain;

/* The player's key and the computers paired, read from home (and the key made the first time). False when libcrypto
 * can't be opened or home can't be written, with why. Once; again after the home changes. */
bool wifi_sync_init(const char *home, char *why, size_t size);
bool wifi_sync_start(const WifiSyncSetup *setup);
void wifi_sync_stop(void);
/* Each pass of the interface thread: what a connection waits for is done through m. */
void wifi_sync_main(const WifiSyncMain *m);
void wifi_sync_state(WifiSyncState *out);
/* What is kept, read at a start with Wi-Fi sync off as well: the last sync (D462) and the computers paired. */
void wifi_sync_open(const char *home);
/* The last sync; false when there has been none. */
bool wifi_sync_last(WifiSyncLast *out);
/* The one the player went off in (WIFI_SYNC_CUT), kept as the last. */
void wifi_sync_last_cut(const char *computer, long long began);
/* Why the card may not be changed now ("Music is playing from the card"); NULL or "" when it may. */
void wifi_sync_set_busy(const char *why);
/* A sync under way, or a request in the last 30 seconds: standby waits. */
bool wifi_sync_holds(void);
/* The answer on the player to the pairing shown. */
void wifi_sync_pair_answer(bool yes);
int wifi_sync_computers(WifiSyncComputer *out, int max);
void wifi_sync_forget(const char *id);
/* Disconnect here: its connection closed and its hello refused until Reconnect. */
void wifi_sync_disconnect(const char *id);
/* Reconnect: a computer disconnected (there or here) may connect again; the TXT record's connect says when. */
void wifi_sync_reconnect(const char *id);
/* Sync now (and on the charger): a request already written as sync-request.json, its written put in the TXT record's
 * want; "" or NULL takes it away. */
void wifi_sync_want(const char *written);

/* The volume ID of a FAT or exFAT boot sector, as Windows shows it ("9CE2-91D3"), and its file system (exfat, vfat).
 * False when the sector is neither. */
bool wifi_sync_volume(const uint8_t sector[512], char *id, size_t id_size, char *format, size_t format_size);

#endif
