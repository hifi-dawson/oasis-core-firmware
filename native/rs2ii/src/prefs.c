/* Oasis's preferences on the card. See prefs.h. */
#include "prefs.h"
#include "second_card.h"
#include "lib.h"
#include "update_online.h"
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PREFS_VERSION 13 /* 2: Darwin is a Home section; 3: so is Music settings; 4: Library scan is in Music;
                           5: Audiobooks are in both (D67); 6: so are Podcasts (D68); 7: Files is on Home (D82);
                           8: All artists, Genres, Most played and History are in Music (D113);
                           9: what a player gets at first, once on older settings (ui.c player_defaults, D167);
                           10: Cover Flow is in Music, after Albums (D190);
                           11: Shuffle all is in Music, after All tracks (D286);
                           12: the M1 Plus's radio tiles, once on settings from before (ui.c player_defaults, D305);
                           13: music from the music folder unless chosen (ui.c music_folder_start, D321) */
static const char *const TYPES[] = {"album", "artist", "track", "playlist", "book", "show", "episode"};

static int put(char *out, size_t size, int at, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static int put(char *out, size_t size, int at, const char *fmt, ...) {
    if (at < 0 || (size_t)at >= size)
        return -1;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(out + at, size - (size_t)at, fmt, ap);
    va_end(ap);
    return n < 0 || (size_t)(at + n) >= size ? -1 : at + n;
}
static int put_list(char *out, size_t size, int at, const char *name, const int *list, int n) {
    at = put(out, size, at, "%s=", name);
    for (int i = 0; i < n; i++)
        at = put(out, size, at, i ? ",%d" : "%d", list[i]);
    return put(out, size, at, "\n");
}
bool prefs_pins_apart;
/* Pins of a second card that is out (D411): not found, they are not on Home, and are written back where they were
 * among the others, for when it is in. */
#define PIN_LINE 620
static struct {
    int at; /* how many pins come before it */
    char line[PIN_LINE];
} pins_out[PIN_MAX];
static int pins_out_count;
/* A pin that may be of a card that is out: an album or an artist, which are known by name, or a song on it. */
static bool pin_may_be_out(ItemType type, const char *key) {
    return lib->second_waiting && lib->second_waiting() &&
           (type == ITEM_ALBUM || type == ITEM_ARTIST ||
            (type == ITEM_TRACK && !strncmp(key, SECOND_CARD_ROOT "/", sizeof(SECOND_CARD_ROOT))));
}
static int put_pins_out(char *out, size_t size, int at, int place, int *next) {
    for (; *next < pins_out_count && (place < 0 || pins_out[*next].at <= place + *next); (*next)++)
        at = put(out, size, at, "pin=%s\n", pins_out[*next].line);
    return at;
}
static int put_pins(const Model *m, char *out, size_t size, int at) {
    int next = 0;
    for (int i = 0; i < m->pin_count; i++) {
        char key[600];
        at = put_pins_out(out, size, at, i, &next);
        if (m->pins[i].type >= ITEM_ALBUM && m->pins[i].type <= ITEM_EPISODE &&
            lib->item_key(m->pins[i], key, sizeof(key)) && !strchr(key, '\n'))
            at = put(out, size, at, "pin=%s:%s\n", TYPES[m->pins[i].type], key);
    }
    return put_pins_out(out, size, at, -1, &next);
}
int prefs_write_pins(const Model *m, char *out, size_t size) {
    out[0] = 0;
    int n = put_pins(m, out, size, 0);
    if (n < 0 && pins_out_count) { /* no room for all: Home's own are the ones kept */
        pins_out_count = 0;
        out[0] = 0;
        n = put_pins(m, out, size, 0);
    }
    return n;
}
int prefs_write(const Model *m, char *out, size_t size) {
    int at = put(out, size, 0, "version=%d\n", PREFS_VERSION);
    const struct {
        const char *name;
        bool value;
    } flags[] = {{"home_player", m->home_player},     {"bottom_player", m->bottom_player},
                 {"next_bar", m->next_bar},           {"detailed", m->detailed},
                 {"album_unshuffles", m->album_unshuffles}, {"skip_stays_paused", m->skip_stays_paused},
                 {"track_opens", m->track_opens},
                 {"color_pages", m->color_pages},
                 {"hide_bars", m->hide_bars}, {"flow_own_shape", m->flow_own_shape},
                 {"volume_touch", m->volume_touch},
                 {"keys_select", m->keys_select},
                 {"quick_foot", m->quick_foot},
                 {"rg_measure", m->rg_measure},
                 {"rg_files", m->rg_files},
                 {"backup_library", m->backup_library}, {"backup_daily", m->backup_daily},
                 {"playlist_files", m->playlist_files}, {"files_own", m->files_own}, {"files_extras", m->files_extras},
                 {"flow_all", m->flow_all},           {"flow_artist", m->flow_artist},
                 {"flow_immersive", m->flow_immersive}, {"flow_slider", m->flow_slider},
                 {"day", m->day},                     {"black", m->black},
                 {"theme_auto", m->theme_auto},
                 {"album_color", m->album_color},     {"pins_tip_gone", m->pins_tip_gone},
                 {"log_to_card", m->log_to_card},
                 {"saver", m->saver},                 {"saver_pictures", m->saver_pictures},
                 {"home_wall", m->home_wall},
                 {"music_tiles", m->music_tiles},
                 {"music_counts", m->music_counts},   {"reduced_motion", m->reduced_motion},
                 {"darwin_card", m->darwin_card},     {"flipped", m->flipped},
                 {"screen_off_minutes", m->screen_off_minutes}, {"large_text", m->large_text},
                 {"large_controls", m->large_controls},
                 {"immersive", m->immersive},
                 {"status_volume", m->status_volume},
                 {"status_time", m->status_time},
                 {"artist_counts", m->artist_counts}, {"artists_all", m->artists_all},
                 {"song_album_artist", m->song_album_artist},
                 {"artists_covers", m->artists_covers}, {"albums_covers", m->albums_covers},
                 {"artist_covers", m->artist_covers}, {"artist_head", m->artist_head}, {"artist_choice", m->artist_choice},
                 {"album_genre", m->album_genre},
                 {"album_year", m->album_year},        {"pins_list", m->pins_list},
                 {"sections_tiles", m->sections_tiles},
                 {"track_numbers", m->track_numbers},     {"standby", m->standby},
                 {"queue_numbers", m->queue_numbers},     {"track_lengths", m->track_lengths},
                 {"dark_lock", m->dark_lock},
                 {"charge_limit", m->charge_limit},   {"charge_slow", m->charge_slow},
                 {"dac_charge", m->dac_charge},
                 {"scan_auto", m->scan_auto},         {"scan_retagged", m->scan_retagged},
                 {"wifi_sync", m->wifi_sync},         {"music_chosen", m->music_chosen}};
    for (size_t i = 0; i < sizeof(flags) / sizeof(flags[0]); i++)
        at = put(out, size, at, "%s=%d\n", flags[i].name, flags[i].value);
    at = put(out, size, at, "album_order=%d\n", m->album_order);
    at = put(out, size, at, "cover_columns=%d\n", m->cover_columns);
    at = put(out, size, at, "screen_off=%d\n", m->screen_off);
    at = put(out, size, at, "playlist_order=%d\n", m->playlist_order);
    at = put(out, size, at, "fn=%d\n", m->fn_action);
    at = put(out, size, at, "fn_held=%d\nbutton_prev=%d\nbutton_play=%d\nbutton_next=%d\n", m->fn_held, m->button_action[BTN_PREV],
             m->button_action[BTN_PLAY], m->button_action[BTN_NEXT]);
    at = put(out, size, at, "button_vol_up=%d\nbutton_vol_down=%d\n", m->button_action[BTN_VOL_UP],
             m->button_action[BTN_VOL_DOWN]);
    at = put(out, size, at, "double_button=%d\ndouble_action=%d\nkeyboard=%d\nlanguage=%s\n", m->double_button, m->double_action, m->keyboard, m->language);
    at = put(out, size, at, "disc_view=%d\n", m->disc_view);
    at = put(out, size, at, "dark_lock_buttons=%d\n", m->dark_lock_buttons);
    at = put(out, size, at, "led_mode=%d\n", m->led_mode);
    at = put(out, size, at, "auto_off=%d\n", m->auto_off_minutes);
    at = put(out, size, at, "battery_view=%d\n", m->battery_view);
    at = put(out, size, at, "wall_menu=%d\n", m->wall_menu);
    at = put(out, size, at, "wall_every=%d\n", m->wall_every);
    at = put(out, size, at, "long_names=%d\n", m->long_names);
    at = put(out, size, at, "update_online=%d\n", m->update_online);
    at = put(out, size, at, "book_speed=%d\nbook_back=%d\nbook_ahead=%d\n", m->book_speed, m->book_back,
             m->book_ahead);
    at = put(out, size, at, "episode_speed=%d\nepisode_back=%d\nepisode_ahead=%d\n", m->episode_speed,
             m->episode_back, m->episode_ahead);
    at = put_list(out, size, at, "home", m->home, m->home_count);
    at = put_list(out, size, at, "music", m->music, m->music_count);
    at = put_list(out, size, at, "quick", m->quick, m->quick_count);
    at = put(out, size, at, "book_rewind=%d\nepisode_rewind=%d\n", m->book_rewind, m->episode_rewind);
    return prefs_pins_apart ? at : put_pins(m, out, size, at);
}

/* "3,1,2" into a list of distinct sections; false when any is not one. */
static bool read_list(const char *v, int *list, int *count) {
    int n = 0, out[NAV_COUNT];
    while (*v) {
        char *end;
        long x = strtol(v, &end, 10);
        if (end == v || x < 0 || x >= NAV_COUNT || n == NAV_COUNT)
            return false;
        for (int i = 0; i < n; i++)
            if (out[i] == x)
                return false;
        out[n++] = (int)x;
        v = *end == ',' ? end + 1 : end;
        if (*end && *end != ',')
            return false;
    }
    memcpy(list, out, sizeof(int) * (size_t)n);
    *count = n;
    return true;
}
static void read_line(Model *m, char *line, bool *pins_cleared) {
    char *eq = strchr(line, '=');
    if (!eq)
        return;
    *eq = 0;
    const char *name = line, *v = eq + 1;
    bool *flag = !strcmp(name, "home_player")      ? &m->home_player
                 : !strcmp(name, "bottom_player")  ? &m->bottom_player
                 : !strcmp(name, "next_bar")       ? &m->next_bar
                 : !strcmp(name, "album_unshuffles") ? &m->album_unshuffles
                 : !strcmp(name, "skip_stays_paused") ? &m->skip_stays_paused
                 : !strcmp(name, "track_opens")    ? &m->track_opens
                 : !strcmp(name, "color_pages")    ? &m->color_pages
                 : !strcmp(name, "hide_bars")      ? &m->hide_bars
                 : !strcmp(name, "flow_own_shape") ? &m->flow_own_shape
                 : !strcmp(name, "volume_touch")   ? &m->volume_touch
                 : !strcmp(name, "keys_select")    ? &m->keys_select
                 : !strcmp(name, "quick_foot")     ? &m->quick_foot
                 : !strcmp(name, "rg_measure")     ? &m->rg_measure
                 : !strcmp(name, "rg_files")       ? &m->rg_files
                 : !strcmp(name, "backup_library") ? &m->backup_library
                 : !strcmp(name, "backup_daily")   ? &m->backup_daily
                 : !strcmp(name, "playlist_files") ? &m->playlist_files
                 : !strcmp(name, "files_own")      ? &m->files_own
                 : !strcmp(name, "files_extras")   ? &m->files_extras
                 : !strcmp(name, "detailed")       ? &m->detailed
                 : !strcmp(name, "flow_all")       ? &m->flow_all
                 : !strcmp(name, "flow_artist")    ? &m->flow_artist
                 : !strcmp(name, "artists_covers") ? &m->artists_covers
                 : !strcmp(name, "albums_covers")  ? &m->albums_covers
                 : !strcmp(name, "artist_covers")  ? &m->artist_covers
                 : !strcmp(name, "artist_head")    ? &m->artist_head
                 : !strcmp(name, "artist_choice")  ? &m->artist_choice
                 : !strcmp(name, "flow_immersive") ? &m->flow_immersive
                 : !strcmp(name, "flow_slider")    ? &m->flow_slider
                 : !strcmp(name, "day")            ? &m->day
                 : !strcmp(name, "black")          ? &m->black
                 : !strcmp(name, "theme_auto")     ? &m->theme_auto
                 : !strcmp(name, "album_color")    ? &m->album_color
                 : !strcmp(name, "pins_tip_gone")  ? &m->pins_tip_gone
                 : !strcmp(name, "log_to_card")    ? &m->log_to_card
                 : !strcmp(name, "saver")          ? &m->saver
                 : !strcmp(name, "saver_pictures") ? &m->saver_pictures
                 : !strcmp(name, "home_wall")      ? &m->home_wall
                 : !strcmp(name, "music_tiles")    ? &m->music_tiles
                 : !strcmp(name, "music_counts")   ? &m->music_counts
                 : !strcmp(name, "reduced_motion") ? &m->reduced_motion
                 : !strcmp(name, "darwin_card")    ? &m->darwin_card
                 : !strcmp(name, "flipped")        ? &m->flipped
                 : !strcmp(name, "screen_off_minutes") ? &m->screen_off_minutes
                 : !strcmp(name, "large_text")     ? &m->large_text
                 : !strcmp(name, "large_controls") ? &m->large_controls
                 : !strcmp(name, "immersive")      ? &m->immersive
                 : !strcmp(name, "status_volume")  ? &m->status_volume
                 : !strcmp(name, "status_time")    ? &m->status_time
                 : !strcmp(name, "artist_counts")  ? &m->artist_counts
                 : !strcmp(name, "artists_all")    ? &m->artists_all
                 : !strcmp(name, "song_album_artist") ? &m->song_album_artist
                 : !strcmp(name, "album_genre")    ? &m->album_genre
                 : !strcmp(name, "album_year")     ? &m->album_year
                 : !strcmp(name, "pins_list")      ? &m->pins_list
                 : !strcmp(name, "sections_tiles") ? &m->sections_tiles
                 : !strcmp(name, "track_numbers")  ? &m->track_numbers
                 : !strcmp(name, "queue_numbers")  ? &m->queue_numbers
                 : !strcmp(name, "track_lengths")  ? &m->track_lengths
                 : !strcmp(name, "standby")        ? &m->standby
                 : !strcmp(name, "dark_lock")      ? &m->dark_lock
                 : !strcmp(name, "charge_limit")   ? &m->charge_limit
                 : !strcmp(name, "charge_slow")    ? &m->charge_slow
                 : !strcmp(name, "dac_charge")     ? &m->dac_charge
                 : !strcmp(name, "scan_auto")      ? &m->scan_auto
                 : !strcmp(name, "scan_retagged")  ? &m->scan_retagged
                 : !strcmp(name, "wifi_sync")      ? &m->wifi_sync
                 : !strcmp(name, "music_chosen")   ? &m->music_chosen
                                                   : NULL;
    int x = atoi(v);
    bool number = v[0] >= '0' && v[0] <= '9';
    if (flag && (!strcmp(v, "0") || !strcmp(v, "1")))
        *flag = v[0] == '1';
    else if (!strcmp(name, "cover_columns") && strchr("0234", v[0]) && v[0] && !v[1]) /* D446 */
        m->cover_columns = v[0] - '0';
    else if (!strcmp(name, "album_order") && v[0] >= '0' && v[0] < '0' + ALBUM_ORDERS && !v[1]) /* D191 */
        m->album_order = v[0] - '0';
    else if (!strcmp(name, "playlist_order") && number && x < PLAYLIST_ORDERS)
        m->playlist_order = x;
    else if (!strcmp(name, "disc_view") && number && x < DISC_VIEWS)
        m->disc_view = x;
    else if (!strcmp(name, "dark_lock_buttons") && number && x <= LOCK_ALL)
        m->dark_lock_buttons = x;
    else if (!strcmp(name, "auto_off") && number && x >= 0 && x <= 720)
        m->auto_off_minutes = x;
    else if (!strcmp(name, "led_mode") && number && x < LED_MODES)
        m->led_mode = x;
    else if (!strcmp(name, "battery_view") && number && x < BATTERY_VIEWS)
        m->battery_view = x;
    else if (!strcmp(name, "wall_menu") && number && x < MENU_LOOKS)
        m->wall_menu = x;
    else if (!strcmp(name, "long_names") && number && x < NAME_LOOKS) /* D429 */
        m->long_names = x;
    else if (!strcmp(name, "wall_every") && number && x >= 0 && x <= 60) /* D284 */
        m->wall_every = x;
    else if (!strcmp(name, "update_online") && number && x >= ONLINE_AUTO_DOWNLOAD && x <= ONLINE_AUTO_NONE) /* D339 */
        m->update_online = x;
    else if (!strcmp(name, "book_speed") && number && x >= 500 && x <= 3000)
        m->book_speed = x;
    else if ((!strcmp(name, "book_back") || !strcmp(name, "book_ahead")) && number && x >= 5 && x <= 120)
        *(!strcmp(name, "book_back") ? &m->book_back : &m->book_ahead) = x;
    else if ((!strcmp(name, "book_rewind") || !strcmp(name, "episode_rewind")) &&
             (!strcmp(v, "0") || !strcmp(v, "1") || !strcmp(v, "3") || !strcmp(v, "5") || !strcmp(v, "10")))
        *(!strcmp(name, "book_rewind") ? &m->book_rewind : &m->episode_rewind) = x == 1 ? 5 : x; /* D430: 1 is the switch it was, on */
    else if (!strcmp(name, "episode_speed") && number && x >= 500 && x <= 3000)
        m->episode_speed = x;
    else if ((!strcmp(name, "episode_back") || !strcmp(name, "episode_ahead")) && number && x >= 5 && x <= 120)
        *(!strcmp(name, "episode_back") ? &m->episode_back : &m->episode_ahead) = x;
    else if ((!strcmp(name, "fn") || !strcmp(name, "fn_press")) && number && x < FN_COUNT)
        m->fn_action = x; /* fn_press: the first build of D33, when it was taken for a button */
    else if (!strcmp(name, "fn_held") && number && x < FN_COUNT)
        m->fn_held = x;
    else if (!strcmp(name, "button_prev") && number && x < FN_COUNT)
        m->button_action[BTN_PREV] = x;
    else if (!strcmp(name, "button_play") && number && x < FN_COUNT)
        m->button_action[BTN_PLAY] = x;
    else if (!strcmp(name, "button_next") && number && x < FN_COUNT)
        m->button_action[BTN_NEXT] = x;
    else if (!strcmp(name, "button_vol_up") && number && x < FN_COUNT)
        m->button_action[BTN_VOL_UP] = x;
    else if (!strcmp(name, "button_vol_down") && number && x < FN_COUNT)
        m->button_action[BTN_VOL_DOWN] = x;
    else if (!strcmp(name, "double_button") && number && x < BTN_COUNT)
        m->double_button = x;
    else if (!strcmp(name, "double_action") && number && x < FN_COUNT)
        m->double_action = x;
    else if (!strcmp(name, "keyboard") && number && x < KEYBOARD_LAYOUTS)
        m->keyboard = x;
    else if (!strcmp(name, "language"))
        snprintf(m->language, sizeof(m->language), "%s", v);
    else if (!strcmp(name, "screen_off")) {
        if (number && (x == 0 || (x >= SCREEN_OFF_MIN && x <= SCREEN_OFF_MAX)))
            m->screen_off = x;
    } else if (!strcmp(name, "home"))
        read_list(v, m->home, &m->home_count);
    else if (!strcmp(name, "music"))
        read_list(v, m->music, &m->music_count);
    else if (!strcmp(name, "quick")) { /* D84: what this build knows of them, and no more than fit */
        int list[NAV_COUNT], n = 0;
        if (read_list(v, list, &n)) {
            m->quick_count = 0;
            for (int i = 0; i < n && m->quick_count < QUICK_MAX; i++)
                if (list[i] < QUICK_KINDS)
                    m->quick[m->quick_count++] = list[i];
        }
    }
    else if (!strcmp(name, "pin")) {
        if (!*pins_cleared) { /* the file's pins replace the defaults */
            m->pin_count = 0;
            pins_out_count = 0;
            *pins_cleared = true;
        }
        const char *colon = strchr(v, ':');
        for (int t = 0; colon && t < 7 && m->pin_count < PIN_MAX; t++)
            if ((size_t)(colon - v) == strlen(TYPES[t]) && !strncmp(v, TYPES[t], (size_t)(colon - v))) {
                int id = lib->item_from_key((ItemType)t, colon + 1);
                if (id >= 0)
                    m->pins[m->pin_count++] = (Item){(ItemType)t, id};
                else if (pin_may_be_out((ItemType)t, colon + 1) && pins_out_count < PIN_MAX && strlen(v) < PIN_LINE) {
                    pins_out[pins_out_count].at = m->pin_count + pins_out_count;
                    snprintf(pins_out[pins_out_count++].line, PIN_LINE, "%s", v);
                }
            }
    }
}
static void add_before_settings(Model *m, int section) {
    int at = m->home_count;
    for (int i = 0; i < m->home_count; i++) {
        if (m->home[i] == section)
            return;
        if (m->home[i] == NAV_SETTINGS)
            at = i;
    }
    if (m->home_count == NAV_COUNT)
        return;
    memmove(m->home + at + 1, m->home + at, (size_t)(m->home_count - at) * sizeof(int));
    m->home[at] = section;
    m->home_count++;
}
static void add_before_library(Model *m, int section) {
    int at = m->music_count;
    for (int i = 0; i < m->music_count; i++) {
        if (m->music[i] == section)
            return;
        if (m->music[i] == NAV_LIBRARY)
            at = i;
    }
    if (m->music_count == NAV_COUNT)
        return;
    memmove(m->music + at + 1, m->music + at, (size_t)(m->music_count - at) * sizeof(int));
    m->music[at] = section;
    m->music_count++;
}
void prefs_read(Model *m, const char *text) {
    char line[700];
    bool pins_cleared = false;
    int version = 0;
    if (!strncmp(text, "version=", 8))
        version = atoi(text + 8);
    m->prefs_version = version;
    while (*text) {
        size_t n = strcspn(text, "\n");
        if (n < sizeof(line)) {
            memcpy(line, text, n);
            line[n] = 0;
            read_line(m, line, &pins_cleared);
        }
        text += n + (text[n] ? 1 : 0);
    }
    /* Sections added since the file was written join Home ahead of Settings. */
    if (version >= 1 && version < 2)
        add_before_settings(m, NAV_DARWIN);
    if (version >= 1 && version < 3)
        add_before_settings(m, NAV_MUSIC_SETTINGS);
    /* Library scan (D60) joins the end of Music, where it can be hidden. */
    bool has_library = false;
    for (int i = 0; i < m->music_count; i++)
        has_library |= m->music[i] == NAV_LIBRARY;
    if (version >= 1 && version < 4 && !has_library && m->music_count < NAV_COUNT)
        m->music[m->music_count++] = NAV_LIBRARY;
    /* Audiobooks (D67) and Podcasts (D68): on Home ahead of Settings, in Music
     * ahead of Library scan. */
    if (version >= 1 && version < 5) {
        add_before_settings(m, NAV_AUDIOBOOKS);
        add_before_library(m, NAV_AUDIOBOOKS);
    }
    if (version >= 1 && version < 6) {
        add_before_settings(m, NAV_PODCASTS);
        add_before_library(m, NAV_PODCASTS);
    }
    if (version >= 1 && version < 7)
        add_before_settings(m, NAV_FILES);
    if (version >= 1 && version < 8) {
        add_before_library(m, NAV_ALL_ARTISTS);
        add_before_library(m, NAV_GENRES);
        add_before_library(m, NAV_MOST_PLAYED);
        add_before_library(m, NAV_HISTORY);
    }
    if (version >= 1 && version < 10) { /* Cover Flow (D190): after Albums, or with no Albums ahead of Library scan */
        bool has = false;
        int at = -1;
        for (int i = 0; i < m->music_count; i++) {
            has |= m->music[i] == NAV_COVER_FLOW;
            if (m->music[i] == NAV_ALBUMS)
                at = i + 1;
        }
        if (at < 0)
            add_before_library(m, NAV_COVER_FLOW);
        else if (!has && m->music_count < NAV_COUNT) {
            memmove(m->music + at + 1, m->music + at, (size_t)(m->music_count - at) * sizeof(int));
            m->music[at] = NAV_COVER_FLOW;
            m->music_count++;
        }
    }
    if (version >= 1 && version < 11) { /* Shuffle all (D286): after All tracks, or with none ahead of Library scan */
        bool has = false;
        int at = -1;
        for (int i = 0; i < m->music_count; i++) {
            has |= m->music[i] == NAV_SHUFFLE_ALL;
            if (m->music[i] == NAV_TRACKS)
                at = i + 1;
        }
        if (at < 0)
            add_before_library(m, NAV_SHUFFLE_ALL);
        else if (!has && m->music_count < NAV_COUNT) {
            memmove(m->music + at + 1, m->music + at, (size_t)(m->music_count - at) * sizeof(int));
            m->music[at] = NAV_SHUFFLE_ALL;
            m->music_count++;
        }
    }
}
bool prefs_load(Model *m, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    char *text = calloc(1, PREFS_MAX + 1);
    size_t n = text ? fread(text, 1, PREFS_MAX, f) : 0;
    fclose(f);
    if (text && n)
        prefs_read(m, text);
    free(text);
    return n > 0;
}
bool prefs_save(const char *text, const char *path) {
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s.part", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0)
        return false;
    size_t n = strlen(text);
    bool ok = write(fd, text, n) == (ssize_t)n;
    ok = !fsync(fd) && ok;
    ok = !close(fd) && ok;
    ok = ok && !rename(tmp, path);
    if (!ok)
        unlink(tmp);
    return ok;
}
