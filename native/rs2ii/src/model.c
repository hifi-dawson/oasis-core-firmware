#include "model.h"
#include <string.h>
#include "library.inc"
const char *const nav_names[NAV_COUNT] = {"Music",      "Albums",    "Artists", "Playlists",
                                          "All tracks", "Favorites", "Up next", "Settings",
                                          "Darwin", "Settings", "USB DAC", "Library scan", "Audiobooks", "Podcasts", "Files", "Equalizer", "Parametric EQ", "MSEB",
                                          "All artists", "Genres", "Most played", "History", FLOW_LABEL,
                                          "Shuffle all", "Recently added"};
const char *const fn_names[FN_COUNT] = {"Nothing",     "Key lock",       "Screen on/off",  "Vertical flip (180°)",
                                        "Play/pause",  "Next track",     "Previous track", "Now Playing",
                                        "Up next",     "Home",           "Darwin",         "Next Darwin filter",
                                        "NOS on/off",  "Harmonic on/off",
                                        "Screenshot",  "Volume up",      "Volume down"};
void model_init(Model *m) {
    memset(m, 0, sizeof(*m));
    m->queue_numbers = m->track_lengths = false; /* off at first in every Oasis Core product (D435); a saved choice stays */
    m->bottom_player = true;
    m->album_color = true;
    m->home_wall = true;
    m->detailed = true;
    m->music_tiles = true;
    m->music_counts = true;
    m->artist_counts = true;
    m->album_genre = true;
    m->album_year = true;
    m->track_numbers = true; /* as every Oasis Core product comes; a saved choice stays (D425) */
    m->standby = true;
    m->dark_lock_buttons = LOCK_WHEEL | LOCK_PLAY | LOCK_PREV | LOCK_NEXT;
    m->next_bar = true;
    m->album_unshuffles = true;
    m->skip_stays_paused = true;
    m->artist_head = true; /* D447 */
    m->track_opens = true; /* as it has always gone here (D443) */
    m->volume_touch = true;
    m->backup_library = m->backup_daily = true;
    m->playlist_files = true;
    m->files_extras = true; /* a file manager that hides files is not one (D82, D406) */
    m->darwin_card = true;
    m->status_volume = true;
    m->status_time = true;
    m->screen_off = 300;
    m->screen_off_minutes = true;
    m->fn_action = FN_LOCK_KEYS; /* the stock player's */
    m->fn_held = FN_NONE;
    m->button_action[BTN_PREV] = FN_PREV;
    m->button_action[BTN_PLAY] = FN_PLAY_PAUSE;
    m->button_action[BTN_NEXT] = FN_NEXT;
    m->button_action[BTN_VOL_UP] = FN_VOLUME_UP;
    m->button_action[BTN_VOL_DOWN] = FN_VOLUME_DOWN;
    m->double_button = BTN_NONE;
    m->double_action = FN_NONE;
    m->keyboard = 0;
    m->dac_charge = true; /* D513: as the stock firmware starts, and as Oasis always did */
    m->preview_brightness = 50;
    m->next_key = 1;
    int home[] = {NAV_MUSIC,  NAV_PLAYLISTS,      NAV_ALBUMS,  NAV_ARTISTS,
                  NAV_AUDIOBOOKS, NAV_PODCASTS, NAV_DARWIN, NAV_FILES, NAV_SETTINGS};
    /* All artists starts among the hidden, a tap away in Music page's Categories (D268). A saved list stays as it was. */
    /* So does Recently added (D323). */
    int music[] = {NAV_ALBUMS, NAV_COVER_FLOW, NAV_ARTISTS, NAV_PLAYLISTS, NAV_TRACKS, NAV_SHUFFLE_ALL,
                   NAV_FAVORITES, NAV_QUEUE, NAV_AUDIOBOOKS, NAV_PODCASTS,
                   NAV_GENRES, NAV_MOST_PLAYED, NAV_HISTORY, NAV_LIBRARY};
    memcpy(m->home, home, sizeof(home));
    m->home_count = sizeof(home) / sizeof(home[0]);
    int quick[] = {QUICK_THEME, QUICK_SETTINGS};
    memcpy(m->quick, quick, sizeof(quick));
    m->quick_count = sizeof(quick) / sizeof(quick[0]);
    memcpy(m->music, music, sizeof(music));
    m->music_count = sizeof(music) / sizeof(music[0]);
    m->book_speed = 1000;
    m->book_back = m->book_ahead = 30;
    m->book_rewind = 5;
    m->episode_speed = 1000;
    m->episode_back = 15;
    m->episode_ahead = 30;
    m->episode_rewind = 5;
    m->scan_auto = true;     /* changes looked for when a session starts (D60) */
    m->scan_retagged = true; /* as Sonix's own default */
    memcpy(m->playlists, initial_playlists, sizeof(initial_playlists));
    m->pins[0] = (Item){ITEM_PLAYLIST, 0};
    m->pins[1] = (Item){ITEM_ALBUM, 2};
    m->pin_count = 2;
    enqueue(m, (Item){ITEM_PLAYLIST, 0}, false);
}
bool item_valid(Item i) {
    return i.id >= 0 && ((i.type == ITEM_ALBUM && i.id < ALBUM_COUNT) ||
                         (i.type == ITEM_ARTIST && i.id < ARTIST_COUNT) ||
                         (i.type == ITEM_TRACK && i.id < TRACK_COUNT) ||
                         (i.type == ITEM_PLAYLIST && i.id < PLAYLIST_COUNT) ||
                         (i.type == ITEM_BOOK && i.id < BOOK_COUNT) ||
                         (i.type == ITEM_SHOW && i.id < SHOW_COUNT) ||
                         (i.type == ITEM_EPISODE && i.id < EPISODE_COUNT));
}
const char *item_title(Item i) {
    if (!item_valid(i))
        return "Unknown";
    switch (i.type) {
    case ITEM_ALBUM:
        return library[i.id].title;
    case ITEM_ARTIST:
        return artist_names[i.id];
    case ITEM_TRACK:
        return tracks[i.id].title;
    case ITEM_BOOK:
    case ITEM_SHOW:
    case ITEM_EPISODE:
        return "Unknown"; /* the demo names its own */
    default:
        return playlist_names[i.id];
    }
}
int item_album(Item i) {
    if (!item_valid(i))
        return 0;
    if (i.type == ITEM_ALBUM)
        return i.id;
    if (i.type == ITEM_TRACK)
        return tracks[i.id].album;
    if (i.type == ITEM_ARTIST) {
        for (int j = 0; j < ALBUM_COUNT; j++)
            if (library[j].artist == i.id)
                return j;
    }
    return 0;
}
int selection(const Model *m, Item i, int *ids) {
    int n = 0;
    if (!item_valid(i))
        return 0;
    for (int t = 0; t < TRACK_COUNT; t++) {
        if ((i.type == ITEM_ALBUM && tracks[t].album == i.id) ||
            (i.type == ITEM_ARTIST && library[tracks[t].album].artist == i.id) ||
            (i.type == ITEM_TRACK && t == i.id))
            ids[n++] = t;
    }
    if (i.type == ITEM_PLAYLIST) {
        n = m->playlists[i.id].count;
        memcpy(ids, m->playlists[i.id].tracks, n * sizeof(int));
    }
    return n;
}
int pin_index(const Model *m, Item i) {
    for (int j = 0; j < m->pin_count; j++)
        if (m->pins[j].type == i.type && m->pins[j].id == i.id)
            return j;
    return -1;
}
/* Pins hold items from whichever library is behind the UI, not only the
 * fixture, so only the item itself is checked here. */
bool toggle_pin(Model *m, Item i) {
    if (i.type < ITEM_ALBUM || i.type > ITEM_EPISODE || i.id < 0)
        return false;
    int p = pin_index(m, i);
    if (p >= 0) {
        memmove(&m->pins[p], &m->pins[p + 1], (--m->pin_count - p) * sizeof(Item));
        return true;
    }
    if (m->pin_count == PIN_MAX)
        return false;
    m->pins[m->pin_count++] = i;
    return true;
}
int enqueue(Model *m, Item i, bool next) {
    int ids[TRACK_COUNT], n = selection(m, i, ids);
    if (n > QUEUE_MAX - m->queue_count)
        n = QUEUE_MAX - m->queue_count;
    int at = next && m->queue_count ? m->current + 1 : m->queue_count;
    memmove(m->queue + at + n, m->queue + at, (m->queue_count - at) * sizeof(Entry));
    for (int j = 0; j < n; j++)
        m->queue[at + j] = (Entry){ids[j], m->next_key++};
    m->queue_count += n;
    return n;
}
void play_item(Model *m, Item i, int index) {
    m->queue_count = 0;
    m->current = 0;
    m->elapsed = 0;
    enqueue(m, i, false);
    if (index >= 0 && index < m->queue_count)
        m->current = index;
    m->playing = m->queue_count > 0;
}
void queue_move(Model *m, int from, int to) {
    if (from < 0 || to < 0 || from >= m->queue_count || to >= m->queue_count)
        return;
    unsigned key = m->queue[m->current].key;
    Entry e = m->queue[from];
    if (from < to)
        memmove(m->queue + from, m->queue + from + 1, (to - from) * sizeof(Entry));
    else
        memmove(m->queue + to + 1, m->queue + to, (from - to) * sizeof(Entry));
    m->queue[to] = e;
    for (int j = 0; j < m->queue_count; j++)
        if (m->queue[j].key == key)
            m->current = j;
}
void queue_remove(Model *m, int index) {
    if (index < 0 || index >= m->queue_count)
        return;
    memmove(m->queue + index, m->queue + index + 1, (m->queue_count - index - 1) * sizeof(Entry));
    m->queue_count--;
    if (index < m->current)
        m->current--;
    else if (index == m->current)
        m->elapsed = 0;
    if (!m->queue_count) {
        m->current = 0;
        m->elapsed = 0;
        m->playing = false;
    } else if (m->current >= m->queue_count)
        m->current = m->queue_count - 1;
}
void queue_insert(Model *m, int track, int index) {
    if (m->queue_count >= QUEUE_MAX || index < 0 || index > m->queue_count)
        return;
    memmove(m->queue + index + 1, m->queue + index, (size_t)(m->queue_count - index) * sizeof(Entry));
    m->queue[index] = (Entry){track, m->next_key++};
    if (m->queue_count++ && index <= m->current)
        m->current++;
}
int playlist_add(Model *m, int p, Item i) {
    if (p < 0 || p >= PLAYLIST_COUNT)
        return 0;
    int ids[TRACK_COUNT], n = selection(m, i, ids), added = 0;
    Playlist *list = &m->playlists[p];
    for (int j = 0; j < n; j++) {
        bool has = false;
        for (int k = 0; k < list->count; k++)
            if (list->tracks[k] == ids[j])
                has = true;
        if (!has && list->count < TRACK_COUNT) {
            list->tracks[list->count++] = ids[j];
            added++;
        }
    }
    return added;
}
void advance(Model *m, int d) {
    if (!m->queue_count)
        return;
    int pos = m->current + d;
    if (pos >= 0 && pos < m->queue_count)
        m->current = pos;
    else if (pos >= m->queue_count)
        m->playing = false;
    m->elapsed = 0;
}
