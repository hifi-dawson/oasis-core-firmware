/* The card's library and real playback behind lib.h, through Sonix's backend:
 * its SQLite index for the lists, its decoders and output for the sound, its
 * cover loader for the artwork. Sonix build only.
 *
 * Oasis keeps to its own files: a copy of Sonix's settings and of its library
 * database under the data directory, and its own thumbnail cache there. The
 * installed player's settings, library and cache are read, never written. */
#ifdef OASIS_SONIX
#include "name_holds.h"
#include "name_order.h"
#include "pinyin.h"
#include "lib.h"
#include "data_root.h"
#include "device.h"
#include "wireless.h"
#include "rg_oasis.h"
#include "m3u_sync.h"
#include "paths_follow.h"
#include "card_paths.h"
#include "oasis_presets.h"
#include "oasis_sync.h"
#include "ratings.h"
#include "lib_tools.h"
#include "same_song.h"
#include "files.h"
#include "podcast_index.h"
#include "sync_books.h"
#include "card_layout.h"
#include "volume_output.h"
#include "remote_default.h"
#include "gapless_default.h"
#include "organize_start.h"
#include "version.h"
#include "ui.h"
#include "second_card.h"
#include "track_lengths.h"
#include "tagwrite.h"
#include "flow.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "src/gui/nowplaying/cover.h"
#include "cover_oasis.h"
#include "src/gui/shell/gui.h"
#include "src/system/audio/alsa-controls.h"
#include "src/system/audio/usbaudio.h"
#include "src/system/audio/audio.h"
#include "src/system/audio/darwin.h"
#include "src/system/audio/es9069q.h"
#include "src/system/audio/eq.h"
#include "src/system/audio/usbdac.h"
#include "src/system/audio/headset.h"
#include "src/system/core/config.h"
#include "src/system/db/sqlite3.h"
#include "src/system/core/lang.h"
#include "src/system/device/sysinfo.h"
#include "src/system/library/audiobookdb.h"
#include "src/system/library/cue.h"
#include "src/system/streaming/podcastdl.h"
#include "src/system/library/library.h"
#include "src/system/library/lyrics.h"
#include "src/system/library/metadata.h"
#include "src/system/library/playcount.h"
#include "src/system/device/bootlogo.h"
#include <sys/statvfs.h>
#include "src/system/audio/replaygain.h"
#include "src/system/decode/decode.h"
#include "src/system/decode/mp4.h"
#include "src/system/streaming/podcastcache.h"
#include "src/system/streaming/radio.h"
#include "src/system/library/playlists.h"
#include "src/system/playback/audiobook.h"
#include "src/system/playback/device_state.h"
#include "src/system/playback/playlist.h"

/* ---- Ids: every name and path the UI has seen, interned once. ---- */

typedef struct {
    char *key;   /* album value, artist or playlist name, track path */
    char *title; /* what is shown */
    char *path;  /* a track: its file; an album: a track to take the cover from */
    int artist, album;
    unsigned gen : 30;    /* the library's generation it was read in (lib_gen) */
    unsigned by_song : 1; /* an album: `path` is a song of it, not known to be the one its cover is made under (D468) */
    unsigned single : 1;  /* a track: the library has it, with no album (D469) */
} Row;
typedef struct {
    Row *rows;
    int count, cap;
    int *slots; /* id + 1, open addressing */
    int slot_cap;
} Table;
static Table albums_table, artists_table, tracks_table, playlists_table, books_table, shows_table, episodes_table;
static Table genres_table;
static char scan_card[256];

static uint32_t hash(const char *s) {
    uint32_t h = 2166136261u;
    while (*s)
        h = (h ^ (uint8_t)*s++) * 16777619u;
    return h;
}
static char *copy(const char *s) {
    char *c = strdup(s ? s : "");
    if (!c)
        abort(); /* out of memory on a device this size has no graceful answer */
    return c;
}
static void table_grow(Table *t) {
    int cap = t->slot_cap ? t->slot_cap * 2 : 1024;
    int *slots = calloc((size_t)cap, sizeof(int));
    if (!slots)
        abort();
    for (int id = 0; id < t->count; id++) {
        uint32_t i = hash(t->rows[id].key) & (uint32_t)(cap - 1);
        while (slots[i])
            i = (i + 1) & (uint32_t)(cap - 1);
        slots[i] = id + 1;
    }
    free(t->slots);
    t->slots = slots;
    t->slot_cap = cap;
}
/* The id of `key`, made when it is new (then *fresh is set). */
static int intern(Table *t, const char *key, bool *fresh) {
    if (fresh)
        *fresh = false;
    if (!key)
        key = "";
    if ((t->count + 1) * 10 > t->slot_cap * 7)
        table_grow(t);
    uint32_t i = hash(key) & (uint32_t)(t->slot_cap - 1);
    while (t->slots[i]) {
        int id = t->slots[i] - 1;
        if (!strcmp(t->rows[id].key, key))
            return id;
        i = (i + 1) & (uint32_t)(t->slot_cap - 1);
    }
    if (t->count == t->cap) {
        int cap = t->cap ? t->cap * 2 : 256;
        Row *rows = realloc(t->rows, (size_t)cap * sizeof(Row));
        if (!rows)
            abort();
        t->rows = rows;
        t->cap = cap;
    }
    int id = t->count++;
    t->rows[id] = (Row){.key = copy(key), .artist = -1, .album = -1};
    t->slots[i] = id + 1;
    if (fresh)
        *fresh = true;
    return id;
}
static Row *row(Table *t, int id) { return id >= 0 && id < t->count ? &t->rows[id] : NULL; }
/* The id of `key` if the table has it, never making one (D406). */
static int table_find(const Table *t, const char *key) {
    if (!t->slot_cap || !key)
        return -1;
    uint32_t i = hash(key) & (uint32_t)(t->slot_cap - 1);
    while (t->slots[i]) {
        int id = t->slots[i] - 1;
        if (!strcmp(t->rows[id].key, key))
            return id;
        i = (i + 1) & (uint32_t)(t->slot_cap - 1);
    }
    return -1;
}
/* The library's generation: one more each time a scan has changed it (D60).
 * An album or track row from an older one is read again the next time a list
 * hands it over, so a retagged track or a moved album shows what it is now;
 * the ids stay what they were. */
static int lib_gen;
static int artist_id(const char *name) {
    if (!name || !name[0])
        return -1;
    bool fresh;
    int id = intern(&artists_table, name, &fresh);
    if (fresh)
        artists_table.rows[id].title = copy(name);
    return id;
}
static int genre_id(const char *name) {
    if (!name || !name[0])
        return -1;
    bool fresh;
    int id = intern(&genres_table, name, &fresh);
    if (fresh)
        genres_table.rows[id].title = copy(name);
    return id;
}
static int album_id(const char *value, const char *path, const char *artist) {
    bool fresh;
    int id = intern(&albums_table, value, &fresh);
    Row *r = &albums_table.rows[id];
    if (!fresh && r->gen != lib_gen) { /* scanned since: its name, its first track, its artist now */
        free(r->title);
        free(r->path);
        r->path = NULL;
        r->by_song = 0;
        r->artist = -1;
        fresh = true;
    }
    if (fresh) {
        r->gen = lib_gen;
        char title[256];
        library_album_title(value, title, sizeof(title));
        r->title = copy(title[0] ? title : "Unknown album");
    }
    if (path && path[0] && (!r->path || r->by_song)) { /* as the lists of albums name it: its first track */
        free(r->path);
        r->path = copy(path);
        r->by_song = 0;
    }
    if (r->artist < 0)
        r->artist = artist_id(artist);
    return id;
}
/* The album of a song met on its own: a row of tracks, a file in Files, the queue put back at a start. The song stands for
 * it until a list of albums or the pass over them has named its first track (D468). */
static int song_album(const char *value, const char *path) {
    int id = album_id(value, NULL, NULL);
    Row *r = &albums_table.rows[id];
    if (!r->path && path && path[0]) {
        r->path = copy(path);
        r->by_song = 1;
    }
    return id;
}
/* Every album's first track by disc and number, as the Albums list has it: the song its cover is made under ahead, so the
 * one every page asks for it by (D468). Asked by any other, the card's cache had no cover, or one of its own from before
 * the picture was changed. Read by the pass over the albums (art_pass), for the library of the generation it says. */
typedef struct {
    uint64_t album; /* pack_hash() of its value */
    char *path;
} AlbumFirst;
typedef struct {
    int gen, n;
    AlbumFirst at[];
} AlbumFirsts;
static AlbumFirsts *album_firsts;
static pthread_mutex_t album_firsts_lock = PTHREAD_MUTEX_INITIALIZER;
static uint64_t pack_hash(const char *text);
static int album_first_order(const void *a, const void *b) {
    uint64_t x = ((const AlbumFirst *)a)->album, y = ((const AlbumFirst *)b)->album;
    return x < y ? -1 : x > y;
}
/* From any thread; false where it is not known, or was for the library before a scan. */
static bool album_first(const char *value, char *out, size_t size) {
    AlbumFirst key = {pack_hash(value), NULL}, *found = NULL;
    pthread_mutex_lock(&album_firsts_lock);
    if (album_firsts && album_firsts->gen == lib_gen)
        found = bsearch(&key, album_firsts->at, (size_t)album_firsts->n, sizeof(key), album_first_order);
    if (found)
        snprintf(out, size, "%s", found->path);
    pthread_mutex_unlock(&album_firsts_lock);
    return found;
}
static int track_id(const char *path, const char *title, const char *artist) {
    bool fresh;
    /* Here, not in the block below: `artist` may point into `by` when the artist is filed after it (D313). */
    char found[256] = "", by[256] = "";
    int id = intern(&tracks_table, path, &fresh);
    Row *r = &tracks_table.rows[id];
    if (!fresh && r->gen != lib_gen) { /* scanned since: retagged, perhaps */
        free(r->title);
        r->artist = r->album = -1;
        r->single = 0;
        fresh = true;
    }
    if (fresh) {
        r->gen = lib_gen;
        r->path = r->key;
        /* Known by its file alone (a row of Up next, a queue put back at the
         * start, a remembered key): the index names it, its title and its
         * artist in the one lookup the title took, so the row has its artist
         * whatever else has seen the track (D263). */
        if (!title || !title[0]) {
            title = library_track_names(path, found, sizeof(found), by, sizeof(by)) ? found : NULL;
            if (!artist || !artist[0])
                artist = by;
        }
        if (!title || !title[0]) {
            const char *slash = strrchr(path, '/');
            title = slash ? slash + 1 : path;
        }
        r->title = copy(title);
    }
    if (r->artist < 0)
        r->artist = artist_id(artist);
    return id;
}
static int playlist_id(const char *name) {
    bool fresh;
    int id = intern(&playlists_table, name, &fresh);
    if (fresh)
        playlists_table.rows[id].title = copy(name);
    return id;
}
/* The album a track belongs to, looked up the first time it is wanted. */
/* Where the time goes while a list scrolls, for the device check: rows read,
 * lists opened and track albums looked up on the UI thread, covers made on
 * their own thread. */
static struct {
    unsigned windows, opens, albums, covers, covers_moving; /* covers_moving: of covers, made while it moved (D303) */
    uint64_t window_us, open_us, album_us, cover_us;
    unsigned ahead, ahead_waits; /* windows read ahead and taken, and those waited for as they were being read (D312) */
    uint64_t ahead_wait_us;
    unsigned packs; /* Sleeves' packed covers read (D418), on the UI's thread */
    uint64_t pack_us;
} perf;
static uint64_t perf_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}
static int track_album(int t) {
    Row *r = row(&tracks_table, t);
    if (!r)
        return -1;
    if (r->album < 0 && !(r->single && r->gen == lib_gen)) {
        char value[512];
        uint64_t t0 = perf_now();
        bool found = library_track_album_value(r->path, value, sizeof(value)) && value[0];
        if (found)
            r->album = song_album(value, r->path);
        r->single = !found && library_track_title(r->path, value, sizeof(value));
        perf.albums++;
        perf.album_us += perf_now() - t0;
    }
    return r->album;
}
/* The number a song of no album has its own picture by (D469); -1 for one with an album, or that the library does not have:
 * a book's chapter, an episode, a file never scanned. */
static int song_art(int t) { return track_album(t) < 0 && t >= 0 && t < tracks_table.count && tracks_table.rows[t].single ? LIB_ART_SONG + t : -1; }

/* ---- Lists: Sonix's handles keep four bytes a row; a window of ids is read
 * at a time, and a few recent lists are kept open. ---- */

#define WINDOW 40
#define LISTS 8
typedef struct {
    bool open;
    ListKind kind;
    int owner;
    library_index_t *ix;
    int count, base, filled;
    int ids[WINDOW];
    unsigned used;
    unsigned serial;    /* which opening of a list this is, so a window read ahead for another is never taken (D312) */
    int last, way;      /* the place asked for last, and which way the asking moves: 1 down, -1 up, 0 not yet */
} List;
static List lists[LISTS];
static unsigned list_serial;
static char search_text[128]; /* what the LIST_SEARCH_ lists match (search, below) */
static unsigned list_clock;
static char **playlist_name_list;
static int playlist_name_count = -1;

/* Sonix keeps a playlist's name and rows, nothing about when it was made or
 * changed, so Oasis does: playlist-info.txt beside its data, a line a playlist
 * ("name<TAB>made<TAB>changed<TAB>place by hand"). A playlist Oasis has not
 * seen before takes the time of its .m3u backup, or else the time it is first
 * seen, and goes last in the hand order. */
typedef struct {
    char *name;
    long made, changed;
    int place;
} PlaylistInfo;
static PlaylistInfo *infos;
static int info_count, info_room, playlist_sort;
static char info_path[600];
static bool infos_changed;
static int *playlist_view; /* the list's places, as indexes into playlist_name_list */
static PlaylistInfo *info_for(const char *name) {
    for (int i = 0; i < info_count; i++)
        if (!strcmp(infos[i].name, name))
            return &infos[i];
    if (info_count == info_room) {
        int room = info_room ? info_room * 2 : 32;
        PlaylistInfo *more = realloc(infos, (size_t)room * sizeof(*more));
        if (!more)
            return NULL;
        infos = more;
        info_room = room;
    }
    char path[600];
    long stamp = 0, size = 0;
    if (!playlists_file_stamp(name, path, sizeof(path), &stamp, &size) || stamp <= 0)
        stamp = (long)time(NULL);
    int last = -1;
    for (int i = 0; i < info_count; i++)
        if (infos[i].place > last)
            last = infos[i].place;
    infos[info_count] = (PlaylistInfo){copy(name), stamp, stamp, last + 1};
    infos_changed = true;
    return &infos[info_count++];
}
static void infos_load(void) {
    FILE *f = fopen(info_path, "r");
    if (!f)
        return;
    char line[400];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        char *a = strchr(line, '\t'), *b = a ? strchr(a + 1, '\t') : NULL, *c = b ? strchr(b + 1, '\t') : NULL;
        if (!c)
            continue;
        *a = *b = *c = 0;
        PlaylistInfo *p = info_for(line);
        if (p)
            *p = (PlaylistInfo){p->name, atol(a + 1), atol(b + 1), atoi(c + 1)};
    }
    fclose(f);
    infos_changed = false;
}
static void infos_save(void) {
    if (!infos_changed || !info_path[0])
        return;
    char tmp[620];
    snprintf(tmp, sizeof(tmp), "%s.part", info_path);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    for (int i = 0; i < info_count; i++)
        if (!strchr(infos[i].name, '\n'))
            fprintf(f, "%s\t%ld\t%ld\t%d\n", infos[i].name, infos[i].made, infos[i].changed, infos[i].place);
    bool ok = !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok;
    if (ok && !rename(tmp, info_path))
        infos_changed = false;
    else
        unlink(tmp);
}
static long sort_key(int index) {
    PlaylistInfo *p = info_for(playlist_name_list[index]);
    switch (playlist_sort) {
    case PLAYLIST_ORDER_ZA:
        return -index; /* Sonix lists them A to Z */
    case PLAYLIST_ORDER_CREATED_NEW:
        return p ? -p->made : 0;
    case PLAYLIST_ORDER_CREATED_OLD:
        return p ? p->made : 0;
    case PLAYLIST_ORDER_MODIFIED_NEW:
        return p ? -p->changed : 0;
    case PLAYLIST_ORDER_MODIFIED_OLD:
        return p ? p->changed : 0;
    case PLAYLIST_ORDER_MANUAL:
        return p ? p->place : index;
    default:
        return index;
    }
}
static int compare_places(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    long kx = sort_key(x), ky = sort_key(y);
    return kx < ky ? -1 : kx > ky ? 1 : x - y; /* a tie keeps Sonix's A to Z */
}
static void sort_playlists(void) {
    free(playlist_view);
    playlist_view = playlist_name_count > 0 ? malloc((size_t)playlist_name_count * sizeof(int)) : NULL;
    for (int i = 0; playlist_view && i < playlist_name_count; i++)
        playlist_view[i] = i;
    if (playlist_view)
        qsort(playlist_view, (size_t)playlist_name_count, sizeof(int), compare_places);
    infos_save();
}
/* What Playlists shows, kept until the playlists or the library change (D309). Every count of the list read its names
 * again from the library, and every row its own count and opened a list of its own for its cover, at every build:
 * 236 ms a build with 14 playlists on the AP80, and the lists its rows opened pushed the library's own out of the eight
 * kept, so the next page opened those again (About's first build, D310). Now the names, and each row's count and cover,
 * are read once, and again only once Sonix's revision of its playlists or of its tracks has moved (a playlist's count
 * leaves out the tracks the library no longer has), or Oasis changed a playlist itself (playlist_touched: Files' moves
 * follow a song into the playlists through a connection of their own, D229, which Sonix's revisions do not see). */
static unsigned playlists_epoch = 1, playlists_named_at; /* the names were read in that epoch */
static unsigned playlists_seen_lists, playlists_seen_tracks; /* Sonix's revisions as last looked at */
static void playlists_look(void) {
    unsigned lists = library_revision(LIBRARY_LIST_PLAYLIST), tracks = library_revision(LIBRARY_LIST_TRACKS);
    if (lists != playlists_seen_lists || tracks != playlists_seen_tracks) {
        playlists_seen_lists = lists;
        playlists_seen_tracks = tracks;
        __atomic_add_fetch(&playlists_epoch, 1, __ATOMIC_RELAXED);
    }
}
static void playlists_changed(void) { __atomic_add_fetch(&playlists_epoch, 1, __ATOMIC_RELAXED); }
static unsigned playlists_now(void) { return __atomic_load_n(&playlists_epoch, __ATOMIC_RELAXED); }
/* A row's count and the album its cover is taken from, by playlist id, each with the epoch it was read in. */
typedef struct {
    unsigned tracks_at, album_at;
    int tracks, album;
} PlaylistRow;
static PlaylistRow *playlist_rows;
static int playlist_rows_cap;
static PlaylistRow *playlist_row(int playlist) {
    if (playlist < 0 || playlist >= playlists_table.count)
        return NULL;
    if (playlist >= playlist_rows_cap) {
        int cap = playlist_rows_cap ? playlist_rows_cap : 32;
        while (cap <= playlist)
            cap *= 2;
        PlaylistRow *more = realloc(playlist_rows, (size_t)cap * sizeof(*more));
        if (!more)
            return NULL;
        memset(more + playlist_rows_cap, 0, (size_t)(cap - playlist_rows_cap) * sizeof(*more));
        playlist_rows = more;
        playlist_rows_cap = cap;
    }
    return &playlist_rows[playlist];
}
static void refresh_playlists(void) {
    playlists_look();
    playlists_named_at = playlists_now();
    if (playlist_name_list)
        library_playlist_names_free(playlist_name_list, playlist_name_count);
    playlist_name_list = NULL;
    playlist_name_count = library_playlist_names(&playlist_name_list);
    int shown = 0;
    for (int i = 0; i < playlist_name_count; i++) /* not the copy an import is writing (D370) */
        if (m3u_importing(playlist_name_list[i]))
            free(playlist_name_list[i]);
        else
            playlist_name_list[shown++] = playlist_name_list[i];
    playlist_name_count = shown;
    for (int i = 0; i < playlist_name_count; i++)
        playlist_id(playlist_name_list[i]);
    sort_playlists();
}
static void order_playlists(int order) {
    playlist_sort = order >= 0 && order < PLAYLIST_ORDERS ? order : PLAYLIST_ORDER_AZ;
    if (playlist_name_count >= 0)
        sort_playlists();
}
/* The hand order is the list's places, renumbered after the move. */
static bool move_playlist(int from, int to) {
    if (playlist_sort != PLAYLIST_ORDER_MANUAL || !playlist_view || from < 0 || to < 0 ||
        from >= playlist_name_count || to >= playlist_name_count)
        return false;
    int moved = playlist_view[from];
    memmove(playlist_view + (from < to ? from : to + 1), playlist_view + (from < to ? from + 1 : to),
            (size_t)(from < to ? to - from : from - to) * sizeof(int));
    playlist_view[to] = moved;
    for (int i = 0; i < playlist_name_count; i++) {
        PlaylistInfo *p = info_for(playlist_name_list[playlist_view[i]]);
        if (p && p->place != i) {
            p->place = i;
            infos_changed = true;
        }
    }
    infos_save();
    return true;
}
/* Something was added to it, or it was made, just now. */
static void m3u_ask(int op, const char *a); /* D154, below */
static void m3u_replayed(void);             /* D162, below */
static bool m3u_on;
/* The playlist log being put back on a library copied in (D162): its playlists come and go as it runs. */
static bool m3u_replaying;
enum { M3U_CHANGED, M3U_RENAMED, M3U_DELETED, M3U_LOOK, M3U_WRITE_ALL, M3U_EXPORT, M3U_IMPORT, M3U_CLEAR, M3U_CLEAR_DB, M3U_IMPORT_MANY };
static void playlist_touched(const char *name, bool made) {
    playlists_changed(); /* its count and cover read again (D309) */
    if (m3u_on)
        m3u_ask(M3U_CHANGED, name); /* its .m3u written again (D154) */
    PlaylistInfo *p = info_for(name);
    if (!p)
        return;
    p->changed = (long)time(NULL);
    if (made)
        p->made = p->changed;
    infos_changed = true;
    infos_save();
}
static int albums_order = ORDER_YEAR_UP;
/* An album order as Sonix has it: which of its own, and read from which end (open_index). */
static library_order_t sonix_order(int o, bool *backwards) {
    *backwards = ORDER_BACKWARDS(o) || o == ORDER_ADDED;
    return o == ORDER_YEAR_UP     ? LIBRARY_ORDER_YEAR
           : o == ORDER_YEAR_DOWN ? LIBRARY_ORDER_YEAR_DESC
           : o == ORDER_ADDED     ? LIBRARY_ORDER_ADDED
           : o == ORDER_ARTIST_AZ || o == ORDER_ARTIST_ZA ? LIBRARY_ORDER_ARTIST
                                                          : LIBRARY_ORDER_DEFAULT;
}
/* The Album order told to the engine, which takes the next album in order from it (D450). */
static void in_order_tell(void) {
#ifdef DEVICE_STATE_HAS_ALBUMS_IN_ORDER
    bool backwards;
    library_order_t order = sonix_order(albums_order, &backwards);
    device_state_set_albums_order(order, backwards);
#endif
}
static library_index_t *open_index(ListKind kind, int owner) {
    Row *r;
    switch (kind) {
    case LIST_ALBUMS: {
        /* Records by year (undated ones last), by name or by artist, all or one artist's (D191). Z to A is
         * the same list read from its other end, as Sonix's handles allow. One artist's records by artist
         * are by year: a discography, oldest first, or newest first for Z to A. */
        int o = albums_order;
        if (owner >= 0 && (o == ORDER_ARTIST_AZ || o == ORDER_ARTIST_ZA))
            o = o == ORDER_ARTIST_AZ ? ORDER_YEAR_UP : ORDER_YEAR_DOWN;
        /* Recently added (D288): Sonix's order by when each file came, a record as new as its newest, read from
         * its other end for the newest first. One artist's records have no such order there: by year, newest first. */
        if (owner >= 0 && o == ORDER_ADDED)
            o = ORDER_YEAR_DOWN;
        bool backwards;
        library_order_t order = sonix_order(o, &backwards);
        if (owner >= 0 && !(r = row(&artists_table, owner)))
            return NULL;
        library_filter_t filter = owner < 0 ? LIBRARY_FILTER_NONE : LIBRARY_FILTER_ALBUM_ARTIST;
        const char *value = owner < 0 ? NULL : r->key;
        library_index_t *ix = library_index_open(LIBRARY_LIST_ALBUMS, filter, value, order, backwards);
        if (!ix)
            ix = library_index_open(LIBRARY_LIST_ALBUMS, filter, value, LIBRARY_ORDER_DEFAULT, backwards);
        /* Someone heard on others' records (a guest, a search hit) has no
         * albums as album artist: then the albums their tracks are on. */
        if (owner >= 0 && (!ix || library_index_count(ix) <= 0)) {
            if (ix)
                library_index_close(ix);
            ix = library_index_open(LIBRARY_LIST_ALBUMS, LIBRARY_FILTER_ARTIST, value, order, backwards);
        }
        return ix;
    }
    case LIST_ARTISTS:
        return library_index_open(LIBRARY_LIST_ALBUM_ARTISTS, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT,
                                  false);
    case LIST_ALL_ARTISTS:
        return library_index_open(LIBRARY_LIST_ARTISTS, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    case LIST_GENRES:
        return library_index_open(LIBRARY_LIST_GENRES, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    case LIST_GENRE_ALBUMS:
        return (r = row(&genres_table, owner)) ? library_index_open(LIBRARY_LIST_ALBUMS, LIBRARY_FILTER_GENRE, r->key,
                                                                    LIBRARY_ORDER_DEFAULT, false)
                                               : NULL;
    case LIST_RECENT_ALBUMS:
        /* D323: Sonix's order by when each record's first file came onto the card, read from its other end: a track
         * added later does not move its record. A Sonix from before that order (the F28's pin) has D288's, a record
         * as new as its newest file. */
#ifdef LIBRARY_HAS_ORDER_ADDED_FIRST
        return library_index_open(LIBRARY_LIST_ALBUMS, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_ADDED_FIRST, true);
#else
        return library_index_open(LIBRARY_LIST_ALBUMS, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_ADDED, true);
#endif
    case LIST_MOST_PLAYED:
        return library_index_open(LIBRARY_LIST_MOST_PLAYED, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    case LIST_TRACKS:
        return library_index_open(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    case LIST_ARTIST_TRACKS: { /* each record in turn; a guest on others' records has the tracks they are on, as above */
        if (!(r = row(&artists_table, owner)))
            return NULL;
        library_index_t *ix = library_index_open(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_ALBUM_ARTIST, r->key, LIBRARY_ORDER_ALBUM, false);
        if (ix && library_index_count(ix) > 0)
            return ix;
        if (ix)
            library_index_close(ix);
        return library_index_open(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_ARTIST, r->key, LIBRARY_ORDER_ALBUM, false);
    }
    case LIST_GENRE_TRACKS:
        return (r = row(&genres_table, owner)) ? library_index_open(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_GENRE, r->key, LIBRARY_ORDER_ALBUM, false) : NULL;
    case LIST_ALBUM_TRACKS:
        return (r = row(&albums_table, owner)) ? library_index_open(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_ALBUM, r->key,
                                                              LIBRARY_ORDER_DEFAULT, false)
                                         : NULL;
    case LIST_FAVORITES:
        return library_index_open(LIBRARY_LIST_FAVOURITES, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT,
                                  false);
    case LIST_PLAYLIST_TRACKS:
        return (r = row(&playlists_table, owner)) ? library_index_open(LIBRARY_LIST_PLAYLIST, LIBRARY_FILTER_NONE,
                                                                 r->key, LIBRARY_ORDER_DEFAULT, false)
                                            : NULL;
    case LIST_SEARCH_ARTISTS:
    case LIST_SEARCH_ALBUMS:
    case LIST_SEARCH_TRACKS:
        return search_text[0] ? library_index_open(kind == LIST_SEARCH_ARTISTS  ? LIBRARY_LIST_ARTISTS
                                                   : kind == LIST_SEARCH_ALBUMS ? LIBRARY_LIST_ALBUMS
                                                                                : LIBRARY_LIST_TRACKS,
                                                   LIBRARY_FILTER_SEARCH, search_text, LIBRARY_ORDER_DEFAULT, false)
                              : NULL;
    case LIST_PLAYLISTS:
    case LIST_SEARCH_PLAYLISTS:
    case LIST_BOOKS:
    case LIST_AUTHOR_BOOKS:
    case LIST_SERIES_BOOKS:
    case LIST_SHOWS:
    case LIST_EPISODES:
    case LIST_EPISODES_LATEST:
    case LIST_EPISODES_STARTED:
        return NULL;
    }
    return NULL;
}
/* The search text, and the playlists whose names hold it. Sonix's filter
 * matches artists, albums and tracks the way its lists sort: case ignored in
 * every alphabet, accents too ("bjork" finds Björk). */
static int *found_playlists, found_count;
/* The three search lists live apart from the recent-lists cache, so pages
 * opened from the results do not push them out. A worker opens their handles
 * (Sonix's filter reads every name: about a second for "the" on 11,000
 * tracks); the UI thread takes them over when it posts back. One search runs
 * at a time; text typed meanwhile is looked for when it is done. */
typedef struct {
    List *list;
} Fill;
static bool fill_row(const char *name, const char *path, const char *artist, void *user);
static List search_lists[3];
static bool search_running, search_again, search_finished;
/* A worker's answer, in two parts: artists and albums (a few hundred names,
 * quick), then tracks (every name on the card: most of the second). Each part
 * replaces the lists it covers as it comes; until then the last ones stay. */
typedef struct {
    char *name, *path, *artist, *album; /* album: a track's album value, looked up by the worker */
} RawRow;
typedef struct {
    char text[128];
    int first, count;
    library_index_t *ix[3];
    RawRow rows[3][WINDOW]; /* each list's first window, read by the worker */
    int got[3];
    uint32_t us;
    bool last;
} SearchPart;
static bool search_restart; /* text moved on: look again once the page has been drawn */
static void raw_free(SearchPart *part) {
    for (int k = 0; k < 3; k++)
        for (int i = 0; i < part->got[k]; i++) {
            free(part->rows[k][i].name);
            free(part->rows[k][i].path);
            free(part->rows[k][i].artist);
            free(part->rows[k][i].album);
        }
}
static void search_close(void) {
    for (int k = 0; k < 3; k++) {
        if (search_lists[k].open && search_lists[k].ix)
            library_index_close(search_lists[k].ix);
        search_lists[k] = (List){0};
    }
}
static void search_start(void);
static void search_done(void *user) {
    SearchPart *part = user;
    static const ListKind kinds[3] = {LIST_SEARCH_ARTISTS, LIST_SEARCH_ALBUMS, LIST_SEARCH_TRACKS};
    bool current = !strcmp(part->text, search_text) && !search_again;
    for (int k = part->first; k < part->first + part->count; k++) {
        if (!current) {
            if (part->ix[k])
                library_index_close(part->ix[k]);
            continue;
        }
        if (search_lists[k].open && search_lists[k].ix)
            library_index_close(search_lists[k].ix);
        int n = part->ix[k] ? library_index_count(part->ix[k]) : 0;
        search_lists[k] = (List){.open = true, .kind = kinds[k], .owner = -1, .ix = part->ix[k], .count = n > 0 ? n : 0};
        /* The first window, as the worker read it: drawing the results needs no lock. */
        Fill f = {&search_lists[k]};
        for (int i = 0; i < part->got[k]; i++) {
            RawRow *raw = &part->rows[k][i];
            fill_row(raw->name, raw->path, raw->artist, &f);
            int t = search_lists[k].ids[search_lists[k].filled - 1];
            if (kinds[k] == LIST_SEARCH_TRACKS && raw->album && t >= 0 && tracks_table.rows[t].album < 0)
                tracks_table.rows[t].album = song_album(raw->album, raw->path); /* no lock for its cover */
        }
    }
    raw_free(part);
    fprintf(stderr, "oasis: search \"%s\" %s in %u ms%s\n", part->text, part->first ? "tracks" : "artists and albums",
            part->us / 1000, current ? "" : " (overtaken)");
    if (current)
        search_finished = true;
    if (part->last) {
        search_running = false;
        if (search_again) { /* the text moved on while this ran: after the page is drawn */
            search_again = false;
            search_restart = true;
        }
    }
    free(part);
}
static uint32_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000);
}
typedef struct {
    SearchPart *part;
    int k;
} RawFill;
static bool keep_row(const char *name, const char *path, const char *artist, void *user) {
    RawFill *r = user;
    int i = r->part->got[r->k];
    if (i >= WINDOW)
        return false;
    r->part->rows[r->k][i] = (RawRow){copy(name ? name : ""), path ? copy(path) : NULL, artist ? copy(artist) : NULL};
    r->part->got[r->k] = i + 1;
    return true;
}
static bool first_path(const char *name, const char *path, const char *artist, void *user) {
    (void)name, (void)artist;
    if (path && path[0])
        snprintf(user, 512, "%s", path);
    return false;
}
/* The first of an album's tracks in its own order. Those with no numbers are by name in it, where the lists of albums and
 * the pass over them have whichever the library met first. */
static char *album_track_listed(const char *value) {
    char path[512] = "";
    library_index_t *ix = library_index_open(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_ALBUM, value, LIBRARY_ORDER_DEFAULT, false);
    if (ix) {
        library_index_window(ix, 0, 1, first_path, path);
        library_index_close(ix);
    }
    return path[0] ? copy(path) : NULL;
}
/* An album's first track, for its cover: the search's album rows carry none. */
static char *album_track(const char *value) {
    char path[512];
    return album_first(value, path, sizeof(path)) ? copy(path) : album_track_listed(value);
}
/* The worker's own read of a list's first window, while it has the library. */
static void search_read(SearchPart *part, int k) {
    if (!part->ix[k])
        return;
    RawFill r = {part, k};
    library_index_window(part->ix[k], 0, WINDOW, keep_row, &r);
}
static void search_post(SearchPart *part) {
    if (!gui_post(search_done, part)) { /* nobody to hand it to */
        for (int k = part->first; k < part->first + part->count; k++)
            if (part->ix[k])
                library_index_close(part->ix[k]);
        raw_free(part);
        free(part);
    }
}
static void *search_worker(void *arg) {
    SearchPart *names = arg, *tracks = calloc(1, sizeof(*tracks));
    uint32_t t0 = now_us();
    names->ix[0] = library_index_open(LIBRARY_LIST_ARTISTS, LIBRARY_FILTER_SEARCH, names->text, LIBRARY_ORDER_DEFAULT, false);
    names->ix[1] = library_index_open(LIBRARY_LIST_ALBUMS, LIBRARY_FILTER_SEARCH, names->text, LIBRARY_ORDER_DEFAULT, false);
    search_read(names, 0);
    search_read(names, 1);
    for (int i = 0; i < names->got[1] && i < 6; i++) /* the albums the page shows first */
        if (!names->rows[1][i].path || !names->rows[1][i].path[0]) {
            free(names->rows[1][i].path);
            names->rows[1][i].path = album_track(names->rows[1][i].name);
        }
    names->us = now_us() - t0;
    if (tracks) {
        snprintf(tracks->text, sizeof(tracks->text), "%s", names->text);
        tracks->first = 2;
        tracks->count = 1;
        tracks->last = true;
    } else
        names->last = true;
    search_post(names);
    if (!tracks)
        return NULL;
    t0 = now_us();
    /* One letter is in nearly every title: tracks wait for a second. */
    if (strlen(tracks->text) >= 2)
        tracks->ix[2] =
            library_index_open(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_SEARCH, tracks->text, LIBRARY_ORDER_DEFAULT, false);
    search_read(tracks, 2);
    /* The albums of the tracks the page shows first: what their covers need. */
    for (int i = 0; i < tracks->got[2] && i < 8; i++) {
        char value[512];
        if (tracks->rows[2][i].path && library_track_album_value(tracks->rows[2][i].path, value, sizeof(value)) &&
            value[0])
            tracks->rows[2][i].album = copy(value);
    }
    tracks->us = now_us() - t0;
    search_post(tracks);
    return NULL;
}
static void search_start(void) {
    if (!search_text[0]) {
        search_finished = true;
        return;
    }
    SearchPart *part = calloc(1, sizeof(*part));
    pthread_t t;
    if (!part)
        return;
    snprintf(part->text, sizeof(part->text), "%s", search_text);
    part->first = 0;
    part->count = 2;
    search_running = true;
    if (pthread_create(&t, NULL, search_worker, part)) {
        search_running = false;
        free(part);
        return;
    }
    pthread_detach(t);
}
static void search(const char *text) {
    snprintf(search_text, sizeof(search_text), "%s", text ? text : "");
    if (!search_text[0])
        search_close(); /* nothing to find: nothing shown */
    if (search_running)
        search_again = true;
    else
        search_start();
}
static bool search_busy(void) { return search_running || search_again || search_restart; }
static bool search_changed(void) {
    bool changed = search_finished;
    search_finished = false;
    return changed;
}
static void find_playlists(void) {
    if (playlist_name_count < 0) /* otherwise the names already read: no lock while a search runs */
        refresh_playlists();
    free(found_playlists);
    found_playlists = playlist_name_count > 0 ? malloc((size_t)playlist_name_count * sizeof(int)) : NULL;
    found_count = 0;
    for (int i = 0; search_text[0] && found_playlists && i < playlist_name_count; i++) {
        const char *name = playlist_name_list[playlist_view ? playlist_view[i] : i];
        if (name_holds(name, search_text)) /* katakana by hiragana too, as the engine finds the rest (D515) */
            found_playlists[found_count++] = playlist_id(name);
    }
}
static void album_order(int order) {
    if (order == albums_order)
        return;
    albums_order = order;
    in_order_tell();
    for (int i = 0; i < LISTS; i++) /* the open album lists are in the old order */
        if (lists[i].open && lists[i].kind == LIST_ALBUMS) {
            if (lists[i].ix)
                library_index_close(lists[i].ix);
            lists[i].open = false;
        }
}
static List *list_get(ListKind kind, int owner) {
    if (kind >= LIST_SEARCH_ARTISTS && kind <= LIST_SEARCH_TRACKS) {
        static List none;
        List *l = &search_lists[kind - LIST_SEARCH_ARTISTS];
        if (l->open && l->ix && !search_running && library_index_stale(l->ix)) { /* a rescan meanwhile: look again */
            search(search_text);
            l = &none;
        }
        return l->open ? l : (none = (List){.kind = kind, .owner = -1}, &none);
    }
    List *slot = NULL;
    for (int i = 0; i < LISTS; i++)
        if (lists[i].open && lists[i].kind == kind && lists[i].owner == owner) {
            slot = &lists[i];
            if (slot->ix && library_index_stale(slot->ix)) {
                library_index_close(slot->ix);
                slot->open = false;
            } else {
                slot->used = ++list_clock;
                return slot;
            }
        }
    if (!slot) {
        slot = &lists[0];
        for (int i = 0; i < LISTS; i++) {
            if (!lists[i].open) {
                slot = &lists[i];
                break;
            }
            if (lists[i].used < slot->used)
                slot = &lists[i];
        }
        if (slot->open && slot->ix)
            library_index_close(slot->ix);
    }
    *slot = (List){.open = true, .kind = kind, .owner = owner, .used = ++list_clock, .serial = ++list_serial};
    uint64_t t0 = perf_now();
    slot->ix = open_index(kind, owner);
    slot->count = slot->ix ? library_index_count(slot->ix) : 0;
    perf.opens++;
    perf.open_us += perf_now() - t0;
    if (slot->count < 0)
        slot->count = 0;
    return slot;
}
static bool fill_row(const char *name, const char *path, const char *artist, void *user) {
    List *l = ((Fill *)user)->list;
    if (l->filled >= WINDOW)
        return false;
    int id;
    switch (l->kind) {
    case LIST_ALBUMS:
    case LIST_GENRE_ALBUMS:
    case LIST_RECENT_ALBUMS:
    case LIST_SEARCH_ALBUMS:
        id = album_id(name, path, artist);
        break;
    case LIST_ARTISTS:
    case LIST_ALL_ARTISTS:
    case LIST_SEARCH_ARTISTS:
        id = artist_id(name);
        break;
    case LIST_GENRES:
        id = genre_id(name);
        break;
    default:
        id = path ? track_id(path, name, artist) : -1;
        if (id >= 0 && l->kind == LIST_ALBUM_TRACKS && tracks_table.rows[id].album < 0)
            tracks_table.rows[id].album = l->owner;
    }
    l->ids[l->filled++] = id;
    return true;
}
static void forget_playlist_lists(int playlist) {
    for (int i = 0; i < LISTS; i++)
        if (lists[i].open && lists[i].kind == LIST_PLAYLIST_TRACKS && lists[i].owner == playlist) {
            if (lists[i].ix)
                library_index_close(lists[i].ix);
            lists[i].open = false;
        }
}

/* ---- The next window of a long list, read ahead (D312). A list is read from the library forty rows at a time, as its
 * rows come into view, on the interface's thread: in a fast scroll, a frame that needed the next forty waited for
 * them, 50 ms on the AP80 (the Albums list's slow frames) and 57 ms in All tracks on the M1 Plus, a track's album
 * looked up for each row besides. Once the rows asked for pass the middle of a window, the next one in the way the
 * list moves is read by a worker of its own, from a copy of the list's handle (so nothing the interface closes is in
 * its hands), with each track's album, a few rows each time it holds the library's lock so the interface's own
 * questions to the library wait for those at most. The interface takes the window in when the list gets there: names
 * made into ids as a read on its own thread makes them, no read. Reached while still being read, it is waited for,
 * which is shorter than reading it again; one asked for and not yet begun is let go and read as before. A list a
 * search made, and a jump past the next window (the letter strip), are read as before. ---- */
#define AHEAD_ROWS 5 /* rows read under one hold of the library's lock */
enum { AHEAD_IDLE, AHEAD_ASKED, AHEAD_READING, AHEAD_READY };
static struct {
    pthread_mutex_t lock;
    pthread_cond_t wake, done;
    bool started;
    int state;
    library_index_t *ix; /* the worker's own copy of the list's handle */
    unsigned serial;      /* the List it is for */
    int base, filled;
    bool tracks; /* rows of tracks: each one's album looked up too */
    RawRow rows[WINDOW];
} ahead = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, PTHREAD_COND_INITIALIZER};
static bool ahead_kind(ListKind kind) {
    switch (kind) {
    case LIST_ALBUMS: case LIST_ARTISTS: case LIST_TRACKS: case LIST_ALBUM_TRACKS: case LIST_FAVORITES:
    case LIST_PLAYLIST_TRACKS: case LIST_ALL_ARTISTS: case LIST_GENRES: case LIST_GENRE_ALBUMS: case LIST_MOST_PLAYED:
    case LIST_RECENT_ALBUMS:
        return true;
    default: /* a search's lists are the search's own; the others are no handle of Sonix's */
        return false;
    }
}
static bool ahead_tracks(ListKind kind) {
    return kind == LIST_TRACKS || kind == LIST_FAVORITES || kind == LIST_PLAYLIST_TRACKS || kind == LIST_MOST_PLAYED;
}
/* Under ahead.lock, and never while the worker reads. */
static void ahead_clear(void) {
    for (int i = 0; i < ahead.filled; i++) {
        free(ahead.rows[i].name);
        free(ahead.rows[i].path);
        free(ahead.rows[i].artist);
        free(ahead.rows[i].album);
    }
    ahead.filled = 0;
    if (ahead.ix)
        library_index_close(ahead.ix);
    ahead.ix = NULL;
    ahead.state = AHEAD_IDLE;
}
typedef struct {
    RawRow *rows;
    int got;
} AheadFill;
static bool ahead_row(const char *name, const char *path, const char *artist, void *user) {
    AheadFill *a = user;
    if (a->got >= WINDOW)
        return false;
    a->rows[a->got++] = (RawRow){copy(name ? name : ""), path ? copy(path) : NULL, artist ? copy(artist) : NULL, NULL};
    return true;
}
static void *ahead_worker(void *arg) {
    (void)arg;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 5); /* behind the interface, ahead of the covers */
    pthread_mutex_lock(&ahead.lock);
    for (;;) {
        while (ahead.state != AHEAD_ASKED)
            pthread_cond_wait(&ahead.wake, &ahead.lock);
        ahead.state = AHEAD_READING;
        library_index_t *ix = ahead.ix;
        int base = ahead.base;
        bool tracks = ahead.tracks;
        pthread_mutex_unlock(&ahead.lock);
        static RawRow got[WINDOW]; /* the worker's alone until handed over below */
        AheadFill a = {got, 0};
        while (a.got < WINDOW) {
            int want = WINDOW - a.got < AHEAD_ROWS ? WINDOW - a.got : AHEAD_ROWS, before = a.got;
            if (library_index_window(ix, base + a.got, want, ahead_row, &a) < want || a.got == before)
                break; /* the list's end, or a handle gone stale */
        }
        for (int i = 0; tracks && i < a.got; i++) {
            char value[512];
            if (got[i].path && library_track_album_value(got[i].path, value, sizeof(value)) && value[0])
                got[i].album = copy(value);
        }
        pthread_mutex_lock(&ahead.lock);
        memcpy(ahead.rows, got, sizeof(RawRow) * (size_t)a.got);
        ahead.filled = a.got;
        ahead.state = AHEAD_READY;
        pthread_cond_broadcast(&ahead.done);
    }
    return NULL;
}
/* After a row of `l` was asked for at `position`: the next window that way, if it is time to read it. */
static void ahead_ask(List *l, int position) {
    int way = position > l->last ? 1 : position < l->last ? -1 : l->way;
    l->last = position;
    l->way = way;
    if (!ahead_kind(l->kind) || !l->ix || l->count <= WINDOW)
        return;
    int base = way > 0 && position >= l->base + WINDOW / 2 && l->base + WINDOW < l->count ? l->base + WINDOW
               : way < 0 && position < l->base + WINDOW / 2 && l->base >= WINDOW        ? l->base - WINDOW
                                                                                         : -1;
    if (base < 0)
        return;
    pthread_mutex_lock(&ahead.lock);
    bool asked = ahead.state != AHEAD_IDLE && ahead.serial == l->serial && ahead.base == base;
    if (!asked && ahead.state != AHEAD_READING) { /* one being read is finished first; asked again after */
        ahead_clear();
        if ((ahead.ix = library_index_clone(l->ix))) {
            ahead.serial = l->serial;
            ahead.base = base;
            ahead.tracks = ahead_tracks(l->kind);
            ahead.state = AHEAD_ASKED;
            pthread_t t;
            if (!ahead.started && !pthread_create(&t, NULL, ahead_worker, NULL)) {
                pthread_detach(t);
                ahead.started = true;
            }
            if (ahead.started)
                pthread_cond_signal(&ahead.wake);
            else
                ahead_clear();
        }
    }
    pthread_mutex_unlock(&ahead.lock);
}
/* The window of `l` from `base`, if it was read ahead: true with l's rows filled from it. */
static bool ahead_take(List *l, int base) {
    if (!ahead_kind(l->kind))
        return false;
    pthread_mutex_lock(&ahead.lock);
    bool mine = ahead.state != AHEAD_IDLE && ahead.serial == l->serial && ahead.base == base;
    if (mine && ahead.state == AHEAD_ASKED) { /* not begun: read here, as before */
        ahead_clear();
        mine = false;
    }
    if (mine && ahead.state == AHEAD_READING) {
        uint64_t t0 = perf_now();
        while (ahead.state == AHEAD_READING)
            pthread_cond_wait(&ahead.done, &ahead.lock);
        perf.ahead_waits++;
        perf.ahead_wait_us += perf_now() - t0;
        mine = ahead.state == AHEAD_READY && ahead.serial == l->serial && ahead.base == base;
    }
    if (mine) {
        Fill f = {l};
        for (int i = 0; i < ahead.filled; i++) {
            RawRow *raw = &ahead.rows[i];
            fill_row(raw->name, raw->path, raw->artist, &f);
            int t = l->filled ? l->ids[l->filled - 1] : -1;
            if (ahead.tracks && raw->album && t >= 0 && tracks_table.rows[t].album < 0)
                tracks_table.rows[t].album = song_album(raw->album, raw->path); /* as track_album() would */
        }
        ahead_clear();
        perf.ahead += l->filled > 0;
    }
    pthread_mutex_unlock(&ahead.lock);
    return mine && l->filled > 0;
}
/* What has been played, the last first (D113). The library keeps the latest thousand as entries,
 * and a row's track is looked up only when a list asks for that row. */
static library_history_item_t *history_items;
static int *history_tracks;
static int history_total;
static long long history_seen = -1;
static void history_load(void) {
    long long now = library_history_revision();
    if (now == history_seen)
        return;
    history_seen = now;
    free(history_items);
    free(history_tracks);
    history_items = NULL;
    history_tracks = NULL;
    history_total = library_history_items(&history_items);
    if (history_total > 0)
        history_tracks = malloc((size_t)history_total * sizeof(int));
    if (!history_tracks)
        history_total = 0;
    for (int i = 0; i < history_total; i++)
        history_tracks[i] = -2;
}
static int history_at(int position) {
    history_load();
    if (position < 0 || position >= history_total)
        return -1;
    int i = history_total - 1 - position;
    if (history_tracks[i] == -2) {
        char path[512], name[256], title[256], artist[256];
        history_tracks[i] = -1;
        if (library_history_entry(history_items[i].id, path, sizeof(path), name, sizeof(name)))
            history_tracks[i] = library_track_names(path, title, sizeof(title), artist, sizeof(artist))
                                    ? track_id(path, title, artist)
                                    : track_id(path, name, NULL);
    }
    return history_tracks[i];
}
static long long history_when(int position) {
    history_load();
    return position >= 0 && position < history_total ? history_items[history_total - 1 - position].played_at : 0;
}
static void forget_list(ListKind kind) {
    for (int i = 0; i < LISTS; i++)
        if (lists[i].open && lists[i].kind == kind) {
            if (lists[i].ix)
                library_index_close(lists[i].ix);
            lists[i].open = false;
        }
}
static int replay_gain(void) {
    return (int)replaygain_mode();
}
/* The track loaded measured again against the new setting, as Sonix's own page does: it is heard at once (D287). */
static void replay_gain_reload(void) {
    static device_state_t state;
    device_state_get(&state);
    replaygain_load(&state.metadata);
}
static void replay_gain_set(int mode) {
    replaygain_set_mode((replaygain_mode_t)mode);
    config_save();
    replay_gain_reload();
}
static int replay_gain_preamp(void) {
    return replaygain_preamp_tenths();
}
static void replay_gain_preamp_set(int tenths) {
    replaygain_set_preamp_tenths(tenths);
    replay_gain_reload();
}
static bool replay_gain_now(int *hundredths) { /* D289 */
    double db = replaygain_current_db();
    *hundredths = (int)(db * 100 + (db < 0 ? -0.5 : 0.5));
    return replaygain_active();
}
static void balance_now(bool *on, int *tenths) {
    *on = balance_get_enabled();
    *tenths = balance_get_value();
}
static void balance_change(bool on, int tenths) {
    balance_set_enabled(on);
    balance_set_value(tenths);
    config_save();
}
static const volume_output_t LIMIT_OUTPUTS[LIB_OUTPUTS] = {VOLUME_OUTPUT_PHONES, VOLUME_OUTPUT_BALANCED, VOLUME_OUTPUT_USB};
static void limit_now(bool *on, int percent[LIB_OUTPUTS]) {
    *on = volume_limit_enabled();
    for (int i = 0; i < LIB_OUTPUTS; i++)
        percent[i] = volume_limit(LIMIT_OUTPUTS[i]);
}
static void limit_enable(bool on) {
    volume_limit_set_enabled(on);
    config_save();
}
static void limit_change(int output, int percent) {
    if (output < 0 || output >= LIB_OUTPUTS)
        return;
    volume_limit_set(LIMIT_OUTPUTS[output], percent);
    config_save();
}
/* The R3 Pro II's audio board (D236): two CS43198 behind the HBC3000, the board Sonix was first written for, so it
 * is the one none of Sonix's other board tests answers for. Its filter, NOS, DRE, gain and DSD compensation are the
 * mixer controls alsa-controls.h already writes ("Digital Filter", "NOS_EN", "DRE_EN"), kept under SonixOS's own keys.
 * Only on that player, by Oasis's own row: a player not yet known gets no page from a guess. */
static bool cs43198_board(void) {
    return !alsa_board_is_darwin() && !alsa_board_is_cs43131() && !alsa_board_is_es9219() && !alsa_board_is_es9069q() &&
           !strcmp(oasis_device()->product, "R3 Pro II");
}
/* The Surfans F28's ES9018K2M (D261), told by Oasis's own row, as the R3 Pro II's board is: Oasis's other players are
 * built against a Sonix with no such board to ask (D277). Its filter is the control Sonix's f28-oasis writes for it,
 * "ES9018_K2M Digital Filter", whose handler knows two: 0 fast roll-off, anything else slow. HiBy's own four names
 * do not move its register 7 (read on the unit). Its gain is Sonix's Low and High, the MDB and HDB volume tables that
 * HiBy's ot_devices.json has for the F28 (D265). No NOS, and no DSD compensation, its DSD going to it as PCM. */
static bool es9018k2m_board(void) {
    return !alsa_board_is_darwin() && !alsa_board_is_cs43131() && !alsa_board_is_es9219() && !alsa_board_is_es9069q() &&
           !strcmp(oasis_device()->product, "F28");
}
/* The M1 Plus's digital output (D494): S/PDIF from the 3.5 mm socket in place of its sound. Shanling's player sends
 * its one command whatever is plugged in or playing and looks at nothing else, so nothing is asked here either. */
static bool digital_out_there(void) {
#ifdef ES9069Q_HAS_DIGITAL_OUT
    return oasis_device()->digital_out && alsa_board_is_es9069q();
#else
    return false;
#endif
}
static bool digital_out_kept(void) { return config_get_bool("audio", "digital_out", false); }
static void digital_out_tell(bool on) {
#ifdef ES9069Q_HAS_DIGITAL_OUT
    es9069q_set_digital(on);
#else
    (void)on;
#endif
}
/* D168: gapless and the fade at a track's ends (the stock player's "Crossfade") are the engine's, under SonixOS's
 * own keys; where a last session left off, and the level a start sets, are Oasis's own keys. */
static int play_setting(int which) {
    switch (which) {
    case PLAY_GAPLESS:
        return audio_get_gapless();
    case PLAY_CROSSFADE:
        return config_get_bool("audio", "fade", false) ? (int)config_get_int("audio", "fade_seconds", 3) : 0;
    case PLAY_RESUME:
        return config_get_int("player", "resume_position", 1) != 0;
    case PLAY_START_VOLUME:
        return (int)config_get_int("player", "start_volume", 0);
    case PLAY_DRE: /* D170; the R3 Pro II's is the codec's own switch (D236) */
        return cs43198_board() ? get_dac_dre() : audio_dre_supported() ? audio_get_dre() : -1;
    case PLAY_DSD_PCM:
        return config_get_bool("audio", "dsd_to_pcm", false);
    case PLAY_DSD_SENT: /* D483: with a track up, what the engine opened; with none, what it would */
        if (audio_get_status() != AUDIO_STATUS_STOPPED)
            return !get_dac_dop();
#ifdef USBAUDIO_HAS_DOP_LEVEL
        if (!usbaudio_takes_dop())
            return 1;
#endif
        return es9018k2m_board() || config_get_bool("audio", "dsd_to_pcm", false);
    case PLAY_LINEOUT: /* D193 */
        return lineout_is_active();
    case PLAY_LINEOUT_BLOCK: /* as the engine refuses it, said before asking */
        return usbaudio_active()                                ? 4
               : volume_profile_is_bluetooth()           ? 2
               : headphone_jack_state() == JACK_NONE     ? 1
               : headphone_jack_state() == JACK_BALANCED ? 3
                                                         : 0;
    case PLAY_REMOTE: /* D390: HiBy's module for them, off until told to be on */
        return headset_supported() ? headset_controls_enabled() : -1;
    case PLAY_SHUFFLE_ALBUMS: /* D407: the engine's own key, player.shuffle_albums */
#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
        return device_state_shuffle_albums();
#else
        return -1;
#endif
    case PLAY_NEXT_IN_ORDER: /* D450: likewise, player.albums_in_order */
#ifdef DEVICE_STATE_HAS_ALBUMS_IN_ORDER
        return device_state_albums_in_order();
#else
        return -1;
#endif
    case PLAY_DIGITAL_OUT:
        return digital_out_there() ? digital_out_kept() : -1;
    default:
        return 0;
    }
}
static void play_setting_set(int which, int value) {
    switch (which) {
    case PLAY_GAPLESS:
        config_set_int("audio", "gapless", value != 0);
        audio_set_gapless(value != 0);
        break;
    case PLAY_CROSSFADE:
        config_set_bool("audio", "fade", value > 0);
        if (value > 0)
            config_set_int("audio", "fade_seconds", value);
        audio_set_fade(value > 0, (int)config_get_int("audio", "fade_seconds", 3));
        break;
    case PLAY_RESUME:
        config_set_int("player", "resume_position", value != 0);
        break;
    case PLAY_START_VOLUME:
        config_set_int("player", "start_volume", value < 0 ? 0 : value > 100 ? 100 : value);
        break;
    case PLAY_DRE: /* D170: written to the converter at once, and after every start while off */
        if (cs43198_board()) { /* D236: "DRE_EN", under SonixOS's own key */
            config_set_int("audio", "dac_dre", value != 0);
            set_dac_dre(value != 0);
            break;
        }
        config_set_bool("audio", "dre", value != 0);
        audio_set_dre(value != 0);
        break;
    case PLAY_DSD_PCM: /* from the next DSD track */
        config_set_bool("audio", "dsd_to_pcm", value != 0);
        break;
    case PLAY_LINEOUT: /* D193: the level and the route; nothing kept, so a start never comes up at full level */
        lineout_set(value != 0);
        return;
    case PLAY_REMOTE: /* D390: kept, and the module told at once; headset_init() tells it at each start */
        headset_set_controls_enabled(value != 0);
        return;
    case PLAY_SHUFFLE_ALBUMS: /* D407: kept at once; what plays and what is queued are left as they are */
#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
        device_state_set_shuffle_albums(value != 0);
#endif
        return;
    case PLAY_NEXT_IN_ORDER: /* D450: the same; the engine turns either off as the other goes on */
#ifdef DEVICE_STATE_HAS_ALBUMS_IN_ORDER
        device_state_set_albums_in_order(value != 0);
#endif
        return;
    case PLAY_DIGITAL_OUT: /* D494: at once, under what plays, and kept */
        if (!digital_out_there())
            return;
        config_set_bool("audio", "digital_out", value != 0);
        digital_out_tell(value != 0);
        break;
    default:
        return;
    }
    config_save();
}
void lib_sonix_count_plays(void) {
    char file[512] = "";
    double position = 0, duration = 0;
    audio_get_current_file(file, sizeof(file));
    audio_get_progress(&position, &duration);
    playcount_playback_t now = {.playing = audio_get_status() == AUDIO_STATUS_PLAYING,
                                .file = file,
                                .position = position,
                                .duration = duration,
                                .skip = radio_is_active() || audiobook_is_playing() || podcastcache_is_episode(file)};
    playcount_note_playback(&now);
}
/* The second card (D411): in, and read with the first's; or there and not to be read. Its entries follow it in
 * open_library (second_card.c). */
static char second_card[200];
static bool second_unreadable, second_told;
static SecondCard second_now;
#ifdef LIBRARY_HAS_SECOND_ROOT
static const char *second_root(void) { return second_card[0] ? SECOND_CARD_ROOT : ""; }
#else /* the F28's Sonix, with one slot */
static const char *second_root(void) { return ""; }
#endif
static bool second_waiting(void) { return second_now.waiting; }
void lib_sonix_second(const char *card, bool unreadable) {
    snprintf(second_card, sizeof(second_card), "%s", card);
    second_unreadable = unreadable;
    second_told = true;
}
void lib_sonix_second_unreadable(bool unreadable) { second_unreadable = unreadable; }
bool lib_sonix_second_came(void) { return second_now.came; }
static bool on_second_card(const char *path) {
    return !strncmp(path, SECOND_CARD_ROOT "/", sizeof(SECOND_CARD_ROOT));
}
/* A file as it is said: from its card's top, and that it is the second's where it is. */
static void file_said(const char *path, char *out, size_t size) {
    size_t card = strlen(scan_card);
    if (on_second_card(path))
        snprintf(out, size, "%s/%s", oasis_words("Second card"), path + sizeof(SECOND_CARD_ROOT));
    else
        snprintf(out, size, "%s", card && !strncmp(path, scan_card, card) && path[card] == '/' ? path + card + 1 : path);
}
static void detail(LibDetail *out, int *n, int max, const char *name, const char *value) {
    if (*n >= max || !value || !value[0])
        return;
    snprintf(out[*n].name, sizeof(out[*n].name), "%s", name);
    snprintf(out[*n].value, sizeof(out[*n].value), "%s", value);
    (*n)++;
}
static int system_details(LibDetail *out, int max) {
    char text[80], used[24], total[24], slot[64];
    int n = 0;
    struct statvfs card, other;
    detail(out, &n, max, "Device", sysinfo_device_name());
    detail(out, &n, max, "Serial number", sysinfo_serial_number());
    detail(out, &n, max, "DAC", sysinfo_dac_info());
    detail(out, &n, max, "System version", sysinfo_os_version());
    /* None where the system says only zeros, as the M1 Plus's launcher image does (D207). */
    const char *build = sysinfo_build_version();
    if (build && strspn(build, "0") != strlen(build))
        detail(out, &n, max, "Firmware build", build);
    if (scan_card[0] && !statvfs(scan_card, &card) && card.f_blocks) {
        uint64_t size = (uint64_t)card.f_blocks * card.f_frsize, left = (uint64_t)card.f_bavail * card.f_frsize;
        sysinfo_format_size(size - left, used, sizeof(used));
        sysinfo_format_size(size, total, sizeof(total));
        oasis_card_words(text, sizeof(text), used, total, card.f_flag & ST_RDONLY); /* D504 */
        detail(out, &n, max, "Card", text);
    } else
        detail(out, &n, max, "Card", oasis_words("No card"));
    if (second_unreadable)
        detail(out, &n, max, "Second card slot", oasis_words("Cannot be read"));
    else if (second_root()[0] && !statvfs(second_root(), &other) && other.f_blocks) { /* D411 */
        uint64_t size = (uint64_t)other.f_blocks * other.f_frsize, left = (uint64_t)other.f_bavail * other.f_frsize;
        sysinfo_format_size(size - left, used, sizeof(used));
        sysinfo_format_size(size, total, sizeof(total));
        oasis_card_words(text, sizeof(text), used, total, other.f_flag & ST_RDONLY);
        detail(out, &n, max, "Second card slot", text);
    } else if (sysinfo_second_slot(slot, sizeof(slot))) /* Sonix's own words, or a size */
        detail(out, &n, max, "Second card slot",
               !strcmp(slot, tr("system_slot_empty")) ? oasis_words("Empty") : !strcmp(slot, tr("system_slot_card")) ? oasis_words("A card") : slot);
    return n;
}
static int track_details(int track, LibDetail *out, int max) {
    Row *r = row(&tracks_table, track);
    struct stat st;
    if (!r || !r->key || stat(r->key, &st))
        return 0;
    static song_metadata_t tags;
    char text[80];
    int n = 0;
    const char *file = r->key, *slash = strrchr(file, '/');
    metadata_read(file, &tags);
    detail(out, &n, max, "Title", tags.title[0] ? tags.title : slash ? slash + 1 : file);
    detail(out, &n, max, "Artist", tags.artist);
    detail(out, &n, max, "Album artist", tags.album_artist);
    detail(out, &n, max, "Album", tags.album);
    detail(out, &n, max, "Genre", tags.genre);
    snprintf(text, sizeof(text), "%d", tags.year);
    if (tags.year > 0)
        detail(out, &n, max, "Year", text);
    snprintf(text, sizeof(text), "%d", tags.track_number);
    if (tags.track_number > 0)
        detail(out, &n, max, "Track", text);
    snprintf(text, sizeof(text), "%d", tags.disc_number);
    if (tags.disc_number > 0)
        detail(out, &n, max, "Disc", text);
    /* From the file's own header, opened and closed without decoding. */
    int bits = 0, channels = 0, kbps = 0;
    double rate = 0, seconds = 0;
    bool lossy = false;
    char codec[16] = "";
    decode_format_t format = decode_detect_format(file);
    decoder_t *dec = format != DECODE_FORMAT_UNKNOWN ? decoder_open_info(file, format) : NULL;
    if (dec) {
        bits = decoder_source_bits(dec);
        channels = decoder_channels(dec);
        rate = decoder_sample_rate(dec);
        snprintf(codec, sizeof(codec), "%s", decoder_codec_name(dec));
        kbps = decoder_bitrate_kbps(dec);
        lossy = decoder_is_lossy(dec);
        uint64_t frames = decoder_total_pcm_frames(dec);
        if (rate > 0 && frames > 0)
            seconds = (double)frames / rate;
        decoder_close(dec);
    }
    if (lossy && kbps > 0)
        snprintf(text, sizeof(text), "%s, %d kbps", codec[0] ? codec : oasis_words("Lossy"), kbps);
    else if (rate > 0)
        oasis_format_words(text, sizeof(text), codec, bits > 0 ? bits : 16, rate / 1000.0, channels); /* D503 */
    else
        text[0] = 0;
    detail(out, &n, max, "Format", text);
    if (!lossy && seconds > 0.5) {
        snprintf(text, sizeof(text), "%d kbps", (int)((double)st.st_size * 8.0 / seconds / 1000.0 + 0.5));
        detail(out, &n, max, "Bitrate", text);
    }
    if (seconds > 0.5) {
        int whole = (int)(seconds + 0.5);
        snprintf(text, sizeof(text), "%d:%02d", whole / 60, whole % 60);
        detail(out, &n, max, "Length", text);
    }
    if (tags.has_track_gain) {
        oasis_gain_words(text, sizeof(text), tags.track_gain_db, tags.track_peak);
        detail(out, &n, max, "Track gain", text);
    }
    if (tags.has_album_gain) {
        oasis_gain_words(text, sizeof(text), tags.album_gain_db, tags.album_peak);
        detail(out, &n, max, "Album gain", text);
    }
    /* What Oasis measured, where it is what playback uses: for what the tags lack, or in place of them
     * after Measure everything; not once it is written into the tags themselves (D148, D149). */
    RgFigures measured;
    if (rg_figures(file, &measured) && !measured.written) {
        if (measured.over || !tags.has_track_gain) {
            oasis_gain_words(text, sizeof(text), measured.tg, measured.tp);
            detail(out, &n, max, "Measured track gain", text);
        }
        if (measured.album && (measured.over || !tags.has_album_gain)) {
            oasis_gain_words(text, sizeof(text), measured.ag, measured.ap);
            detail(out, &n, max, "Measured album gain", text);
        }
    }
    snprintf(text, sizeof(text), "%.1f MB", st.st_size / (1024.0 * 1024.0));
    detail(out, &n, max, "Size", text);
    char said[700];
    file_said(file, said, sizeof(said));
    detail(out, &n, max, "File", said);
    return n;
}
static int book_list_count(ListKind kind, int owner);
static int book_list_at(ListKind kind, int owner, int position);
static int podcast_list(ListKind kind, int owner, int **ids);
/* How many albums, artists, tracks and genres the whole library has, kept by Sonix's revision of its tracks, which a
 * scan, a card change and a filing again all move (D310). About and Music count these, and a list let go from the eight
 * kept was opened again for its count alone: About's first build after Playlists was 281 ms on the AP80, two of the
 * library's largest lists sorted again, where the builds after it took about 20. An open list answers as before. */
static struct {
    unsigned at;
    int count;
} totals[LIST_GENRES + 1];
static bool total_kept(ListKind kind, int owner) {
    return owner < 0 && (kind == LIST_ALBUMS || kind == LIST_ARTISTS || kind == LIST_ALL_ARTISTS || kind == LIST_TRACKS ||
                         kind == LIST_GENRES);
}
static int library_total(ListKind kind) {
    unsigned now = library_revision(LIBRARY_LIST_TRACKS);
    bool open = false;
    for (int k = 0; k < LISTS && !open; k++)
        open = lists[k].open && lists[k].kind == kind && lists[k].owner < 0;
    if (!open && now && totals[kind].at == now)
        return totals[kind].count;
    int n = list_get(kind, -1)->count;
    totals[kind].at = now;
    totals[kind].count = n;
    return n;
}
static int count(ListKind kind, int owner) {
    if (kind == LIST_HISTORY) {
        history_load();
        return history_total;
    }
    if (LIST_IS_BOOKS(kind))
        return book_list_count(kind, owner);
    if (LIST_IS_PODCASTS(kind))
        return podcast_list(kind, owner, NULL);
    if (kind == LIST_PLAYLISTS) {
        playlists_look();
        if (playlist_name_count < 0 || playlists_named_at != playlists_now()) /* as they were read: D309 */
            refresh_playlists();
        return playlist_name_count;
    }
    if (kind == LIST_SEARCH_PLAYLISTS) {
        find_playlists();
        return found_count;
    }
    if (total_kept(kind, owner))
        return library_total(kind);
    return list_get(kind, owner)->count;
}
static int at(ListKind kind, int owner, int position) {
    if (kind == LIST_HISTORY)
        return history_at(position);
    if (LIST_IS_BOOKS(kind))
        return book_list_at(kind, owner, position);
    if (LIST_IS_PODCASTS(kind)) {
        int *ids = NULL, n = podcast_list(kind, owner, &ids);
        return position >= 0 && position < n ? ids[position] : -1;
    }
    if (kind == LIST_SEARCH_PLAYLISTS)
        return position >= 0 && position < found_count ? found_playlists[position] : -1;
    if (kind == LIST_PLAYLISTS) {
        if (playlist_name_count < 0)
            refresh_playlists();
        return position >= 0 && position < playlist_name_count && playlist_view
                   ? playlist_id(playlist_name_list[playlist_view[position]])
                   : -1;
    }
    List *l = list_get(kind, owner);
    if (position < 0 || position >= l->count || !l->ix)
        return -1;
    if (position < l->base || position >= l->base + l->filled) {
        l->base = position - position % WINDOW;
        l->filled = 0;
        if (!ahead_take(l, l->base)) { /* read ahead by its worker (D312), or read here as before */
            l->filled = 0;
            Fill f = {l};
            uint64_t t0 = perf_now();
            library_index_window(l->ix, l->base, WINDOW, fill_row, &f);
            perf.windows++;
            perf.window_us += perf_now() - t0;
        }
        if (position >= l->base + l->filled)
            return -1;
    }
    ahead_ask(l, position);
    return l->ids[position - l->base];
}
static char letter(const char *name) {
    return library_index_letter(name ? name : "");
}
static bool buckets(ListKind kind, int owner, int counts[LIB_INDEX_SLOTS]) {
    if (kind == LIST_PLAYLISTS || kind >= LIST_SEARCH_ARTISTS)
        return false;
    List *l = list_get(kind, owner);
    return l->ix && l->count > 40 && library_index_buckets(l->ix, counts);
}

static Table *table_of(ItemType type) {
    return type == ITEM_GENRE ? &genres_table : type == ITEM_ALBUM ? &albums_table : type == ITEM_ARTIST ? &artists_table
                              : type == ITEM_TRACK                   ? &tracks_table
                              : type == ITEM_BOOK                    ? &books_table
                              : type == ITEM_SHOW                    ? &shows_table
                              : type == ITEM_EPISODE                 ? &episodes_table
                                                                     : &playlists_table;
}
static int book_id(const char *path, const char *name);
static int episode_id(const char *path);
static int show_named(const char *name);
static bool item_key(Item i, char *out, size_t size) {
    Row *r = row(table_of(i.type), i.id);
    return r && snprintf(out, size, "%s", r->key) < (int)size;
}
static int item_from_key(ItemType type, const char *key) {
    struct stat st;
    switch (type) {
    case ITEM_ALBUM: {
        int a = album_id(key, NULL, NULL);
        return count(LIST_ALBUM_TRACKS, a) > 0 ? a : -1;
    }
    case ITEM_ARTIST: {
        int a = artist_id(key);
        return a >= 0 && count(LIST_ALBUMS, a) > 0 ? a : -1;
    }
    case ITEM_TRACK:
        return stat(key, &st) ? -1 : track_id(key, NULL, NULL);
    case ITEM_PLAYLIST:
        return library_playlist_exists(key) ? playlist_id(key) : -1;
    case ITEM_BOOK:
        return stat(key, &st) ? -1 : book_id(key, NULL);
    case ITEM_SHOW:
        return show_named(key);
    case ITEM_EPISODE:
        return stat(key, &st) ? -1 : episode_id(key);
    }
    return -1;
}
/* A track to take an album's cover and details from: its first, once that is known; and as it is now, for a row no list has
 * come to since a scan, as a pinned album's (D468). */
static const char *album_path(int album) {
    Row *r = row(&albums_table, album);
    char first[700];
    if (r && (!r->path || r->by_song || r->gen != lib_gen) && album_first(r->key, first, sizeof(first))) {
        if (!r->path || strcmp(r->path, first)) {
            free(r->path);
            r->path = copy(first);
        }
        r->by_song = 0;
    }
    if (r && !r->path) {
        int t = at(LIST_ALBUM_TRACKS, album, 0);
        r = row(&albums_table, album);
        if (t >= 0) {
            r->path = copy(tracks_table.rows[t].path);
            r->by_song = 1;
        }
    }
    return r ? r->path : NULL;
}
static const char *title(Item i) {
    Row *r = row(table_of(i.type), i.id);
    return r && r->title ? r->title : "Unknown";
}
/* ---- How many albums each album artist has, and the oldest of them (the
 * picture on the artist's row, D49): one pass over the albums by year on a
 * worker when the library opens (a few hundred rows, under the library's
 * lock a window at a time), handed to the UI thread to file by artist id. ---- */
static int *artist_albums, *artist_picture, artist_albums_cap; /* by artist id; 0 and -1: not known */
static bool album_counts_finished;
typedef struct {
    char *artist, *album, *path;
} AlbumSeen;
typedef struct {
    AlbumSeen *seen;
    int count, cap;
    uint32_t us;
} AlbumArtists;
static bool keep_album_artist(const char *name, const char *path, const char *artist, void *user) {
    AlbumArtists *a = user;
    if (!artist || !artist[0] || !name)
        return true;
    if (a->count == a->cap) {
        int cap = a->cap ? a->cap * 2 : 512;
        AlbumSeen *seen = realloc(a->seen, (size_t)cap * sizeof(AlbumSeen));
        if (!seen)
            return false;
        a->seen = seen;
        a->cap = cap;
    }
    a->seen[a->count++] = (AlbumSeen){copy(artist), copy(name), path ? copy(path) : NULL};
    return true;
}
static void album_artists_free(AlbumArtists *a) {
    for (int i = 0; i < a->count; i++) {
        free(a->seen[i].artist);
        free(a->seen[i].album);
        free(a->seen[i].path);
    }
    free(a->seen);
    free(a);
}
/* The counting pass runs once a session and again after each scan that changed
 * the library (D60); one at a time, and one that counted a library a scan has
 * since changed is thrown away and run again. On the UI thread. */
static bool counts_running, counts_stale;
static void *album_counts_worker(void *arg);
static void art_ask(void);
static void art_owed(void);
static bool art_wanted;
/* A scan of Files' own (D229), a few songs moved or deleted, or of a small sync's (D224): the covers in hand stay. The pass
 * after it is as after any other since D468: a look at each album's folder, and the decoder held only for what has changed,
 * where it was held for every album (36 s on the RS2 II's 850, with the screen's covers waiting on it). */
static bool reset_keeps_covers, files_scan_quiet, scan_quiet;
/* The next scan is a small one asked for elsewhere: a sync that changed a few folders (D224). */
void lib_sonix_scan_quiet_next(void) { files_scan_quiet = true; }
static void counts_start(void) {
    if (artist_albums_cap) {
        memset(artist_albums, 0, (size_t)artist_albums_cap * sizeof(int));
        memset(artist_picture, 0xff, (size_t)artist_albums_cap * sizeof(int));
    }
    album_counts_finished = false;
    pthread_t counter;
    counts_running = pthread_create(&counter, NULL, album_counts_worker, NULL) == 0;
    if (counts_running)
        pthread_detach(counter);
}
static void album_counts_done(void *user) {
    AlbumArtists *a = user;
    counts_running = false;
    if (counts_stale) {
        counts_stale = false;
        album_artists_free(a);
        counts_start();
        return;
    }
    if (art_wanted) /* the screen's own work is done: the covers can be made ahead */
        art_ask();
    int artists = 0;
    for (int i = 0; i < a->count; i++) {
        int id = artist_id(a->seen[i].artist);
        if (id < 0)
            continue;
        if (id >= artist_albums_cap) {
            int cap = artist_albums_cap ? artist_albums_cap : 256;
            while (cap <= id)
                cap *= 2;
            int *grown = realloc(artist_albums, (size_t)cap * sizeof(int));
            if (!grown)
                break;
            artist_albums = grown;
            if (!(grown = realloc(artist_picture, (size_t)cap * sizeof(int))))
                break;
            artist_picture = grown;
            memset(artist_albums + artist_albums_cap, 0, (size_t)(cap - artist_albums_cap) * sizeof(int));
            memset(artist_picture + artist_albums_cap, 0xff, (size_t)(cap - artist_albums_cap) * sizeof(int));
            artist_albums_cap = cap;
        }
        artists += !artist_albums[id];
        artist_albums[id]++;
        if (artist_picture[id] < 0) /* by year: the first is the oldest */
            artist_picture[id] = album_id(a->seen[i].album, a->seen[i].path, a->seen[i].artist);
    }
    fprintf(stderr, "oasis: album counts for %d artists (%d albums) in %u ms\n", artists, a->count, a->us / 1000);
    album_artists_free(a);
    album_counts_finished = true;
    lib_subtitles_changed = true;
}
/* ---- How many albums each year has (D50), for the decade picker beside the
 * Albums list by year: Sonix's list of years, then each year's albums (about
 * 65 short lists on the card), on the same worker after the album counts,
 * handed to the UI thread. Those lists are also where the rows' years come
 * from (D64): each album is in one, the year it sorts by. ---- */
typedef struct {
    char *album; /* the album's value */
    int year;
} Dated;
typedef struct {
    int n, cap, *years, *counts;
    Dated *dated; /* by value, for album_year to look up */
    int dated_n, dated_cap, reading; /* reading: the year whose list is being read */
} YearCounts;
static YearCounts year_counts; /* the UI thread's, years ascending */
static bool keep_dated(const char *name, const char *path, const char *artist, void *user) {
    (void)path, (void)artist;
    YearCounts *y = user;
    if (!name || !name[0])
        return true;
    if (y->dated_n == y->dated_cap) {
        int cap = y->dated_cap ? y->dated_cap * 2 : 512;
        Dated *dated = realloc(y->dated, (size_t)cap * sizeof(Dated));
        if (!dated)
            return false;
        y->dated = dated;
        y->dated_cap = cap;
    }
    y->dated[y->dated_n++] = (Dated){copy(name), y->reading};
    return true;
}
static int dated_order(const void *a, const void *b) {
    return strcmp(((const Dated *)a)->album, ((const Dated *)b)->album);
}
static bool keep_year(const char *name, const char *path, const char *artist, void *user) {
    (void)path, (void)artist;
    YearCounts *y = user;
    int year = name ? atoi(name) : 0;
    if (year < 1000) /* the undated are what the dated leave */
        return true;
    if (y->n == y->cap) {
        int cap = y->cap ? y->cap * 2 : 64;
        int *years = realloc(y->years, (size_t)cap * sizeof(int));
        if (!years)
            return false;
        y->years = years;
        y->cap = cap;
    }
    y->years[y->n++] = year;
    return true;
}
static void year_counts_clear(YearCounts *y) {
    free(y->years);
    free(y->counts);
    for (int i = 0; i < y->dated_n; i++)
        free(y->dated[i].album);
    free(y->dated);
}
static void year_counts_free(YearCounts *y) {
    year_counts_clear(y);
    free(y);
}
static void years_done(void *user) {
    YearCounts *y = user;
    year_counts_clear(&year_counts);
    year_counts = *y;
    free(y);
    lib_subtitles_changed = true; /* an Albums list by year open now gets its picker, its rows their years */
}
static void years_count(void) {
    YearCounts *y = calloc(1, sizeof(*y));
    if (!y)
        return;
    uint32_t t0 = now_us();
    library_index_t *ix = library_index_open(LIBRARY_LIST_YEARS, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    for (int offset = 0, got; ix; offset += got)
        if ((got = library_index_window(ix, offset, 20, keep_year, y)) < 20)
            break;
    if (ix)
        library_index_close(ix);
    y->counts = calloc((size_t)(y->n ? y->n : 1), sizeof(int));
    if (!y->counts) {
        year_counts_free(y);
        return;
    }
    for (int i = 0; i < y->n; i++) {
        char value[16];
        snprintf(value, sizeof(value), "%d", y->years[i]);
        library_index_t *one = library_index_open(LIBRARY_LIST_ALBUMS, LIBRARY_FILTER_YEAR, value,
                                                  LIBRARY_ORDER_DEFAULT, false);
        y->counts[i] = one ? library_index_count(one) : 0;
        y->reading = y->years[i];
        for (int offset = 0, got; one && offset < y->counts[i]; offset += got)
            if ((got = library_index_window(one, offset, 20, keep_dated, y)) < 20)
                break;
        if (one)
            library_index_close(one);
    }
    qsort(y->dated, (size_t)y->dated_n, sizeof(Dated), dated_order);
    for (int i = 0, j = y->n - 1; i < j; i++, j--) { /* the list runs latest first */
        int t = y->years[i];
        y->years[i] = y->years[j];
        y->years[j] = t;
        t = y->counts[i];
        y->counts[i] = y->counts[j];
        y->counts[j] = t;
    }
    fprintf(stderr, "oasis: album years for %d years (%d albums) in %u ms\n", y->n, y->dated_n,
            (now_us() - t0) / 1000);
    if (!gui_post(years_done, y))
        year_counts_free(y);
}
static int album_year(int album) {
    Row *r = row(&albums_table, album);
    if (!r || !year_counts.dated_n)
        return 0;
    Dated key = {r->key, 0};
    const Dated *d = bsearch(&key, year_counts.dated, (size_t)year_counts.dated_n, sizeof(Dated), dated_order);
    return d ? d->year : 0;
}
static int album_years(int *years, int *counts, int max) {
    int n = year_counts.n < max ? year_counts.n : max;
    for (int i = 0; i < n; i++) {
        years[i] = year_counts.years[i];
        counts[i] = year_counts.counts[i];
    }
    return n;
}
static void background(void);
static void *album_counts_worker(void *arg) {
    (void)arg;
    background();
    AlbumArtists *a = calloc(1, sizeof(*a));
    if (!a)
        return NULL;
    uint32_t t0 = now_us();
    library_index_t *ix = library_index_open(LIBRARY_LIST_ALBUMS, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_YEAR, false);
    if (!ix)
        ix = library_index_open(LIBRARY_LIST_ALBUMS, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    /* A short window at a time: the screen may want the lock in between. */
    for (int offset = 0, got; ix; offset += got)
        if ((got = library_index_window(ix, offset, 20, keep_album_artist, a)) < 20)
            break;
    if (ix)
        library_index_close(ix);
    a->us = now_us() - t0;
    if (!gui_post(album_counts_done, a)) /* nobody to hand it to */
        album_artists_free(a);
    years_count();
    return NULL;
}
static const char *book_author(int b);
/* A playlist row's count and the album its cover comes from: read once an epoch (D309). The album is its first shown
 * track's (the library has it, or its file was on the card: Sonix's rule for what a playlist shows), from its own list
 * where that is open (its page), else from its first entries read a few at a time, which is a short read where opening
 * its list sorts all of it; and only past those, from a list opened for that row alone and closed at once. So a row of
 * Playlists never pushes one of the eight kept lists out. */
static int playlist_first_shown(const char *key) {
    library_playlist_row_t page[4]; /* two kilobytes each: a few at a time (library.h) */
    for (int offset = 0; offset < 32;) {
        int got = library_playlist_page(key, offset, 4, page);
        for (int k = 0; k < got; k++) {
            char value[512];
            uint64_t t0 = perf_now();
            bool in_library = library_track_album_value(page[k].path, value, sizeof(value));
            perf.albums++;
            perf.album_us += perf_now() - t0;
            if (!page[k].present && !in_library)
                continue;
            int t = track_id(page[k].path, page[k].title, page[k].artist);
            if (t >= 0 && in_library && value[0] && tracks_table.rows[t].album < 0) /* as track_album() files it */
                tracks_table.rows[t].album = song_album(value, page[k].path);
            return t;
        }
        if (got < 4)
            return -1; /* no more: none is shown */
        offset += got;
    }
    return -2; /* none shown among the first: the list itself says */
}
static int playlist_tracks(int playlist, const char *key) {
    PlaylistRow *p = playlist_row(playlist);
    playlists_look();
    if (p && p->tracks_at == playlists_now())
        return p->tracks;
    int n = library_playlist_count(key);
    if (p) {
        p->tracks = n;
        p->tracks_at = playlists_now();
    }
    return n;
}
static int playlist_first_album(int playlist) {
    PlaylistRow *p = playlist_row(playlist);
    playlists_look();
    if (p && p->album_at == playlists_now())
        return p->album;
    unsigned epoch = playlists_now();
    bool open = false;
    for (int k = 0; k < LISTS && !open; k++)
        open = lists[k].open && lists[k].kind == LIST_PLAYLIST_TRACKS && lists[k].owner == playlist;
    int first = -1;
    Row *r = row(&playlists_table, playlist);
    if (open)
        first = at(LIST_PLAYLIST_TRACKS, playlist, 0);
    else if (r && (first = playlist_first_shown(r->key)) == -2) {
        List one = {.open = true, .kind = LIST_PLAYLIST_TRACKS, .owner = playlist};
        Fill f = {&one};
        uint64_t t0 = perf_now();
        library_index_t *ix = open_index(LIST_PLAYLIST_TRACKS, playlist);
        perf.opens++;
        perf.open_us += perf_now() - t0;
        if (ix && library_index_count(ix) > 0) {
            t0 = perf_now();
            library_index_window(ix, 0, 1, fill_row, &f);
            perf.windows++;
            perf.window_us += perf_now() - t0;
        }
        if (ix)
            library_index_close(ix);
        first = one.filled ? one.ids[0] : -1;
    }
    int album = first >= 0 ? track_album(first) : -1;
    if (p) {
        p->album = album;
        p->album_at = epoch;
    }
    return album;
}
static void subtitle(Item i, char *out, size_t size) {
    Row *r;
    out[0] = 0;
    if (i.type == ITEM_BOOK) {
        snprintf(out, size, "%s", book_author(i.id));
        return;
    }
    if (i.type == ITEM_SHOW) {
        int n = podcast_list(LIST_EPISODES, i.id, NULL);
        snprintf(out, size, n == 1 ? "1 episode" : "%d episodes", n);
        return;
    }
    if (i.type == ITEM_EPISODE) {
        r = row(&episodes_table, i.id);
        if (r && r->artist >= 0)
            snprintf(out, size, "%s", shows_table.rows[r->artist].title);
        return;
    }
    if (i.type == ITEM_ALBUM && (r = row(&albums_table, i.id)) && r->artist >= 0)
        snprintf(out, size, "%s", artists_table.rows[r->artist].title);
    else if (i.type == ITEM_TRACK && (r = row(&tracks_table, i.id)) && r->artist >= 0)
        snprintf(out, size, "%s", artists_table.rows[r->artist].title);
    else if (i.type == ITEM_PLAYLIST && (r = row(&playlists_table, i.id)))
        snprintf(out, size, "%d tracks", playlist_tracks(i.id, r->key));
    else if (i.type == ITEM_ARTIST && i.id >= 0 && i.id < artist_albums_cap && artist_albums[i.id] > 0)
        snprintf(out, size, "%d album%s", artist_albums[i.id], artist_albums[i.id] == 1 ? "" : "s");
}
static int book_cover(int b);
static int show_cover(int show);
static int episode_cover(int e);
static int album_of(Item i) {
    if (i.type == ITEM_GENRE)
        return -1;
    switch (i.type) {
    case ITEM_BOOK:
        return book_cover(i.id);
    case ITEM_SHOW:
        return show_cover(i.id);
    case ITEM_EPISODE:
        return episode_cover(i.id);
    case ITEM_ALBUM:
        return row(&albums_table, i.id) ? i.id : -1;
    case ITEM_TRACK:
        return track_album(i.id);
    case ITEM_ARTIST: /* the counting pass's: a row of Artists opens no list of its own */
        if (i.id >= 0 && i.id < artist_albums_cap && artist_picture[i.id] >= 0)
            return artist_picture[i.id];
        return album_counts_finished ? at(LIST_ALBUMS, i.id, 0) : -1; /* the rows refill when it is done */
    default: { /* a playlist: as its menu chose (D267) */
        Row *list = row(&playlists_table, i.id);
        int kind = list ? playlist_art_kind(list->key) : PLAYLIST_COVER_DEFAULT;
        if (kind == PLAYLIST_COVER_NONE)
            return -1;
        if (kind == PLAYLIST_COVER_IMAGE)
            return LIB_ART_PLAYLIST + (int)playlist_art_picture(list->key);
        return playlist_first_album(i.id);
    }
    }
}
static int artist_of(Item i) {
    Row *r;
    if (i.type == ITEM_ARTIST)
        return i.id;
    if (i.type == ITEM_TRACK && (r = row(&tracks_table, i.id)) && r->artist >= 0) {
        /* Prefer the album artist: that is what the artist pages are. */
        int a = track_album(i.id);
        return a >= 0 && albums_table.rows[a].artist >= 0 ? albums_table.rows[a].artist : r->artist;
    }
    if (i.type == ITEM_ALBUM && (r = row(&albums_table, i.id)))
        return r->artist;
    return -1;
}
static void album_details(int album, bool genre, char *out, size_t size) {
    Row *r = row(&albums_table, album);
    int n = count(LIST_ALBUM_TRACKS, album);
    char songs[64]; /* in the reader's language (D500) */
    snprintf(songs, sizeof(songs), oasis_words(n == 1 ? "1 track" : "%d tracks"), n);
    if (!r || !album_path(album)) {
        snprintf(out, size, "%s", songs);
        return;
    }
    /* The year the Albums list sorts it by (the latest its tracks carry) and
     * its first track's genre, as the library has them: no file read. */
    library_album_info_t info;
    memset(&info, 0, sizeof(info));
    library_album_info(r->key, &info);
    if (!genre)
        info.genre[0] = 0;
    const char *dot = strrchr(r->path, '.');
    char ext[8] = "";
    for (int i = 0; dot && dot[i + 1] && i < 7; i++)
        ext[i] = (char)(dot[i + 1] >= 'a' && dot[i + 1] <= 'z' ? dot[i + 1] - 32 : dot[i + 1]);
    char first[64] = "";
    if (info.year > 0 && info.genre[0])
        snprintf(first, sizeof(first), "%d / %.40s\n", info.year, info.genre);
    else if (info.year > 0)
        snprintf(first, sizeof(first), "%d\n", info.year);
    else if (info.genre[0])
        snprintf(first, sizeof(first), "%.40s\n", info.genre);
    snprintf(out, size, "%s%s / %s", first, songs, ext[0] ? ext : "audio");
}
/* The discs and numbers of the last album asked about, in its list's order:
 * one query an album page, not one a row. */
static int places_album = -1, places_count, places_cap;
static uint16_t *places_disc, *places_number;
static void track_place(int album, int position, int *disc, int *number) {
    *disc = 1;
    *number = 0;
    Row *r = row(&albums_table, album);
    if (!r)
        return;
    if (album != places_album || count(LIST_ALBUM_TRACKS, album) != places_count) { /* or rescanned */
        places_album = album;
        places_count = library_album_places(r->key, places_disc, places_number, places_cap);
        if (places_count > places_cap) {
            uint16_t *d = realloc(places_disc, sizeof(uint16_t) * (size_t)places_count);
            if (d)
                places_disc = d;
            uint16_t *t = d ? realloc(places_number, sizeof(uint16_t) * (size_t)places_count) : NULL;
            if (t)
                places_number = t;
            places_cap = d && t ? places_count : 0;
            places_count = places_cap ? library_album_places(r->key, places_disc, places_number, places_cap) : 0;
        }
        if (places_count > places_cap)
            places_count = places_cap;
    }
    if (position >= 0 && position < places_count) {
        *disc = places_disc[position];
        *number = places_number[position];
    }
}
static char favorites_path[600];
static bool add_path(const char *name, const char *path, const char *artist, void *user) {
    (void)name, (void)artist;
    FILE *f = user;
    if (path && !strchr(path, '\n'))
        fprintf(f, "%s\n", path);
    return true;
}
static void favorites_save(void) {
    if (!favorites_path[0])
        return;
    char tmp[620];
    snprintf(tmp, sizeof(tmp), "%s.part", favorites_path);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    library_for_each(LIBRARY_LIST_FAVOURITES, LIBRARY_FILTER_NONE, NULL, add_path, f);
    bool ok = !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok;
    if (!ok || rename(tmp, favorites_path))
        unlink(tmp);
}
static void favorites_restore(void) {
    FILE *f = fopen(favorites_path, "r");
    if (!f)
        return;
    char path[600], name[256];
    int restored = 0;
    while (fgets(path, sizeof(path), f)) {
        path[strcspn(path, "\n")] = 0;
        if (!path[0] || library_fav_contains(path))
            continue;
        if (!library_track_title(path, name, sizeof(name)))
            continue; /* not in this library (any more) */
        library_fav_toggle(path, name, "");
        restored++;
    }
    fclose(f);
    if (restored)
        fprintf(stderr, "oasis: %d favourites put back after the library was refreshed\n", restored);
}
static bool darwin_ready;
static bool darwin(DarwinState *out) {
    if (!darwin_ready || !alsa_board_is_darwin())
        return false;
    *out = (DarwinState){.filter = darwin_filter(),
                         .gain = darwin_gain(),
                         .dsd_gain = darwin_dsd_gain(),
                         .harmonic_level = darwin_harmonic_level(),
                         .nos = darwin_nos(),
                         .harmonic = darwin_harmonic_enabled()};
    return true;
}
static void set_darwin(const DarwinState *d) {
    DarwinState now;
    if (!darwin(&now))
        return;
    if (d->filter != now.filter)
        darwin_set_filter(d->filter);
    if (d->nos != now.nos)
        darwin_set_nos(d->nos);
    if (d->gain != now.gain)
        darwin_set_gain(d->gain);
    if (d->dsd_gain != now.dsd_gain)
        darwin_set_dsd_gain(d->dsd_gain);
    if (d->harmonic != now.harmonic)
        darwin_harmonic_set_enabled(d->harmonic);
    if (d->harmonic_level != now.harmonic_level)
        darwin_harmonic_set_level(d->harmonic_level);
}
/* The R1's CS43131 (alsa-controls.h), kept under SonixOS's own names in the settings ([audio] dac_filter,
 * dac_nos, high_gain, dsd_gain), so a guest's copy starts from SonixOS's choice. The AP80 Pro Max's
 * ES9219C the same way (D180), with two filters: its "Digital Filter" handler knows only 0, fast roll-off,
 * and 6, slow roll-off, which HiBy writes for both its slow roll-off and minimum phase. dac_filter keeps
 * the choice, 0 or 1, as the page shows it. */
static int es9219_filter_value(int filter) {
    return filter ? 6 : 0;
}
/* The M1 Plus's ES9069Q (D208): eight filters, which Sonix gives the module as they are (0 to 7, in the order the
 * stock player lists them), its own gain switch, no NOS, and no DSD compensation, which Sonix leaves off there. */
static bool dac(DacState *out) {
    bool es = alsa_board_is_es9219(), es69 = alsa_board_is_es9069q(), cs98 = cs43198_board(), k2m = es9018k2m_board();
    if (!darwin_ready || !(alsa_board_is_cs43131() || es || es69 || cs98 || k2m))
        return false;
    *out = (DacState){.filter = es ? get_dac_filter() == 6 : k2m ? get_dac_filter() != 0 : get_dac_filter(),
                      .dsd_gain = k2m ? 0 : alsa_dsd_gain_index(), .nos = !es && !es69 && !k2m && get_dac_nos() != 0,
                      .high_gain = get_high_gain() != 0, .filters = es || k2m ? 2 : es69 ? 8 : DAC_FILTERS,
                      .has_nos = !es && !es69 && !k2m, .balanced = es || es69 || cs98, .has_dsd_gain = !es69 && !k2m,
                      .cs43198 = cs98, .es9018k2m = k2m};
    return true;
}
static void set_dac(const DacState *d) {
    DacState now;
    if (!dac(&now))
        return;
    bool changed = false; /* written at once, as the other settings are: a pause or a volume change may not follow (D180) */
    if (d->filter != now.filter && d->filter >= 0 && d->filter < now.filters) {
        set_dac_filter(alsa_board_is_es9219() ? es9219_filter_value(d->filter) : d->filter);
        config_set_int("audio", "dac_filter", d->filter);
        changed = true;
    }
    if (d->nos != now.nos && now.has_nos) {
        set_dac_nos(d->nos);
        config_set_int("audio", "dac_nos", d->nos);
        changed = true;
    }
    if (d->high_gain != now.high_gain) {
        set_high_gain(d->high_gain);
        config_set_int("audio", "high_gain", d->high_gain);
        changed = true;
    }
    if (d->dsd_gain != now.dsd_gain && d->dsd_gain >= 0 && d->dsd_gain < DAC_DSD_GAINS && now.has_dsd_gain) {
        alsa_set_dsd_gain_index(d->dsd_gain);
        config_set_int("audio", "dsd_gain", d->dsd_gain);
        changed = true;
    }
    if (changed)
        config_save();
}
static const char *darwin_filter_name(int i) {
    return i >= 0 && i < DARWIN_FILTERS ? tr(darwin_filter_key(i)) : "";
}
static bool favorite(int t) {
    Row *r = row(&tracks_table, t);
    return r && library_fav_contains(r->path);
}
/* Star ratings (D290): Oasis's own file, by the track's path. */
static int rating(int t) {
    Row *r = row(&tracks_table, t);
    int stars = r ? ratings_get(r->path) : 0;
    return stars > 0 ? stars : 0;
}
static bool set_rating(int t, int stars) {
    Row *r = row(&tracks_table, t);
    return r && ratings_set(r->path, stars);
}
static bool set_favorite(int t, bool on) {
    Row *r = row(&tracks_table, t);
    if (!r)
        return false;
    if (library_fav_contains(r->path) != on) {
        const char *artist = r->artist >= 0 ? artists_table.rows[r->artist].title : "";
        library_fav_toggle(r->path, r->title, artist);
        favorites_save();
    }
    return library_fav_contains(r->path) == on;
}

/* ---- Playlists: Oasis's own. Its library copy holds Sonix's playlists as
 * they were; what Oasis adds goes there and into a log beside it, replayed
 * after a newer Sonix library replaces the copy. Sonix is never written. ---- */

static char playlists_log[600];
static pthread_mutex_t playlist_lock = PTHREAD_MUTEX_INITIALIZER;
static bool usable_name(const char *name) {
    size_t n = strlen(name);
    return n > 0 && n <= 60 && !strpbrk(name, "\t\n/\\");
}
/* Adds what is not there yet; Sonix reads each file's tags, so this is slow. */
static int add_tracks(const char *name, char *const *paths, int count, bool log) {
    pthread_mutex_lock(&playlist_lock);
    FILE *f = log && playlists_log[0] ? fopen(playlists_log, "a") : NULL;
    int added = 0;
    for (int i = 0; i < count; i++)
        if (!playlists_has_track(name, paths[i]) && playlists_add_track(name, paths[i])) {
            added++;
            if (f)
                fprintf(f, "add\t%s\t%s\n", name, paths[i]);
        }
    if (f) {
        fflush(f);
        fsync(fileno(f));
        fclose(f);
    }
    pthread_mutex_unlock(&playlist_lock);
    return added;
}
typedef struct AddJob {
    char name[64];
    char **paths;
    int count, added;
    uint8_t *what; /* once asked about (D461): which are songs it has */
    SongAsk ask;
    struct AddJob *next;
} AddJob;
static char library_file[600]; /* the library, for connections of Oasis's own to it */
static AddJob *asks; /* those waiting for an answer, the first asked first; the interface's thread alone */
static void add_job_free(AddJob *job) {
    for (int i = 0; i < job->count; i++)
        free(job->paths[i]);
    free(job->paths);
    free(job->what);
    free(job);
}
/* The lists of a playlist that changed are read again next time they are shown. */
static void forget_playlist_lists(int playlist);
static void playlist_done(void *user) {
    AddJob *job = user;
    forget_playlist_lists(playlist_id(job->name));
    if (job->added > 0)
        playlist_touched(job->name, false);
    add_job_free(job);
}
/* What was done with a playlist, handed to the screen, which says it in its own language (D501). */
static void list_news_tell(void *user) {
    oasis_list_news(user);
    free(user);
}
static void list_news(int what, int count, int other, const char *name) {
    LibListNews *news = calloc(1, sizeof(*news));
    if (!news)
        return;
    news->what = what;
    news->count = count;
    news->other = other;
    snprintf(news->name, sizeof(news->name), "%s", name);
    if (!gui_post(list_news_tell, news))
        free(news);
}
static void add_waits(void *user) {
    AddJob **last = &asks;
    while (*last)
        last = &(*last)->next;
    *last = user;
}
/* Whether the playlist has some of these songs from other albums (D461), which is asked about before anything is added. */
static bool add_asks(AddJob *job) {
    if (job->what) /* answered */
        return false;
    uint64_t t0 = perf_now();
    SongsFound f = {0};
    job->what = calloc((size_t)job->count, 1);
    bool ok = job->what && same_songs_in(library_file, job->name, job->paths, job->count, lib_song_by_album_artist, job->what, &f);
    printf("OASIS_SAME_SONG ok=%d going=%d fresh=%d same=%d ms=%u\n", ok, job->count, f.fresh, f.same, (unsigned)((perf_now() - t0) / 1000));
    if (!ok || !f.same)
        return false;
    job->ask.count = f.fresh;
    job->ask.same = f.same;
    snprintf(job->ask.playlist, sizeof(job->ask.playlist), "%s", job->name);
    snprintf(job->ask.title, sizeof(job->ask.title), "%s", f.title);
    snprintf(job->ask.album, sizeof(job->ask.album), "%s", f.album);
    return true;
}
static void *add_worker(void *arg) {
    AddJob *job = arg;
    if (add_asks(job)) {
        if (!gui_post(add_waits, job)) /* nobody to ask */
            add_job_free(job);
        return NULL;
    }
    int added = add_tracks(job->name, job->paths, job->count, true);
    job->added = added;
    list_news(LIST_NEWS_ADDED, added, 0, job->name);
    gui_post(playlist_done, job);
    return NULL;
}
static int item_paths(Item item, char **out, int max);
#define PLAYLIST_ADD_MAX 2000
/* A selection's tracks (D155), one item after another, as far as max. */
static int items_paths(const Item *items, int count, char **out, int max) {
    int n = 0;
    for (int i = 0; i < count && n < max; i++)
        n += item_paths(items[i], out + n, max - n);
    return n;
}
/* Files' songs (D497): those the player can play, as far as max. */
static int files_paths(const char *const *files, int count, char **out, int max) {
    int n = 0;
    for (int i = 0; i < count && n < max; i++) {
        const char *slash = strrchr(files[i], '/');
        if (playlist_is_playable_file(slash ? slash + 1 : files[i]) && (out[n] = copy(files[i])))
            n++;
    }
    return n;
}
/* A selection of items, or files by path. */
static int add_all_to_playlist(int playlist, const Item *items, const char *const *files, int count) {
    Row *r = row(&playlists_table, playlist);
    if (!r)
        return -1;
    AddJob *job = calloc(1, sizeof(*job));
    char **paths = job ? calloc(PLAYLIST_ADD_MAX, sizeof(char *)) : NULL;
    if (!paths) {
        free(job);
        return -1;
    }
    snprintf(job->name, sizeof(job->name), "%s", r->key);
    job->paths = paths;
    job->count = files ? files_paths(files, count, paths, PLAYLIST_ADD_MAX) : items_paths(items, count, paths, PLAYLIST_ADD_MAX);
    int n = job->count;
    pthread_t t;
    if (!n || pthread_create(&t, NULL, add_worker, job)) {
        for (int i = 0; i < n; i++)
            free(paths[i]);
        free(paths);
        free(job);
        return n ? -1 : 0;
    }
    pthread_detach(t);
    return n;
}
static int add_items_to_playlist(int playlist, const Item *items, int count) { return add_all_to_playlist(playlist, items, NULL, count); }
static int files_to_playlist(int playlist, const char *const *paths, int count) { return add_all_to_playlist(playlist, NULL, paths, count); }
static int add_to_playlist(int playlist, Item item) { return add_items_to_playlist(playlist, &item, 1); }
static bool playlist_ask(SongAsk *out) {
    if (asks && out)
        *out = asks->ask;
    return asks != NULL;
}
static bool playlist_answer(int how) {
    AddJob *job = asks;
    if (!job)
        return true;
    asks = job->next;
    job->next = NULL;
    /* Gone while it was asking, as a sync may take it: there is nothing to add to. */
    if (how == SONGS_CANCEL || !playlists_exists(job->name)) {
        add_job_free(job);
        return true;
    }
    int kept = 0;
    for (int i = 0; i < job->count; i++)
        if (job->what[i] == SONG_NEW || (how == SONGS_ALL && job->what[i] == SONG_SAME))
            job->paths[kept++] = job->paths[i];
        else
            free(job->paths[i]);
    job->count = kept;
    pthread_t t;
    if (!kept || pthread_create(&t, NULL, add_worker, job)) {
        add_job_free(job);
        return !kept;
    }
    pthread_detach(t);
    return true;
}
static void refresh_playlists(void);
static int create_playlist(const char *name) {
    if (!usable_name(name) || playlists_exists(name))
        return -1;
    pthread_mutex_lock(&playlist_lock);
    bool ok = playlists_create(name);
    FILE *f = ok && playlists_log[0] ? fopen(playlists_log, "a") : NULL;
    if (f) {
        fprintf(f, "create\t%s\n", name);
        fflush(f);
        fsync(fileno(f));
        fclose(f);
    }
    pthread_mutex_unlock(&playlist_lock);
    if (!ok)
        return -1;
    playlist_art_forget(name); /* a cover left by one of this name that went without Oasis (D267) */
    playlist_touched(name, true);
    refresh_playlists();
    return playlist_id(name);
}
/* One line more in the log, written through (D30). */
static void log_line(const char *what, const char *a, const char *b, const char *c) {
    if (!playlists_log[0])
        return;
    pthread_mutex_lock(&playlist_lock);
    FILE *f = fopen(playlists_log, "a");
    if (f) {
        fprintf(f, "%s\t%s%s%s%s%s\n", what, a, b ? "\t" : "", b ? b : "", c ? "\t" : "", c ? c : "");
        fflush(f);
        fsync(fileno(f));
        fclose(f);
    }
    pthread_mutex_unlock(&playlist_lock);
}
static const char *playlist_key_of(int playlist) {
    Row *r = row(&playlists_table, playlist);
    return r && playlists_exists(r->key) ? r->key : NULL;
}
/* The path of the track at a place in a playlist, for the log. */
static bool path_at(int playlist, int place, char *out, size_t size) {
    Row *t = row(&tracks_table, at(LIST_PLAYLIST_TRACKS, playlist, place));
    return t && snprintf(out, size, "%s", t->path) < (int)size;
}
static void infos_rename(const char *from, const char *to) {
    for (int i = 0; i < info_count; i++)
        if (!strcmp(infos[i].name, from)) {
            free(infos[i].name);
            infos[i].name = copy(to);
            infos_changed = true;
        }
}
static void infos_drop(const char *name) {
    for (int i = 0; i < info_count; i++)
        if (!strcmp(infos[i].name, name)) {
            free(infos[i].name);
            infos[i] = infos[--info_count];
            infos_changed = true;
            break;
        }
    infos_save();
}
/* The picture being made for a playlist (D267): which one it is for, followed through a rename and emptied if the
 * playlist goes or is given another choice meanwhile; then the picture is not used. */
static char art_for[256];
static int rename_playlist(int playlist, const char *name) {
    const char *old = playlist_key_of(playlist);
    if (!old || !usable_name(name) || (strcmp(old, name) && playlists_exists(name)))
        return -1;
    char was[256];
    snprintf(was, sizeof(was), "%s", old);
    if (!strcmp(was, name))
        return playlist;
    if (!playlists_rename(was, name))
        return -1;
    log_line("rename", was, name, NULL);
    if (m3u_on)
        m3u_ask(M3U_RENAMED, was); /* the old file goes; playlist_touched below writes the new one */
    forget_playlist_lists(playlist);
    infos_rename(was, name);
    playlist_art_rename(was, name); /* D267 */
    if (!strcmp(art_for, was))
        snprintf(art_for, sizeof(art_for), "%s", name);
    refresh_playlists();
    int id = playlist_id(name);
    playlist_touched(name, false);
    return id;
}
static bool delete_playlist(int playlist) {
    const char *key = playlist_key_of(playlist);
    if (!key)
        return false;
    char name[256];
    snprintf(name, sizeof(name), "%s", key);
    if (!playlists_delete(name))
        return false;
    log_line("delete", name, NULL, NULL);
    if (m3u_on)
        m3u_ask(M3U_DELETED, name);
    forget_playlist_lists(playlist);
    infos_drop(name);
    playlist_art_forget(name); /* D267 */
    if (!strcmp(art_for, name))
        art_for[0] = 0;
    refresh_playlists();
    return true;
}
static bool remove_from_playlist(int playlist, int place) {
    const char *key = playlist_key_of(playlist);
    char path[512];
    if (!key || !path_at(playlist, place, path, sizeof(path)))
        return false;
    char name[256];
    snprintf(name, sizeof(name), "%s", key);
    if (playlists_remove_positions(name, &place, 1) != 1)
        return false;
    log_line("remove", name, path, NULL); /* by path: a replay finds it wherever it is then */
    forget_playlist_lists(playlist);
    playlist_touched(name, false);
    return true;
}
/* Places taken out together (D155): their paths read first, for the replay log, then one call. */
static int remove_places(int playlist, const int *places, int count) {
    const char *key = playlist_key_of(playlist);
    if (!key || count <= 0)
        return 0;
    char name[256];
    snprintf(name, sizeof(name), "%s", key);
    char (*paths)[512] = calloc((size_t)count, sizeof(*paths));
    if (!paths)
        return 0;
    for (int i = 0; i < count; i++)
        if (!path_at(playlist, places[i], paths[i], sizeof(paths[i])))
            paths[i][0] = 0;
    int removed = playlists_remove_positions(name, places, count);
    for (int i = 0; removed > 0 && i < count; i++)
        if (paths[i][0])
            log_line("remove", name, paths[i], NULL);
    free(paths);
    if (removed > 0) {
        forget_playlist_lists(playlist);
        playlist_touched(name, false);
    }
    return removed;
}
static bool move_in_playlist(int playlist, int from, int to) {
    const char *key = playlist_key_of(playlist);
    char path[512], place[16];
    if (!key || from == to || !path_at(playlist, from, path, sizeof(path)))
        return false;
    char name[256];
    snprintf(name, sizeof(name), "%s", key);
    if (!library_playlist_move(name, from, to))
        return false;
    snprintf(place, sizeof(place), "%d", to);
    log_line("move", name, path, place);
    forget_playlist_lists(playlist);
    playlist_touched(name, false);
    return true;
}
/* Where a path first is in a playlist, read a page at a time; -1 if nowhere. */
static int place_of(const char *name, const char *path) {
    library_playlist_row_t *page = malloc(32 * sizeof(*page));
    int found = -1;
    for (int offset = 0; page && found < 0;) {
        int n = library_playlist_page(name, offset, 32, page);
        for (int i = 0; i < n && found < 0; i++)
            if (!strcmp(page[i].path, path))
                found = offset + i;
        if (n < 32)
            break;
        offset += n;
    }
    free(page);
    return found;
}
/* After the library copy was replaced: the log again, on a worker (tags are read). */
static void *replay_worker(void *arg) {
    (void)arg;
    FILE *f = fopen(playlists_log, "r");
    if (!f) {
        m3u_replayed();
        return NULL;
    }
    char line[900];
    int created = 0, added = 0, edited = 0;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        char *a = strchr(line, '\t'), *b = a ? strchr(a + 1, '\t') : NULL;
        if (!a)
            continue;
        *a++ = 0;
        char *c = b ? strchr(b + 1, '\t') : NULL;
        if (b)
            *b++ = 0;
        if (c)
            *c++ = 0;
        if (!strcmp(line, "create") && usable_name(a) && !playlists_exists(a))
            created += playlists_create(a);
        else if (!strcmp(line, "add") && b) {
            char *one[] = {b};
            added += add_tracks(a, one, 1, false);
        } else if (!strcmp(line, "rename") && b && playlists_exists(a) && usable_name(b) && !playlists_exists(b))
            edited += playlists_rename(a, b);
        else if (!strcmp(line, "delete") && playlists_exists(a))
            edited += playlists_delete(a);
        else if (!strcmp(line, "remove") && b)
            edited += playlists_remove_track(a, b);
        else if (!strcmp(line, "move") && b && c) {
            int from = place_of(a, b), to = atoi(c), n = playlists_count_tracks(a);
            if (from >= 0 && n > 0)
                edited += library_playlist_move(a, from, to < n ? to : n - 1);
        }
    }
    fclose(f);
    if (created || added || edited)
        fprintf(stderr, "oasis: playlists put back after the library was refreshed: %d made, %d tracks, %d edits\n",
                created, added, edited);
    m3u_replayed();
    return NULL;
}
/* A playlist made, filled from an album and dropped again, outside the log. */
bool lib_sonix_playlist_selftest(void) {
    const char *name = "Oasis check";
    if (playlists_exists(name))
        playlists_delete(name);
    if (!playlists_create(name))
        return false;
    /* Filled from an album, which is what item_paths is for, and the album taken is the first with
     * three tracks or more: the edits below need three. Album 0 was taken before, which fails on a
     * card whose first album holds one track -- the user's own card is 49 albums for 51 tracks
     * (2026-12-03), so almost every album on it is a single track and the check could not pass.
     * Where no album has three, the card's own tracks make the count up to three, so the edits still
     * run on any card that has three tracks at all. */
    int album = -1, most = 0;
    for (int k = 0, m = count(LIST_ALBUMS, -1); k < m && most < 3; k++) {
        int a = at(LIST_ALBUMS, -1, k), t = a < 0 ? 0 : count(LIST_ALBUM_TRACKS, a);
        if (t > most) {
            most = t;
            album = a;
        }
    }
    char *paths[64];
    int n = album >= 0 ? item_paths((Item){ITEM_ALBUM, album}, paths, 64) : 0;
    int from_album = n;
    for (int k = 0, m = count(LIST_TRACKS, -1); n < 3 && n < 64 && k < m; k++) {
        int t = at(LIST_TRACKS, -1, k);
        char *one[1];
        if (t < 0 || item_paths((Item){ITEM_TRACK, t}, one, 1) != 1)
            continue;
        bool have = false;
        for (int j = 0; j < n; j++)
            have = have || !strcmp(paths[j], one[0]);
        if (have)
            free(one[0]);
        else
            paths[n++] = one[0];
    }
    int added = add_tracks(name, paths, n, false);
    int again = add_tracks(name, paths, n, false); /* nothing twice */
    bool ok = n > 0 && added == n && again == 0 && playlists_count_tracks(name) == n;
    /* The edits (D41) through Sonix's own calls: the first moved third, then
     * removed from there, the playlist renamed; what replay uses to find it. */
    bool moved = n >= 3 && library_playlist_move(name, 0, 2) && place_of(name, paths[0]) == 2;
    int third = 2;
    bool removed = moved && playlists_remove_positions(name, &third, 1) == 1 && place_of(name, paths[0]) < 0 &&
                   playlists_count_tracks(name) == n - 1;
    const char *renamed = "Oasis check renamed";
    if (playlists_exists(renamed))
        playlists_delete(renamed);
    bool rename_ok = removed && playlists_rename(name, renamed) && playlists_exists(renamed) && !playlists_exists(name);
    for (int i = 0; i < n; i++)
        free(paths[i]);
    printf("OASIS_PLAYLIST_CHECK album=\"%s\" tracks=%d from_album=%d added=%d again=%d moved=%d removed=%d "
           "renamed=%d\n",
           album >= 0 ? title((Item){ITEM_ALBUM, album}) : "none", n, from_album, added, again, moved, removed,
           rename_ok);
    bool dropped = playlists_delete(rename_ok ? renamed : name);
    if (m3u_on) { /* a look may have seen it meanwhile and written its file: that goes after the look (D154) */
        m3u_ask(M3U_DELETED, name);
        m3u_ask(M3U_DELETED, renamed);
    }
    return dropped && ok && rename_ok;
}

/* ---- Covers: decoded on a worker thread, newest request first, kept while
 * the UI holds them and recycled least recently used after that. ---- */

#define COVERS 96
#define COVER_BUDGET (4 * 1024 * 1024) /* 3 until D453: the wall's next large one, 0.9 MB, is held beside this one's */
typedef struct {
    bool used, ready, failed, queued;
    bool decode; /* not in the card's cache: waits for the list to stop (D49, D303) */
    bool cache_only, missed; /* Files' (D406): from the card's cache alone; looked for there and not found */
    bool old; /* its picture or its song is another since: not taken again once it is let go (D468) */
    int album, size, refs;
    unsigned last;
    uint64_t of; /* the album's value (pack_hash), or the path of a song of none, 0 for a playlist's: the pass knows them by that */
    char *path;
    char *album_of; /* the album, where `path` is only a song of it: its first track is still to be found (D468) */
    cover_image_t image;
} Cover;
static Cover covers[COVERS];
static size_t cover_bytes;
static unsigned cover_clock;
static pthread_mutex_t cover_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cover_wanted = PTHREAD_COND_INITIALIZER;

static size_t image_bytes(const cover_image_t *c) { return (size_t)c->dsc.header.w * c->dsc.header.h * 2; }
/* One nobody holds or waits for let go of; under cover_lock. */
static void cover_drop(Cover *c) {
    if (c->ready) {
        cover_bytes -= image_bytes(&c->image);
        cover_free(&c->image);
    }
    free(c->path);
    free(c->album_of);
    memset(c, 0, sizeof(*c));
}
/* An album's covers in memory, made anew on the card since (D468): let go of, and one in use once it is let go. Whether
 * one in use shows what is not so any more: `other` than the picture is now, or none where there `is_one`. */
static bool covers_old(uint64_t album, bool other, bool is_one) {
    bool wrong = false;
    pthread_mutex_lock(&cover_lock);
    for (int i = 0; i < COVERS; i++) {
        Cover *c = &covers[i];
        if (!c->used || c->of != album)
            continue;
        if (!c->refs && !c->queued) {
            cover_drop(c);
            continue;
        }
        c->old = true;
        wrong = wrong || other || (is_one && !c->ready);
    }
    pthread_mutex_unlock(&cover_lock);
    return wrong;
}
/* Drops idle covers until there is room; under cover_lock. */
static Cover *cover_slot(void) {
    for (;;) {
        Cover *free_slot = NULL, *oldest = NULL;
        for (int i = 0; i < COVERS; i++) {
            Cover *c = &covers[i];
            if (!c->used) {
                free_slot = free_slot ? free_slot : c;
                continue;
            }
            if (!c->refs && !c->queued && (!oldest || c->last < oldest->last))
                oldest = c;
        }
        if (free_slot && cover_bytes < COVER_BUDGET)
            return free_slot;
        if (!oldest)
            return free_slot; /* everything is on screen; go over budget rather than blank it */
        cover_drop(oldest);
    }
}
/* One wake-up pending at most: a scroll's worth of covers must not fill the
 * queue the end of a track also goes through. The flag is set first, so a
 * wake-up that is dropped loses nothing. */
static volatile int wake_pending;
static void covers_ready(void *user) {
    (void)user;
    __sync_lock_release(&wake_pending);
}
/* Covers are made behind the screen (D49): at the lowest priority, so the
 * screen has the processor whenever it wants it, and only once a list has
 * been still a moment. */
#define COVER_SETTLE_MS 120
static void background(void) {
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 19);
}
/* One decode at a time, the screen's covers and the ones made ahead (D60):
 * a large picture takes a quarter of the free memory while it is decoded. */
static pthread_mutex_t decode_lock = PTHREAD_MUTEX_INITIALIZER;
/* Sonix keeps covers up to this size in its thumbnail cache on the card
 * (THUMB_DISK_MAX_SIZE in cover.c): the lists', the album page's and Home's. */
#define THUMB_MAX 256 /* raised from 216 in Sonix album-orders for Cover Flow's middle cover (D192) */
/* Every album's cover is made ahead into that cache at these sizes (D60, below): the album page's and Cover Flow's
 * side covers', the lists' (shrunk from it), and Cover Flow's middle one (D190), the largest the cache keeps. The last
 * is the one looked for: an album that has it has them all. */
static const int ART_SIZES[] = {164, 64, 256};
#define ART_LAST (sizeof(ART_SIZES) / sizeof(ART_SIZES[0]) - 1)
#define ART_COMPARED 64 /* the one of them looked at to tell whether a cover made anew is another picture (D468) */
/* Which kinds of picture can be opened: 1 more with each that could not be before, so that the first start with it tries
 * again the ones that failed (D473: a PNG of 16 bits a channel). */
#define ART_OPENS 1
/* The size made ahead that a cover of `size` is taken from: that size, or the next one up. */
static int made_from(int size) {
    int from = THUMB_MAX;
    for (size_t i = 0; i < sizeof(ART_SIZES) / sizeof(ART_SIZES[0]); i++)
        if (ART_SIZES[i] >= size && ART_SIZES[i] < from)
            from = ART_SIZES[i];
    return from;
}
/* A cover from the card's cache alone, never a decode of the music file's picture (D303). The size asked for where that
 * is one every album is made at ahead; otherwise the next one up, shrunk by area in memory: a few milliseconds where a
 * decode is about 200, so a page's sizes that are not made ahead (Home's wall, the rows of the compact players) come at
 * once too. False where the cache has no such cover. No other size is looked for or kept there (D468): a picture that
 * changes is made anew at the sizes made ahead, and one of another size would have stayed as it was. */
static bool cover_square(const cover_image_t *c) { /* as flow_shares has it */
    int w = (int)c->dsc.header.w, h = (int)c->dsc.header.h;
    return (float)abs(w - h) <= (float)(w > h ? w : h) * 0.015f;
}
static bool cover_from_cache(const char *path, int size, cover_image_t *out) {
    memset(out, 0, sizeof(*out));
    if (size >= LIB_COVER_SOON) { /* a large one's stand-in (D453): the largest every album has, stretched */
        cover_image_t small;
        if (!cover_thumb_cached(path, THUMB_MAX, &small))
            return false;
        bool stretched = cover_scaled_copy(&small, size - LIB_COVER_SOON, out);
        cover_free(&small);
        return stretched;
    }
    bool own = size < 0; /* in its own shape (D449): as the cache has it, whole */
    size = abs(size);
    if (size > THUMB_MAX)
        return false;
    if (!cover_thumb_cached(path, made_from(size), out))
        return false;
    if (own && !cover_square(out))
        return true;
    if ((int)out->dsc.header.w == size && (int)out->dsc.header.h == size)
        return true;
    cover_image_t made;
    bool ok = cover_scaled_copy(out, size, &made);
    cover_free(out);
    if (ok)
        *out = made;
    return ok;
}
/* A cover through that cache where it can (D60): decoded once, ever, and a
 * small read every time after. The cache keeps a picture whole, so one that
 * is not quite square (a scan of 600 by 592, as most are) comes back a pixel
 * or several short; it is filled out to its square from what the cache gave,
 * cropped at the middle as before: a scale, not another decode. Now Playing's,
 * larger than that cache keeps, goes through the table Sonix's own player keeps
 * its cover in, in the same file (D313): made from the music file's picture the
 * first time, as before and the same picture, and kept as a JPEG at quality 92,
 * so each time after is a read and a decode of that at its own size, where the
 * music file's picture was decoded again at every track change. */
static bool load_cover(const char *path, int size, cover_image_t *out) {
    bool own = size < 0; /* D449 */
    if (abs(size) > THUMB_MAX)
        return cover_load_shared(path, abs(size), abs(size), abs(size), out);
    size = abs(size);
    if (!cover_thumb_load(path, false, made_from(size), out)) /* D303, D468 */
        return false; /* no picture, as the cache remembers */
    if (own && !cover_square(out))
        return true;
    if ((int)out->dsc.header.w == size && (int)out->dsc.header.h == size)
        return true;
    cover_image_t filled;
    bool ok = cover_scaled_copy(out, size, &filled);
    cover_free(out);
    if (ok)
        *out = filled;
    return ok || cover_load_for_file(path, size, size, COVER_FIT_COVER, out);
}
bool playlist_art_load(const char *path, int size, cover_image_t *out); /* D267 */
/* The song a cover on its way is taken from: where all that is known is some song of the album, its first track is asked of
 * the library here (D468). Under cover_lock, let go meanwhile: the slot is kept while the cover is queued. */
static void cover_song(Cover *c, char *path, size_t size) {
    char *album = c->album_of;
    if (album) {
        c->album_of = NULL;
        pthread_mutex_unlock(&cover_lock);
        char *first = album_track(album);
        free(album);
        pthread_mutex_lock(&cover_lock);
        if (first) {
            free(c->path);
            c->path = first;
        }
    }
    snprintf(path, size, "%s", c->path);
}
static void *cover_thread(void *arg) {
    (void)arg;
    background();
    pthread_mutex_lock(&cover_lock);
    for (;;) {
        /* While a list moves slowly, only what the card's cache already has: a read, and at most a shrink (D303). A cover
         * that needs its music file's picture decoded still waits until the list has been still a moment (D49), and
         * while it moves fast every cover does: its own rows are read from the card then, and a cover read beside them
         * made the frames late. */
        uint32_t now = (uint32_t)(perf_now() / 1000), still = now - lib_list_moved_ms, since_fast = now - lib_list_fast_ms;
        bool moving = still < COVER_SETTLE_MS, fast = moving && since_fast < COVER_SETTLE_MS, held = false;
        Cover *next = NULL;
        for (int i = 0; i < COVERS; i++) {
            Cover *c = &covers[i];
            if (!c->used || !c->queued || c->size >= LIB_COVER_SOON) /* a stand-in is soon_thread's */
                continue;
            if (!c->refs) { /* scrolled past before its turn */
                c->queued = false;
                continue;
            }
            if (fast || (moving && c->decode)) { /* moving fast: every cover waits, as before (D49) */
                held = true;
                continue;
            }
            if (!next || c->last > next->last)
                next = c;
        }
        if (!next && held) {
            pthread_mutex_unlock(&cover_lock);
            usleep((COVER_SETTLE_MS - (fast && since_fast > still ? since_fast : still)) * 1000);
            pthread_mutex_lock(&cover_lock);
            continue;
        }
        if (!next) {
            pthread_cond_wait(&cover_wanted, &cover_lock);
            continue;
        }
        char path[700];
        cover_song(next, path, sizeof(path));
        int size = next->size;
        bool own_picture = LIB_ART_IS_PLAYLIST(next->album); /* a playlist's (D267): its file, no thumbnail cache */
        bool cached_only = next->cache_only;
        pthread_mutex_unlock(&cover_lock);
        cover_image_t image;
        memset(&image, 0, sizeof(image));
        uint64_t t0 = perf_now();
        bool ok;
        if (cached_only) { /* Files' (D406): the card's cache or nothing, moving or not; never a decode */
            ok = !own_picture && cover_from_cache(path, size, &image);
            if (!ok) {
                pthread_mutex_lock(&cover_lock);
                if (next->cache_only) { /* missed, not failed: nothing to say, and asked again it is looked for again */
                    next->queued = false;
                    next->missed = true;
                } /* else asked for in the meantime as a cover to be made: left queued for that */
                continue;
            }
        } else if (moving) { /* no decode, so not one at a time with them: the cache keeps its own lock */
            ok = !own_picture && cover_from_cache(path, size, &image);
            if (!ok) { /* queued still, so its slot is kept: taken again once the list stops */
                pthread_mutex_lock(&cover_lock);
                next->decode = true;
                continue;
            }
        } else {
            pthread_mutex_lock(&decode_lock);
            ok = own_picture ? playlist_art_load(path, size, &image) : load_cover(path, size, &image);
            pthread_mutex_unlock(&decode_lock);
        }
        pthread_mutex_lock(&cover_lock);
        perf.covers++;
        perf.cover_us += perf_now() - t0;
        if (moving)
            perf.covers_moving++;
        next->queued = false;
        next->decode = false;
        if (ok) {
            next->image = image;
            next->ready = true;
            cover_bytes += image_bytes(&image);
        } else
            next->failed = true;
        lib_covers_changed = true;
        if (!__sync_lock_test_and_set(&wake_pending, 1) && !gui_post(covers_ready, NULL))
            __sync_lock_release(&wake_pending);
    }
    return NULL;
}
/* The stand-ins (D453), on a thread of their own: one wanted is wanted because the thread above is at a decode, which
 * may take seconds and cannot be left. A read and a stretch, never a decode; before that thread, after the screen. */
static void *soon_thread(void *arg) {
    (void)arg;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    pthread_mutex_lock(&cover_lock);
    for (;;) {
        Cover *next = NULL;
        for (int i = 0; i < COVERS; i++) {
            Cover *c = &covers[i];
            if (!c->used || !c->queued || c->size < LIB_COVER_SOON)
                continue;
            if (!c->refs) /* no longer waited for */
                c->queued = false;
            else if (!next || c->last > next->last)
                next = c;
        }
        if (!next) {
            pthread_cond_wait(&cover_wanted, &cover_lock);
            continue;
        }
        char path[700];
        cover_song(next, path, sizeof(path));
        int size = next->size;
        bool own_picture = LIB_ART_IS_PLAYLIST(next->album);
        pthread_mutex_unlock(&cover_lock);
        cover_image_t image;
        bool ok = !own_picture && cover_from_cache(path, size, &image);
        pthread_mutex_lock(&cover_lock);
        next->queued = false; /* its slot was kept while it was */
        if (!ok) {
            next->missed = true;
            continue;
        }
        next->image = image;
        next->ready = true;
        cover_bytes += image_bytes(&image);
        lib_covers_changed = true;
        if (!__sync_lock_test_and_set(&wake_pending, 1) && !gui_post(covers_ready, NULL))
            __sync_lock_release(&wake_pending);
    }
    return NULL;
}
/* cached: Files' (D406), from the card's cache alone. A slot nobody else holds takes what this request is; one held
 * as a cover to be made stays that, and a cover to be made asked for a slot held cache-only makes it one. */
static const lv_image_dsc_t *cover_ask(int album, int size, bool cached) {
    char picture[640];
    const char *path = NULL, *album_of = NULL;
    uint64_t of = 0;
    if (LIB_ART_IS_PLAYLIST(album)) { /* a playlist's chosen picture (D267) */
        if (!playlist_art_path((unsigned)(album - LIB_ART_PLAYLIST), picture, sizeof(picture)))
            return NULL;
        path = picture;
    } else if (LIB_ART_IS_SONG(album)) { /* a song's of no album (D469): the one in it, or beside it */
        Row *r = row(&tracks_table, album - LIB_ART_SONG);
        if (!r)
            return NULL;
        path = r->path;
        of = pack_hash(path);
    } else {
        path = album_path(album);
        Row *r = row(&albums_table, album);
        if (!r)
            return NULL;
        album_of = r->by_song ? r->key : NULL;
        of = pack_hash(r->key);
    }
    pthread_mutex_lock(&cover_lock);
    Cover *c = NULL;
    for (int i = 0; i < COVERS && !c; i++)
        if (covers[i].used && covers[i].album == album && covers[i].size == size)
            c = &covers[i];
    if (c && c->old && !c->refs && !c->queued) {
        cover_drop(c);
        c = NULL;
    }
    if (c && path && c->path && !c->ready && !c->failed && !c->queued && strcmp(c->path, path)) {
        /* Not found by the song it had, and there is another to look by: the folder renamed under a row on the screen, or
         * the album's first track known since (D468). */
        free(c->path);
        free(c->album_of);
        c->path = copy(path);
        c->album_of = album_of ? copy(album_of) : NULL;
    }
    if (c && (!c->refs || !cached)) {
        c->cache_only = cached;
        if (!cached)
            c->missed = false;
    }
    if (!c && (c = cover_slot())) {
        *c = (Cover){.used = true, .album = album, .size = size, .cache_only = cached, .of = of};
        if (path) {
            c->path = copy(path);
            c->album_of = album_of ? copy(album_of) : NULL;
            c->queued = true;
            pthread_cond_broadcast(&cover_wanted); /* two threads wait on it (D453) */
        } else
            c->failed = true;
    } else if (c && !c->ready && !c->failed && !c->queued && c->path) {
        /* Let go before its turn, as a page drawn out of sight lets go of its covers at once; and wanted now.
         * Left as it was, it would never be made, and its tile would keep the letter until the player restarted. */
        c->queued = true;
        pthread_cond_broadcast(&cover_wanted);
    }
    const lv_image_dsc_t *image = NULL;
    if (c) {
        c->refs++;
        c->last = ++cover_clock;
        image = c->ready ? &c->image.dsc : NULL;
    }
    pthread_mutex_unlock(&cover_lock);
    return image;
}
static const lv_image_dsc_t *cover(int album, int size) { return cover_ask(album, size, false); }
static const lv_image_dsc_t *cover_cached(int album, int size) { return cover_ask(album, size, true); }
static void cover_release(int album, int size) {
    pthread_mutex_lock(&cover_lock);
    for (int i = 0; i < COVERS; i++)
        if (covers[i].used && covers[i].album == album && covers[i].size == size && covers[i].refs > 0) {
            covers[i].refs--;
            break;
        }
    pthread_mutex_unlock(&cover_lock);
}
static bool covers_quiet(void) { /* D453 */
    bool quiet = true;
    pthread_mutex_lock(&cover_lock);
    for (int i = 0; i < COVERS && quiet; i++)
        quiet = !(covers[i].used && covers[i].queued && covers[i].refs);
    pthread_mutex_unlock(&cover_lock);
    return quiet;
}
static bool cover_none(int album, int size) {
    bool none = false;
    pthread_mutex_lock(&cover_lock);
    for (int i = 0; i < COVERS && !none; i++)
        none = covers[i].used && covers[i].album == album && covers[i].size == size && covers[i].failed;
    pthread_mutex_unlock(&cover_lock);
    return none;
}
/* ---- What a playlist shows beside its name (D267). The choice is playlist_art.c's, by the playlist's name. A picture
 * is made once, on a thread of its own at the lowest priority and one decode at a time with the covers; the interface
 * takes it in when it next asks how that is going, as it does a boot logo. ---- */
bool playlist_art_make(const char *image, const char *out); /* playlist_art.c, with cover.h to hand */
static volatile int art_state; /* PLAYLIST_ART_IDLE, _WORKING, or one of the two below */
enum { ART_MADE = 100, ART_COULD_NOT = 101 };
static unsigned art_picture;
typedef struct {
    char image[1024], out[640];
} ArtJob;
static void *art_worker(void *arg) {
    ArtJob *job = arg;
    background();
    pthread_mutex_lock(&decode_lock);
    bool ok = playlist_art_make(job->image, job->out);
    pthread_mutex_unlock(&decode_lock);
    printf("OASIS_PLAYLIST_COVER %s %s\n", ok ? "made from" : "could not be made from", job->image);
    free(job);
    art_state = ok ? ART_MADE : ART_COULD_NOT;
    return NULL;
}
static int playlist_cover(int playlist) {
    Row *r = row(&playlists_table, playlist);
    return r ? playlist_art_kind(r->key) : PLAYLIST_COVER_DEFAULT;
}
static void playlist_cover_set(int playlist, int kind) {
    Row *r = row(&playlists_table, playlist);
    if (!r)
        return;
    if (!strcmp(art_for, r->key))
        art_for[0] = 0; /* this over a picture still being made */
    playlist_art_set(r->key, kind);
}
static bool playlist_cover_pick(int playlist, const char *path) {
    Row *r = row(&playlists_table, playlist);
    if (!r || art_state != PLAYLIST_ART_IDLE || strlen(path) >= sizeof(((ArtJob *)0)->image))
        return false;
    ArtJob *job = calloc(1, sizeof(*job));
    unsigned picture = playlist_art_next();
    if (!job || !playlist_art_path(picture, job->out, sizeof(job->out))) {
        free(job);
        return false;
    }
    snprintf(job->image, sizeof(job->image), "%s", path);
    snprintf(art_for, sizeof(art_for), "%s", r->key);
    art_picture = picture;
    art_state = PLAYLIST_ART_WORKING;
    pthread_attr_t attr;
    pthread_t thread;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    bool started = !pthread_create(&thread, &attr, art_worker, job);
    pthread_attr_destroy(&attr);
    if (!started) {
        free(job);
        art_for[0] = 0;
        art_state = PLAYLIST_ART_IDLE;
    }
    return started;
}
static int playlist_cover_state(void) {
    int s = art_state;
    if (s != ART_MADE && s != ART_COULD_NOT)
        return s;
    char file[640];
    bool have = playlist_art_path(art_picture, file, sizeof(file)), wanted = art_for[0] != 0;
    int said = s == ART_COULD_NOT ? PLAYLIST_ART_FAILED : PLAYLIST_ART_DONE;
    if (s == ART_MADE && wanted && !playlist_art_set_picture(art_for, art_picture))
        said = PLAYLIST_ART_FAILED;
    if (s == ART_MADE && !wanted) { /* the playlist went, or chose otherwise: nothing to say */
        if (have)
            unlink(file);
        said = PLAYLIST_ART_IDLE;
    }
    art_for[0] = 0;
    art_state = PLAYLIST_ART_IDLE;
    return said;
}

/* ---- Scanning the card (D60): Sonix's scanner, on Oasis's copy of the
 * library. A run is started here and its end is seen by poll() on the UI
 * thread, which then has the library read anew. ---- */

/* Audiobooks (D67): their index's state, used by the scans too. */
static char books_root[600];
static bool books_open;
static unsigned books_serial = 1;
static int book_names_count[2] = {-1, -1};
/* Podcasts (D68): the episode playing, known to the playback code below. */
static int episode_now = -1;
static volatile bool podcast_running;
static char scan_card[256];
static int tracks_now; /* counted when no scan is writing */
static struct {
    int kind, added, removed, updated, runs;
    bool running, ended, stopped;
    unsigned ms;
    uint64_t started;
} scan_run;
/* What the scan thread told of the run under way, read once it is over. */
static volatile int told_event = -1, told_added, told_removed, told_updated;
static volatile bool told_scanned;
static volatile bool told_organized;
static void scan_told(library_update_event_t event, int added, int removed, int updated) {
    if (event == LIBRARY_UPDATE_FINISHED || event == LIBRARY_UPDATE_STOPPED) {
        told_added = added;
        told_removed = removed;
        told_updated = updated;
        __sync_synchronize();
        told_event = event;
    } else if (event == LIBRARY_UPDATE_SCANNED)
        told_scanned = true;
    else if (event == LIBRARY_UPDATE_REORGANIZED)
        told_organized = true;
}
/* What a scan of the card should come to, counted beside it by the scan's own
 * rules (D90): 13 s on 12,000 files, against ten minutes for the scan. Near
 * enough: a cue sheet makes one file several tracks. One folder open at a time,
 * as in Sonix's scan, an open DIR being 32 KB. */
#define COUNT_DEPTH 32
static pthread_t count_thread;
static bool count_started;
static volatile bool count_stop;
static volatile int scan_total;
/* The folders a scan reads at the card's top (D111), as the scan has them when the count starts: none for the whole
 * card. With some, the files loose at the top are not read either (D321: Music alone, as it comes). */
static char **count_chosen;
static int count_chosen_n;
static bool count_top_skipped(const char *name, bool folder) {
    if (!count_chosen_n)
        return false;
    if (!folder)
        return true;
    for (int i = 0; i < count_chosen_n; i++)
        if (!strcasecmp(name, count_chosen[i]))
            return false;
    return true;
}
static bool counted_kind(const char *name) {
    static const char *const kinds[] = {".wav", ".mp3", ".flac", ".ogg", ".dsf", ".dff", ".aif", ".aiff",
                                        ".aifc", ".caf", ".opus", ".wv", ".m4a", ".alac", ".aac", ".ape"};
    const char *dot = strrchr(name, '.');
    for (size_t i = 0; dot && i < sizeof(kinds) / sizeof(kinds[0]); i++)
        if (!strcasecmp(dot, kinds[i]))
            return true;
    return false;
}
static int count_folder(char *path, size_t size, int depth) {
    size_t len = strlen(path), used = 0, room = 0;
    char *subs = NULL;
    int found = 0;
    DIR *d = depth <= COUNT_DEPTH ? opendir(path) : NULL;
    if (!d)
        return 0;
    struct dirent *de;
    while (!count_stop && (de = readdir(d))) {
        const char *name = de->d_name;
        size_t n = strlen(name) + 1;
        if (name[0] == '.' || playlist_is_junk_name(name) || len + n + 1 > size)
            continue;
        bool folder = de->d_type == DT_DIR;
        if (de->d_type == DT_UNKNOWN) {
            struct stat st;
            snprintf(path + len, size - len, "/%s", name);
            folder = lstat(path, &st) == 0 && S_ISDIR(st.st_mode);
            path[len] = 0;
        }
        if (depth == 0 && count_top_skipped(name, folder))
            continue;
        if (!folder) {
            found += counted_kind(name);
            continue;
        }
        if (depth == 0 && (!strcasecmp(name, AUDIOBOOKDB_FOLDER) || !strcasecmp(name, PODCASTDL_FOLDER) ||
                           !strcasecmp(name, PODCASTDL_FOLDER_PLURAL))) /* either name, as the scan (D321) */
            continue;
        if (used + n > room) {
            char *more = realloc(subs, (used + n) * 2);
            if (!more)
                break;
            subs = more;
            room = (used + n) * 2;
        }
        memcpy(subs + used, name, n);
        used += n;
    }
    closedir(d);
    for (size_t at = 0; at < used && !count_stop; at += strlen(subs + at) + 1) {
        snprintf(path + len, size - len, "/%s", subs + at);
        found += count_folder(path, size, depth + 1);
        path[len] = 0;
    }
    free(subs);
    return found;
}
static void *count_worker(void *unused) {
    (void)unused;
    char path[512];
    snprintf(path, sizeof(path), "%s", scan_card);
    uint64_t began = perf_now();
    count_chosen = library_scan_folders(&count_chosen_n);
    int found = count_folder(path, sizeof(path), 0);
    library_scan_folders_free(count_chosen, count_chosen_n);
    count_chosen = NULL;
    count_chosen_n = 0;
    if (second_root()[0] && !count_stop) { /* read whole (D411) */
        snprintf(path, sizeof(path), "%s", second_root());
        found += count_folder(path, sizeof(path), 0);
    }
    if (!count_stop) {
        scan_total = found;
        printf("OASIS_SCAN counted tracks=%d ms=%u\n", found, (unsigned)((perf_now() - began) / 1000));
    }
    return NULL;
}
/* Over, before the card can go or another count start. */
static void count_end(void) {
    if (!count_started)
        return;
    count_stop = true;
    pthread_join(count_thread, NULL);
    count_started = false;
}
/* The card's layout (D321): its three folders, and music from the music folder alone unless the listener chose. */
static bool music_default;
static char podcast_root[600];
static bool card_top(int which, char *name, size_t size) {
    if (which == LIB_TOP_MUSIC)
        return card_layout_music(scan_card, name, size);
    /* The books' and the podcasts' as their indexes spell them, so a path moved in is theirs as text too. */
    const char *slash = which == LIB_TOP_PODCASTS ? strrchr(podcast_root, '/') : NULL;
    snprintf(name, size, "%s", slash ? slash + 1 : CARD_LAYOUT_BOOKS);
    char path[700];
    struct stat st;
    snprintf(path, sizeof(path), "%s/%s", scan_card, name);
    return scan_card[0] && !stat(path, &st) && S_ISDIR(st.st_mode);
}
static void music_default_apply(void) {
    if (!music_default || !scan_card[0])
        return;
    char name[LIB_FOLDER_NAME];
    card_top(LIB_TOP_MUSIC, name, sizeof(name));
    int count = 0;
    char **saved = library_scan_folders(&count);
    bool same = count == 1 && !strcmp(saved[0], name);
    library_scan_folders_free(saved, count);
    if (!same) {
        const char *list[1] = {name};
        library_scan_folders_set(list, 1);
        printf("OASIS_SCAN music folder %s\n", name);
    }
}
static void music_default_set(bool on) {
    music_default = on;
    music_default_apply();
}
static const char *const SCAN_NAMES[] = {"card", "folders", "changes", "books", "organize"};
static bool scan(int kind, const char *const *folders, int count) {
    if (!scan_card[0] || library_scan_running() || audiobookdb_scan_running() || kind < SCAN_CARD ||
        kind > SCAN_ORGANIZE || (kind == SCAN_BOOKS && !books_open))
        return false;
    if (kind != SCAN_BOOKS && kind != SCAN_ORGANIZE) /* a sync may have changed card.json's musicFolder */
        music_default_apply();
    told_event = -1;
    told_scanned = false;
    told_organized = false;
    bool ok = false;
    if (kind == SCAN_ORGANIZE)
        ok = library_organize_check(); /* nothing to do if they came back to what it was filed under */
    else if (kind == SCAN_BOOKS)
        ok = audiobookdb_scan_start(books_root);
    else if (kind == SCAN_CARD)
        ok = library_scan_start(scan_card);
    else if (kind == SCAN_FOLDERS) { /* the paths the UI has are from the card's root */
        char *full[64];
        int n = 0;
        for (int i = 0; i < count && n < 64; i++)
            if (folders[i] && folders[i][0] && (full[n] = malloc(strlen(scan_card) + strlen(folders[i]) + 2))) {
                sprintf(full[n], "%s/%s", scan_card, folders[i]);
                n++;
            }
        ok = n > 0 && library_rescan_folders(scan_card, (const char *const *)full, n);
        for (int i = 0; i < n; i++)
            free(full[i]);
    } else
        ok = library_detect_changes_now(scan_card);
    if (ok) { /* asked for by Files (D229): quiet after it */
        scan_quiet = files_scan_quiet && (kind == SCAN_FOLDERS || kind == SCAN_CHANGES);
        files_scan_quiet = false;
        if (kind != SCAN_BOOKS && kind != SCAN_ORGANIZE)
            art_owed();
    }
    printf("OASIS_SCAN start kind=%s folders=%d ok=%d%s\n", SCAN_NAMES[kind], kind == SCAN_FOLDERS ? count : 0, ok,
           ok && scan_quiet ? " quiet" : "");
    if (ok) {
        scan_run.kind = kind;
        scan_run.running = true;
        scan_run.started = perf_now();
        if (kind == SCAN_CARD) {
            count_end();
            count_stop = false;
            scan_total = 0;
            count_started = pthread_create(&count_thread, NULL, count_worker, NULL) == 0;
        }
    }
    return ok;
}
static void scan_stop(void) {
    count_stop = true;
    if (scan_run.running && scan_run.kind == SCAN_BOOKS)
        audiobookdb_scan_stop();
    else if (scan_run.running)
        library_scan_stop();
}
static void scan_retagged(bool on) { library_set_detect_retagged(on); }
/* For the device check: one track the index says it read at another time than
 * its file's, in Oasis's copy of the library, as a retagged file would be. A
 * look for changes then reads it again; nothing on the card is touched. */
bool lib_sonix_age_one(void) {
    sqlite3 *db = NULL;
    if (!library_file[0] || sqlite3_open(library_file, &db) != SQLITE_OK) {
        printf("OASIS_AGE_ONE cannot open \"%s\"\n", library_file);
        sqlite3_close(db);
        return false;
    }
    /* The library's own connection can still hold the file a moment after a look for changes: waited for, as a
     * write that gives up at once failed the R1's check (D193). And why, when it fails. */
    sqlite3_busy_timeout(db, 5000);
    int rc = sqlite3_exec(db,
                          "UPDATE MEDIA_TABLE SET mtime = mtime - 1 WHERE rowid = "
                          "(SELECT MIN(rowid) FROM MEDIA_TABLE WHERE path NOT LIKE '%?track=%')",
                          NULL, NULL, NULL);
    int changes = rc == SQLITE_OK ? sqlite3_changes(db) : 0;
    if (rc != SQLITE_OK || changes != 1)
        printf("OASIS_AGE_ONE rc=%d changes=%d: %s\n", rc, changes, sqlite3_errmsg(db));
    sqlite3_close(db);
    return rc == SQLITE_OK && changes == 1;
}
/* For the device check (D263): a track of the library's that Oasis has not
 * named yet, or not since the last scan, with the artist the library's own
 * list gives it, to be looked up by its file alone, as a row of Up next is.
 * Not a track of a cue sheet: its path is no file to find. */
typedef struct {
    char *path, *artist;
    size_t path_size, artist_size;
    bool found;
} Unseen;
static bool unseen_row(const char *name, const char *path, const char *artist, void *user) {
    Unseen *u = user;
    (void)name;
    if (!path || !path[0] || strstr(path, "?track="))
        return true;
    for (uint32_t i = tracks_table.slot_cap ? hash(path) & (uint32_t)(tracks_table.slot_cap - 1) : 0;
         tracks_table.slot_cap && tracks_table.slots[i]; i = (i + 1) & (uint32_t)(tracks_table.slot_cap - 1)) {
        Row *r = &tracks_table.rows[tracks_table.slots[i] - 1];
        if (!strcmp(r->key, path)) {
            if (r->gen == lib_gen)
                return true; /* named in this generation: the next */
            break;
        }
    }
    snprintf(u->path, u->path_size, "%s", path);
    snprintf(u->artist, u->artist_size, "%s", artist ? artist : "");
    u->found = true;
    return false;
}
bool lib_sonix_unseen_track(char *path, size_t path_size, char *artist, size_t artist_size) {
    Unseen u = {path, artist, path_size, artist_size, false};
    path[0] = artist[0] = 0;
    library_for_each(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_NONE, NULL, unseen_row, &u);
    return u.found;
}
/* What a scan changed is read anew: the rows, the counts and the covers not
 * on screen (an album may have another picture, or another first track). */
static void library_reset(void) {
    lib_gen++;
    places_album = -1;
    if (counts_running)
        counts_stale = true;
    else
        counts_start();
    pthread_mutex_lock(&cover_lock);
    for (int i = 0; i < COVERS; i++) {
        Cover *c = &covers[i];
        if (!c->used || (reset_keeps_covers && c->ready)) /* D229: those in hand stay */
            continue;
        if (c->refs || c->queued) /* on the screen: read anew once it is let go (D468) */
            c->old = true;
        else
            cover_drop(c);
    }
    pthread_mutex_unlock(&cover_lock);
    lib_library_changed = true;
    lib_subtitles_changed = true;
}
/* On the UI thread, from poll(): the end of a run, once its thread is over. */
/* Filed under other settings than these, by a reset, a copy of the settings put back or a run cut
 * short: filed again a little after the start, as SonixOS does (D116). */
static void organize_look(void) {
    static bool looked;
    static uint64_t first;
    if (looked || !lib_sonix_kept_config)
        return;
    if (!first)
        first = perf_now();
    if (perf_now() - first < 5000000)
        return;
    looked = true;
    if (scan_run.running || library_scan_running())
        return;
    told_organized = false;
    if (library_organize_check()) {
        scan_run.kind = SCAN_ORGANIZE;
        scan_run.running = true;
        scan_run.started = perf_now();
        puts("OASIS_SCAN start kind=organize: it was filed under other settings");
    }
}
static void scan_poll(void) {
    organize_look();
    if (!scan_run.running || library_scan_running() || audiobookdb_scan_running())
        return;
    __sync_synchronize();
    count_end();
    scan_run.running = false;
    scan_run.ended = true;
    scan_run.ms = (unsigned)((perf_now() - scan_run.started) / 1000);
    tracks_now = library_track_count();
    bool changed;
    if (scan_run.kind == SCAN_BOOKS) { /* the books' index, wiped and filled again */
        scan_run.stopped = false;
        scan_run.added = audiobookdb_count();
        scan_run.removed = scan_run.updated = 0;
        book_names_count[0] = book_names_count[1] = -1;
        books_serial++;
        scan_run.runs++;
        printf("OASIS_SCAN end kind=books books=%d ms=%u\n", scan_run.added, scan_run.ms);
        lib_library_changed = true;
        return;
    }
    if (scan_run.kind == SCAN_ORGANIZE) {
        scan_run.stopped = !told_organized;
        scan_run.added = scan_run.removed = scan_run.updated = 0;
        changed = true;
    } else if (scan_run.kind == SCAN_CARD) { /* the index was emptied and filled again */
        scan_run.stopped = !told_scanned;
        scan_run.added = tracks_now;
        scan_run.removed = scan_run.updated = 0;
        changed = true;
    } else {
        scan_run.stopped = told_event != LIBRARY_UPDATE_FINISHED;
        scan_run.added = told_added;
        scan_run.removed = told_removed;
        scan_run.updated = told_updated;
        changed = told_added || told_removed || told_updated;
    }
    scan_run.runs++;
    printf("OASIS_SCAN end kind=%s stopped=%d added=%d removed=%d updated=%d tracks=%d ms=%u\n",
           SCAN_NAMES[scan_run.kind], scan_run.stopped, scan_run.added, scan_run.removed, scan_run.updated, tracks_now,
           scan_run.ms);
    if (changed) { /* the album counts are made again, and then ask for the pass over the covers */
        reset_keeps_covers = scan_quiet;
        library_reset();
        reset_keeps_covers = false;
    } else if (art_wanted && !scan_run.stopped) /* a picture put beside the songs is no change to the library (D468) */
        art_ask();
    scan_quiet = false;
    if (m3u_on) /* what a computer did to the Playlist folder (D154) and playlist_data (D351), brought in */
        m3u_ask(M3U_LOOK, NULL);
}
static volatile int art_done, art_total;
/* A pass making covers, so writing to the card; and the session ending, when no pass goes on or begins (D281). */
static volatile bool art_working, art_closing;
static void scan_state(LibScan *out) {
    memset(out, 0, sizeof(*out));
    out->running = scan_run.running;
    out->kind = scan_run.kind;
    out->ended = scan_run.ended;
    out->stopped = scan_run.stopped;
    out->added = scan_run.added;
    out->removed = scan_run.removed;
    out->updated = scan_run.updated;
    out->ms = scan_run.ms;
    out->runs = scan_run.runs;
    out->tracks = tracks_now;
    out->art_done = art_done;
    out->art_total = art_total;
    out->art_making = art_working && !art_closing && art_done < art_total; /* D281 */
    if (scan_run.running && scan_run.kind == SCAN_ORGANIZE)
        snprintf(out->folder, sizeof(out->folder), "Artists, genres and albums");
    else if (scan_run.running && scan_run.kind == SCAN_BOOKS) {
        out->found = audiobookdb_scan_found();
        snprintf(out->folder, sizeof(out->folder), "Audiobooks");
    } else if (scan_run.running) {
        out->found = library_scan_found();
        out->total = scan_run.kind == SCAN_CARD ? scan_total : 0;
        char folder[512];
        library_scan_current_folder(folder, sizeof(folder));
        char rest[700];
        if (!strcmp(folder, SECOND_CARD_ROOT))
            snprintf(rest, sizeof(rest), "%s", oasis_words("Second card"));
        else if (!strcmp(folder, scan_card))
            rest[0] = 0;
        else
            file_said(folder, rest, sizeof(rest));
        snprintf(out->folder, sizeof(out->folder), "%.*s", (int)sizeof(out->folder) - 1, rest);
    }
}
/* The card's library made with nothing on the screen, for a card Oasis has never scanned (D275): the backend check needs
 * a library, and a new player's first card has none until Oasis has run on it. A library with tracks is left as it is.
 * Started and polled as the pages do (scan(), scan_poll()), its progress every ten seconds; stopped, as a scan the user
 * ends, at the time given. True once the card's tracks are in. */
bool lib_sonix_scan_card_now(unsigned seconds) {
    int before = library_track_count();
    if (before > 0) {
        printf("OASIS_LIBRARY_SCAN kept tracks=%d\n", before);
        return true;
    }
    if (!scan(SCAN_CARD, NULL, 0))
        return false;
    uint64_t began = perf_now(), told = began;
    while (scan_run.running) {
        usleep(200000);
        scan_poll();
        uint64_t now = perf_now();
        if (now - told >= 10000000) {
            told = now;
            printf("OASIS_LIBRARY_SCAN found=%d of=%d s=%u\n", library_scan_found(), scan_total,
                   (unsigned)((now - began) / 1000000));
            fflush(stdout);
        }
        if (now - began >= (uint64_t)seconds * 1000000) {
            scan_stop();
            for (int i = 0; i < 300 && scan_run.running; i++) {
                usleep(100000);
                scan_poll();
            }
            printf("OASIS_LIBRARY_SCAN stopped at %u s\n", seconds);
            return false;
        }
    }
    printf("OASIS_LIBRARY_SCAN made tracks=%d stopped=%d ms=%u\n", tracks_now, scan_run.stopped, scan_run.ms);
    return !scan_run.stopped && tracks_now > 0;
}
static int folder_name_order(const void *a, const void *b) { return name_order(a, b); }
static int scan_list(char (*names)[LIB_FOLDER_NAME], int max) {
    int count = 0, n = 0;
    char **saved = library_scan_folders(&count);
    for (int i = 0; i < count && n < max; i++)
        if (strlen(saved[i]) < LIB_FOLDER_NAME)
            memcpy(names[n++], saved[i], strlen(saved[i]) + 1);
    library_scan_folders_free(saved, count);
    return n;
}
static void scan_list_set(const char *const *names, int count) {
    library_scan_folders_set(names, count);
}
/* Pictures on the card and the boot logo (D118). The logo is written by the backend where the
 * firmware's boot script looks, /usr/data/bootlogo.jpeg, with the marker it reads on raw flash. */
static int picture_order(const void *a, const void *b) { return name_order(a, b); }
static int card_pictures(const char *folder, char (*names)[LIB_FOLDER_NAME], int max) {
    char path[600];
    snprintf(path, sizeof(path), "%s/%s", scan_card, folder);
    DIR *d = scan_card[0] ? opendir(path) : NULL;
    int n = 0;
    struct dirent *de;
    while (d && n < max && (de = readdir(d))) {
        const char *dot = strrchr(de->d_name, '.');
        if (de->d_name[0] == '.' || !dot || strlen(de->d_name) >= LIB_FOLDER_NAME ||
            (strcasecmp(dot, ".jpg") && strcasecmp(dot, ".jpeg") && strcasecmp(dot, ".png")))
            continue;
        snprintf(names[n++], LIB_FOLDER_NAME, "%s", de->d_name);
    }
    if (d)
        closedir(d);
    qsort(names, (size_t)n, LIB_FOLDER_NAME, picture_order);
    return n;
}
static volatile int logo_state;
static char logo_file[LIB_FOLDER_NAME];
static const char *boot_logo(void) { return bootlogo_has_custom() ? config_get("ui", "bootlogo_file", "") : ""; }
/* The boot screen built in (D270), put where the logo maker can read it, as it reads a card's picture. */
#include "boot_screen.inc"
#define BOOT_SCREEN_FILE "/tmp/oasis-boot-screen.png"
static bool boot_screen_written(void) {
    const unsigned char *data = SCREEN_W != 480 ? NULL : SCREEN_H == 800 ? BOOT_SCREEN_480X800 : SCREEN_H == 720 ? BOOT_SCREEN_480X720 : NULL;
    size_t size = !data ? 0 : data == BOOT_SCREEN_480X800 ? sizeof(BOOT_SCREEN_480X800) : sizeof(BOOT_SCREEN_480X720);
    FILE *f = data ? fopen(BOOT_SCREEN_FILE, "wb") : NULL;
    if (!f)
        return false;
    bool ok = fwrite(data, 1, size, f) == size;
    return !fclose(f) && ok;
}
static void *logo_worker(void *arg) {
    (void)arg;
    char path[600];
    bool built_in = !strcmp(logo_file, LIB_BOOT_LOGO_OASIS), ready = true;
    if (built_in) {
        snprintf(path, sizeof(path), "%s", BOOT_SCREEN_FILE);
        ready = boot_screen_written();
    } else
        snprintf(path, sizeof(path), "%s/Bootlogo/%s", scan_card, logo_file);
    bool ok = ready && bootlogo_make_custom(path, SCREEN_W, SCREEN_H); /* the screen as it is: 720 tall on the R3 Pro II, 360x640 on the AP80 */
    if (built_in)
        unlink(BOOT_SCREEN_FILE);
    printf("OASIS_BOOT_LOGO %s %s\n", ok ? "made from" : "could not be made from", logo_file);
    logo_state = ok ? BOOT_LOGO_MADE : BOOT_LOGO_FAILED;
    return NULL;
}
static bool boot_logo_set(const char *file) {
    if (logo_state == BOOT_LOGO_WORKING || (!scan_card[0] && strcmp(file, LIB_BOOT_LOGO_OASIS)))
        return false;
    snprintf(logo_file, sizeof(logo_file), "%s", file);
    logo_state = BOOT_LOGO_WORKING;
    pthread_attr_t attr;
    pthread_t thread;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    bool ok = !pthread_create(&thread, &attr, logo_worker, NULL);
    pthread_attr_destroy(&attr);
    if (!ok)
        logo_state = BOOT_LOGO_FAILED;
    return ok;
}
static int boot_logo_state(void) { return logo_state; }
static void boot_logo_finish(bool dark) {
    config_set("ui", "bootlogo_file", logo_file);
    config_save();
    bootlogo_follow(dark, 0);
    logo_state = BOOT_LOGO_IDLE;
}
static void boot_logo_finish_failed(void) { logo_state = BOOT_LOGO_IDLE; }
static void boot_logo_clear(bool dark) {
    bootlogo_clear_custom();
    config_set("ui", "bootlogo_file", "");
    config_save();
    bootlogo_follow(dark, 0);
}
/* Chinese names by their pinyin (D498): as the listener switched it; until then on while Oasis is in Chinese. The
 * language is Oasis's own setting, read after the library is open, so what it last was is kept here beside the switch. */
static bool pinyin_wanted(void) {
    long chosen = config_get_int("library", "pinyin_order", -1);
    return chosen >= 0 ? chosen != 0 : config_get_int("library", "pinyin_language", 0) != 0;
}
static void own_lists_order(void);
/* The library's lists, its stored keys and the names Oasis sorts itself, all at once: no scan is needed. */
static void pinyin_use(void) {
    static bool used;
    bool on = pinyin_wanted();
    pinyin_names(on);
    library_set_readings(on ? pinyin_reading : NULL, PINYIN_TABLE);
    if (on != used)
        own_lists_order();
    used = on;
}
static void names_language(bool chinese) {
    if ((config_get_int("library", "pinyin_language", 0) != 0) != chinese) {
        config_set_int("library", "pinyin_language", chinese);
        config_save();
    }
    pinyin_use();
}
/* How the library is filed (D116). The re-filing is a run of its own, after a change. */
static bool organize_get(int what) {
    switch (what) {
    case LIB_ORG_PINYIN:
        return pinyin_wanted();
    case LIB_ORG_SPLIT_ARTISTS:
        return library_split_artists();
    case LIB_ORG_SPLIT_ALBUM_ARTISTS:
        return library_split_album_artists();
    case LIB_ORG_SPLIT_GENRES:
        return library_split_genres();
    case LIB_ORG_JOIN_ALBUMS:
        return library_join_albums();
    case LIB_ORG_TRACK_ARTIST:
        return metadata_track_artist();
    case LIB_ORG_SKIP_ARTICLES:
        return library_skip_articles();
    default:
        return false;
    }
}
static void organize_set(int what, bool on) {
    switch (what) {
    case LIB_ORG_SPLIT_ARTISTS:
        library_set_split_artists(on);
        break;
    case LIB_ORG_SPLIT_ALBUM_ARTISTS:
        library_set_split_album_artists(on);
        break;
    case LIB_ORG_SPLIT_GENRES:
        library_set_split_genres(on);
        break;
    case LIB_ORG_JOIN_ALBUMS:
        library_set_join_albums(on);
        break;
    case LIB_ORG_TRACK_ARTIST:
        metadata_set_track_artist(on);
        break;
    case LIB_ORG_SKIP_ARTICLES: /* in the keys a scan writes: it shows after the next one */
        config_set_int("player", "skip_articles", on ? 1 : 0);
        config_save();
        library_set_skip_articles(on);
        break;
    case LIB_ORG_PINYIN:
        config_set_int("library", "pinyin_order", on);
        config_save();
        pinyin_use();
        break;
    default:
        break;
    }
}
static unsigned separators(bool genres) { return genres ? library_genre_separators() : library_artist_separators(); }
static void separators_set(bool genres, unsigned set) {
    if (genres)
        library_set_genre_separators(set);
    else
        library_set_artist_separators(set);
}
static int unsplit_list(char (*names)[LIB_FOLDER_NAME], int max) {
    int count = 0, n = 0;
    char **saved = library_artist_exceptions(&count);
    for (int i = 0; i < count && n < max; i++)
        if (strlen(saved[i]) < LIB_FOLDER_NAME)
            memcpy(names[n++], saved[i], strlen(saved[i]) + 1);
    library_artist_exceptions_free(saved, count);
    return n;
}
static void unsplit_set(const char *const *names, int count) { library_set_artist_exceptions(names, count); }
static int folders(const char *path, char (*names)[LIB_FOLDER_NAME], int max) {
    char dir_path[600];
    snprintf(dir_path, sizeof(dir_path), "%s%s%s", scan_card, path[0] ? "/" : "", path);
    DIR *d = scan_card[0] ? opendir(dir_path) : NULL;
    if (!d)
        return 0;
    int n = 0;
    struct dirent *e;
    while (n < max && (e = readdir(d))) {
        /* What the scanner leaves out: hidden names and the junk a computer leaves. */
        if (e->d_name[0] == '.' || playlist_is_junk_name(e->d_name) || strlen(e->d_name) >= LIB_FOLDER_NAME ||
            !strcasecmp(e->d_name, "System Volume Information"))
            continue;
        bool dir = e->d_type == DT_DIR;
        if (e->d_type == DT_UNKNOWN || e->d_type == DT_LNK) {
            char child[900];
            struct stat st;
            snprintf(child, sizeof(child), "%s/%s", dir_path, e->d_name);
            dir = !stat(child, &st) && S_ISDIR(st.st_mode);
        }
        if (dir) /* short enough: looked at above */
            memcpy(names[n++], e->d_name, strlen(e->d_name) + 1);
    }
    closedir(d);
    qsort(names, (size_t)n, LIB_FOLDER_NAME, folder_name_order);
    return n;
}

/* ---- Covers made ahead (D60): every album's, at the album page's size and
 * the lists', and the lists' of every song of no album (D469), into Sonix's
 * thumbnail cache on the card, so no list waits for a first decode. Once per
 * card: a note of the library it was made for skips the pass when nothing has
 * changed. At the lowest priority, and out of the way of the screen's own
 * covers, a scroll and a scan. A session's work: a check does not do it. ---- */

/* ART_SIZES, the sizes made ahead: with the covers above, which shrink them to the other sizes (D303). */
/* art_working, art_closing: above, with what scan_state says of them (D281). */
static pthread_mutex_t art_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t art_cond = PTHREAD_COND_INITIALIZER;
static volatile bool art_asked;
static volatile unsigned art_passes; /* passes that have ended with covers made: Sleeves' small ones are looked for again (D418) */
static volatile unsigned art_others; /* covers made another picture than they were, when the last pass ended (D468) */
static volatile unsigned art_ended;  /* passes over the albums, whole or not: for the covers check */
/* The note, in Oasis's folder on the card, of the library whose every cover has been looked at against its files. It goes as
 * a scan begins, so that a pass after it looks again whatever the scan found, in the next session if this one ends before. */
static char art_note[600];
static unsigned art_scans; /* under art_lock: a scan begun during a pass is not that pass's to note */
static void art_owed(void) {
    pthread_mutex_lock(&art_lock);
    art_scans++;
    if (art_note[0])
        unlink(art_note);
    pthread_mutex_unlock(&art_lock);
}
static void art_ask(void) {
    pthread_mutex_lock(&art_lock);
    art_asked = true;
    pthread_cond_signal(&art_cond);
    pthread_mutex_unlock(&art_lock);
}
static bool art_waits(void) {
    uint32_t now = (uint32_t)(perf_now() / 1000);
    if (library_scan_running() || now - lib_list_moved_ms < 1000 || now - lib_flow_moved_ms < 1000)
        return true;
    bool busy = false;
    pthread_mutex_lock(&cover_lock);
    for (int i = 0; i < COVERS && !busy; i++)
        busy = covers[i].used && covers[i].queued;
    pthread_mutex_unlock(&cover_lock);
    return busy;
}
/* The replay gain pass keeps out of the way as these do (D148). */
bool lib_sonix_card_wanted(void) { return art_waits(); }
/* And looks again after every scan that ends, one shorter than its 2 s nap among them (D161). */
int lib_sonix_scans_ended(void) { return __atomic_load_n(&scan_run.runs, __ATOMIC_RELAXED); }
typedef struct {
    char **names, **paths; /* an album and its first track; or no name, and a song of no album (D469) */
    int n, cap;
} AlbumList;
static bool keep_album(const char *name, const char *path, const char *artist, void *user) {
    (void)artist;
    AlbumList *l = user;
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 512;
        char **names = realloc(l->names, (size_t)cap * sizeof(char *));
        if (!names)
            return false;
        l->names = names;
        char **paths = realloc(l->paths, (size_t)cap * sizeof(char *));
        if (!paths)
            return false;
        l->paths = paths;
        l->cap = cap;
    }
    l->names[l->n] = name ? copy(name) : NULL;
    l->paths[l->n++] = path && path[0] ? copy(path) : NULL;
    return true;
}
static bool keep_single(const char *name, const char *path, const char *artist, void *user) {
    (void)name;
    return !path || !path[0] || keep_album(NULL, path, artist, user);
}
static int path_order(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static uint64_t pack_version(const char *path);
/* What an album's cover is made with beside its first track: the picture file's name, time and size, 0 for none. False
 * where that cannot be told, as on a card that is out: what the cache has is left as it is then. */
static bool art_beside(const char *song, albumart_folder_t *folder, uint64_t *picture) {
    char file[1300];
    int found = albumart_beside(song, folder, file, sizeof(file));
    *picture = found > 0 ? pack_version(file) : 0;
    return !found || (found > 0 && *picture);
}
/* Whether a song's covers are still to be made, or were made of another file or with another picture beside it than is there
 * now (D468). Ones that could not be made are not tried again until those have changed, or the library has: `library`
 * stands for it. Ones from before any of this was noted are gone over once. */
static bool art_wants(const char *song, albumart_folder_t *folder, int size, uint64_t library) {
    uint64_t now;
    cover_note_t was;
    if (!art_beside(song, folder, &now))
        return false;
    if (!cover_noted(song, &was))
        return now || cover_thumb_has(song, size) != 0;
    return now != was.picture || cover_thumb_song(song) != was.song || (was.failed && was.failed != (library | 1));
}
/* What a cover looks like, for telling whether one made anew is another picture; 0 for none. */
static uint64_t art_look(const cover_image_t *c) {
    uint64_t h = 1469598103934665603ULL ^ c->dsc.header.w;
    for (size_t i = 0; i < image_bytes(c); i++)
        h = (h ^ c->dsc.data[i]) * 1099511628211ULL;
    return h ? h : 1;
}
/* What a pass came to. */
typedef struct {
    int made, others;   /* albums with covers made; and those among them with another picture than before */
    bool screen_wrong;  /* one in use on a page is not what it should be any more */
} ArtMade;
/* One album's covers made, over what the cache has under its first track. For a song of no album (D469; album NULL) the
 * lists' alone, the one compared, as there may be thousands of them: a larger one is made as a page asks for it. */
static void art_make(const char *album, const char *song, uint64_t library, ArtMade *m) {
    enum { SIZES = sizeof(ART_SIZES) / sizeof(ART_SIZES[0]) };
    cover_note_t was, now = {.song = cover_thumb_song(song)}; /* taken before the picture is read: one changed meanwhile */
    albumart_folder_t folder = {0};                           /* is seen the next time */
    bool told = art_beside(song, &folder, &now.picture);
    albumart_folder_done(&folder);
    if (!told)
        return;
    bool noted = cover_noted(song, &was), put = true;
    cover_image_t image[SIZES];
    memset(image, 0, sizeof(image));
    int had = 0, whole = 0, compared = 0, before = -1, got;
    pthread_mutex_lock(&decode_lock);
    for (int k = 0; k < SIZES; k++) {
        int has = cover_thumb_has(song, ART_SIZES[k]);
        had += has >= 0;
        whole += has > 0;
        if (ART_SIZES[k] == ART_COMPARED)
            compared = k;
        if (has > 0 && (before < 0 || k == compared))
            before = k;
    }
    if (noted || before < 0)
        before = compared;
    else if (cover_thumb_cached(song, ART_SIZES[before], &image[before])) { /* from before this was noted, or a page's */
        was.look = art_look(&image[before]);
        cover_free(&image[before]);
    }
    got = cover_thumb_again(song, ART_COMPARED, &image[compared]);
    now.look = got > 0 ? art_look(&image[compared]) : got < 0 && before == compared ? was.look : 0;
    /* From before this was noted, and the same picture as it was: all of it stays, so that the first start after an update
     * does not write every cover on the card again. */
    bool kept = !noted && (album ? whole == SIZES : before == compared) && got > 0 && now.look == was.look;
    for (int k = 0; album && k < SIZES && got > 0 && !kept; k++)
        if (k != compared && cover_thumb_again(song, ART_SIZES[k], &image[k]) <= 0)
            got = -1;
    /* All or none of them, the one compared last: cut short before it, or on a card with no room, they are made again. */
    for (int k = 0; k <= SIZES && got >= 0 && !kept && put; k++)
        if (k != compared) {
            int at = k < SIZES ? k : compared;
            if (album || at == compared)
                put = cover_thumb_put(song, ART_SIZES[at], got ? &image[at] : NULL);
            else
                cover_thumb_forget(song, ART_SIZES[at]);
        }
    bool other = got >= 0 && (noted || had) && (got ? art_look(&image[before]) : 0) != was.look;
    for (int k = 0; k < SIZES; k++)
        cover_free(&image[k]);
    pthread_mutex_unlock(&decode_lock);
    if (!put)
        return;
    now.again = was.again + other;
    now.failed = got < 0 ? library | 1 : 0; /* what the cache had stays */
    cover_note(song, &now);
    if (other) { /* and one a page took from the song that is first by name, before this pass could say which is */
        char *listed = album ? album_track_listed(album) : NULL;
        for (int k = 0; listed && strcmp(listed, song) && k < SIZES; k++)
            cover_thumb_forget(listed, ART_SIZES[k]);
        free(listed);
    }
    if (other || !had) /* also one asked for before, and not to be had then */
        m->screen_wrong |= covers_old(pack_hash(album ? album : song), other, got > 0);
    m->others += other;
    m->made += got > 0 && !kept;
}
/* The pass's turn, waited for; false where it is to stop. */
static bool art_goes_on(void) {
    while (art_waits() && !art_asked && !art_closing)
        usleep(200000);
    return !art_asked && !art_closing;
}
/* Every album's first track set down (album_first), as this pass has them. */
static void art_firsts(const AlbumList *l, int gen) {
    AlbumFirsts *now = malloc(sizeof(*now) + (size_t)l->n * sizeof(AlbumFirst));
    if (!now)
        return;
    now->gen = gen;
    now->n = 0;
    for (int i = 0; i < l->n; i++)
        if (l->names[i] && l->paths[i])
            now->at[now->n++] = (AlbumFirst){pack_hash(l->names[i]), copy(l->paths[i])};
    qsort(now->at, (size_t)now->n, sizeof(AlbumFirst), album_first_order);
    pthread_mutex_lock(&album_firsts_lock);
    AlbumFirsts *old = album_firsts;
    album_firsts = now;
    pthread_mutex_unlock(&album_firsts_lock);
    for (int i = 0; old && i < old->n; i++)
        free(old->at[i].path);
    free(old);
}
static void art_pass(void) {
    AlbumList l = {0};
    int gen = lib_gen;
    pthread_mutex_lock(&art_lock);
    unsigned scans = art_scans;
    pthread_mutex_unlock(&art_lock);
    library_index_t *ix = library_index_open(LIBRARY_LIST_ALBUMS, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    for (int offset = 0, got; ix; offset += got)
        if ((got = library_index_window(ix, offset, 20, keep_album, &l)) < 20)
            break;
    if (ix)
        library_index_close(ix);
    int albums = l.n;
    ix = library_index_open(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_ALBUM, "", LIBRARY_ORDER_DEFAULT, false);
    for (int offset = 0, got; ix; offset += got)
        if ((got = library_index_window(ix, offset, 20, keep_single, &l)) < 20)
            break;
    if (ix)
        library_index_close(ix);
    if (l.n > albums) /* a folder's together, so that it is read once; they have no names to go with them */
        qsort(l.paths + albums, (size_t)(l.n - albums), sizeof(char *), path_order);
    uint64_t library = ART_OPENS;
    for (int i = 0; i < l.n; i++) {
        if (!l.paths[i] && l.names[i])
            l.paths[i] = album_track(l.names[i]);
        library = (library ^ pack_hash(l.names[i] ? l.names[i] : "")) * 1099511628211ULL;
        library = (library ^ pack_hash(l.paths[i] ? l.paths[i] : "")) * 1099511628211ULL;
    }
    art_firsts(&l, gen);
    char note[96] = "", had[96] = "";
    /* A new size, or another first track of an album (D468; the two counts alone before): looked at again. */
    snprintf(note, sizeof(note), "%d %d %d %016llx\n", l.n, library_track_count(), ART_SIZES[ART_LAST], (unsigned long long)library);
    FILE *f = fopen(art_note, "r");
    if (f) {
        if (!fgets(had, sizeof(had), f))
            had[0] = 0;
        fclose(f);
    }
    uint64_t t0 = perf_now();
    /* First what there is to do, which is a look at each album's folder and nothing written; then the covers, counted as
     * they are made (D281). */
    int looked = 0, left = 0, i = 0;
    unsigned folders = albumart_folder_reads;
    albumart_folder_t folder = {0};
    ArtMade m = {0, 0, false};
    uint8_t *todo = l.n && strcmp(note, had) ? calloc((size_t)l.n, 1) : NULL;
    art_working = todo;
    for (; todo && i < l.n && art_goes_on(); i++)
        if (l.paths[i]) {
            left += todo[i] = art_wants(l.paths[i], &folder, l.names[i] ? ART_SIZES[ART_LAST] : ART_COMPARED, library);
            looked++;
        }
    albumart_folder_done(&folder);
    folders = albumart_folder_reads - folders;
    bool whole = todo && i == l.n;
    if (whole) {
        art_done = l.n - left;
        art_total = l.n;
    }
    for (i = 0; whole && i < l.n; i++)
        if (todo[i] && (whole = art_goes_on())) {
            art_make(l.names[i], l.paths[i], library, &m);
            art_done++;
        }
    art_working = false;
    art_passes += m.made > 0; /* Sleeves' packed ones looked for again (D418) */
    art_others += m.others;
    if (m.screen_wrong) /* once, and not for each: the page takes all its covers again */
        lib_covers_replaced = true;
    pthread_mutex_lock(&art_lock);
    if (whole && art_scans == scans && (f = fopen(art_note, "w"))) { /* or the next one, or the next session, goes on */
        fputs(note, f);
        fclose(f);
    }
    pthread_mutex_unlock(&art_lock);
    art_ended++;
    printf("OASIS_ART albums=%d songs=%d looked=%d folders=%u todo=%d made=%d others=%d done=%d ms=%u%s\n", albums, l.n - albums, looked,
           folders, left, m.made, m.others, art_done, (unsigned)((perf_now() - t0) / 1000), todo && !whole ? " (to be gone on with)" : "");
    free(todo);
    for (int k = 0; k < l.n; k++) {
        free(l.names[k]);
        free(l.paths[k]);
    }
    free(l.names);
    free(l.paths);
}
/* The pass over every album here and now, for a check on a card it has not been over (D418). */
void lib_sonix_art_now(void) {
    art_owed();
    art_pass();
}
static void *art_thread(void *arg) {
    (void)arg;
    background();
    for (;;) {
        pthread_mutex_lock(&art_lock);
        while (!art_asked)
            pthread_cond_wait(&art_cond, &art_lock);
        art_asked = false;
        pthread_mutex_unlock(&art_lock);
        if (!art_closing) /* the session ending: none begins (D281) */
            art_pass();
    }
    return NULL;
}
/* ---- Sleeves' row and its packed covers (D418) ----
 * The slider crosses hundreds of albums a second, and a cover in the card's cache takes about 8 ms to read, so no loader
 * keeps up with a finger; and a library window read for each forty albums passed held the frames up besides. So the whole
 * row's albums are read once, behind the screen, in the order the list has, and the 164 px cover of every album is kept
 * packed (flow_pack) in a file of its own on the card, each where it can be read in one go as the frame that needs it is
 * drawn. One worker reads the row and packs what is missing, one job at a time; the row is handed over whole on the UI's
 * thread, and each cover marked as it is there.
 *
 * .local/sleeves holds the covers, each after the hash of its album's name, which is looked at whenever one is read: what
 * a write cut short left is no picture. .local/sleeves-index says for each place whose cover it is and from which file,
 * as Sonix's cache does (path, time, size), so a changed cover is packed again. By the album and not the file, as which
 * of an album's files stands for it is not the same in every list; it is written only
 * once the covers it names are on the card, some at a time. */
#define PACK_RECORD (8 + FLOW_PACK_BYTES)
#define PACK_BATCH 32
#define PACK_CACHE 32 /* covers a frame can draw: 14 either side, and the one or two in the middle */
typedef struct {
    uint64_t album, version; /* album 0: the place is free */
} PackEntry;
#define PACK_MAGIC 0x326b636170736c73ull /* with FLOW_PACK_SIDE after it, the index's first entry */
static struct {
    int file, index, n, cap; /* the worker's, but for the file, which the UI's thread reads from */
    PackEntry *at;
} pack_of[2] = {{.file = -1, .index = -1}, {.file = -1, .index = -1}};
/* Two of them: the squares, and with Covers keep their shape (D449) each picture whole, drawn out to a square to be packed.
 * Such a cover's own shape is in the last two bytes of the name its record begins with. One of the two is in use at a
 * time; the other changes places with it on the UI's thread, while no worker runs. */
static volatile int pack_own;
#define pack pack_of[pack_own]
#define PACK_NAME(hash) (pack_own ? (hash) & ~(uint64_t)0xffff : (hash))
static char pack_files[2][600], pack_indexes[2][600];
static volatile bool pack_voids[2];     /* Clear covers: begun afresh */
#define pack_void pack_voids[pack_own]
static volatile unsigned pack_rewrites; /* covers packed again in place: what was read before is let go */
static volatile bool pack_writing;
typedef struct {
    int gen, order, n, cap;
    RawRow *rows;
    int *ids; /* -2: not asked for yet */
} FlowRows;
typedef struct {
    const char *key;
    int row;
} SmallKey;
typedef struct {
    int gen, n, own; /* own: which of the two files */
    FlowRows *from;  /* the worker's own copy of the rows, whose names the keys are */
    SmallKey *keys;  /* by name, a cover for each */
    int *place;      /* its place in the file, -1 for none: set by the worker once it is written */
    int without;     /* albums with none when last looked, */
    unsigned passes; /* and how many times every cover had been gone over then, */
    unsigned others; /* and how many had been made another picture (D468) */
} SmallCovers;
/* What the file had as it was opened, by the album's hash: good from the session's first moments, before the row is read. A
 * place given to another album since is told by its record. */
typedef struct {
    uint64_t album;
    int place;
} PackPlace;
typedef struct {
    int n, own; /* which of the two files */
    PackPlace at[];
} PackMap;
static PackMap *pack_map;
static FlowRows *flow_rows;
static SmallCovers *flow_small;
static int *small_at, small_at_cap; /* by album id: its cover's place + 1 among flow_small's, 0 not looked for, -1 none */
static volatile bool flow_reading;
static volatile int flow_here;
typedef struct {
    FlowRows *rows;
    SmallCovers *small;
} FlowRead;
static void flow_rows_free(FlowRows *f) {
    for (int i = 0; f && i < f->n; i++) {
        free(f->rows[i].name);
        free(f->rows[i].path);
        free(f->rows[i].artist);
    }
    if (f) {
        free(f->rows);
        free(f->ids);
    }
    free(f);
}
static void small_free(SmallCovers *s) {
    if (s) {
        flow_rows_free(s->from);
        free(s->keys);
        free(s->place);
    }
    free(s);
}
static bool keep_flow_row(const char *name, const char *path, const char *artist, void *user) {
    FlowRows *f = user;
    if (f->n == f->cap) {
        int cap = f->cap ? f->cap * 2 : 512;
        RawRow *rows = realloc(f->rows, (size_t)cap * sizeof(RawRow));
        if (!rows)
            return false;
        f->rows = rows;
        f->cap = cap;
    }
    f->rows[f->n++] = (RawRow){copy(name), path && path[0] ? copy(path) : NULL, artist ? copy(artist) : NULL, NULL};
    return true;
}
static int small_key_order(const void *a, const void *b) {
    return strcmp(((const SmallKey *)a)->key, ((const SmallKey *)b)->key);
}
static uint64_t pack_hash(const char *text) {
    uint64_t h = 1469598103934665603ULL;
    for (; *text; text++)
        h = (h ^ (uint8_t)*text) * 1099511628211ULL;
    return h ? h : 1;
}
/* The file a cover is from, as it is now; 0 if it cannot be looked at (a card that is out). */
static uint64_t pack_version(const char *path) {
    struct stat st;
    char text[64];
    if (stat(path, &st))
        return 0;
    snprintf(text, sizeof(text), "%016llx|%lld|%lld", (unsigned long long)pack_hash(path), (long long)st.st_mtime,
             (long long)st.st_size);
    return pack_hash(text);
}
/* The same for the cover made from it, which is another once the picture beside the song is (D468). */
static uint64_t cover_version(const char *song) {
    uint64_t version = pack_version(song);
    cover_note_t note = {0};
    if (version)
        cover_noted(song, &note);
    return version + note.again;
}
/* Both files open and the index in memory: the worker's alone. */
static bool pack_open(void) {
    if (pack.file >= 0 && !pack_void)
        return true;
    if (pack.file < 0) {
        pack.index = open(pack_indexes[pack_own], O_RDWR | O_CREAT | O_CLOEXEC, 0644);
        int file = pack.index < 0 ? -1 : open(pack_files[pack_own], O_RDWR | O_CREAT | O_CLOEXEC, 0644);
        if (file < 0) {
            if (pack.index >= 0)
                close(pack.index);
            pack.index = -1;
            return false;
        }
        __atomic_store_n(&pack.file, file, __ATOMIC_RELEASE);
    }
    pack.n = 0;
    PackEntry head = {0, 0};
    struct stat st, whole;
    if (!pack_void && !fstat(pack.index, &st) && !fstat(pack.file, &whole) &&
        pread(pack.index, &head, sizeof(head), 0) == (ssize_t)sizeof(head) && head.album == PACK_MAGIC &&
        head.version == FLOW_PACK_SIDE) {
        long n = (long)(st.st_size / (off_t)sizeof(PackEntry)) - 1, m = (long)(whole.st_size / PACK_RECORD);
        n = n < m ? n : m;
        PackEntry *at = n > 0 && n < 1000000 ? realloc(pack.at, (size_t)n * sizeof(*at)) : NULL;
        if (at) {
            pack.at = at;
            pack.cap = (int)n;
            if (pread(pack.index, at, (size_t)n * sizeof(*at), sizeof(head)) == (ssize_t)((size_t)n * sizeof(*at)))
                pack.n = (int)n;
        }
        if (n <= 0 || pack.n)
            return true;
    }
    pack_void = false;
    pack_rewrites++;
    head = (PackEntry){PACK_MAGIC, FLOW_PACK_SIDE};
    return !ftruncate(pack.index, 0) && !ftruncate(pack.file, 0) &&
           pwrite(pack.index, &head, sizeof(head), 0) == (ssize_t)sizeof(head);
}
/* The covers written since the last time onto the card, and only then their names into the index. */
static int pack_new[PACK_BATCH], pack_new_count;
static bool pack_settle(void) {
    bool ok = !pack_new_count || !fdatasync(pack.file);
    for (int i = 0; ok && i < pack_new_count; i++)
        ok = pwrite(pack.index, &pack.at[pack_new[i]], sizeof(PackEntry), (off_t)(pack_new[i] + 1) * (off_t)sizeof(PackEntry)) ==
             (ssize_t)sizeof(PackEntry);
    pack_new_count = 0;
    return ok;
}
/* One cover into its place: at the end for -1. Its place, or -1 if the card will not have it. */
static int pack_write(int place, uint64_t album, uint64_t version, uint64_t name, uint8_t *record) {
    const PackEntry none = {0, 0}, entry = {album, version};
    bool fresh = place < 0;
    if (fresh) {
        if (pack.n == pack.cap) {
            int cap = pack.cap ? pack.cap * 2 : 256;
            PackEntry *at = realloc(pack.at, (size_t)cap * sizeof(*at));
            if (!at)
                return -1;
            pack.at = at;
            pack.cap = cap;
        }
        place = pack.n;
    }
    off_t at = (off_t)(place + 1) * (off_t)sizeof(entry);
    memcpy(record, &name, 8);
    if ((!fresh && pwrite(pack.index, &none, sizeof(none), at) != (ssize_t)sizeof(none)) ||
        pwrite(pack.file, record, PACK_RECORD, (off_t)place * PACK_RECORD) != PACK_RECORD)
        return -1;
    pack.at[place] = entry;
    pack_new[pack_new_count++] = place;
    if (fresh)
        pack.n++;
    else
        pack_rewrites++;
    return pack_new_count < PACK_BATCH || pack_settle() ? place : -1;
}
/* A place let go of: its album has no picture any more (D468). */
static void pack_empty(int place) {
    const PackEntry none = {0, 0};
    pack.at[place] = none;
    if (pwrite(pack.index, &none, sizeof(none), (off_t)(place + 1) * (off_t)sizeof(none)) != (ssize_t)sizeof(none))
        fprintf(stderr, "oasis: a packed cover's place could not be let go of\n");
    pack_rewrites++;
}
/* Whether the place holds that album's cover, as its record says itself. */
static bool pack_holds(int place, uint64_t album) {
    uint64_t whose = 0;
    return pread(pack.file, &whose, 8, (off_t)place * PACK_RECORD) == 8 && PACK_NAME(whose) == PACK_NAME(album);
}
static int pack_place_order(const void *a, const void *b) {
    uint64_t x = ((const PackPlace *)a)->album, y = ((const PackPlace *)b)->album;
    return x < y ? -1 : x > y;
}
static PackMap *pack_map_make(void) {
    PackMap *m = malloc(sizeof(*m) + (size_t)pack.n * sizeof(PackPlace));
    if (!m)
        return NULL;
    m->n = 0;
    m->own = pack_own;
    for (int i = 0; i < pack.n; i++)
        if (pack.at[i].album)
            m->at[m->n++] = (PackPlace){pack.at[i].album, i};
    qsort(m->at, (size_t)m->n, sizeof(PackPlace), pack_place_order);
    return m;
}
static int pack_place(const PackMap *m, const char *album) {
    PackPlace key = {pack_hash(album), 0};
    const PackPlace *p = m ? bsearch(&key, m->at, (size_t)m->n, sizeof(key), pack_place_order) : NULL;
    return p ? p->place : -1;
}
static void pack_map_here(void *user) { /* on the UI's thread */
    if (((PackMap *)user)->own != pack_own) { /* the setting has changed since */
        free(user);
        return;
    }
    free(pack_map);
    pack_map = user;
}
static SmallCovers *small_make(const FlowRows *f) {
    SmallCovers *s = calloc(1, sizeof(*s));
    if (!s)
        return NULL;
    s->gen = f->gen;
    s->own = pack_own;
    s->from = calloc(1, sizeof(*s->from));
    s->keys = calloc((size_t)f->n, sizeof(*s->keys));
    s->place = malloc((size_t)f->n * sizeof(int));
    if (!s->from || !s->keys || !s->place || !pack_open()) { /* no room, or no file: the row goes without */
        small_free(s);
        return NULL;
    }
    for (int i = 0; i < f->n; i++)
        if (!keep_flow_row(f->rows[i].name, f->rows[i].path, NULL, s->from))
            break;
    s->n = s->from->n;
    for (int i = 0; i < s->n; i++)
        s->keys[i] = (SmallKey){s->from->rows[i].name, i};
    qsort(s->keys, (size_t)s->n, sizeof(*s->keys), small_key_order);
    PackMap *m = pack_map_make(); /* what the file has already is there at once */
    for (int i = 0; i < s->n; i++)
        s->place[i] = pack_place(m, s->keys[i].key);
    free(m);
    return s;
}
static void flow_read_done(void *user) { /* on the UI's thread */
    FlowRead *r = user;
    flow_rows_free(flow_rows);
    flow_rows = r->rows;
    if (r->small && r->small->own != pack_own) /* the setting has changed since */
        small_free(r->small);
    else if (r->small) {
        small_free(flow_small);
        flow_small = r->small;
        if (small_at)
            memset(small_at, 0, (size_t)small_at_cap * sizeof(int));
    }
    free(r);
}
/* A row or a list that moves has the processor, the library and the card to itself: read beside a slide, the row and its
 * pictures took it from 42 to 27 frames a second on the RS2 II, for no grey card fewer. */
static bool flow_moves(void) {
    uint32_t now = (uint32_t)(perf_now() / 1000);
    return now - lib_list_moved_ms < 1000 || now - lib_flow_moved_ms < 300;
}
static bool flow_small_waits(void) {
    if (library_scan_running() || flow_moves())
        return true;
    bool busy = false; /* one at rest has its sharp covers first */
    pthread_mutex_lock(&cover_lock);
    for (int i = 0; i < COVERS && !busy; i++)
        busy = covers[i].used && covers[i].queued && covers[i].refs;
    pthread_mutex_unlock(&cover_lock);
    return busy;
}
/* The covers not there yet, or from a file that has changed: from where the row is now to its end, and then from its
 * start. In the row's order, so that those beside each other in the row are beside each other in the file: on the RS2 II
 * a cover read on its own takes 1.3 ms, and one of ten that lie together 0.6. */
static void small_fill(SmallCovers *s) {
    uint64_t t0 = perf_now();
    int made = 0, none = 0, left = s->n, spare = 0;
    s->passes = art_passes;
    s->others = art_others;
    uint8_t *used = calloc((size_t)pack.n + 1, 1);
    uint8_t *record = malloc(PACK_RECORD);
    uint16_t *whole = malloc(FLOW_PACK_SIDE * FLOW_PACK_SIDE * 2);
    int *key = malloc((size_t)s->n * sizeof(int)), had = pack.n; /* a row's place among the keys */
    int from = flow_here;
    from = from < 0 || from >= s->n ? 0 : from;
    if (!used || !record || !key || !whole)
        left = 0;
    for (int i = 0; left && i < s->n; i++) {
        key[s->keys[i].row] = i;
        if (s->place[i] >= 0)
            used[s->place[i]] = 1;
    }
    bool full = false;
    for (; left && !art_closing && !full && !pack_void && lib_flow_own == pack_own; left--) {
        while (flow_small_waits() && !art_closing)
            usleep(20000);
        int i = (from + s->n - left) % s->n;
        const char *path = s->from->rows[i].path;
        int *place = &s->place[key[i]];
        uint64_t version = path ? cover_version(path) : 0, album = pack_hash(s->from->rows[i].name);
        if (*place >= 0 && (!version || (pack.at[*place].version == version && pack_holds(*place, album))))
            continue;
        cover_image_t image;
        if (!version || !cover_from_cache(path, pack_own ? -FLOW_PACK_SIDE : FLOW_PACK_SIDE, &image)) {
            if (*place >= 0 && version && !cover_thumb_has(path, made_from(FLOW_PACK_SIDE))) { /* it has none now (D468) */
                pack_empty(*place);
                __atomic_store_n(place, -1, __ATOMIC_RELEASE);
            }
            none++;
            continue;
        }
        pack_writing = true;
        int w = (int)image.dsc.header.w, h = (int)image.dsc.header.h;
        int stride = image.dsc.header.stride ? (int)image.dsc.header.stride / 2 : w;
        const uint16_t *pixels = (const uint16_t *)image.dsc.data;
        if (w != FLOW_PACK_SIDE || h != FLOW_PACK_SIDE) {
            flow_stretch(pixels, w, h, stride, whole);
            pixels = whole;
            stride = FLOW_PACK_SIDE;
        }
        flow_pack(pixels, stride, record + 8);
        cover_free(&image);
        int to = *place;
        if (to < 0) { /* a place whose album is gone, or a new one */
            while (spare < had && used[spare])
                spare++;
            to = spare < had ? spare++ : -1;
        }
        to = pack_write(to, album, version, pack_own ? PACK_NAME(album) | (uint64_t)(w & 255) << 8 | (uint64_t)(h & 255) : album, record);
        pack_writing = false;
        full = to < 0;
        if (!full) {
            __atomic_store_n(place, to, __ATOMIC_RELEASE);
            made++;
        }
    }
    pack_writing = true;
    if (!pack_void)
        full |= !pack_settle();
    pack_new_count = 0;
    pack_writing = false;
    s->without = none;
    printf("OASIS_FLOW_SMALL albums=%d made=%d without=%d places=%d ms=%u%s\n", s->n, made, none, pack.n,
           (unsigned)((perf_now() - t0) / 1000), art_closing ? " (stopped)" : full ? " (the card will have no more)" : "");
    free(used);
    free(whole);
    free(record);
    free(key);
}
static void *small_again(void *arg) {
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    small_fill(arg);
    flow_reading = false;
    return NULL;
}
static void *flow_reader(void *arg) {
    FlowRows *f = arg;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10); /* behind the interface, ahead of the covers */
    bool small = f->cap < 0; /* as flow_ready() says it: the pictures too */
    f->cap = 0;
    if (pack.file < 0 && pack_open()) { /* the first time: what the file has, before the row is read */
        PackMap *m = pack_map_make();
        if (m && !gui_post(pack_map_here, m))
            free(m);
    }
    uint64_t t0 = perf_now();
    library_index_t *ix = open_index(LIST_ALBUMS, -1);
    for (int offset = 0, got; ix && !art_closing; offset += got) {
        while (flow_moves() && !art_closing)
            usleep(20000);
        if ((got = library_index_window(ix, offset, 20, keep_flow_row, f)) < 20)
            break;
        usleep(1000); /* the interface's turn at the library */
    }
    if (ix)
        library_index_close(ix);
    f->ids = f->n ? malloc((size_t)f->n * sizeof(int)) : NULL;
    for (int i = 0; f->ids && i < f->n; i++)
        f->ids[i] = -2;
    SmallCovers *s = small && f->ids && !art_closing ? small_make(f) : NULL;
    FlowRead *r = malloc(sizeof(*r));
    int n = f->n;
    unsigned rows_ms = (unsigned)((perf_now() - t0) / 1000);
    if (r)
        *r = (FlowRead){f, s};
    if (!r || art_closing || !f->ids || !gui_post(flow_read_done, r)) {
        flow_rows_free(f);
        small_free(s);
        free(r);
        flow_reading = false;
        return NULL;
    }
    printf("OASIS_FLOW_ROW albums=%d ms=%u\n", n, rows_ms);
    if (s)
        small_fill(s);
    flow_reading = false;
    return NULL;
}
static bool flow_ready(int here) {
    flow_here = here;
    if (flow_reading)
        return true;
    static int tried = -1; /* with no file for the covers, the rows alone, and not asked for again */
    if (lib_flow_own != pack_own) { /* the other file, and what it has already at once (D449) */
        small_free(flow_small);
        flow_small = NULL;
        free(pack_map);
        pack_own = lib_flow_own;
        pack_map = pack.file >= 0 && !pack_void ? pack_map_make() : NULL;
        if (small_at)
            memset(small_at, 0, (size_t)small_at_cap * sizeof(int));
        pack_rewrites++; /* what was read of the other is let go */
        tried = -1;
    }
    if (flow_small && flow_small->gen == lib_gen && !art_closing &&
        ((flow_small->without && flow_small->passes != art_passes) || flow_small->others != art_others)) {
        pthread_t again; /* covers have been made since: for those that had none (D418), or another (D468) */
        flow_reading = true;
        if (!pthread_create(&again, NULL, small_again, flow_small)) {
            pthread_detach(again);
            return true;
        }
        flow_reading = false;
    }
    bool rows = !flow_rows || flow_rows->gen != lib_gen || flow_rows->order != albums_order;
    bool small = !flow_small || flow_small->gen != lib_gen;
    if (!rows && (!small || !flow_rows->n))
        return true;
    if (!rows && tried == lib_gen)
        return true;
    if (art_closing || library_scan_running())
        return false;
    FlowRows *f = calloc(1, sizeof(*f));
    if (!f)
        return false;
    f->gen = lib_gen;
    f->order = albums_order;
    f->cap = small ? -1 : 0;
    tried = lib_gen;
    pthread_t t;
    flow_reading = true;
    if (pthread_create(&t, NULL, flow_reader, f)) {
        flow_reading = false;
        free(f);
        return false;
    }
    pthread_detach(t);
    return true;
}
static int flow_album(int position, int count) {
    FlowRows *f = flow_rows;
    if (!f || f->gen != lib_gen || f->order != albums_order || f->n != count || position < 0 || position >= count)
        return -1;
    if (f->ids[position] == -2) /* filed as a window of the list would be */
        f->ids[position] = album_id(f->rows[position].name, f->rows[position].path, f->rows[position].artist);
    return f->ids[position];
}
/* Where an album's packed cover is in the file, -1 for none; on the UI's thread. */
static int packed_place(int album, uint64_t *whose) {
    if (lib_flow_own != pack_own) /* the other file's, until flow_ready() has changed over */
        return -1;
    SmallCovers *s = flow_small; /* one from before a scan serves until the new one is here */
    Row *r = s || pack_map ? row(&albums_table, album) : NULL;
    if (!r || pack.file < 0)
        return -1;
    if (album >= small_at_cap) {
        int cap = album + 256, *grown = realloc(small_at, (size_t)cap * sizeof(int));
        if (!grown)
            return -1;
        memset(grown + small_at_cap, 0, (size_t)(cap - small_at_cap) * sizeof(int));
        small_at = grown;
        small_at_cap = cap;
    }
    if (s && !small_at[album]) {
        SmallKey key = {r->key, 0};
        SmallKey *k = bsearch(&key, s->keys, (size_t)s->n, sizeof(*s->keys), small_key_order);
        small_at[album] = k ? (int)(k - s->keys) + 1 : -1;
    }
    int at = small_at[album] - 1;
    *whose = pack_hash(r->key);
    return at < 0 ? pack_place(pack_map, r->key) : __atomic_load_n(&s->place[at], __ATOMIC_ACQUIRE);
}
static struct {
    int place;
    unsigned drawn;
    uint8_t *record;
} packs_kept[PACK_CACHE];
/* The covers the next frame will want, asked of the card while this one is drawn, and not waited for: the reads then find
 * them in memory (0.14 ms against 1.3 on the RS2 II). Those that lie together, as a row packed in its own order does, are
 * asked for as one. */
static void packed_coming(const int *albums, int n) {
    int places[PACK_CACHE], count = 0;
    for (int i = 0; i < n && count < PACK_CACHE; i++) {
        uint64_t whose;
        int place = packed_place(albums[i], &whose), at = count;
        for (int k = 0; place >= 0 && k < PACK_CACHE; k++)
            if (packs_kept[k].drawn && packs_kept[k].place == place)
                place = -1;
        if (place < 0)
            continue;
        for (; at > 0 && places[at - 1] > place; at--)
            places[at] = places[at - 1];
        places[at] = place;
        count++;
    }
    for (int i = 0, end; i < count; i = end) {
        for (end = i + 1; end < count && places[end] - places[end - 1] <= 1; end++)
            ;
        posix_fadvise(pack.file, (off_t)places[i] * PACK_RECORD, (off_t)(places[end - 1] - places[i] + 1) * PACK_RECORD,
                      POSIX_FADV_WILLNEED);
    }
}
static void pack_shape(const uint8_t *record, int *w, int *h) {
    uint64_t name;
    memcpy(&name, record, 8);
    if (w && h) {
        *w = pack_own ? (int)(name >> 8 & 255) : FLOW_PACK_SIDE;
        *h = pack_own ? (int)(name & 255) : FLOW_PACK_SIDE;
    }
}
/* Read as it is drawn: a frame's covers are kept for the frames after it, the ones longest not drawn let go first. */
static const uint8_t *cover_packed(int album, int *w, int *h) {
    static unsigned now, rewrites;
    uint64_t own = 0, whose = 0;
    int place = packed_place(album, &own);
    if (place < 0)
        return NULL;
    if (rewrites != pack_rewrites) {
        rewrites = pack_rewrites;
        for (int i = 0; i < PACK_CACHE; i++)
            packs_kept[i].drawn = 0;
    }
    now++;
    int use = 0;
    for (int i = 0; i < PACK_CACHE; i++) {
        if (packs_kept[i].drawn && packs_kept[i].place == place) {
            packs_kept[i].drawn = now;
            pack_shape(packs_kept[i].record, w, h);
            return packs_kept[i].record + 8;
        }
        if (packs_kept[i].drawn < packs_kept[use].drawn)
            use = i;
    }
    if (!packs_kept[use].record && !(packs_kept[use].record = malloc(PACK_RECORD)))
        return NULL;
    uint64_t t0 = perf_now();
    bool ok = pread(pack.file, packs_kept[use].record, PACK_RECORD, (off_t)place * PACK_RECORD) == PACK_RECORD;
    memcpy(&whose, packs_kept[use].record, 8);
    perf.packs++;
    perf.pack_us += perf_now() - t0;
    packs_kept[use].drawn = ok && PACK_NAME(whose) == PACK_NAME(own) ? now : 0;
    packs_kept[use].place = place;
    pack_shape(packs_kept[use].record, w, h);
    return packs_kept[use].drawn ? packs_kept[use].record + 8 : NULL;
}
/* What has the card being written, which standby waits for as Sonix's does
 * (power.c, player_is_busy): the card loses power in a suspend, and a scan or
 * a cover being made has its files and the database open on it (D63). */
static int track_seconds(int track) {
    Row *r = row(&tracks_table, track);
    return r && r->key ? lengths_of(r->key) : 0;
}
const char *lib_sonix_busy(void) {
    if (library_scan_running() || audiobookdb_scan_running())
        return "the library is being scanned";
    if (podcast_running)
        return "the Podcast folder is being read";
    if (lengths_busy()) /* one file's header, or the store (D429) */
        return "a track's length is being read";
    return art_working || pack_writing ? "covers are being made" : rg_busy() ? "replay gain is being measured" : NULL;
}
/* Clearing (D60): Oasis's copy of the library emptied for a scan to fill
 * again; with covers, the thumbnail cache on the card too, and the note of the
 * covers made ahead, so they are made again for what the scan finds. */
static char thumbs_file[600];
static bool clear_library(bool covers, bool playlists) {
    if (scan_run.running || library_scan_running() || !library_clear())
        return false;
    if (playlists) { /* with their files, when those are kept in step (D154), and their covers (D267) */
        m3u_ask(m3u_on ? M3U_CLEAR : M3U_CLEAR_DB, NULL);
        art_for[0] = 0;
        playlist_art_clear();
    }
    if (covers) {
        pthread_mutex_lock(&decode_lock); /* no cover being made meanwhile */
        unlink(thumbs_file);
        for (int i = 0; i < 2; i++) { /* Sleeves' packed ones with it (D418): the worker begins both files afresh */
            pack_voids[i] = true;
            if (pack_of[i].file < 0) {
                unlink(pack_indexes[i]);
                unlink(pack_files[i]);
            }
        }
        cover_cache_reopen_if_replaced();
        pthread_mutex_unlock(&decode_lock);
        art_owed();
        art_done = art_total = 0;
        if (art_wanted) /* a pass under way stops: it was making the old library's */
            art_ask();
    }
    if (!second_card_forget(library_file)) /* a card that is out is read again when it is in (D411) */
        puts("OASIS_SECOND_CARD the entries of cards that are out were not cleared");
    printf("OASIS_CLEAR covers=%d playlists=%d\n", covers, playlists);
    tracks_now = 0;
    library_reset();
    return true;
}

/* ---- Playlists and their .m3u files, both ways (D154). One worker does the jobs in order, so the screen
 * never waits on the card. Its own reading in and deleting go straight to Sonix rather than through the
 * hooks above, which would only ask the worker again. ---- */
#define M3U_JOBS 64
static struct {
    int op;
    char a[512];
} m3u_jobs[M3U_JOBS];
static int m3u_head, m3u_tail;
static pthread_mutex_t m3u_job_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t m3u_job_cond = PTHREAD_COND_INITIALIZER;
/* The files ticked on the Import page (D356), one path a line, waiting for the worker; a job's string has room
 * for one path, not sixty. Taken whole by the first M3U_IMPORT_MANY to reach it, under the job lock. */
static char *m3u_import_list;
static int m3u_import_skipped; /* and how many the page left out, with them (D368) */
static bool m3u_worker_started, m3u_set_once;
static unsigned m3u_held; /* looks asked for while the log was put back, done after it (D162) */
static M3uSync m3u;
static char m3u_record[600];
typedef struct {
    char (*out)[M3U_NAME];
    int n, max;
} M3uNames;
static bool m3u_name_kept(const char *name, void *user) {
    M3uNames *c = user;
    if (m3u_importing(name)) /* the copy an import was writing: no file of its own (D370) */
        return true;
    if (c->n >= c->max)
        return false;
    snprintf(c->out[c->n++], M3U_NAME, "%s", name);
    return true;
}
static int m3u_names(char (*out)[M3U_NAME], int max, void *user) {
    (void)user;
    M3uNames c = {out, 0, max};
    playlists_for_each(m3u_name_kept, &c);
    return c.n;
}
static bool m3u_write(const char *name, void *user) {
    (void)user;
    return playlists_backup(name, NULL, 0);
}
/* A list file that opens and names no track: an empty playlist's, which Sonix's import makes nothing of. */
static bool m3u_file_empty(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f)
        return false; /* not read: never taken for empty, which would empty a playlist */
    char line[1024];
    bool empty = true;
    while (empty && fgets(line, sizeof(line), f)) {
        char *p = line + strspn(line, " \t\r\n\xef\xbb\xbf");
        empty = !*p || *p == '#';
    }
    bool ok = !ferror(f);
    fclose(f);
    return ok && empty;
}
static bool m3u_read_in(const char *path, char *name, size_t size, int *found, int *total) {
    playlists_import_result_t got;
    memset(&got, 0, sizeof(got));
    bool ok = playlists_import(path, true, &got);
    if (ok && m3u_importing(got.name)) { /* written, but not put in the old one's place (D370) */
        char base[M3U_NAME];
        ok = m3u_left_base(got.name, base, sizeof(base)) && library_playlist_rename(got.name, base);
        if (ok)
            snprintf(got.name, sizeof(got.name), "%s", base);
        else /* the old one is still there, and stays */
            library_playlist_drop(got.name);
        printf("OASIS_M3U the copy of %s %s\n", path, ok ? "took its place at the second try" : "could not take its place");
    } else if (!ok && m3u_file_empty(path)) { /* an empty playlist, kept or put back empty, not tried again at every look */
        char stem[M3U_NAME];
        const char *slash = strrchr(path, '/');
        snprintf(stem, sizeof(stem), "%s", slash ? slash + 1 : path);
        char *dot = strrchr(stem, '.');
        if (dot)
            *dot = 0;
        ok = stem[0] && (!playlists_exists(stem) || playlists_delete(stem)) && playlists_create(stem);
        if (ok)
            snprintf(got.name, sizeof(got.name), "%s", stem);
    }
    if (ok && name)
        snprintf(name, size, "%s", got.name);
    *found = got.found;
    *total = got.total;
    printf("OASIS_M3U read in %s: %s, %d of %d found\n", path, ok ? got.name : "not read", got.found, got.total);
    return ok;
}
static bool m3u_import(const char *path, char *name, size_t size, void *user) {
    (void)user;
    int found, total;
    return m3u_read_in(path, name, size, &found, &total);
}
static bool m3u_remove(const char *name, void *user) {
    (void)user;
    bool ok = playlists_delete(name);
    if (ok)
        log_line("delete", name, NULL, NULL); /* so a library copied again does not bring it back */
    return ok;
}
/* What the worker changed, shown: the names read again, the lists of each playlist forgotten. */
static void m3u_after(void *user) {
    (void)user;
    for (int i = 0; i < playlist_name_count; i++)
        forget_playlist_lists(playlist_id(playlist_name_list[i]));
    refresh_playlists();
    /* One gone with its file: its place and dates go too, as when it is deleted here, so one made later
     * by that name starts afresh. */
    for (int i = 0; i < info_count;) {
        bool there = false;
        for (int j = 0; j < playlist_name_count && !there; j++)
            there = !strcmp(playlist_name_list[j], infos[i].name);
        if (there) {
            i++;
            continue;
        }
        free(infos[i].name);
        infos[i] = infos[--info_count];
        infos_changed = true;
    }
    infos_save();
    forget_list(LIST_PLAYLISTS);
    lib_library_changed = true;
}
/* What an import of several came to, handed to the screen, which says it in its own language (D368). */
static void m3u_imported(void *user) {
    LibImported *got = user;
    if (lib_imported.due) { /* one before it not said yet: both as one */
        got->imported += lib_imported.imported;
        got->skipped += lib_imported.skipped;
        got->failed += lib_imported.failed;
    }
    lib_imported = *got;
    free(got);
}
static void *m3u_worker(void *arg) {
    (void)arg;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    for (;;) {
        pthread_mutex_lock(&m3u_job_lock);
        while (m3u_head == m3u_tail)
            pthread_cond_wait(&m3u_job_cond, &m3u_job_lock);
        int op = m3u_jobs[m3u_head].op;
        char a[512];
        snprintf(a, sizeof(a), "%s", m3u_jobs[m3u_head].a);
        m3u_head = (m3u_head + 1) % M3U_JOBS;
        pthread_mutex_unlock(&m3u_job_lock);
        bool changed = false;
        if (op == M3U_CHANGED)
            m3u_changed(&m3u, a);
        else if (op == M3U_RENAMED)
            m3u_renamed(&m3u, a);
        else if (op == M3U_DELETED)
            m3u_deleted(&m3u, a);
        else if (op == M3U_LOOK) {
            M3uLook l = m3u_look(&m3u);
            printf("OASIS_M3U looked: written=%d read_in=%d removed=%d\n", l.written, l.imported, l.removed);
            changed = l.imported || l.removed;
            if (changed)
                list_news(LIST_NEWS_LOOKED, l.imported, l.removed, "");
        } else if (op == M3U_WRITE_ALL)
            m3u_write_all(&m3u);
        else if (op == M3U_EXPORT)
            list_news(LIST_NEWS_SAVED, m3u_write_all(&m3u), 0, "");
        else if (op == M3U_IMPORT) {
            char name[M3U_NAME];
            int found = 0, total = 0;
            if (m3u_read_in(a, name, sizeof(name), &found, &total)) {
                list_news(LIST_NEWS_FOUND, found, total, name);
                if (m3u_on)
                    m3u_changed(&m3u, name);
                changed = true;
            } else
                list_news(LIST_NEWS_UNREAD, 0, 0, "");
        } else if (op == M3U_IMPORT_MANY) {
            /* The ticked files (D356), each replacing the playlist of its name, as one alone does; told once. Of two
             * that give one playlist only the one changed last is read (D368): the other undid it, or was undone. */
            pthread_mutex_lock(&m3u_job_lock);
            char *list = m3u_import_list;
            LibImported got = {true, 0, m3u_import_skipped, 0};
            m3u_import_list = NULL;
            m3u_import_skipped = 0;
            pthread_mutex_unlock(&m3u_job_lock);
            int count = list ? 1 : 0;
            for (const char *c = list; c && (c = strchr(c, '\n')); c++)
                count++;
            const char **paths = count ? calloc((size_t)count, sizeof(*paths)) : NULL;
            bool *wanted = count ? calloc((size_t)count, sizeof(*wanted)) : NULL;
            if (paths && wanted) {
                char *at = list;
                for (int i = 0; i < count; i++) {
                    paths[i] = at;
                    at += strcspn(at, "\n");
                    if (*at)
                        *at++ = 0;
                }
                got.skipped += count - m3u_newest(paths, count, wanted);
                for (int i = 0; i < count; i++) {
                    char name[M3U_NAME];
                    int found = 0, total = 0;
                    if (!wanted[i])
                        printf("OASIS_M3U %s: not read, another of its name is newer\n", paths[i]);
                    else if (m3u_read_in(paths[i], name, sizeof(name), &found, &total)) {
                        got.imported++;
                        if (m3u_on)
                            m3u_changed(&m3u, name);
                    } else
                        got.failed++;
                }
            } else
                got.failed = count;
            if (list) {
                changed = got.imported > 0;
                printf("OASIS_M3U import: imported=%d skipped=%d failed=%d\n", got.imported, got.skipped, got.failed);
                LibImported *told = malloc(sizeof(*told));
                if (told) {
                    *told = got;
                    if (!gui_post(m3u_imported, told))
                        free(told);
                }
            }
            free(paths);
            free(wanted);
            free(list);
        } else if (op == M3U_CLEAR) {
            printf("OASIS_M3U cleared: %d playlists and their files\n", m3u_clear(&m3u));
            changed = true;
        } else if (op == M3U_CLEAR_DB) {
            static char names[500][M3U_NAME];
            int n = m3u_names(names, 500, NULL), gone = 0;
            for (int i = 0; i < n; i++)
                gone += m3u_remove(names[i], NULL);
            printf("OASIS_M3U cleared: %d playlists, their files left\n", gone);
            changed = true;
        }
        if (changed)
            gui_post(m3u_after, NULL);
    }
    return NULL;
}
static void m3u_ask(int op, const char *a) {
    if (!m3u.folder)
        return; /* no library: nothing to keep in step */
    pthread_mutex_lock(&m3u_job_lock);
    /* While the log is put back on a library copied in (D162), a playlist it deletes later is there for a
     * moment: a look then wrote a file for it, and the next read it back after it was gone. One look after. */
    if (m3u_replaying && (op == M3U_LOOK || op == M3U_WRITE_ALL)) {
        m3u_held |= 1u << op;
        pthread_mutex_unlock(&m3u_job_lock);
        return;
    }
    if (!m3u_worker_started) {
        pthread_t t;
        m3u_worker_started = !pthread_create(&t, NULL, m3u_worker, NULL);
        if (m3u_worker_started)
            pthread_detach(t);
    }
    /* A playlist changed again before its file was written: the one write still to come covers it. */
    for (int i = m3u_head; op == M3U_CHANGED && i != m3u_tail; i = (i + 1) % M3U_JOBS)
        if (m3u_jobs[i].op == op && !strcmp(m3u_jobs[i].a, a ? a : "")) {
            pthread_mutex_unlock(&m3u_job_lock);
            return;
        }
    int next = (m3u_tail + 1) % M3U_JOBS;
    if (next != m3u_head) {
        m3u_jobs[m3u_tail].op = op;
        snprintf(m3u_jobs[m3u_tail].a, sizeof(m3u_jobs[0].a), "%s", a ? a : "");
        m3u_tail = next;
        pthread_cond_signal(&m3u_job_cond);
    } else
        puts("OASIS_M3U too many at once: one let go, for the next look to put right");
    pthread_mutex_unlock(&m3u_job_lock);
}
/* The log put back (D162): what was held is done now, on the library as the log left it. */
static void m3u_replayed(void) {
    pthread_mutex_lock(&m3u_job_lock);
    unsigned held = m3u_held;
    m3u_held = 0;
    m3u_replaying = false;
    pthread_mutex_unlock(&m3u_job_lock);
    if (held)
        printf("OASIS_M3U held while the playlist log was put back:%s%s\n", held & (1u << M3U_WRITE_ALL) ? " write-all" : "",
               held & (1u << M3U_LOOK) ? " look" : "");
    if (held & (1u << M3U_WRITE_ALL))
        m3u_ask(M3U_WRITE_ALL, NULL);
    if (held & (1u << M3U_LOOK))
        m3u_ask(M3U_LOOK, NULL);
}
/* Copies an import was writing when the player stopped (D370), cleared before anything lists the playlists. One whose
 * old playlist had already gone has every track and takes its place, so nothing is lost. */
static bool playlist_has_rows(const char *name) {
    library_playlist_row_t *row = malloc(sizeof(*row)); /* two kilobytes: not on the stack */
    bool any = !row || library_playlist_page(name, 0, 1, row) > 0; /* not known: taken for yes, which clears less */
    free(row);
    return any;
}
static void playlists_left(void) {
    char **names = NULL;
    int n = library_playlist_names(&names);
    for (int i = 0; i < n; i++) {
        char base[M3U_NAME];
        if (!m3u_left_base(names[i], base, sizeof(base)))
            continue;
        M3uLeft left = m3u_left(names[i], library_playlist_exists(base), playlist_has_rows(names[i]));
        if (left == M3U_LEFT_NONE)
            continue;
        bool ok = left == M3U_LEFT_TAKE_PLACE ? library_playlist_rename(names[i], base) : library_playlist_drop(names[i]);
        if (ok && !m3u_importing(names[i])) /* its empty file too, or the next look reads it back */
            m3u_deleted(&m3u, names[i]);
        printf("OASIS_M3U left by an import: %s %s%s\n", names[i], left == M3U_LEFT_TAKE_PLACE ? "takes its place" : "cleared",
               ok ? "" : ", not done");
    }
    library_playlist_names_free(names, n);
}
static void m3u_setup(const char *data_dir) {
    static char source[600], source_record[600];
    snprintf(m3u_record, sizeof(m3u_record), "%s/playlist-files.txt", data_dir);
    /* The stock player's playlist_data beside the Playlist folder, read from only (D351). */
    snprintf(source, sizeof(source), "%s", playlists_dir());
    char *slash = strrchr(source, '/');
    if (slash && (size_t)(slash + 1 - source) + sizeof("playlist_data") <= sizeof(source))
        snprintf(slash + 1, sizeof(source) - (size_t)(slash + 1 - source), "playlist_data");
    else
        source[0] = 0;
    snprintf(source_record, sizeof(source_record), "%s/playlist-data-files.txt", data_dir);
    m3u = (M3uSync){playlists_dir(), m3u_record, m3u_names, m3u_write, m3u_import, m3u_remove, NULL,
                    source[0] ? source : NULL, source[0] ? source_record : NULL};
}
/* Turned on: what Oasis has first, then what the card has; the first time, at the start, the card's only. */
static void playlist_files_set(bool on) {
    bool was = m3u_on;
    m3u_on = on;
    if (on && !was) {
        if (m3u_set_once)
            m3u_ask(M3U_WRITE_ALL, NULL);
        m3u_ask(M3U_LOOK, NULL);
    }
    m3u_set_once = true;
}
static int playlist_importable(LibImportable *out, int max) {
    playlists_candidate_t *c = calloc((size_t)max, sizeof(*c));
    int n = c ? playlists_importable(c, max) : 0;
    for (int i = 0; i < n; i++) {
        snprintf(out[i].name, sizeof(out[i].name), "%.95s", c[i].name);
        snprintf(out[i].path, sizeof(out[i].path), "%.399s", c[i].path);
        out[i].where = c[i].playlist_location == PLAYLIST_LOCATION_SD_ROOT    ? LIB_M3U_CARD
                       : c[i].playlist_location == PLAYLIST_LOCATION_PLAYLIST ? LIB_M3U_PLAYLIST_FOLDER
                                                                              : LIB_M3U_STOCK;
        out[i].exists = c[i].exists;
    }
    free(c);
    return n;
}
static bool playlist_import(const char *path) {
    m3u_ask(M3U_IMPORT, path);
    return m3u.folder != NULL;
}
static bool playlist_import_many(const char *const *paths, int n, int skipped) {
    if (!m3u.folder || n <= 0)
        return false;
    size_t size = 1;
    for (int i = 0; i < n; i++)
        size += strlen(paths[i]) + 1;
    pthread_mutex_lock(&m3u_job_lock);
    size_t had = m3u_import_list ? strlen(m3u_import_list) : 0; /* asked again before the worker took the last */
    char *list = realloc(m3u_import_list, had + size + 1);
    if (list) {
        char *at = list + had;
        if (had)
            *at++ = '\n';
        for (int i = 0; i < n; i++)
            at += sprintf(at, i ? "\n%s" : "%s", paths[i]);
        m3u_import_list = list;
        m3u_import_skipped += skipped;
    }
    pthread_mutex_unlock(&m3u_job_lock);
    if (!list)
        return false;
    m3u_ask(M3U_IMPORT_MANY, NULL);
    return true;
}
static void playlists_export(void) { m3u_ask(M3U_EXPORT, NULL); }

/* ---- Playback: Sonix's queue and decoder thread. ---- */

static device_state_t state;
static uint32_t state_at;
static char state_file[512];
static bool state_mqa; /* D423: state_file's own tags say MQA */
static audio_status_t state_status;
static int now = -1;
/* ---- Audiobooks (D67): Sonix's audiobook index and player on Oasis's own
 * copy, <data>/audiobooks.db, of the card's Audiobooks folder; positions,
 * finished books and all are kept there, apart from SonixOS's. A book is a
 * row of books_table keyed by its path (a file, or a folder book's folder);
 * its cover is an album row of its own whose track is the book's first file.
 * Its lists are read whole: a shelf is a few hundred books at most. ---- */

static int book_speed = 1000, book_rewind = 5;
static int book_id(const char *path, const char *name) {
    bool fresh;
    int id = intern(&books_table, path, &fresh);
    Row *r = &books_table.rows[id];
    if (fresh) {
        r->artist = -2; /* the author: looked up when first asked */
        r->album = -1;
        char title[256] = "";
        if (!name || !name[0])
            audiobookdb_book_info(path, title, sizeof(title), NULL, 0, NULL);
        r->title = copy(name && name[0] ? name : title[0] ? title : "Audiobook");
    }
    return id;
}
static const char *book_author(int b) {
    Row *r = row(&books_table, b);
    if (!r)
        return "";
    if (r->artist == -2) {
        char title[256], author[256] = "";
        audiobookdb_book_info(r->key, title, sizeof(title), author, sizeof(author), NULL);
        r->artist = artist_id(author);
    }
    return r->artist >= 0 ? artists_table.rows[r->artist].title : "";
}
static bool keep_first(const char *path, const char *title, void *user) {
    (void)title;
    snprintf(user, 512, "%s", path);
    return false; /* the first is all that is wanted */
}
/* The file a book's cover is read from: its own, or its first part's. */
static void book_first_file(const char *book, char *out) {
    out[0] = 0;
    if (audiobookdb_is_folder_book(book))
        audiobookdb_parts_for_each(book, keep_first, out);
    else
        snprintf(out, 512, "%s", book);
}
static int book_cover(int b) {
    Row *r = row(&books_table, b);
    if (!r)
        return -1;
    if (r->album < 0) {
        char key[600], first[512];
        snprintf(key, sizeof(key), "\x01" "book:%s", r->key);
        bool fresh;
        r->album = intern(&albums_table, key, &fresh);
        Row *a = &albums_table.rows[r->album];
        if (fresh) {
            book_first_file(r->key, first);
            a->title = copy(r->title);
            a->path = first[0] ? copy(first) : NULL;
            a->artist = -1;
            a->gen = lib_gen;
        }
    }
    return r->album;
}
/* The lists, read whole and read again when the index has moved or a book
 * was played, finished or started over. */
#define BOOK_LISTS 6
typedef struct {
    bool open;
    ListKind kind;
    int owner, count;
    int *ids;
    unsigned revision, books_serial;
} BookList;
static BookList book_lists[BOOK_LISTS];
static char book_names_cache[2][256][BOOK_NAME];
static bool book_name_row(const char *name, int books, void *user) {
    int kind = (int)(intptr_t)user;
    (void)books;
    if (!name[0] || book_names_count[kind] >= 256) /* the books with no author are in All */
        return book_names_count[kind] < 256;
    snprintf(book_names_cache[kind][book_names_count[kind]++], BOOK_NAME, "%s", name);
    return true;
}
static int book_names(int kind, char (*names)[BOOK_NAME], int *books, int max);
typedef struct {
    int *ids, count, cap;
    bool series;
} BookFill;
static bool book_row(const char *name, const char *path, void *user) {
    BookFill *f = user;
    if (f->count == f->cap) {
        int cap = f->cap ? f->cap * 2 : 64;
        int *ids = realloc(f->ids, (size_t)cap * sizeof(int));
        if (!ids)
            return false;
        f->ids = ids;
        f->cap = cap;
    }
    if (f->series) { /* "3. The Title" on a series list: the title alone */
        const char *dot = name;
        while (*dot >= '0' && *dot <= '9')
            dot++;
        if (dot > name && dot[0] == '.' && dot[1] == ' ')
            name = dot + 2;
    }
    f->ids[f->count++] = book_id(path, name);
    return true;
}
static BookList *book_list_get(ListKind kind, int owner) {
    if (!books_open)
        return NULL;
    unsigned revision = audiobookdb_revision();
    BookList *slot = &book_lists[0];
    for (int i = 0; i < BOOK_LISTS; i++) {
        BookList *l = &book_lists[i];
        if (l->open && l->kind == kind && l->owner == owner) {
            if (l->revision == revision && l->books_serial == books_serial)
                return l;
            slot = l;
            break;
        }
        if (!l->open)
            slot = l;
    }
    free(slot->ids);
    *slot = (BookList){.open = true, .kind = kind, .owner = owner, .revision = revision, .books_serial = books_serial};
    audiobook_list_t which = AUDIOBOOK_LIST_ALL;
    audiobook_order_t order = AUDIOBOOK_ORDER_NAME;
    bool desc = false;
    const char *value = NULL;
    if (kind == LIST_BOOKS) {
        which = owner == BOOKS_STARTED ? AUDIOBOOK_LIST_CONTINUE : owner == BOOKS_FINISHED ? AUDIOBOOK_LIST_FINISHED
                                                                                            : AUDIOBOOK_LIST_ALL;
        order = owner == BOOKS_STARTED ? AUDIOBOOK_ORDER_PLAYED : owner == BOOKS_FINISHED ? AUDIOBOOK_ORDER_ADDED
                                                                                           : AUDIOBOOK_ORDER_NAME;
        desc = owner != BOOKS_ALL; /* the last heard, or finished, first */
    } else {
        int names_kind = kind == LIST_AUTHOR_BOOKS ? BOOK_AUTHORS : BOOK_SERIES;
        if (book_names_count[names_kind] < 0)
            book_names(names_kind, NULL, NULL, 0);
        if (owner < 0 || owner >= book_names_count[names_kind])
            return slot;
        value = book_names_cache[names_kind][owner];
        which = kind == LIST_AUTHOR_BOOKS ? AUDIOBOOK_LIST_AUTHOR : AUDIOBOOK_LIST_SERIES;
        order = kind == LIST_AUTHOR_BOOKS ? AUDIOBOOK_ORDER_NAME : AUDIOBOOK_ORDER_SERIES;
    }
    audiobookdb_index_t *ix = audiobookdb_index_open(which, value, order, desc);
    BookFill f = {.series = kind == LIST_SERIES_BOOKS};
    for (int offset = 0, got; ix; offset += got)
        if ((got = audiobookdb_index_window(ix, offset, 40, book_row, &f)) < 40)
            break;
    if (ix)
        audiobookdb_index_close(ix);
    slot->ids = f.ids;
    slot->count = f.count;
    return slot;
}
static int book_list_count(ListKind kind, int owner) {
    BookList *l = book_list_get(kind, owner);
    return l ? l->count : 0;
}
static int book_list_at(ListKind kind, int owner, int position) {
    BookList *l = book_list_get(kind, owner);
    return l && position >= 0 && position < l->count ? l->ids[position] : -1;
}
static int book_count(void) { return books_open ? audiobookdb_count() : -1; }
static int book_names(int kind, char (*names)[BOOK_NAME], int *books, int max) {
    if (!books_open || kind < BOOK_AUTHORS || kind > BOOK_SERIES)
        return 0;
    book_names_count[kind] = 0;
    audiobookdb_names_for_each(kind == BOOK_AUTHORS ? AUDIOBOOK_NAMES_AUTHORS : AUDIOBOOK_NAMES_SERIES, false, false,
                               book_name_row, (void *)(intptr_t)kind);
    int n = 0;
    for (int i = 0; names && i < book_names_count[kind] && n < max; i++) {
        snprintf(names[n], BOOK_NAME, "%s", book_names_cache[kind][i]);
        books[n++] = book_list_count(kind == BOOK_AUTHORS ? LIST_AUTHOR_BOOKS : LIST_SERIES_BOOKS, i);
    }
    return n;
}
typedef struct {
    const char *file;
    int count, found;
} PartFind;
static bool find_part(const char *path, const char *title, void *user) {
    (void)title;
    PartFind *f = user;
    if (f->file && !strcmp(path, f->file))
        f->found = f->count;
    f->count++;
    return true;
}
static bool book_info(int b, BookInfo *out) {
    Row *r = row(&books_table, b);
    if (!r || !books_open)
        return false;
    memset(out, 0, sizeof(*out));
    char title[256], *summary = NULL, file[512] = "";
    audiobookdb_book_info(r->key, title, sizeof(title), out->author, sizeof(out->author), &summary);
    if (summary)
        snprintf(out->summary, sizeof(out->summary), "%s", summary);
    free(summary);
    double seconds = 0;
    bool kept = audiobookdb_get_position(r->key, file, sizeof(file), &seconds) && file[0];
    out->finished = audiobookdb_is_finished(r->key);
    PartFind f = {.file = kept ? file : NULL, .found = 0};
    if (audiobookdb_is_folder_book(r->key)) {
        audiobookdb_parts_for_each(r->key, find_part, &f);
        out->parts = f.count;
        out->part = f.found;
    }
    out->left_at = kept ? (int)seconds : 0;
    out->started = kept && !out->finished && (out->left_at > 1 || out->part > 0);
    return true;
}
typedef struct {
    char **paths;
    int count, cap;
} PartList;
static bool collect_part(const char *path, const char *title, void *user) {
    (void)title;
    PartList *l = user;
    if (l->count == l->cap) {
        int cap = l->cap ? l->cap * 2 : 16;
        char **grown = realloc(l->paths, (size_t)cap * sizeof(char *));
        if (!grown)
            return false;
        l->paths = grown;
        l->cap = cap;
    }
    l->paths[l->count++] = copy(path);
    return true;
}
static bool dac_owns_output(void);
static void refresh_soon(void);
/* As Sonix starts one: a book in one file there at the second it was left; a
 * folder book as a queue of its parts, from the part. */
static bool book_play(int b, int part) {
    Row *r = row(&books_table, b);
    if (!r || !books_open || dac_owns_output())
        return false;
    char file[512] = "";
    double at = 0;
    if (part < 0 && !audiobook_resume_point(r->key, file, sizeof(file), &at))
        return false;
    if (!audiobookdb_is_folder_book(r->key)) {
        if (at > 1.0)
            device_state_play_file_at(r->key, at);
        else
            device_state_play_file(r->key);
    } else {
        PartList l = {0};
        audiobookdb_parts_for_each(r->key, collect_part, &l);
        int start = part >= 0 && part < l.count ? part : 0;
        for (int i = 0; part < 0 && i < l.count; i++)
            if (!strcmp(l.paths[i], file))
                start = i;
        if (l.count)
            device_state_play_list_ordered_at((const char *const *)l.paths, l.count, start,
                                              part < 0 && at > 1.0 ? at : -1.0);
        for (int i = 0; i < l.count; i++)
            free(l.paths[i]);
        free(l.paths);
        if (!l.count)
            return false;
    }
    audiobookdb_touch(r->key); /* last heard first, in Started */
    books_serial++;
    refresh_soon();
    return true;
}
static void book_now(BookNow *out) {
    memset(out, 0, sizeof(*out));
    out->book = out->chapter = -1;
    out->episode = episode_now;
    char book[512], file[512];
    if (!books_open || !audiobook_is_playing() || !audiobook_current_book(book, sizeof(book), file, sizeof(file)))
        return;
    out->book = book_id(book, NULL);
    out->parts = audiobook_part_count();
    out->part = audiobook_part_current();
    out->chapters = audiobook_chapter_count();
    out->chapter = out->chapters ? audiobook_chapter_at(state.progress_current_secs) : -1;
    double start = 0, next = 0;
    if (out->chapter >= 0 && audiobook_chapter(out->chapter, out->chapter_title, sizeof(out->chapter_title), &start)) {
        out->chapter_start = (int)start;
        out->chapter_end = audiobook_chapter(out->chapter + 1, NULL, 0, &next) ? (int)next
                                                                               : (int)state.progress_total_secs;
    }
}
static bool book_chapter(int index, char *title, size_t size, int *start) {
    double at = 0;
    if (!audiobook_chapter(index, title, size, &at))
        return false;
    *start = (int)at;
    return true;
}
typedef struct {
    int want, at;
    char *title;
    size_t size;
} PartName;
static bool name_part(const char *path, const char *title, void *user) {
    (void)path;
    PartName *n = user;
    if (n->at++ == n->want) {
        snprintf(n->title, n->size, "%s", title);
        return false;
    }
    return true;
}
static bool book_part(int b, int index, char *title, size_t size) {
    Row *r = row(&books_table, b);
    if (!r || !books_open || index < 0)
        return false;
    PartName n = {.want = index, .title = title, .size = size};
    title[0] = 0;
    audiobookdb_parts_for_each(r->key, name_part, &n);
    return n.at > index;
}
static void book_finish(int b) {
    Row *r = row(&books_table, b);
    if (!r || !books_open)
        return;
    BookNow now;
    book_now(&now);
    if (now.book == b && state_status == AUDIO_STATUS_PLAYING)
        device_state_toggle_play_pause();
    audiobookdb_mark_finished(r->key);
    books_serial++;
}
static void book_restart(int b) {
    Row *r = row(&books_table, b);
    if (!r || !books_open)
        return;
    char first[512];
    book_first_file(r->key, first);
    if (first[0])
        audiobookdb_save_position(r->key, first, 0);
    BookNow now;
    book_now(&now);
    if (now.book == b)
        book_play(b, 0);
    books_serial++;
}
static void book_settings(int speed, int rewind) {
    book_speed = speed >= 500 && speed <= 3000 ? speed : 1000;
    book_rewind = rewind;
    if (books_open && audiobook_is_playing())
        audio_set_speed(book_speed / 1000.0);
}
/* Where the listener is, noted as Sonix's player notes it: every few seconds
 * while a book plays (Sonix writes one in ten), and at once when it stops,
 * pauses or moves. */
static void book_note(bool force) {
    if (books_open && audiobook_is_playing() && state.current_file[0])
        audiobook_note_position(state.progress_current_secs, state.progress_total_secs, force);
}
/* For the device check (D67): a shelf of one book, a copy of the first album's
 * first track, made in Oasis's folder with an index of its own; scanned,
 * listed, a place kept and read back, finished; then all of it removed and
 * the real index open again. Nothing outside the data folder is touched. */
static bool copy_file(const char *from, const char *to);
bool lib_sonix_books_selftest(const char *data_dir) {
    if (!books_open)
        return false;
    int album = at(LIST_ALBUMS, -1, 0), t = album >= 0 ? at(LIST_ALBUM_TRACKS, album, 0) : -1;
    const char *track = t >= 0 ? tracks_table.rows[t].path : NULL, *dot = track ? strrchr(track, '.') : NULL;
    char dir[600], file[700], db[600], real[600];
    snprintf(dir, sizeof(dir), "%s/check-books", data_dir);
    snprintf(file, sizeof(file), "%s/Oasis check%s", dir, dot ? dot : ".flac");
    snprintf(db, sizeof(db), "%s/check-books.db", data_dir);
    snprintf(real, sizeof(real), "%s/audiobooks.db", data_dir);
    mkdir(dir, 0755);
    bool made = track && copy_file(track, file);
    audiobookdb_close();
    unlink(db);
    books_open = made && audiobookdb_open(db) && audiobookdb_scan_start(dir);
    for (int i = 0; i < 3000 && audiobookdb_scan_running(); i++)
        usleep(10000);
    books_serial++;
    int books = books_open ? audiobookdb_count() : 0, b = book_list_at(LIST_BOOKS, BOOKS_ALL, 0);
    BookInfo fresh = {0}, kept = {0}, done = {0};
    bool ok = books == 1 && b >= 0 && book_info(b, &fresh) && !fresh.started && !fresh.finished;
    if (ok) {
        audiobookdb_save_position(books_table.rows[b].key, file, 42);
        books_serial++;
        ok = book_info(b, &kept) && kept.started && kept.left_at == 42 &&
             book_list_count(LIST_BOOKS, BOOKS_STARTED) == 1;
        book_finish(b);
        ok = ok && book_info(b, &done) && done.finished && book_list_count(LIST_BOOKS, BOOKS_FINISHED) == 1;
    }
    printf("OASIS_BOOKS_CHECK copied=%d books=%d started=%d left_at=%d finished=%d\n", made, books, kept.started,
           kept.left_at, done.finished);
    audiobookdb_close();
    unlink(db);
    unlink(file);
    char journal[620]; /* SQLite keeps it, empty, past the close */
    snprintf(journal, sizeof(journal), "%s-journal", db);
    unlink(journal);
    rmdir(dir);
    books_open = audiobookdb_open(real);
    books_serial++;
    book_names_count[0] = book_names_count[1] = -1;
    return ok && books_open;
}
/* ---- Podcasts (D68). The RS2 II has no radio, so episodes come from a
 * computer: the card's Podcast folder (Podcasts when the card has that, as
 * Sonix has it), a folder to a show, files loose in it being "Other episodes".
 * Oasis only reads that folder. What it keeps, in <data>/podcasts.db, is an
 * index of what it found (the tags' titles, so no file is opened twice) and
 * where the listener is in each. A pass reads the folder in the background
 * when Oasis opens; a file gone keeps its row, so its place returns with it.
 * Sonix's own podcast state needs its system start-up, which Oasis has not. */

static uint32_t ms(void);
typedef struct {
    long date;
    int length, left_at;
    bool played;
    bool video, art; /* D334: a picture in the file, which plays its sound; a cover of its own */
    int track, disc; /* D427: its number and season by its tags; 0 none, track -1 not read yet */
    long long touched;
} EpisodeRow;
typedef struct {
    int *ids;
    int count, cap;
    bool in_order; /* a show's episodes, numbered throughout: first to last (D427) */
} IdList;
static char podcast_root[600], podcast_db_path[600];
static sqlite3 *podcast_db; /* the UI thread's; the pass and the writer have their own */
static EpisodeRow *episode_rows;
static int episode_rows_cap;
static IdList *show_episodes; /* by show id */
static int show_episodes_cap;
static IdList shows_sorted, episodes_latest, episodes_started;
static bool started_stale = true;
static long long episode_touch;
static volatile bool podcast_cancel;
static int episode_speed = 1000, episode_rewind = 5;
static uint32_t episode_saved_at, episode_expect_at, episode_seek_at;
static int episode_expect;
static bool episode_writing;
static void id_add(IdList *l, int id) {
    if (l->count == l->cap) {
        int cap = l->cap ? l->cap * 2 : 32;
        int *ids = realloc(l->ids, (size_t)cap * sizeof(int));
        if (!ids)
            return;
        l->ids = ids;
        l->cap = cap;
    }
    l->ids[l->count++] = id;
}
static void episode_rows_fit(int id) {
    if (id < episode_rows_cap)
        return;
    int cap = episode_rows_cap ? episode_rows_cap : 256;
    while (cap <= id)
        cap *= 2;
    EpisodeRow *grown = realloc(episode_rows, (size_t)cap * sizeof(EpisodeRow));
    if (!grown)
        abort();
    memset(grown + episode_rows_cap, 0, (size_t)(cap - episode_rows_cap) * sizeof(EpisodeRow));
    episode_rows = grown;
    episode_rows_cap = cap;
}
static const char *const NO_SHOW = "Other episodes"; /* the files loose in the folder */
static int show_id(const char *name) {
    bool fresh;
    int id = intern(&shows_table, name, &fresh);
    Row *r = &shows_table.rows[id];
    if (fresh) {
        r->title = copy(name[0] ? name : NO_SHOW);
        r->artist = r->album = -1;
    }
    if (id >= show_episodes_cap) {
        int cap = show_episodes_cap ? show_episodes_cap * 2 : 32;
        while (cap <= id)
            cap *= 2;
        IdList *grown = realloc(show_episodes, (size_t)cap * sizeof(IdList));
        if (!grown)
            abort();
        memset(grown + show_episodes_cap, 0, (size_t)(cap - show_episodes_cap) * sizeof(IdList));
        show_episodes = grown;
        show_episodes_cap = cap;
    }
    return id;
}
static int show_named(const char *name) {
    for (int i = 0; i < shows_sorted.count; i++)
        if (!strcmp(shows_table.rows[shows_sorted.ids[i]].key, name))
            return shows_sorted.ids[i];
    return -1;
}
static const char *file_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}
/* A file's title when nothing has read its tags: its name, less the ending. */
static void name_as_title(const char *path, char *out, size_t size) {
    snprintf(out, size, "%s", file_name(path));
    char *dot = strrchr(out, '.');
    if (dot && dot != out)
        *dot = 0;
}
static int episode_id(const char *path) {
    bool fresh;
    int id = intern(&episodes_table, path, &fresh);
    Row *r = &episodes_table.rows[id];
    episode_rows_fit(id);
    if (fresh) {
        char title[256];
        name_as_title(path, title, sizeof(title));
        r->title = copy(title);
        r->artist = -1;
        /* In the show's folder, or loose. */
        size_t n = strlen(podcast_root);
        const char *rest = !strncmp(path, podcast_root, n) && path[n] == '/' ? path + n + 1 : "";
        const char *slash = strchr(rest, '/');
        char show[256] = "";
        if (slash)
            snprintf(show, sizeof(show), "%.*s", (int)(slash - rest), rest);
        r->artist = show_id(show);
    }
    return id;
}
static int show_cover(int show) {
    Row *r = row(&shows_table, show);
    if (!r)
        return -1;
    if (r->album < 0) {
        char key[600];
        snprintf(key, sizeof(key), "\x02" "show:%s", r->key);
        bool fresh;
        r->album = intern(&albums_table, key, &fresh);
        Row *a = &albums_table.rows[r->album];
        if (fresh) {
            const IdList *l = show < show_episodes_cap ? &show_episodes[show] : NULL;
            a->title = copy(r->title);
            a->path = l && l->count ? copy(episodes_table.rows[l->ids[0]].key) : NULL;
            a->artist = -1;
            a->gen = lib_gen;
        }
    }
    return r->album;
}
/* An episode's cover: the show's, as before, unless the pass found one of its own in its file (D334: a video file's
 * `covr`, as a video podcast's episodes often each have), which is then the episode's in its row and in Now Playing. */
static int episode_cover(int e) {
    Row *r = row(&episodes_table, e);
    if (!r)
        return -1;
    if (e >= episode_rows_cap || !episode_rows[e].art)
        return show_cover(r->artist);
    char key[700];
    snprintf(key, sizeof(key), "\x02" "episode:%s", r->key);
    bool fresh;
    int album = intern(&albums_table, key, &fresh);
    if (fresh) {
        Row *a = &albums_table.rows[album];
        a->title = copy(r->title);
        a->path = copy(r->key);
        a->artist = -1;
        a->gen = lib_gen;
    }
    return album;
}
static int newest_first(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    if (episode_rows[x].date != episode_rows[y].date)
        return episode_rows[x].date > episode_rows[y].date ? -1 : 1;
    return name_order(file_name(episodes_table.rows[y].key), file_name(episodes_table.rows[x].key));
}
static PodcastNumber episode_number(int e) {
    return (PodcastNumber){episode_rows[e].disc, episode_rows[e].track, file_name(episodes_table.rows[e].key)};
}
static int first_to_last(const void *a, const void *b) {
    PodcastNumber x = episode_number(*(const int *)a), y = episode_number(*(const int *)b);
    return podcast_index_number_order(&x, &y);
}
/* A show whose every episode has a number is told in order, as on the other Oasis Core products (D427); any other,
 * newest first. */
static void show_sort(IdList *l) {
    PodcastNumber *numbers = malloc((size_t)(l->count ? l->count : 1) * sizeof(*numbers));
    for (int i = 0; numbers && i < l->count; i++)
        numbers[i] = episode_number(l->ids[i]);
    l->in_order = numbers && podcast_index_in_order(numbers, l->count);
    free(numbers);
    qsort(l->ids, (size_t)l->count, sizeof(int), l->in_order ? first_to_last : newest_first);
}
static int show_order(const void *a, const void *b) {
    const char *x = shows_table.rows[*(const int *)a].key, *y = shows_table.rows[*(const int *)b].key;
    if (!x[0] != !y[0]) /* the loose files after every show */
        return x[0] ? -1 : 1;
    return name_order(x, y); /* the numbers in names as numbers (D412) */
}
static int last_heard_first(const void *a, const void *b) {
    long long x = episode_rows[*(const int *)a].touched, y = episode_rows[*(const int *)b].touched;
    return x > y ? -1 : x < y ? 1 : 0;
}
static bool podcast_schema(sqlite3 *db) { return podcast_index_schema(db); } /* podcast_index.c, D280 */
/* What is known, read into the lists; on the UI thread, with the pass over. */
static void podcast_load(void) {
    shows_sorted.count = episodes_latest.count = 0;
    for (int i = 0; i < show_episodes_cap; i++)
        show_episodes[i].count = 0;
    started_stale = true;
    sqlite3_stmt *q = NULL;
    if (!podcast_db || sqlite3_prepare_v2(podcast_db,
                                          "SELECT path,show,title,mtime,length,left_at,played,touched,video,art,track,disc "
                                          "FROM EPISODES WHERE present=1",
                                          -1, &q, NULL) != SQLITE_OK)
        return;
    while (sqlite3_step(q) == SQLITE_ROW) {
        const char *path = (const char *)sqlite3_column_text(q, 0), *show = (const char *)sqlite3_column_text(q, 1),
                   *title = (const char *)sqlite3_column_text(q, 2);
        int e = episode_id(path ? path : ""), s = show_id(show ? show : "");
        Row *r = &episodes_table.rows[e];
        r->artist = s;
        if (title && title[0] && strcmp(r->title, title)) {
            free(r->title);
            r->title = copy(title);
        }
        episode_rows[e] = (EpisodeRow){.date = (long)sqlite3_column_int64(q, 3),
                                       .length = sqlite3_column_int(q, 4),
                                       .left_at = sqlite3_column_int(q, 5),
                                       .played = sqlite3_column_int(q, 6) != 0,
                                       .video = sqlite3_column_int(q, 8) != 0,
                                       .art = sqlite3_column_int(q, 9) != 0,
                                       .track = sqlite3_column_int(q, 10),
                                       .disc = sqlite3_column_int(q, 11),
                                       .touched = sqlite3_column_int64(q, 7)};
        if (episode_rows[e].touched > episode_touch)
            episode_touch = episode_rows[e].touched;
        if (!show_episodes[s].count)
            id_add(&shows_sorted, s);
        id_add(&show_episodes[s], e);
        id_add(&episodes_latest, e);
    }
    sqlite3_finalize(q);
    qsort(shows_sorted.ids, (size_t)shows_sorted.count, sizeof(int), show_order);
    qsort(episodes_latest.ids, (size_t)episodes_latest.count, sizeof(int), newest_first);
    for (int i = 0; i < shows_sorted.count; i++)
        show_sort(&show_episodes[shows_sorted.ids[i]]);
}
/* The books' lists and the podcasts', which are not the library's, in the order there is now (D498). */
static void own_lists_order(void) {
    books_serial++;
    book_names_count[0] = book_names_count[1] = -1;
    if (shows_sorted.count)
        qsort(shows_sorted.ids, (size_t)shows_sorted.count, sizeof(int), show_order);
    for (int i = 0; i < shows_sorted.count; i++)
        if (shows_sorted.ids[i] < show_episodes_cap)
            show_sort(&show_episodes[shows_sorted.ids[i]]);
}
static int podcast_list(ListKind kind, int owner, int **ids) {
    IdList *l = &episodes_latest;
    if (kind == LIST_SHOWS)
        l = &shows_sorted;
    else if (kind == LIST_EPISODES) {
        static IdList none;
        l = owner >= 0 && owner < show_episodes_cap ? &show_episodes[owner] : &none;
    } else if (kind == LIST_EPISODES_STARTED) {
        if (started_stale) {
            episodes_started.count = 0;
            for (int i = 0; i < episodes_latest.count; i++) {
                const EpisodeRow *r = &episode_rows[episodes_latest.ids[i]];
                if (r->left_at > 10 && !r->played)
                    id_add(&episodes_started, episodes_latest.ids[i]);
            }
            if (episodes_started.count)
                qsort(episodes_started.ids, (size_t)episodes_started.count, sizeof(int), last_heard_first);
            started_stale = false;
        }
        l = &episodes_started;
    }
    if (ids)
        *ids = l->ids;
    return l->count;
}
/* ---- The pass: on its own thread, its own connection, low priority. A file
 * unchanged since the last pass is not opened; a new one's tags are read
 * outside any transaction, so the listener's place can always be written. ---- */
typedef struct {
    char **paths;
    int count, cap;
    int added, removed;
} PassSeen;
static void seen_add(PassSeen *seen, const char *path) {
    if (seen->count == seen->cap) {
        int cap = seen->cap ? seen->cap * 2 : 256;
        char **grown = realloc(seen->paths, (size_t)cap * sizeof(char *));
        if (!grown)
            return;
        seen->paths = grown;
        seen->cap = cap;
    }
    seen->paths[seen->count++] = copy(path);
}
static void pass_file(sqlite3 *db, const char *path, const char *show, PassSeen *seen) {
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode))
        return;
    if (podcast_index_known(db, path, (long long)st.st_mtime, (long long)st.st_size)) {
        seen_add(seen, path);
        return;
    }
    /* A video file (D334): an episode when Sonix's MP4 reader finds sound in it that it plays (AAC or ALAC), and
     * nothing at all otherwise, so no row stands for a file that would not play. Whether it has a picture, and a
     * cover of its own, are noted for its row's mark and its cover. */
    bool video = false, art = false;
    if (podcast_index_video_name(file_name(path))) {
        mp4_file_t *m = mp4_open(path);
        if (!m) {
            printf("OASIS_PODCASTS no sound to play in %s\n", path);
            return;
        }
        uint64_t at;
        uint32_t bytes;
        bool png;
        video = mp4_has_video(m);
        art = mp4_cover_art(m, &at, &bytes, &png);
        mp4_close(m);
    }
    seen_add(seen, path);
    static song_metadata_t tags; /* large; one pass at a time */
    char title[256];
    metadata_read(path, &tags);
    if (tags.has_tags && tags.title[0])
        snprintf(title, sizeof(title), "%s", tags.title);
    else
        name_as_title(path, title, sizeof(title));
    sqlite3_stmt *q = NULL;
    if (sqlite3_prepare_v2(db,
                           "INSERT INTO EPISODES(path,show,title,mtime,size,present,video,art,track,disc) "
                           "VALUES(?1,?2,?3,?4,?5,1,?6,?7,?8,?9) ON CONFLICT(path) DO UPDATE SET "
                           "show=?2,title=?3,mtime=?4,size=?5,present=1,video=?6,art=?7,track=?8,disc=?9",
                           -1, &q, NULL) == SQLITE_OK) {
        sqlite3_bind_text(q, 1, path, -1, SQLITE_STATIC);
        sqlite3_bind_text(q, 2, show, -1, SQLITE_STATIC);
        sqlite3_bind_text(q, 3, title, -1, SQLITE_STATIC);
        sqlite3_bind_int64(q, 4, (long long)st.st_mtime);
        sqlite3_bind_int64(q, 5, (long long)st.st_size);
        sqlite3_bind_int(q, 6, video);
        sqlite3_bind_int(q, 7, art);
        sqlite3_bind_int(q, 8, tags.track_number > 0 ? tags.track_number : 0);
        sqlite3_bind_int(q, 9, tags.disc_number > 0 ? tags.disc_number : 0);
        if (sqlite3_step(q) == SQLITE_DONE)
            seen->added++;
    }
    sqlite3_finalize(q);
}
static void pass_folder(sqlite3 *db, const char *folder, const char *show, PassSeen *seen) {
    DIR *d = opendir(folder);
    if (!d)
        return;
    struct dirent *de;
    while ((de = readdir(d)) && !podcast_cancel) {
        if (de->d_name[0] == '.')
            continue;
        char path[900];
        snprintf(path, sizeof(path), "%.600s/%.255s", folder, de->d_name);
        struct stat st;
        if (!show && !stat(path, &st) && S_ISDIR(st.st_mode))
            pass_folder(db, path, de->d_name, seen);
        else if (playlist_is_playable_file(de->d_name) || podcast_index_video_name(de->d_name)) /* D334 */
            pass_file(db, path, show ? show : "", seen);
    }
    closedir(d);
}
/* The rows' being here or not, set in one short transaction at the end. A
 * pass cancelled part way says nothing of what it did not reach. */
static void pass_settle(sqlite3 *db, PassSeen *seen) {
    if (podcast_cancel)
        return;
    if (seen->count)
        qsort(seen->paths, (size_t)seen->count, sizeof(char *), path_order);
    sqlite3_stmt *q = NULL, *set = NULL;
    if (sqlite3_prepare_v2(db, "SELECT path,present FROM EPISODES", -1, &q, NULL) != SQLITE_OK ||
        sqlite3_prepare_v2(db, "UPDATE EPISODES SET present=?2 WHERE path=?1", -1, &set, NULL) != SQLITE_OK) {
        sqlite3_finalize(q);
        return;
    }
    sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL);
    while (sqlite3_step(q) == SQLITE_ROW) {
        const char *path = (const char *)sqlite3_column_text(q, 0);
        int present = sqlite3_column_int(q, 1);
        bool here = path && seen->count &&
                    bsearch(&path, seen->paths, (size_t)seen->count, sizeof(char *), path_order);
        if (here == (present != 0))
            continue;
        seen->removed += !here;
        seen->added += here;
        sqlite3_reset(set);
        sqlite3_bind_text(set, 1, path, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(set, 2, here);
        sqlite3_step(set);
    }
    sqlite3_finalize(q);
    sqlite3_finalize(set);
    sqlite3_exec(db, "COMMIT", NULL, NULL, NULL);
}
static int podcast_pass(void) {
    sqlite3 *db = NULL;
    PassSeen seen = {0};
    if (sqlite3_open(podcast_db_path, &db) == SQLITE_OK && podcast_schema(db)) {
        pass_folder(db, podcast_root, NULL, &seen);
        pass_settle(db, &seen);
    }
    sqlite3_close(db);
    for (int i = 0; i < seen.count; i++)
        free(seen.paths[i]);
    free(seen.paths);
    printf("OASIS_PODCASTS pass files=%d added=%d removed=%d\n", seen.count, seen.added, seen.removed);
    return seen.added + seen.removed;
}
static bool podcast_look_again; /* Files changed the folder while a pass read it (D280) */
static void podcasts_look(void);
/* A card read from its Podcast now has a Podcasts, which a sync made: that is read, as at the next start (D321, D328). */
static void podcast_root_again(void) {
    size_t n = strlen(podcast_root), tail = strlen("/" CARD_LAYOUT_PODCAST);
    char wider[sizeof(podcast_root)];
    struct stat st;
    if (n <= tail || strcmp(podcast_root + n - tail, "/" CARD_LAYOUT_PODCAST) ||
        snprintf(wider, sizeof(wider), "%.*s/%s", (int)(n - tail), podcast_root, CARD_LAYOUT_PODCASTS) >= (int)sizeof(wider) ||
        stat(wider, &st) || !S_ISDIR(st.st_mode))
        return;
    memcpy(podcast_root, wider, sizeof(podcast_root));
    printf("OASIS_PODCASTS the card has a %s now: read from there\n", CARD_LAYOUT_PODCASTS);
}
static bool podcast_load_owed; /* a sync's take-in changed the index while a pass read it (D436) */
static void podcast_pass_done(void *user) {
    podcast_running = false;
    if ((user || podcast_load_owed) && !podcast_cancel) { /* something changed */
        podcast_load_owed = false;
        podcast_load();
        lib_library_changed = true;
    }
    if (podcast_look_again && !podcast_cancel) { /* it may have read a file before it went */
        podcast_look_again = false;
        podcasts_look();
    }
}
static void *podcast_pass_thread(void *arg) {
    (void)arg;
    background();
    int changed = podcast_pass();
    if (!gui_post(podcast_pass_done, changed ? (void *)1 : NULL))
        podcast_running = false;
    return NULL;
}
static void podcasts_look(void) {
    if (podcast_running || !podcast_db)
        return;
    podcast_root_again();
    podcast_running = true;
    pthread_t t;
    if (pthread_create(&t, NULL, podcast_pass_thread, NULL) == 0)
        pthread_detach(t);
    else
        podcast_running = false;
}
static bool podcasts_busy(void) { return podcast_running; }
static int episode_count(void) { return podcast_db ? episodes_latest.count : -1; }
/* An episode's file, for Files' delete to take off the card (D280). */
static bool episode_path(int e, char *out, size_t size) {
    Row *r = row(&episodes_table, e);
    if (!r || !r->key[0] || snprintf(out, size, "%s", r->key) >= (int)size)
        return false;
    return true;
}
/* The Podcast folder, or something in it: its episodes are their own index's, never the music scan's (D280). */
static bool files_podcast(const char *path) { return podcast_root[0] && files_under(path, podcast_root); }
/* Sonix's folder queue asks (Makefile.sonix, D334): a video file in the Podcast folder is queued with the episodes
 * beside it, so playing one has it and its neighbours in Up next, as an audio episode does. */
bool oasis_folder_plays(const char *folder, const char *name);
bool oasis_folder_plays(const char *folder, const char *name) {
    return podcast_index_folder_video(podcast_root, folder, name);
}
/* Files deleted or moved something (D229): the Podcast folder's index follows (D280). Deleted, the rows go with their
 * places; moved within the folder, they follow with their places and the next pass reads their shows again; moved out,
 * they go. The lists are read again, and a pass under way looks again when it ends, as it may have read the file
 * before it went. How many rows changed. */
static int podcast_files_changed(const char *from, const char *to) {
    if (!podcast_db || !podcast_root[0])
        return 0;
    bool into = to && files_podcast(to);
    int n = into ? podcast_index_moved(podcast_db, from, to) : podcast_index_forget(podcast_db, from);
    if (n <= 0 && !into && !files_podcast(from))
        return 0; /* nothing of the folder's */
    if (episode_now >= 0 && files_under(episodes_table.rows[episode_now].key, from))
        episode_now = -1; /* its place is not written to a row that has gone */
    podcast_load();
    lib_library_changed = true;
    if (into) { /* the new paths' shows and titles read, and anything moved in from elsewhere found */
        if (podcast_running)
            podcast_look_again = true;
        else
            podcasts_look();
    } else if (podcast_running)
        podcast_look_again = true;
    printf("OASIS_PODCASTS files %s -> %s: rows=%d\n", from, to ? to : "(deleted)", n);
    return n > 0 ? n : 0;
}
static bool episode_info(int e, EpisodeInfo *out) {
    Row *r = row(&episodes_table, e);
    if (!r || e >= episode_rows_cap)
        return false;
    const EpisodeRow *x = &episode_rows[e];
    *out = (EpisodeInfo){.show = r->artist, .date = x->date, .left_at = x->left_at, .length = x->length,
                         .played = x->played, .started = x->left_at > 10 && !x->played, .video = x->video};
    return true;
}
static bool show_counts(int show, int *all, int *fresh) {
    if (show < 0 || show >= show_episodes_cap)
        return false;
    const IdList *l = &show_episodes[show];
    *all = l->count;
    *fresh = 0;
    for (int i = 0; i < l->count; i++)
        *fresh += !episode_rows[l->ids[i]].played && episode_rows[l->ids[i]].left_at <= 10;
    return true;
}
static int show_from(int show, bool *in_order) { /* D427 */
    const IdList *l = show >= 0 && show < show_episodes_cap ? &show_episodes[show] : NULL;
    *in_order = l && l->count && l->in_order;
    for (int i = 0; *in_order && i < l->count; i++)
        if (!episode_rows[l->ids[i]].played)
            return l->ids[i];
    return l && l->count ? l->ids[0] : -1;
}
/* The place written: the UI thread's connection, at a pause, a seek, the end. */
static void episode_write(sqlite3 *db, const char *path, const EpisodeRow *x) {
    sqlite3_stmt *q = NULL;
    if (!db || sqlite3_prepare_v2(db, "UPDATE EPISODES SET length=?1,left_at=?2,played=?3,touched=?4 WHERE path=?5", -1,
                                  &q, NULL) != SQLITE_OK)
        return;
    sqlite3_bind_int(q, 1, x->length);
    sqlite3_bind_int(q, 2, x->left_at);
    sqlite3_bind_int(q, 3, x->played);
    sqlite3_bind_int64(q, 4, x->touched);
    sqlite3_bind_text(q, 5, path, -1, SQLITE_STATIC);
    sqlite3_step(q);
    sqlite3_finalize(q);
}
static void episode_save(int e) {
    Row *r = row(&episodes_table, e);
    if (!r || e >= episode_rows_cap)
        return;
    episode_rows[e].touched = ++episode_touch;
    episode_write(podcast_db, r->key, &episode_rows[e]);
    episode_saved_at = ms();
}
/* And as it plays, every so often: by a thread of its own, so a slow card
 * never holds up the screen; one at a time, the next take the newer place. */
typedef struct {
    char path[600];
    EpisodeRow row;
} EpisodeWrite;
static void *episode_writer(void *arg) {
    EpisodeWrite *w = arg;
    sqlite3 *db = NULL;
    background();
    if (sqlite3_open(podcast_db_path, &db) == SQLITE_OK) {
        sqlite3_busy_timeout(db, 2000);
        episode_write(db, w->path, &w->row);
    }
    sqlite3_close(db);
    free(w);
    __sync_synchronize();
    episode_writing = false;
    return NULL;
}
static void episode_save_later(int e) {
    if (episode_writing)
        return;
    EpisodeWrite *w = malloc(sizeof(*w));
    if (!w)
        return;
    episode_rows[e].touched = ++episode_touch;
    snprintf(w->path, sizeof(w->path), "%s", episodes_table.rows[e].key);
    w->row = episode_rows[e];
    episode_writing = true;
    pthread_t t;
    if (pthread_create(&t, NULL, episode_writer, w) == 0)
        pthread_detach(t);
    else {
        episode_writing = false;
        free(w);
    }
    episode_saved_at = ms();
}
/* What plays has changed: the last word on the one before; on one the queue
 * came to, on to where it was left. */
static void episode_changed(const char *file) {
    if (episode_now >= 0)
        episode_save(episode_now);
    size_t n = strlen(podcast_root);
    episode_now = podcast_db && n && !strncmp(file, podcast_root, n) && file[n] == '/' ? episode_id(file) : -1;
    episode_expect = 0;
    if (episode_now < 0)
        return;
    const EpisodeRow *x = &episode_rows[episode_now];
    started_stale = true;
    if (x->left_at > 10 && !x->played) {
        episode_expect = x->left_at;
        episode_expect_at = ms();
        episode_seek_at = 0;
    }
}
/* Where it has got to: heard within the last minute (a short one, its last
 * seconds), and its first seconds no place to come back to. */
static void episode_note(bool force) {
    if (episode_now < 0)
        return;
    EpisodeRow *x = &episode_rows[episode_now];
    int seconds = (int)state.progress_current_secs, total = (int)state.progress_total_secs;
    if (episode_expect) { /* the place it was left has not landed yet */
        uint32_t t = ms();
        if (seconds < episode_expect - 10 && t - episode_expect_at < 8000) {
            if (t - episode_seek_at >= 1000) {
                episode_seek_at = t;
                device_state_seek(episode_expect);
            }
            return;
        }
        episode_expect = 0;
    }
    bool was_played = x->played, was_started = x->left_at > 10;
    if (total > 0)
        x->length = total;
    int margin = total > 120 ? 60 : 3;
    if (total > 0 && seconds > 0 && seconds >= total - margin) {
        x->played = true;
        x->left_at = 0;
    } else if (seconds > 10) {
        if (x->played && seconds > 30)
            x->played = false; /* heard once, and now well into it again */
        if (!x->played)
            x->left_at = seconds;
    }
    started_stale |= was_played != x->played || was_started != (x->left_at > 10);
    if (force || x->played != was_played)
        episode_save(episode_now);
    else if (ms() - episode_saved_at >= 15000)
        episode_save_later(episode_now);
}
static bool toggle(void);
/* A show told in order goes on in that order (D427). The engine has just queued the episode's folder, by the files'
 * names, which need not run as the numbers do: the same episodes, as the show's page has them. */
static void show_queue(int e) {
    int show = episodes_table.rows[e].artist;
    const IdList *l = show >= 0 && show < show_episodes_cap ? &show_episodes[show] : NULL;
    if (!l || !l->in_order || l->count < 2)
        return;
    const char **paths = malloc((size_t)l->count * sizeof(*paths));
    int at = -1;
    for (int i = 0; paths && i < l->count; i++) {
        paths[i] = episodes_table.rows[l->ids[i]].key;
        if (l->ids[i] == e)
            at = i;
    }
    if (at >= 0) {
        playlist_load_paths(paths, l->count, at);
        device_state_queue_changed();
    }
    free(paths);
}
static bool episode_play(int e) {
    Row *r = row(&episodes_table, e);
    if (!r || dac_owns_output())
        return false;
    if (e == episode_now) { /* it is loaded: on with it */
        if (state_status != AUDIO_STATUS_PLAYING)
            toggle();
        return true;
    }
    const EpisodeRow *x = &episode_rows[e];
    if (x->left_at > 10 && !x->played)
        device_state_play_file_at(r->key, x->left_at);
    else
        device_state_play_file(r->key);
    show_queue(e);
    episode_rows[e].touched = ++episode_touch;
    started_stale = true;
    refresh_soon();
    return true;
}
static void episode_mark(int e, bool played) {
    if (!row(&episodes_table, e) || e >= episode_rows_cap)
        return;
    episode_rows[e].played = played;
    if (played)
        episode_rows[e].left_at = 0;
    started_stale = true;
    episode_save(e);
}
static void episode_restart(int e) {
    if (!row(&episodes_table, e) || e >= episode_rows_cap)
        return;
    episode_rows[e].played = false;
    episode_rows[e].left_at = 0;
    started_stale = true;
    episode_save(e);
    if (e == episode_now) {
        episode_expect = 0;
        device_state_seek(0);
    }
}
static void show_mark(int show, bool played) {
    if (show < 0 || show >= show_episodes_cap)
        return;
    sqlite3_exec(podcast_db, "BEGIN", NULL, NULL, NULL);
    for (int i = 0; i < show_episodes[show].count; i++)
        episode_mark(show_episodes[show].ids[i], played);
    sqlite3_exec(podcast_db, "COMMIT", NULL, NULL, NULL);
}
static void episode_settings(int speed, int rewind) {
    episode_speed = speed >= 500 && speed <= 3000 ? speed : 1000;
    episode_rewind = rewind;
    if (episode_now >= 0)
        audio_set_speed(episode_speed / 1000.0);
}
/* Oasis's own index, opened on the folder the card has. */
static void podcasts_open(const char *card_root, const char *data_dir) {
    /* Podcasts, else a Podcast the card has, else Podcasts, which Files' Move to Podcasts makes (D321). Spelt so,
     * whatever case the card has, as the index's paths have always been. */
    struct stat st;
    snprintf(podcast_root, sizeof(podcast_root), "%s/%s", card_root, CARD_LAYOUT_PODCASTS);
    if (stat(podcast_root, &st) || !S_ISDIR(st.st_mode)) {
        snprintf(podcast_root, sizeof(podcast_root), "%s/%s", card_root, CARD_LAYOUT_PODCAST);
        if (stat(podcast_root, &st) || !S_ISDIR(st.st_mode))
            snprintf(podcast_root, sizeof(podcast_root), "%s/%s", card_root, CARD_LAYOUT_PODCASTS);
    }
    snprintf(podcast_db_path, sizeof(podcast_db_path), "%s/podcasts.db", data_dir);
    if (sqlite3_open(podcast_db_path, &podcast_db) != SQLITE_OK || !podcast_schema(podcast_db)) {
        sqlite3_close(podcast_db);
        podcast_db = NULL;
        return;
    }
    podcast_load();
}
/* Video episodes (D334), when the check is handed some: OASIS_CHECK_VIDEO names a folder whose .mp4, .m4v and .mov
 * files are copied into the check's show, beside one that has no sound to play ("No sound.mp4", not an MP4 at all).
 * Each is read by the pass as an episode, marked as a video file, with its own cover where it has one, its title from
 * its tags where Sonix reads them, and its show's folder as the queue holding it; the one with no sound is no episode.
 * A host check (tools/video-episode-test.sh makes the files); without the folder, nothing is tried and it says so. */
static bool podcasts_video_selftest(const char *show) {
    const char *from = getenv("OASIS_CHECK_VIDEO");
    DIR *d = from && from[0] ? opendir(from) : NULL;
    if (!d) {
        puts("OASIS_PODCASTS_VIDEO not tried: no OASIS_CHECK_VIDEO");
        return true;
    }
    char made[8][900], dud[800];
    int files = 0;
    struct dirent *de;
    while ((de = readdir(d)) && files < 8)
        if (de->d_name[0] != '.' && podcast_index_video_name(de->d_name)) {
            char src[900];
            snprintf(src, sizeof(src), "%.600s/%.255s", from, de->d_name);
            snprintf(made[files], sizeof(made[0]), "%.600s/%.255s", show, de->d_name);
            files += copy_file(src, made[files]);
        }
    closedir(d);
    snprintf(dud, sizeof(dud), "%.700s/No sound.mp4", show);
    FILE *f = fopen(dud, "w");
    if (f) {
        fputs("not an MP4 at all", f);
        fclose(f);
    }
    podcast_pass();
    podcast_load();
    int count = episode_count(), videos = 0, covers = 0, queued = 0;
    for (int i = 0; i < files; i++) {
        const char *name = file_name(made[i]);
        int e = -1;
        for (int k = 0; k < episodes_latest.count && e < 0; k++)
            if (!strcmp(episodes_table.rows[episodes_latest.ids[k]].key, made[i]))
                e = episodes_latest.ids[k];
        EpisodeInfo info = {0};
        bool known = e >= 0 && episode_info(e, &info);
        int album = known ? album_of((Item){ITEM_EPISODE, e}) : -1, shows_own = known ? show_cover(info.show) : -1;
        bool own = known && album >= 0 && album != shows_own && !strcmp(albums_table.rows[album].path, made[i]);
        playlist_load_folder(show, name);
        char now[900] = "";
        /* By name, as Sonix queues a folder: the one with no sound as well, as a broken .mp3 would be */
        bool in_queue = playlist_count() == files + (f != NULL) && playlist_current_path(now, sizeof(now)) && !strcmp(now, made[i]);
        videos += known && info.video;
        covers += own;
        queued += in_queue;
        printf("OASIS_PODCASTS_VIDEO_FILE %s episode=%d video=%d own_cover=%d title=\"%s\" queued=%d\n", name, known,
               known && info.video, own, known ? episodes_table.rows[e].title : "", in_queue);
    }
    playlist_clear();
    bool ok = files > 0 && count == files && videos == files && queued == files;
    printf("OASIS_PODCASTS_VIDEO files=%d episodes=%d videos=%d own_covers=%d queued=%d ok=%d\n", files, count, videos, covers,
           queued, ok);
    for (int i = 0; i < files; i++)
        unlink(made[i]);
    unlink(dud);
    podcast_pass();
    podcast_load();
    return ok && episode_count() == 0;
}
/* A show told in order (D427), on the PC's made-up card, whose files have numbers: the backend check with
 * OASIS_CHECK_NUMBERED set. Three tracks of the first album copied into the check's show, under names that run the
 * other way: read and listed by their numbers, Play on the first not heard, the queue in that order, an index from
 * before the numbers read again with its places kept, and newest first again once a file with no number joins them. */
static bool podcasts_numbered_selftest(const char *show) {
    if (!getenv("OASIS_CHECK_NUMBERED")) {
        puts("OASIS_PODCASTS_NUMBERED not tried: no OASIS_CHECK_NUMBERED");
        return true;
    }
    int album = at(LIST_ALBUMS, -1, 0), failed = 0, e[3] = {-1, -1, -1};
    char made[4][900];
#define NUMBERED_CHECK(c, what)                                                                                               \
    do {                                                                                                                       \
        bool c_ = (c);                                                                                                         \
        printf("OASIS_PODCASTS_NUMBERED %s %s\n", c_ ? "ok  " : "FAIL", what);                                                 \
        failed += !c_;                                                                                                         \
    } while (0)
    for (int i = 0; i < 3; i++) {
        int t = at(LIST_ALBUM_TRACKS, album, i);
        snprintf(made[i], sizeof(made[i]), "%.700s/%c.flac", show, "cba"[i]);
        if (t < 0 || !copy_file(tracks_table.rows[t].path, made[i]))
            failed++;
    }
    int read = podcast_pass();
    podcast_load();
    int s = shows_sorted.count == 1 ? shows_sorted.ids[0] : -1, *ids = NULL, n = podcast_list(LIST_EPISODES, s, &ids);
    bool in_order = false;
    for (int i = 0; i < 3 && n == 3; i++)
        e[i] = ids[i];
    NUMBERED_CHECK(!failed && read == 3 && n == 3 && !strcmp(episodes_table.rows[e[0]].key, made[0]) &&
                       !strcmp(episodes_table.rows[e[1]].key, made[1]) && !strcmp(episodes_table.rows[e[2]].key, made[2]),
                   "by number, not by name");
    if (n == 3) {
        NUMBERED_CHECK(show_from(s, &in_order) == e[0] && in_order, "Play starts the first");
        episode_mark(e[0], true);
        NUMBERED_CHECK(show_from(s, &in_order) == e[1], "then the first not heard");
        episode_play(e[1]);
        char path[512];
        bool queued = playlist_count() == 3 && playlist_current_index() == 1;
        for (int i = 0; i < 3 && queued; i++)
            queued = playlist_path_at(i, path, sizeof(path)) && !strcmp(path, made[i]);
        NUMBERED_CHECK(queued, "and the queue goes on in the show's order");
        episode_mark(e[1], true);
        episode_mark(e[2], true);
        NUMBERED_CHECK(show_from(s, &in_order) == e[0], "all heard: the first again");
        episode_rows[e[1]].played = false;
        episode_rows[e[1]].left_at = 77;
        episode_save(e[1]);
        sqlite3_exec(podcast_db, "UPDATE EPISODES SET track=-1, disc=0", NULL, NULL, NULL); /* as one from before gains them */
        podcast_load();
        bool as_before = show_from(s, &in_order) >= 0 && !in_order;
        int again = podcast_pass();
        podcast_load();
        NUMBERED_CHECK(as_before && again == 3 && show_from(s, &in_order) == e[1] && in_order && episode_rows[e[1]].left_at == 77 &&
                           episode_rows[e[0]].played,
                       "an index from before: newest first, read again once, its places kept");
        NUMBERED_CHECK(podcast_pass() == 0, "and not a second time");
        snprintf(made[3], sizeof(made[3]), "%.700s/no number.mp3", show);
        FILE *f = fopen(made[3], "w");
        if (f) {
            fputs("no tags at all", f);
            fclose(f);
        }
        struct timespec later[2] = {{.tv_sec = episode_rows[e[0]].date + 86400}, {.tv_sec = episode_rows[e[0]].date + 86400}};
        utimensat(AT_FDCWD, made[3], later, 0);
        podcast_pass();
        podcast_load();
        int first = show_from(s, &in_order);
        NUMBERED_CHECK(!in_order && first >= 0 && !strcmp(episodes_table.rows[first].key, made[3]), "one with no number: newest first, Play the latest");
        unlink(made[3]);
    }
#undef NUMBERED_CHECK
    playlist_clear();
    for (int i = 0; i < 3; i++)
        unlink(made[i]);
    podcast_pass();
    podcast_load();
    printf("OASIS_PODCASTS_NUMBERED_CHECK failed=%d\n", failed);
    return !failed && episode_count() == 0;
}
/* For the device check (D68): a folder of one show of one episode, a copy of
 * the first album's first track, made in Oasis's folder with an index of its
 * own: read, listed, a place kept across a reload, a second pass finding
 * nothing new, the file hidden and back with its place, and all of it removed. */
bool lib_sonix_podcasts_selftest(const char *data_dir) {
    int album = at(LIST_ALBUMS, -1, 0), t = album >= 0 ? at(LIST_ALBUM_TRACKS, album, 0) : -1;
    const char *track = t >= 0 ? tracks_table.rows[t].path : NULL, *dot = track ? strrchr(track, '.') : NULL;
    char real_root[600], real_db[600], folder[640], show[700], file[800], hidden[800], db[640], journal[660];
    snprintf(real_root, sizeof(real_root), "%s", podcast_root);
    snprintf(real_db, sizeof(real_db), "%s", podcast_db_path);
    snprintf(folder, sizeof(folder), "%s/check-podcast", data_dir);
    snprintf(show, sizeof(show), "%s/Oasis show", folder);
    snprintf(file, sizeof(file), "%s/Oasis episode 2%s", show, dot ? dot : ".flac");
    snprintf(hidden, sizeof(hidden), "%s/.Oasis episode 2%s", show, dot ? dot : ".flac");
    snprintf(db, sizeof(db), "%s/check-podcast.db", data_dir);
    snprintf(journal, sizeof(journal), "%s-journal", db);
    mkdir(folder, 0755);
    mkdir(show, 0755);
    bool made = track && copy_file(track, file);
    sqlite3_close(podcast_db);
    podcast_db = NULL;
    unlink(db);
    snprintf(podcast_root, sizeof(podcast_root), "%.590s", folder);
    snprintf(podcast_db_path, sizeof(podcast_db_path), "%.590s", db);
    bool opened = sqlite3_open(db, &podcast_db) == SQLITE_OK && podcast_schema(podcast_db);
    int first = made && opened ? podcast_pass() : 0;
    podcast_load();
    int shows = podcast_list(LIST_SHOWS, -1, NULL), episodes = episode_count();
    int s = shows == 1 ? shows_sorted.ids[0] : -1, e = episodes == 1 ? episodes_latest.ids[0] : -1;
    EpisodeInfo fresh = {0}, kept = {0}, back = {0}, heard = {0};
    bool ok = made && first == 1 && s >= 0 && e >= 0 && !strcmp(shows_table.rows[s].title, "Oasis show") &&
              episode_info(e, &fresh) && !fresh.started && !fresh.played && fresh.date > 0;
    int second = -1, gone = -1;
    if (ok) {
        episode_rows[e].left_at = 120;
        episode_rows[e].length = 600;
        episode_save(e);
        podcast_load();
        ok = episode_info(e, &kept) && kept.started && kept.left_at == 120 && kept.length == 600 &&
             podcast_list(LIST_EPISODES_STARTED, -1, NULL) == 1;
        second = podcast_pass(); /* nothing new: no file opened again */
        ok = ok && second == 0;
        rename(file, hidden);
        podcast_pass();
        podcast_load();
        gone = episode_count();
        ok = ok && gone == 0;
        rename(hidden, file);
        podcast_pass();
        podcast_load();
        ok = ok && episode_count() == 1 && episode_info(e, &back) && back.left_at == 120; /* its place, returned */
        episode_mark(e, true);
        podcast_load();
        ok = ok && episode_info(e, &heard) && heard.played && !heard.left_at;
    }
    /* Deleted from the player (D280), as its sheet does it: the file off the card by Files' own delete, its row gone
     * with its place, and a pass after it finding nothing to bring back. */
    int deleted = -1, rows = -1, after = -1;
    char path[800] = "";
    if (ok) {
        episode_rows[e].left_at = 300;
        episode_save(e);
        ok = episode_path(e, path, sizeof(path)) && !strcmp(path, file) && files_podcast(path) && files_delete(path);
        deleted = podcast_files_changed(path, NULL);
        sqlite3_stmt *q = NULL;
        if (sqlite3_prepare_v2(podcast_db, "SELECT COUNT(*) FROM EPISODES", -1, &q, NULL) == SQLITE_OK &&
            sqlite3_step(q) == SQLITE_ROW)
            rows = sqlite3_column_int(q, 0);
        sqlite3_finalize(q);
        after = podcast_pass();
        podcast_load();
        ok = ok && deleted == 1 && rows == 0 && after == 0 && episode_count() == 0 &&
             podcast_list(LIST_SHOWS, -1, NULL) == 0 && podcast_list(LIST_EPISODES_STARTED, -1, NULL) == 0;
    }
    printf("OASIS_PODCASTS_CHECK copied=%d shows=%d episodes=%d first=%d left_at=%d second=%d gone=%d back=%d played=%d"
           " deleted=%d rows=%d after=%d\n",
           made, shows, episodes, first, kept.left_at, second, gone, back.left_at, heard.played, deleted, rows, after);
    if (ok)
        ok = podcasts_video_selftest(show) && podcasts_numbered_selftest(show);
    sqlite3_close(podcast_db);
    podcast_db = NULL;
    unlink(db);
    unlink(journal);
    unlink(file);
    rmdir(show);
    rmdir(folder);
    snprintf(podcast_root, sizeof(podcast_root), "%s", real_root);
    snprintf(podcast_db_path, sizeof(podcast_db_path), "%s", real_db);
    if (sqlite3_open(podcast_db_path, &podcast_db) != SQLITE_OK || !podcast_schema(podcast_db)) {
        sqlite3_close(podcast_db);
        podcast_db = NULL;
    }
    podcast_load();
    return ok;
}


static uint32_t ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
static void track_end(void *user) {
    (void)user;
    /* A controller's track (DLNA): its queue is its own, told the track is done (wireless.h). */
    if (device_state_take_completion() && !oasis_wireless_track_ended())
        device_state_advance_auto(NULL, 0);
}
static void track_end_hook(void) { gui_post(track_end, NULL); }
/* A track of a cue sheet is told by the file the sheet names. */
static bool file_mqa(const char *path) {
    char sheet[512];
    if (!cue_split_path(path, sheet, sizeof(sheet)))
        return tag_mqa(path);
    cue_sheet_t *s = malloc(sizeof(*s));
    bool told = s && cue_parse(sheet, s) && tag_mqa(s->audio_path);
    free(s);
    return told;
}
static bool poll_state(unsigned left) {
    (void)left;
    scan_poll();
    if (search_restart && !search_running && !search_finished) { /* after the page has the last results */
        search_restart = false;
        search_start();
    }
    uint32_t t = ms();
    if (state_at && t - state_at < 200)
        return false;
    state_at = t;
    device_state_get(&state);
    bool changed = state.status != state_status || strcmp(state.current_file, state_file);
    /* Line out ends when its jack changes (D193): the engine's check, once a second, as SonixOS's status bar
     * makes it. */
    static uint32_t lineout_at;
    if (lineout_is_active() && t - lineout_at >= 1000) {
        lineout_at = t;
        if (usbaudio_active()) /* gone out by USB-C since: there is no jack to drive (D384) */
            lineout_set(false);
        else
            lineout_check_jack();
    }
    /* A book: noted as it plays, at once when it stops or pauses (D67). */
    book_note(state.status != state_status && state.status != AUDIO_STATUS_PLAYING);
    if (strcmp(state.current_file, state_file)) {
        episode_changed(state.current_file);
        if (books_open) /* books and episodes at their own speeds, music at its own */
            audio_set_speed(audiobook_is_playing() ? book_speed / 1000.0
                            : episode_now >= 0     ? episode_speed / 1000.0
                                                   : 1.0);
        books_serial++;
        snprintf(state_file, sizeof(state_file), "%s", state.current_file);
        state_mqa = file_mqa(state_file); /* with the title, as the track changes: never the next one's */
        now = state_file[0] ? track_id(state_file, state.metadata.has_tags ? state.metadata.title : NULL,
                                       state.metadata.has_tags ? state.metadata.artist : NULL)
                            : -1;
    }
    episode_note(state.status != state_status && state.status != AUDIO_STATUS_PLAYING); /* D68 */
    state_status = state.status;
#ifdef DEVICE_STATE_HAS_ALBUMS_IN_ORDER
    if (!changed && state_status == AUDIO_STATUS_PLAYING) /* D450: the next album found before this one ends, so it follows without a gap */
        device_state_in_order_ahead(state.progress_current_secs, state.progress_total_secs);
#endif
    return changed;
}
static bool playing(void) { return state_status == AUDIO_STATUS_PLAYING; }
static void now_artist(char *out, size_t size) {
    const char *shown = state.metadata.has_tags ? metadata_shown_artist(&state.metadata) : "";
    snprintf(out, size, "%s", shown ? shown : "");
}
static int now_track(void) { return now; }
/* Until a new track's length is known, the position is still the last track's. */
static int elapsed(void) { return state_file[0] && state.progress_total_secs > 0 ? (int)state.progress_current_secs : 0; }
static int duration(void) { return state_file[0] ? (int)state.progress_total_secs : 0; }
static void format(char *out, size_t size) {
    out[0] = 0;
    if (!state_file[0])
        return;
    char codec[32] = "";
    audio_get_stream_codec(codec, sizeof(codec));
    for (char *c = codec; *c; c++)
        if (*c >= 'a' && *c <= 'z')
            *c = (char)(*c - 32);
    int dsd = audio_get_dsd_multiple(), bits = audio_get_stream_bits(), rate = state.stream_sample_rate;
    if (dsd > 0) {
        snprintf(out, size, "DSD%d", dsd); /* 64, 128 or 256 as the engine has it, not times 64 again */
        return;
    }
    if (rate <= 0)
        return; /* The rate comes last: all of it together, not a piece and then the rest (D128). */
    char depth[16] = "", speed[24];
    if (bits > 0)
        snprintf(depth, sizeof(depth), "%s%d-bit", codec[0] ? " · " : "", bits);
    if (rate % 1000)
        snprintf(speed, sizeof(speed), "%s%d.%d kHz", codec[0] || bits > 0 ? " · " : "", rate / 1000, rate % 1000 / 100);
    else
        snprintf(speed, sizeof(speed), "%s%d kHz", codec[0] || bits > 0 ? " · " : "", rate / 1000);
    snprintf(out, size, "%s%s%s", codec, depth, speed);
}
static bool now_mqa(void) { return state_mqa; }
static void refresh_soon(void) { state_at = 0; }
static void playing_from(char *kind, size_t kind_size, char *title, size_t title_size) {
    library_index_spec_t spec;
    memset(&spec, 0, sizeof(spec));
    const char *k = "Queue", *t = "Your mix";
    char name[256] = "";
    if (playlist_is_library_backed() && playlist_library_spec(&spec) && spec.valid) {
        if (spec.kind == LIBRARY_LIST_PLAYLIST) {
            k = "Playlist";
            t = spec.value;
        } else if (spec.kind == LIBRARY_LIST_FAVOURITES) {
            k = "Favorites";
            t = "Your favorites";
        } else if (spec.filter == LIBRARY_FILTER_ALBUM) {
            k = "Album";
            library_album_title(spec.value, name, sizeof(name));
            t = name;
        } else if (spec.filter == LIBRARY_FILTER_ALBUM_ARTIST || spec.filter == LIBRARY_FILTER_ARTIST) {
            k = "Artist";
            t = spec.value;
        } else if (spec.kind == LIBRARY_LIST_TRACKS && spec.filter == LIBRARY_FILTER_NONE) {
            k = "Library";
            t = "All tracks";
        }
    }
    snprintf(kind, kind_size, "%s", k);
    snprintf(title, title_size, "%s", t);
}
/* Sonix keeps shuffle and repeat as one mode. */
static void modes(bool *shuffle, int *repeat) {
    playback_mode_t m = playlist_get_mode();
    *shuffle = m == PLAYBACK_MODE_SHUFFLE || m == PLAYBACK_MODE_SHUFFLE_REPEAT;
    *repeat = m == PLAYBACK_MODE_REPEAT_ONE                                         ? REPEAT_ONE
              : m == PLAYBACK_MODE_REPEAT_ALL || m == PLAYBACK_MODE_SHUFFLE_REPEAT ? REPEAT_ALL
                                                                                   : REPEAT_OFF;
}
static void set_modes(bool shuffle, int repeat) {
    playback_mode_t m = repeat == REPEAT_ONE ? PLAYBACK_MODE_REPEAT_ONE
                        : shuffle            ? (repeat == REPEAT_ALL ? PLAYBACK_MODE_SHUFFLE_REPEAT : PLAYBACK_MODE_SHUFFLE)
                                             : (repeat == REPEAT_ALL ? PLAYBACK_MODE_REPEAT_ALL : PLAYBACK_MODE_NORMAL);
    playlist_set_mode(m);
    device_state_queue_changed();
}
/* In DAC mode the computer is what plays (D56): one output, one writer. */
static bool dac_owns_output(void) {
    if (!usbdac_is_active())
        return false;
    gui_notify_popup("Stop DAC mode to play here");
    return true;
}
static bool play(Item item, int index);
static bool play_list(ListKind kind, int owner, int position) {
    if (dac_owns_output())
        return false;
    if (kind == LIST_HISTORY) {
        int track = history_at(position);
        return track >= 0 && play((Item){ITEM_TRACK, track}, 0);
    }
    if (kind == LIST_PLAYLISTS || kind == LIST_SEARCH_ARTISTS || kind == LIST_SEARCH_ALBUMS ||
        kind == LIST_SEARCH_PLAYLISTS)
        return false;
    List *l = list_get(kind, owner);
    if (!l->ix || position < 0 || position >= l->count)
        return false;
    library_index_t *clone = library_index_clone(l->ix);
    bool ok = clone && device_state_play_index(clone, position);
#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
    /* D407: an album's queue says which album it is, as Sonix's own pages say it, so Shuffle albums can go on from it.
     * Every other queue starts with none (playlist_clear). */
    Row *album = kind == LIST_ALBUM_TRACKS ? row(&albums_table, owner) : NULL;
    if (ok && album)
        playlist_set_album(album->key);
#endif
    refresh_soon();
    return ok;
}
static bool play(Item item, int index) {
    if (dac_owns_output())
        return false;
    switch (item.type) {
    case ITEM_ALBUM:
        return play_list(LIST_ALBUM_TRACKS, item.id, index);
    case ITEM_PLAYLIST:
        return play_list(LIST_PLAYLIST_TRACKS, item.id, index);
    case ITEM_ARTIST: {
        library_index_t *ix = open_index(LIST_ARTIST_TRACKS, item.id); /* a guest's too (D447) */
        bool ok = ix && device_state_play_index(ix, index);
#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
        /* D407: an artist's albums one after another end on the last of them, which Shuffle albums goes on from. */
        char last[512];
        int t, a;
        Row *album;
        if (ok && playlist_path_at(playlist_count() - 1, last, sizeof(last)) && (t = track_id(last, NULL, NULL)) >= 0 &&
            (a = track_album(t)) >= 0 && (album = row(&albums_table, a)))
            playlist_set_album(album->key);
#endif
        refresh_soon();
        return ok;
    }
    case ITEM_TRACK: {
        Row *r = row(&tracks_table, item.id);
        if (!r)
            return false;
        const char *one[] = {r->path};
        device_state_play_list(one, 1, 0);
        refresh_soon();
        return true;
    }
    case ITEM_BOOK:
        return book_play(item.id, -1);
    case ITEM_EPISODE:
        return episode_play(item.id);
    case ITEM_SHOW:
        return false;
    }
    return false;
}
/* Play a random album (D407): the engine's own, which keeps the list for the albums after it while Shuffle albums is on
 * (device_state_play_random_album). The list as its page has it: an artist's albums as album artist, else those their
 * tracks are on; a genre's. */
static bool play_random_album(ListKind kind, int owner) {
#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
    if (dac_owns_output())
        return false;
    library_filter_t filter = LIBRARY_FILTER_NONE;
    const char *value = NULL;
    Row *r = NULL;
    if (kind == LIST_GENRE_ALBUMS && (r = row(&genres_table, owner)))
        filter = LIBRARY_FILTER_GENRE;
    else if (kind == LIST_ALBUMS && owner >= 0 && (r = row(&artists_table, owner)))
        filter = LIBRARY_FILTER_ALBUM_ARTIST;
    else if (kind != LIST_ALBUMS || owner >= 0)
        return false;
    value = r ? r->key : NULL;
    library_index_t *ix = library_index_open(LIBRARY_LIST_ALBUMS, filter, value, LIBRARY_ORDER_DEFAULT, false);
    int count = library_index_count(ix);
    library_index_close(ix);
    if (count <= 0 && filter == LIBRARY_FILTER_ALBUM_ARTIST) { /* a guest on others' records, as open_index has it */
        filter = LIBRARY_FILTER_ARTIST;
        ix = library_index_open(LIBRARY_LIST_ALBUMS, filter, value, LIBRARY_ORDER_DEFAULT, false);
        count = library_index_count(ix);
        library_index_close(ix);
    }
    if (count <= 0)
        return false;
    /* Never the album playing: the engine keeps out the one the queue says it is, so a queue that says none (a
     * playlist, a track) is told the album of its track for the pick, and keeps its own word if nothing starts. */
    char kept[256];
    snprintf(kept, sizeof(kept), "%s", playlist_album());
    Row *playing = now >= 0 ? row(&albums_table, track_album(now)) : NULL;
    if (!kept[0] && playing)
        playlist_set_album(playing->key);
    bool shuffle;
    int repeat;
    modes(&shuffle, &repeat);
    if (shuffle) /* from its first track, in order: Shuffle off, repeat as it was */
        set_modes(false, repeat);
    bool ok = device_state_play_random_album(filter, value);
    if (!ok)
        playlist_set_album(kept);
    refresh_soon();
    return ok;
#else
    (void)kind;
    (void)owner;
    return false;
#endif
}
static bool toggle(void) {
    if (dac_owns_output())
        return false;
    /* A paused book plays again a few seconds back, unless the player stopped
     * it itself (the sleep timer, a chapter's end), as Sonix does. */
    if (books_open && audiobook_is_playing() && state_status != AUDIO_STATUS_PLAYING && book_rewind > 0 &&
        !audiobook_take_rewind_suppression() && state.progress_current_secs > 1) {
        double back = state.progress_current_secs - book_rewind;
        device_state_seek(back > 0 ? back : 0);
    } else if (episode_now >= 0 && state_status != AUDIO_STATUS_PLAYING && episode_rewind > 0 &&
               state.progress_current_secs > 1) { /* an episode likewise (D68) */
        double back = state.progress_current_secs - episode_rewind;
        device_state_seek(back > 0 ? back : 0);
    }
    bool any = state_file[0] || playlist_count() > 0;
    if (any)
        device_state_toggle_play_pause();
    refresh_soon();
    return any;
}
bool device_state_step_paused(int direction); /* src/device_state_oasis.inc (D128) */
#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
bool device_state_shuffle_back_ready(void); /* the same (D407) */
#endif
extern Model oasis;
/* Where the engine is now, not `state`, which is up to 200 ms old and may still be the last track's (D426). */
static bool previous_again(void) {
    double at = 0;
    audio_get_progress(&at, NULL);
    return at > 3.0;
}
static void step(int direction) {
    if (dac_owns_output())
        return;
    /* D426: more than 3 seconds in, Previous starts the track again, as on the other Oasis Core players; within them
     * it is the track before, or the album or folder before of Shuffle albums' run (D407). Paused it stays so, at the
     * beginning, or plays from there, as any skip does. */
    if (direction < 0 && previous_again()) {
        device_state_seek(0);
        if (!oasis.skip_stays_paused && audio_get_status() == AUDIO_STATUS_PAUSED)
            device_state_toggle_play_pause();
        refresh_soon();
        return;
    }
    bool stay = oasis.skip_stays_paused && state_status == AUDIO_STATUS_PAUSED;
    if (stay && device_state_step_paused(direction)) {
        refresh_soon();
        return;
    }
    if (direction > 0)
        device_state_next(NULL, 0);
    else
        device_state_prev(NULL, 0);
    if (stay && audio_get_status() == AUDIO_STATUS_PLAYING) /* onto another album: only the usual way can */
        device_state_toggle_play_pause();
    refresh_soon();
}
static void seek(int seconds) {
    device_state_seek(seconds);
    if (books_open && audiobook_is_playing())
        audiobook_note_position(seconds, state.progress_total_secs, true);
    if (episode_now >= 0) { /* its place written, and kept from the old one's last report */
        episode_rows[episode_now].left_at = seconds > 10 ? seconds : 0;
        started_stale = true;
        episode_expect = 0;
        episode_save(episode_now);
    }
    refresh_soon();
}
/* The tracks_table an item stands for, at most `max`, in their own order. */
static int item_paths(Item item, char **out, int max) {
    if (item.type == ITEM_EPISODE) {
        Row *r = row(&episodes_table, item.id);
        if (!r)
            return 0;
        out[0] = copy(r->key);
        return 1;
    }
    if (item.type == ITEM_SHOW || item.type == ITEM_BOOK || item.type == ITEM_GENRE) /* a genre's number is no playlist's (D475) */
        return 0;
    if (item.type == ITEM_TRACK) {
        Row *r = row(&tracks_table, item.id);
        if (!r)
            return 0;
        out[0] = copy(r->path);
        return 1;
    }
    ListKind kind = item.type == ITEM_ALBUM ? LIST_ALBUM_TRACKS : LIST_PLAYLIST_TRACKS;
    if (item.type == ITEM_ARTIST) {
        /* An artist: each record in turn, newest first like the artist page. */
        int n = 0;
        for (int a = 0, album; n < max && (album = at(LIST_ALBUMS, item.id, a)) >= 0; a++)
            n += item_paths((Item){ITEM_ALBUM, album}, out + n, max - n);
        return n;
    }
    int n = 0;
    for (int i = 0, t; n < max && (t = at(kind, item.id, i)) >= 0; i++)
        out[n++] = copy(tracks_table.rows[t].path);
    return n;
}
#define ENQUEUE_MAX 500
/* One item as far as ENQUEUE_MAX tracks; a selection (D155), or files by path (D497), as far as a playlist can be added to. */
static int enqueue_all(const Item *items, const char *const *files, int count, bool next) {
    int max = files || count > 1 ? PLAYLIST_ADD_MAX : ENQUEUE_MAX;
    char **paths = calloc((size_t)max, sizeof(char *));
    if (!paths)
        return 0;
    if (!playlist_count() && dac_owns_output()) { /* the first would be loaded, the decoder started (D400) */
        free(paths);
        return 0;
    }
    int n = files ? files_paths(files, count, paths, max) : items_paths(items, count, paths, max), added = 0;
    if (!playlist_count() && n) {
        /* Nothing queued yet: the selection becomes the queue, paused at its start. */
        device_state_play_list((const char *const *)paths, n, 0);
        device_state_toggle_play_pause();
        added = n;
    } else if (next) {
        /* The first straight after the track playing, whatever Play next added before, each of the rest after the one
         * before (D484). Not playlist_insert_next, whose own chain would keep the order pressed. */
        int place = playlist_current_index() + 1;
        for (int i = 0; i < n; i++)
            added += playlist_insert_at(paths[i], place + added);
    } else /* not playlist_enqueue, which plays them next unless SonixOS's own setting says the end (D422) */
        for (int i = 0; i < n; i++)
            added += playlist_insert_at(paths[i], INT_MAX);
    for (int i = 0; i < n; i++)
        free(paths[i]);
    free(paths);
    device_state_queue_changed();
    refresh_soon();
    return added;
}
static int enqueue_items(const Item *items, int count, bool next) { return enqueue_all(items, NULL, count, next); }
static int files_enqueue(const char *const *paths, int count, bool next) { return enqueue_all(NULL, paths, count, next); }
static int add_to_queue(Item item, bool next) { return enqueue_items(&item, 1, next); }
static bool play_items(const Item *items, int count) {
    if (dac_owns_output())
        return false;
    char **paths = calloc(PLAYLIST_ADD_MAX, sizeof(char *));
    if (!paths)
        return false;
    int n = items_paths(items, count, paths, PLAYLIST_ADD_MAX);
    if (n)
        device_state_play_list((const char *const *)paths, n, 0);
    for (int i = 0; i < n; i++)
        free(paths[i]);
    free(paths);
    refresh_soon();
    return n > 0;
}
static int queue_count(void) { return playlist_count(); }
static int queue_track(int index) {
    char path[512];
    return playlist_path_at(index, path, sizeof(path)) ? track_id(path, NULL, NULL) : -1;
}
static int queue_current(void) { return playlist_current_index(); }
static bool queue_select(int index) {
    if (dac_owns_output()) /* a Queue row is local playback too (D400) */
        return false;
    bool ok = device_state_play_queue_index(index);
    refresh_soon();
    return ok;
}
static void move_entry(int from, int to) {
    if (from >= 0 && to >= 0 && to < playlist_count() && playlist_move(from, to))
        device_state_queue_changed();
}
static int clear_upcoming(void) {
    int count = playlist_count(), current = playlist_current_index(), n = count - current - 1;
    if (current < 0 || n <= 0)
        return 0;
    int *gone = malloc((size_t)n * sizeof(int));
    if (!gone)
        return 0;
    for (int i = 0; i < n; i++)
        gone[i] = current + 1 + i;
    bool ok = playlist_remove(gone, n);
    free(gone);
    if (ok)
        device_state_queue_changed();
    refresh_soon();
    return ok ? n : 0;
}
static void remove_entry(int index) {
    if (playlist_remove(&index, 1))
        device_state_queue_changed();
    refresh_soon();
}
static void insert_entry(int track, int index) {
    Row *r = row(&tracks_table, track);
    if (r && r->key && index >= 0 && index <= playlist_count() && playlist_insert_at(r->key, index))
        device_state_queue_changed();
    refresh_soon();
}

/* ---- The queue between sessions. ---- */

#define QUEUE_PATHS_MAX 3000
typedef struct {
    char track[512];
    double position;
    bool query;
    library_index_spec_t spec;
    int entry; /* the query form: the current entry's place in the list */
    char **paths;
    int *slots; /* the query form: where each hand-added track sat */
    int count, current;
    bool custom;
} SavedQueue;
static void saved_queue_free(SavedQueue *q) {
    for (int i = 0; i < q->count; i++)
        free(q->paths[i]);
    free(q->paths);
    free(q->slots);
    q->paths = NULL;
    q->slots = NULL;
    q->count = 0;
}
static bool saved_queue_add(SavedQueue *q, const char *path, int slot) {
    if (q->count == QUEUE_PATHS_MAX || strchr(path, '\n'))
        return false;
    if (q->count % 64 == 0) {
        char **p = realloc(q->paths, (size_t)(q->count + 64) * sizeof(char *));
        int *s = p ? realloc(q->slots, (size_t)(q->count + 64) * sizeof(int)) : NULL;
        if (p)
            q->paths = p;
        if (!p || !s)
            return false;
        q->slots = s;
    }
    q->paths[q->count] = copy(path);
    q->slots[q->count++] = slot;
    return true;
}
static bool saved_queue_write(const SavedQueue *q, const char *file) {
    char tmp[620];
    snprintf(tmp, sizeof(tmp), "%s.part", file);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return false;
    fprintf(f, "version=1\ntrack=%s\nposition=%.1f\n", q->track, q->position);
    if (q->query && !strchr(q->spec.value, '\n'))
        fprintf(f, "query=%d %d %d %d %d\nvalue=%s\n", (int)q->spec.kind, (int)q->spec.filter, (int)q->spec.order,
                q->spec.desc, q->entry, q->spec.value);
    else
        fprintf(f, "current=%d\ncustom=%d\n", q->current, q->custom);
    for (int i = 0; i < q->count; i++)
        if (q->query)
            fprintf(f, "extra=%d %s\n", q->slots[i], q->paths[i]);
        else
            fprintf(f, "path=%s\n", q->paths[i]);
    bool ok = !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok;
    if (!ok || rename(tmp, file)) {
        unlink(tmp);
        return false;
    }
    return true;
}
static bool saved_queue_read(SavedQueue *q, const char *file) {
    memset(q, 0, sizeof(*q));
    FILE *f = fopen(file, "r");
    if (!f)
        return false;
    char line[700];
    bool version = false;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        char *v = strchr(line, '=');
        if (!v)
            continue;
        *v++ = 0;
        int a, b, c, d, e;
        if (!strcmp(line, "version"))
            version = !strcmp(v, "1");
        else if (!strcmp(line, "track"))
            snprintf(q->track, sizeof(q->track), "%s", v);
        else if (!strcmp(line, "position"))
            q->position = atof(v);
        else if (!strcmp(line, "query") && sscanf(v, "%d %d %d %d %d", &a, &b, &c, &d, &e) == 5) {
            q->query = q->spec.valid = true;
            q->spec.kind = (library_list_t)a;
            q->spec.filter = (library_filter_t)b;
            q->spec.order = (library_order_t)c;
            q->spec.desc = d != 0;
            q->entry = e;
        } else if (!strcmp(line, "value"))
            snprintf(q->spec.value, sizeof(q->spec.value), "%s", v);
        else if (!strcmp(line, "current"))
            q->current = atoi(v);
        else if (!strcmp(line, "custom"))
            q->custom = atoi(v) != 0;
        else if (!strcmp(line, "extra")) {
            char *path = strchr(v, ' ');
            if (path)
                saved_queue_add(q, path + 1, atoi(v));
        } else if (!strcmp(line, "path"))
            saved_queue_add(q, v, -1);
    }
    fclose(f);
    if (!version || !q->track[0]) {
        saved_queue_free(q);
        return false;
    }
    return true;
}
static char queue_saved_key[700];
/* The queue as it stands, in the shape Sonix's own save uses (device_state.c,
 * queue_persist): a library list as its query plus the tracks added to it by
 * hand, anything else as its paths. Written only when the track, the place in
 * it (to the 5 seconds) or the queue itself changed. */
bool lib_sonix_save_queue(const char *file) {
    device_state_t st;
    device_state_get(&st);
    if (books_open && audiobook_is_playing() && st.current_file[0]) /* standby, the end: the book's place first */
        audiobook_note_position(st.progress_current_secs, st.progress_total_secs, true);
    if (episode_now >= 0)
        episode_save(episode_now);
    int count = playlist_count(), current = playlist_current_index();
    if (!st.current_file[0] || count <= 0 || current < 0)
        return false;
    char key[700];
    snprintf(key, sizeof(key), "%s|%d|%u", st.current_file, (int)(st.progress_current_secs / 5),
             playlist_revision());
    if (!strcmp(key, queue_saved_key))
        return true;
    SavedQueue q = {.position = st.progress_current_secs, .current = current, .custom = playlist_is_custom()};
    snprintf(q.track, sizeof(q.track), "%s", st.current_file);
    if (playlist_is_library_backed() && playlist_library_spec(&q.spec) && q.spec.valid) {
        q.query = true;
        q.entry = (int)playlist_current_entry();
        int extra = playlist_appended_count();
        int *slots = extra > 0 ? calloc((size_t)extra, sizeof(int)) : NULL;
        if (slots)
            playlist_appended_slots(slots, extra);
        for (int i = 0; slots && i < extra; i++) {
            char path[512];
            if (playlist_appended_at(i, path, sizeof(path)))
                saved_queue_add(&q, path, slots[i]);
        }
        free(slots);
    } else
        for (int i = 0; i < count && i < QUEUE_PATHS_MAX; i++) {
            char path[512];
            if (playlist_path_at(i, path, sizeof(path)))
                saved_queue_add(&q, path, -1);
        }
    bool ok = saved_queue_write(&q, file);
    saved_queue_free(&q);
    if (ok)
        snprintf(queue_saved_key, sizeof(queue_saved_key), "%s", key);
    return ok;
}
/* Sonix's boot restore (main.c, restore_saved_track), from Oasis's file. */
bool lib_sonix_restore_queue(const char *file) {
    SavedQueue q;
    if (!saved_queue_read(&q, file))
        return false;
    if (!play_setting(PLAY_RESUME)) /* D168: the track again, from its top */
        q.position = 0;
    bool ok = false;
    /* The songs of a second card that is out, which would stop it where they are reached (D411). */
    int kept = 0, before = 0;
    for (int i = 0; i < q.count; i++) {
        char file_of[700];
        const char *mark = strstr(q.paths[i], "?track=");
        snprintf(file_of, sizeof(file_of), "%.*s", mark ? (int)(mark - q.paths[i]) : (int)strlen(q.paths[i]), q.paths[i]);
        if (on_second_card(q.paths[i]) && access(file_of, F_OK)) {
            before += i < q.current;
            free(q.paths[i]);
            continue;
        }
        q.paths[kept] = q.paths[i];
        q.slots[kept++] = q.slots[i];
    }
    q.count = kept;
    q.current -= before;
    if (access(q.track, R_OK) == 0) {
        if (q.query) {
            library_index_t *ix = library_index_open(q.spec.kind, q.spec.filter, q.spec.value, q.spec.order, q.spec.desc);
            if (library_index_count(ix) > 0) {
                device_state_restore_index(ix, q.entry, (const char *const *)q.paths, q.slots, q.count, q.track,
                                           q.position);
                ok = true;
            } else
                library_index_close(ix);
        }
        if (!ok && !q.query && q.count > 0) {
            device_state_restore_list((const char *const *)q.paths, q.count, q.current, q.custom, q.track, q.position);
            ok = true;
        }
        if (!ok) {
            device_state_restore_file(q.track, q.position);
            ok = true;
        }
    }
    saved_queue_free(&q);
    if (ok)
        refresh_soon();
    return ok;
}
/* The file's round trip, both forms, without touching the output. */
/* The counts since the last call, and a fresh start. */
void lib_sonix_perf(char *out, size_t size) {
    pthread_mutex_lock(&cover_lock);
    /* In tenths of a millisecond, which the PC's runs need (D308); ahead= and waited=: the windows read ahead (D312). */
    snprintf(out, size, "windows=%u/%.1fms opens=%u/%.1fms albums=%u/%.1fms covers=%u/%.1fms moving=%u ahead=%u waited=%u/%.1fms packed=%u/%.1fms",
             perf.windows, perf.window_us / 1000.0, perf.opens, perf.open_us / 1000.0, perf.albums, perf.album_us / 1000.0,
             perf.covers, perf.cover_us / 1000.0, perf.covers_moving, perf.ahead, perf.ahead_waits, perf.ahead_wait_us / 1000.0,
             perf.packs, perf.pack_us / 1000.0);
    memset(&perf, 0, sizeof(perf));
    pthread_mutex_unlock(&cover_lock);
}
/* The same in microseconds, for the check's timed pages: a PC runs these a hundred times faster than a player. */
void lib_sonix_perf_us(char *out, size_t size) {
    pthread_mutex_lock(&cover_lock);
    snprintf(out, size, "windows=%u/%lluus opens=%u/%lluus albums=%u/%lluus", perf.windows,
             (unsigned long long)perf.window_us, perf.opens, (unsigned long long)perf.open_us, perf.albums,
             (unsigned long long)perf.album_us);
    memset(&perf, 0, sizeof(perf));
    pthread_mutex_unlock(&cover_lock);
}
/* The windows read ahead give the rows a read here gives (the check, D312): All tracks stepped down 240 rows a row at a
 * time, as a scroll asks for them, then back up from the end, each row's id against its window read on this thread. */
bool lib_sonix_ahead_selftest(void) {
    List *l = list_get(LIST_TRACKS, -1);
    int n = l->count < 240 ? l->count : 240, wrong = 0;
    unsigned before = perf.ahead, waits = perf.ahead_waits;
    if (n <= 2 * WINDOW || !l->ix) { /* a small card: no window to read ahead */
        printf("OASIS_AHEAD skipped: %d tracks\n", l->count);
        return true;
    }
    int *ids = malloc((size_t)n * sizeof(int));
    if (!ids)
        return false;
    for (int way = 0; way < 2; way++) {
        for (int k = 0; k < n; k++) {
            int p = way ? n - 1 - k : k;
            ids[p] = at(LIST_TRACKS, -1, p);
            usleep(1000); /* a row a frame or so: the worker has its turn */
        }
        List one = *list_get(LIST_TRACKS, -1);
        for (int base = 0; base < n; base += WINDOW) {
            one.filled = 0;
            one.base = base;
            Fill f = {&one};
            library_index_window(one.ix, base, WINDOW, fill_row, &f);
            for (int i = 0; i < one.filled && base + i < n; i++)
                wrong += one.ids[i] != ids[base + i];
        }
    }
    free(ids);
    unsigned took = perf.ahead - before;
    printf("OASIS_AHEAD rows=%d each_way taken=%u waited=%u wrong=%d\n", n, took, perf.ahead_waits - waits, wrong);
    return !wrong && took > 0;
}
/* Now Playing's cover at `size` for a few albums, made twice each on this thread as the covers' thread makes it: the
 * first time, and again as at a later track change, once memory has let it go (the check; D308). */
void lib_sonix_cover_check(int size, int albums) {
    uint64_t first = 0, again = 0;
    int made = 0;
    for (int k = 0; k < albums && k < count(LIST_ALBUMS, -1); k++) {
        const char *path = album_path(at(LIST_ALBUMS, -1, k));
        cover_image_t image;
        if (!path)
            continue;
        uint64_t t0 = perf_now();
        pthread_mutex_lock(&decode_lock);
        bool ok = load_cover(path, size, &image);
        pthread_mutex_unlock(&decode_lock);
        uint64_t t1 = perf_now();
        if (!ok)
            continue;
        cover_free(&image);
        pthread_mutex_lock(&decode_lock);
        ok = load_cover(path, size, &image);
        pthread_mutex_unlock(&decode_lock);
        uint64_t t2 = perf_now();
        if (ok)
            cover_free(&image);
        first += t1 - t0;
        again += t2 - t1;
        made++;
    }
    printf("OASIS_NOW_COVER size=%d albums=%d first_us=%llu again_us=%llu\n", size, made,
           (unsigned long long)(made ? first / (unsigned)made : 0), (unsigned long long)(made ? again / (unsigned)made : 0));
}
bool lib_sonix_queue_selftest(const char *file) {
    SavedQueue a = {.position = 83.5, .query = true, .entry = 7};
    snprintf(a.track, sizeof(a.track), "/mnt/sd_0/Music/a b=c.flac");
    a.spec = (library_index_spec_t){.valid = true, .kind = LIBRARY_LIST_TRACKS, .filter = LIBRARY_FILTER_ALBUM,
                                    .order = LIBRARY_ORDER_DEFAULT};
    snprintf(a.spec.value, sizeof(a.spec.value), "Album\x1fkey 1");
    saved_queue_add(&a, "/mnt/sd_0/x y.flac", 3);
    SavedQueue b;
    bool ok = saved_queue_write(&a, file) && saved_queue_read(&b, file) && b.query && b.entry == 7 &&
              !strcmp(b.track, a.track) && !strcmp(b.spec.value, a.spec.value) && b.spec.filter == a.spec.filter &&
              b.count == 1 && b.slots[0] == 3 && !strcmp(b.paths[0], "/mnt/sd_0/x y.flac") && b.position > 83.4;
    saved_queue_free(&b);
    saved_queue_free(&a);
    SavedQueue c = {.position = 1, .current = 1, .custom = true};
    snprintf(c.track, sizeof(c.track), "/t.flac");
    saved_queue_add(&c, "/p0.flac", -1);
    saved_queue_add(&c, "/p1.flac", -1);
    ok = ok && saved_queue_write(&c, file) && saved_queue_read(&b, file) && !b.query && b.count == 2 &&
         b.current == 1 && b.custom && !strcmp(b.paths[1], "/p1.flac");
    saved_queue_free(&b);
    saved_queue_free(&c);
    unlink(file);
    return ok;
}

/* ---- Start: settings, library, output, in the order Sonix's main uses. ---- */

static bool copy_file(const char *from, const char *to) {
    int in = open(from, O_RDONLY | O_CLOEXEC);
    if (in < 0)
        return false;
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s.part", to);
    int out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    bool ok = out >= 0;
    char buf[64 * 1024];
    ssize_t n;
    while (ok && (n = read(in, buf, sizeof(buf))) > 0)
        ok = write(out, buf, (size_t)n) == n;
    ok = ok && n == 0;
    close(in);
    if (out >= 0)
        ok = !fsync(out) && !close(out) && ok;
    ok = ok && !rename(tmp, to);
    if (!ok)
        unlink(tmp);
    return ok;
}
int lib_sonix_start_volume;
static int sonix_level = -1;
/* The end of a session: the output closed, and set to the level Sonix itself
 * believes it is at, so its next step on the wheel is a step and not a jump. */
void lib_sonix_close(void) {
    /* Covers being made stop after the one in hand (D281): the card may be going, and nothing then says they are being
     * made. The note of what was made is written only by a pass that went to the end, so the next start goes on. */
    art_closing = true;
    for (int i = 0; i < 100 && (art_working || flow_reading); i++) /* and Sleeves' reader, the same way (D418) */
        usleep(10000);
    /* A scan under way winds up at its next file rather than being cut off mid-write (D60). */
    count_end();
    library_scan_stop();
    audiobookdb_scan_stop();
    podcast_cancel = true;
    for (int i = 0; i < 300 && (library_scan_running() || audiobookdb_scan_running() || podcast_running); i++)
        usleep(10000);
    book_note(true);
    if (episode_now >= 0)
        episode_save(episode_now);
    for (int i = 0; i < 200 && episode_writing; i++)
        usleep(10000);
    sqlite3_close(podcast_db);
    podcast_db = NULL;
    if (books_open) /* writes a checkpoint still waiting */
        audiobookdb_close();
    audio_stop();
    for (int i = 0; i < 200 && audio_device_is_open(); i++)
        usleep(10000);
    if (audio_device_is_open())
        fprintf(stderr, "oasis: the output is still open at the end of the session\n");
    if (sonix_level >= 0 && !lib_sonix_kept_config)
        set_volume_percent(sonix_level);
    printf("OASIS_SESSION_OUTPUT closed=%d volume=%d\n", !audio_device_is_open(), get_volume_percent());
}
const char *lib_sonix_kept_config;
bool lib_sonix_new_setup;
/* Where Sonix's own words come from (Wi-Fi transfer's page, its messages): the image's LANG_DIR, or, where the image has
 * none, language/ beside the program. The M1 Plus's image carries no language files and its root is read-only, so there
 * they come from the card with Oasis, as its fonts do; without them the page was in Sonix's Italian (D227). */
static const char *sonix_lang_dir(void) {
    static char dir[300];
    if (!access(LANG_DIR "/English.ini", R_OK))
        return LANG_DIR;
    char self[256];
    ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
    char *slash = n > 0 ? (self[n] = '\0', strrchr(self, '/')) : NULL;
    if (slash) {
        *slash = '\0';
        snprintf(dir, sizeof(dir), "%s/language", self);
        if (!access(dir, R_OK)) {
            printf("OASIS_LANG Sonix's words from %s\n", dir);
            return dir;
        }
    }
    return LANG_DIR;
}
/* Settings and library, without the output: all a check needs, and safe
 * beside a running player. */
static bool open_library(const char *card_root, const char *data_dir) {
    mkdir(data_dir, 0755);
    char path[600], source[600];
    /* A fresh copy of the installed player's settings each session, so Oasis
     * starts from what Sonix had and never writes back to it. Alone, one copy,
     * then kept: the volume and the rest outlive a restart (D72). */
    snprintf(path, sizeof(path), "%s", lib_sonix_kept_config ? lib_sonix_kept_config : "");
    if (!path[0])
        snprintf(path, sizeof(path), "%s/config.ini", data_dir);
    if ((!lib_sonix_kept_config || access(path, R_OK)) && !copy_file(OASIS_DATA_ROOT "/device_config.ini", path))
        fprintf(stderr, "oasis: no Sonix settings to start from; defaults\n");
    config_init(path);
    if (lib_sonix_new_setup && lib_sonix_kept_config) { /* before anything is scanned, so it is filed once (D431) */
        organize_start();
        puts("OASIS_ORGANIZE a new setup: artists and genres split");
    }
    /* The folders at the card's root a scan reads, beside the settings, where the library looks
     * for them (none there: the whole card). Alone they are Oasis's own, chosen on its Library
     * page, and begin as SonixOS's list if it has one (D111). A guest copies SonixOS's each time. */
    if (lib_sonix_kept_config) {
        snprintf(path, sizeof(path), "%s", lib_sonix_kept_config);
        char *slash = strrchr(path, '/');
        if (slash) {
            snprintf(slash + 1, sizeof(path) - (size_t)(slash + 1 - path), "scan_folders.txt");
            if (access(path, F_OK) && !access(OASIS_DATA_ROOT "/scan_folders.txt", R_OK) && copy_file(OASIS_DATA_ROOT "/scan_folders.txt", path))
                puts("OASIS_SCAN_LIST begins as SonixOS's");
        }
    } else {
        snprintf(path, sizeof(path), "%s/scan_folders.txt", data_dir);
        if (access(OASIS_DATA_ROOT "/scan_folders.txt", R_OK) || !copy_file(OASIS_DATA_ROOT "/scan_folders.txt", path))
            unlink(path);
    }
    lang_init(sonix_lang_dir());
    sysinfo_load();
    cover_set_cache_dir(data_dir);
    playlists_init(card_root);
    playlist_set_card_root(card_root);
    library_set_skip_articles(config_get_int("player", "skip_articles", 1) != 0);
    pinyin_use(); /* before it is opened, or its keys would be written over at each start */
    /* The library: Oasis's own. Taken from Sonix's when it has none, which saves a first scan, and
     * never after: a run of SonixOS must not replace what Oasis has (D111), alone or as a guest (D245).
     * A guest used to take Sonix's when it was newer, so a rescan in Sonix reached it; on a card new to
     * the R3 Pro II, 2026-11-15, a check beside a SonixOS that had only just made its own, empty, put
     * that over the 5,442 tracks Oasis had scanned minutes before. */
    snprintf(source, sizeof(source), "%s/.local/library.db", card_root);
    snprintf(path, sizeof(path), "%s/library.db", data_dir);
    struct stat a, b;
    bool fresh = false;
    if (!stat(source, &a) && stat(path, &b)) {
        fresh = copy_file(source, path);
        if (!fresh)
            fprintf(stderr, "oasis: could not copy the library database: %s\n", strerror(errno));
    }
    /* A card from a player that mounts it somewhere else (D329): what it holds made this player's first. */
    uint64_t t0 = perf_now();
    int followed = card_paths_follow(card_root, data_dir);
    if (followed)
        printf("OASIS_CARD_PATHS %s rows=%d ms=%u\n", followed > 0 ? "followed" : "not followed", followed > 0 ? followed : 0,
               (unsigned)((perf_now() - t0) / 1000));
    /* The second card's songs: of the one that is in, or of none (D411). On every player, as the first card may come
     * from one with two slots. */
    t0 = perf_now();
    bool second_ok = !second_told || second_card_follow(path, SECOND_CARD_ROOT, second_root()[0] ? second_card : "", &second_now);
    if (!second_ok || second_now.came || second_now.set_aside)
        printf("OASIS_SECOND_CARD %s came=%d known=%d back=%d set-aside=%d ms=%u\n", second_ok ? "followed" : "not followed",
               second_now.came, second_now.known, second_now.back, second_now.set_aside, (unsigned)((perf_now() - t0) / 1000));
    if (!second_ok) /* the library still has another card's songs there: this one is not read into them */
        second_card[0] = 0;
    if (!library_open(path)) {
        fprintf(stderr, "oasis: cannot open %s\n", path);
        return false;
    }
#ifdef LIBRARY_HAS_SECOND_ROOT
    library_set_second_root(second_root());
    library_set_away_root(second_now.used ? SECOND_CARD_ROOT : "");
    playlists_set_away_root(second_now.used ? SECOND_CARD_ROOT : "");
#endif
    snprintf(library_file, sizeof(library_file), "%s", path);
    snprintf(thumbs_file, sizeof(thumbs_file), "%s/.local/thumbnails", data_dir); /* cover.c's THUMB_DB_SUBPATH */
    for (int i = 0; i < 2; i++) { /* D418; and in their own shape (D449) */
        snprintf(pack_files[i], sizeof(pack_files[i]), "%s/.local/sleeves%s", data_dir, i ? "-own" : "");
        snprintf(pack_indexes[i], sizeof(pack_indexes[i]), "%s/.local/sleeves%s-index", data_dir, i ? "-own" : "");
    }
    snprintf(favorites_path, sizeof(favorites_path), "%s/favorites.txt", data_dir);
    favorites_restore();
    {
        char ratings_file[620];
        snprintf(ratings_file, sizeof(ratings_file), "%s/ratings.txt", data_dir);
        ratings_load(ratings_file); /* D290 */
    }
    snprintf(playlists_log, sizeof(playlists_log), "%s/playlists.txt", data_dir);
    snprintf(info_path, sizeof(info_path), "%s/playlist-info.txt", data_dir);
    infos_load();
    playlist_art_open(data_dir); /* D267 */
    m3u_setup(data_dir); /* D154 */
    playlists_left();    /* D370 */
    pthread_t replay;
    m3u_replaying = fresh; /* before any look can be asked for (D162) */
    if (fresh && pthread_create(&replay, NULL, replay_worker, NULL) == 0)
        pthread_detach(replay);
    else
        m3u_replaying = false;
    pthread_t worker;
    if (pthread_create(&worker, NULL, cover_thread, NULL))
        return false;
    pthread_detach(worker);
    if (!pthread_create(&worker, NULL, soon_thread, NULL)) /* without it, no stand-ins */
        pthread_detach(worker);
    counts_start();
    podcasts_open(card_root, data_dir); /* D68 */
    /* Audiobooks (D67): Oasis's own index of the card's Audiobooks folder. */
    snprintf(path, sizeof(path), "%s/audiobooks.db", data_dir);
    books_open = audiobookdb_open(path);
    snprintf(books_root, sizeof(books_root), "%s/%s", card_root, AUDIOBOOKDB_FOLDER);
    /* Scans (D60): of the card this was opened on, told back through the listener. */
    snprintf(scan_card, sizeof(scan_card), "%s", card_root);
    library_set_update_listener(scan_told);
    tracks_now = library_track_count();
    lib = &lib_sonix;
    return true;
}
bool lib_sonix_probe(const char *card_root, const char *data_dir) {
    return open_library(card_root, data_dir);
}
/* Track lengths (D429): from the file's header, opened and closed without decoding; a WAV's by Oasis, as Sonix plays
 * one by a path of its own. Only with the screen lit, so that it never keeps the player from its sleep, and never while
 * the card or the output is someone else's or a scan has the library. The tracks on screen wait for a list to come to
 * rest; the rest of the library for the covers too. */
static int length_read(const char *path) {
    const char *dot = strrchr(path, '.');
    if (dot && !strcasecmp(dot, ".wav"))
        return wav_seconds(path);
    decode_format_t format = decode_detect_format(path);
    decoder_t *dec = format != DECODE_FORMAT_UNKNOWN ? decoder_open_info(path, format) : NULL;
    if (!dec) /* a kind Sonix does not play has none; one it plays may open the next time */
        return format == DECODE_FORMAT_UNKNOWN ? LENGTH_NONE : LENGTH_UNKNOWN;
    double rate = decoder_sample_rate(dec);
    uint64_t frames = decoder_total_pcm_frames(dec);
    decoder_close(dec);
    return rate > 0 && frames > 0 ? (int)((double)frames / rate + 0.5) : LENGTH_NONE;
}
static bool lengths_may(bool asked) {
    if (!oasis.track_lengths || oasis_screen_dark || oasis_card_lent || usbdac_is_active() || library_scan_running())
        return false;
    return asked ? (uint32_t)(perf_now() / 1000) - lib_list_moved_ms >= 250 : !art_waits();
}
static bool lengths_always(bool asked) {
    (void)asked;
    return true;
}
bool lib_sonix_lengths_selftest(const char *data_dir) {
    LengthsFrom all = {.read = length_read, .may_run = lengths_always, .scans = lib_sonix_scans_ended, .root = oasis_card_root()};
    if (!lengths_open(data_dir, library_file, &all))
        return false;
    uint64_t t0 = perf_now();
    while (lengths_step())
        ;
    uint64_t took = perf_now() - t0;
    int n = count(LIST_TRACKS, -1), known = 0, none = 0, unknown = 0, differ = 0;
    for (int i = 0; i < n; i++) {
        int track = at(LIST_TRACKS, -1, i), s = track_seconds(track);
        known += s > 0;
        none += s == 0;
        unknown += s < 0;
        if (i % 97 == 0) { /* as Track details has it */
            LibDetail d[LIB_DETAILS_MAX];
            char says[16];
            snprintf(says, sizeof(says), "%d:%02d", s / 60, s % 60);
            for (int k = 0, m = track_details(track, d, LIB_DETAILS_MAX); k < m; k++)
                if (!strcmp(d[k].name, "Length"))
                    differ += strcmp(d[k].value, says) != 0;
        }
    }
    printf("OASIS_LENGTHS tracks=%d known=%d none=%d unknown=%d differ=%d ms=%u\n", n, known, none, unknown, differ, (unsigned)(took / 1000));
    lengths_close();
    t0 = perf_now();
    bool again = lengths_open(data_dir, library_file, &all) && lengths_kept() == known + none;
    printf("OASIS_LENGTHS opened again kept=%d ms=%u\n", lengths_kept(), (unsigned)((perf_now() - t0) / 1000));
    lengths_close();
    return n > 0 && !unknown && !differ && again;
}
/* The whole backend for a session; the installed player must be paused. */
static char files_card[256];
static char sound_dir[256]; /* where the engine keeps its presets: PEQ/ and .local/eq/ under it */
const char *lib_sonix_fallback_dir;
bool lib_sonix_fell_back;
bool lib_sonix_open(const char *card_root, const char *data_dir) {
    snprintf(files_card, sizeof(files_card), "%s", card_root);
    /* Covers made ahead (D60), once the first counting pass is done. */
    art_wanted = true;
    snprintf(art_note, sizeof(art_note), "%s/art.txt", data_dir);
    pthread_t art;
    if (pthread_create(&art, NULL, art_thread, NULL) == 0)
        pthread_detach(art);
    else
        art_wanted = false;
    if (!open_library(card_root, data_dir)) {
        if (!lib_sonix_fallback_dir || !open_library(card_root, lib_sonix_fallback_dir))
            return false;
        lib_sonix_fell_back = true;
        data_dir = lib_sonix_fallback_dir;
        snprintf(art_note, sizeof(art_note), "%s/art.txt", data_dir);
    }
#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
    /* D407: Sonix's "albums back to back" and "folders back to back", which Oasis has no switch for, never left on from
     * SonixOS's settings: with albums' queues saying which album they are, one would carry an album on to the next by
     * name with Shuffle albums off. */
    if (device_state_album_chaining())
        device_state_set_album_chaining(false);
    if (device_state_folder_chaining())
        device_state_set_folder_chaining(false);
#endif
    in_order_tell(); /* D450 */
    rg_start(data_dir); /* D148: measured while charging, beside the library */
    static LengthsFrom lengths_from = {.read = length_read, .may_run = lengths_may, .scans = lib_sonix_scans_ended};
    lengths_from.root = oasis_card_root();
    lengths_start(data_dir, library_file, &lengths_from); /* D429 */
    podcasts_look(); /* what the computer has put there since */
    playlist_set_mode((playback_mode_t)config_get_int("player", "playback_mode", 0));
    eq_init();
    /* The Equalizer's presets are files in <data>/EQ, Oasis's own (D363): Sonix's .local/eq moved there once, and its
     * own preset functions given no folder, so nothing writes the .ini folder again. */
    oasis_presets_eq_migrate(data_dir);
    mseb_presets_set_dir(data_dir);
    peq_presets_set_dir(data_dir);
    snprintf(sound_dir, sizeof(sound_dir), "%s", data_dir);
    audio_set_gapless(gapless_saved()); /* on at first (D425) */
    audio_set_fade(config_get_bool("audio", "fade", false), (int)config_get_int("audio", "fade_seconds", 3)); /* D168 */
    audio_set_dre(config_get_bool("audio", "dre", true)); /* D170: the converter starts with it on */
    if (lib_sonix_kept_config) /* a guest has SonixOS's settings, as they are */
        remote_default();
    if (digital_out_there()) /* D494: before anything powers the board, as Shanling's player says it at its start */
        digital_out_tell(digital_out_kept());
    headset_init();
    /* audio_init() sets 40% before anything plays; the level then follows
     * Sonix's own boot: the remembered level of the socket in use, but never
     * above half, so a session cannot start louder than the player was left. */
    audio_init();
    int level = volume_output_start(lib_sonix_kept_config != NULL); /* each way out its own, and the one in use now (D389) */
    sonix_level = level;
    if (level > 50 && !lib_sonix_kept_config) /* alone, the level is its own */
        level = 50;
    set_volume_percent(level);
    lib_sonix_start_volume = get_volume_percent();
    audio_set_completion_hook(track_end_hook);
    darwin_init();
    if (alsa_board_is_cs43131()) { /* the R1: its codec's controls as they were chosen, as SonixOS sets them at boot */
        set_dac_filter((int)config_get_int("audio", "dac_filter", 0));
        set_dac_nos((int)config_get_int("audio", "dac_nos", 0));
        alsa_set_dsd_gain_index((int)config_get_int("audio", "dsd_gain", 0));
        set_high_gain((int)config_get_int("audio", "high_gain", 0));
    } else if (alsa_board_is_es9219()) { /* the AP80 Pro Max (D180): the same, its filter 0 or 1 as 0 or 6 */
        set_dac_filter(es9219_filter_value(config_get_int("audio", "dac_filter", 0) == 1));
        alsa_set_dsd_gain_index((int)config_get_int("audio", "dsd_gain", 0));
        set_high_gain((int)config_get_int("audio", "high_gain", 0));
    } else if (alsa_board_is_es9069q()) { /* the M1 Plus (D208): its filter as chosen, the stock player's 3 at first */
        set_dac_filter((int)config_get_int("audio", "dac_filter", 3));
        set_high_gain((int)config_get_int("audio", "high_gain", 0));
    } else if (es9018k2m_board()) { /* the F28 (D261, D265): its filter and gain as chosen, fast and low at first */
        set_dac_filter(config_get_int("audio", "dac_filter", 0) != 0);
        set_high_gain((int)config_get_int("audio", "high_gain", 0));
    } else if (cs43198_board()) { /* the R3 Pro II (D236): as SonixOS sets its codecs at boot, DRE on unless set off */
        set_dac_filter((int)config_get_int("audio", "dac_filter", 0));
        set_dac_dre((int)config_get_int("audio", "dac_dre", 1));
        set_dac_nos((int)config_get_int("audio", "dac_nos", 0));
        alsa_set_dsd_gain_index((int)config_get_int("audio", "dsd_gain", 0));
        set_high_gain((int)config_get_int("audio", "high_gain", 0));
    }
    darwin_ready = true;
    return true;
}

/* The equalizers (D78): Sonix's eq.c is the engine, here only asked. */
_Static_assert(PARAM_BANDS == PEQ_BANDS && PARAM_FREQ_MIN == PEQ_FREQ_MIN && PARAM_FREQ_MAX == PEQ_FREQ_MAX &&
                   PARAM_GAIN_MIN == PEQ_GAIN_MIN_TENTHS && PARAM_GAIN_MAX == PEQ_GAIN_MAX_TENTHS && PARAM_Q_MIN == PEQ_Q_MIN &&
                   PARAM_Q_MAX == PEQ_Q_MAX && PARAM_PREAMP_MIN == PEQ_PREAMP_MIN_TENTHS &&
                   PARAM_PREAMP_MAX == PEQ_PREAMP_MAX_TENTHS && (int)PARAM_PEAK == (int)PEQ_TYPE_PEAK && (int)PARAM_HIGH_PASS == (int)PEQ_TYPE_HIGHPASS,
               "the parametric equalizer as the engine has it");
static bool sound(int kind, SoundState *out) {
    memset(out, 0, sizeof(*out));
    out->headroom_tenths = eq_auto_headroom_tenths();
    if (kind == SOUND_PARAM) {
        out->enabled = peq_get_enabled();
        return true;
    }
    if (kind == SOUND_EQ) {
        out->enabled = eq_get_enabled();
        out->min = EQ_GAIN_MIN_DB;
        out->max = EQ_GAIN_MAX_DB;
        for (int i = 0; i < SOUND_BANDS; i++) {
            out->value[i] = eq_get_band(i);
            int hz = eq_band_freq[i];
            if (hz >= 1000)
                snprintf(out->label[i], sizeof(out->label[i]), "%dk", hz / 1000);
            else
                snprintf(out->label[i], sizeof(out->label[i]), "%d", hz);
        }
        for (int p = 0; p < EQ_DEFAULT_PRESET_COUNT; p++)
            if (!memcmp(EQ_DEFAULT_PRESETS[p].gain_db, out->value, sizeof(out->value))) {
                snprintf(out->preset, sizeof(out->preset), "%s", tr(EQ_DEFAULT_PRESETS[p].name));
                break;
            }
        return true;
    }
    out->enabled = mseb_get_enabled();
    out->range = mseb_get_range();
    out->min = -out->range;
    out->max = out->range;
    for (int i = 0; i < SOUND_BANDS; i++) {
        out->value[i] = mseb_get_value(i);
        snprintf(out->label[i], sizeof(out->label[i]), "%s", tr(mseb_band_name[i]));
    }
    return true;
}
static void sound_enable(int kind, bool on) {
    if (kind == SOUND_EQ)
        eq_set_enabled(on);
    else if (kind == SOUND_MSEB)
        mseb_set_enabled(on);
    else
        peq_set_enabled(on);
}
/* The graphic one saves at every set, so it is only set when the finger lifts. */
static void sound_band(int kind, int band, int value) {
    if (kind == SOUND_EQ)
        eq_set_band(band, value);
    else
        mseb_set_value(band, value);
}
static void sound_commit(int kind) {
    if (kind == SOUND_MSEB)
        mseb_save();
}
static void sound_reset(int kind) {
    if (kind == SOUND_EQ)
        eq_reset();
    else if (kind == SOUND_MSEB)
        mseb_reset();
    else
        peq_reset();
}
static const char *sound_builtin(int index) {
    return index >= 0 && index < EQ_DEFAULT_PRESET_COUNT ? tr(EQ_DEFAULT_PRESETS[index].name) : NULL;
}
static bool sound_builtin_apply(int index) {
    if (index < 0 || index >= EQ_DEFAULT_PRESET_COUNT)
        return false;
    eq_apply_preset(&EQ_DEFAULT_PRESETS[index]);
    return true;
}
typedef struct {
    char (*names)[SOUND_PRESET_NAME];
    int count, max;
} SoundNames;
static bool sound_name(const char *name, void *user) {
    SoundNames *n = user;
    if (n->count >= n->max)
        return false;
    if (strlen(name) < SOUND_PRESET_NAME) /* cut short, it could not be opened */
        snprintf(n->names[n->count++], SOUND_PRESET_NAME, "%s", name);
    return true;
}
static int sound_presets(int kind, char (*names)[SOUND_PRESET_NAME], int max) {
    SoundNames n = {names, 0, max};
    if (kind == SOUND_EQ)
        return oasis_presets_eq_list(sound_dir, names, max);
    if (kind == SOUND_MSEB)
        mseb_preset_for_each(sound_name, &n);
    else
        peq_preset_for_each(sound_name, &n);
    return n.count;
}
_Static_assert(SOUND_PRESET_NAME == OASIS_PRESETS_NAME, "the Equalizer's preset names are oasis_presets.c's");
/* A graphic preset (D363): its file read at whole dB onto the ten bands and set as the page sets a band; the file is
 * left as it is. */
static bool sound_preset_load(int kind, const char *name, int *ignored) {
    *ignored = 0;
    if (kind == SOUND_EQ) {
        int gains[OASIS_PRESETS_BANDS];
        if (!oasis_presets_eq_load(sound_dir, name, gains, NULL))
            return false;
        for (int i = 0; i < OASIS_PRESETS_BANDS && i < EQ_BANDS; i++)
            eq_set_band(i, gains[i]);
        return true;
    }
    return kind == SOUND_MSEB ? mseb_preset_load(name) : peq_preset_load(name, ignored);
}
static bool sound_preset_save(int kind, const char *name) {
    if (kind == SOUND_EQ) {
        int gains[OASIS_PRESETS_BANDS] = {0};
        for (int i = 0; i < OASIS_PRESETS_BANDS && i < EQ_BANDS; i++)
            gains[i] = eq_get_band(i);
        return oasis_presets_eq_save(sound_dir, name, gains);
    }
    return kind == SOUND_MSEB ? mseb_preset_save(name) : peq_preset_save(name);
}
static bool sound_preset_delete(int kind, const char *name) {
    return kind == SOUND_EQ ? oasis_presets_eq_delete(sound_dir, name) : kind == SOUND_MSEB ? mseb_preset_delete(name) : peq_preset_delete(name);
}
/* What reading a graphic preset's file at whole dB changes (D363): SOUND_READ_*, 0 for nothing. */
static int sound_preset_graphic(const char *name) {
    int gains[OASIS_PRESETS_BANDS];
    OasisGraphicReading what;
    if (!oasis_presets_eq_load(sound_dir, name, gains, &what))
        return 0;
    return (what.rounded ? SOUND_READ_ROUNDED : 0) | (what.left_n ? SOUND_READ_LEFT_OUT : 0) | (what.clamped_n ? SOUND_READ_CLAMPED : 0);
}
/* A parametric preset's file with filters it can't play all of (D362): read as the engine reads it, in the folder
 * peq_presets_set_dir was given (sound_dir, set as the backend opens). */
static bool sound_preset_filters(const char *name, int *used, int *total) {
    *used = *total = 0;
    char path[700];
    if (!sound_dir[0] || !name || !name[0] || snprintf(path, sizeof(path), "%s/PEQ/%s.txt", sound_dir, name) >= (int)sizeof(path))
        return false;
    return oasis_presets_peq_filters(path, used, total) && *total > *used;
}
/* The card as files (D82). */
static const char *files_root(void) { return files_card; }
/* What is gone from the queue's entries, by their places now: how many put in gone (at most count). */
static int queue_gone(const char *from, int *gone, int count, int current, bool *current_goes) {
    char **paths = calloc((size_t)count, sizeof(char *));
    if (!paths)
        return 0;
    char path[512];
    for (int i = 0; i < count; i++)
        paths[i] = copy(playlist_path_at(i, path, sizeof(path)) ? path : "");
    int n = files_gone_from((const char *const *)paths, count, from, gone), kept = 0;
    *current_goes = false;
    for (int i = 0; i < n; i++)
        if (gone[i] == current)
            *current_goes = true;
        else
            gone[kept++] = gone[i]; /* the one playing is never taken out (playlist_remove) */
    for (int i = 0; i < count; i++)
        free(paths[i]);
    free(paths);
    return kept;
}
/* A delete's files out of the queue (D280): Up next without them. The one playing, if it went, gives way to the next
 * that stays, playing or paused as it was, or playback stops where none does. How many entries went. */
static int queue_drop(const char *from) {
    int count = playlist_count();
    if (count <= 0)
        return 0;
    int *gone = malloc((size_t)count * sizeof(int));
    if (!gone)
        return 0;
    bool current_goes = false;
    int n = queue_gone(from, gone, count, playlist_current_index(), &current_goes), dropped = 0;
    if (n && playlist_remove(gone, n))
        dropped += n;
    if (current_goes) {
        bool playing = state_status == AUDIO_STATUS_PLAYING;
        if (playlist_at_end() || dac_owns_output())
            device_state_stop();
        else if (playing)
            device_state_next(NULL, 0);
        else if (!device_state_step_paused(1)) { /* onto another album: only the usual way can, then paused */
            device_state_next(NULL, 0);
            if (audio_get_status() == AUDIO_STATUS_PLAYING)
                device_state_toggle_play_pause();
        }
        count = playlist_count();
        bool still = false; /* stopped: the one that was playing stays loaded, and its entry with it */
        n = queue_gone(from, gone, count, playlist_current_index(), &still); /* the one that was playing, now behind */
        if (n && playlist_remove(gone, n))
            dropped += n;
    }
    free(gone);
    if (dropped || current_goes)
        device_state_queue_changed();
    refresh_soon();
    printf("OASIS_FILES queue %s: dropped=%d playing=%d\n", from, dropped, current_goes);
    return dropped;
}
/* Files moved or deleted a song or a folder (D229): what the library keeps by a song's path follows it, each
 * playlist's entries (its .m3u written again, D154), favourites (favorites.txt too, D61), play counts and the play
 * history. Deleted (to NULL): out of the playlists, favourites and play counts; the history is what was played, and
 * stays. Since D280 a delete also takes its files out of the queue, and the Podcast folder's own index follows a delete
 * or a move. A move leaves the queue as it is: the player's own, a moved song in it found again once queued anew. */
static int files_paths_moved(const char *from, const char *to) {
    if (!from || !from[0])
        return 0;
    if (!files_podcast(from) || (to && !files_podcast(to))) /* the Podcast folder's own bring no music scan (D280) */
        files_scan_quiet = true; /* the scan that follows is a small one */
    uint64_t t0 = perf_now();
    int episodes = podcast_files_changed(from, to), queued = to ? 0 : queue_drop(from);
    if (!library_file[0])
        return episodes + queued;
    sqlite3 *db = NULL;
    if (sqlite3_open(library_file, &db) != SQLITE_OK) {
        sqlite3_close(db);
        return 0;
    }
    sqlite3_busy_timeout(db, 5000);
    /* The playlists are tables of their own (Sonix's "M3U_" and the name). */
    char **names = NULL;
    int count = 0, room = 0;
    sqlite3_stmt *q = NULL;
    if (sqlite3_prepare_v2(db, "SELECT name FROM sqlite_master WHERE type = 'table' AND substr(name, 1, 4) = 'M3U_'", -1, &q,
                           NULL) == SQLITE_OK)
        while (sqlite3_step(q) == SQLITE_ROW) {
            const char *name = (const char *)sqlite3_column_text(q, 0);
            if (!name || strlen(name) > 400)
                continue;
            if (count == room) {
                int more = room ? room * 2 : 16;
                char **grown = realloc(names, (size_t)more * sizeof(*grown));
                if (!grown)
                    break;
                names = grown;
                room = more;
            }
            names[count++] = strdup(name);
        }
    sqlite3_finalize(q);
    bool *touched = count ? calloc((size_t)count, sizeof(bool)) : NULL;
    int playlists = 0, favourites = 0, plays = 0, history = 0;
    sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL);
    /* One statement for each table: moved, or taken out. */
    for (int t = -3; t < count; t++) {
        const char *table = t == -3 ? "FAVOURITES" : t == -2 ? "PLAY_COUNTS" : t == -1 ? "PLAY_HISTORY" : names[t];
        if (!table || (t == -1 && !to)) /* a delete leaves the history */
            continue;
        /* Favourites and play counts have one row a path: one already at the new path gives way (paths_follow.c). */
        int changed = paths_follow(db, table, from, to, t == -3 || t == -2);
        if (changed < 0)
            changed = 0;
        if (t == -3)
            favourites = changed;
        else if (t == -2)
            plays = changed;
        else if (t == -1)
            history = changed;
        else if (changed) {
            playlists += changed;
            if (touched)
                touched[t] = true;
        }
    }
    sqlite3_exec(db, "COMMIT", NULL, NULL, NULL);
    sqlite3_close(db);
    for (int t = 0; t < count; t++) {
        if (touched && touched[t])
            playlist_touched(names[t] + 4, false);
        free(names[t]);
    }
    free(names);
    free(touched);
    if (favourites)
        favorites_save();
    int ratings = ratings_follow(from, to); /* Oasis's own file (D290) */
    if (playlists || favourites || plays || history || ratings)
        lib_library_changed = true;
    printf("OASIS_FILES followed %s -> %s: playlists=%d favourites=%d plays=%d history=%d ratings=%d ms=%u\n", from,
           to ? to : "(deleted)", playlists, favourites, plays, history, ratings, (unsigned)((perf_now() - t0) / 1000));
    return playlists + favourites + plays + history + ratings;
}
/* A file's album for Files' rows (D406): a track already read this generation from its row, anything else from the
 * library's index as track_album() asks it. The file is not made a track: a folder of loose files does not grow the
 * table; but for a song the library has with no album, whose picture goes by its track (D469). A cue sheet's tracks are
 * filed under the sheet, so an image file beside one is not the library's. */
static int file_album(const char *path) {
    if (!path || !path[0] || strstr(path, "?track="))
        return -1;
    int t = table_find(&tracks_table, path), album = -1;
    char value[512];
    if (t >= 0 && tracks_table.rows[t].gen == lib_gen)
        album = track_album(t);
    else {
        uint64_t t0 = perf_now();
        if (library_track_album_value(path, value, sizeof(value)) && value[0])
            album = song_album(value, path);
        perf.albums++;
        perf.album_us += perf_now() - t0;
    }
    if (album < 0 && (t >= 0 || library_track_title(path, value, sizeof(value))))
        album = song_art(t >= 0 ? t : track_id(path, NULL, NULL));
    return album;
}
static bool file_play(const char *folder, const char *const *names, int count, int place) {
    if (dac_owns_output() || count <= 0 || place < 0 || place >= count)
        return false;
    char **paths = calloc((size_t)count, sizeof(*paths));
    if (!paths)
        return false;
    bool whole = true;
    for (int i = 0; i < count && whole; i++) {
        size_t size = strlen(folder) + strlen(names[i]) + 2;
        paths[i] = malloc(size);
        whole = paths[i] != NULL;
        if (whole)
            snprintf(paths[i], size, "%s/%s", folder, names[i]);
    }
    if (whole)
        device_state_play_list((const char *const *)paths, count, place);
#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
    /* D407: a folder's queue, not a hand-made one, so Shuffle albums can go on to another folder at its end. Its tracks
     * are those right in it, in Files' order; Play next or Add to queue makes it hand-made again (playlist.c). */
    if (whole)
        playlist_set_custom(false);
#endif
    for (int i = 0; i < count; i++)
        free(paths[i]);
    free(paths);
    refresh_soon();
    return whole;
}
typedef struct {
    unsigned generation;
    char path[1024];
    int w, h;
    cover_image_t image;
    bool ok;
} PictureJob;
static cover_image_t picture_shown;
static char picture_path[1024];
static unsigned picture_generation;
static int picture_state = FILE_PICTURE_NONE;
static void picture_arrived(void *arg) {
    PictureJob *job = arg;
    if (job->generation == picture_generation) {
        cover_free(&picture_shown);
        picture_shown = job->image;
        picture_state = job->ok ? FILE_PICTURE_SHOWN : FILE_PICTURE_NONE;
    } else if (job->ok)
        cover_free(&job->image);
    free(job);
}
static void *picture_worker(void *arg) {
    PictureJob *job = arg;
    job->ok = cover_load_image_file(job->path, job->w, job->h, COVER_FIT_CONTAIN, &job->image);
    if (!gui_post(picture_arrived, job)) { /* nobody to hand it to */
        if (job->ok)
            cover_free(&job->image);
        free(job);
    }
    return NULL;
}
static int file_picture(const char *path, int w, int h, const lv_image_dsc_t **out) {
    if (strcmp(picture_path, path)) {
        snprintf(picture_path, sizeof(picture_path), "%s", path);
        picture_generation++;
        cover_free(&picture_shown);
        memset(&picture_shown, 0, sizeof(picture_shown));
        picture_state = FILE_PICTURE_NONE;
        PictureJob *job = calloc(1, sizeof(*job));
        if (job) {
            job->generation = picture_generation;
            snprintf(job->path, sizeof(job->path), "%s", path);
            job->w = w;
            job->h = h;
            pthread_t t;
            if (pthread_create(&t, NULL, picture_worker, job))
                free(job);
            else {
                pthread_detach(t);
                picture_state = FILE_PICTURE_LOOKING;
            }
        }
    }
    *out = picture_state == FILE_PICTURE_SHOWN ? &picture_shown.dsc : NULL;
    return picture_state;
}
static void file_picture_release(void) {
    if (!picture_path[0])
        return;
    picture_path[0] = 0;
    picture_generation++;
    cover_free(&picture_shown);
    memset(&picture_shown, 0, sizeof(picture_shown));
    picture_state = FILE_PICTURE_NONE;
}
/* The words of the track playing (D81). Reading them reads the card, so a thread
 * does it and hands them back; one for a track since gone is dropped. */
_Static_assert(sizeof(LyricLine) == sizeof(lyrics_line_t) && offsetof(LyricLine, text) == offsetof(lyrics_line_t, text),
               "the lines are handed on as the library made them");
typedef struct {
    unsigned generation;
    char path[512], title[256];
    lyrics_t words;
    bool found;
} LyricsJob;
static lyrics_t lyrics_words;
static char lyrics_file[512];
static unsigned lyrics_generation;
static int lyrics_state = LYRICS_NONE;
static void lyrics_arrived(void *arg) {
    LyricsJob *job = arg;
    if (job->generation == lyrics_generation) {
        lyrics_free(&lyrics_words);
        lyrics_words = job->words;
        lyrics_state = job->found ? LYRICS_FOUND : LYRICS_NONE;
    } else
        lyrics_free(&job->words);
    free(job);
}
static void *lyrics_worker(void *arg) {
    LyricsJob *job = arg;
    job->found = lyrics_load(job->path, job->title, &job->words);
    if (!gui_post(lyrics_arrived, job)) { /* nobody to hand it to */
        lyrics_free(&job->words);
        free(job);
    }
    return NULL;
}
static void lyrics_view(LyricsView *out) {
    if (strcmp(lyrics_file, state_file)) { /* another track, or none */
        snprintf(lyrics_file, sizeof(lyrics_file), "%s", state_file);
        lyrics_generation++;
        lyrics_free(&lyrics_words);
        memset(&lyrics_words, 0, sizeof(lyrics_words));
        lyrics_state = LYRICS_NONE;
        LyricsJob *job = state_file[0] ? calloc(1, sizeof(*job)) : NULL;
        if (job) {
            job->generation = lyrics_generation;
            snprintf(job->path, sizeof(job->path), "%s", state_file);
            if (state.metadata.has_tags)
                snprintf(job->title, sizeof(job->title), "%s", state.metadata.title);
            pthread_t t;
            if (pthread_create(&t, NULL, lyrics_worker, job))
                free(job);
            else {
                pthread_detach(t);
                lyrics_state = LYRICS_LOOKING;
            }
        }
    }
    out->state = lyrics_state;
    out->stamp = (int)lyrics_generation * 3 + lyrics_state;
    out->lines = (const LyricLine *)lyrics_words.lines;
    out->count = lyrics_words.count;
    out->synced = lyrics_words.synced;
}
static int lyrics_at(int ms) { return lyrics_line_at(&lyrics_words, ms); }
static int position_ms(void) { return state_file[0] ? (int)(state.progress_current_secs * 1000.0) : 0; }
static void param(ParamState *out) {
    out->enabled = peq_get_enabled();
    out->preamp_tenths = peq_get_preamp();
    for (int i = 0; i < PARAM_BANDS; i++) {
        peq_band_t b;
        peq_get_band(i, &b);
        out->band[i] = (ParamBand){b.on, b.type, b.freq, b.gain_tenths, b.q_cent};
    }
}
static void param_band(int band, const ParamBand *set) {
    peq_set_band(band, &(peq_band_t){set->on, set->type, set->freq, set->gain_tenths, set->q_cent});
}
/* At the rate most music plays at: a curve that moved with the track would be
 * describing the file, not the filters. */
static int param_response(int freq) { return peq_response_tenths(freq, 48000); }

/* ---- Statistics and Duplicates (D291): lib_tools.c on Oasis's copy of the library, one worker at a time, each
 * worked out again once the library has changed (lib_gen). ---- */
enum { TOOLS_JOB_STATS, TOOLS_JOB_DUPLICATES };
static pthread_mutex_t tools_lock = PTHREAD_MUTEX_INITIALIZER;
static bool tools_busy;
static int stats_for = -1, dups_for = -1; /* the lib_gen each was last asked for */
static int stats_state, dups_state;
static ToolsStats stats_now;
static ToolsCopy *dup_copies; /* those in a group, group by group */
static int dup_n, dup_groups;
static int *dup_start; /* group g is dup_start[g] up to dup_start[g + 1] */
static int *dup_ids;   /* each one's track, looked up on the interface's thread: -2 not yet */
static void tools_progress(const ToolsStats *now, void *user) {
    (void)user;
    pthread_mutex_lock(&tools_lock);
    stats_now = *now;
    pthread_mutex_unlock(&tools_lock);
}
/* From the file's header, as Track details reads it; a cue sheet's track has none of its own here. */
static int tools_seconds(const char *path, void *user) {
    (void)user;
    if (strstr(path, "?track="))
        return -1;
    decode_format_t format = decode_detect_format(path);
    decoder_t *dec = format != DECODE_FORMAT_UNKNOWN ? decoder_open_info(path, format) : NULL;
    if (!dec)
        return -1;
    double rate = decoder_sample_rate(dec);
    uint64_t frames = decoder_total_pcm_frames(dec);
    decoder_close(dec);
    return rate > 0 && frames > 0 ? (int)((double)frames / rate + 0.5) : -1;
}
static void *tools_worker(void *arg) {
    int kind = (int)(intptr_t)arg;
    uint64_t t0 = perf_now();
    if (kind == TOOLS_JOB_STATS) {
        ToolsStats s;
        bool ok = tools_db_stats(library_file, &s, tools_progress, NULL, NULL);
        pthread_mutex_lock(&tools_lock);
        if (ok)
            stats_now = s;
        stats_state = ok ? LIB_TOOLS_DONE : LIB_TOOLS_FAILED;
        tools_busy = false;
        pthread_mutex_unlock(&tools_lock);
        printf("OASIS_TOOLS stats ok=%d tracks=%d files=%d missing=%d ms=%u\n", ok, s.tracks, s.files, s.missing,
               (unsigned)((perf_now() - t0) / 1000));
        return NULL;
    }
    ToolsCopy *c = NULL;
    int n = tools_db_copies(library_file, &c), groups = n >= 0 ? tools_group(c, n, tools_seconds, NULL, NULL) : -1, kept = 0;
    while (kept < n && c[kept].group >= 0)
        kept++;
    for (int i = kept; i < n; i++) { /* only the copies are kept */
        free(c[i].path);
        free(c[i].title);
        free(c[i].artist);
        free(c[i].key);
    }
    int *start = groups >= 0 ? malloc((size_t)(groups + 1) * sizeof(int)) : NULL;
    int *ids = groups >= 0 ? malloc((size_t)(kept + 1) * sizeof(int)) : NULL;
    if (start && ids) {
        for (int i = 0, g = 0; i < kept; i++)
            if (!i || c[i].group != c[i - 1].group)
                start[g++] = i;
        start[groups] = kept;
        for (int i = 0; i < kept; i++)
            ids[i] = -2;
    } else
        groups = -1;
    pthread_mutex_lock(&tools_lock);
    tools_copies_free(dup_copies, dup_n);
    free(dup_start);
    free(dup_ids);
    dup_copies = groups >= 0 ? c : NULL;
    dup_n = groups >= 0 ? kept : 0;
    dup_groups = groups >= 0 ? groups : 0;
    dup_start = groups >= 0 ? start : NULL;
    dup_ids = groups >= 0 ? ids : NULL;
    dups_state = groups >= 0 ? LIB_TOOLS_DONE : LIB_TOOLS_FAILED;
    tools_busy = false;
    pthread_mutex_unlock(&tools_lock);
    if (groups < 0) {
        tools_copies_free(c, kept);
        free(start);
        free(ids);
    }
    printf("OASIS_TOOLS duplicates tracks=%d groups=%d copies=%d ms=%u\n", n, groups, kept, (unsigned)((perf_now() - t0) / 1000));
    return NULL;
}
/* Under tools_lock: false when it could not start. */
static bool tools_start(int kind) {
    pthread_attr_t attr;
    pthread_t thread;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    tools_busy = !pthread_create(&thread, &attr, tools_worker, (void *)(intptr_t)kind);
    pthread_attr_destroy(&attr);
    return tools_busy;
}
static void stats(LibStats *out) {
    pthread_mutex_lock(&tools_lock);
    if (stats_for != lib_gen && !tools_busy) {
        stats_for = lib_gen;
        memset(&stats_now, 0, sizeof(stats_now));
        stats_state = tools_start(TOOLS_JOB_STATS) ? LIB_TOOLS_WORKING : LIB_TOOLS_FAILED;
    }
    out->state = stats_for == lib_gen ? stats_state : LIB_TOOLS_WORKING;
    out->stats = stats_now;
    pthread_mutex_unlock(&tools_lock);
}
static int duplicates(int *state) {
    pthread_mutex_lock(&tools_lock);
    if (dups_for != lib_gen && !tools_busy) {
        dups_for = lib_gen;
        dups_state = tools_start(TOOLS_JOB_DUPLICATES) ? LIB_TOOLS_WORKING : LIB_TOOLS_FAILED;
    }
    *state = dups_for == lib_gen ? dups_state : LIB_TOOLS_WORKING;
    int groups = *state == LIB_TOOLS_DONE ? dup_groups : 0;
    pthread_mutex_unlock(&tools_lock);
    return groups;
}
static int duplicate_group(int group, char *title, size_t title_size, char *artist, size_t artist_size, LibCopy *copies, int max) {
    pthread_mutex_lock(&tools_lock);
    int n = 0;
    if (dups_state == LIB_TOOLS_DONE && group >= 0 && group < dup_groups) {
        for (int i = dup_start[group]; i < dup_start[group + 1] && n < max; i++, n++) {
            ToolsCopy *c = &dup_copies[i];
            if (i == dup_start[group]) {
                snprintf(title, title_size, "%s", c->title);
                snprintf(artist, artist_size, "%s", c->artist);
            }
            if (dup_ids[i] == -2) { /* gone since, or there: a track as any list has it */
                char file[700];
                struct stat st;
                const char *mark = strstr(c->path, "?track=");
                snprintf(file, sizeof(file), "%.*s", mark ? (int)(mark - c->path) : (int)strlen(c->path), c->path);
                dup_ids[i] = stat(file, &st) ? -1 : track_id(c->path, c->title, c->artist);
            }
            LibCopy *o = &copies[n];
            o->track = dup_ids[i];
            o->bytes = c->bytes;
            tools_copy_format(c->code, c->path, c->rate, c->bits, o->format, sizeof(o->format));
            file_said(c->path, o->where, sizeof(o->where));
        }
    }
    pthread_mutex_unlock(&tools_lock);
    return n;
}

#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
/* Shuffle albums' check (D407), on the PC's made-up card alone: the backend check with OASIS_CHECK_SHUFFLE set
 * (tools/pc-timing). Oasis's own calls and the engine's, with no output opened, so the engine only moves its queue and
 * nothing is heard; a track's end is device_state_advance_auto, as track_end() calls it. The engine's own lines
 * ("album: on to", "folder: on to") go to the log beside these. */
static int shuffle_album_now(void) { /* the album the queue says it is, -1 for none */
    const char *a = playlist_album();
    return a && a[0] ? album_id(a, NULL, NULL) : -1;
}
static bool shuffle_on_first(int album) { /* the album's first track, at the queue's top */
    char path[512];
    int first = album >= 0 ? at(LIST_ALBUM_TRACKS, album, 0) : -1;
    return first >= 0 && playlist_current_index() == 0 && playlist_current_path(path, sizeof(path)) &&
           !strcmp(path, tracks_table.rows[first].path);
}
static bool shuffle_on_last(int album) { /* its last track, at the queue's end */
    char path[512];
    int n = album >= 0 ? count(LIST_ALBUM_TRACKS, album) : 0, last = n > 0 ? at(LIST_ALBUM_TRACKS, album, n - 1) : -1;
    return last >= 0 && playlist_current_index() == playlist_count() - 1 && playlist_current_path(path, sizeof(path)) &&
           !strcmp(path, tracks_table.rows[last].path);
}
static void shuffle_to_end(void) { device_state_play_queue_index(playlist_count() - 1); }
static void shuffle_folder_of(char *out, size_t size) {
    char path[512] = "";
    playlist_current_path(path, sizeof(path));
    snprintf(out, size, "%s", path);
    char *slash = strrchr(out, '/');
    if (slash)
        *slash = '\0';
}
static bool shuffle_play_folder(const char *folder) { /* as Files plays a folder from its first track */
    DIR *d = opendir(folder);
    if (!d)
        return false;
    char *names[256];
    int n = 0;
    struct dirent *e;
    while (n < 256 && (e = readdir(d)))
        if (e->d_name[0] != '.' && playlist_is_playable_file(e->d_name))
            names[n++] = copy(e->d_name);
    closedir(d);
    for (int i = 1; i < n; i++) /* Files' order: by name */
        for (int j = i; j > 0 && strcmp(names[j - 1], names[j]) > 0; j--) {
            char *t = names[j];
            names[j] = names[j - 1];
            names[j - 1] = t;
        }
    bool ok = n > 0 && file_play(folder, (const char *const *)names, n, 0);
    for (int i = 0; i < n; i++)
        free(names[i]);
    return ok;
}
/* A show's folder on the made-up card, two episodes in it, neither a track of the library; and away again. */
static bool check_show_make(char *show, size_t size) {
    char line[1400], one[512];
    snprintf(show, size, "%s/Podcasts/A show", oasis_card_root());
    snprintf(one, sizeof(one), "%s", tracks_table.rows[at(LIST_ALBUM_TRACKS, at(LIST_ALBUMS, -1, 3), 0)].path);
    snprintf(line, sizeof(line), "mkdir -p '%s' && cp '%s' '%s/1.flac' && cp '%s' '%s/2.flac'", show, one, show, one, show);
    return !system(line);
}
static void check_show_gone(const char *show) {
    char line[700];
    snprintf(line, sizeof(line), "rm -r '%s'", show);
    if (system(line))
        puts("OASIS_BACKEND the made-up show is still there");
}
static bool shuffle_selftest(void) {
    int albums = count(LIST_ALBUMS, -1);
    if (albums < 20) {
        printf("OASIS_SHUFFLE skipped: %d albums\n", albums);
        return true;
    }
    int failed = 0, kept_switch = play_setting(PLAY_SHUFFLE_ALBUMS), kept_repeat;
    bool kept_shuffle;
    modes(&kept_shuffle, &kept_repeat);
#define SHUFFLE_CHECK(c, what)                                                                                                \
    do {                                                                                                                       \
        bool c_ = (c);                                                                                                         \
        printf("OASIS_SHUFFLE %s %s\n", c_ ? "ok  " : "FAIL", what);                                                           \
        failed += !c_;                                                                                                         \
    } while (0)
    int a0 = at(LIST_ALBUMS, -1, 0);
    set_modes(false, REPEAT_OFF);
    /* C1: off, an album runs out and stops, its queue the album, as before. */
    play_setting_set(PLAY_SHUFFLE_ALBUMS, 0);
    SHUFFLE_CHECK(play((Item){ITEM_ALBUM, a0}, 0) && shuffle_album_now() == a0, "an album's queue says which album it is");
    shuffle_to_end();
    SHUFFLE_CHECK(!device_state_advance_auto(NULL, 0) && shuffle_album_now() == a0, "off: the album ends and stops (C1)");
    /* C2: on mid-album, nothing moves. */
    play((Item){ITEM_ALBUM, a0}, 1);
    play_setting_set(PLAY_SHUFFLE_ALBUMS, 1);
    SHUFFLE_CHECK(play_setting(PLAY_SHUFFLE_ALBUMS) == 1 && playlist_current_index() == 1 && shuffle_album_now() == a0,
                  "on: what plays and the queue are left as they are (C2)");
    /* C3, C4: each end another album from its first track, none twice in a run of eight. */
    int seen[8] = {a0}, n_seen = 1;
    bool all_first = true, all_new = true;
    for (int i = 1; i < 8; i++) {
        shuffle_to_end();
        bool went = device_state_advance_auto(NULL, 0);
        int now_album = shuffle_album_now();
        all_first = all_first && went && shuffle_on_first(now_album);
        for (int k = 0; k < n_seen; k++)
            all_new = all_new && now_album != seen[k];
        seen[n_seen++] = now_album;
    }
    SHUFFLE_CHECK(all_first, "at an album's end another, from its first track, in order (C3)");
    SHUFFLE_CHECK(all_new, "eight albums in a row, eight different ones (C4)");
    /* C8: Previous on the first track, the album before on its last; back again; past 3 s the track again. */
    step(-1);
    SHUFFLE_CHECK(shuffle_album_now() == seen[6] && shuffle_on_last(seen[6]), "Previous: the album before, on its last track (C8)");
    step(1); /* its last track: Next, another album (C7) */
    int fresh = shuffle_album_now();
    SHUFFLE_CHECK(fresh != seen[6] && fresh != seen[7] && shuffle_on_first(fresh), "Next on the last track: another album (C7)");
    device_state_seek(10);
    step(-1);
    SHUFFLE_CHECK(shuffle_album_now() == fresh && shuffle_on_first(fresh), "Previous after 3 s: the track again (C8)");
    step(-1);
    SHUFFLE_CHECK(shuffle_album_now() == seen[6], "Previous in the first 3 s: the album before (C8)");
    /* C10: an album started by hand, on, Previous on its first track: as ever, the queue's own last track. */
    play((Item){ITEM_ALBUM, a0}, 0);
    step(-1);
    SHUFFLE_CHECK(shuffle_album_now() == a0 && shuffle_on_last(a0), "no run: Previous as it always is (C10)");
    /* C5, C6: repeat one stays at a track's end, Next goes on; repeat all goes on rather than round. */
    set_modes(false, REPEAT_ONE);
    play((Item){ITEM_ALBUM, a0}, 0);
    shuffle_to_end();
    bool again = device_state_advance_auto(NULL, 0) && shuffle_album_now() == a0 && shuffle_on_last(a0);
    step(1);
    SHUFFLE_CHECK(again && shuffle_album_now() != a0, "repeat one: the track again at its end, Next another album (C5)");
    set_modes(false, REPEAT_ALL);
    play((Item){ITEM_ALBUM, a0}, 0);
    shuffle_to_end();
    SHUFFLE_CHECK(device_state_advance_auto(NULL, 0) && shuffle_album_now() != a0, "repeat all: another album, not round (C6)");
    /* C13: with Shuffle on as well, the album after is shuffled. */
    set_modes(true, REPEAT_OFF);
    play((Item){ITEM_ALBUM, a0}, 0);
    shuffle_to_end();
    bool on_shuffled = device_state_advance_auto(NULL, 0) && shuffle_album_now() != a0;
    bool shuffled;
    int repeat;
    modes(&shuffled, &repeat);
    SHUFFLE_CHECK(on_shuffled && shuffled, "Shuffle on too: the next album shuffled (C13)");
    set_modes(false, REPEAT_OFF);
    /* Play next keeps an album's queue an album's (R6). */
    play((Item){ITEM_ALBUM, a0}, 0);
    playlist_insert_next(tracks_table.rows[at(LIST_ALBUM_TRACKS, seen[3], 0)].path);
    shuffle_to_end();
    SHUFFLE_CHECK(device_state_advance_auto(NULL, 0) && shuffle_album_now() != a0, "an album's queue with Play next still goes on (R6)");
    /* C14: a folder from Files goes on to another; back to it; made hand-made by Play next, it stops. */
    play((Item){ITEM_ALBUM, seen[2]}, 0);
    char first_folder[512], second[512], third[512];
    shuffle_folder_of(first_folder, sizeof(first_folder));
    bool folder_queue = shuffle_play_folder(first_folder) && !playlist_is_custom() && !playlist_album()[0];
    shuffle_to_end();
    bool went = device_state_advance_auto(NULL, 0);
    shuffle_folder_of(second, sizeof(second));
    SHUFFLE_CHECK(folder_queue && went && strcmp(second, first_folder) && playlist_current_index() == 0,
                  "a Files folder's end: another folder, from its first track (C14)");
    step(-1);
    shuffle_folder_of(third, sizeof(third));
    SHUFFLE_CHECK(!strcmp(third, first_folder) && playlist_current_index() == playlist_count() - 1,
                  "Previous: the folder before, on its last track (R19)");
    shuffle_play_folder(first_folder);
    playlist_insert_next(tracks_table.rows[at(LIST_ALBUM_TRACKS, seen[3], 0)].path);
    shuffle_to_end();
    SHUFFLE_CHECK(playlist_is_custom() && !device_state_advance_auto(NULL, 0), "a folder with Play next is hand-made: it stops (C14)");
    /* D451: a podcast show's folder, played as episode_play() plays one, none of it in the library: it ends where it ends,
     * whichever way, as with Shuffle albums off, and a run of folders before it is not gone back to from it. */
    char show[600], episode[620], now_in[512];
    bool made = check_show_make(show, sizeof(show));
    shuffle_play_folder(first_folder);
    shuffle_to_end();
    made = made && device_state_advance_auto(NULL, 0); /* a run of folders, for Previous */
    snprintf(episode, sizeof(episode), "%s/2.flac", show);
    device_state_play_file(episode);
    made = made && !playlist_is_custom() && playlist_count() == 2 && playlist_current_index() == 1;
    bool stopped = !device_state_advance_auto(NULL, 0);
    shuffle_folder_of(now_in, sizeof(now_in));
    SHUFFLE_CHECK(made && stopped && !strcmp(now_in, show) && playlist_current_index() == 1, "a show's last episode: it ends and stops (D451)");
    device_state_play_file(episode);
    step(1);
    shuffle_folder_of(now_in, sizeof(now_in));
    SHUFFLE_CHECK(made && !strcmp(now_in, show), "Next on a show's last episode: still the show (D451)");
    snprintf(episode, sizeof(episode), "%s/1.flac", show);
    device_state_play_file(episode);
    step(-1);
    shuffle_folder_of(now_in, sizeof(now_in));
    SHUFFLE_CHECK(made && !strcmp(now_in, show), "Previous on a show's first episode: still the show (D451)");
    check_show_gone(show);
    shuffle_play_folder(first_folder);
    shuffle_to_end();
    went = device_state_advance_auto(NULL, 0);
    shuffle_folder_of(now_in, sizeof(now_in));
    SHUFFLE_CHECK(went && strcmp(now_in, first_folder) && strcmp(now_in, show), "a Files folder after it: on to another again (D451)");
    /* C11: Play a random album of one artist's: Shuffle off, and every album after it the artist's. */
    int artist = -1, artist_albums = 0;
    for (int i = 0, n = count(LIST_ARTISTS, -1); i < n && artist < 0; i++) {
        int a = at(LIST_ARTISTS, -1, i);
        if (a >= 0 && (artist_albums = count(LIST_ALBUMS, a)) >= 3)
            artist = a;
    }
    if (artist >= 0) {
        set_modes(true, REPEAT_OFF);
        bool started = play_random_album(LIST_ALBUMS, artist), theirs = true;
        modes(&shuffled, &repeat);
        for (int step_n = 0; step_n < 6 && started; step_n++) {
            int now_album = shuffle_album_now();
            bool in = false;
            for (int k = 0; k < artist_albums; k++)
                in = in || at(LIST_ALBUMS, artist, k) == now_album;
            theirs = theirs && in && shuffle_on_first(now_album);
            shuffle_to_end();
            started = device_state_advance_auto(NULL, 0);
        }
        SHUFFLE_CHECK(started && theirs && !shuffled, "Play a random album: Shuffle off, every album after it the artist's (C11)");
        play_setting_set(PLAY_SHUFFLE_ALBUMS, 0);
        play_random_album(LIST_ALBUMS, artist);
        shuffle_to_end();
        SHUFFLE_CHECK(!device_state_advance_auto(NULL, 0), "Play a random album, Shuffle albums off: it ends and stops (C11)");
        play_setting_set(PLAY_SHUFFLE_ALBUMS, 1);
    } else
        puts("OASIS_SHUFFLE no artist with three albums: C11 not tried");
    /* C16: the album an album's queue is, written down with it, which the engine puts back with the queue at a start
     * (restore_queue_album); any other queue writes none. A start itself is the player's to try. */
    char written[256] = "";
    play((Item){ITEM_ALBUM, seen[5]}, 0);
    bool kept_album = library_queue_load_album(written, (int)sizeof(written)) && !strcmp(written, albums_table.rows[seen[5]].key);
    play((Item){ITEM_TRACK, at(LIST_ALBUM_TRACKS, a0, 0)}, 0);
    library_queue_load_album(written, (int)sizeof(written));
    SHUFFLE_CHECK(kept_album && !written[0], "an album's queue is written down as that album, another queue as none (C16)");
#undef SHUFFLE_CHECK
    play_setting_set(PLAY_SHUFFLE_ALBUMS, kept_switch > 0);
    set_modes(kept_shuffle, kept_repeat);
    printf("OASIS_SHUFFLE_CHECK failed=%d\n", failed);
    return !failed;
}
#endif
#ifdef DEVICE_STATE_HAS_ALBUMS_IN_ORDER
/* Next album in order's check (D450), on the PC's made-up card alone: the backend check with OASIS_CHECK_IN_ORDER set, as
 * Shuffle albums' above. The folders it should go through are gone over here from the card itself. */
static int in_order_folder_cmp(const void *a, const void *b) { /* folder by folder, by name, one before those in it */
    const char *x = *(char *const *)a, *y = *(char *const *)b;
    for (;;) {
        size_t n = strcspn(x, "/"), m = strcspn(y, "/");
        int c = name_order_n(x, n, y, m);
        if (c)
            return c;
        if (!x[n] || !y[m])
            return !!x[n] - !!y[m];
        x += n + 1, y += m + 1;
    }
}
static int in_order_folders(const char *dir, char **out, int n, int most) {
    DIR *d = opendir(dir);
    struct dirent *e;
    bool plays = false;
    char path[600];
    while (d && (e = readdir(d))) {
        struct stat st;
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        if (e->d_name[0] == '.' || stat(path, &st))
            continue;
        if (S_ISDIR(st.st_mode))
            n = in_order_folders(path, out, n, most);
        else
            plays = plays || playlist_is_playable_file(e->d_name);
    }
    if (d)
        closedir(d);
    if (plays && n < most)
        out[n++] = copy(dir);
    return n;
}
static bool in_order_goes(int from, int to, int count_) { /* that album's end, and on to the first track of the one it should be */
    shuffle_to_end();
    return device_state_advance_auto(NULL, 0) && to < count_ && shuffle_album_now() == at(LIST_ALBUMS, -1, to) &&
           shuffle_on_first(at(LIST_ALBUMS, -1, to)) && from != to;
}
static bool in_order_selftest(void) {
    int albums = count(LIST_ALBUMS, -1);
    if (albums < 20) {
        printf("OASIS_IN_ORDER skipped: %d albums\n", albums);
        return true;
    }
    int failed = 0, kept_repeat, kept_order = albums_order, kept_shuffles = play_setting(PLAY_SHUFFLE_ALBUMS), kept_in = play_setting(PLAY_NEXT_IN_ORDER);
    bool kept_shuffle;
    modes(&kept_shuffle, &kept_repeat);
#define ORDER_CHECK(c, what)                                                                                                  \
    do {                                                                                                                       \
        bool c_ = (c);                                                                                                         \
        printf("OASIS_IN_ORDER %s %s\n", c_ ? "ok  " : "FAIL", what);                                                          \
        failed += !c_;                                                                                                         \
    } while (0)
    set_modes(false, REPEAT_OFF);
    ORDER_CHECK(!kept_in, "off at first");
    int a = at(LIST_ALBUMS, -1, 3);
    play((Item){ITEM_ALBUM, a}, 1);
    play_setting_set(PLAY_SHUFFLE_ALBUMS, 1);
    play_setting_set(PLAY_NEXT_IN_ORDER, 1);
    ORDER_CHECK(play_setting(PLAY_NEXT_IN_ORDER) == 1 && !play_setting(PLAY_SHUFFLE_ALBUMS) && playlist_current_index() == 1 && shuffle_album_now() == a,
                "on: Shuffle albums off, what plays and the queue left as they are");
    play_setting_set(PLAY_SHUFFLE_ALBUMS, 1);
    ORDER_CHECK(play_setting(PLAY_SHUFFLE_ALBUMS) == 1 && !play_setting(PLAY_NEXT_IN_ORDER), "Shuffle albums on: this one off");
    play_setting_set(PLAY_SHUFFLE_ALBUMS, 0);
    shuffle_to_end();
    ORDER_CHECK(!device_state_advance_auto(NULL, 0) && shuffle_album_now() == a, "both off: the album ends and stops");
    play_setting_set(PLAY_NEXT_IN_ORDER, 1);
    static const int ORDERS[] = {ORDER_YEAR_DOWN, ORDER_AZ, ORDER_ZA, ORDER_ARTIST_AZ, ORDER_ARTIST_ZA, ORDER_ADDED, ORDER_YEAR_UP};
    bool on = true, back = true, ends = true, stays = true, top = true;
    for (size_t o = 0; o < sizeof(ORDERS) / sizeof(ORDERS[0]); o++) {
        album_order(ORDERS[o]);
        play((Item){ITEM_ALBUM, at(LIST_ALBUMS, -1, 3)}, 0);
        for (int i = 3; i < 9; i++)
            on = on && in_order_goes(i, i + 1, albums);
        step(-1);
        back = back && shuffle_album_now() == at(LIST_ALBUMS, -1, 8) && shuffle_on_last(at(LIST_ALBUMS, -1, 8));
        step(1);
        back = back && shuffle_album_now() == at(LIST_ALBUMS, -1, 9) && shuffle_on_first(at(LIST_ALBUMS, -1, 9));
        int last = at(LIST_ALBUMS, -1, albums - 1), first = at(LIST_ALBUMS, -1, 0);
        for (int repeat = 0; repeat < 2; repeat++) {
            set_modes(false, repeat ? REPEAT_ALL : REPEAT_OFF);
            play((Item){ITEM_ALBUM, last}, 0);
            shuffle_to_end();
            ends = ends && !device_state_advance_auto(NULL, 0) && shuffle_on_last(last) && shuffle_album_now() == last;
            step(1);
            stays = stays && shuffle_on_last(last) && shuffle_album_now() == last;
        }
        set_modes(false, REPEAT_OFF);
        play((Item){ITEM_ALBUM, first}, 0);
        step(-1);
        top = top && shuffle_album_now() == first && shuffle_on_last(first);
    }
    ORDER_CHECK(on, "every Album order: each album's end the next one's first track, six in a row");
    ORDER_CHECK(back, "Previous on the first track: the album before, on its last; Next on it: on again");
    ORDER_CHECK(ends, "the last album: it ends and stops, Repeat all or not");
    ORDER_CHECK(stays, "Next on its last track: it stays");
    ORDER_CHECK(top, "the first album: Previous as it always is");
    /* Previous after 3 s the track again, from its album. */
    play((Item){ITEM_ALBUM, at(LIST_ALBUMS, -1, 5)}, 0);
    device_state_seek(10);
    step(-1);
    ORDER_CHECK(shuffle_on_first(at(LIST_ALBUMS, -1, 5)) && shuffle_album_now() == at(LIST_ALBUMS, -1, 5), "Previous after 3 s: the track again");
    /* A skip while paused, onto the next album: there, paused. */
    bool kept_stay = oasis.skip_stays_paused;
    oasis.skip_stays_paused = true;
    shuffle_to_end();
    device_state_toggle_play_pause();
    state_status = audio_get_status();
    bool was_paused = state_status == AUDIO_STATUS_PAUSED;
    step(1);
    ORDER_CHECK(was_paused && shuffle_on_first(at(LIST_ALBUMS, -1, 6)) && shuffle_album_now() == at(LIST_ALBUMS, -1, 6) && audio_get_status() == AUDIO_STATUS_PAUSED,
                "Next while paused, on the last track: the next album, paused");
    oasis.skip_stays_paused = kept_stay;
    set_modes(false, REPEAT_ONE);
    play((Item){ITEM_ALBUM, at(LIST_ALBUMS, -1, 5)}, 0);
    shuffle_to_end();
    bool again = device_state_advance_auto(NULL, 0) && shuffle_on_last(at(LIST_ALBUMS, -1, 5));
    step(1);
    ORDER_CHECK(again && shuffle_on_first(at(LIST_ALBUMS, -1, 6)), "Repeat one: the track again at its end, Next the next album");
    set_modes(true, REPEAT_OFF);
    play((Item){ITEM_ALBUM, at(LIST_ALBUMS, -1, 5)}, 0);
    shuffle_to_end();
    bool shuffled;
    int repeat;
    bool went = device_state_advance_auto(NULL, 0) && shuffle_album_now() == at(LIST_ALBUMS, -1, 6) && playlist_current_index() == 0;
    modes(&shuffled, &repeat);
    ORDER_CHECK(went && shuffled, "Shuffle on: the next album, shuffled");
    set_modes(false, REPEAT_OFF);
    /* Found ahead of the end; the order changed since, it is the new order's. */
    play((Item){ITEM_ALBUM, a}, 0);
    shuffle_to_end();
    device_state_in_order_ahead(100, 110);
    device_state_in_order_ahead(105, 110);
    int here = 0;
    while (at(LIST_ALBUMS, -1, here) != a)
        here++;
    ORDER_CHECK(in_order_goes(here, here + 1, albums), "found ahead of the end: the next one");
    play((Item){ITEM_ALBUM, a}, 0);
    shuffle_to_end();
    device_state_in_order_ahead(100, 110);
    album_order(ORDER_ZA);
    for (here = 0; at(LIST_ALBUMS, -1, here) != a;)
        here++;
    ORDER_CHECK(in_order_goes(here, here + 1, albums), "the Album order changed after that: the new order's next");
    album_order(ORDER_YEAR_UP);
    /* An album's queue with Play next, one that is no album's, and Play a random album. */
    a = at(LIST_ALBUMS, -1, 3);
    play((Item){ITEM_ALBUM, a}, 0);
    playlist_insert_next(tracks_table.rows[at(LIST_ALBUM_TRACKS, at(LIST_ALBUMS, -1, 9), 0)].path);
    ORDER_CHECK(in_order_goes(3, 4, albums), "an album's queue with Play next still goes on");
    play((Item){ITEM_TRACK, at(LIST_ALBUM_TRACKS, a, 0)}, 0);
    ORDER_CHECK(!device_state_advance_auto(NULL, 0), "a track's own queue ends and stops");
    play_random_album(LIST_ALBUMS, -1);
    a = shuffle_album_now();
    for (here = 0; here < albums && at(LIST_ALBUMS, -1, here) != a;)
        here++;
    ORDER_CHECK(here < albums && (here + 1 == albums || in_order_goes(here, here + 1, albums)), "Play a random album: then the one after it in order");
    /* Folders: every one that holds music, from the first to the last, and there it stops. */
    static char *folder[4096];
    int folders = in_order_folders(oasis_card_root(), folder, 0, 4096), wrong = 0;
    qsort(folder, (size_t)folders, sizeof(folder[0]), in_order_folder_cmp);
    char now_in[512];
    shuffle_play_folder(folder[0]);
    for (int i = 0; i + 1 < folders; i++) {
        shuffle_to_end();
        if (i % 7 == 0)
            device_state_in_order_ahead(100, 110);
        bool gone_on = device_state_advance_auto(NULL, 0);
        shuffle_folder_of(now_in, sizeof(now_in));
        wrong += !gone_on || strcmp(now_in, folder[i + 1]) || playlist_current_index() != 0;
    }
    printf("OASIS_IN_ORDER folders=%d wrong=%d\n", folders, wrong);
    ORDER_CHECK(folders > 20 && !wrong, "a Files folder's end: the next folder in Files' order, through all of them");
    set_modes(false, REPEAT_ALL);
    shuffle_to_end();
    ORDER_CHECK(!device_state_advance_auto(NULL, 0), "the last folder: it ends and stops, Repeat all or not");
    set_modes(false, REPEAT_OFF);
    shuffle_play_folder(folder[4]);
    step(-1);
    shuffle_folder_of(now_in, sizeof(now_in));
    ORDER_CHECK(!strcmp(now_in, folder[3]) && playlist_current_index() == playlist_count() - 1, "Previous: the folder before, on its last track");
    /* One that holds no track of the library, as a show's episodes: it ends where it ends. */
    char show[600];
    bool made = check_show_make(show, sizeof(show)) && shuffle_play_folder(show) && !playlist_is_custom();
    shuffle_to_end();
    ORDER_CHECK(made && !device_state_advance_auto(NULL, 0), "a show's folder, none of it in the library: it ends and stops");
    check_show_gone(show);
    for (int i = 0; i < folders; i++)
        free(folder[i]);
#undef ORDER_CHECK
    album_order(kept_order);
    play_setting_set(PLAY_NEXT_IN_ORDER, kept_in > 0);
    if (kept_shuffles > 0)
        play_setting_set(PLAY_SHUFFLE_ALBUMS, 1);
    set_modes(kept_shuffle, kept_repeat);
    printf("OASIS_IN_ORDER_CHECK failed=%d\n", failed);
    return !failed;
}
#endif
bool lib_sonix_in_order_selftest(void) {
#ifdef DEVICE_STATE_HAS_ALBUMS_IN_ORDER
    return in_order_selftest();
#else
    puts("OASIS_IN_ORDER skipped: this Sonix has no Next album in order");
    return true;
#endif
}
/* Previous on the engine (D426), on the PC's made-up card alone: the backend check with OASIS_CHECK_PREVIOUS set. No
 * output is opened, so the engine's place moves only as it is told to, which is what Previous must go by. */
bool lib_sonix_previous_selftest(void) {
    int failed = 0, album = at(LIST_ALBUMS, -1, 0), kept_repeat;
    bool kept_shuffle, kept_stay = oasis.skip_stays_paused;
    double where = -1;
    modes(&kept_shuffle, &kept_repeat);
    set_modes(false, REPEAT_OFF);
#define PREVIOUS_CHECK(c, what)                                                                                               \
    do {                                                                                                                       \
        bool c_ = (c);                                                                                                         \
        printf("OASIS_PREVIOUS %s %s\n", c_ ? "ok  " : "FAIL", what);                                                          \
        failed += !c_;                                                                                                         \
    } while (0)
#define AT(index, status) (audio_get_progress(&where, NULL), playlist_current_index() == (index) && where == 0 && audio_get_status() == (status))
#define SHOWN(seconds) (state_at = 0, poll_state(0), state.progress_current_secs = (seconds))
    oasis.skip_stays_paused = true;
    play((Item){ITEM_ALBUM, album}, 2);
    device_state_seek(10);
    SHOWN(10);
    step(-1);
    PREVIOUS_CHECK(AT(2, AUDIO_STATUS_PLAYING), "10 s in: the track again, playing");
    step(-1);
    PREVIOUS_CHECK(AT(1, AUDIO_STATUS_PLAYING), "and again at once: the track before");
    device_state_seek(3);
    step(-1);
    PREVIOUS_CHECK(AT(0, AUDIO_STATUS_PLAYING), "at 3 s: the track before");
    play((Item){ITEM_ALBUM, album}, 2);
    device_state_seek(10);
    SHOWN(2.9); /* what was shown is up to a fifth of a second old, and a new track's may be the last one's */
    step(-1);
    PREVIOUS_CHECK(AT(2, AUDIO_STATUS_PLAYING), "shown late, under 3 s: by where it is, the track again");
    SHOWN(200);
    step(-1);
    PREVIOUS_CHECK(AT(1, AUDIO_STATUS_PLAYING), "shown late, the last track's end: the track before");
    play((Item){ITEM_ALBUM, album}, 2);
    device_state_seek(10);
    device_state_toggle_play_pause();
    SHOWN(10);
    step(-1);
    PREVIOUS_CHECK(AT(2, AUDIO_STATUS_PAUSED), "paused: the track's beginning, paused still");
    step(-1);
    PREVIOUS_CHECK(AT(1, AUDIO_STATUS_PAUSED), "and the track before, paused still");
    oasis.skip_stays_paused = false;
    play((Item){ITEM_ALBUM, album}, 2);
    device_state_seek(10);
    device_state_toggle_play_pause();
    SHOWN(10);
    step(-1);
    PREVIOUS_CHECK(AT(2, AUDIO_STATUS_PLAYING), "Stay paused when skipping off: it plays from the beginning");
#undef SHOWN
#undef AT
#undef PREVIOUS_CHECK
    oasis.skip_stays_paused = kept_stay;
    set_modes(kept_shuffle, kept_repeat);
    printf("OASIS_PREVIOUS_CHECK failed=%d\n", failed);
    return !failed;
}
/* Sleeves' covers in their own shape (D449), on the PC's made-up card alone: the backend check with OASIS_CHECK_SHAPES set.
 * Every cover through the card's cache, whole and square; then the two files of packed ones, changed over and back. */
static bool shapes_packed(bool own, const int *albums, const uint8_t *shapes, int n, void (*service)(void), int *seen) {
    int wrong = 0;
    *seen = 0;
    lib_flow_own = own;
    for (int i = 0; i < 30000; i++) {
        flow_ready(0);
        if (!flow_reading && flow_small && pack_own == own)
            break;
        if (service)
            service();
        usleep(1000);
    }
    for (int i = 0; i < n; i++) {
        int w = 0, h = 0;
        if (!cover_packed(albums[i], &w, &h))
            continue;
        (*seen)++;
        float wide, tall;
        flow_shares(w, h, &wide, &tall);
        int shape = wide < 1 ? 2 : tall < 1 ? 1 : 0;
        wrong += shape != (own ? shapes[i] : 0) || (shape == 0 && (w != FLOW_PACK_SIDE || h != FLOW_PACK_SIDE));
    }
    return !wrong;
}
bool lib_sonix_shapes_selftest(void (*service)(void)) {
    enum { MOST = 220 };
    static int albums[MOST];
    static uint8_t shapes[MOST]; /* 0 square, 1 wide, 2 tall */
    int failed = 0, n = 0, squares = 0, whole = 0, tried = 0, odd[3] = {0, 0, 0}, seen;
#define SHAPE_CHECK(c, what)                                                                                                   \
    do {                                                                                                                       \
        bool c_ = (c);                                                                                                         \
        printf("OASIS_SHAPES %s %s\n", c_ ? "ok  " : "FAIL", what);                                                           \
        failed += !c_;                                                                                                         \
    } while (0)
    lib_sonix_art_now(); /* every album's cover on the card first: packed ones are only made from those */
    for (int i = 0, all = count(LIST_ALBUMS, -1); i < all && n < MOST; i++) {
        int album = at(LIST_ALBUMS, -1, i);
        const char *path = album_path(album);
        cover_image_t c;
        if (!path || !load_cover(path, -164, &c))
            continue;
        int w = (int)c.dsc.header.w, h = (int)c.dsc.header.h, shape = w == 164 && h == 164 ? 0 : w == 164 && h == 92 ? 1 : w == 109 && h == 164 ? 2 : 3;
        cover_free(&c);
        tried += 3;
        if (shape < 3) {
            shapes[n] = (uint8_t)shape;
            albums[n++] = album;
            odd[shape]++;
        }
        static const int SIZES[] = {164, 256, 200}; /* made ahead twice, and one the cache lacks: shrunk from the size above */
        for (int k = 0; k < 3; k++) {
            if (load_cover(path, SIZES[k], &c)) {
                squares += (int)c.dsc.header.w == SIZES[k] && (int)c.dsc.header.h == SIZES[k];
                cover_free(&c);
            }
            if (load_cover(path, -SIZES[k], &c)) {
                w = (int)c.dsc.header.w, h = (int)c.dsc.header.h;
                whole += shape == 0 ? w == SIZES[k] && h == SIZES[k] : shape == 1 ? w >= SIZES[k] && abs(h * 1000 / w - 562) < 6 : h >= SIZES[k] && abs(w * 1000 / h - 667) < 6;
                cover_free(&c);
            }
        }
    }
    printf("OASIS_SHAPES albums=%d square=%d wide=%d tall=%d\n", n, odd[0], odd[1], odd[2]);
    SHAPE_CHECK(n > 100 && odd[1] && odd[2] && odd[0] + odd[1] + odd[2] == n, "whole at 164: the shape the picture has");
    SHAPE_CHECK(squares == tried, "asked for as squares: squares, whatever the picture");
    SHAPE_CHECK(whole == tried, "asked for whole at every size: its own shape, a square one square");
    SHAPE_CHECK(shapes_packed(false, albums, shapes, n, service, &seen) && seen == n, "packed square, as ever");
    int total = count(LIST_ALBUMS, -1), same = 0;
    for (int i = 0; i < total; i++)
        same += flow_album(i, total) >= 0 && flow_album(i, total) == at(LIST_ALBUMS, -1, i);
    SHAPE_CHECK(total > 0 && same == total, "the row in memory: every place's album the library's own (D454)");
    SHAPE_CHECK(shapes_packed(true, albums, shapes, n, service, &seen) && seen == n, "packed in their own shape, in a file of their own");
    SHAPE_CHECK(shapes_packed(false, albums, shapes, n, service, &seen) && seen == n, "and back to the squares");
    lib_flow_own = true; /* changed while the worker may still be at the other: nothing of the wrong kind */
    int w, h;
    SHAPE_CHECK(!cover_packed(albums[0], &w, &h), "nothing drawn from the other file until it has changed over");
    SHAPE_CHECK(shapes_packed(true, albums, shapes, n, service, &seen) && seen == n, "and their own shape again");
    int made = pack_of[1].n, rewrites;
    SHAPE_CHECK(shapes_packed(false, albums, shapes, n, service, &seen) && seen == n, "the squares once more");
    close(pack_of[1].file), close(pack_of[1].index); /* as after a restart: nothing of it in memory */
    pack_of[1].file = pack_of[1].index = -1;
    pack_of[1].n = 0;
    rewrites = pack_rewrites;
    SHAPE_CHECK(shapes_packed(true, albums, shapes, n, service, &seen) && seen == n && made > 0 && pack_of[1].n == made &&
                    pack_rewrites == rewrites + 1, /* the changeover's own, and none for a cover written or a file begun again */
                "read back from the card, none made again");
    lib_flow_own = false;
    { /* A large cover's stand-in (D453), with the covers' thread held at a decode: it comes all the same, square and at
       * the size asked for, and the large one after it; and quiet is when neither is waited for. */
        enum { LARGE = 678 };
        const lv_image_dsc_t *soon = NULL, *large = NULL;
        pthread_mutex_lock(&decode_lock);
        cover(albums[0], LARGE);
        cover_cached(albums[0], LIB_COVER_SOON + LARGE);
        bool waited = !covers_quiet();
        for (int i = 0; i < 400 && !soon; i++) {
            usleep(5000);
            service();
            soon = cover_cached(albums[0], LIB_COVER_SOON + LARGE);
            cover_release(albums[0], LIB_COVER_SOON + LARGE);
        }
        large = cover(albums[0], LARGE);
        cover_release(albums[0], LARGE);
        SHAPE_CHECK(waited && soon && !large && (int)soon->header.w == LARGE && (int)soon->header.h == LARGE && !covers_quiet(),
                    "a large one's stand-in while the large one waits behind a decode");
        pthread_mutex_unlock(&decode_lock);
        for (int i = 0; i < 1000 && !large; i++) {
            usleep(5000);
            service();
            large = cover(albums[0], LARGE);
            cover_release(albums[0], LARGE);
        }
        SHAPE_CHECK(large && (int)large->header.w == LARGE && large != soon && covers_quiet(), "then the large one, and nothing waited for");
        cover_release(albums[0], LARGE);
        cover_release(albums[0], LIB_COVER_SOON + LARGE);
    }
#undef SHAPE_CHECK
    printf("OASIS_SHAPES_CHECK failed=%d\n", failed);
    return !failed;
}
bool lib_sonix_shuffle_selftest(void) {
#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
    return shuffle_selftest();
#else
    puts("OASIS_SHUFFLE skipped: this Sonix has no Shuffle albums");
    return true;
#endif
}
/* Sort by pinyin (D498), on the PC's made-up card with Chinese songs on it (OASIS_CARD_CHINESE in tools/pc-timing): the
 * backend check with OASIS_CHECK_PINYIN set. Whether it is on as the language and the switch go, and All songs in order
 * at once each time, from the list itself: how many of the Chinese names stand before the last of the Latin ones. */
static int chinese_among(int *chinese) {
    int n = count(LIST_TRACKS, -1), among = 0, waiting = 0;
    *chinese = 0;
    for (int i = 0; i < n; i++) {
        const char *name = title((Item){ITEM_TRACK, at(LIST_TRACKS, -1, i)});
        if ((unsigned char)name[0] >= 0xE4 && (unsigned char)name[0] <= 0xE9)
            waiting++, ++*chinese;
        else
            among += waiting, waiting = 0;
    }
    return among;
}
bool lib_sonix_pinyin_selftest(void) {
    static const struct {
        const char *what;
        int language, turned; /* told, and switched; -1 for not */
        bool on;
    } STEPS[] = {{"in English at first", 0, -1, false},      {"in Chinese", 1, -1, true},
                 {"in English again", 0, -1, false},         {"switched on in English", -1, 1, true},
                 {"on whatever the language", 1, -1, true},  {"switched off in Chinese", -1, 0, false},
                 {"off whatever the language", 0, -1, false}, {"off in Chinese too", 1, -1, false}};
    int failed = 0;
    if (config_get_int("library", "pinyin_order", -1) >= 0) {
        puts("OASIS_PINYIN skipped: switched on this card already");
        return true;
    }
    int shows_kept = shows_sorted.count, latin = show_id("Zz check"), read = show_id("\xE5\x91\xA8 check"); /* two shows for it, taken out after */
    id_add(&shows_sorted, latin);
    id_add(&shows_sorted, read);
    for (size_t i = 0; i < sizeof(STEPS) / sizeof(STEPS[0]); i++) {
        uint64_t t0 = perf_now();
        unsigned books_before = books_serial;
        bool was_on = organize_get(LIB_ORG_PINYIN);
        if (STEPS[i].language >= 0)
            names_language(STEPS[i].language);
        if (STEPS[i].turned >= 0)
            organize_set(LIB_ORG_PINYIN, STEPS[i].turned);
        uint64_t t1 = perf_now();
        at(LIST_TRACKS, -1, count(LIST_TRACKS, -1) / 2);
        uint64_t t2 = perf_now();
        int chinese, among = chinese_among(&chinese);
        bool ok = organize_get(LIB_ORG_PINYIN) == STEPS[i].on && chinese > 20 && (STEPS[i].on ? among > chinese * 3 / 4 : !among) &&
                  (letter("\xE5\x91\xA8") == 'Z') == STEPS[i].on && (name_order("\xE5\x91\xA8", "Zz") < 0) == STEPS[i].on;
        /* The lists Oasis keeps in order itself: shows sorted again, the books' lists to be read again; and only then. */
        int latin_at = -1, read_at = -1;
        for (int k = 0; k < shows_sorted.count; k++) {
            latin_at = shows_sorted.ids[k] == latin ? k : latin_at;
            read_at = shows_sorted.ids[k] == read ? k : read_at;
        }
        bool own = (read_at < latin_at) == STEPS[i].on && (books_serial != books_before) == (was_on != STEPS[i].on);
        if (!own)
            printf("OASIS_PINYIN FAIL %s: podcasts at %d and %d, books %s\n", STEPS[i].what, read_at, latin_at, books_serial != books_before ? "read again" : "as they were");
        ok = ok && own;
        printf("OASIS_PINYIN %s %s: %d of %d Chinese songs among the Latin ones; switched in %u us, the list there in %u us more\n",
               ok ? "ok  " : "FAIL", STEPS[i].what, among, chinese, (unsigned)(t1 - t0), (unsigned)(t2 - t1));
        failed += !ok;
    }
    for (int k = shows_sorted.count - 1; k >= 0; k--)
        if (shows_sorted.ids[k] == latin || shows_sorted.ids[k] == read)
            memmove(shows_sorted.ids + k, shows_sorted.ids + k + 1, sizeof(int) * (size_t)(--shows_sorted.count - k));
    if (shows_sorted.count != shows_kept)
        failed++;
    return !failed;
}
/* Where Play next and Add to queue put things in Sonix's own queue (D422), on the PC's made-up card alone: the backend
 * check with OASIS_CHECK_QUEUE set. The offscreen test asks the demo library's queue, which is not this one. */
static bool queue_is(int from, int album) { /* the album's tracks, in order, from this place in the queue */
    int n = count(LIST_ALBUM_TRACKS, album);
    for (int i = 0; i < n; i++)
        if (queue_track(from + i) != at(LIST_ALBUM_TRACKS, album, i))
            return false;
    return n > 0;
}
bool lib_sonix_enqueue_selftest(void) {
    int album[3], found = 0;
    for (int i = 0, n = count(LIST_ALBUMS, -1); i < n && found < 3; i++) {
        int a = at(LIST_ALBUMS, -1, i);
        if (count(LIST_ALBUM_TRACKS, a) >= 3)
            album[found++] = a;
    }
    if (found < 3) {
        puts("OASIS_ENQUEUE skipped: no three albums of three tracks");
        return true;
    }
    int failed = 0, kept_repeat, first = count(LIST_ALBUM_TRACKS, album[0]), second = count(LIST_ALBUM_TRACKS, album[1]);
    bool kept_shuffle;
    modes(&kept_shuffle, &kept_repeat);
    Item one = {ITEM_TRACK, at(LIST_ALBUM_TRACKS, album[1], 0)}, other = {ITEM_TRACK, at(LIST_ALBUM_TRACKS, album[2], 1)};
    Item both[2] = {{ITEM_ALBUM, album[1]}, {ITEM_ALBUM, album[2]}};
#define ENQUEUE_CHECK(c, what)                                                                                                \
    do {                                                                                                                       \
        bool c_ = (c);                                                                                                         \
        printf("OASIS_ENQUEUE %s %s\n", c_ ? "ok  " : "FAIL", what);                                                           \
        failed += !c_;                                                                                                         \
    } while (0)
    set_modes(false, REPEAT_OFF);
    play((Item){ITEM_ALBUM, album[0]}, 0);
    add_to_queue(one, false);
    ENQUEUE_CHECK(queue_is(0, album[0]) && queue_track(first) == one.id && queue_count() == first + 1,
                  "Add to queue: a track goes to the end");
    add_to_queue(other, false);
    ENQUEUE_CHECK(queue_track(first) == one.id && queue_track(first + 1) == other.id, "Add to queue again: after the one before");
    play((Item){ITEM_ALBUM, album[0]}, 0);
    add_to_queue(both[0], false);
    ENQUEUE_CHECK(queue_is(0, album[0]) && queue_is(first, album[1]), "Add to queue: an album goes to the end, in order");
    play((Item){ITEM_ALBUM, album[0]}, 0);
    enqueue_items(both, 2, false);
    ENQUEUE_CHECK(queue_is(0, album[0]) && queue_is(first, album[1]) && queue_is(first + second, album[2]),
                  "Add to queue: two ticked albums go to the end, in order");
    play((Item){ITEM_ALBUM, album[0]}, 0);
    add_to_queue(both[0], true);
    ENQUEUE_CHECK(queue_current() == 0 && queue_is(1, album[1]) && queue_track(1 + second) == at(LIST_ALBUM_TRACKS, album[0], 1),
                  "Play next: an album straight after what plays, in order");
    play((Item){ITEM_ALBUM, album[0]}, 0);
    enqueue_items(both, 2, true);
    ENQUEUE_CHECK(queue_is(1, album[1]) && queue_is(1 + second, album[2]), "Play next: two ticked albums, in order");
    play((Item){ITEM_ALBUM, album[0]}, 0);
    add_to_queue(one, true);
    add_to_queue(other, true);
    ENQUEUE_CHECK(queue_track(1) == other.id && queue_track(2) == one.id && queue_track(3) == at(LIST_ALBUM_TRACKS, album[0], 1),
                  "Play next twice: the last pressed plays first");
    add_to_queue(both[0], false);
    ENQUEUE_CHECK(queue_track(1) == other.id && queue_is(first + 2, album[1]), "Add to queue after Play next: still the end");
    set_modes(true, REPEAT_OFF);
    play((Item){ITEM_ALBUM, album[0]}, 0);
    set_modes(true, REPEAT_OFF);
    int count_before = queue_count();
    add_to_queue(one, false);
    ENQUEUE_CHECK(queue_track(count_before) == one.id, "Add to queue with Shuffle on: the end of the order dealt");
    /* D484: Play next goes straight after the track playing, each time it is pressed, whatever it added before. */
    set_modes(false, REPEAT_OFF);
    Item third = {ITEM_TRACK, at(LIST_ALBUM_TRACKS, album[2], 2)}, fourth = {ITEM_TRACK, at(LIST_ALBUM_TRACKS, album[1], 2)};
    int x1 = at(LIST_ALBUM_TRACKS, album[0], 1), x2 = at(LIST_ALBUM_TRACKS, album[0], 2);
    play((Item){ITEM_ALBUM, album[0]}, 0);
    add_to_queue(one, true);
    add_to_queue(other, true);
    queue_select(1); /* the last pressed has started */
    add_to_queue(third, true);
    ENQUEUE_CHECK(queue_current() == 1 && queue_track(1) == other.id && queue_track(2) == third.id && queue_track(3) == one.id &&
                      queue_track(4) == x1,
                  "Play next once one it added has started: straight after that one, before the rest");
    play((Item){ITEM_ALBUM, album[0]}, 0);
    add_to_queue(one, true);
    add_to_queue(both[0], true);
    ENQUEUE_CHECK(queue_is(1, album[1]) && queue_track(1 + second) == one.id && queue_track(2 + second) == x1,
                  "Play next on an album after a track: the whole album before the track, in order");
    add_to_queue(third, true);
    ENQUEUE_CHECK(queue_track(1) == third.id && queue_is(2, album[1]), "and a track after that: before the whole album");
    play((Item){ITEM_ALBUM, album[0]}, 0);
    add_to_queue(one, true);
    add_to_queue(other, true);
    move_entry(1, queue_count() - 1); /* the last added, moved by hand */
    add_to_queue(third, true);
    ENQUEUE_CHECK(queue_track(1) == third.id && queue_track(2) == one.id && queue_track(queue_count() - 1) == other.id,
                  "the last added moved to the end: the next straight after what plays, the moved one left there");
    play((Item){ITEM_ALBUM, album[0]}, 0);
    add_to_queue(one, true);
    add_to_queue(other, true);
    remove_entry(1);
    add_to_queue(third, true);
    ENQUEUE_CHECK(queue_track(1) == third.id && queue_track(2) == one.id && queue_track(3) == x1,
                  "the last added taken out: the next straight after what plays");
    play((Item){ITEM_ALBUM, album[0]}, 0);
    add_to_queue(one, true);
    add_to_queue(other, true);
    remove_entry(1);
    insert_entry(other.id, 1); /* Undo (D429) */
    add_to_queue(third, true);
    ENQUEUE_CHECK(queue_track(1) == third.id && queue_track(2) == other.id && queue_track(3) == one.id && queue_track(4) == x1,
                  "the last added taken out and put back by Undo: the next before it");
    play((Item){ITEM_ALBUM, album[0]}, 1);
    add_to_queue(one, true);
    int gone = 0;
    playlist_remove(&gone, 1); /* one already played, out by another way, as Files' delete takes a track (D280) */
    add_to_queue(third, true);
    ENQUEUE_CHECK(queue_current() == 0 && queue_track(0) == x1 && queue_track(1) == third.id && queue_track(2) == one.id &&
                      queue_track(3) == x2,
                  "the track playing at another place in the queue: straight after where it is now");
    play((Item){ITEM_ALBUM, album[0]}, 0);
    add_to_queue(one, true);
    clear_upcoming();
    add_to_queue(third, true);
    add_to_queue(other, true);
    ENQUEUE_CHECK(queue_count() == 3 && queue_track(1) == other.id && queue_track(2) == third.id,
                  "after Clear upcoming, with nothing after what plays: the same");
    set_modes(true, REPEAT_OFF);
    play((Item){ITEM_ALBUM, album[0]}, 0);
    set_modes(true, REPEAT_OFF);
    int here_on = queue_current(), dealt_next = queue_track(here_on + 1);
    add_to_queue(one, true);
    add_to_queue(both[0], true);
    ENQUEUE_CHECK(queue_current() == here_on && queue_is(here_on + 1, album[1]) && queue_track(here_on + 1 + second) == one.id &&
                      queue_track(here_on + 2 + second) == dealt_next,
                  "Shuffle on: the next to be heard, the last pressed first, an album still in its order");
    set_modes(false, REPEAT_OFF);
    play((Item){ITEM_ALBUM, album[0]}, 0);
    add_to_queue(one, true);
    add_to_queue(other, true);
    set_modes(true, REPEAT_OFF);
    add_to_queue(third, true);
    ENQUEUE_CHECK(queue_track(queue_current() + 1) == third.id, "Shuffle turned on after Play next: the next straight after what plays");
    set_modes(false, REPEAT_OFF);
    add_to_queue(fourth, true);
    ENQUEUE_CHECK(queue_track(queue_current() + 1) == fourth.id, "and turned off again: the same");
    /* Files' songs by path (D497): in their order, one the library has not got among them, what can't be played left out. */
    {
        char loose[700];
        snprintf(loose, sizeof(loose), "%s/Not in the library.flac", oasis_card_root());
        const char *const files[] = {tracks_table.rows[other.id].path, loose, "/tmp/words.txt", tracks_table.rows[one.id].path};
        set_modes(false, REPEAT_OFF);
        play((Item){ITEM_ALBUM, album[0]}, 0);
        int put = files_enqueue(files, 4, true);
        ENQUEUE_CHECK(put == 3 && queue_current() == 0 && queue_track(1) == other.id && queue_track(3) == one.id && queue_track(4) == x1 &&
                          queue_track(2) >= 0 && !strcmp(tracks_table.rows[queue_track(2)].path, loose),
                      "Play next on files: straight after what plays, in their order, the words left out");
        put = files_enqueue(files, 4, false);
        ENQUEUE_CHECK(put == 3 && queue_count() == first + 6 && queue_track(first + 3) == other.id && queue_track(first + 5) == one.id,
                      "Add to queue on files: the end, in their order");
        const char *name = "Oasis files check";
        if (playlists_exists(name))
            playlists_delete(name);
        int made = create_playlist(name), adds = made >= 0 ? files_to_playlist(made, files, 4) : -1;
        for (int i = 0; i < 100 && (i < 10 || playlists_count_tracks(name) < 3); i++) { /* added on a thread, told after */
            gui_post_service();
            usleep(20000);
        }
        ENQUEUE_CHECK(adds == 3 && playlists_count_tracks(name) == 3 && place_of(name, files[0]) == 0 && place_of(name, loose) == 1 &&
                          place_of(name, files[3]) == 2,
                      "To playlist on files: their order, the one the library has not got too");
        if (made >= 0)
            delete_playlist(made);
    }
    /* Up next's rows moved, taken out and put back (D429), in the order heard, with Shuffle off and on. */
    for (int dealt = 0; dealt < 2; dealt++) {
        set_modes(dealt, REPEAT_OFF);
        play((Item){ITEM_ALBUM, album[0]}, 0);
        set_modes(dealt, REPEAT_OFF);
        enqueue_items(both, 2, false);
        queue_select(1);
        int n = queue_count(), *was = malloc((size_t)n * sizeof(int)), here = queue_current();
        for (int i = 0; was && i < n; i++)
            was[i] = queue_track(i);
        if (!was || n < 8) {
            free(was);
            continue;
        }
        bool back = true, out = true;
        const int places[] = {0, 4, n - 1};
        for (int k = 0; k < 3; k++) {
            int at_ = places[k], now = queue_track(queue_current());
            if (at_ == here)
                continue;
            remove_entry(at_);
            out &= queue_count() == n - 1 && queue_track(queue_current()) == now;
            for (int i = 0; i < n - 1; i++)
                out &= queue_track(i) == was[i < at_ ? i : i + 1];
            insert_entry(was[at_], at_);
            back &= queue_count() == n && queue_current() == here;
            for (int i = 0; i < n; i++)
                back &= queue_track(i) == was[i];
        }
        ENQUEUE_CHECK(out, dealt ? "Remove, Shuffle on: that row alone goes" : "Remove: that row alone goes");
        ENQUEUE_CHECK(back, dealt ? "Undo, Shuffle on: back where it was, what plays goes on" : "Undo: back where it was, what plays goes on");
        remove_entry(here);
        ENQUEUE_CHECK(queue_count() == n && queue_current() == here, "Remove: never the one playing");
        move_entry(3, n - 1);
        bool moved = queue_track(n - 1) == was[3] && queue_track(3) == was[4] && queue_track(queue_current()) == was[here];
        move_entry(n - 1, 0);
        moved &= queue_track(0) == was[3] && queue_track(1) == was[0] && queue_track(queue_current()) == was[here];
        ENQUEUE_CHECK(moved, dealt ? "Move, Shuffle on: to the end and to the start" : "Move: to the end and to the start");
        free(was);
    }
#undef ENQUEUE_CHECK
    set_modes(kept_shuffle, kept_repeat);
    printf("OASIS_ENQUEUE_CHECK failed=%d\n", failed);
    return !failed;
}

const LibBackend lib_sonix = {
    .name = "sonix",
    .count = count,
    .at = at,
    .index = buckets,
    .letter = letter,
    .album_order = album_order,
    .search = search,
    .search_busy = search_busy,
    .search_changed = search_changed,
    .playlist_order = order_playlists,
    .playlist_move = move_playlist,
    .title = title,
    .item_key = item_key,
    .item_from_key = item_from_key,
    .subtitle = subtitle,
    .album_of = album_of,
    .song_art = song_art,
    .artist_of = artist_of,
    .album_details = album_details,
    .album_year = album_year,
    .book_count = book_count,
    .book_info = book_info,
    .book_names = book_names,
    .book_play = book_play,
    .book_now = book_now,
    .book_chapter = book_chapter,
    .book_part = book_part,
    .book_finish = book_finish,
    .book_restart = book_restart,
    .book_settings = book_settings,
    .episode_count = episode_count,
    .episode_info = episode_info,
    .show_counts = show_counts,
    .show_from = show_from,
    .episode_play = episode_play,
    .episode_mark = episode_mark,
    .episode_restart = episode_restart,
    .episode_path = episode_path,
    .show_mark = show_mark,
    .episode_settings = episode_settings,
    .podcasts_look = podcasts_look,
    .podcasts_busy = podcasts_busy,
    .rg_state = rg_state,
    .rg_rescan = rg_rescan,
    .stats = stats,
    .duplicates = duplicates,
    .duplicate_group = duplicate_group,
    .track_place = track_place,
    .album_years = album_years,
    .sound = sound,
    .sound_enable = sound_enable,
    .sound_band = sound_band,
    .sound_commit = sound_commit,
    .sound_reset = sound_reset,
    .sound_range = mseb_set_range,
    .sound_builtin = sound_builtin,
    .sound_builtin_apply = sound_builtin_apply,
    .sound_presets = sound_presets,
    .sound_preset_load = sound_preset_load,
    .sound_preset_save = sound_preset_save,
    .sound_preset_delete = sound_preset_delete,
    .sound_preset_filters = sound_preset_filters,
    .sound_preset_graphic = sound_preset_graphic,
    .files_root = files_root,
    .second_root = second_root,
    .second_waiting = second_waiting,
    .files_paths_moved = files_paths_moved,
    .files_podcast = files_podcast,
    .file_play = file_play,
    .files_enqueue = files_enqueue,
    .files_to_playlist = files_to_playlist,
    .file_picture = file_picture,
    .file_album = file_album,
    .file_picture_release = file_picture_release,
    .lyrics = lyrics_view,
    .lyrics_at = lyrics_at,
    .position_ms = position_ms,
    .param = param,
    .param_band = param_band,
    .param_band_reset = peq_reset_band,
    .param_preamp = peq_set_preamp,
    .param_response = param_response,
    .darwin = darwin,
    .set_darwin = set_darwin,
    .darwin_filter_name = darwin_filter_name,
    .dac = dac,
    .set_dac = set_dac,
    .favorite = favorite,
    .set_favorite = set_favorite,
    .rating = rating,
    .set_rating = set_rating,
    .playlist_add = add_to_playlist,
    .playlist_create = create_playlist,
    .playlist_rename = rename_playlist,
    .playlist_delete = delete_playlist,
    .playlist_cover = playlist_cover,
    .playlist_cover_set = playlist_cover_set,
    .playlist_cover_pick = playlist_cover_pick,
    .playlist_cover_state = playlist_cover_state,
    .playlist_remove = remove_from_playlist,
    .playlist_move_track = move_in_playlist,
    .playlist_add_items = add_items_to_playlist,
    .playlist_remove_places = remove_places,
    .cover = cover,
    .cover_release = cover_release,
    .cover_none = cover_none,
    .cover_cached = cover_cached,
    .covers_quiet = covers_quiet,
    .flow_ready = flow_ready,
    .flow_album = flow_album,
    .cover_packed = cover_packed,
    .packed_coming = packed_coming,
    .playing = playing,
    .queue_count = queue_count,
    .queue_track = queue_track,
    .queue_current = queue_current,
    .now_track = now_track,
    .elapsed = elapsed,
    .duration = duration,
    .format = format,
    .now_mqa = now_mqa,
    .playing_from = playing_from,
    .modes = modes,
    .set_modes = set_modes,
    .play = play,
    .play_list = play_list,
    .play_random_album = play_random_album,
    .toggle = toggle,
    .step = step,
    .previous_again = previous_again,
    .seek = seek,
    .enqueue = add_to_queue,
    .play_items = play_items,
    .enqueue_items = enqueue_items,
    .queue_select = queue_select,
    .queue_move = move_entry,
    .queue_remove = remove_entry,
    .queue_insert = insert_entry,
    .track_seconds = track_seconds,
    .lengths_came = lengths_came,
    .queue_clear_upcoming = clear_upcoming,
    .poll = poll_state,
    .scan = scan,
    .scan_stop = scan_stop,
    .scan_state = scan_state,
    .scan_retagged = scan_retagged,
    .folders = folders,
    .track_details = track_details,
    .system_details = system_details,
    .replay_gain = replay_gain,
    .replay_gain_set = replay_gain_set,
    .replay_gain_preamp = replay_gain_preamp,
    .replay_gain_preamp_set = replay_gain_preamp_set,
    .replay_gain_now = replay_gain_now,
    .balance = balance_now,
    .balance_set = balance_change,
    .volume_limit = limit_now,
    .volume_limit_enable = limit_enable,
    .volume_limit_set = limit_change,
    .play_setting = play_setting,
    .play_setting_set = play_setting_set,
    .history_when = history_when,
    .forget_list = forget_list,
    .scan_list = scan_list,
    .scan_list_set = scan_list_set,
    .card_top = card_top,
    .music_default_set = music_default_set,
    .card_pictures = card_pictures,
    .boot_logo = boot_logo,
    .boot_logo_set = boot_logo_set,
    .boot_logo_state = boot_logo_state,
    .boot_logo_finish = boot_logo_finish,
    .boot_logo_finish_failed = boot_logo_finish_failed,
    .boot_logo_clear = boot_logo_clear,
    .organize_get = organize_get,
    .organize_set = organize_set,
    .names_language = names_language,
    .separators = separators,
    .separators_set = separators_set,
    .unsplit_list = unsplit_list,
    .unsplit_set = unsplit_set,
    .now_artist = now_artist,
    .clear = clear_library,
    .playlist_files_set = playlist_files_set,
    .playlist_ask = playlist_ask,
    .playlist_answer = playlist_answer,
    .playlist_importable = playlist_importable,
    .playlist_import = playlist_import,
    .playlist_import_many = playlist_import_many,
    .playlists_export = playlists_export,
};

/* ---- DAP sync with a computer (D220): as the card is lent, what was played here (plays, favorites, history, book
 * and episode places) is written for Oasis Core on the computer; as it comes back, what the computer has is taken
 * in. oasis_sync.c reads and writes the files; this is the library's side of it. ---- */

typedef struct {
    OasisSyncTrack *t;
    int n, cap;
    const char *root;
    size_t root_len;
} SyncTracks;
/* A row for a file under the card (its path from the card's root), or NULL for one elsewhere. */
static OasisSyncTrack *sync_add(SyncTracks *l, const char *full) {
    if (!full || strncmp(full, l->root, l->root_len) || full[l->root_len] != '/' || !full[l->root_len + 1])
        return NULL;
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 1024;
        OasisSyncTrack *t = realloc(l->t, (size_t)cap * sizeof(*t));
        if (!t)
            return NULL;
        l->t = t;
        l->cap = cap;
    }
    char *rel = strdup(full + l->root_len + 1);
    if (!rel)
        return NULL;
    l->t[l->n] = (OasisSyncTrack){.path = rel, .plays = -1, .favorite = -1, .rating = -1, .position = -1, .finished = -1};
    return &l->t[l->n++];
}
static void sync_free(SyncTracks *l) {
    for (int i = 0; i < l->n; i++)
        free((char *)l->t[i].path);
    free(l->t);
}
static void sync_book(const char *file, double position, bool finished, void *user) {
    OasisSyncTrack *t = sync_add(user, file);
    if (t) {
        t->position = position;
        t->finished = finished;
    }
}
/* A player with no serial number to read: its Wi-Fi radio's factory address, "W" and its twelve digits, the one thing
 * on its board already its own, as Sonix's Bluetooth makes an address from it. The M1 Plus: its X2000's efuse has no
 * driver, so Sonix finds no chip ID (D225). Empty where the radio says nothing or all zeros. */
static void radio_id(char *out, size_t size) {
    char mac[40] = "";
    FILE *f = fopen("/sys/class/net/wlan0/address", "r");
    if (f) {
        if (!fgets(mac, sizeof(mac), f))
            mac[0] = 0;
        fclose(f);
    }
    size_t n = 0;
    bool set = false;
    if (size > 14)
        out[n++] = 'W';
    for (const char *s = mac; *s && n + 1 < size; s++)
        if (isxdigit((unsigned char)*s)) {
            out[n++] = (char)toupper((unsigned char)*s);
            set |= *s != '0';
        }
    out[n] = 0;
    if (n != 13 || !set)
        out[0] = 0;
}
/* Who this player is: its name and serial number, as About shows them (D115), or failing a serial its radio's (D225). */
static bool sync_who(OasisSyncPlayer *who, char *id, size_t id_size, char *firmware, size_t fw_size) {
    const char *name = sysinfo_device_name();
    const char *serial = sysinfo_serial_number();
    char radio[24];
    if (!serial || !serial[0]) {
        radio_id(radio, sizeof(radio));
        serial = radio;
    }
    oasis_sync_player_id(name, serial, id, id_size);
    snprintf(firmware, fw_size, "Oasis Core on %s", sysinfo_os_version() ? sysinfo_os_version() : "SonixOS");
    *who = (OasisSyncPlayer){.player_id = id, .model = name && name[0] ? name : "Oasis Core player", .firmware = firmware,
                             .version = OASIS_VERSION, .program = OASIS_PROGRAM};
    return id[0] != 0;
}

/* Who this player is, for Wi-Fi sync (D297): the ID, the model and the firmware device.json says. */
bool lib_sonix_sync_who(char *id, size_t id_size, char *model, size_t model_size, char *firmware, size_t fw_size) {
    OasisSyncPlayer who;
    if (!sync_who(&who, id, id_size, firmware, fw_size))
        return false;
    snprintf(model, model_size, "%s", who.model);
    return true;
}

bool lib_sonix_sync_request(const char *card, char *written, size_t size) {
    OasisSyncPlayer who;
    char id[96], firmware[128];
    if (size)
        written[0] = 0;
    if (!card || !card[0] || !sync_who(&who, id, sizeof(id), firmware, sizeof(firmware)))
        return false;
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    bool ok = oasis_sync_request(card, id, (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000, written, size);
    printf("OASIS_SYNC request ok=%d written=%s\n", ok, ok ? written : "");
    return ok;
}

bool lib_sonix_sync_snapshot(const char *card) {
    OasisSyncPlayer who;
    char id[96], firmware[128];
    if (!card || !card[0] || !sync_who(&who, id, sizeof(id), firmware, sizeof(firmware))) {
        printf("OASIS_SYNC snapshot skipped: no player ID\n");
        return false;
    }
    SyncTracks l = {.root = card, .root_len = strlen(card)};
    OasisSyncPlayed *played = NULL;
    int played_n = 0, played_cap = 0;
    sqlite3 *db = NULL;
    if (library_file[0] && sqlite3_open_v2(library_file, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK) {
        sqlite3_busy_timeout(db, 3000);
        sqlite3_stmt *q = NULL;
        /* Every track the library has, with its plays and whether it is a favourite: a favourite taken away here
         * has to be seen too. */
        if (sqlite3_prepare_v2(db,
                               "SELECT m.path, COALESCE(MAX(p.plays),0), COALESCE(MAX(p.last_played),0),"
                               " EXISTS(SELECT 1 FROM FAVOURITES f WHERE f.path = m.path)"
                               " FROM MEDIA_TABLE m LEFT JOIN PLAY_COUNTS p ON p.path = m.path"
                               " WHERE m.path NOT LIKE '%?track=%' GROUP BY m.path",
                               -1, &q, NULL) == SQLITE_OK) {
            while (sqlite3_step(q) == SQLITE_ROW) {
                OasisSyncTrack *t = sync_add(&l, (const char *)sqlite3_column_text(q, 0));
                if (!t)
                    continue;
                t->plays = sqlite3_column_int(q, 1);
                t->last_played = sqlite3_column_int64(q, 2);
                t->favorite = sqlite3_column_int(q, 3) != 0;
            }
        }
        sqlite3_finalize(q);
        q = NULL;
        if (sqlite3_prepare_v2(db, "SELECT path, played_at FROM PLAY_HISTORY WHERE played_at > 0 ORDER BY id", -1, &q, NULL) ==
            SQLITE_OK) {
            while (sqlite3_step(q) == SQLITE_ROW) {
                const char *full = (const char *)sqlite3_column_text(q, 0);
                size_t rl = l.root_len;
                if (!full || strncmp(full, card, rl) || full[rl] != '/')
                    continue;
                if (played_n == played_cap) {
                    int cap = played_cap ? played_cap * 2 : 256;
                    OasisSyncPlayed *p = realloc(played, (size_t)cap * sizeof(*p));
                    if (!p)
                        break;
                    played = p;
                    played_cap = cap;
                }
                char *rel = strdup(full + rl + 1);
                if (!rel)
                    break;
                played[played_n++] = (OasisSyncPlayed){.path = rel, .when = sqlite3_column_int64(q, 1)};
            }
        }
        sqlite3_finalize(q);
        sqlite3_close(db);
    } else {
        sqlite3_close(db);
        printf("OASIS_SYNC cannot read the library \"%s\"\n", library_file);
    }
    /* Ratings (D290): every track rated here, and those taken away (0), so the computer sees both. */
    {
        char full[800];
        for (int i = 0; i < l.n; i++) {
            snprintf(full, sizeof(full), "%s/%s", card, l.t[i].path);
            int stars = ratings_get(full);
            if (stars >= 0)
                l.t[i].rating = stars;
        }
    }
    /* Books: where each is, and the finished ones (D67). */
    if (books_open)
        sync_books_each(sync_book, &l);
    /* Episodes: where each was left, and the ones heard (D68). */
    if (podcast_db) {
        sqlite3_stmt *q = NULL;
        if (sqlite3_prepare_v2(podcast_db, "SELECT path, left_at, played FROM EPISODES WHERE present = 1 AND (left_at > 0 OR played > 0)",
                               -1, &q, NULL) == SQLITE_OK) {
            while (sqlite3_step(q) == SQLITE_ROW) {
                OasisSyncTrack *t = sync_add(&l, (const char *)sqlite3_column_text(q, 0));
                if (t) {
                    t->position = sqlite3_column_int(q, 1);
                    t->finished = sqlite3_column_int(q, 2) != 0;
                }
            }
        }
        sqlite3_finalize(q);
    }
    bool ok = oasis_sync_write(card, &who, l.t, l.n, played, played_n, (long long)time(NULL));
    printf("OASIS_SYNC snapshot ok=%d id=%s tracks=%d history=%d\n", ok, id, l.n, played_n);
    /* The equalizer presets beside it (D362): the user's own, for the computer to merge with its own. */
    bool presets = oasis_presets_write(card, id, who.model, (long long)time(NULL));
    printf("OASIS_SYNC presets snapshot ok=%d\n", presets);
    sync_free(&l);
    for (int i = 0; i < played_n; i++)
        free((char *)played[i].path);
    free(played);
    return ok;
}

/* What the computer sent, gathered first: the play counts then go in one transaction of their own, and the
 * favourites and places through the library after it, as the library's own connection could not write while one of
 * Oasis's holds the database. */
typedef struct {
    const char *card;
    SyncTracks got;
    int rated;
} SyncTake;
static void sync_take(const OasisSyncTrack *t, void *user) {
    SyncTake *k = user;
    char full[800];
    snprintf(full, sizeof(full), "%s/%s", k->card, t->path);
    OasisSyncTrack *e = sync_add(&k->got, full);
    if (!e)
        return;
    const char *path = e->path;
    *e = *t;
    e->path = path;
}
/* Ratings (D290): the computer's, merged there with what this player said. All in one write of ratings.txt, and before
 * the computer's file counts as taken in (D439): a first sync of thousands wrote and synced the whole file once a track. */
static void sync_ratings(void *user) {
    SyncTake *k = user;
    RatingTaken *r = k->got.n ? malloc((size_t)k->got.n * sizeof(*r)) : NULL;
    if (!r)
        return;
    for (int i = 0; i < k->got.n; i++)
        r[i] = (RatingTaken){k->got.t[i].path, k->got.t[i].rating};
    k->rated = ratings_take(k->card, r, k->got.n);
    free(r);
}

struct SyncTook lib_sonix_sync_took;
int lib_sonix_sync_take_in(const char *card) {
    lib_sonix_sync_took = (struct SyncTook){0};
    OasisSyncPlayer who;
    char id[96], firmware[128];
    if (!card || !card[0] || !sync_who(&who, id, sizeof(id), firmware, sizeof(firmware)))
        return -1;
    SyncTake k = {.card = card, .got = {.root = card, .root_len = strlen(card)}};
    int n = oasis_sync_take_in(card, id, sync_take, sync_ratings, &k);
    /* The computer's agreed equalizer presets (D362), once per presets.json; its own snapshot written again after. What
     * plays is left alone, even when the preset loaded on the Presets page was replaced. */
    int peq_written = 0, peq_removed = 0, peq_passed = 0;
    int presets = oasis_presets_take_in(card, id, who.model, (long long)time(NULL), &peq_written, &peq_removed, &peq_passed);
    printf("OASIS_SYNC presets take-in %d written=%d removed=%d passed=%d\n", presets, peq_written, peq_removed, peq_passed);
    int plays = 0, favorites = 0, places = 0;
    bool episodes_taken = false;
    char full[800];
    /* Plays: the computer's count, which takes in this player's (never fewer than it has). Counted as for favourites:
     * only the tracks it raised. */
    sqlite3 *db = NULL;
    if (k.got.n && library_file[0] && sqlite3_open(library_file, &db) == SQLITE_OK) {
        sqlite3_busy_timeout(db, 5000);
        sqlite3_stmt *up = NULL, *add = NULL;
        sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL);
        if (sqlite3_prepare_v2(db, "UPDATE PLAY_COUNTS SET plays = MAX(plays, ?2), last_played = MAX(COALESCE(last_played, 0), ?3)"
                                   " WHERE path = ?1 AND (plays < ?2 OR COALESCE(last_played, 0) < ?3)", -1, &up, NULL) == SQLITE_OK &&
            sqlite3_prepare_v2(db, "INSERT OR IGNORE INTO PLAY_COUNTS(path, plays, last_played) VALUES(?1, ?2, ?3)", -1, &add, NULL) ==
                SQLITE_OK) {
            for (int i = 0; i < k.got.n; i++) {
                const OasisSyncTrack *t = &k.got.t[i];
                if (t->plays <= 0)
                    continue;
                snprintf(full, sizeof(full), "%s/%s", card, t->path);
                sqlite3_stmt *q = up;
                for (int pass = 0; pass < 2; pass++, q = add) {
                    sqlite3_reset(q);
                    sqlite3_bind_text(q, 1, full, -1, SQLITE_TRANSIENT);
                    sqlite3_bind_int(q, 2, t->plays);
                    sqlite3_bind_int64(q, 3, t->last_played);
                    if (sqlite3_step(q) == SQLITE_DONE && sqlite3_changes(db) > 0) {
                        plays++;
                        break;
                    }
                }
            }
        }
        sqlite3_finalize(up);
        sqlite3_finalize(add);
        sqlite3_exec(db, "COMMIT", NULL, NULL, NULL);
    }
    sqlite3_close(db);
    for (int i = 0; i < k.got.n; i++) {
        const OasisSyncTrack *t = &k.got.t[i];
        snprintf(full, sizeof(full), "%s/%s", card, t->path);
        /* Favourites, through the library, so favorites.txt keeps them (D61). */
        if (t->favorite >= 0 && library_fav_contains(full) != (t->favorite == 1)) {
            char name[256] = "", artist[256] = "";
            if (library_track_names(full, name, sizeof(name), artist, sizeof(artist)) || t->favorite == 0) {
                library_fav_toggle(full, name, artist);
                favorites++;
            }
        }
        /* Places: a book's, or an episode's. An episode's finished both ways (D436); a book's finished stays finished. */
        if (t->position >= 0 || t->finished >= 0) {
            char book[600];
            if (books_open && audiobookdb_book_for_file(full, book, sizeof(book))) {
                if (t->position < 0 && t->finished != 1)
                    continue;
                if (t->position >= 0)
                    audiobookdb_save_position(book, full, t->position);
                if (t->finished == 1 && !audiobookdb_is_folder_book(book) && !audiobookdb_is_finished(book))
                    audiobookdb_mark_finished(book);
                places++;
            } else if (podcast_db && podcast_index_take(podcast_db, full, t->position >= 0 ? (int)t->position : -1, t->finished) > 0) {
                places++;
                episodes_taken = true;
            }
        }
    }
    sync_free(&k.got);
    if (episodes_taken) { /* what the lists and the episode playing hold, read again, or the next save puts back the old */
        if (podcast_running)
            podcast_load_owed = true;
        else
            podcast_load();
    }
    if (favorites)
        favorites_save();
    if (plays || favorites || places || k.rated)
        lib_library_changed = true;
    lib_sonix_sync_took = (struct SyncTook){plays, favorites, places};
    printf("OASIS_SYNC take-in tracks=%d plays=%d favorites=%d places=%d ratings=%d\n", n, plays, favorites, places, k.rated);
    return n;
}
#endif
/* Covers against what the card has now (D468), on a made-up card of tools/pc-timing/covers-test.py's alone: the backend
 * check with OASIS_CHECK_COVERS set to steps, a comma between. Each cover there is one flat colour, so a line can say
 * which it is. */
#ifndef __mips__
void oasis_covers_check_files(const char *root, void (*service)(void)); /* ui.c: Files' own rule for its rows */
int oasis_covers_check_row(void); /* and its covers' size */
void oasis_covers_check_page(char which, void (*service)(void)); /* a page and what is playing, as they stand */
void lib_sonix_covers_check_begin(const char *data_dir) { /* the pass, as lib_sonix_open() has it */
    art_wanted = true;
    library_set_detect_retagged(true);
    snprintf(art_note, sizeof(art_note), "%s/art.txt", data_dir);
    pthread_t art;
    if (pthread_create(&art, NULL, art_thread, NULL) == 0)
        pthread_detach(art);
}
static const char *colour_of(int p) { /* an RGB565 pixel's nearest */
    static const struct {
        const char *name;
        int r, g, b;
    } C[] = {{"red", 255, 0, 0}, {"green", 0, 255, 0}, {"blue", 0, 0, 255}, {"yellow", 255, 255, 0}, {"cyan", 0, 255, 255},
             {"magenta", 255, 0, 255}, {"white", 255, 255, 255}, {"grey", 128, 128, 128}};
    int r = (p >> 11) * 255 / 31, g = (p >> 5 & 63) * 255 / 63, b = (p & 31) * 255 / 31, best = 0, least = 1 << 30;
    for (int i = 0; i < 8; i++) {
        int d = (r - C[i].r) * (r - C[i].r) + (g - C[i].g) * (g - C[i].g) + (b - C[i].b) * (b - C[i].b);
        if (d < least) {
            least = d;
            best = i;
        }
    }
    return C[best].name;
}
const char *lib_sonix_covers_check_colour(const lv_image_dsc_t *image) {
    const uint8_t *at = image->data + image->header.stride * (image->header.h / 2) + 2 * (image->header.w / 2);
    return colour_of(at[0] | at[1] << 8);
}
static const char *covers_check_made(int album, int size, void (*service)(void)) { /* as a list or Now Playing asks */
    const lv_image_dsc_t *image = cover(album, size);
    for (int i = 0; i < 1000 && !image && !cover_none(album, size); i++) {
        usleep(5000);
        service();
        image = cover(album, size);
        cover_release(album, size);
    }
    const char *said = image ? lib_sonix_covers_check_colour(image) : cover_none(album, size) ? "none" : "waiting";
    cover_release(album, size);
    return said;
}
void lib_sonix_covers_check(const char *steps, void (*service)(void)) {
    char all[600], *save = NULL;
    unsigned seen = 0;
    int kept[60], held = 0, marked = -1;
    snprintf(all, sizeof(all), "%s", steps);
    for (char *s = strtok_r(all, ",", &save); s; s = strtok_r(NULL, ",", &save)) {
        printf("OASIS_COVERS step|%s\n", s);
        if (!strcmp(s, "wait")) { /* until a pass has ended, and none is owed, asked for or under way for 0.3 s */
            int quiet = 0;
            for (int i = 0; i < 1600 && quiet < 60; i++) {
                service();
                quiet = art_ended != seen && !counts_running && !counts_stale && !art_asked && !art_working ? quiet + 1 : 0;
                usleep(5000);
            }
            if (quiet < 60)
                puts("OASIS_COVERS no pass ended");
            seen = art_ended;
        } else if (!strncmp(s, "scan-", 5)) { /* -card, -changes, and -quiet as Files asks after a move (D229) */
            files_scan_quiet = !strcmp(s, "scan-quiet");
            seen = art_ended;
            if (!scan(!strcmp(s, "scan-card") ? SCAN_CARD : SCAN_CHANGES, NULL, 0))
                puts("OASIS_COVERS scan refused");
            while (scan_run.running) {
                usleep(2000);
                service();
                scan_poll();
            }
        } else if (!strcmp(s, "hold") || !strcmp(s, "drop")) { /* Files' rows for every album, kept on the screen and let go */
            for (int i = 0, n = count(LIST_ALBUMS, -1); i < n; i++)
                if (*s == 'h' && held < 60 && strncmp(title((Item){ITEM_ALBUM, at(LIST_ALBUMS, -1, i)}), "Z filler", 8)) {
                    kept[held] = at(LIST_ALBUMS, -1, i);
                    cover_cached(kept[held++], oasis_covers_check_row());
                }
            for (; *s == 'd' && held; held--)
                cover_release(kept[held - 1], oasis_covers_check_row());
            for (int i = 0; i < 100; i++) {
                service();
                usleep(2000);
            }
        } else if (!strncmp(s, "song-", 5) || !strncmp(s, "song256-", 8)) {
            /* a song of an album before the album itself, as a queue put back at a start has it */
            char path[700];
            const char *song = strchr(s, '-') + 1;
            snprintf(path, sizeof(path), "%s/Music/%s", scan_card, song);
            int track = track_id(path, NULL, NULL), album = track_album(track), size = s[4] == '-' ? 64 : 256;
            if (album < 0)
                album = LIB_ART_SONG + track; /* D469 */
            else { /* Home's picks come to every window of a card this small, and in a larger library not to it */
                Row *r = &albums_table.rows[album];
                free(r->path);
                r->path = copy(path);
                r->by_song = 1;
            }
            for (int i = 0; i < 100 && !cover(album, size); i++) { /* no pass is begun while nothing is posted to this thread */
                cover_release(album, size);
                usleep(5000);
            }
            printf("OASIS_COVERS song|%s|%s\n", song, covers_check_made(album, size, service));
            cover_release(album, size);
        } else if (!strncmp(s, "mark-", 5)) { /* an album known from before a scan, as a pinned one is */
            for (int i = 0, n = count(LIST_ALBUMS, -1); i < n; i++)
                if (!strcmp(title((Item){ITEM_ALBUM, at(LIST_ALBUMS, -1, i)}), s + 5))
                    marked = at(LIST_ALBUMS, -1, i);
        } else if (!strcmp(s, "marked"))
            printf("OASIS_COVERS marked|%s\n", covers_check_made(marked, 64, service));
        else if (!strcmp(s, "page") || !strcmp(s, "songs") || !strcmp(s, "still")) /* Albums or Songs drawn, or what is on it now */
            oasis_covers_check_page(*s == 'p' ? 'a' : s[1] == 'o' ? 's' : 0, service);
        else if (!strncmp(s, "now-", 4)) { /* Now Playing with that song */
            char path[700];
            snprintf(path, sizeof(path), "%s/Music/%s", scan_card, s + 4);
            now = track_id(path, NULL, NULL);
            oasis_covers_check_page('n', service);
        }
        else if (!strcmp(s, "no-retag")) /* Notice retagged files, off */
            library_set_detect_retagged(false);
        else if (!strcmp(s, "edit")) { /* the card changed under the session, as over Wi-Fi or USB */
            if (system(getenv("OASIS_CHECK_COVERS_EDIT")))
                puts("OASIS_COVERS edit failed");
        } else if (!strcmp(s, "clear")) {
            if (!clear_library(true, false))
                puts("OASIS_COVERS clear refused");
        } else if (!strcmp(s, "files"))
            oasis_covers_check_files(scan_card, service);
        else if (!strcmp(s, "list")) { /* 64: a list's rows; 456: Now Playing's, past what the thumbnail cache keeps */
            for (int i = 0, n = count(LIST_ALBUMS, -1); i < n; i++) {
                int album = at(LIST_ALBUMS, -1, i);
                const char *name = title((Item){ITEM_ALBUM, album}), *row_has;
                if (!strncmp(name, "Z filler", 8))
                    continue;
                row_has = covers_check_made(album, 64, service);
                printf("OASIS_COVERS list|%s|%s|%s\n", name, row_has, covers_check_made(album, 456, service));
            }
        } else if (!strcmp(s, "sleeves")) { /* the packed ones (D418): of a flat colour every block has the same two */
            for (int i = 0, still = 0; i < 10000 && still < 50; i++) {
                still = flow_ready(0) && !flow_reading && flow_small ? still + 1 : 0;
                service();
                usleep(1000);
            }
            for (int i = 0, n = count(LIST_ALBUMS, -1), w, h; i < n; i++) {
                int album = at(LIST_ALBUMS, -1, i);
                const char *name = title((Item){ITEM_ALBUM, album});
                const uint8_t *packed = strncmp(name, "Z filler", 8) ? cover_packed(album, &w, &h) : NULL;
                if (packed)
                    printf("OASIS_COVERS sleeves|%s|%s\n", name, colour_of(packed[0] | packed[1] << 8));
            }
        } else
            puts("OASIS_COVERS no such step");
        fflush(stdout);
    }
}
#endif
