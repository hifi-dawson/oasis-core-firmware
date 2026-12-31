#ifndef OASIS_LIB_H
#define OASIS_LIB_H
/* What the UI asks about music and how it drives playback, whichever library
 * is behind it: the demonstration fixture (offscreen tests, the Zig build), or
 * the card's library through Sonix's backend (the session build).
 *
 * Every album, artist, track and playlist the UI sees is an Item with a small
 * integer id. The demo ids are the fixture's array indexes. Sonix ids are
 * handed out as rows are read and stay valid for the whole run. */
#include <stdbool.h>
#include <stddef.h>
#include "lvgl/lvgl.h"
#include "model.h"
#include "playlist_art.h"
#include "lib_tools.h"

/* The number a playlist's chosen picture goes by where an album's would (D267): album_of gives it, and cover,
 * cover_release and cover_none take it. Past any album a library can have. */
#define LIB_ART_PLAYLIST 0x10000000
#define LIB_ART_IS_PLAYLIST(album) ((album) >= LIB_ART_PLAYLIST)
/* And the one a song of no album has its own picture by (D469), the track's id added: song_art and file_album give it, and
 * cover and the rest take it. album_of does not, as there is no album to open or to name. */
#define LIB_ART_SONG 0x08000000
#define LIB_ART_IS_SONG(album) ((album) >= LIB_ART_SONG && (album) < LIB_ART_PLAYLIST)
/* A stand-in for a large cover (D453): cover_cached asked for this much over a size gives the largest cover the card's
 * cache has of every album, stretched to that size, soon and whatever else is being made. Let go by the same number. */
#define LIB_COVER_SOON 10000
/* A picture being made for a playlist. DONE and FAILED are said once. */
enum { PLAYLIST_ART_IDLE, PLAYLIST_ART_WORKING, PLAYLIST_ART_DONE, PLAYLIST_ART_FAILED };

typedef enum {
    LIST_ALBUMS,        /* all albums, or one artist's (owner = artist id) */
    LIST_ARTISTS,       /* album artists */
    LIST_TRACKS,        /* every track */
    LIST_ALBUM_TRACKS,  /* owner = album id, in disc order */
    LIST_FAVORITES,     /* tracks */
    LIST_PLAYLISTS,     /* playlists */
    LIST_PLAYLIST_TRACKS, /* owner = playlist id */
    LIST_ALL_ARTISTS,   /* everyone credited on a track, guests too (D113) */
    LIST_GENRES,
    LIST_GENRE_ALBUMS,  /* owner = genre id */
    LIST_MOST_PLAYED,   /* tracks, the most played first */
    LIST_HISTORY,       /* tracks, the last heard first */
    /* What the search text (search below) finds, in list order. */
    LIST_SEARCH_ARTISTS,
    LIST_SEARCH_ALBUMS,
    LIST_SEARCH_TRACKS,
    LIST_SEARCH_PLAYLISTS,
    /* Audiobooks (D67), as ITEM_BOOK: owner BOOKS_*, or an author's or a
     * series' place in book_names(). */
    LIST_BOOKS,
    LIST_AUTHOR_BOOKS,
    LIST_SERIES_BOOKS,
    /* Podcasts from the card (D68): the shows (ITEM_SHOW), and episodes
     * (ITEM_EPISODE): one show's (owner), the newest of all, or those begun
     * and not finished, last heard first. */
    LIST_SHOWS,
    LIST_EPISODES,
    LIST_EPISODES_LATEST,
    LIST_EPISODES_STARTED,
    LIST_RECENT_ALBUMS, /* every album, the newest on the card first by its first file, whatever order Albums is in (D323) */
    LIST_ARTIST_TRACKS, /* owner = artist id: what play() of the artist plays, counted for their page (D447) */
    LIST_GENRE_TRACKS /* owner = genre id: the tracks of that genre and no others on its albums, each record in turn (D493) */
} ListKind;
#define LIST_IS_BOOKS(kind) ((kind) >= LIST_BOOKS && (kind) <= LIST_SERIES_BOOKS)
#define LIST_IS_PODCASTS(kind) ((kind) >= LIST_SHOWS && (kind) <= LIST_EPISODES_STARTED)
/* An episode (D68): its show, its file's date, and where the listener is. */
/* The equalizers (D78): the ten bands of the graphic one and of MSEB. */
enum { SOUND_EQ, SOUND_MSEB, SOUND_PARAM, SOUND_KINDS };
#define SOUND_BANDS 10
#define SOUND_PRESET_NAME 104 /* the engine takes names up to 100 */
/* What reading a graphic preset's file changed (D363): a value rounded to whole dB, points left out, bands held to 12 dB. */
enum { SOUND_READ_ROUNDED = 1, SOUND_READ_LEFT_OUT = 2, SOUND_READ_CLAMPED = 4 };
#define SOUND_PRESETS_MAX 64
typedef struct {
    bool enabled;
    int value[SOUND_BANDS];
    int min, max;
    int range;                      /* MSEB's travel: 20, 40 or 100 */
    int headroom_tenths;            /* what the chain does to the level, in tenths of a dB */
    char preset[SOUND_PRESET_NAME]; /* the built-in curve the bands match, or "" */
    char label[SOUND_BANDS][24];
} SoundState;
/* A picture from the card (D82), read off the interface thread: asking starts it. */
enum { FILE_PICTURE_LOOKING, FILE_PICTURE_NONE, FILE_PICTURE_SHOWN };
/* The words of the track playing (D81), found off the interface thread: asking
 * starts the looking, and stamp moves whenever there is something new to draw. */
enum { LYRICS_LOOKING, LYRICS_NONE, LYRICS_FOUND };
typedef struct {
    int ms; /* when it is sung, -1 when the words are not timed */
    const char *text; /* may be empty: a pause between verses */
} LyricLine;
typedef struct {
    int state;
    int stamp;
    const LyricLine *lines;
    int count;
    bool synced;
} LyricsView;
/* The parametric equalizer (D79): its ten filters, gain and pre-gain in tenths
 * of a dB, Q in hundredths. The limits and kinds are the engine's. */
#define PARAM_BANDS 10
#define PARAM_FREQ_MIN 20
#define PARAM_FREQ_MAX 20000
#define PARAM_GAIN_MIN (-150)
#define PARAM_GAIN_MAX 150
#define PARAM_Q_MIN 10
#define PARAM_Q_MAX 1000
#define PARAM_PREAMP_MIN (-150)
#define PARAM_PREAMP_MAX 60
enum { PARAM_PEAK, PARAM_LOW_SHELF, PARAM_HIGH_SHELF, PARAM_LOW_PASS, PARAM_HIGH_PASS, PARAM_KINDS };
typedef struct {
    bool on;
    int type, freq, gain_tenths, q_cent;
} ParamBand;
typedef struct {
    bool enabled;
    int preamp_tenths;
    ParamBand band[PARAM_BANDS];
} ParamState;
typedef struct {
    int show;
    long date;           /* unix time */
    int left_at, length; /* seconds; a length is known once it has played */
    bool started, played;
    bool video; /* D334: a video file with a picture, of which the player plays the sound; its row has the video mark */
} EpisodeInfo;
/* Which books LIST_BOOKS holds: all by title, the ones begun and not finished
 * (last heard first), or the finished (last finished first). */
enum { BOOKS_ALL, BOOKS_STARTED, BOOKS_FINISHED };
enum { BOOK_AUTHORS, BOOK_SERIES };
#define BOOK_NAME 128
/* A book: who wrote it, and where the listener is in it. */
typedef struct {
    char author[BOOK_NAME];
    bool started, finished;
    int parts, part; /* a book in several files: how many, and the one it was left in (0 on) */
    int left_at;     /* seconds into that file */
    char summary[700];
} BookInfo;
/* The book playing now, if one is. A chapter is a mark in the file; a book of
 * several files has parts instead (or both). */
typedef struct {
    int book;                    /* -1: what plays is not a book */
    int episode;                 /* -1: nor a podcast's episode (D68) */
    int chapters, chapter;       /* -1: no chapter */
    char chapter_title[BOOK_NAME];
    int chapter_start, chapter_end; /* seconds in the file; end is the file's length for the last */
    int parts, part;
} BookNow;

#define LIB_INDEX_SLOTS 28 /* '#', A-Z, and everything past Z */
enum { REPEAT_OFF, REPEAT_ALL, REPEAT_ONE };
/* How album lists are ordered: by year, oldest or newest first; by name, A-Z or Z-A; by artist, A-Z or Z-A
 * (D191). The settings file keeps these numbers. */
enum { ORDER_YEAR_UP, ORDER_YEAR_DOWN, ORDER_AZ, ORDER_ZA, ORDER_ARTIST_AZ, ORDER_ARTIST_ZA,
       ORDER_ADDED, /* Recently added: newest first, a record as new as its newest file (D288) */
       ALBUM_ORDERS };
/* Whether the order runs by year, and whether it is read backwards (Z to A). */
#define ORDER_BY_YEAR(o) ((o) == ORDER_YEAR_UP || (o) == ORDER_YEAR_DOWN)
#define ORDER_BACKWARDS(o) ((o) == ORDER_ZA || (o) == ORDER_ARTIST_ZA)
/* No letters beside the list: by year (it has decades) or by when added (D288). */
#define ORDER_UNLETTERED(o) (ORDER_BY_YEAR(o) || (o) == ORDER_ADDED)
#define LIB_PREAMP_MOST 120 /* the replay gain pre-amp's reach, tenths of a dB (D287) */
/* The order of the playlists list. */
enum {
    PLAYLIST_ORDER_AZ,
    PLAYLIST_ORDER_ZA,
    PLAYLIST_ORDER_CREATED_NEW,
    PLAYLIST_ORDER_CREATED_OLD,
    PLAYLIST_ORDER_MODIFIED_NEW,
    PLAYLIST_ORDER_MODIFIED_OLD,
    PLAYLIST_ORDER_MANUAL,
    PLAYLIST_ORDERS
};
/* Darwin, the RS2 II's converter (Sonix's darwin.h): eleven filters, NOS,
 * three gains, four DSD gains, and the harmonic controller. */
#define DARWIN_FILTERS 11
#define DARWIN_GAINS 3
#define DARWIN_DSD_GAINS 4
#define DARWIN_HARMONIC_TOP 255
typedef struct {
    int filter, gain, dsd_gain, harmonic_level;
    bool nos, harmonic;
} DarwinState;
/* A converter with its own codec's controls instead (Sonix's alsa-controls.h): the R1's CS43131,
 * with four filters, NOS, low and high gain, and DSD compensation off or +1 to +6 dB; the AP80 Pro
 * Max's ES9219C (D180), with two filters, no NOS, the same gain and compensation, and a 4.4 mm jack. */
#define DAC_FILTERS 4
#define DAC_DSD_GAINS 7
typedef struct {
    int filter, dsd_gain; /* dsd_gain: 0 off, then 1 to 6 dB */
    bool nos, high_gain;
    int filters;            /* how many filters this converter has: DAC_FILTERS, 2 on the ES9219C, 8 on the ES9069Q */
    bool has_nos, balanced; /* a NOS switch; a 4.4 mm jack beside the 3.5 mm one */
    bool has_dsd_gain;      /* DSD's compensation: not on the M1 Plus's ES9069Q, where Sonix leaves it off (D208) */
    bool cs43198;           /* the R3 Pro II's pair of CS43198 (D236): the R1's four filters and NOS, both sockets */
    /* The Surfans F28's ES9018K2M (D261): two filters, fast and slow roll-off, all its driver offers; Low and High gain,
     * which are two of HiBy's volume tables (D265); no NOS and no DSD compensation (its DSD goes to it as PCM, D277). */
    bool es9018k2m;
} DacState;

/* Scanning the card (D60): the whole card from scratch, chosen folders read
 * again (any depth, as paths from the card's root), or the changes since the
 * library was last brought up to date. */
enum { SCAN_CARD, SCAN_FOLDERS, SCAN_CHANGES, SCAN_BOOKS /* the card's Audiobooks folder (D67) */,
       SCAN_ORGANIZE /* the library filed again under its settings, if they changed (D116) */ };
/* The card's three folders at its top (D321), as card_top's which. */
enum { LIB_TOP_MUSIC, LIB_TOP_BOOKS, LIB_TOP_PODCASTS, LIB_TOPS };
/* How the library is filed and shown (D116). */
enum { LIB_ORG_SPLIT_ARTISTS, LIB_ORG_SPLIT_ALBUM_ARTISTS, LIB_ORG_SPLIT_GENRES, LIB_ORG_JOIN_ALBUMS, LIB_ORG_TRACK_ARTIST, LIB_ORG_SKIP_ARTICLES,
       LIB_ORG_PINYIN /* D498 */, LIB_ORGS };
#define LIB_FOLDER_NAME 128
enum { BOOT_LOGO_IDLE, BOOT_LOGO_WORKING, BOOT_LOGO_MADE, BOOT_LOGO_FAILED };
#define LIB_BOOT_LOGO_OASIS "Oasis Core" /* no card's picture is called this: those have a JPEG's or PNG's ending */
/* The outputs a volume limit is kept for (D114), in the backend's order. */
enum { LIB_OUTPUT_PHONES, LIB_OUTPUT_BALANCED, LIB_OUTPUT_USB, LIB_OUTPUTS };
#define LIB_LIMIT_LEAST 10
/* The stock player's other Play settings (D168), in the backend's own settings: PLAY_GAPLESS and PLAY_RESUME are
 * 0 or 1; PLAY_CROSSFADE is 0 for off, else its seconds (1 to 12); PLAY_START_VOLUME is 0 for the level last used,
 * else the percent a start of Oasis on its own sets. */
/* PLAY_DRE: the R1's CS43131 (D170) and the R3 Pro II's CS43198 (D236), 1 on, 0 off, -1 with no such converter; PLAY_DSD_PCM: DSD to the wired
 * outputs as PCM, 0 as DoP (D170); PLAY_DSD_SENT: how this one really goes, as PCM (1) too where the output cannot have
 * DoP (D483). */
/* PLAY_LINEOUT: the jack at the fixed line level (D193), 1 on, 0 off; never kept, as SonixOS keeps it neither.
 * PLAY_LINEOUT_BLOCK: what stops it going on now, 0 nothing (the 3.5 mm socket in use), 1 nothing in the jack,
 * 2 the sound on Bluetooth, 3 the 4.4 mm socket in use, which only a player whose stock offers it allows, 4 the sound on
 * USB-C. PLAY_REMOTE: the buttons on the headphones' cable (D390), 1 on, as it is until turned off, 0 off, -1 on a player that
 * cannot read them. PLAY_SHUFFLE_ALBUMS (D407): when an album or a Files folder ends, another at random, 1 on, 0 off
 * (as it is until turned on), -1 where the engine has none; the engine's own key, kept as gapless is. PLAY_NEXT_IN_ORDER
 * (D450): the next in the Album order, or the next folder, in the same way; turning either on turns the other off.
 * PLAY_DIGITAL_OUT (D494): the sound out of the 3.5 mm socket as coaxial S/PDIF, 1 on, 0 off (as it is until turned on),
 * -1 on a player without; kept over a start, as Shanling keeps it, and whatever is plugged in or the sound goes to. */
enum { PLAY_GAPLESS, PLAY_CROSSFADE, PLAY_RESUME, PLAY_START_VOLUME, PLAY_DRE, PLAY_DSD_PCM, PLAY_LINEOUT, PLAY_LINEOUT_BLOCK,
       PLAY_REMOTE, PLAY_SHUFFLE_ALBUMS, PLAY_NEXT_IN_ORDER, PLAY_DSD_SENT, PLAY_DIGITAL_OUT, PLAY_SETTINGS };
#define LIB_BALANCE_MOST 200 /* tenths of a dB */
/* What a track's file says about it, a line at a time (D113). */
#define LIB_DETAILS_MAX 16
typedef struct {
    char name[24];
    char value[300];
} LibDetail;
typedef struct {
    bool running;     /* a run is under way */
    int kind;         /* the run under way, or the last one */
    int found;        /* a card scan: tracks written so far */
    int total;        /* a card scan: what it should come to, near enough; 0 until counted (D90) */
    char folder[200]; /* being read now, from the card's root */
    /* The last run that ended: whether it went to the end, what it changed
     * (a card scan: added is every track), and how long it took. */
    bool ended, stopped;
    int added, removed, updated;
    unsigned ms;
    int runs;   /* how many have ended: the UI tells of each once */
    int tracks; /* in the library now */
    /* Covers made ahead of time (D60), so a list never waits for its first
     * decode: albums done of all; total 0 while the pass has not started.
     * Making: a pass is making them now, rather than finding them made (D281). */
    int art_done, art_total;
    bool art_making;
} LibScan;

/* Replay gain measured on the player (D148, D149). on: measured by itself while charging; files: the
 * figures written into FLAC and MP3 files too. known: a look at the whole library has finished, and the
 * counts are its: missing, tracks with no replay gain at all; measured, those Oasis has figures for;
 * silent, those it could not measure; left, tracks still to measure in what is under way; to_write,
 * figures not yet in their files. low_battery: a rescan waiting for a charge. */
enum { LIB_RG_NONE, LIB_RG_MISSING, LIB_RG_EVERYTHING };
typedef struct {
    bool on, files, charging, looking, measuring, writing, known, low_battery;
    int rescan; /* LIB_RG_*: the one under way */
    int tracks, missing, measured, silent, left, to_write;
} LibRg;

/* Statistics and Duplicates (D291), worked out on a thread from the library as it is now: asking starts the work
 * when it has not been done since the library last changed. Working, the counts may be there (state WORKING with
 * stats.tracks set) while the files are still being looked for. */
enum { LIB_TOOLS_WORKING, LIB_TOOLS_DONE, LIB_TOOLS_FAILED };
typedef struct {
    int state;
    ToolsStats stats;
} LibStats;
/* A copy of a track that is in the library more than once. */
typedef struct {
    int track;        /* -1: no longer on the card */
    char format[48];  /* "FLAC · 24-bit · 96 kHz" */
    char where[300];  /* its folder and name, from the card's root */
    long long bytes;
} LibCopy;

/* A .m3u file on the card that can be read in as a playlist (D154). */
enum { LIB_M3U_CARD, LIB_M3U_PLAYLIST_FOLDER, LIB_M3U_STOCK };
typedef struct {
    char name[96];  /* what it would be called */
    char path[400];
    int where;      /* LIB_M3U_* */
    bool exists;    /* a playlist has that name: reading it in replaces it */
} LibImportable;

/* An add waiting to be asked about (D461): how many tracks are not in the playlist themselves, and how many of those are
 * songs it has from other albums. The title is the first track's, the album that of the one there; either may be empty. */
typedef struct {
    char playlist[64], title[200], album[200];
    int count, same;
} SongAsk;
enum { SONGS_CANCEL, SONGS_NEW, SONGS_ALL }; /* add nothing; only those whose song isn't there; every one */
typedef struct {
    const char *name;
    /* Library */
    int (*count)(ListKind kind, int owner);
    int (*at)(ListKind kind, int owner, int position); /* -1 past the end */
    bool (*index)(ListKind kind, int owner, int counts[LIB_INDEX_SLOTS]);
    /* The letter a name is filed under on the strip: 'A'..'Z', '#' for digits and marks, and past 'Z' for
     * other alphabets; "The Beatles" under B, as the library sorts it (D191). */
    char (*letter)(const char *name);
    void (*album_order)(int order); /* for every album list from now on */
    /* The text the LIST_SEARCH_ lists match: any part of a name, case (and on
     * the card, accents) aside. "" empties them. */
    void (*search)(const char *text);
    /* True while a search is still being worked out (the lists then read as
     * empty); poll() reports the change when it is done. NULL: never busy. */
    bool (*search_busy)(void);
    /* True once each time new results have come in since it was last asked. */
    bool (*search_changed)(void);
    void (*playlist_order)(int order); /* PLAYLIST_ORDER_*, for the playlists list */
    /* In the hand-made order: moves the playlist at one place of the list to another. */
    bool (*playlist_move)(int from, int to);
    const char *(*title)(Item item);
    /* A key for an item that means the same next run (for pins), and back.
     * item_from_key gives -1 when the library no longer has it. */
    bool (*item_key)(Item item, char *out, size_t size);
    int (*item_from_key)(ItemType type, const char *key);
    void (*subtitle)(Item item, char *out, size_t size);
    int (*album_of)(Item item); /* -1 when there is none */
    int (*song_art)(int track); /* for a song of no album, what its own picture goes by: LIB_ART_SONG and its id; else -1 (D469) */
    int (*artist_of)(Item item);
    /* The lines under an album's name: year and genre (genre false: the year
     * alone), then its tracks and format. */
    void (*album_details)(int album, bool genre, char *out, size_t size);
    /* The year an album is filed under in the Albums list by year (the latest
     * its tracks carry); 0 undated, or not known yet (D64). */
    int (*album_year)(int album);
    /* Where the track at a place of an album's list sits on the record, as
     * tagged: its disc (1 without a disc tag) and number (0 without one). */
    void (*track_place)(int album, int position, int *disc, int *number);
    /* How long a track is, in seconds, at once (D429): 0 where its file does not say, below 0 while it is not read yet;
     * lengths_came says when some have been since. */
    int (*track_seconds)(int track);
    bool (*lengths_came)(void);
    /* How many albums each year has, years ascending, the undated left out
     * (D50). 0 until the library has been counted (the subtitles then say so). */
    int (*album_years)(int *years, int *counts, int max);
    /* Darwin: false when there is none to control. The demo's is a preview. */
    /* The equalizers (D78). sound is false where there are none. A band moved is
     * heard at once where the engine allows it and kept at sound_commit. Built-in
     * curves are the graphic one's alone; the rest are the user's, by name. */
    bool (*sound)(int kind, SoundState *out);
    void (*sound_enable)(int kind, bool on);
    void (*sound_band)(int kind, int band, int value);
    void (*sound_commit)(int kind);
    void (*sound_reset)(int kind);
    void (*sound_range)(int range);
    const char *(*sound_builtin)(int index); /* its name, NULL past the last */
    bool (*sound_builtin_apply)(int index);
    int (*sound_presets)(int kind, char (*names)[SOUND_PRESET_NAME], int max);
    bool (*sound_preset_load)(int kind, const char *name, int *ignored); /* ignored: filters a file had that could not come along */
    bool (*sound_preset_save)(int kind, const char *name);
    bool (*sound_preset_delete)(int kind, const char *name);
    /* A parametric preset whose file has filters it can't all play (D362): more than its ten, or ones it has no
     * shape for. used: those it plays; total: the file's. False when it plays all of them, or can't be read. */
    bool (*sound_preset_filters)(const char *name, int *used, int *total);
    /* A graphic preset's file (D363), read at the Equalizer's whole dB: what the reading changed, SOUND_READ_*, 0 for
     * nothing (or a file that can't be read). The file is never rewritten. */
    int (*sound_preset_graphic)(const char *name);
    /* The parametric one (D79), which also goes by sound's switch, reset and
     * presets. Each set is a write of the settings file. The response is the
     * whole chain's at one frequency, in tenths of a dB. */
    /* The card as files (D82): where it is, a folder's audio to play from a place
     * in it, and a picture fitted to a box. Reading a folder is files.c's. */
    const char *(*files_root)(void);
    /* The second card (D411), read with the first's: where it is, "" with none in. And whether songs of one that is not
     * in are waiting for it, as their pins do. */
    const char *(*second_root)(void);
    bool (*second_waiting)(void);
    bool (*file_play)(const char *folder, const char *const *names, int count, int place);
    /* Songs ticked in Files (D497), by path and in their order, in the library or not: queued, or added to a playlist.
     * They count as enqueue_items and playlist_add_items do; what the player can't play is passed over. */
    int (*files_enqueue)(const char *const *paths, int count, bool next);
    int (*files_to_playlist)(int playlist, const char *const *paths, int count);
    int (*file_picture)(const char *path, int w, int h, const lv_image_dsc_t **out);
    /* The album a file on the card is filed under in the music library (D406), as album_of gives it for its track, or
     * song_art for a song of none (D469); -1 when the library does not know the file. A look in the library's index, never
     * a read of the file. */
    int (*file_album)(const char *path);
    /* Files moved or deleted a song or a folder (D229), from and to as full paths on the card, to NULL for a delete:
     * what the library keeps by a song's path follows it. How many entries changed. */
    int (*files_paths_moved)(const char *from, const char *to);
    /* The Podcast folder, or something in it (D280): its episodes are their own index's, which files_paths_moved
     * brings up to date, and no music scan reads it. */
    bool (*files_podcast)(const char *path);
    void (*file_picture_release)(void);
    void (*lyrics)(LyricsView *out);
    int (*lyrics_at)(int ms);  /* the line being sung, -1 before the first or when untimed */
    int (*position_ms)(void);
    void (*param)(ParamState *out);
    void (*param_band)(int band, const ParamBand *set);
    void (*param_band_reset)(int band);
    void (*param_preamp)(int tenths);
    int (*param_response)(int freq);
    bool (*darwin)(DarwinState *out);
    void (*set_darwin)(const DarwinState *d); /* applies what differs */
    const char *(*darwin_filter_name)(int index);
    bool (*dac)(DacState *out);         /* false where there is none: Darwin's player, the plain demo */
    void (*set_dac)(const DacState *d); /* applies what differs, and keeps it */
    bool (*favorite)(int track);
    bool (*set_favorite)(int track, bool on);
    /* Star ratings (D290): 0 none, 1 to 5. */
    int (*rating)(int track);
    bool (*set_rating)(int track, int stars);
    /* Playlists: add an item's tracks (those not there yet), or make a new one.
     * Adding may finish later; the backend says when through a notice. Returns
     * tracks added (or queued to add), -1 when it cannot; create gives an id or -1. */
    int (*playlist_add)(int playlist, Item item);
    int (*playlist_create)(const char *name);
    /* Editing one (D41). Rename gives the playlist's id under its new name, or
     * -1 when the name is taken or unusable; the others say whether it worked.
     * Places are counted as the playlist's track list shows them. */
    int (*playlist_rename)(int playlist, const char *name);
    bool (*playlist_delete)(int playlist);
    bool (*playlist_remove)(int playlist, int place);
    bool (*playlist_move_track)(int playlist, int from, int to);
    /* A selection at once (D155), in its order: added to a playlist, or a playlist's places (as its
     * track list shows them) taken out together. Counts as playlist_add does; how many went. */
    int (*playlist_add_items)(int playlist, const Item *items, int count);
    int (*playlist_remove_places)(int playlist, const int *places, int count);
    /* Same song check (D461): an add whose playlist has some of its songs from other albums waits to be asked about,
     * nothing added yet. _ask gives the one waiting, false for none (out may be NULL); _answer takes SONGS_*, false
     * when the tracks could not be added. */
    bool (*playlist_ask)(SongAsk *out);
    bool (*playlist_answer)(int how);
    /* What it shows beside its name (D267), which album_of follows: PLAYLIST_COVER_*. _set is for none or the first
     * track's. _pick starts making a picture from a JPEG or PNG on the card, false if one is being made already;
     * _state says how that is going, and takes the finished picture in, on the interface's thread. */
    int (*playlist_cover)(int playlist);
    void (*playlist_cover_set)(int playlist, int kind);
    bool (*playlist_cover_pick)(int playlist, const char *path);
    int (*playlist_cover_state)(void);
    /* Covers: NULL while one is being made or when there is none; the UI
     * draws a placeholder and asks again when lib_covers_changed() fires. */
    const lv_image_dsc_t *(*cover)(int album, int size);
    void (*cover_release)(int album, int size);
    bool (*cover_none)(int album, int size); /* looked, and there is none: nothing will come of waiting */
    /* As cover, let go with cover_release, but made from the card's cache of covers alone (D406): never a decode of a
     * music file's picture. One not in the cache is not a failure: cover_none stays false, nothing is said when it is
     * missed, and asked again later it is looked for again. */
    const lv_image_dsc_t *(*cover_cached)(int album, int size);
    /* No cover that something holds is still to be made: the time to ask for one ahead of its need (D453). */
    bool (*covers_quiet)(void);
    /* Sleeves (D418): every album of the whole library in the order its list has now, read behind the screen, and the
     * cover of each kept packed on the card, to draw until its own is here. flow_ready asks for both, the covers from
     * `here` outwards; false while they cannot be begun (a scan), so ask again. flow_album is the album at a place of a
     * list of `count`, -1 while that is not known. cover_packed is its cover as flow_pack packs it, good for the frame
     * being drawn, NULL while there is none; packed_coming has those of the next frame read meanwhile, not waited for. */
    bool (*flow_ready)(int here);
    int (*flow_album)(int position, int count);
    const uint8_t *(*cover_packed)(int album, int *w, int *h); /* and the shape it was: square, but with lib_flow_own */
    void (*packed_coming)(const int *albums, int n);
    /* Playback */
    bool (*playing)(void);
    int (*queue_count)(void);
    int (*queue_track)(int index);
    int (*queue_current)(void);
    int (*now_track)(void); /* -1 when nothing is loaded */
    int (*elapsed)(void);
    int (*duration)(void);
    void (*format)(char *out, size_t size); /* "FLAC · 24-bit · 96 kHz", "" when unknown */
    bool (*now_mqa)(void); /* the track loaded is MQA by its tags (D423): nothing about whether it is unfolded */
    /* Where the queue came from: kind is "Album", "Playlist", "Artist"... */
    void (*playing_from)(char *kind, size_t kind_size, char *title, size_t title_size);
    /* Shuffle on or off, repeat REPEAT_OFF/ALL/ONE. */
    void (*modes)(bool *shuffle, int *repeat);
    void (*set_modes)(bool shuffle, int repeat);
    bool (*play)(Item item, int index);     /* an album, playlist or track */
    bool (*play_list)(ListKind kind, int owner, int position); /* a page's list from a row */
    /* Play a random album (D407): one album of a list of them at random, never the one playing, from its first track in
     * order, Shuffle off; kind LIST_ALBUMS (owner -1 every album, else the artist's) or LIST_GENRE_ALBUMS. With Shuffle
     * albums on, the albums after it come from the same list. False when refused or the list has none. */
    bool (*play_random_album)(ListKind kind, int owner);
    bool (*toggle)(void); /* false when refused (DAC mode, D400) or there is nothing to play or pause */
    void (*step)(int direction);
    /* Whether Previous now starts the track again: more than 3 seconds in, by where it really is (D426). */
    bool (*previous_again)(void);
    void (*seek)(int seconds);
    int (*enqueue)(Item item, bool next);
    /* And played as the whole queue, or queued, one after another (D155). */
    bool (*play_items)(const Item *items, int count);
    int (*enqueue_items)(const Item *items, int count, bool next);
    bool (*queue_select)(int index); /* false when refused (DAC mode, D400) or not there */
    void (*queue_move)(int from, int to);
    void (*queue_remove)(int index);
    void (*queue_insert)(int track, int index); /* one put back where it was; what plays goes on (D429) */
    int (*queue_clear_upcoming)(void); /* everything after the current track; how many went */
    /* Called once per UI loop; true when what is playing or its state changed. */
    bool (*poll)(unsigned seconds_left);
    /* Scanning (D60). Starts a run (folders only for SCAN_FOLDERS); false when
     * one is under way or there is no library to bring up to date. A run that
     * ends sets lib_library_changed when the library is not what it was. */
    bool (*scan)(int kind, const char *const *folders, int count);
    void (*scan_stop)(void);
    void (*scan_state)(LibScan *out);
    /* Whether a look for changes also reads files whose time has changed
     * (retagged ones): one look at every file, so a little slower. */
    void (*scan_retagged)(bool on);
    /* The folders inside one on the card ("" for the card itself), sorted, at
     * most max; for choosing which to read again. */
    int (*folders)(const char *path, char (*names)[LIB_FOLDER_NAME], int max);
    /* Replay gain (D114): 0 off, 1 by track, 2 by album, 3 by track when shuffled. */
    int (*replay_gain)(void);
    void (*replay_gain_set)(int mode);
    /* Its pre-amp (D287): tenths of a dB added to every track's correction, LIB_PREAMP_MOST either way. */
    int (*replay_gain_preamp)(void);
    void (*replay_gain_preamp_set)(int tenths);
    /* What replay gain does to the track loaded, in hundredths of a dB: false while it does nothing (D289). */
    bool (*replay_gain_now)(int *hundredths);
    /* Channel balance: tenths of a dB, negative leaning left. It only turns a side down. */
    void (*balance)(bool *on, int *tenths);
    void (*balance_set)(bool on, int tenths);
    /* A ceiling for each output, in percent, the volume cannot be raised past. */
    void (*volume_limit)(bool *on, int percent[LIB_OUTPUTS]);
    void (*volume_limit_enable)(bool on);
    void (*volume_limit_set)(int output, int percent);
    int (*play_setting)(int which); /* PLAY_ (D168) */
    void (*play_setting_set)(int which, int value);
    /* What this player is, a line at a time (D115). */
    int (*system_details)(LibDetail *out, int max);
    /* The lines of a track's details; none if the file has gone (D113). */
    int (*track_details)(int track, LibDetail *out, int max);
    /* When a row of LIST_HISTORY was heard, in seconds since the epoch; 0 with the clock not set. */
    long long (*history_when)(int position);
    /* A list that changes by itself, to be read afresh. */
    void (*forget_list)(ListKind kind);
    /* The folders at the card's top that a scan reads (D111). None: the whole card. */
    int (*scan_list)(char (*names)[LIB_FOLDER_NAME], int max);
    void (*scan_list_set)(const char *const *names, int count);
    /* The card's layout (D321): Music, Audiobooks and Podcasts at its top. The folder's name as the card has it (the
     * music folder: card.json's musicFolder, else Music; podcasts: Podcasts, else Podcast): true when it is there. */
    bool (*card_top)(int which, char *name, size_t size);
    /* Music from the music folder alone, the listener having chosen no folders of their own: the list above is set
     * to it now and before each scan, so a card.json changed by a sync is followed. */
    void (*music_default_set)(bool on);
    /* How the library is filed (D116). Separators are bits, in the backend's order. */
    bool (*organize_get)(int what);
    void (*organize_set)(int what, bool on);
    /* Whether Oasis is in Chinese: LIB_ORG_PINYIN goes by it until the listener has switched it (D498). */
    void (*names_language)(bool chinese);
    unsigned (*separators)(bool genres);
    void (*separators_set)(bool genres, unsigned set);
    int (*unsplit_list)(char (*names)[LIB_FOLDER_NAME], int max);
    void (*unsplit_set)(const char *const *names, int count);
    /* The pictures in a folder at the card's top, sorted, for the screensaver and the boot logo (D118). */
    int (*card_pictures)(const char *folder, char (*names)[LIB_FOLDER_NAME], int max);
    /* The boot logo (D118): the name chosen, "" for the standard one, LIB_BOOT_LOGO_OASIS for the boot screen built
     * in (D270), which is set by that name in place of a file's. Setting works on a thread:
     * BOOT_LOGO_ states say how it went. Finishing it on the interface's thread makes it the one. */
    const char *(*boot_logo)(void);
    bool (*boot_logo_set)(const char *file);
    int (*boot_logo_state)(void);
    void (*boot_logo_finish)(bool dark);
    void (*boot_logo_finish_failed)(void);
    void (*boot_logo_clear)(bool dark);
    /* Whose name goes under the title of what is playing (D116). */
    void (*now_artist)(char *out, size_t size);
    /* Empties the library for a scan to fill again (favorites stay), and with covers the covers kept on
     * the card, with playlists the playlists (D154: and their .m3u files, with those kept in step); false
     * while a scan runs or when it could not. */
    bool (*clear)(bool covers, bool playlists);
    /* Playlists and .m3u files in the card's Playlist folder (D154). Kept in step both ways, or not: turned
     * on, every playlist is written out, then the folder is looked at. Import and export work either way;
     * each is done in the background and told when done. */
    void (*playlist_files_set)(bool on);
    int (*playlist_importable)(LibImportable *out, int max);
    bool (*playlist_import)(const char *path);
    /* The files ticked on the Import page, read in together in the order given and told once, in lib_imported (D356,
     * D368): of two ticked that give one playlist, the one changed last, the other counted among the skipped, as are the
     * `skipped` the page left out itself. */
    bool (*playlist_import_many)(const char *const *paths, int n, int skipped);
    void (*playlists_export)(void);
    /* Audiobooks (D67): Oasis's own index of the card's Audiobooks folder,
     * scanned with SCAN_BOOKS; how many it holds (-1 before it is read). */
    int (*book_count)(void);
    bool (*book_info)(int book, BookInfo *out);
    /* Authors or series (BOOK_*) and their books, by name; how many put in. */
    int (*book_names)(int kind, char (*names)[BOOK_NAME], int *books, int max);
    /* Plays a book where it was left (part -1), or from a part's start. */
    bool (*book_play)(int book, int part);
    void (*book_now)(BookNow *out);
    /* A chapter of the book playing: its title and where it starts. */
    bool (*book_chapter)(int index, char *title, size_t size, int *start);
    /* A part of a book: its name. */
    bool (*book_part)(int book, int index, char *title, size_t size);
    void (*book_finish)(int book);  /* listed as heard to the end */
    void (*book_restart)(int book); /* back to its beginning */
    /* The speed for books (thousandths) and the seconds a paused book goes
     * back when it plays again (0: none). */
    void (*book_settings)(int speed, int rewind);
    /* Podcasts (D68): the card's Podcast folder, a folder to a show, only ever
     * read; Oasis's own index of it. How many episodes it holds. */
    int (*episode_count)(void);
    bool (*episode_info)(int episode, EpisodeInfo *out);
    /* A show's episodes, and those not yet heard or begun. */
    bool (*show_counts)(int show, int *episodes, int *fresh);
    /* The episode a show's Play starts, -1 for none: its newest; in a show whose every episode has a track number, which
     * is told in order, the first not heard, and the first again once all are (D427). */
    int (*show_from)(int show, bool *in_order);
    bool (*episode_play)(int episode); /* where it was left, or its start */
    void (*episode_mark)(int episode, bool played);
    void (*episode_restart)(int episode);
    /* Its file on the card, for Files' delete to take off it (D280); false when it has none. */
    bool (*episode_path)(int episode, char *out, size_t size);
    void (*show_mark)(int show, bool played);
    void (*episode_settings)(int speed, int rewind);
    /* Reads the folder again, in the background; lib_library_changed says when
     * the lists have changed. */
    void (*podcasts_look)(void);
    bool (*podcasts_busy)(void);
    /* Replay gain measured on the player for tracks with none (D148): how far it has got. */
    void (*rg_state)(LibRg *out);
    void (*rg_rescan)(int kind); /* LIB_RG_MISSING or _EVERYTHING, at once; LIB_RG_NONE stops it */
    /* Statistics and Duplicates (D291). duplicates gives how many tracks are there more than once, and state
     * LIB_TOOLS_*; duplicate_group one of them, the most copies first: its title and artist, and its copies. */
    void (*stats)(LibStats *out);
    int (*duplicates)(int *state);
    int (*duplicate_group)(int group, char *title, size_t title_size, char *artist, size_t artist_size, LibCopy *copies, int max);
} LibBackend;

extern const LibBackend lib_demo;
extern bool demo_as_r1;        /* for the test: the demo as the R1, its CS43131 in place of Darwin */
extern bool demo_saver_pictures; /* for the test: a picture in the Screensaver folder (D409) */
extern bool demo_as_ap80;      /* for the test: the demo as the AP80 Pro Max, its ES9219C (D180) */
extern bool demo_as_r3p2;      /* for the test: the demo as the R3 Pro II, its two CS43198 (D236) */
extern bool demo_as_m1plus;    /* for the test: the demo as the M1 Plus, its ES9069Q (D208) */
extern bool demo_as_f28;       /* for the test: the demo as the Surfans F28, its ES9018K2M (D261) */
extern char demo_scanned[256]; /* the folders the demo's last scan was asked to read, ";" between */
extern const char *demo_format; extern bool demo_mqa; /* for the test: what the track loaded is, in place of no format */
extern bool demo_no_podcasts;  /* for the test: a card with no Podcast folder */
extern bool demo_refuses_play; /* for the test: playback refused, as DAC mode refuses it on a player (D400) */
extern bool demo_album_artists_fewer; /* for the test: an artist who only guests, in All artists and not Artists (D269) */
extern bool demo_playlist_files, demo_cleared_playlists; /* for the test: what was asked of playlists (D154) */
extern int demo_exports, demo_imports_many, demo_import_skipped;
extern bool demo_import_all_there; /* the checks: every file on the Import page is in already (D368) */
extern char demo_imported[400];
void demo_playlist_back(int playlist); /* one the test deleted, there again (D155) */
extern int demo_tools_state;    /* for the test: how far Statistics and Duplicates have got (D291) */
extern bool demo_no_duplicates; /* and a library with none */
extern LibRg lib_demo_rg;      /* for the test: what the demo says of replay gain measured (D148) */
#ifdef OASIS_SONIX
extern const LibBackend lib_sonix;
bool lib_sonix_open(const char *card_root, const char *data_dir);
/* Alone (D72): the settings file Oasis keeps, begun from Sonix's; NULL in a
 * session, which takes a fresh copy of Sonix's each time and gives its level back. */
extern const char *lib_sonix_kept_config;
/* A player with no settings yet, as it is set up: its library is filed as the other products file it (D431). */
extern bool lib_sonix_new_setup;
/* Where the library goes if it will not open on the card, and whether it had to (D106). */
extern const char *lib_sonix_fallback_dir;
extern bool lib_sonix_fell_back;
bool lib_sonix_probe(const char *card_root, const char *data_dir); /* library only, no output */
/* Before either: the card in the second slot (card.h), "" for none, and whether one there can't be read (D411). Not
 * called, as by a check beside a running Oasis, the library is opened as it stands, whoever's songs it has. */
void lib_sonix_second(const char *card, bool unreadable);
void lib_sonix_second_unreadable(bool unreadable); /* as it turns out later */
bool lib_sonix_second_came(void); /* once the library is open: it was not in at the last start, so it is looked through */
/* After lib_sonix_probe: the whole card scanned with nothing on screen if the library has no tracks, within the
 * seconds given (D275). True once the library has tracks. */
bool lib_sonix_scan_card_now(unsigned seconds);
/* The queue and where in it, kept in Oasis's own file (Sonix keeps its own in
 * its library database, and Oasis's copy of that is replaced when Sonix's is
 * newer). Saving writes only when something moved; restoring comes back paused. */
bool lib_sonix_save_queue(const char *file);
/* What is playing, about once a second, for Most played (D113). */
void lib_sonix_count_plays(void);
/* DAP sync with a computer (D220), with the card at `card` ("/mnt/sd_0"): as it is lent, what was played here is
 * written under its .oasis; as it comes back, what the computer has (.oasis-sync/to-player.json) is taken in. The
 * take-in gives how many tracks the computer sent, 0 when it was taken in before, -1 when there was nothing. */
bool lib_sonix_sync_snapshot(const char *card);
bool lib_sonix_sync_who(char *id, size_t id_size, char *model, size_t model_size, char *firmware, size_t fw_size); /* D297 */
int lib_sonix_sync_take_in(const char *card);
extern struct SyncTook {
    int plays, favorites, places;
} lib_sonix_sync_took; /* what the last take-in changed here */
/* Sync with Oasis (D224): the computer asked to sync the card, written after the snapshot; the request's "written" in
 * written, "" when it couldn't be (no player ID, or the card wouldn't take it). */
bool lib_sonix_sync_request(const char *card, char *written, size_t size);
/* The next scan is a small one (a few folders a sync changed): the covers in hand stay and no pass is made over
 * every album after it, as for Files' own (D229). */
void lib_sonix_scan_quiet_next(void);
bool lib_sonix_restore_queue(const char *file);
bool lib_sonix_queue_selftest(const char *file);
/* Shuffle albums through the engine (D407): the backend check on the PC's made-up card, OASIS_CHECK_SHUFFLE set. */
bool lib_sonix_shuffle_selftest(void);
bool lib_sonix_in_order_selftest(void); /* Next album in order (D450): the same, OASIS_CHECK_IN_ORDER set */
bool lib_sonix_shapes_selftest(void (*service)(void)); /* covers in their own shape, and packed so (D449) */
void lib_sonix_covers_check_begin(const char *data_dir); /* covers against what the card has now (D468), on the PC alone */
void lib_sonix_covers_check(const char *steps, void (*service)(void));
bool lib_sonix_pinyin_selftest(void); /* D498: Sort by pinyin, on the library itself */
bool lib_sonix_enqueue_selftest(void); /* D422: Play next and Add to queue, in the engine's own queue; D429: moves, Undo */
bool lib_sonix_lengths_selftest(const char *data_dir); /* D429: every track's length read, on the PC's made-up card */
bool lib_sonix_previous_selftest(void); /* D426 */
void lib_sonix_perf(char *out, size_t size); /* scroll costs since the last call (the device check) */
void lib_sonix_perf_us(char *out, size_t size); /* the same in microseconds (the check's timed pages) */
void lib_sonix_cover_check(int size, int albums); /* Now Playing's cover made twice for a few albums (the check) */
bool lib_sonix_playlist_selftest(void);
bool lib_sonix_ahead_selftest(void); /* D312: windows read ahead against the same windows read on the calling thread */
bool lib_sonix_books_selftest(const char *data_dir); /* D67: a one-book shelf, made and removed in data_dir */
bool lib_sonix_podcasts_selftest(const char *data_dir); /* D68: a one-show folder, the same */
bool lib_sonix_age_one(void); /* one track's time made older in Oasis's library (the scan check) */
/* A track Oasis has not named since the last scan, and its artist as the library lists it (the queue check, D263). */
bool lib_sonix_unseen_track(char *path, size_t path_size, char *artist, size_t artist_size);
/* Why the card is being written now, for standby to wait on (D63): a scan, or
 * covers being made; NULL when nothing is. */
const char *lib_sonix_busy(void);
#endif
extern const LibBackend *lib;
/* Set by the backend when covers finished loading; the UI clears it. */
extern bool lib_demo_large_wait; /* the checks: the demo's wall cover is not ready yet */
extern bool lib_demo_small_wait; /* and the column's */
extern int lib_demo_late_album; /* this album's covers are not ready yet, */
extern bool lib_demo_late_none; /* or are known not to exist */
extern int lib_demo_file_album_calls; /* file_album asked, for the checks (D406) */
extern bool lib_demo_flow_unread;     /* Sleeves' row not read yet: flow_album knows none */
extern unsigned lib_demo_album_reads; /* places of the whole library's albums asked of the library itself */
extern bool lib_demo_flow_late, lib_demo_flow_small; /* Sleeves' covers still on their way; its small ones there (D418) */
extern bool lib_demo_covers_busy; /* covers_quiet says no */
extern int lib_demo_large_refs[]; /* how often each album's cover over 480 px is held */
extern int lib_demo_single; /* a track of no album (D469) */
extern int lib_demo_artist_albums[]; /* how many albums an artist is said to have; 0, those there are */
extern int lib_demo_counted; /* how many the Music page and an artist's page are told there are of each; 0, those there are */
extern bool lib_demo_one_album; /* each artist has one */
extern int lib_demo_cards; /* what About is told of the cards: how full and an empty slot; read-only and how full; none and a card */
extern int lib_demo_format; /* which of its four kinds of file a track says it is, in Track details */
extern int lib_demo_uncached_album;   /* cover_cached finds this album not in the cache */
extern volatile bool lib_covers_changed;
/* Set by the backend when covers in use were made of another picture than is there now, or were not to be had and are; the
 * UI clears it, lets go of the covers it holds and draws the page again (D468). */
extern volatile bool lib_covers_replaced;
/* Set (on the UI thread) when subtitles say more than before: the artists'
 * album counts arrived. The UI clears it and refills what is shown. */
extern bool lib_subtitles_changed;
/* Set (on the UI thread) when a scan ended and the library is not what it was:
 * the UI clears it and draws the page again from the new library (D60). */
extern bool lib_library_changed;
/* What an import of several playlists came to (D368). Set (on the UI thread) when it is done; the UI clears `due` and
 * says it, in the language it speaks. */
typedef struct {
    bool due;
    int imported, skipped, failed;
} LibImported;
extern LibImported lib_imported;
/* What became of a playlist, or of those kept in the Playlist folder (D501): what happened and its figures, which the
 * backend hands to oasis_list_news() on the UI thread, to be said in the language the UI speaks. */
typedef struct {
    enum {
        LIST_NEWS_ADDED,  /* count tracks added to it; none, as it has them all */
        LIST_NEWS_LOOKED, /* the card's files looked through: count read in, other removed */
        LIST_NEWS_SAVED,  /* count of them written to the folder */
        LIST_NEWS_FOUND,  /* one read in: count of its other tracks are on the card */
        LIST_NEWS_UNREAD, /* one that could not be */
        LIST_NEWS_KINDS
    } what;
    int count, other;
    char name[64];
} LibListNews;
void oasis_list_news(const LibListNews *news); /* in ui.c */
/* A file's format and a gain with its peak, for Track details, in the language the UI speaks (D503); in ui.c. No codec: one
 * without a name, which is lossless; no channels: how many is not known. */
void oasis_format_words(char *out, size_t size, const char *codec, int bits, double khz, int channels);
void oasis_gain_words(char *out, size_t size, double db, double peak);
/* How full a card is, for About, the same way (D504). */
void oasis_card_words(char *out, size_t size, const char *used, const char *total, bool read_only);
/* When a list last moved (CLOCK_MONOTONIC, ms), set by the UI: the backend
 * makes covers once it has been still a moment, so decoding them never takes
 * the processor a scroll needs (D49). */
extern volatile uint32_t lib_list_moved_ms;
/* When a list last moved fast, faster than LIB_LIST_FAST_PX_S (set by the UI as above). While it moves fast the covers
 * wait as D49 has it; slower, as a throw eases to a stop or under a finger, those already in the card's cache come
 * (D303): a faster list asks the card for its own rows, and a cover read beside them made its frames late. */
extern volatile uint32_t lib_list_fast_ms;
#define LIB_LIST_FAST_PX_S 600
/* Cover Flow moving (D190): the passes making covers ahead and measuring replay gain wait for it, as for a list,
 * but the covers the row asks for are made as it moves. */
extern volatile uint32_t lib_flow_moved_ms;
/* Sleeves' covers in their own shape (D449): asked for at a size below 0, -164 say, they come whole, their longest side at
 * least that and the other shorter; one within 1.5 % of square comes as the square. This says which the packed ones are. */
extern volatile bool lib_flow_own;
/* Same song check by album artist, not artist (D461). */
extern volatile bool lib_song_by_album_artist;
extern int demo_song_as, demo_song_is; /* for the test: this track of the demo's has the other's title and artist; -1 none */
extern SongAsk demo_song_ask;          /* and a question of any numbers, count 0 for none */
#endif
