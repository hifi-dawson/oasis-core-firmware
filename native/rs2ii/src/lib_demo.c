/* The demonstration library behind lib.h: the fixture in library.inc and the
 * simulated queue in model.c. No audio, no card. */
#include "lib.h"
#include "name_holds.h"
#include "device.h"
#include "flow.h"
#include "name_order.h"
#include "pinyin.h"
#include "same_song.h"
#include "files.h"
#include "card_layout.h"
#include "ui.h"
#include <math.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <strings.h>

extern Model oasis;
const LibBackend *lib = &lib_demo;
volatile bool lib_covers_changed;
volatile bool lib_covers_replaced;
bool lib_subtitles_changed;
bool lib_library_changed;
LibImported lib_imported;
volatile uint32_t lib_list_moved_ms;
volatile uint32_t lib_list_fast_ms;
volatile uint32_t lib_flow_moved_ms;
volatile bool lib_flow_own;
volatile bool lib_song_by_album_artist;

/* Albums in the chosen order, optionally one artist's. */
static int order = ORDER_YEAR_UP;
static int sorting_artist = -1; /* one artist's albums: by artist is by year there, as in lib_sonix (D191) */
static bool ascending(int o, int a, int b) {
    if (o == ORDER_AZ)
        return strcmp(library[a].title, library[b].title) < 0;
    if (o == ORDER_ARTIST_AZ) {
        int by = strcmp(artist_names[library[a].artist], artist_names[library[b].artist]);
        if (by)
            return by < 0;
        if (library[a].year != library[b].year)
            return library[a].year < library[b].year;
        return strcmp(library[a].title, library[b].title) < 0;
    }
    if (library[a].year != library[b].year)
        return o == ORDER_YEAR_UP ? library[a].year < library[b].year : library[a].year > library[b].year;
    return a < b;
}
static bool before(int a, int b) {
    int o = order;
    if (sorting_artist >= 0 && (o == ORDER_ARTIST_AZ || o == ORDER_ARTIST_ZA))
        o = o == ORDER_ARTIST_AZ ? ORDER_YEAR_UP : ORDER_YEAR_DOWN;
    if (sorting_artist >= 0 && o == ORDER_ADDED) /* one artist's: by year, newest first, as in lib_sonix (D288) */
        o = ORDER_YEAR_DOWN;
    if (o == ORDER_ADDED) /* the fixture's albums came onto the card in their order: the last the newest (D288) */
        return a > b;
    if (o == ORDER_ZA) /* the A to Z list read backwards, as Sonix reads it */
        return ascending(ORDER_AZ, b, a);
    if (o == ORDER_ARTIST_ZA)
        return ascending(ORDER_ARTIST_AZ, b, a);
    return ascending(o, a, b);
}
static void album_order(int o) { order = o; }
/* The fixture's playlists: made a day apart, changed when something is added. */
static int playlist_sort, manual_order[PLAYLIST_COUNT] = {0, 1, 2};
static long made[PLAYLIST_COUNT] = {300, 100, 200}, changed[PLAYLIST_COUNT] = {300, 100, 200}, clock_now = 1000;
static void playlist_order(int o) { playlist_sort = o; }
/* The fixture's playlists as edited (D41): new names, and those deleted. */
static char renamed[PLAYLIST_COUNT][64];
static bool deleted[PLAYLIST_COUNT];
static const char *playlist_name(int p) {
    return renamed[p][0] ? renamed[p] : playlist_names[p];
}
static int sort_playlist_ids(int *ids, int count);
static long name_rank(int p) {
    long rank = 0;
    for (int i = 0; i < PLAYLIST_COUNT; i++)
        rank += name_order(playlist_name(i), playlist_name(p)) < 0;
    return rank;
}
static long playlist_key(int p) {
    switch (playlist_sort) {
    case PLAYLIST_ORDER_ZA:
        return -name_rank(p);
    case PLAYLIST_ORDER_CREATED_NEW:
        return -made[p];
    case PLAYLIST_ORDER_CREATED_OLD:
        return made[p];
    case PLAYLIST_ORDER_MODIFIED_NEW:
        return -changed[p];
    case PLAYLIST_ORDER_MODIFIED_OLD:
        return changed[p];
    case PLAYLIST_ORDER_MANUAL:
        for (int i = 0; i < PLAYLIST_COUNT; i++)
            if (manual_order[i] == p)
                return i;
        return p;
    default:
        return name_rank(p);
    }
}
static int sorted_playlists(int *ids) {
    int n = 0;
    for (int i = 0; i < PLAYLIST_COUNT; i++)
        if (!deleted[i])
            ids[n++] = i;
    return sort_playlist_ids(ids, n);
}
static int sort_playlist_ids(int *ids, int count) {
    (void)count;
    for (int i = 1; i < count; i++) /* three of them: insertion sort */
        for (int j = i; j > 0 && playlist_key(ids[j]) < playlist_key(ids[j - 1]); j--) {
            int t = ids[j];
            ids[j] = ids[j - 1];
            ids[j - 1] = t;
        }
    return count;
}
static bool playlist_move(int from, int to) {
    if (playlist_sort != PLAYLIST_ORDER_MANUAL || from < 0 || to < 0 || from >= PLAYLIST_COUNT ||
        to >= PLAYLIST_COUNT)
        return false;
    int p = manual_order[from];
    memmove(manual_order + (from < to ? from : to + 1), manual_order + (from < to ? from + 1 : to),
            (size_t)(from < to ? to - from : from - to) * sizeof(int));
    manual_order[to] = p;
    return true;
}
static int albums(int artist, int *ids) {
    int n = 0;
    for (int a = 0; a < ALBUM_COUNT; a++)
        if (artist < 0 || library[a].artist == artist)
            ids[n++] = a;
    sorting_artist = artist;
    for (int i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++)
            if (before(ids[j], ids[i])) {
                int t = ids[i];
                ids[i] = ids[j];
                ids[j] = t;
            }
    return n;
}
static int favorites(int *ids) {
    int n = 0;
    for (int t = 0; t < TRACK_COUNT; t++)
        if (oasis.favorite[t])
            ids[n++] = t;
    return n;
}
/* What the fixture's search finds: names holding the text, case aside. */
static char search_text[64];
static void search(const char *text) {
    snprintf(search_text, sizeof(search_text), "%s", text ? text : "");
}
static bool holds(const char *name) { return name_holds(name, search_text); }
/* Cleared (D60): the library's lists are empty until a scan of the card;
 * playlists, which are the person's own, keep what they hold. */
static bool demo_empty;
/* Podcasts (D68): three shows' folders on the pretend card, covers borrowed
 * from the albums. Newest first in each but the one told in order (D427). */
bool demo_no_podcasts;
/* Playback refused, as a player in DAC mode refuses it (D56, D400). */
bool demo_refuses_play;
/* Deleted from the player (D280): their files gone from the pretend card, and so from the lists. The test puts them back. */
bool demo_episode_gone[EPISODE_COUNT];
static bool episode_here(int e) { return e >= 0 && e < EPISODE_COUNT && !demo_episode_gone[e]; }
static const struct {
    const char *title;
    int cover;
    bool in_order; /* D427: its episodes numbered, the oldest the first */
} shows[SHOW_COUNT] = {{"Field Notes", 0, false}, {"Small Rooms", 2, true}, {"The Long Wave", 5, false}};
static const struct {
    const char *title;
    int show, seconds;
    long date;
    bool video; /* D334: a video file, its sound played and its cover shown */
} episodes[EPISODE_COUNT] = {
    {"Rivers in Spring", 0, 1800, 1792000000},  {"The Quiet Season", 0, 2400, 1790000000},
    {"Salt Marsh", 0, 2100, 1788000000},        {"Winter Birds", 0, 1500, 1786000000},
    {"A Room Above the Bakery", 1, 1200, 1791000000}, {"The Last Tenant", 1, 1500, 1787000000},
    {"Keys, Landlords and the Long Way Round the Old Town", 1, 900, 1783000000},               {"Standing Waves", 2, 3000, 1793000000, true},
    {"Night Signals", 2, 3300, 1789500000, true},     {"The Lighthouse Band", 2, 2700, 1785000000},
    {"Static", 2, 3600, 1781000000},            {"First Transmission", 2, 2400, 1779000000},
};
static struct {
    int at;
    bool played;
    int heard;
} episode_state[EPISODE_COUNT] = {[1] = {.at = 900, .heard = 2}, [3] = {.played = true},
                                  [8] = {.at = 1500, .heard = 3}, [10] = {.played = true},
                                  [11] = {.played = true}};
typedef struct {
    const char *title, *author, *series, *summary;
    int cover, parts, seconds, chapters; /* seconds: each file's length; chapters: marks in a one-file book */
} DemoBook;
static const DemoBook books[BOOK_COUNT] = {
    {"The Long Road North", "Ada Moore", "Northern Skies",
     "A courier carries one letter across a frozen country, and learns what it says only at the end.", 1, 1, 3600,
     6},
    {"Cold Harbour", "Ada Moore", "Northern Skies",
     "The second winter: the harbour freezes, the town waits, and the letter has an answer.", 4, 5, 1500, 0},
    {"Quiet Water", "Ben Hale", "", "Essays on rivers, mills and the people who listen to them.", 6, 1, 2400, 0},
    {"Small Hours", "Ada Moore", "", "Short stories set between midnight and dawn.", 3, 1, 1800, 4},
    {"The Lantern Keeper", "Cleo Vance", "",
     "A lighthouse, a storm that does not end, and a keeper who has stopped counting the days.", 7, 1, 5400, 12},
};
static struct {
    int part, at;     /* where it was left */
    bool finished;
    int heard;        /* when last heard: higher is later */
} book_state[BOOK_COUNT] = {{0, 1460, false, 3}, {2, 300, false, 2}, {0, 0, false, 0}, {0, 0, true, 1}, {0, 0, false, 0}};
bool demo_album_artists_fewer;
static int list(ListKind kind, int owner, int *ids) {
    int n = 0;
    if (demo_empty && kind != LIST_PLAYLISTS && kind != LIST_PLAYLIST_TRACKS && kind != LIST_SEARCH_PLAYLISTS)
        return 0;
    switch (kind) {
    case LIST_ALBUMS:
        return albums(owner, ids);
    case LIST_ARTISTS:
    case LIST_ALL_ARTISTS:
        for (; n < ARTIST_COUNT - (kind == LIST_ARTISTS && demo_album_artists_fewer); n++)
            ids[n] = n;
        return n;
    case LIST_GENRES:
        for (; n < 3; n++)
            ids[n] = n;
        return n;
    case LIST_GENRE_ALBUMS:
        for (int i = 0; i < ALBUM_COUNT; i++)
            if (i % 3 == owner)
                ids[n++] = i;
        return n;
    case LIST_GENRE_TRACKS: /* of a record of more than one, its last is tagged with no genre */
        for (int i = 0; i < ALBUM_COUNT; i++)
            for (int k = 0; i % 3 == owner && k < library[i].count - (library[i].count > 1); k++)
                ids[n++] = library[i].first + k;
        return n;
    case LIST_RECENT_ALBUMS: /* the fixture's albums came onto the card in their order: the last the newest (D288) */
        for (; n < ALBUM_COUNT; n++)
            ids[n] = ALBUM_COUNT - 1 - n;
        return n;
    case LIST_MOST_PLAYED:
        for (; n < 5; n++)
            ids[n] = n * 2;
        return n;
    case LIST_HISTORY:
        for (; n < 4; n++)
            ids[n] = TRACK_COUNT - 1 - n;
        return n;
    case LIST_TRACKS:
        for (; n < TRACK_COUNT; n++)
            ids[n] = n;
        return n;
    case LIST_ALBUM_TRACKS:
        if (owner < 0 || owner >= ALBUM_COUNT)
            return 0;
        for (; n < library[owner].count; n++)
            ids[n] = library[owner].first + n;
        return n;
    case LIST_ARTIST_TRACKS:
        for (int i = 0; i < TRACK_COUNT; i++)
            if (library[tracks[i].album].artist == owner)
                ids[n++] = i;
        return n;
    case LIST_FAVORITES:
        return favorites(ids);
    case LIST_PLAYLISTS:
        return sorted_playlists(ids);
    case LIST_SEARCH_ARTISTS:
        for (int i = 0; i < ARTIST_COUNT; i++)
            if (holds(artist_names[i]))
                ids[n++] = i;
        return n;
    case LIST_SEARCH_ALBUMS:
        for (int i = 0; i < ALBUM_COUNT; i++)
            if (holds(library[i].title))
                ids[n++] = i;
        return n;
    case LIST_SEARCH_TRACKS:
        for (int i = 0; i < TRACK_COUNT; i++)
            if (holds(tracks[i].title))
                ids[n++] = i;
        return n;
    case LIST_SEARCH_PLAYLISTS: {
        int sorted[PLAYLIST_COUNT], live = sorted_playlists(sorted);
        for (int i = 0; i < live; i++)
            if (holds(playlist_name(sorted[i])))
                ids[n++] = sorted[i];
        return n;
    }
    case LIST_PLAYLIST_TRACKS:
        if (owner < 0 || owner >= PLAYLIST_COUNT)
            return 0;
        for (; n < oasis.playlists[owner].count; n++)
            ids[n] = oasis.playlists[owner].tracks[n];
        return n;
    default: /* the books (D67) have lists of their own */
        return 0;
    }
    return 0;
}
static int book_list(ListKind kind, int owner, int *ids);
/* The shows by name (as the fixture has them), and episodes newest first or,
 * begun ones, last heard first. */
static int podcast_list(ListKind kind, int owner, int *ids) {
    int n = 0;
    if (demo_no_podcasts)
        return 0;
    if (kind == LIST_SHOWS) { /* those with an episode still on the card */
        for (int s = 0; s < SHOW_COUNT; s++)
            for (int e = 0; e < EPISODE_COUNT; e++)
                if (episodes[e].show == s && episode_here(e)) {
                    ids[n++] = s;
                    break;
                }
        return n;
    }
    for (int e = 0; e < EPISODE_COUNT; e++)
        if (episode_here(e) &&
            (kind == LIST_EPISODES_LATEST || (kind == LIST_EPISODES && episodes[e].show == owner) ||
             (kind == LIST_EPISODES_STARTED && episode_state[e].at && !episode_state[e].played)))
            ids[n++] = e;
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0; j--) {
            int x = ids[j - 1], y = ids[j];
            bool swap = kind == LIST_EPISODES_STARTED ? episode_state[x].heard < episode_state[y].heard
                        : kind == LIST_EPISODES && shows[owner].in_order ? episodes[x].date > episodes[y].date
                                                      : episodes[x].date < episodes[y].date;
            if (!swap)
                break;
            ids[j - 1] = y;
            ids[j] = x;
        }
    return n;
}
static int list_any(ListKind kind, int owner, int *ids) {
    if (LIST_IS_PODCASTS(kind))
        return podcast_list(kind, owner, ids);
    if (LIST_IS_BOOKS(kind))
        return demo_empty ? 0 : book_list(kind, owner, ids);
    return list(kind, owner, ids);
}
int lib_demo_counted;
bool lib_demo_one_album;
static int count(ListKind kind, int owner) {
    if (lib_demo_counted && (kind == LIST_ARTIST_TRACKS || (owner < 0 && (kind <= LIST_TRACKS || kind == LIST_FAVORITES || kind == LIST_PLAYLISTS || kind == LIST_ALL_ARTISTS))))
        return lib_demo_counted;
    if (lib_demo_one_album && kind == LIST_ALBUMS && owner >= 0)
        return 1;
    int ids[TRACK_COUNT + ALBUM_COUNT];
    return list_any(kind, owner, ids);
}
unsigned lib_demo_album_reads;
static int at(ListKind kind, int owner, int position) {
    lib_demo_album_reads += kind == LIST_ALBUMS && owner < 0;
    int ids[TRACK_COUNT + ALBUM_COUNT];
    int n = list_any(kind, owner, ids);
    return position >= 0 && position < n ? ids[position] : -1;
}
/* The fixture's letter: its first, capital; digits and marks '#'. It sorts by plain strcmp, so no article is
 * skipped, unlike Sonix, whose collation and letters both skip them. */
static char letter(const char *name) {
    char c = name[0];
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c >= 'A' && c <= 'Z' ? c : '#';
}
/* Only the albums by name or by artist, so the letter picker has a list to test on; the fixture's other
 * lists are not in name order. The counts in A-Z order, whichever way the list runs, as Sonix's are. */
static bool buckets(ListKind kind, int owner, int counts[LIB_INDEX_SLOTS]) {
    if (kind != LIST_ALBUMS || owner >= 0 || ORDER_UNLETTERED(order))
        return false;
    memset(counts, 0, sizeof(int) * LIB_INDEX_SLOTS);
    bool by_artist = order == ORDER_ARTIST_AZ || order == ORDER_ARTIST_ZA;
    for (int a = 0; a < ALBUM_COUNT; a++) {
        char c = letter(by_artist ? artist_names[library[a].artist] : library[a].title);
        counts[c >= 'A' && c <= 'Z' ? c - 'A' + 1 : 0]++;
    }
    return true;
}
/* The fixture's ids are its array indexes, the same every run. */
static bool item_key(Item i, char *out, size_t size) {
    return item_valid(i) && snprintf(out, size, "%d", i.id) < (int)size;
}
static int item_from_key(ItemType type, const char *key) {
    char *end;
    long id = strtol(key, &end, 10);
    return !*end && item_valid((Item){type, (int)id}) ? (int)id : -1;
}
static const char *title(Item i);
int lib_demo_artist_albums[ARTIST_COUNT];
static void subtitle(Item i, char *buf, size_t n) {
    if (!item_valid(i))
        snprintf(buf, n, "%s", "");
    else if (i.type == ITEM_ALBUM)
        snprintf(buf, n, "%s", title((Item){ITEM_ARTIST, library[i.id].artist}));
    else if (i.type == ITEM_ARTIST) {
        int count = 0;
        for (int j = 0; j < ALBUM_COUNT; j++)
            if (library[j].artist == i.id)
                count++;
        if (lib_demo_artist_albums[i.id])
            count = lib_demo_artist_albums[i.id];
        snprintf(buf, n, "%d album%s", count, count == 1 ? "" : "s");
    } else if (i.type == ITEM_PLAYLIST)
        snprintf(buf, n, "%d tracks", oasis.playlists[i.id].count);
    else if (i.type == ITEM_BOOK)
        snprintf(buf, n, "%s", books[i.id].author);
    else if (i.type == ITEM_SHOW) {
        int count = 0;
        for (int e = 0; e < EPISODE_COUNT; e++)
            count += episodes[e].show == i.id;
        snprintf(buf, n, "%d episodes", count);
    } else if (i.type == ITEM_EPISODE)
        snprintf(buf, n, "%s", shows[episodes[i.id].show].title);
    else
        snprintf(buf, n, "%s", artist_names[library[tracks[i.id].album].artist]);
}
/* What each playlist shows (D267). A picture "made" here is one of the fixture's covers, chosen by the file's name;
 * a name with "bad" in it cannot be used, as a file that is no picture. Done at once, and said at the next look. */
static int cover_kind[PLAYLIST_COUNT] = {PLAYLIST_COVER_DEFAULT, PLAYLIST_COVER_DEFAULT, PLAYLIST_COVER_DEFAULT};
static unsigned cover_picture[PLAYLIST_COUNT];
static int cover_state;
static int playlist_cover(int p) {
    return p >= 0 && p < PLAYLIST_COUNT ? cover_kind[p] : PLAYLIST_COVER_DEFAULT;
}
static void playlist_cover_set(int p, int kind) {
    if (p >= 0 && p < PLAYLIST_COUNT && kind != PLAYLIST_COVER_IMAGE)
        cover_kind[p] = kind;
}
static bool playlist_cover_pick(int p, const char *path) {
    if (p < 0 || p >= PLAYLIST_COUNT || cover_state == PLAYLIST_ART_WORKING)
        return false;
    if (strstr(path, "bad"))
        cover_state = PLAYLIST_ART_FAILED;
    else {
        cover_kind[p] = PLAYLIST_COVER_IMAGE;
        cover_picture[p] = (unsigned)strlen(path);
        cover_state = PLAYLIST_ART_DONE;
    }
    return true;
}
static int playlist_cover_state(void) {
    int s = cover_state;
    if (s == PLAYLIST_ART_DONE || s == PLAYLIST_ART_FAILED)
        cover_state = PLAYLIST_ART_IDLE;
    return s;
}
static int album_of(Item i) {
    if (i.type == ITEM_GENRE || (i.type == ITEM_TRACK && i.id >= 0 && i.id == lib_demo_single))
        return -1;
    if (i.type == ITEM_PLAYLIST && item_valid(i) && cover_kind[i.id] != PLAYLIST_COVER_FIRST)
        return cover_kind[i.id] == PLAYLIST_COVER_IMAGE ? LIB_ART_PLAYLIST + (int)cover_picture[i.id] : -1;
    if (i.type == ITEM_BOOK)
        return item_valid(i) ? books[i.id].cover : -1;
    if (i.type == ITEM_SHOW)
        return item_valid(i) ? shows[i.id].cover : -1;
    if (i.type == ITEM_EPISODE)
        return item_valid(i) ? shows[episodes[i.id].show].cover : -1;
    return item_valid(i) ? item_album(i) : -1;
}
static int artist_of(Item i) {
    if (!item_valid(i))
        return -1;
    if (i.type == ITEM_ARTIST)
        return i.id;
    return library[item_album(i)].artist;
}
static int album_year(int album) {
    return album >= 0 && album < ALBUM_COUNT ? library[album].year : 0;
}
static void album_details(int album, bool genre, char *out, size_t size) {
    const Album *a = &library[album];
    char songs[64]; /* in the reader's language (D500) */
    snprintf(songs, sizeof(songs), oasis_words(a->count == 1 ? "1 track" : "%d tracks"), a->count);
    if (genre)
        snprintf(out, size, "%d / %s\n%s / FLAC", a->year, a->genre, songs);
    else
        snprintf(out, size, "%d\n%s / FLAC", a->year, songs);
}
/* The fixture's albums are numbered in order, one disc each but Glass /
 * Light, which has two of three tracks, and Night Forms, three of two, two
 * and one. */
static void track_place(int album, int position, int *disc, int *number) {
    *disc = 1;
    *number = 0;
    if (album < 0 || album >= ALBUM_COUNT || position < 0 || position >= library[album].count)
        return;
    if (album == 5) {
        *disc = position / 3 + 1;
        *number = position % 3 + 1;
    } else if (album == 7) {
        *disc = position / 2 + 1;
        *number = position % 2 + 1;
    } else
        *number = position + 1;
}
/* The fixture's years, ascending, each with its albums. */
static int album_years(int *years, int *counts, int max) {
    int n = 0;
    for (int year = 1900; year < 2100; year++) {
        int c = 0;
        for (int a = 0; a < ALBUM_COUNT; a++)
            c += library[a].year == year;
        if (c && n < max) {
            years[n] = year;
            counts[n++] = c;
        }
    }
    return n;
}
static DarwinState darwin_preview;
bool demo_as_r1, demo_as_ap80, demo_as_m1plus, demo_as_r3p2, demo_as_f28;
static bool darwin(DarwinState *out) {
    *out = darwin_preview;
    return !demo_as_r1 && !demo_as_ap80 && !demo_as_m1plus && !demo_as_r3p2 && !demo_as_f28;
}
/* The R1's converter, or the AP80 Pro Max's ES9219C (D180), a preview like Darwin's: nothing is changed
 * but these numbers. */
static DacState dac_preview;
static bool dac(DacState *out) {
    *out = dac_preview;
    out->filters = demo_as_ap80 || demo_as_f28 ? 2 : demo_as_m1plus ? 8 : DAC_FILTERS;
    out->has_nos = !demo_as_ap80 && !demo_as_m1plus && !demo_as_f28;
    out->balanced = demo_as_ap80 || demo_as_m1plus || demo_as_r3p2;
    out->has_dsd_gain = !demo_as_m1plus && !demo_as_f28;
    out->cs43198 = demo_as_r3p2; /* D236: the R1's filters and NOS, on both sockets */
    out->es9018k2m = demo_as_f28; /* D261, D265: two filters and two gains */
    if (out->filter >= out->filters)
        out->filter = 0;
    if (!out->has_nos)
        out->nos = false;
    return demo_as_r1 || demo_as_ap80 || demo_as_m1plus || demo_as_r3p2 || demo_as_f28;
}
static void set_dac(const DacState *d) { dac_preview = *d; }
static void set_darwin(const DarwinState *d) { darwin_preview = *d; }
static const char *darwin_filter_name(int i) {
    static const char *const names[DARWIN_FILTERS] = {
        "Darwin Default",
        "Darwin 1: linear phase, sharp roll-off",
        "Darwin 2: linear phase, sharp late roll-off",
        "Darwin 3: linear phase, short ring",
        "Darwin 4: linear phase, short ring, late roll-off",
        "Darwin 5: minimum phase, sharp roll-off",
        "Darwin 6: minimum phase, sharp late roll-off",
        "Darwin 7: minimum phase, short ring",
        "Darwin 8: minimum phase, short ring, late roll-off",
        "Darwin 9: zero-order hold (NOS)",
        "Darwin 10: Darwin Ultra"};
    return i >= 0 && i < DARWIN_FILTERS ? names[i] : "";
}
int demo_named_track = -1; /* the checks': a track by a longer name (D429) */
const char *demo_named;
Item demo_named_item[2] = {{ITEM_ALBUM, -1}, {ITEM_ALBUM, -1}}; /* and any two others (D442) */
const char *demo_named_is[2];
static const char *title(Item i) {
    if (i.type == ITEM_TRACK && i.id >= 0 && i.id == demo_named_track)
        return demo_named;
    for (int k = 0; k < 2; k++)
        if (i.id >= 0 && i.type == demo_named_item[k].type && i.id == demo_named_item[k].id)
            return demo_named_is[k];
    static const char *const GENRES[3] = {"Ambient", "Jazz", "Rock"};
    if (i.type == ITEM_GENRE)
        return i.id >= 0 && i.id < 3 ? GENRES[i.id] : "Unknown";
    if (i.type == ITEM_BOOK && item_valid(i))
        return books[i.id].title;
    if (i.type == ITEM_SHOW && item_valid(i))
        return shows[i.id].title;
    if (i.type == ITEM_EPISODE && item_valid(i))
        return episodes[i.id].title;
    return i.type == ITEM_PLAYLIST && item_valid(i) ? playlist_name(i.id) : item_title(i);
}
static int rename_playlist(int p, const char *name) {
    if (p < 0 || p >= PLAYLIST_COUNT || deleted[p] || !name[0] || strlen(name) >= sizeof(renamed[p]))
        return -1;
    for (int i = 0; i < PLAYLIST_COUNT; i++)
        if (i != p && !deleted[i] && !strcasecmp(playlist_name(i), name))
            return -1;
    snprintf(renamed[p], sizeof(renamed[p]), "%s", name);
    changed[p] = ++clock_now;
    return p;
}
static bool delete_playlist(int p) {
    if (p < 0 || p >= PLAYLIST_COUNT || deleted[p])
        return false;
    deleted[p] = true;
    cover_kind[p] = PLAYLIST_COVER_DEFAULT; /* its cover goes with it (D267) */
    return true;
}
static bool remove_from_playlist(int p, int place) {
    if (p < 0 || p >= PLAYLIST_COUNT || place < 0 || place >= oasis.playlists[p].count)
        return false;
    Playlist *l = &oasis.playlists[p];
    memmove(l->tracks + place, l->tracks + place + 1, (size_t)(l->count - place - 1) * sizeof(int));
    l->count--;
    changed[p] = ++clock_now;
    return true;
}
static bool move_in_playlist(int p, int from, int to) {
    if (p < 0 || p >= PLAYLIST_COUNT)
        return false;
    Playlist *l = &oasis.playlists[p];
    if (from < 0 || to < 0 || from >= l->count || to >= l->count)
        return false;
    int t = l->tracks[from];
    memmove(l->tracks + (from < to ? from : to + 1), l->tracks + (from < to ? from + 1 : to),
            (size_t)(from < to ? to - from : from - to) * sizeof(int));
    l->tracks[to] = t;
    changed[p] = ++clock_now;
    return true;
}
/* An add that waits for an answer (D461). */
int demo_song_as = -1, demo_song_is = -1;
SongAsk demo_song_ask;
static struct {
    int playlist, count, tracks[TRACK_COUNT];
    bool same[TRACK_COUNT];
    SongAsk ask;
} asks;
static uint64_t song_of(int t) {
    if (t == demo_song_as)
        t = demo_song_is;
    const char *artist = artist_names[library[tracks[t].album].artist];
    return same_song_key(tracks[t].title, artist, artist, lib_song_by_album_artist);
}
static int add_ids(int p, const int *ids, int count) {
    int added = 0;
    for (int i = 0; i < count; i++)
        added += playlist_add(&oasis, p, (Item){ITEM_TRACK, ids[i]});
    if (added)
        changed[p] = ++clock_now;
    return added;
}
static int add_items_to_playlist(int p, const Item *items, int count) {
    if (p < 0 || p >= PLAYLIST_COUNT)
        return -1;
    const Playlist *l = &oasis.playlists[p];
    memset(&asks, 0, sizeof(asks));
    asks.playlist = p;
    for (int i = 0; i < count; i++) {
        int ids[TRACK_COUNT], n = selection(&oasis, items[i], ids);
        for (int j = 0; j < n; j++) {
            bool has = false;
            for (int k = 0; k < l->count; k++)
                has |= l->tracks[k] == ids[j];
            for (int k = 0; k < asks.count; k++)
                has |= asks.tracks[k] == ids[j];
            if (has)
                continue;
            for (int k = 0; k < l->count && !asks.same[asks.count]; k++)
                if (song_of(l->tracks[k]) == song_of(ids[j])) {
                    asks.same[asks.count] = true;
                    if (!asks.ask.same++)
                        snprintf(asks.ask.album, sizeof(asks.ask.album), "%s", library[tracks[l->tracks[k]].album].title);
                }
            asks.tracks[asks.count++] = ids[j];
        }
    }
    if (!asks.ask.same)
        return add_ids(p, asks.tracks, asks.count);
    asks.ask.count = asks.count;
    snprintf(asks.ask.playlist, sizeof(asks.ask.playlist), "%s", lib->title((Item){ITEM_PLAYLIST, p}));
    snprintf(asks.ask.title, sizeof(asks.ask.title), "%s", tracks[asks.tracks[0] == demo_song_as ? demo_song_is : asks.tracks[0]].title);
    return asks.count;
}
static int add_to_playlist(int p, Item item) { return add_items_to_playlist(p, &item, 1); }
static bool playlist_ask(SongAsk *out) {
    const SongAsk *ask = demo_song_ask.count ? &demo_song_ask : &asks.ask;
    if (ask->same && out)
        *out = *ask;
    return ask->same > 0;
}
static bool playlist_answer(int how) {
    for (int i = 0; i < asks.count && asks.ask.same; i++)
        if (how == SONGS_ALL || (how == SONGS_NEW && !asks.same[i]))
            add_ids(asks.playlist, &asks.tracks[i], 1);
    memset(&asks, 0, sizeof(asks));
    memset(&demo_song_ask, 0, sizeof(demo_song_ask));
    return true;
}
/* From the last place to the first, so each place is still where the list showed it. */
static int place_down(const void *a, const void *b) { return *(const int *)b - *(const int *)a; }
static int remove_places(int p, const int *places, int count) {
    int *order = count > 0 ? malloc((size_t)count * sizeof(int)) : NULL, removed = 0;
    if (!order)
        return 0;
    memcpy(order, places, (size_t)count * sizeof(int));
    qsort(order, (size_t)count, sizeof(int), place_down);
    for (int i = 0; i < count; i++)
        if (!i || order[i] != order[i - 1])
            removed += remove_from_playlist(p, order[i]);
    free(order);
    return removed;
}
int demo_playlist_made = -1; /* what making one gives, for a check: the fixture's are fixed */
static int create_playlist(const char *name) {
    (void)name;
    return demo_playlist_made;
}
static bool favorite(int t) {
    return t >= 0 && t < TRACK_COUNT && oasis.favorite[t];
}
static bool set_favorite(int t, bool on) {
    if (t < 0 || t >= TRACK_COUNT)
        return false;
    oasis.favorite[t] = on;
    return true;
}
static int demo_rating[TRACK_COUNT]; /* D290 */
static int rating(int t) { return t >= 0 && t < TRACK_COUNT ? demo_rating[t] : 0; }
static bool set_rating(int t, int stars) {
    if (t < 0 || t >= TRACK_COUNT || stars < 0 || stars > 5)
        return false;
    demo_rating[t] = stars;
    return true;
}

/* Six exact drawing sizes, loaded once per album/size on demand. No per-frame
 * transforms. The entire cache is bounded to 3,075,152 bytes of pixel data. */
static const int cover_sizes[] = {64, 88, 145, 164, 206, 300};
static lv_image_dsc_t art_cache[ALBUM_COUNT][6];
bool lib_demo_large_wait, lib_demo_small_wait;
int lib_demo_late_album = -1;
bool lib_demo_late_none;
static const lv_image_dsc_t *cover(int album, int size);
/* The wall's large one (D121): the fixture's largest, blown up. A few sizes an album, each kept: a narrower screen has
 * more than one size the fixture lacks on show at once (the wall's 146 and Immersive's 312 on the AP80, D175), and a
 * size made again in another's place would change a picture still being drawn. Pocket's 240x320 shows up to five of
 * one album's at once (Now Playing's 240, Home's card 56, a row's 40, the bottom bar's 30, a result's): eight (D257). */
#define LARGE_SIZES 8
static const lv_image_dsc_t *cover_large(int album, int size) {
    static lv_image_dsc_t large[ALBUM_COUNT][LARGE_SIZES];
    static unsigned next_slot[ALBUM_COUNT];
    if (lib_demo_large_wait) /* as one being made does */
        return NULL;
    for (int i = 0; i < LARGE_SIZES; i++)
        if (large[album][i].data && (int)large[album][i].header.w == size)
            return &large[album][i];
    lv_image_dsc_t *image = &large[album][next_slot[album]++ % LARGE_SIZES];
    free((void *)image->data);
    const uint16_t *from = (const uint16_t *)cover(album, 300)->data;
    uint16_t *to = malloc((size_t)size * size * 2);
    assert(to);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
            to[y * size + x] = from[(y * 300 / size) * 300 + x * 300 / size];
    *image = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC,
                                         .cf = LV_COLOR_FORMAT_RGB565,
                                         .w = size,
                                         .h = size,
                                         .stride = size * 2},
                              .data_size = (size_t)size * size * 2,
                              .data = (const uint8_t *)to};
    return image;
}
/* In its own shape (D449): two albums are not square, if a check names them, their pictures cut from the fixture's. */
int lib_demo_wide_album = -1, lib_demo_tall_album = -1;
static const lv_image_dsc_t *cover_own(int album, int size) {
    static lv_image_dsc_t made[2][2];
    const lv_image_dsc_t *from = cover(album, size);
    bool wide = album == lib_demo_wide_album;
    if (!from || (!wide && album != lib_demo_tall_album))
        return from;
    lv_image_dsc_t *image = &made[wide][size == 256];
    int w = wide ? size : size * 2 / 3, h = wide ? size * 9 / 16 : size;
    uint16_t *to = (uint16_t *)image->data;
    if (!to)
        to = malloc((size_t)w * h * 2);
    assert(to && (size == 164 || size == 256));
    for (int y = 0; y < h; y++)
        memcpy(to + y * w, (const uint16_t *)from->data + (y + (size - h) / 2) * size + (size - w) / 2, (size_t)w * 2);
    *image = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, .w = w, .h = h, .stride = w * 2},
                              .data_size = (size_t)w * h * 2, .data = (const uint8_t *)to};
    return image;
}
/* The checks' song of no album (D469), which has the next album's cover for its own picture. */
int lib_demo_single = -1;
static int song_art(int track) { return track >= 0 && track == lib_demo_single ? LIB_ART_SONG + track : -1; }
static int demo_art(int album) {
    return LIB_ART_IS_SONG(album) ? (tracks[album - LIB_ART_SONG].album + 1) % ALBUM_COUNT : album;
}
bool lib_demo_covers_busy;
int lib_demo_large_refs[ALBUM_COUNT];
static bool covers_quiet(void) { return !lib_demo_covers_busy; }
static const lv_image_dsc_t *cover(int album, int size) {
    album = demo_art(album);
    if (size > 480 && size < LIB_COVER_SOON && album >= 0 && album < ALBUM_COUNT)
        lib_demo_large_refs[album]++;
    if (size < 0)
        return cover_own(album, -size);
    if (LIB_ART_IS_PLAYLIST(album)) /* a playlist's chosen picture (D267) */
        album = (album - LIB_ART_PLAYLIST) % ALBUM_COUNT;
    bool fixture = false;
    for (int i = 0; i < 6; i++)
        fixture |= cover_sizes[i] == size;
    if (size > 480 || (!fixture && size != 480)) /* and a size the fixture lacks: a shorter screen's Now Playing (D171) */
        return cover_large(album, size);
    if (size == 206 && lib_demo_small_wait)
        return NULL;
    if (album == lib_demo_late_album || (lib_demo_flow_late && (size == 164 || size == 256)))
        return NULL;
    if (size == 480) /* the screensaver: the largest the demo has */
        size = 300;
    int variant = -1;
    for (int i = 0; i < 6; i++)
        if (cover_sizes[i] == size)
            variant = i;
    assert(album >= 0 && album < ALBUM_COUNT && variant >= 0);
    lv_image_dsc_t *image = &art_cache[album][variant];
    if (!image->data) {
        char path[64];
        snprintf(path, sizeof(path), "art/%d-%d.rgb565", album, size);
        FILE *file = fopen(path, "rb");
        assert(file);
        size_t bytes = (size_t)size * size * 2;
        uint8_t *data = malloc(bytes);
        assert(data && fread(data, 1, bytes, file) == bytes);
        assert(!fclose(file));
        *image = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC,
                                             .cf = LV_COLOR_FORMAT_RGB565,
                                             .w = size,
                                             .h = size,
                                             .stride = size * 2},
                                  .data_size = bytes,
                                  .data = data};
    }
    return image;
}
static void cover_release(int album, int size) {
    album = demo_art(album);
    /* The fixture's art stays loaded; the large ones' holds are counted for the checks. */
    if (size > 480 && size < LIB_COVER_SOON && album >= 0 && album < ALBUM_COUNT) {
        lib_demo_large_refs[album]--;
        assert(lib_demo_large_refs[album] >= 0);
    }
}
static bool cover_none(int album, int size) {
    (void)size;
    return lib_demo_late_none && album == lib_demo_late_album;
}
/* Sleeves' packed covers (D418): the fixture's, packed once. lib_demo_flow_late has its own covers on their way, and
 * lib_demo_flow_small says whether the packed ones are there. */
bool lib_demo_flow_late, lib_demo_flow_small = true;
static bool flow_ready(int here) {
    (void)here;
    return true;
}
bool lib_demo_flow_unread;
static int flow_album(int position, int count) {
    if (lib_demo_flow_unread || count != ALBUM_COUNT)
        return -1;
    lib_demo_album_reads--; /* from memory, as Sonix's is */
    return at(LIST_ALBUMS, -1, position);
}
static const uint8_t *cover_packed(int album, int *w, int *h) {
    static uint8_t packed[ALBUM_COUNT][FLOW_PACK_BYTES];
    static bool made[ALBUM_COUNT];
    if (!lib_demo_flow_small || album < 0 || album >= ALBUM_COUNT)
        return NULL;
    if (w)
        *w = *h = FLOW_PACK_SIDE;
    if (lib_flow_own && (album == lib_demo_wide_album || album == lib_demo_tall_album)) {
        static uint8_t own[FLOW_PACK_BYTES * 2];
        static uint16_t whole[FLOW_PACK_SIDE * FLOW_PACK_SIDE];
        bool late = lib_demo_flow_late;
        lib_demo_flow_late = false;
        const lv_image_dsc_t *from = cover(album, -FLOW_PACK_SIDE);
        lib_demo_flow_late = late;
        uint8_t *to = own + (album == lib_demo_wide_album ? 0 : FLOW_PACK_BYTES);
        flow_stretch((const uint16_t *)from->data, (int)from->header.w, (int)from->header.h, (int)from->header.stride / 2, whole);
        flow_pack(whole, FLOW_PACK_SIDE, to);
        if (w)
            *w = (int)from->header.w, *h = (int)from->header.h;
        return to;
    }
    if (!made[album]) {
        bool late = lib_demo_flow_late;
        lib_demo_flow_late = false;
        const lv_image_dsc_t *from = cover(album, FLOW_PACK_SIDE);
        lib_demo_flow_late = late;
        assert(from && from->header.w == FLOW_PACK_SIDE && from->header.h == FLOW_PACK_SIDE);
        flow_pack((const uint16_t *)from->data, (int)from->header.stride / 2, packed[album]);
        made[album] = true;
    }
    return packed[album];
}
static void packed_coming(const int *albums, int n) {
    for (int i = 0; i < n; i++)
        assert(albums[i] >= 0 && albums[i] < ALBUM_COUNT);
}
/* From the card's cache alone (D406): the fixture is all cached but the album the checks say is not. */
int lib_demo_uncached_album = -1;
static const lv_image_dsc_t *cover_cached(int album, int size) {
    album = demo_art(album);
    if (album == lib_demo_uncached_album)
        return NULL;
    if (size < LIB_COVER_SOON)
        return cover(album, size);
    static lv_image_dsc_t soon[ALBUM_COUNT]; /* D453: from the smallest, so that it can be told from the large one */
    size -= LIB_COVER_SOON;
    lv_image_dsc_t *image = &soon[album];
    if (image->data && (int)image->header.w == size)
        return image;
    free((void *)image->data);
    const uint16_t *from = (const uint16_t *)cover(album, 64)->data;
    uint16_t *to = malloc((size_t)size * size * 2);
    assert(to);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
            to[y * size + x] = from[(y * 64 / size) * 64 + x * 64 / size];
    *image = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, .w = size, .h = size, .stride = size * 2},
                              .data_size = (size_t)size * size * 2, .data = (const uint8_t *)to};
    return image;
}

/* ---- Audiobooks (D67): five on the pretend card. Three by one author, two
 * of them a series; one in five files; one heard to the end; covers borrowed
 * from the albums. A book plays apart from the music queue, as on the card,
 * where a book replaces the queue with its own files. ---- */
static int book_loaded = -1, book_heard = 3, book_rewind_s = 5;
static bool book_playing;
static bool book_started(int b) {
    return !book_state[b].finished && (book_state[b].part || book_state[b].at);
}
static const char *book_name_of(int b, int kind) {
    return kind == BOOK_AUTHORS ? books[b].author : books[b].series;
}
static int book_names(int kind, char (*names)[BOOK_NAME], int *counts, int max) {
    int n = 0;
    for (int b = 0; b < BOOK_COUNT; b++) {
        const char *name = book_name_of(b, kind);
        if (!name[0])
            continue;
        int i = 0;
        while (i < n && strcmp(names[i], name))
            i++;
        if (i == n) {
            if (n == max)
                continue;
            snprintf(names[n], BOOK_NAME, "%s", name);
            counts[n++] = 0;
        }
        counts[i]++;
    }
    return n;
}
/* LIST_BOOKS and the author's and series' lists, as the card has them. */
static int book_list(ListKind kind, int owner, int *ids) {
    int n = 0;
    if (kind == LIST_BOOKS) {
        for (int b = 0; b < BOOK_COUNT; b++)
            if (owner == BOOKS_ALL || (owner == BOOKS_STARTED && book_started(b)) ||
                (owner == BOOKS_FINISHED && book_state[b].finished))
                ids[n++] = b;
        for (int i = 1; i < n; i++) /* all by title; the rest last heard first */
            for (int j = i; j > 0; j--) {
                int x = ids[j - 1], y = ids[j];
                bool swap = owner == BOOKS_ALL ? strcmp(books[x].title, books[y].title) > 0
                                               : book_state[x].heard < book_state[y].heard;
                if (!swap)
                    break;
                ids[j - 1] = y;
                ids[j] = x;
            }
        return n;
    }
    char names[BOOK_COUNT][BOOK_NAME];
    int counts[BOOK_COUNT];
    int kinds = book_names(kind == LIST_AUTHOR_BOOKS ? BOOK_AUTHORS : BOOK_SERIES, names, counts, BOOK_COUNT);
    for (int b = 0; owner >= 0 && owner < kinds && b < BOOK_COUNT; b++)
        if (!strcmp(book_name_of(b, kind == LIST_AUTHOR_BOOKS ? BOOK_AUTHORS : BOOK_SERIES), names[owner]))
            ids[n++] = b;
    return n;
}
static int book_count(void) { return demo_empty ? 0 : BOOK_COUNT; }
static bool book_info(int b, BookInfo *out) {
    if (b < 0 || b >= BOOK_COUNT)
        return false;
    memset(out, 0, sizeof(*out));
    snprintf(out->author, sizeof(out->author), "%s", books[b].author);
    out->started = book_started(b);
    out->finished = book_state[b].finished;
    out->parts = books[b].parts > 1 ? books[b].parts : 0;
    out->part = book_state[b].part;
    out->left_at = book_state[b].at;
    snprintf(out->summary, sizeof(out->summary), "%s", books[b].summary);
    return true;
}
static int episode_loaded = -1, episode_heard = 3, episode_rewind_s = 5;
static void book_unload(void) {
    book_loaded = episode_loaded = -1;
    book_playing = false;
}
static bool book_play(int b, int part) {
    if (demo_refuses_play || b < 0 || b >= BOOK_COUNT)
        return false;
    if (part >= 0) {
        book_state[b].part = part < books[b].parts ? part : 0;
        book_state[b].at = 0;
    }
    if (book_state[b].finished) /* a finished book starts over */
        book_state[b].part = book_state[b].at = 0;
    book_state[b].finished = false;
    book_state[b].heard = ++book_heard;
    book_unload();
    book_loaded = b;
    book_playing = true;
    oasis.playing = false; /* the music stops for it */
    return true;
}
static void book_now(BookNow *out) {
    memset(out, 0, sizeof(*out));
    out->book = book_loaded;
    out->episode = episode_loaded;
    out->chapter = -1;
    if (book_loaded < 0)
        return;
    const DemoBook *b = &books[book_loaded];
    int at = book_state[book_loaded].at;
    out->parts = b->parts > 1 ? b->parts : 0;
    out->part = book_state[book_loaded].part;
    out->chapters = b->chapters;
    if (b->chapters) {
        int length = b->seconds / b->chapters;
        out->chapter = at / length < b->chapters ? at / length : b->chapters - 1;
        snprintf(out->chapter_title, sizeof(out->chapter_title), "Chapter %d", out->chapter + 1);
        out->chapter_start = out->chapter * length;
        out->chapter_end = out->chapter + 1 < b->chapters ? (out->chapter + 1) * length : b->seconds;
    }
}
static bool book_chapter(int index, char *title, size_t size, int *start) {
    if (book_loaded < 0 || index < 0 || index >= books[book_loaded].chapters)
        return false;
    snprintf(title, size, "Chapter %d", index + 1);
    *start = index * (books[book_loaded].seconds / books[book_loaded].chapters);
    return true;
}
static bool book_part(int b, int index, char *title, size_t size) {
    if (b < 0 || b >= BOOK_COUNT || index < 0 || index >= books[b].parts || books[b].parts < 2)
        return false;
    snprintf(title, size, "Part %d", index + 1);
    return true;
}
static void book_finish(int b) {
    if (b >= 0 && b < BOOK_COUNT) {
        book_state[b].finished = true;
        book_state[b].part = book_state[b].at = 0;
        if (b == book_loaded)
            book_unload();
    }
}
static void book_restart(int b) {
    if (b >= 0 && b < BOOK_COUNT) {
        book_state[b].finished = false;
        book_state[b].part = book_state[b].at = 0;
    }
}
static void book_settings(int speed, int rewind) {
    (void)speed; /* nothing is heard in the demo */
    book_rewind_s = rewind;
}
/* Podcasts (D68). */
static int episode_count(void) {
    int n = 0;
    for (int e = 0; !demo_no_podcasts && e < EPISODE_COUNT; e++)
        n += episode_here(e);
    return n;
}
static bool episode_info(int e, EpisodeInfo *out) {
    if (!episode_here(e))
        return false;
    memset(out, 0, sizeof(*out));
    out->show = episodes[e].show;
    out->date = episodes[e].date;
    out->left_at = episode_state[e].at;
    out->length = episode_state[e].at || episode_state[e].played ? episodes[e].seconds : 0;
    out->played = episode_state[e].played;
    out->started = episode_state[e].at && !episode_state[e].played;
    out->video = episodes[e].video;
    return true;
}
static bool show_counts(int show, int *all, int *fresh) {
    if (show < 0 || show >= SHOW_COUNT)
        return false;
    *all = *fresh = 0;
    for (int e = 0; e < EPISODE_COUNT; e++)
        if (episodes[e].show == show && episode_here(e)) {
            (*all)++;
            *fresh += !episode_state[e].played && !episode_state[e].at;
        }
    return true;
}
static int podcast_list(ListKind kind, int owner, int *ids);
static int show_from(int show, bool *in_order) {
    int ids[EPISODE_COUNT], n = show >= 0 && show < SHOW_COUNT ? podcast_list(LIST_EPISODES, show, ids) : 0;
    *in_order = n && shows[show].in_order;
    for (int i = 0; i < n && *in_order; i++)
        if (!episode_state[ids[i]].played)
            return ids[i];
    return n ? ids[0] : -1;
}
static bool episode_play(int e) {
    if (demo_refuses_play || e < 0 || e >= EPISODE_COUNT)
        return false;
    if (episode_state[e].played) /* heard already: from its start */
        episode_state[e].played = false;
    episode_state[e].heard = ++episode_heard;
    book_unload();
    episode_loaded = e;
    book_playing = true;
    oasis.playing = false;
    return true;
}
static void episode_mark(int e, bool played) {
    if (e >= 0 && e < EPISODE_COUNT) {
        episode_state[e].played = played;
        if (played)
            episode_state[e].at = 0;
    }
}
static void episode_restart(int e) {
    if (e >= 0 && e < EPISODE_COUNT) {
        episode_state[e].played = false;
        episode_state[e].at = 0;
    }
}
static void show_mark(int show, bool played) {
    for (int e = 0; e < EPISODE_COUNT; e++)
        if (episodes[e].show == show)
            episode_mark(e, played);
}
/* The pretend card's Podcast folder (D280): a folder to a show, an episode a file named for its title, which the test
 * makes there to be deleted. */
extern const char *demo_files_root;
static bool episode_path(int e, char *out, size_t size) {
    if (!episode_here(e))
        return false;
    return snprintf(out, size, "%s/Podcast/%s/%s.mp3", demo_files_root, shows[episodes[e].show].title, episodes[e].title) <
           (int)size;
}
static void episode_settings(int speed, int rewind) {
    (void)speed;
    episode_rewind_s = rewind;
}
static int podcast_look_ticks;
static void podcasts_look(void) { podcast_look_ticks = 3; }
static bool podcasts_busy(void) { return podcast_look_ticks > 0; }
/* Replay gain measured (D148): what the check sets, to see each state the row can show. */
LibRg lib_demo_rg = {.known = true, .tracks = 50, .missing = 12, .measured = 3, .silent = 1, .left = 12};
static void rg_state(LibRg *out) {
    *out = lib_demo_rg;
    out->on = oasis.rg_measure;
    out->files = oasis.rg_files;
}
static void rg_rescan(int kind) { lib_demo_rg.rescan = kind; }
/* Statistics and Duplicates (D291): the fixture's tracks in made-up formats, one file not on the card, and the first
 * track twice, as a FLAC and an MP3. The check sets how far the work has got. */
int demo_tools_state = LIB_TOOLS_DONE;
bool demo_no_duplicates;
static void stats(LibStats *out) {
    memset(out, 0, sizeof(*out));
    out->state = demo_tools_state;
    for (int t = 0; t < TRACK_COUNT; t++) {
        bool mp3 = t % 7 == 3, high = t % 3 == 0;
        tools_count(&out->stats, mp3 ? TOOLS_MP3 : TOOLS_FLAC, mp3 ? "a.mp3" : "a.flac", mp3 ? 0 : high ? 96000 : 44100,
                    mp3 ? 0 : high ? 24 : 16);
        out->stats.bytes += (long long)tracks[t].seconds * (mp3 ? 40000 : high ? 600000 : 110000);
    }
    tools_count(&out->stats, TOOLS_DSD, "a.dsf", 2822400, 1);
    out->stats.bytes += 180000000;
    tools_sort(&out->stats);
    out->stats.files = out->stats.tracks;
    out->stats.checked = demo_tools_state == LIB_TOOLS_DONE ? out->stats.files : out->stats.files / 2;
    out->stats.missing = 1;
}
static int duplicates(int *state) {
    *state = demo_tools_state;
    return demo_tools_state == LIB_TOOLS_DONE && !demo_no_duplicates ? 1 : 0;
}
static int duplicate_group(int group, char *title, size_t title_size, char *artist, size_t artist_size, LibCopy *copies, int max) {
    if (group || demo_no_duplicates || max < 2)
        return 0;
    const Album *a = &library[tracks[0].album];
    snprintf(title, title_size, "%s", tracks[0].title);
    snprintf(artist, artist_size, "%s", artist_names[a->artist]);
    copies[0] = (LibCopy){.track = 0, .bytes = 61234567};
    snprintf(copies[0].format, sizeof(copies[0].format), "FLAC · 24-bit · 96 kHz");
    snprintf(copies[0].where, sizeof(copies[0].where), "Music/%s/%s/01 %s.flac", artist_names[a->artist], a->title, tracks[0].title);
    copies[1] = (LibCopy){.track = 0, .bytes = 9123456};
    snprintf(copies[1].format, sizeof(copies[1].format), "MP3");
    snprintf(copies[1].where, sizeof(copies[1].where), "Downloads/%s.mp3", tracks[0].title);
    return 2;
}
static void podcast_tick(void) {
    if (podcast_look_ticks && !--podcast_look_ticks)
        lib_library_changed = true;
}
/* The episode's clock; it ends where it is, heard. */
static bool episode_tick(int seconds) {
    if (episode_loaded < 0 || !book_playing)
        return false;
    int e = episode_loaded;
    episode_state[e].at += seconds;
    if (episode_state[e].at < episodes[e].seconds)
        return false;
    episode_mark(e, true);
    book_playing = false;
    return true;
}
/* The book's clock: on to its next file at the end of one, finished after the last. */
static bool book_tick(int seconds) {
    if (book_loaded < 0 || !book_playing)
        return false;
    int b = book_loaded;
    book_state[b].at += seconds;
    if (book_state[b].at < books[b].seconds)
        return false;
    if (book_state[b].part + 1 < books[b].parts) {
        book_state[b].part++;
        book_state[b].at = 0;
    } else
        book_finish(b);
    return true;
}
static bool playing(void) { return book_loaded >= 0 || episode_loaded >= 0 ? book_playing : oasis.playing; }
int demo_queue_says; /* the checks': how many tracks the queue says it has, 0 for those it has */
static int queue_count(void) { return demo_queue_says ? demo_queue_says : oasis.queue_count; }
static int queue_track(int i) { return i >= 0 && i < oasis.queue_count ? oasis.queue[i].track : -1; }
static int queue_current(void) { return oasis.current; }
static int now_track(void) {
    return book_loaded < 0 && episode_loaded < 0 && oasis.queue_count ? oasis.queue[oasis.current].track : -1;
}
static int elapsed(void) {
    return book_loaded >= 0      ? book_state[book_loaded].at
           : episode_loaded >= 0 ? episode_state[episode_loaded].at
                                 : oasis.elapsed;
}
static int duration(void) {
    if (book_loaded >= 0)
        return books[book_loaded].seconds;
    if (episode_loaded >= 0)
        return episodes[episode_loaded].seconds;
    int t = now_track();
    return t >= 0 ? tracks[t].seconds : 0;
}
const char *demo_format = "";
bool demo_mqa;
static void format(char *out, size_t size) { snprintf(out, size, "%s", demo_format); }
static bool now_mqa(void) { return demo_mqa; }
/* The fixture's queue says where it came from by what it holds. */
static void playing_from(char *kind, size_t kind_size, char *title, size_t title_size) {
    int album = oasis.queue_count ? tracks[oasis.queue[0].track].album : -1;
    for (int i = 1; album >= 0 && i < oasis.queue_count; i++)
        if (tracks[oasis.queue[i].track].album != album)
            album = -1;
    if (album >= 0 && oasis.queue_count == library[album].count) {
        snprintf(kind, kind_size, "Album");
        snprintf(title, title_size, "%s", library[album].title);
        return;
    }
    for (int p = 0; p < PLAYLIST_COUNT; p++) {
        const Playlist *l = &oasis.playlists[p];
        bool same = l->count == oasis.queue_count;
        for (int i = 0; same && i < l->count; i++)
            same = l->tracks[i] == oasis.queue[i].track;
        if (same && l->count) {
            snprintf(kind, kind_size, "Playlist");
            snprintf(title, title_size, "%s", playlist_names[p]);
            return;
        }
    }
    snprintf(kind, kind_size, "Queue");
    snprintf(title, title_size, "Your mix");
}
/* Simulated, like the rest of the fixture's playback. */
static bool shuffled;
static int repeating;
static void modes(bool *shuffle, int *repeat) {
    *shuffle = shuffled;
    *repeat = repeating;
}
static void set_modes(bool shuffle, int repeat) {
    shuffled = shuffle;
    repeating = repeat;
}
static bool play(Item item, int index) {
    if (demo_refuses_play)
        return false;
    if (item.type == ITEM_BOOK)
        return book_play(item.id, -1);
    if (item.type == ITEM_EPISODE)
        return episode_play(item.id);
    if (!item_valid(item))
        return false;
    book_unload();
    play_item(&oasis, item, index);
    return true;
}
static int demo_replay_gain, demo_balance, demo_limits[LIB_OUTPUTS] = {100, 100, 100};
static bool demo_balance_on, demo_limit_on;
static int replay_gain(void) {
    return demo_replay_gain;
}
static void replay_gain_set(int mode) {
    demo_replay_gain = mode;
}
static int demo_preamp; /* D287 */
static int replay_gain_preamp(void) {
    return demo_preamp;
}
static bool replay_gain_now(int *hundredths) { /* the fixture's tracks are all tagged -6.50 dB (D289) */
    *hundredths = -650 + demo_preamp * 10;
    return demo_replay_gain != 0 && now_track() >= 0;
}
static void replay_gain_preamp_set(int tenths) {
    demo_preamp = tenths < -LIB_PREAMP_MOST ? -LIB_PREAMP_MOST : tenths > LIB_PREAMP_MOST ? LIB_PREAMP_MOST : tenths;
}
static void balance_now(bool *on, int *tenths) {
    *on = demo_balance_on;
    *tenths = demo_balance;
}
static void balance_change(bool on, int tenths) {
    demo_balance_on = on;
    demo_balance = tenths;
}
static void limit_now(bool *on, int percent[LIB_OUTPUTS]) {
    *on = demo_limit_on;
    memcpy(percent, demo_limits, sizeof(demo_limits));
}
static void limit_enable(bool on) {
    demo_limit_on = on;
}
static void limit_change(int output, int percent) {
    if (output >= 0 && output < LIB_OUTPUTS)
        demo_limits[output] = percent;
}
static int demo_play_settings[PLAY_SETTINGS] = {[PLAY_GAPLESS] = 1, [PLAY_RESUME] = 1, [PLAY_DRE] = 1, [PLAY_REMOTE] = 1}; /* D168, D170 */
static int play_setting(int which) {
    if (which == PLAY_DRE && !demo_as_r1 && !demo_as_r3p2) /* DRE is the R1's converter's, and the R3 Pro II's (D236) */
        return -1;
    if (which == PLAY_DIGITAL_OUT && !oasis_device()->digital_out) /* D494 */
        return -1;
    if (which == PLAY_DSD_SENT && demo_play_settings[PLAY_DSD_PCM]) /* and as set: a USB-C DAC with no volume control (D483) */
        return 1;
    return which >= 0 && which < PLAY_SETTINGS ? demo_play_settings[which] : 0;
}
static void play_setting_set(int which, int value) {
    int block = demo_play_settings[PLAY_LINEOUT_BLOCK]; /* refused, as the engine refuses it: with no jack to drive */
    if (which == PLAY_LINEOUT && value && block && block != 3)
        return;
    if (value && (which == PLAY_SHUFFLE_ALBUMS || which == PLAY_NEXT_IN_ORDER)) /* never both (D450) */
        demo_play_settings[which == PLAY_SHUFFLE_ALBUMS ? PLAY_NEXT_IN_ORDER : PLAY_SHUFFLE_ALBUMS] = 0;
    if (which >= 0 && which < PLAY_SETTINGS)
        demo_play_settings[which] = value;
}
int lib_demo_cards;
static int system_details(LibDetail *out, int max) {
    static const char *const LINES[][2] = {{"Device", "HiBy RS2 II"}, {"Serial number", "RS2II000000"}, {"Firmware build", "021120262041"}, {"Card", "211.4 GB of 238.3 GB used"}, {"Second card slot", "Empty"}};
    int n = 0;
    for (; n < 5 && n < max; n++) {
        snprintf(out[n].name, sizeof(out[n].name), "%s", LINES[n][0]);
        snprintf(out[n].value, sizeof(out[n].value), "%s", LINES[n][1]);
    }
    if (n == 5) { /* as the library says them */
        if (lib_demo_cards == 2)
            snprintf(out[3].value, sizeof(out[3].value), "%s", oasis_words("No card"));
        else
            oasis_card_words(out[3].value, sizeof(out[3].value), "211.4 GB", "238.3 GB", lib_demo_cards == 1);
        if (lib_demo_cards == 1)
            oasis_card_words(out[4].value, sizeof(out[4].value), "12.0 GB", "58.2 GB", false);
        else
            snprintf(out[4].value, sizeof(out[4].value), "%s", oasis_words(lib_demo_cards ? "A card" : "Empty"));
    }
    return n;
}
int lib_demo_format;
static int track_details(int track, LibDetail *out, int max) {
    static const struct {
        const char *codec;
        int bits;
        double khz;
        int channels;
    } KINDS[] = {{"FLAC", 16, 44.1, 2}, {"DSD64", 1, 2822.4, 2}, {"", 24, 96, 1}, {"FLAC", 24, 48, 6}};
    static const char *const LINES[][2] = {{"Artist", "Arden"}, {"Format", "FLAC, 16 bit, 44.1 kHz, 2 channels"}, {"Bitrate", "904 kbps"},
                                           {"Length", "4:12"}, {"Track gain", "-6.39 dB, peak 0.950"}, /* from the tags */
                                           {"Measured album gain", "-7.78 dB, peak 0.983"}, /* measured on the player (D148) */
                                           {"Size", "28.6 MB"}, {"File", "Music/Arden/Night Forms/02 A much longer name than fits on one line.flac"}};
    if (track < 0 || track >= TRACK_COUNT)
        return 0;
    int n = 0;
    for (; n < (int)(sizeof(LINES) / sizeof(LINES[0])) && n < max; n++) {
        snprintf(out[n].name, sizeof(out[n].name), "%s", LINES[n][0]);
        snprintf(out[n].value, sizeof(out[n].value), "%s", LINES[n][1]);
    }
    /* As the library says them. */
    if (max > 1)
        oasis_format_words(out[1].value, sizeof(out[1].value), KINDS[lib_demo_format].codec, KINDS[lib_demo_format].bits, KINDS[lib_demo_format].khz,
                           KINDS[lib_demo_format].channels);
    if (max > 5) {
        oasis_gain_words(out[4].value, sizeof(out[4].value), -6.39, 0.950);
        oasis_gain_words(out[5].value, sizeof(out[5].value), -7.78, 0.983);
    }
    return n;
}
static long long history_when(int position) {
    return (long long)time(NULL) - position * 30000;
}
static void forget_list(ListKind kind) {
    (void)kind;
}
static bool play_list(ListKind kind, int owner, int position) {
    if (kind == LIST_MOST_PLAYED || kind == LIST_HISTORY)
        return play((Item){ITEM_TRACK, at(kind, owner, position)}, 0);
    if (LIST_IS_BOOKS(kind)) {
        int b = at(kind, owner, position);
        return b >= 0 && book_play(b, -1);
    }
    if (LIST_IS_PODCASTS(kind))
        return kind != LIST_SHOWS && episode_play(at(kind, owner, position));
    book_unload();
    switch (kind) {
    case LIST_ALBUM_TRACKS:
        return play((Item){ITEM_ALBUM, owner}, position);
    case LIST_PLAYLIST_TRACKS:
        return play((Item){ITEM_PLAYLIST, owner}, position);
    case LIST_GENRE_TRACKS: { /* all of them, one after another */
        int n = count(kind, owner);
        if (position < 0 || position >= n || !play((Item){ITEM_TRACK, at(kind, owner, 0)}, 0))
            return false;
        for (int i = 1; i < n; i++)
            enqueue(&oasis, (Item){ITEM_TRACK, at(kind, owner, i)}, false);
        oasis.current = position;
        return true;
    }
    default: {
        /* The fixture plays one track from the flat lists, as it always has. */
        int t = at(kind, owner, position);
        return t >= 0 && play((Item){ITEM_TRACK, t}, 0);
    }
    }
}
/* Shuffle albums (D407), the simple way the fixture plays: the album the queue is, when it is one whole album in order. */
static int queue_album(void) {
    int album = oasis.queue_count ? tracks[oasis.queue[0].track].album : -1;
    for (int i = 0; album >= 0 && i < oasis.queue_count; i++)
        if (oasis.queue[i].track != library[album].first + i)
            album = -1;
    return album >= 0 && oasis.queue_count == library[album].count ? album : -1;
}
/* One of a list's albums at random, never `avoid` while there is another. */
static int random_album_of(ListKind kind, int owner, int avoid) {
    int n = count(kind, owner);
    if (n <= 0)
        return -1;
    int pick = at(kind, owner, rand() % n);
    for (int k = 0; n > 1 && pick == avoid && k < n; k++)
        pick = at(kind, owner, k);
    return pick;
}
static bool play_random_album(ListKind kind, int owner) {
    if (demo_refuses_play || (kind != LIST_ALBUMS && kind != LIST_GENRE_ALBUMS))
        return false;
    int t = now_track(), album = random_album_of(kind, owner, t >= 0 ? tracks[t].album : -1);
    if (album < 0)
        return false;
    shuffled = false;
    return play((Item){ITEM_ALBUM, album}, 0);
}
static bool toggle(void) {
    if (demo_refuses_play)
        return false;
    if (episode_loaded >= 0) {
        int *at = &episode_state[episode_loaded].at;
        if (!book_playing)
            *at = *at > episode_rewind_s ? *at - episode_rewind_s : 0;
        book_playing = !book_playing;
    } else if (book_loaded >= 0) { /* a paused book goes back a few seconds as it plays again */
        if (!book_playing)
            book_state[book_loaded].at = book_state[book_loaded].at > book_rewind_s
                                             ? book_state[book_loaded].at - book_rewind_s
                                             : 0;
        book_playing = !book_playing;
    } else if (oasis.queue_count)
        oasis.playing = !oasis.playing;
    else
        return false;
    return true;
}
static bool previous_again(void) { return episode_loaded < 0 && book_loaded < 0 && oasis.queue_count && oasis.elapsed > 3; }
static void step(int direction) {
    if (episode_loaded >= 0)
        return; /* the keys skip in it */
    if (direction < 0 && previous_again()) { /* the track again (D426) */
        oasis.elapsed = 0;
        if (!oasis.skip_stays_paused)
            oasis.playing = true;
    } else if (book_loaded < 0) {
        int album = queue_album();
        if (direction > 0 && demo_play_settings[PLAY_SHUFFLE_ALBUMS] && album >= 0 && oasis.current == oasis.queue_count - 1) {
            bool was = oasis.playing; /* Next on an album's last track: another at random (D407) */
            play((Item){ITEM_ALBUM, random_album_of(LIST_ALBUMS, -1, album)}, 0);
            if (oasis.skip_stays_paused)
                oasis.playing = was;
            return;
        }
        if (demo_play_settings[PLAY_NEXT_IN_ORDER] && album >= 0 && /* the one beside it in the Album order (D450) */
            oasis.current == (direction > 0 ? oasis.queue_count - 1 : 0)) {
            bool was = oasis.playing;
            int here = 0, n = count(LIST_ALBUMS, -1);
            while (here < n && at(LIST_ALBUMS, -1, here) != album)
                here++;
            here += direction;
            if (here >= 0 && here < n) {
                play((Item){ITEM_ALBUM, at(LIST_ALBUMS, -1, here)}, direction > 0 ? 0 : count(LIST_ALBUM_TRACKS, at(LIST_ALBUMS, -1, here)) - 1);
                if (oasis.skip_stays_paused)
                    oasis.playing = was;
                return;
            }
            if (direction > 0)
                return; /* the last: what plays goes on */
        }
        advance(&oasis, direction);
        if (!oasis.skip_stays_paused) /* as a skip starts the music on the player */
            oasis.playing = true;
    } else if (direction > 0 || book_state[book_loaded].at < 3) /* a part on, or back */
        book_play(book_loaded, book_state[book_loaded].part + direction < 0 ? 0 : book_state[book_loaded].part + direction);
    else
        book_state[book_loaded].at = 0;
}
static void seek(int seconds) {
    if (episode_loaded >= 0)
        episode_state[episode_loaded].at = seconds < 0                               ? 0
                                           : seconds < episodes[episode_loaded].seconds ? seconds
                                                                                        : episodes[episode_loaded].seconds - 1;
    else if (book_loaded >= 0)
        book_state[book_loaded].at = seconds < 0 ? 0 : seconds < books[book_loaded].seconds ? seconds
                                                                                            : books[book_loaded].seconds - 1;
    else if (oasis.queue_count)
        oasis.elapsed = seconds;
}
static int add(Item item, bool next) { return enqueue(&oasis, item, next); }
/* A selection (D155): the queue made of them all, or each queued in turn. Those to go next are put in
 * last first, each straight after what plays, so they end up in their order. */
static bool play_items(const Item *items, int count) {
    if (demo_refuses_play)
        return false;
    book_unload();
    oasis.queue_count = oasis.current = oasis.elapsed = 0;
    for (int i = 0; i < count; i++)
        enqueue(&oasis, items[i], false);
    oasis.playing = oasis.queue_count > 0;
    return oasis.playing;
}
static int add_items(const Item *items, int count, bool next) {
    if (!oasis.queue_count)
        next = false; /* nothing to go after: in order from the start */
    int added = 0;
    for (int i = 0; i < count; i++)
        added += enqueue(&oasis, items[next ? count - 1 - i : i], next);
    return added;
}
static bool queue_select(int v) {
    if (demo_refuses_play || v < 0 || v >= oasis.queue_count)
        return false;
    book_unload();
    oasis.current = v;
    oasis.elapsed = 0;
    oasis.playing = true;
    return true;
}
static void move(int from, int to) { queue_move(&oasis, from, to); }
static void remove_entry(int index) { queue_remove(&oasis, index); }
static void insert_entry(int track, int index) { queue_insert(&oasis, track, index); }
int demo_long_track = -1; /* the checks': a track of over an hour */
static int track_seconds(int t) { return t < 0 || t >= TRACK_COUNT ? 0 : t == demo_long_track ? 3727 : tracks[t].seconds; }
static bool lengths_came(void) { return false; }
static int clear_upcoming(void) {
    int n = oasis.queue_count - oasis.current - 1;
    if (n <= 0)
        return 0;
    oasis.queue_count = oasis.current + 1;
    return n;
}
/* Scanning (D60), pretended: a run takes eight passes of the loop (a capture
 * is three), and the card is a few folders. What the last run was asked to
 * read is kept for the test. */
char demo_scanned[256];
static LibScan demo_run = {.tracks = 42};
static int demo_ticks;
static bool scan(int kind, const char *const *folders, int count) {
    /* As Sonix: nothing to look for changes in, or read again, in an empty library. */
    if (demo_run.running || kind < SCAN_CARD || kind > SCAN_ORGANIZE || (demo_empty && kind != SCAN_CARD))
        return false;
    demo_scanned[0] = 0;
    for (int i = 0; kind == SCAN_FOLDERS && i < count; i++)
        snprintf(demo_scanned + strlen(demo_scanned), sizeof(demo_scanned) - strlen(demo_scanned), "%s%s",
                 i ? ";" : "", folders[i]);
    demo_run.running = true;
    demo_run.kind = kind;
    demo_run.found = 0;
    demo_run.total = 0;
    demo_ticks = 0;
    return true;
}
static void scan_stop(void) { demo_ticks = 99; }
/* Covers being made after a scan (D281): what the test sets, to see the words each place shows. */
int demo_art_done, demo_art_total;
bool demo_art_making;
static void scan_state(LibScan *out) {
    *out = demo_run;
    out->art_done = demo_art_done;
    out->art_total = demo_art_total;
    out->art_making = demo_art_making;
}
static void scan_retagged(bool on) { (void)on; }
static void scan_tick(void) {
    if (!demo_run.running)
        return;
    demo_run.found += 14;
    if (demo_run.kind == SCAN_CARD && demo_ticks >= 1) /* counted a little after it starts */
        demo_run.total = 448;
    snprintf(demo_run.folder, sizeof(demo_run.folder), "Music/Arden");
    if (++demo_ticks < (demo_run.kind == SCAN_CARD ? 32 : 8))
        return;
    demo_run.stopped = demo_ticks > 90; /* scan_stop's */
    demo_run.running = false;
    demo_run.ended = true;
    demo_run.added = demo_run.kind == SCAN_CARD ? 42 : demo_run.kind == SCAN_CHANGES ? 2 : demo_run.kind == SCAN_BOOKS ? BOOK_COUNT : 0;
    demo_run.removed = demo_run.kind == SCAN_CHANGES ? 1 : 0;
    demo_run.updated = demo_run.kind == SCAN_FOLDERS ? 5 : 0;
    demo_run.ms = 1200;
    demo_run.runs++;
    if (demo_run.kind == SCAN_CARD && !demo_run.stopped) {
        demo_run.tracks = 42;
        demo_empty = false;
    }
    lib_library_changed = true;
}
/* Playlists and .m3u files (D154), for the test: three files to read in, and what was asked. */
bool demo_playlist_files, demo_cleared_playlists;
int demo_exports, demo_imports_many, demo_import_skipped; /* the files the last Import read in together (D356), and left out */
bool demo_import_all_there;
char demo_imported[400];
void demo_playlist_back(int p) {
    if (p >= 0 && p < PLAYLIST_COUNT)
        deleted[p] = false;
}
static void playlist_files_set(bool on) { demo_playlist_files = on; }
static int playlist_importable(LibImportable *out, int max) {
    static const LibImportable FILES[] = {{"Road Trip", "/mnt/sd_0/Road Trip.m3u", LIB_M3U_CARD, false},
                                          {"Night Drive", "/mnt/sd_0/playlist_data/Night Drive.m3u", LIB_M3U_STOCK, true},
                                          {"Morning Run", "/mnt/sd_0/Playlist/Morning Run.m3u", LIB_M3U_PLAYLIST_FOLDER, false}};
    int n = 0;
    for (; n < 3 && n < max; n++) {
        out[n] = FILES[n];
        out[n].exists = out[n].exists || demo_import_all_there;
    }
    return n;
}
static bool playlist_import(const char *path) {
    snprintf(demo_imported, sizeof(demo_imported), "%s", path);
    return true;
}
static bool playlist_import_many(const char *const *paths, int n, int skipped) {
    demo_imports_many = n;
    demo_import_skipped = skipped;
    if (n > 0)
        snprintf(demo_imported, sizeof(demo_imported), "%s", paths[n - 1]);
    return n > 0;
}
static void playlists_export(void) { demo_exports++; }
static bool clear(bool covers, bool playlists) {
    (void)covers;
    demo_cleared_playlists = playlists;
    if (demo_run.running)
        return false;
    demo_run.tracks = 0;
    demo_empty = true;
    lib_library_changed = true;
    return true;
}
static int folders(const char *path, char (*names)[LIB_FOLDER_NAME], int max) {
    static const char *const tree[][4] = {{"", "Music", "Podcasts"},
                                          {"Music", "Arden", "Mara Ellis Trio", "Northbound"},
                                          {"Music/Arden", "Glass - Light", "Night Forms"}};
    int n = 0;
    for (size_t t = 0; t < sizeof(tree) / sizeof(tree[0]); t++)
        if (!strcmp(tree[t][0], path))
            for (int i = 1; i < 4 && tree[t][i] && n < max; i++)
                snprintf(names[n++], LIB_FOLDER_NAME, "%s", tree[t][i]);
    return n;
}
static char scan_list_names[4][LIB_FOLDER_NAME];
static int scan_list_count;
static int scan_list(char (*names)[LIB_FOLDER_NAME], int max) {
    int n = scan_list_count < max ? scan_list_count : max;
    memcpy(names, scan_list_names, (size_t)n * LIB_FOLDER_NAME);
    return n;
}
bool demo_saver_pictures; /* for the test: a picture in the Screensaver folder (D409) */
static int card_pictures(const char *folder, char (*names)[LIB_FOLDER_NAME], int max) {
    static const char *const LOGOS[] = {"dunes.jpg", "oasis.png"};
    if (demo_saver_pictures && !strcmp(folder, "Screensaver") && max > 0) {
        snprintf(names[0], LIB_FOLDER_NAME, "%s", "dunes.jpg");
        return 1;
    }
    int n = strcmp(folder, "Bootlogo") ? 0 : 2;
    for (int i = 0; i < n && i < max; i++)
        snprintf(names[i], LIB_FOLDER_NAME, "%s", LOGOS[i]);
    return n;
}
static char demo_logo[LIB_FOLDER_NAME], demo_logo_making[LIB_FOLDER_NAME];
static int demo_logo_state;
static const char *boot_logo(void) { return demo_logo; }
static bool boot_logo_set(const char *file) {
    snprintf(demo_logo_making, sizeof(demo_logo_making), "%s", file);
    demo_logo_state = BOOT_LOGO_MADE;
    return true;
}
static int boot_logo_state(void) { return demo_logo_state; }
static void boot_logo_finish(bool dark) {
    (void)dark;
    snprintf(demo_logo, sizeof(demo_logo), "%s", demo_logo_making);
    demo_logo_state = BOOT_LOGO_IDLE;
}
static void boot_logo_finish_failed(void) { demo_logo_state = BOOT_LOGO_IDLE; }
static void boot_logo_clear(bool dark) {
    (void)dark;
    demo_logo[0] = 0;
}
static bool demo_organize[LIB_ORGS] = {[LIB_ORG_SKIP_ARTICLES] = true};
static unsigned demo_separators[2] = {0x17, 0x0b}; /* as the backend begins: ; / & feat., and ; / , */
#define DEMO_UNSPLIT 40
static char demo_unsplit[DEMO_UNSPLIT][LIB_FOLDER_NAME] = {"AC/DC"};
static int demo_unsplit_count = 1;
static bool organize_get(int what) { return what >= 0 && what < LIB_ORGS && demo_organize[what]; }
static int demo_pinyin = -1; /* as switched; -1 with the language (D498) */
static void organize_set(int what, bool on) {
    if (what >= 0 && what < LIB_ORGS)
        demo_organize[what] = on;
    if (what == LIB_ORG_PINYIN)
        pinyin_names(demo_pinyin = on);
}
static void names_language(bool chinese) {
    if (demo_pinyin < 0)
        pinyin_names(demo_organize[LIB_ORG_PINYIN] = chinese);
}
static unsigned separators(bool genres) { return demo_separators[genres]; }
static void separators_set(bool genres, unsigned set) { demo_separators[genres] = set; }
static int unsplit_list(char (*names)[LIB_FOLDER_NAME], int max) {
    int n = 0;
    for (; n < demo_unsplit_count && n < max; n++)
        memcpy(names[n], demo_unsplit[n], LIB_FOLDER_NAME);
    return n;
}
static void unsplit_set(const char *const *names, int count) {
    demo_unsplit_count = 0;
    for (int i = 0; i < count && i < DEMO_UNSPLIT; i++)
        snprintf(demo_unsplit[demo_unsplit_count++], LIB_FOLDER_NAME, "%s", names[i]);
}
static void now_artist(char *out, size_t size) {
    (void)size;
    out[0] = 0;
}
static void scan_list_set(const char *const *names, int count) {
    scan_list_count = count < 4 ? count : 4;
    for (int i = 0; i < scan_list_count; i++)
        snprintf(scan_list_names[i], LIB_FOLDER_NAME, "%s", names[i]);
}
/* Simulated progress: the trial's countdown is the clock. */
static bool poll(unsigned left) {
    static unsigned last = 38;
    bool changed = false;
    scan_tick();
    podcast_tick();
    if (left < last && (book_tick((int)(last - left)) || episode_tick((int)(last - left))))
        changed = true;
    if (left < last && oasis.playing && oasis.queue_count && book_loaded < 0 && episode_loaded < 0) {
        oasis.elapsed += (int)(last - left);
        if (oasis.elapsed >= duration()) {
            advance(&oasis, 1);
            changed = true;
        }
    }
    last = left;
    return changed;
}

/* The equalizers (D78): state and nothing heard. */
static SoundState demo_sound[SOUND_KINDS];
static ParamState demo_param;
static void demo_param_band_reset(int band) {
    demo_param.band[band] = (ParamBand){false, PARAM_PEAK, 31 << band, 0, 100};
}
static char demo_saved[SOUND_KINDS][SOUND_PRESETS_MAX][SOUND_PRESET_NAME];
static int demo_saved_count[SOUND_KINDS];
static const struct {
    const char *name;
    int gain[SOUND_BANDS];
} DEMO_CURVES[] = {{"Flat", {0}}, {"Rock", {5, 4, 2, -1, -2, 0, 3, 4, 5, 5}}, {"Bass", {7, 6, 4, 2, 0, 0, 0, 0, 0, 0}}};
static bool sound(int kind, SoundState *out) {
    static const char *const EQ[SOUND_BANDS] = {"31", "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"};
    static const char *const MSEB[SOUND_BANDS] = {"Temperature", "Extended bass", "Bass texture", "Note thickness", "Vocals",
                                                  "Female overtones", "Male vocal", "Female vocal", "Instruments", "Air"};
    SoundState *s = &demo_sound[kind];
    if (!s->max) {
        s->range = kind == SOUND_MSEB ? 100 : 0;
        s->max = kind == SOUND_MSEB ? 100 : 12;
        s->min = -s->max;
    }
    s->preset[0] = 0;
    s->headroom_tenths = 0;
    for (int i = 0; i < SOUND_BANDS; i++) {
        snprintf(s->label[i], sizeof(s->label[i]), "%s", kind == SOUND_EQ ? EQ[i] : MSEB[i]);
        if (kind == SOUND_EQ && s->enabled && -s->value[i] * 10 < s->headroom_tenths)
            s->headroom_tenths = -s->value[i] * 10;
    }
    if (kind == SOUND_PARAM) {
        for (int i = 0; i < PARAM_BANDS; i++)
            if (demo_param.band[i].on && -demo_param.band[i].gain_tenths < s->headroom_tenths)
                s->headroom_tenths = -demo_param.band[i].gain_tenths;
    }
    if (kind == SOUND_EQ)
        for (size_t c = 0; c < sizeof(DEMO_CURVES) / sizeof(DEMO_CURVES[0]); c++)
            if (!memcmp(DEMO_CURVES[c].gain, s->value, sizeof(s->value)))
                snprintf(s->preset, sizeof(s->preset), "%s", DEMO_CURVES[c].name);
    *out = *s;
    return true;
}
static void sound_enable(int kind, bool on) { demo_sound[kind].enabled = on; }
static void sound_band(int kind, int band, int value) { demo_sound[kind].value[band] = value; }
static void sound_commit(int kind) { (void)kind; }
static void sound_reset(int kind) {
    memset(demo_sound[kind].value, 0, sizeof(demo_sound[kind].value));
    if (kind == SOUND_PARAM) {
        demo_param.preamp_tenths = 0;
        for (int i = 0; i < PARAM_BANDS; i++)
            demo_param_band_reset(i);
    }
}
static void sound_range(int range) {
    SoundState *s = &demo_sound[SOUND_MSEB];
    s->range = s->max = range;
    s->min = -range;
}
static const char *sound_builtin(int index) {
    return index >= 0 && index < (int)(sizeof(DEMO_CURVES) / sizeof(DEMO_CURVES[0])) ? DEMO_CURVES[index].name : NULL;
}
static bool sound_builtin_apply(int index) {
    if (!sound_builtin(index))
        return false;
    memcpy(demo_sound[SOUND_EQ].value, DEMO_CURVES[index].gain, sizeof(demo_sound[SOUND_EQ].value));
    return true;
}
static int sound_presets(int kind, char (*names)[SOUND_PRESET_NAME], int max) {
    int n = demo_saved_count[kind] < max ? demo_saved_count[kind] : max;
    memcpy(names, demo_saved[kind], (size_t)n * SOUND_PRESET_NAME);
    return n;
}
static bool sound_preset_load(int kind, const char *name, int *ignored) {
    *ignored = !strcmp(name, "Too many") ? 2 : 0;
    for (int i = 0; i < demo_saved_count[kind]; i++)
        if (!strcmp(demo_saved[kind][i], name))
            return true;
    return false;
}
/* The demo's "Too many" is a file of 12 filters, 10 of them played (D362), as its load says 2 left out. */
static bool sound_preset_filters(const char *name, int *used, int *total) {
    bool many = !strcmp(name, "Too many");
    *used = many ? 10 : 0;
    *total = many ? 12 : 0;
    return many;
}
/* The demo's graphic files (D363): "Half steps" has a half-dB value; "AutoEq curve GraphicEQ" is a curve read with points left
 * out and a band held to 12 dB as well. */
static int sound_preset_graphic(const char *name) {
    return !strcmp(name, "Half steps")     ? SOUND_READ_ROUNDED
           : !strcmp(name, "AutoEq curve GraphicEQ") ? SOUND_READ_ROUNDED | SOUND_READ_LEFT_OUT | SOUND_READ_CLAMPED
                                           : 0;
}
static bool sound_preset_save(int kind, const char *name) {
    if (!name[0] || demo_saved_count[kind] >= SOUND_PRESETS_MAX)
        return false;
    snprintf(demo_saved[kind][demo_saved_count[kind]++], SOUND_PRESET_NAME, "%s", name);
    return true;
}
static bool sound_preset_delete(int kind, const char *name) {
    for (int i = 0; i < demo_saved_count[kind]; i++)
        if (!strcmp(demo_saved[kind][i], name)) {
            memmove(demo_saved[kind][i], demo_saved[kind][i + 1], (size_t)(demo_saved_count[kind] - i - 1) * SOUND_PRESET_NAME);
            demo_saved_count[kind]--;
            return true;
        }
    return false;
}
/* The card as files (D82): a folder the test makes, and what would have played. */
const char *demo_files_root = "/tmp/oasis-files-demo";
int demo_file_plays, demo_file_place, demo_file_count;
static const char *files_root(void) { return demo_files_root; }
const char *demo_second_root = ""; /* the second card (D411), as the checks put one in */
bool demo_second_waiting;
static const char *second_root(void) { return demo_second_root; }
static bool second_waiting(void) { return demo_second_waiting; }
/* The checks' card in the library (D406), by the folder a song is in, wherever the checks have moved it: Album's
 * songs are album 0; Many's and Long's albums by twenties of their numbers; One's album 1; Mixed's albums 2 and 3
 * (names from a, then the rest). Nothing else, and nothing outside the card, is the library's. */
int lib_demo_file_album_calls;
static int file_album(const char *path) {
    lib_demo_file_album_calls++;
    size_t n = strlen(demo_files_root);
    const char *slash = strrchr(path, '/');
    if (strncmp(path, demo_files_root, n) || path[n] != '/' || !slash || slash == path + n || files_kind(slash + 1) != FILE_AUDIO)
        return -1;
    const char *folder = slash - 1, *name = slash + 1;
    while (folder > path + n && folder[-1] != '/')
        folder--;
    size_t len = (size_t)(slash - folder);
#define DEMO_FOLDER(word) (len == sizeof(word) - 1 && !strncmp(folder, word, len))
    int album = DEMO_FOLDER("Album")                         ? 0
                : DEMO_FOLDER("Many") || DEMO_FOLDER("Long") ? (atoi(name) / 20) % ALBUM_COUNT
                : DEMO_FOLDER("One")                         ? 1
                : DEMO_FOLDER("Mixed")                       ? (name[0] == 'a' ? 2 : 3)
                                                             : -1;
#undef DEMO_FOLDER
    return album;
}
/* What Files said moved or went (D229), the last time. */
int demo_paths_moved;
char demo_moved_from[600], demo_moved_to[600];
static int files_paths_moved(const char *from, const char *to) {
    demo_paths_moved++;
    snprintf(demo_moved_from, sizeof(demo_moved_from), "%s", from ? from : "");
    snprintf(demo_moved_to, sizeof(demo_moved_to), "%s", to ? to : "");
    /* Episodes deleted (D280): out of the lists, and the one loaded stops, as nothing is queued after it here. */
    char path[700];
    for (int e = 0; !to && from && e < EPISODE_COUNT; e++)
        if (episode_path(e, path, sizeof(path)) && files_under(path, from)) {
            demo_episode_gone[e] = true;
            if (episode_loaded == e)
                book_unload();
        }
    return 1;
}
/* The card's layout (D321) on the test's folder; its music folder there unless the test says not, as the pretend
 * library's folders have one. */
bool demo_music_missing;
static bool card_top(int which, char *name, size_t size) {
    if (which == LIB_TOP_MUSIC) {
        snprintf(name, size, "%s", CARD_LAYOUT_MUSIC);
        return !demo_music_missing;
    }
    return which == LIB_TOP_PODCASTS ? card_layout_podcasts(demo_files_root, name, size)
                                     : card_layout_find(demo_files_root, CARD_LAYOUT_BOOKS, name, size);
}
static void music_default_set(bool on) {
    if (on) {
        const char *list[1] = {CARD_LAYOUT_MUSIC};
        scan_list_set(list, 1);
    }
}
static bool files_podcast(const char *path) {
    char folder[600];
    snprintf(folder, sizeof(folder), "%s/Podcast", demo_files_root);
    return files_under(path, folder);
}
static bool file_play(const char *folder, const char *const *names, int count, int place) {
    (void)folder;
    (void)names;
    demo_file_plays++;
    demo_file_place = place;
    demo_file_count = count;
    return true;
}
/* Files' songs queued or added (D497): what was asked for, the last time. */
int demo_files_count, demo_files_list; /* -1 played next, -2 to the queue's end, or the playlist */
char demo_files_first[600], demo_files_last[600];
static int files_asked(int list, const char *const *paths, int count) {
    demo_files_list = list;
    demo_files_count = count;
    snprintf(demo_files_first, sizeof(demo_files_first), "%s", count ? paths[0] : "");
    snprintf(demo_files_last, sizeof(demo_files_last), "%s", count ? paths[count - 1] : "");
    return count;
}
static int files_enqueue(const char *const *paths, int count, bool next) { return files_asked(next ? -1 : -2, paths, count); }
static int files_to_playlist(int p, const char *const *paths, int count) { return files_asked(p, paths, count); }
static int file_picture(const char *path, int w, int h, const lv_image_dsc_t **out) {
    (void)path;
    /* As Sonix's: a box with no size is refused (cover.c's make_scaled), and the size first asked for a path is the
     * one its worker keeps, so a page asking before its body is laid out gets nothing (D408). */
    if (w < 1 || h < 1) {
        *out = NULL;
        return FILE_PICTURE_NONE;
    }
    *out = lib_demo.cover(0, 300);
    return *out ? FILE_PICTURE_SHOWN : FILE_PICTURE_NONE;
}
static void file_picture_release(void) {}
/* Made up, a timed set and an untimed: enough to draw the page. */
bool demo_no_lyrics, demo_lyrics_untimed;
int demo_lyrics_ms = -1;
static const LyricLine DEMO_WORDS[] = {
    {0, "The first line of a verse"},         {4000, "The second, a little longer than the first one was"},
    {8000, "A third"},                        {12000, ""},
    {14000, "A chorus begins after the pause"}, {18000, "and runs on for long enough that it has to wrap onto a second line here"},
    {24000, "and comes to its end"},          {28000, ""},
    {30000, "A second verse"},                {34000, "with a line"},
    {38000, "and another"},                   {42000, "and one more"},
    {46000, "before the chorus"},             {50000, "comes back around"},
    {54000, "and goes once more"},            {58000, "to the end of the song"},
};
static LyricLine demo_untimed[sizeof(DEMO_WORDS) / sizeof(DEMO_WORDS[0])];
static void lyrics(LyricsView *out) {
    int count = (int)(sizeof(DEMO_WORDS) / sizeof(DEMO_WORDS[0]));
    out->state = demo_no_lyrics ? LYRICS_NONE : LYRICS_FOUND;
    out->stamp = demo_no_lyrics ? 1 : demo_lyrics_untimed ? 2 : 3;
    out->synced = !demo_no_lyrics && !demo_lyrics_untimed;
    out->count = demo_no_lyrics ? 0 : count;
    for (int i = 0; i < count; i++)
        demo_untimed[i] = (LyricLine){-1, DEMO_WORDS[i].text};
    out->lines = demo_no_lyrics ? NULL : demo_lyrics_untimed ? demo_untimed : DEMO_WORDS;
}
static int lyrics_at(int ms) {
    int line = -1;
    if (demo_no_lyrics || demo_lyrics_untimed)
        return -1;
    for (int i = 0; i < (int)(sizeof(DEMO_WORDS) / sizeof(DEMO_WORDS[0])) && DEMO_WORDS[i].ms <= ms; i++)
        line = i;
    return line;
}
static int position_ms(void) { return demo_lyrics_ms >= 0 ? demo_lyrics_ms : elapsed() * 1000; }
static void param(ParamState *out) {
    if (!demo_param.band[0].freq)
        sound_reset(SOUND_PARAM);
    demo_param.enabled = demo_sound[SOUND_PARAM].enabled;
    *out = demo_param;
}
static void param_band(int band, const ParamBand *set) { demo_param.band[band] = *set; }
static void param_preamp(int tenths) { demo_param.preamp_tenths = tenths; }
static int param_response(int freq) {
    double tenths = demo_param.preamp_tenths;
    for (int i = 0; i < PARAM_BANDS; i++) {
        const ParamBand *b = &demo_param.band[i];
        if (!b->on)
            continue;
        double away = log2((double)freq / b->freq) * b->q_cent / 100.0;
        if (b->type == PARAM_PEAK)
            tenths += b->gain_tenths * exp(-away * away);
        else if (b->type == PARAM_LOW_SHELF || b->type == PARAM_HIGH_SHELF)
            tenths += b->gain_tenths * (away < 0 ? b->type == PARAM_LOW_SHELF : b->type == PARAM_HIGH_SHELF);
        else if (b->type == PARAM_LOW_PASS ? away > 0 : away < 0)
            tenths -= 120 * fabs(away);
    }
    return (int)tenths;
}
const LibBackend lib_demo = {
    .name = "demo",
    .count = count,
    .at = at,
    .index = buckets,
    .letter = letter,
    .album_order = album_order,
    .search = search,
    .playlist_order = playlist_order,
    .playlist_move = playlist_move,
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
    .sound_range = sound_range,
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
    .lyrics = lyrics,
    .lyrics_at = lyrics_at,
    .position_ms = position_ms,
    .param = param,
    .param_band = param_band,
    .param_band_reset = demo_param_band_reset,
    .param_preamp = param_preamp,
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
    .enqueue = add,
    .play_items = play_items,
    .enqueue_items = add_items,
    .queue_select = queue_select,
    .queue_move = move,
    .queue_remove = remove_entry,
    .queue_insert = insert_entry,
    .track_seconds = track_seconds,
    .lengths_came = lengths_came,
    .queue_clear_upcoming = clear_upcoming,
    .poll = poll,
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
    .clear = clear,
    .playlist_files_set = playlist_files_set,
    .playlist_ask = playlist_ask,
    .playlist_answer = playlist_answer,
    .playlist_importable = playlist_importable,
    .playlist_import = playlist_import,
    .playlist_import_many = playlist_import_many,
    .playlists_export = playlists_export,
};
