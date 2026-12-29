/* The radios, as the interface sees them (R1 port, November 2026). The pages in
 * wireless_pages.inc read and drive these and nothing else; behind them is
 * Sonix's own code for the player's radio (wireless_sonix.c), or a stand-in
 * for the offscreen tests (wireless_demo.c). NULL where there is no radio: the
 * RS2 II has none, and neither does a guest session, as the paused SonixOS
 * still owns the radio then and would find it changed behind its back.
 *
 * Everything here is safe from the interface thread and never blocks: the
 * slow parts (scripts that sleep, wpa_cli) run on Sonix's own worker, and the
 * interface polls a snapshot. */
#ifndef OASIS_WIRELESS_H
#define OASIS_WIRELESS_H
#include <stdbool.h>

#define OASIS_SSID_MAX 64
#define OASIS_WIFI_NETS 40
#define OASIS_WIFI_KEY 64 /* a network's key in hexadecimal; a passphrase is 8 to 63 */

enum { WIFI_OFF, WIFI_ON, WIFI_CONNECTING, WIFI_CONNECTED };
/* What came of the last thing asked, told once. */
enum { WIFI_DONE_NONE, WIFI_DONE_JOINED, WIFI_DONE_WRONG_KEY, WIFI_DONE_FAILED, WIFI_DONE_LEFT, WIFI_DONE_FORGOTTEN };

typedef struct {
    char ssid[OASIS_SSID_MAX];
    int bars;     /* 0 to 3 */
    bool secured; /* needs a password */
    bool saved;   /* joined before: no password asked */
    bool current; /* the one joined, or being joined */
} OasisWifiNet;

typedef struct {
    bool on;       /* the switch, as left */
    bool busy;     /* the radio coming up or going down: the switch waits */
    bool scanning;
    int state;     /* WIFI_OFF to WIFI_CONNECTED */
    char ssid[OASIS_SSID_MAX], ip[40], mac[24];
    int bars;
    unsigned serial; /* bumped whenever the list of networks changes */
} OasisWifi;

typedef struct {
    void (*get)(OasisWifi *out);
    int (*networks)(OasisWifiNet *out, int max); /* strongest first */
    void (*set_on)(bool on);
    void (*scan)(void);
    void (*join)(const char *ssid, const char *password); /* password NULL: open, or saved */
    void (*leave)(void);
    void (*forget)(const char *ssid);
    int (*done)(char *ssid, int size); /* WIFI_DONE_*, once each */
} OasisWifiOps;

extern const OasisWifiOps *oasis_wifi;

/* The stand-in, with a few networks of its own, for the offscreen tests. */
extern const OasisWifiOps oasis_wifi_demo;
void oasis_wifi_demo_reset(void);

/* Bluetooth: headphones and speakers this player sends its music to (A2DP),
 * through Sonix's own stack (src/system/bluetooth). */
#define OASIS_BT_NAME 64
#define OASIS_BT_MAC 20
#define OASIS_BT_DEVICES 24
#define OASIS_BT_CODECS 12
#define OASIS_BT_CODEC 24
enum { BT_OFF, BT_ON, BT_CONNECTED };
enum { BT_DONE_NONE, BT_DONE_OK, BT_DONE_FAILED };

typedef struct {
    char mac[OASIS_BT_MAC], name[OASIS_BT_NAME];
    bool paired, connected;
    bool sends;                   /* a phone or a computer: it plays to this player, and is not played to (D376) */
} OasisBtDevice;

typedef struct {
    bool on, busy, scanning;
    int state;                    /* BT_OFF to BT_CONNECTED */
    char name[OASIS_BT_NAME];     /* the device connected, "" with none */
    char mac[OASIS_BT_MAC];
    char codec[OASIS_BT_CODEC];   /* what the link carries, "" until it says */
    unsigned rate;                /* Hz, 0 until it says */
    bool audio;                   /* the music goes to it now */
    bool volume_sync;             /* the player's volume and the headphones' are one */
    char local_name[OASIS_BT_NAME]; /* this player, as other devices see it */
    unsigned serial;              /* bumped whenever either list changes */
} OasisBt;

/* Whether a phone can stream here yet (D375): the player takes a second or more to offer it, and one that pairs before
 * finds nothing to play to, drops the link and can remember that. */
enum { BT_RX_OFF, BT_RX_STARTING, BT_RX_READY, BT_RX_FAILED };
typedef struct {
    bool on;          /* the page is open: phones may connect and stream */
    int ready;        /* BT_RX_*: whether they can yet */
    bool active;      /* the stream has been started for a sender */
    bool streaming;   /* and its frames are arriving: the phone is playing */
    bool playing;     /* what the phone says, for the play button */
    char sender[OASIS_BT_NAME]; /* the phone or computer connected, "" with none */
    char codec[OASIS_BT_CODEC];
    unsigned rate, bits;
    char error[128];
    char title[128], artist[128], album[128]; /* what the phone says it is playing, "" when it says nothing */
    bool wifi_rests;  /* Wi-Fi is down for the sound's sake, until the page is left (D420) */
    unsigned serial;  /* moves on every change, the track's included */
} OasisBtReceiver;

enum { AIRPODS_UNKNOWN, AIRPODS_OFF, AIRPODS_CANCELLATION, AIRPODS_TRANSPARENCY, AIRPODS_ADAPTIVE };
#define OASIS_AIRPODS_CYCLE_CANCELLATION 0x02 /* airpods.h's bits */
#define OASIS_AIRPODS_CYCLE_TRANSPARENCY 0x04
#define OASIS_AIRPODS_CYCLE_ADAPTIVE 0x08
typedef struct {
    bool known, charging;
    int percent;
} OasisAirPodsLevel;
typedef struct {
    char name[24];    /* "AirPods Pro 2": a product name, never translated */
    bool have_battery, has_noise, has_adaptive, has_press_hold, cycle_known;
    int noise, cycle;
    OasisAirPodsLevel left, right, single, charging_case;
    unsigned serial;
} OasisAirPods;

typedef struct {
    void (*get)(OasisBt *out);
    int (*paired)(OasisBtDevice *out, int max);
    int (*found)(OasisBtDevice *out, int max);
    void (*set_on)(bool on);
    void (*scan)(bool on);
    void (*visible)(bool on);     /* whether other devices can find this player: bt_poll's to say, and nobody else's (D369) */
    void (*pair)(const char *mac);
    void (*connect)(const char *mac);
    void (*disconnect)(const char *mac);
    void (*forget)(const char *mac);
    int (*codecs)(char out[][OASIS_BT_CODEC], int max); /* the link's, the one in use in get() */
    void (*set_codec)(const char *codec);
    void (*set_volume_sync)(bool on);
    int (*done)(char *name, int size); /* BT_DONE_*, once each, for the last thing asked */
    /* The receiver: a phone or a computer sending its music to this player, which plays it out of its
     * own DAC (btreceiver.h). Only while its page is open: receive(true) lets phones connect, receive_tick() starts the stream when one has, receive(false) ends it all. */
    void (*receive)(bool on);
    void (*receive_tick)(void);
    void (*receiver)(OasisBtReceiver *out);
    void (*receiver_command)(const char *member); /* "Play", "Pause", "Next", "Previous", to the phone */
    int (*receiver_codecs)(char out[][OASIS_BT_CODEC], int max); /* the one in use in receiver() */
    void (*receiver_set_codec)(const char *codec);
    bool (*receiver_key)(int key); /* 0 play or pause, 1 next, 2 previous: true when it went to the phone */
    /* AirPods, connected as headphones, over Apple's own protocol (airpods.h): false with none. */
    bool (*airpods)(OasisAirPods *out);
    void (*airpods_noise)(int mode);  /* AIRPODS_* below */
    void (*airpods_cycle)(int modes); /* AIRPODS_CYCLE_* below, two or more */
} OasisBtOps;

extern const OasisBtOps *oasis_bt;
extern const OasisBtOps oasis_bt_demo;
void oasis_bt_demo_reset(void);
extern bool oasis_bt_demo_visible; /* whether other devices would find it (D369) */
void oasis_bt_demo_receiver(int ready, bool phone); /* what its receiver says from now on, and whether a phone comes by itself (D375) */
void oasis_bt_demo_again(void);                     /* its readings made again, with nothing new in them */
void oasis_bt_demo_receiver_track(bool active, bool streaming, const char *title, const char *artist); /* what the phone says now (D409) */

/* What runs over Wi-Fi, through Sonix's own code: AirPlay (system/remote/airplay.c, a phone playing
 * to this player), Wi-Fi transfer (system/net/wifitransfer.c, the card from a browser), DLNA
 * (system/remote/dlna.c, played to from a controller). Each needs a network joined. SonixLink,
 * SonixOS's phone app, is left out, by the user's choice of November 5, 2026. */
enum { SERVICE_AIRPLAY, SERVICE_TRANSFER, SERVICE_DLNA, SERVICES };
typedef struct {
    bool on;          /* the switch */
    bool running;     /* what it starts is up */
    bool connected;   /* something on the other end: a phone, a controller, the app */
    bool playing;     /* and it is playing here */
    bool busy;        /* fetching what it was asked to play */
    char title[128], artist[128], album[128];
    unsigned cover;   /* the picture sent with it: another number for each, 0 for none */
    char name[64];    /* how other devices see this player */
    char url[128], address[64]; /* where to find it */
    char error[128];
    unsigned serial;  /* moves on every change */
} OasisService;
/* What a controller (DLNA) asks of the player, carried out by the interface through its own
 * playback, so Now Playing and the queue follow. */
enum { REMOTE_NONE, REMOTE_PLAY, REMOTE_PAUSE, REMOTE_RESUME, REMOTE_STOP, REMOTE_SEEK };
typedef struct {
    int kind;
    char path[512]; /* REMOTE_PLAY: the file, ready on the card */
    int seconds;    /* REMOTE_PLAY: from where; REMOTE_SEEK: to where */
} OasisRemote;
typedef struct {
    bool (*get)(int which, OasisService *out); /* false where this player has none */
    void (*set)(int which, bool on);
    void (*tick)(int which);       /* once a second or so while it is on: a watchdog, progress to report */
    void (*accent)(unsigned rgb);  /* the colour of Wi-Fi transfer's page in the browser */
    bool (*command)(int which, OasisRemote *out); /* the next thing its controller asked, until false */
    bool (*key)(int which, int key); /* next (1) or previous (2) while its controller owns what plays: asked of it */
    const void *(*cover)(int which, int side); /* the picture sent, for lv_image_set_src: NULL for none, or none yet */
    void (*cover_release)(void);     /* it is on no page now */
} OasisServicesOps;
/* A track ended on its own: true when it was a controller's, which has been told, and the player's own
 * queue is not to move on (Sonix build). */
bool oasis_wireless_track_ended(void);
extern const OasisServicesOps *oasis_services;
extern const OasisServicesOps oasis_services_demo;
void oasis_services_demo_reset(void);
void oasis_services_demo_say(int which, const OasisService *s); /* what it says from now on */
void oasis_services_demo_command(const OasisRemote *c); /* as if DLNA's controller had asked it */
int oasis_services_demo_asked(int key);                 /* how often next (1) or previous (2) went to it */
extern bool oasis_services_demo_cover_late;             /* its picture is still being made */
extern int oasis_services_demo_covers;                  /* whether one is held for a page (D496) */
/* Wi-Fi sync (D297): Oasis Core on a computer syncs this player's card over the network, as a card in a reader
 * (wifi_sync.h). The switch is the setting wifi_sync; the session starts and stops the service by it, where the card
 * is there to serve. NULL where there is no radio, and in a guest session. */
#include "wifi_sync.h"
typedef struct {
    void (*state)(WifiSyncState *out);
    int (*computers)(WifiSyncComputer *out, int max);
    void (*pair_answer)(bool yes);
    void (*forget)(const char *id);
    void (*disconnect)(const char *id);
    void (*reconnect)(const char *id);
    bool (*sync_now)(void);                   /* the request written, and said to the network: false when it couldn't be */
    void (*problem)(char *out, size_t size);  /* why it isn't running though switched on ("" when it is) */
    void (*name)(char *out, size_t size);     /* how computers see this player */
    bool (*last)(WifiSyncLast *out);          /* the last sync, false when there has been none (D445) */
} OasisWifiSyncOps;
extern const OasisWifiSyncOps *oasis_wifisync;
extern const OasisWifiSyncOps oasis_wifisync_demo;
void oasis_wifisync_demo_reset(void);
void oasis_wifisync_demo_running(bool on);                         /* as the session does with the switch */
void oasis_wifisync_demo_pair(const char *computer, int code);     /* a computer asks to pair: the code shown */
void oasis_wifisync_demo_sync(const char *computer, int written, int of); /* a sync under way; of < 0 ends it */
void oasis_wifisync_demo_progress(const WifiSyncProgress *p);          /* and how far it is */
void oasis_wifisync_demo_last(const WifiSyncLast *l);                 /* the last sync, NULL: none */
int oasis_wifisync_demo_answered(void);                            /* the last pairing's answer: 1, 0, -1 none */

/* Music picked on the player (D327): a paired computer's shared library browsed and ticked (shared_library.h), the ticks
 * written to the card (picks.h) and a sync asked for. NULL where there is no radio, and in a guest session. */
#include "picks.h"
#include "shared_library.h"
enum { SHARED_SEND_FAILED, SHARED_SEND_ASKED, SHARED_SEND_KEPT };
typedef struct {
    void (*state)(SharedState *out);
    bool (*awake)(void); /* the screen is lit: a page of these with it dark holds no connection */
    void (*find)(bool on);
    int (*libraries)(SharedLibrary *out, int max);
    void (*pair_found)(const char *id);
    bool (*pair_address)(const char *text);
    void (*pair_cancel)(void);
    void (*forget)(const char *id);
    void (*open)(const char *id);
    void (*leave)(void);
    void (*info_again)(void);
    unsigned (*view)(int kind, const char *of);
    int (*total)(unsigned view, char *title, size_t title_size, char *why, size_t why_size);
    bool (*row)(unsigned view, int index, SharedRow *out);
    void (*again)(unsigned view);
    void (*collect)(int kind, const char *of, int max);
    bool (*collected)(char **ids, int *count, char *why, size_t size);
    void (*estimate)(const char *card, const char *changes, size_t n);
    void (*estimate_clear)(void);
    /* The card's side, read on a thread of its own, as a full card's record takes seconds: picks is NULL until it is. */
    void (*picks_want)(const char *library);
    Picks *(*picks)(void);
    void (*picks_drop)(void);
    int (*send)(void); /* SHARED_SEND_*: the file written, then the sync asked for where Wi-Fi sync runs */
} OasisSharedOps;
extern const OasisSharedOps *oasis_shared;
extern const OasisSharedOps oasis_shared_demo;
void oasis_shared_demo_reset(void);
void oasis_shared_demo_stage(int stage); /* DEMO_SHARED_*: what the stand-in says from now on */
enum { DEMO_SHARED_OPEN, DEMO_SHARED_CONNECTING, DEMO_SHARED_LOST, DEMO_SHARED_NO_PRO, DEMO_SHARED_SHORT, DEMO_SHARED_NO_ESTIMATE,
       DEMO_SHARED_EMPTY, DEMO_SHARED_WAITING };
void oasis_shared_demo_pair(int stage, int code); /* SHARED_PAIR_* on the screen; SHARED_PAIR_NONE ends it, paired */
int oasis_shared_demo_asked(void);                /* how often a sync was asked for */

/* The player's own update over Wi-Fi (D336 to D339, update_online.h): Software update's page reads and drives these.
 * NULL where there is no radio, and in a guest session. */
#include "update_online.h"
typedef struct {
    void (*get)(OasisOnline *out);
    bool (*check)(void);       /* Check for updates: false when it can't start (Wi-Fi not joined, or one running) */
    bool (*download)(void);    /* Download, what Check only found */
    void (*stop)(void);        /* Stop download */
    void (*set_auto)(int how); /* ONLINE_AUTO_*: the Over Wi-Fi setting, kept in prefs by the page */
    int (*automatic)(void);
} OasisOnlineOps;
extern const OasisOnlineOps *oasis_online;
extern const OasisOnlineOps oasis_online_demo;
void oasis_online_demo_reset(void);
void oasis_online_demo_set(const OasisOnline *o); /* what the stand-in says from now on */
int oasis_online_demo_asked(int what);            /* 0 checks, 1 downloads, 2 stops asked of it */

/* After a sleep: the daemons lived through it, the radio under them did not (bluetooth.h). */
void oasis_wireless_resumed(void);

/* The player's radios through Sonix's code, started where there are any (Sonix build). */
void oasis_wireless_start(void);
/* Taking them down to save current while the screen is dark, and back (standby, D51). With oasis_wifi_keep_up,
 * Wi-Fi stays up and only Bluetooth goes: Wi-Fi sync on, with the cable in (D297). */
void oasis_wireless_park(bool parked);
extern bool oasis_wifi_keep_up;
/* Bluetooth's chip unpowered while Bluetooth is off and nothing uses it (D296): at the start and before each
 * sleep. `when` goes into the log line. */
void oasis_bluetooth_rest(const char *when);

#endif
