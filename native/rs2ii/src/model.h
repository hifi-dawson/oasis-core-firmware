#ifndef OASIS_MODEL_H
#define OASIS_MODEL_H
#include <stdbool.h>
#define ALBUM_COUNT 8
#define ARTIST_COUNT 3
#define TRACK_COUNT 42
#define PLAYLIST_COUNT 3
#define QUEUE_MAX 256
#define PIN_MAX 32
#define BOOK_COUNT 5 /* the demo's audiobooks (D67) */
#define SHOW_COUNT 3 /* and podcasts (D68) */
#define EPISODE_COUNT 12
/* The row of covers (D190) as people see it named: Sleeves, in every Oasis, since "Cover Flow" is Apple's (D259).
 * Only the words: the code, the saved keys and what they hold keep flow and COVER_FLOW, so nothing anyone set moves.
 * Music settings' heading is the name in capitals, a word of its own as every heading is. Each language has its own. */
#define FLOW_LABEL "Sleeves"
#define FLOW_HEADING "SLEEVES"
/* Long names (D429), as the Launcher and the iPhone have it: two lines, or one that scrolls on the row playing. */
enum { NAMES_WRAP, NAMES_SCROLL, NAME_LOOKS };
typedef struct {
    const char *title;
    int artist, year;
    const char *genre;
    int first, count;
} Album;
typedef struct {
    const char *title;
    int album, seconds;
} Track;
typedef struct {
    int count, tracks[TRACK_COUNT];
} Playlist;
typedef enum { ITEM_ALBUM, ITEM_ARTIST, ITEM_TRACK, ITEM_PLAYLIST, ITEM_BOOK, ITEM_SHOW, ITEM_EPISODE, ITEM_GENRE } ItemType;
typedef struct {
    ItemType type;
    int id;
} Item;
typedef enum {
    NAV_MUSIC,
    NAV_ALBUMS,
    NAV_ARTISTS,
    NAV_PLAYLISTS,
    NAV_TRACKS,
    NAV_FAVORITES,
    NAV_QUEUE,
    NAV_SETTINGS,
    NAV_DARWIN,         /* Home only */
    NAV_MUSIC_SETTINGS, /* Home only */
    NAV_USB_DAC,        /* Home only, added by hand (D57) */
    NAV_LIBRARY,        /* Library scan (D60): in Music to begin with */
    NAV_AUDIOBOOKS,     /* D67 */
    NAV_PODCASTS,       /* D68 */
    NAV_FILES,          /* D82 */
    NAV_EQ,             /* the equalizers: Home only, added by hand (D84) */
    NAV_PEQ,
    NAV_MSEB,
    NAV_ALL_ARTISTS, /* D113 */
    NAV_GENRES,
    NAV_MOST_PLAYED,
    NAV_HISTORY,
    NAV_COVER_FLOW, /* D190 */
    NAV_SHUFFLE_ALL, /* every track, shuffled, as a place (D286) */
    NAV_RECENTLY_ADDED, /* every album, the newest first: hidden to begin with (D323) */
    NAV_COUNT
} Nav;
/* What the pull-down menu can hold (D84). New ones go at the end: the settings file keeps these numbers. */
enum { QUICK_NOW_PLAYING, QUICK_UP_NEXT, QUICK_THEME, QUICK_SETTINGS, QUICK_EQ, QUICK_PEQ, QUICK_MSEB, QUICK_KEY_LOCK,
       QUICK_USB_DAC, QUICK_SHARE, QUICK_SEARCH, QUICK_DARWIN, QUICK_FILES, QUICK_POWER,
       QUICK_WIFI, QUICK_BLUETOOTH, /* D167: a player with radios, Oasis on its own on it */
       QUICK_LINEOUT,               /* D193 */
       QUICK_SHUFFLE_ALBUMS,        /* D407 */
       QUICK_KINDS };
#define QUICK_MAX 6
/* What a slide of the RS2 II's Fn slider does: the stock player's three
 * (key lock, screen on/off, flip), then Sonix's shortcuts. */
typedef enum {
    FN_NONE,
    FN_LOCK_KEYS,
    FN_SCREEN,
    FN_FLIP,
    FN_PLAY_PAUSE,
    FN_NEXT,
    FN_PREV,
    FN_NOW_PLAYING,
    FN_QUEUE,
    FN_HOME,
    FN_DARWIN,
    FN_DARWIN_FILTER,
    FN_NOS,
    FN_HARMONIC,
    FN_SCREENSHOT, /* D115 */
    FN_VOLUME_UP,  /* D117 */
    FN_VOLUME_DOWN,
    FN_COUNT
} FnAction;
extern const char *const fn_names[FN_COUNT];
/* How an album page shows a record of more than one disc (D46). */
enum { DISCS_ONE_LIST, DISCS_PICK, DISC_VIEWS };
/* The buttons the screen-off lock can hold (D52); power is never one. */
/* The status light (D54): on, off while the screen is dark, or off. A charge
 * going in still shows its red, as Sonix has it. */
enum { LED_ON, LED_OFF_DARK, LED_OFF, LED_MODES };
enum { LOCK_WHEEL = 1, LOCK_PLAY = 2, LOCK_PREV = 4, LOCK_NEXT = 8, LOCK_FN = 16, LOCK_REMOTE = 32, LOCK_ALL = 63 };
/* The screen-off delay: 10 to 90 seconds, or 1 to 30 minutes. */
#define SCREEN_OFF_MIN 10
#define SCREEN_OFF_MAX 1800
typedef struct {
    int track;
    unsigned key;
} Entry;
enum { BATTERY_ICON_PERCENT, BATTERY_ICON, BATTERY_PERCENT, BATTERY_HIDDEN,
       BATTERY_INSIDE /* the percent in the icon (D499); last, as settings keep these numbers */, BATTERY_VIEWS };
enum { MENU_FROSTED, MENU_SEE_THROUGH, MENU_SOLID, MENU_LOOKS }; /* behind the menu with the wall's album large (D123) */
/* BTN_NONE, 3, is no button: the double click off, the number the settings have always written for it,
 * so the volume buttons (the R1's, remappable like the rest) come after it. */
enum { BTN_PREV, BTN_PLAY, BTN_NEXT, BTN_NONE, BTN_VOL_UP, BTN_VOL_DOWN, BTN_COUNT };
#define KEYBOARD_LAYOUTS 9
typedef struct {
    bool home_player, bottom_player, detailed, flow_all, flow_artist, day, playing;
    bool flow_immersive; /* Cover Flow with the covers alone: no names, no letter or decade (D192) */
    bool flow_slider;    /* and a slider along its foot, to go through the albums quickly (D413) */
    bool black; /* of the two dark themes, Night and not Oasis Core (D94) */
    bool theme_auto; /* the theme by the clock: Day from 7:00 to 19:00, Oasis Core outside them (D282) */
    int wall_every;  /* seconds between the cover wall's changes, 0 Automatic: 5 s (D284) */
    bool flow_own_shape; /* a cover that isn't square keeps its shape in Sleeves (D449) */
    bool hide_bars;   /* the heading and the player bar fold away as a list for finding music is scrolled down (D448) */
    bool album_color; /* Now Playing and the bottom bar take the album's color (D96) */
    bool pins_tip_gone; /* the tip on Home about pinning, learned or sent away (D100) */
    bool log_to_card; /* the log kept on the card too, for finding faults (D115) */
    bool home_wall; /* Home as a list beside a wall of covers (D102); else sections_tiles says */
    bool music_tiles, music_counts, reduced_motion, next_bar, darwin_card;
    bool album_unshuffles, skip_stays_paused; /* D128 */
    bool color_pages;  /* the playing album's color behind the pages for finding music too (D444); Now Playing's is album_color */
    bool track_opens;  /* a track tapped to play it in a list goes to Now Playing; off, the page stays (D443) */
    bool volume_touch; /* the volume bar moves by a finger as well as the wheel (D132) */
    bool quick_foot;   /* Home and Close as wide buttons at the pull-down's foot, not icons in its heading (D391) */
    bool keys_select;  /* Pocket: the skip keys move a selection over a list, Play opens it (D258) */
    bool rg_measure;   /* replay gain measured while charging, for tracks with none (D148); off unless turned on (D378) */
    bool rg_files;     /* and written into FLAC and MP3 files (D149) */
    bool backup_library, backup_daily; /* backups with the library, and one made each day (D153) */
    bool playlist_files; /* playlists kept in step with .m3u files on the card, both ways (D154) */
    bool files_own;      /* Oasis's own folders listed in Files (D371) */
    bool files_extras;   /* lyrics and pictures listed in Files (D406) */
    int quick[QUICK_MAX], quick_count; /* the pull-down's tiles, in the user's order (D84) */
    int prefs_version; /* the settings file's version as read, 0 with none (D167) */
    bool artist_counts;  /* artists say how many albums they have */
    bool artists_covers; /* Artists and All artists as covers side by side, not a list (D446) */
    bool albums_covers;  /* and Albums and Recently added */
    int cover_columns;   /* how many side by side: 2, 3 or 4, 0 Automatic */
    bool artist_covers;  /* an artist's albums as covers too (D447); flow_artist, before it, as Sleeves */
    bool artist_head;    /* their page begins with a cover, the name, the counts, Play and Shuffle; off, as it was */
    bool artist_choice;  /* and has List, Covers and Sleeves above the albums */
    bool song_album_artist; /* Same song check: by album artist, not artist (D461) */
    bool artists_all;    /* the Artists page lists everyone named on the tracks, as All artists does, not album artists (D269) */
    bool album_genre;    /* a detailed album page names the genre */
    bool album_year;     /* album rows say the year (D64) */
    bool pins_list;      /* Home's pins as rows, not tiles (D66) */
    bool sections_tiles; /* Home's sections as tiles, not rows */
    int battery_view;    /* BATTERY_*: what the status line shows of the battery (D66) */
    int wall_menu;       /* MENU_* */
    /* Audiobooks (D67): the speed (in thousandths), the two skips (seconds),
     * and a few seconds back when a paused book plays again. */
    int book_speed, book_back, book_ahead;
    int book_rewind; /* that rewind: 0 off, 3, 5 or 10 seconds (D430) */
    /* Podcasts' own (D68): listened to otherwise, so set apart. */
    int episode_speed, episode_back, episode_ahead;
    int episode_rewind;
    bool track_numbers;  /* an album page numbers its tracks, as tagged */
    bool queue_numbers;  /* Up next says each track's place in the queue (D429) */
    bool track_lengths;  /* and track lists, album pages and Up next how long each is */
    int long_names;      /* NAMES_*: a name too long for its row */
    int disc_view;       /* DISCS_*: an album of more than one disc as one list, or a disc at a time */
    bool standby;        /* the player sleeps after a while dark with nothing playing (D51) */
    bool dark_lock;      /* with the screen dark, the chosen buttons do nothing (D52) */
    int dark_lock_buttons; /* LOCK_*: which */
    bool charge_limit;   /* the charge ends at about 80 %: the PMIC's 4.20 V cap (D54) */
    bool charge_slow;    /* charged at 500 mA */
    bool dac_charge;     /* the battery charges while the player is a USB DAC, as it starts (D513) */
    int led_mode;        /* LED_* */
    int auto_off_minutes; /* left alone and silent, then off; 0 never (D114) */
    bool scan_auto;      /* a session starts by looking for changes on the card (D60) */
    bool scan_retagged;  /* and that reads files whose time changed (retagged ones) */
    bool wifi_sync;      /* the card served to Oasis Core on a computer over Wi-Fi (D297): off at first */
    int update_online;   /* Over Wi-Fi, the player's own update (D339): ONLINE_AUTO_*, Check and download at first */
    bool music_chosen;   /* the folders music is read from are the listener's (D111), not the music folder (D321) */
    int album_order; /* ORDER_YEAR_UP, ORDER_YEAR_DOWN, ORDER_AZ (lib.h) */
    int screen_off;  /* seconds without a touch or a key before the screen goes dark; 0 never */
    bool screen_off_minutes; /* the delay is set in minutes rather than seconds */
    int playlist_order; /* PLAYLIST_ORDER_* (lib.h) */
    int fn_action;  /* FnAction: what a slide of the Fn slider does */
    /* What else is the owner's to choose (D117): the Fn slider held, each button under the knob,
     * and one of them pressed twice. double_button is BTN_NONE when that is off. */
    int fn_held;
    int button_action[BTN_COUNT];
    int double_button, double_action;
    int keyboard; /* a layout of the on-screen keyboard */
    bool saver, saver_pictures; /* the screensaver when the screen wakes; the card's pictures, not the album (D118) */
    char language[8]; /* a code in words_tables.inc, "" for English (D119) */
    bool flipped;          /* the picture and the touch turned through 180 degrees */
    bool large_text;       /* every size of type a step larger */
    bool large_controls;   /* Now Playing's buttons and seek bar a size up, and more reach to small buttons (D145) */
    bool immersive;        /* Now Playing with the art, the track, its place and the controls, nothing else (D174) */
    bool status_volume;    /* the volume at the left of the status line (D146) */
    bool status_time;      /* the time in the middle of the status line (D146) */
    int preview_brightness, preview_gain;
    bool favorite[TRACK_COUNT];
    int home[NAV_COUNT], home_count, music[NAV_COUNT], music_count;
    Item pins[PIN_MAX];
    int pin_count;
    Playlist playlists[PLAYLIST_COUNT];
    Entry queue[QUEUE_MAX];
    int queue_count, current, elapsed;
    unsigned next_key;
} Model;
extern const Album library[ALBUM_COUNT];
extern const Track tracks[TRACK_COUNT];
extern const char *const artist_names[ARTIST_COUNT], *const playlist_names[PLAYLIST_COUNT];
extern const char *const nav_names[NAV_COUNT];
void model_init(Model *m);
bool item_valid(Item item);
const char *item_title(Item item);
int item_album(Item item);
int selection(const Model *m, Item item, int *ids);
int pin_index(const Model *m, Item item);
bool toggle_pin(Model *m, Item item);
int enqueue(Model *m, Item item, bool next);
void play_item(Model *m, Item item, int index);
void queue_move(Model *m, int from, int to);
void queue_remove(Model *m, int index);
void queue_insert(Model *m, int track, int index); /* one put back where it was (D429) */
int playlist_add(Model *m, int playlist, Item item);
void advance(Model *m, int direction);
#endif
