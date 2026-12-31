/* Settings' map, words and search (src/settings_map.c, settings_words.c, settings_find.c) on their own, for the seven
 * players and as SonixOS's guest: nothing of LVGL's or Sonix's is needed. tools/asan-check.sh builds and runs it. */
#include "../src/settings_map.h"
#include "../src/settings_words.h"
#include "../src/settings_find.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    SetFacts f;
} Player;
#define EVERY .home_player = true, .mseb = true, .shuffle_albums = true, .next_in_order = true, .clock = true, .detailed = true, .bottom_player = true, .next_bar = true
#define ALONE .alone = true, .backups = true, .card_check = true, .card_format = true
#define RADIOS_NO_CAST .wifi = true, .bluetooth = true, .bt_receive = true, .transfer = true, .wifi_sync = true, .picks = true
#define RADIOS RADIOS_NO_CAST, .airplay = true, .dlna = true
static const Player PLAYERS[] = {
    {"RS2 II", {EVERY, ALONE, .darwin = true, .dac_mode = true}},
    {"R1", {EVERY, ALONE, RADIOS, .dac = true, .dac_mode = true}},
    {"R3 Pro II", {EVERY, ALONE, RADIOS, .dac = true, .dac_mode = true}},
    {"AP80 Pro Max", {EVERY, ALONE, RADIOS, .wifi_rests = true, .dac = true, .dac_mode = true}},
    {"V1", {EVERY, ALONE, RADIOS, .dac = true, .dac_mode = true, .pocket = true}},
    /* its image has neither AirPlay nor DLNA (D306) */
    {"M1 Plus", {ALONE, RADIOS_NO_CAST, .home_player = true, .shuffle_albums = true, .next_in_order = true, .clock = true, .detailed = true, .bottom_player = true, .next_bar = true, .dac = true, .digital_out = true}},
    {"F28", {EVERY, ALONE, .bluetooth = true, .dac = true, .dsd_fixed = true, .no_lineout = true, .dac_mode = true}},
};
#define PLAYER_COUNT ((int)(sizeof(PLAYERS) / sizeof(PLAYERS[0])))
/* Started from SonixOS: nothing of Oasis alone's, and its radios are SonixOS's. */
static SetFacts guest_of(SetFacts f) {
    f.guest = true;
    f.alone = f.backups = f.card_check = f.card_format = false;
    f.wifi = f.bluetooth = f.bt_receive = f.airplay = f.dlna = f.transfer = f.wifi_sync = f.picks = false;
    return f;
}
static const SetFacts *player(const char *name) {
    for (int i = 0; i < PLAYER_COUNT; i++)
        if (!strcmp(PLAYERS[i].name, name))
            return &PLAYERS[i].f;
    abort();
}
static int wrong;
static void fail(const char *test, const char *what, const char *got) {
    printf("OASIS_SETTINGS_MAP_WRONG %s: %s%s%s\n", test, what, got ? ": " : "", got ? got : "");
    wrong++;
}
static void page_words(SetPage page, const SetFacts *f, char *out, size_t size) {
    SetSection s[12];
    int n = set_sections(page, f, s, 12);
    size_t at = 0;
    out[0] = 0;
    for (int i = 0; i < n; i++) {
        at += (size_t)snprintf(out + at, size - at, "%s%s:", i ? " | " : "", s[i].caps);
        for (int k = 0; k < s[i].count; k++)
            at += (size_t)snprintf(out + at, size - at, " %s", s[i].rows[k]);
    }
}
static void expect(SetPage page, const SetFacts *f, const char *want) {
    char got[1024];
    page_words(page, f, got, sizeof(got));
    if (strcmp(got, want)) {
        printf("wanted %s\n", want);
        fail("pages", set_page_title(page), got);
    }
}
#define FIRST_TOP "SOUND: p-output p-equalizers p-volume | PLAYBACK: p-playing p-speech | LIBRARY: p-library p-organize | " \
    "APPEARANCE: p-display p-nowplaying p-home p-musicpage p-browsing | CONTROLS: p-controls quick | CONNECTIONS: "
#define FIRST_END " | SYSTEM: power language keyboard clock p-backup p-card p-update about"
static void pages_are_as_planned(void) {
    const SetFacts *r1 = player("R1"), *v1 = player("V1");
    static const char *const RADIO[] = {"R1", "R3 Pro II", "AP80 Pro Max", "V1"};
    for (int i = 0; i < 4; i++)
        expect(SP_FIRST, player(RADIO[i]), FIRST_TOP "wifi bluetooth p-sync p-receiver p-usb" FIRST_END);
    expect(SP_FIRST, player("RS2 II"), FIRST_TOP "p-usb" FIRST_END);
    expect(SP_FIRST, player("M1 Plus"), FIRST_TOP "wifi bluetooth p-sync usb-transfer" FIRST_END); /* no Play from other apps */
    expect(SP_FIRST, player("F28"), FIRST_TOP "bluetooth p-usb" FIRST_END);
    expect(SP_OUTPUT, player("RS2 II"), "OUTPUT: darwin dsd");
    expect(SP_OUTPUT, r1, "OUTPUT: dac dsd");
    expect(SP_EQUALIZERS, r1, "EQUALIZERS: eq peq mseb");
    expect(SP_EQUALIZERS, player("M1 Plus"), "EQUALIZERS: eq peq");
    expect(SP_VOLUME, r1, "VOLUME: volume-limit volume-start balance lineout | REPLAY GAIN: rg");
    expect(SP_VOLUME, player("M1 Plus"), "VOLUME: volume-limit volume-start balance lineout digital-out | REPLAY GAIN: rg"); /* D494 */
    expect(SP_PLAYING, r1, "BETWEEN TRACKS: gapless crossfade | ALBUMS: albums-in-order shuffle-albums next-album-in-order | "
                           "STARTING AND SKIPPING: resume skip-paused");
    expect(SP_SPEECH, r1, "AUDIOBOOKS: book-back book-ahead book-rewind | PODCASTS: pod-back pod-ahead pod-rewind");
    expect(SP_NOW_PLAYING, r1, "NOW PLAYING: bar next-bar track-opens-np immersive");
    expect(SP_MUSIC_PAGE, r1, "MUSIC PAGE: music-view categories music-counts");
    expect(SP_BROWSING, r1, "PAGES: p-albums p-artists p-sleeves | LISTS: playlist-order track-lengths queue-numbers | FILES: files-own files-extras");
    expect(SP_ALBUMS, r1, "ALBUMS: album-order albums album-columns album-year album-detailed album-genre track-numbers discs");
    expect(SP_ARTISTS, r1, "ARTISTS: artists-list artists-style artist-counts artist-head artist-albums artist-choice");
    expect(SP_SLEEVES, r1, "SLEEVES: flow-immersive flow-slider flow-own-shape");
    expect(SP_SYNC, r1, "SYNC: wifisync picks transfer");
    expect(SP_RECEIVER, r1, "PLAY FROM OTHER APPS: airplay dlna");
    expect(SP_USB, v1, "USB: usb-dac usb-transfer");
    expect(SP_CARD, r1, "CARD: check-card format-card");
    SetFacts plain = *r1;
    plain.detailed = plain.shuffle_albums = plain.next_in_order = false;
    expect(SP_ALBUMS, &plain, "ALBUMS: album-order albums album-columns album-year album-detailed track-numbers discs");
    expect(SP_PLAYING, &plain, "BETWEEN TRACKS: gapless crossfade | ALBUMS: albums-in-order | STARTING AND SKIPPING: resume skip-paused");
}
/* A guest, or a dev session: half of System isn't there, and nothing is left hanging. */
static void a_guest_has_its_own(void) {
    SetFacts g = guest_of(*player("RS2 II"));
    expect(SP_FIRST, &g, "SOUND: p-output p-equalizers p-volume | PLAYBACK: p-playing p-speech | LIBRARY: p-library | "
           "APPEARANCE: p-display p-nowplaying p-home p-musicpage p-browsing | CONTROLS: p-controls quick | CONNECTIONS: usb-dac | "
           "SYSTEM: power language keyboard clock about");
    expect(SP_VOLUME, &g, "VOLUME: volume-limit balance lineout | REPLAY GAIN: rg");
    g = guest_of(*player("M1 Plus")); /* nothing to connect at all: the group isn't there */
    char words[1024];
    page_words(SP_FIRST, &g, words, sizeof(words));
    if (strstr(words, "CONNECTIONS"))
        fail("a_guest_has_its_own", "an empty group", words);
}
/* Every way the facts that make rows can stand together, each on or off. */
static void each_fact(void (*check)(const SetFacts *f, const char *who)) {
    for (int p = 0; p < PLAYER_COUNT; p++) {
        SetFacts f = PLAYERS[p].f, g = guest_of(f);
        check(&f, PLAYERS[p].name);
        check(&g, PLAYERS[p].name);
        for (int bits = 0; bits < 1 << 12; bits++) {
            f = PLAYERS[p].f;
            bool *const ON[] = {&f.wifi, &f.bluetooth, &f.airplay, &f.dlna, &f.transfer, &f.wifi_sync, &f.picks, &f.dac_mode, &f.alone,
                                &f.backups, &f.card_check, &f.card_format};
            for (int b = 0; b < 12; b++)
                *ON[b] = bits >> b & 1;
            check(&f, PLAYERS[p].name);
        }
    }
}
/* The pages that can be reached from the first, as the program goes through them. */
static int reached(const SetFacts *f, SetPage *out) {
    int n = 0;
    out[n++] = SP_FIRST;
    for (int at = 0; at < n; at++) {
        SetSection s[12];
        int count = set_sections(out[at], f, s, 12);
        for (int i = 0; i < count; i++)
            for (int k = 0; k < s[i].count; k++)
                if (set_page_of(s[i].rows[k]) != SP_COUNT)
                    out[n++] = set_page_of(s[i].rows[k]);
    }
    return n;
}
static void check_one_place(const SetFacts *f, const char *who) {
    const char *seen[128];
    int n = 0;
    SetPage pages[32];
    int page_count = reached(f, pages);
    for (int p = 0; p < page_count; p++) {
        SetSection s[12];
        int count = set_sections(pages[p], f, s, 12);
        for (int i = 0; i < count; i++) {
            if (!s[i].count)
                fail("no_empty_section", who, s[i].caps);
            for (int k = 0; k < s[i].count; k++) {
                for (int j = 0; j < n; j++)
                    if (!strcmp(seen[j], s[i].rows[k]))
                        fail("each_key_is_in_one_place", who, s[i].rows[k]);
                seen[n++] = s[i].rows[k];
            }
        }
    }
}
static void check_one_row(const SetFacts *f, const char *who) {
    SetPage pages[32];
    int page_count = reached(f, pages);
    for (int p = 1; p < page_count; p++) {
        SetSection s[12];
        int rows = 0, count = set_sections(pages[p], f, s, 12);
        for (int i = 0; i < count; i++)
            rows += s[i].count;
        if (rows < 2)
            fail("no_page_holds_one_row", who, set_page_title(pages[p]));
    }
}
/* Reset all settings: on Backup and restore, or a row of System where there are no backups; a guest has none, as before. */
static void check_reset(const SetFacts *f, const char *who) {
    SetSection s[12];
    int count = set_sections(SP_FIRST, f, s, 12), backup = 0, reset = 0, at = 0, update = 0;
    for (int k = 0; k < s[count - 1].count; k++) {
        const char *key = s[count - 1].rows[k];
        backup += !strcmp(key, "p-backup");
        if (!strcmp(key, "reset"))
            reset++, at = k;
        if (!strcmp(key, "p-update"))
            update = k;
    }
    if (backup + reset != (f->alone ? 1 : 0) || (reset && at != update - 1))
        fail("reset_is_somewhere", who, NULL);
}
static void page_titles(void) {
    static const struct {
        SetPage page;
        const char *title;
    } T[] = {{SP_FIRST, "Settings"}, {SP_OUTPUT, "Output and DAC"}, {SP_EQUALIZERS, "Equalizers"}, {SP_VOLUME, "Volume and replay gain"},
             {SP_PLAYING, "Music playback"}, {SP_SPEECH, "Audiobooks and podcasts"}, {SP_NOW_PLAYING, "Now Playing"}, {SP_MUSIC_PAGE, "Music page"},
             {SP_BROWSING, "Albums and artists"}, {SP_ALBUMS, "Albums"}, {SP_ARTISTS, "Artists"}, {SP_SLEEVES, "Sleeves"}, {SP_SYNC, "Sync"},
             {SP_RECEIVER, "Play from other apps"}, {SP_USB, "USB"}, {SP_CARD, "Card"}};
    if (sizeof(T) / sizeof(T[0]) != SP_COUNT)
        fail("page_titles", "a page without a title here", NULL);
    for (size_t i = 0; i < sizeof(T) / sizeof(T[0]); i++)
        if (strcmp(set_page_title(T[i].page), T[i].title))
            fail("page_titles", T[i].title, set_page_title(T[i].page));
    if (set_page_of("p-usb") != SP_USB || set_page_of("usb-dac") != SP_COUNT || set_page_of("p-display") != SP_COUNT)
        fail("page_titles", "set_page_of", NULL);
}
/* ---- The words ---- */
static const char *current; /* the player whose words are being read */
#define WORDS_MAX (SET_WORDS + 1)
static int letters(const char *s) { /* characters, not bytes: “ is three */
    int n = 0;
    for (; *s; s++)
        n += (*s & 0xC0) != 0x80;
    return n;
}
static int words_in(const char *s) {
    int n = 0;
    for (bool in = false; *s; s++) {
        if (*s != ' ' && !in)
            n++;
        in = *s != ' ';
    }
    return n;
}
/* Each player, its guest, and each of them with any one fact the other way. */
static void each_one(void (*check)(const SetFacts *f)) {
    const int bools = (int)offsetof(SetFacts, converter);
    for (int p = 0; p < PLAYER_COUNT * 2; p++) {
        SetFacts base = p % 2 ? guest_of(PLAYERS[p / 2].f) : PLAYERS[p / 2].f;
        current = PLAYERS[p / 2].name;
        check(&base);
        for (int a = 0; a < bools; a++) {
            SetFacts f = base;
            ((bool *)&f)[a] = !((bool *)&f)[a];
            check(&f);
        }
        for (int c = SET_CONV_NONE; c <= SET_CONV_ES9219C; c++) {
            base.converter = c;
            check(&base);
        }
    }
}
static void a_line_is_short(const SetFacts *f) {
    SetWord w[WORDS_MAX];
    int n = set_words(f, w, WORDS_MAX);
    if (n > SET_WORDS)
        fail("a_line_is_short", "more words than SET_WORDS", NULL);
    for (int i = 0; i < n; i++) {
        const char *said[] = {w[i].line, set_line(w[i].key, f), set_why(w[i].key, f)};
        for (int k = 0; k < 3; k++)
            if (said[k] && (letters(said[k]) > 40 || !said[k][0] || said[k][strlen(said[k]) - 1] == '.'))
                fail("a_line_is_short", w[i].key, said[k]);
    }
}
static bool a_line_of(const SetWord *w, int n, const char *key, const char *text) {
    for (int i = 0; i < n; i++)
        if (!strcmp(w[i].key, key) && w[i].line && !strcmp(w[i].line, text))
            return true;
    return false;
}
static void a_paragraph_is_short(const SetFacts *f) {
    SetWord w[WORDS_MAX];
    int n = set_words(f, w, WORDS_MAX);
    for (int i = 0; i < n; i++) {
        if (i && !strcmp(w[i].section, w[i - 1].section))
            continue;
        SetAbout a[16];
        int count = set_about(w[i].section, f, a, 16);
        if (count > 8) /* the sheet's own lines (ABOUT_ITEMS) */
            fail("a_paragraph_is_short", "more than a sheet holds", w[i].section);
        for (int k = 0; k < count; k++) {
            if (!a[k].text[0] || !a[k].name[0])
                fail("a_paragraph_is_short", w[i].section, "nothing said");
            for (int t = 0; t < SET_ABOUT_TEXTS && a[k].text[t]; t++) {
                bool line = t == 0 && f->pocket && a_line_of(w, n, a[k].key, a[k].text[t]);
                if (words_in(a[k].text[t]) > 40 || (!line && a[k].text[t][strlen(a[k].text[t]) - 1] != '.'))
                    fail("a_paragraph_is_short", a[k].name, a[k].text[t]);
            }
        }
    }
}
static const SetAbout *about_key(const SetAbout *a, int n, const char *key) {
    for (int i = 0; i < n; i++)
        if (!strcmp(a[i].key, key))
            return &a[i];
    return NULL;
}
static void the_i_explains_only_what_is_there(void) {
    static const SetPage PAGE[] = {SP_OUTPUT, SP_EQUALIZERS, SP_VOLUME, SP_PLAYING, SP_SPEECH, SP_NOW_PLAYING, SP_MUSIC_PAGE, SP_BROWSING,
                                   SP_ALBUMS, SP_ARTISTS, SP_SLEEVES, SP_SYNC, SP_RECEIVER, SP_USB, SP_CARD};
    static const char *const SLUG[] = {"output", "equalizers", "volume", "playing", "speech", "nowplaying", "musicpage", "browsing",
                                       "albums", "artists", "sleeves", "sync", "receiver", "usb", "card"};
    int explained = 0;
    for (int p = 0; p < PLAYER_COUNT; p++)
        for (int off = 0; off < 4; off++) {
            SetFacts f = PLAYERS[p].f;
            f.shuffle_albums = !(off & 1);
            f.detailed = !(off & 2);
            for (int g = 0; g < (int)(sizeof(PAGE) / sizeof(PAGE[0])); g++) {
                SetSection s[12];
                int count = set_sections(PAGE[g], &f, s, 12);
                for (int i = 0; i < count; i++) {
                    char section[80];
                    SetAbout a[16];
                    snprintf(section, sizeof(section), "%s/%s", SLUG[g], s[i].title);
                    int n = set_about(section, &f, a, 16);
                    explained += n;
                    for (int k = 0; k < n; k++) {
                        bool there = !a[k].key[0];
                        for (int r = 0; r < s[i].count; r++)
                            there = there || !strcmp(s[i].rows[r], a[k].key);
                        if (!there)
                            fail("the_i_explains_only_what_is_there", section, a[k].key);
                    }
                }
            }
        }
    if (explained < PLAYER_COUNT * 40)
        fail("the_i_explains_only_what_is_there", "hardly anything is explained", NULL);
    SetFacts f = *player("R1");
    SetAbout a[16];
    f.shuffle_albums = false;
    if (about_key(a, set_about("playing/Albums", &f, a, 16), "shuffle-albums"))
        fail("the_i_explains_only_what_is_there", "playing/Albums", "Shuffle albums, not there");
    f.pocket = f.detailed = true;
    if (!about_key(a, set_about("albums/Albums", &f, a, 16), "album-detailed"))
        fail("the_i_explains_only_what_is_there", "albums/Albums", "nothing of Detailed album pages");
}
/* A section's name is its page's and its title, its heading the title in capitals; one of the map's is on the map, so
 * that no words are left where no heading can show them. */
static void the_words_have_a_heading(const SetFacts *f) {
    SetWord w[WORDS_MAX];
    int n = set_words(f, w, WORDS_MAX);
    for (int i = 0; i < n; i++) {
        const char *slash = strchr(w[i].section, '/');
        char key[40];
        if (!slash || strcmp(slash + 1, w[i].title) || !w[i].caps[0] || strlen(w[i].caps) != strlen(w[i].title)) {
            fail("the_words_have_a_heading", w[i].section, w[i].title);
            continue;
        }
        snprintf(key, sizeof(key), "p-%.*s", (int)(slash - w[i].section), w[i].section);
        SetPage page = set_page_of(key);
        if (page == SP_COUNT)
            continue;
        SetSection s[12];
        int count = set_sections(page, f, s, 12);
        bool there = false;
        for (int k = 0; k < count; k++)
            there = there || (!strcmp(s[k].title, w[i].title) && !strcmp(s[k].caps, w[i].caps));
        if (!there)
            fail("the_words_have_a_heading", current, w[i].section);
    }
}
/* The pages with one list and nothing over it: an "i" needs a heading, so they have the words of one. */
static void a_page_of_one_heading_has_it_when_it_needs_an_i(void) {
    static const struct {
        const char *section, *player;
    } ONE[] = {{"balance/Channel balance", "R1"}, {"limit/Volume limit", "R1"}, {"screenoff/Screen off after", "R1"}, {"saver/Screensaver", "R1"},
               {"logo/Boot logo", "R1"}, {"double/Double click", "R1"}, {"playlistorder/Playlist order", "R1"}, {"artistmarks/Split at", "R1"},
               {"genremarks/Split at", "R1"}, {"nosplit/Artists not to split", "R1"}, {"usbdac/USB DAC", "R1"}, {"filters/Filter", "RS2 II"},
               {"wifi/Wi-Fi", "R1"}, {"bt/Bluetooth", "R1"}, {"btrx/Receive from a phone", "R1"}, {"airplay/AirPlay", "R1"}, {"dlna/DLNA", "R1"},
               {"transfer/Wi-Fi transfer", "R1"}, {"computer/Computer", "R1"}, {"syncdetails/Last sync", "R1"}, {"picks/Libraries", "R1"},
               {"picksend/Send", "R1"}};
    for (size_t i = 0; i < sizeof(ONE) / sizeof(ONE[0]); i++) {
        SetFacts f = *player(ONE[i].player);
        SetAbout a[16];
        f.screen_off = f.screen_off_minutes = f.boot_pictures = true;
        if (!set_about(ONE[i].section, &f, a, 16))
            fail("a_page_of_one_heading_has_it_when_it_needs_an_i", ONE[i].section, NULL);
    }
}
/* The V1's rows are one line: what a row's line says is the first thing its "i" says. */
static void pocket_has_its_line_in_the_i(const SetFacts *given) {
    SetFacts f = *given, wide = *given;
    f.pocket = true;
    wide.pocket = false;
    SetWord w[WORDS_MAX];
    int n = set_words(&f, w, WORDS_MAX);
    for (int i = 0; i < n; i++) {
        const char *why = set_why(w[i].key, &f);
        if (set_line(w[i].key, &f) != why)
            fail("pocket_has_its_line_in_the_i", w[i].key, set_line(w[i].key, &f));
        if (!w[i].line)
            continue;
        SetAbout a[16];
        const SetAbout *got = about_key(a, set_about(w[i].section, &f, a, 16), w[i].key);
        if (!got || strcmp(got->text[0], w[i].line))
            fail("pocket_has_its_line_in_the_i", w[i].key, got ? got->text[0] : "not in the i");
        const char *line = set_line(w[i].key, &wide);
        if (!line || (!why && strcmp(line, w[i].line)))
            fail("pocket_has_its_line_in_the_i", "off the V1", w[i].key);
    }
}
/* Android's lines (hifi-dawson/oasis-launcher at 284c459, SettingsWords.kt), in American spelling. Show year's isn't
 * among them: the year is on Now Playing whatever that switch says here, so its line is "In album lists"; nor is the
 * bottom player's, which Up next has none of either (below). */
static void same_as_android(void) {
    static const struct {
        const char *key, *line;
    } SAME[] = {{"gapless", "No silence between tracks"},
                {"albums-in-order", "Turns shuffle off as an album starts"}, {"shuffle-albums", "The next album is picked at random"},
                {"next-album-in-order", "Goes on to the next album or folder"}, {"skip-paused", "Skipping doesn't start the music"},
                {"m3u", "Each playlist as a file, both ways"}, {"album-colour", "Behind Now Playing"},
                {"album-colour-pages", "Music, albums, artists and playlists"}, {"bars-hide", "In lists of music"},
                {"track-opens-np", "When you tap a track in a list"},
                {"immersive", "Only the art, the track and controls"}, {"track-lengths", "In lists, albums and Up next"},
                {"queue-numbers", "Each track's place in the queue"}, {"album-year", "In album lists"},
                {"album-detailed", "Year, genre, tracks and format"}, {"artist-head", "Cover, name, Play and Shuffle on top"},
                {"artist-choice", "List, Covers or Sleeves, on the page"}, {"flow-immersive", "The covers alone, and larger"},
                {"flow-own-shape", "Not cut square"}, {"track-artist", "In Now Playing, not the album's"},
                {"split-artists", "“A feat. B” is listed under both"}, {"split-album-artists", "Files an album under each artist"},
                {"split-genres", "“Rock; Blues” is listed under both"}, {"join-albums", "By name and folder, whatever the artist"},
                {"articles", "The Beatles is filed under B"}, {"pinyin", "周杰伦 is filed under Z"}, {"reset", "Your library and playlists stay"}};
    for (size_t i = 0; i < sizeof(SAME) / sizeof(SAME[0]); i++) {
        const char *line = set_line(SAME[i].key, player("R1"));
        if (!line || strcmp(line, SAME[i].line))
            fail("same_as_android", SAME[i].key, line ? line : "no line");
    }
    /* why a row is off comes before what it does */
    SetFacts f = *player("R1");
    f.reduced_motion = true;
    f.bottom_player = f.home_player = false;
    const char *bars = set_line("bars-hide", &f), *bar = set_line("bar", &f);
    if (!bars || strcmp(bars, "Off while Reduced motion is on") || !bar || strcmp(bar, "Quick controls can open Now Playing"))
        fail("same_as_android", "why before what", bars);
    if (strcmp(set_line("dsd", player("F28")), "Always PCM: this converter has no DoP") || strcmp(set_line("lineout", player("F28")), "No line out on this player") ||
        set_line("dsd", player("R1")) || set_line("resume", player("R1")) || set_line("charge-limit", player("R1")))
        fail("same_as_android", "the firmware's own", NULL);
}

/* Each of the map's sections with words has them all: a heading misspelt here would drop its words without a sound. */
static void no_words_are_lost(void) {
    static const struct {
        const char *section;
        int count;
    } ON[] = {{"volume/Volume", 1}, {"playing/Between tracks", 2}, {"playing/Albums", 3}, {"playing/Starting and skipping", 2},
              {"speech/Audiobooks", 2}, {"speech/Podcasts", 2}, {"nowplaying/Now Playing", 4}, {"browsing/Lists", 2}, {"browsing/Files", 2},
              {"albums/Albums", 5}, {"artists/Artists", 3}, {"sleeves/Sleeves", 3}};
    SetFacts f = *player("V1"); /* with its lines there, every row of them */
    int all = 0, mapped = 0;
    for (size_t i = 0; i < sizeof(ON) / sizeof(ON[0]); i++) {
        SetAbout a[16];
        int n = set_about(ON[i].section, &f, a, 16);
        all += n;
        if (n != ON[i].count)
            fail("no_words_are_lost", ON[i].section, n ? "some are" : "all are");
    }
    SetWord w[WORDS_MAX];
    int n = set_words(&f, w, WORDS_MAX);
    for (int i = 0; i < n; i++) {
        char key[40];
        snprintf(key, sizeof(key), "p-%.*s", (int)strcspn(w[i].section, "/"), w[i].section);
        mapped += set_page_of(key) != SP_COUNT;
    }
    if (mapped != all)
        fail("no_words_are_lost", "a section of the map with words, not named here", NULL);
}
/* ---- The search ---- */
#include "../src/words_tables.inc"
static const WordLanguage *chosen;
static const char *in_language(const char *english) {
    for (int low = 0, high = chosen ? chosen->count - 1 : -1; low <= high;) {
        int mid = (low + high) / 2, c = strcmp(english, chosen->pairs[mid * 2]);
        if (!c)
            return chosen->pairs[mid * 2 + 1];
        if (c < 0)
            high = mid - 1;
        else
            low = mid + 1;
    }
    return english;
}
/* A few words of its own, so what is found doesn't wait for a translation. */
static const char *german(const char *english) {
    return !strcmp(english, "Gapless playback") ? "Rückgabe ohne Lücke" : !strcmp(english, "Volume limit") ? "Größte Lautstärke" : english;
}
static const char *russian(const char *english) { return !strcmp(english, "Brightness") ? "Яркость и ёлка" : english; }
/* The other words for a setting on a player that has everything they are of: the first of them, or NULL. */
static const char *also_of(const char *key) {
    const char *words[SET_ALSO];
    const SetFacts all = {.fn_slider = true, .headphone_remote = true, .dre = true, .nos = true};
    return set_also(key, &all, words, SET_ALSO) ? words[0] : NULL;
}
static const char *chinese(const char *english) {
    const char *also = also_of("brightness");
    return !strcmp(english, "Brightness") ? "屏幕亮度" : also && !strcmp(english, also) ? "背光 liangdu" : english;
}
/* A player with everything its own pages may have besides. */
static const SetFacts *whole_player(const char *name) {
    static SetFacts f;
    f = *player(name);
    f.nos = f.dre = f.dsd_gain = f.charge_controls = f.charge_slow = f.led = f.headphone_remote = f.network_time = true;
    f.dac_charge = f.dac_mode; /* D513: only where there is a DAC mode to charge in */
    return &f;
}
static Findable every[FIND_MAX + 1];
static int every_count;
static int found[FIND_MAX], found_count;
static void find(const char *typed, FindWords words) { found_count = find_settings(every, every_count, typed, words, found, FIND_MAX); }
static const char *found_key(int i) { return i < found_count ? every[found[i]].key : "(nothing)"; }
static bool found_has(const char *key) {
    for (int i = 0; i < found_count; i++)
        if (!strcmp(found_key(i), key))
            return true;
    return false;
}
static void finds(const char *typed, FindWords words, const char *first) {
    find(typed, words);
    if (strcmp(found_key(0), first))
        fail("what_is_typed_finds", typed, found_key(0));
}
static void has_found(const char *typed, FindWords words, const char *key) {
    find(typed, words);
    if (!found_has(key))
        fail("what_is_typed_finds", typed, key);
}
static void what_is_typed_finds(void) {
    chosen = NULL;
    every_count = find_all(whole_player("R1"), every, FIND_MAX);
    finds("gapless", in_language, "gapless");
    /* Chinese by its characters and, the keyboard having none, by their sounds; Japanese the same */
    static const char *const SOUNDED[][3] = {{"zh", "度", "brightness"}, {"zh", "liangdu", "brightness"}, {"zh", "亮度", "brightness"}, {"ja", "明るさ", "brightness"},
                                             {"ja", "akarusa", "brightness"}, {"de", "helligkeit", "brightness"}, {"fr", "luminosite", "brightness"}, {"ru", "яркость", "brightness"}};
    for (size_t i = 0; i < sizeof(SOUNDED) / sizeof(SOUNDED[0]); i++) {
        for (size_t l = 0; l < sizeof(WORD_LANGUAGES) / sizeof(WORD_LANGUAGES[0]); l++)
            if (!strcmp(WORD_LANGUAGES[l].code, SOUNDED[i][0]))
                chosen = &WORD_LANGUAGES[l];
        has_found(SOUNDED[i][1], in_language, SOUNDED[i][2]);
    }
    chosen = NULL;
    static const char *const WIFI[] = {"wifi", "wi-fi", "Wi Fi", " WIFI "};
    for (int i = 0; i < 4; i++)
        finds(WIFI[i], in_language, "wifi");
    has_found("dark", in_language, "theme");
    has_found("bass", in_language, "eq");
    has_found("dongle", in_language, "usb-dac");
    has_found("drain", in_language, "dac-charge"); /* D513 */
    has_found("charge dac", in_language, "dac-charge");
    every_count = find_all(player("R1"), every, FIND_MAX); /* a charger Oasis cannot hold: no switch to find */
    find("charge dac", in_language);
    if (found_has("dac-charge"))
        fail("what_is_typed_finds", "charge dac", "dac-charge with no switch");
    every_count = find_all(whole_player("M1 Plus"), every, FIND_MAX); /* no DAC mode (D226) */
    find("charge dac", in_language);
    if (found_has("dac-charge"))
        fail("what_is_typed_finds", "charge dac", "dac-charge with no DAC mode");
    every_count = find_all(whole_player("R1"), every, FIND_MAX);
    has_found("hiss", in_language, "dre");
    has_found("album colour", in_language, "album-colour"); /* spelled either way */
    /* where it is narrows, and finds nothing by itself */
    finds("podcast skip", in_language, "pod-back");
    if (strcmp(found_key(1), "pod-ahead"))
        fail("what_is_typed_finds", "podcast skip", found_key(1));
    find("albums", in_language);
    if (strcmp(found_key(0), "p-browsing") || !found_has("p-albums") || found_has("track-numbers") || found_has("album-year"))
        fail("what_is_typed_finds", "albums", "every row of that page");
    has_found("sound", in_language, "p-output"); /* what people call the pages under a heading of the first page */
    finds("how to turn on the crossfade", in_language, "crossfade");
    /* every word, in any order, from the start of a word */
    has_found("skipping paused", in_language, "skip-paused");
    find("apless", in_language);
    if (found_count)
        fail("what_is_typed_finds", "apless", found_key(0));
    /* the other language, its letters with and without their marks, and the English names too */
    finds("ruckgabe", german, "gapless");
    finds("RÜCKGABE", german, "gapless");
    finds("gapless", german, "gapless");
    has_found("grosste", german, "volume-limit");
    finds("ярк", russian, "brightness");
    finds("ЯРК", russian, "brightness");
    has_found("елка", russian, "brightness");
    finds("度", chinese, "brightness");
    finds("亮度", chinese, "brightness");
    finds("liangdu", chinese, "brightness");
    finds("brightness", chinese, "brightness");
    static const char *const NOTHING[] = {"", "  ", "-", "zzz", "\xff\xc3"};
    for (int i = 0; i < 5; i++) {
        find(NOTHING[i], in_language);
        if (found_count)
            fail("what_is_typed_finds", "nothing", NOTHING[i]);
    }
    if (find_settings(every, every_count, "s", in_language, found, 5) != 5)
        fail("what_is_typed_finds", "no more than asked for", NULL);
}
static int times_found(const char *title) {
    int n = 0;
    for (int i = 0; i < found_count; i++)
        n += !strcmp(every[found[i]].title, title);
    return n;
}
/* A page and its one switch of the same name are one result: the page. By words of the switch alone, the switch. */
static void a_page_and_its_switch_once(void) {
    static const char *const ONCE[] = {"Wi-Fi", "Bluetooth", "Wi-Fi sync", "Channel balance", "Volume limit", "Equalizer", "AirPlay"};
    chosen = NULL;
    every_count = find_all(whole_player("R1"), every, FIND_MAX);
    for (size_t i = 0; i < sizeof(ONCE) / sizeof(ONCE[0]); i++) {
        find(ONCE[i], in_language);
        if (times_found(ONCE[i]) != 1 || every[found[0]].opens < 0)
            fail("a_page_and_its_switch_once", ONCE[i], found_key(0));
    }
}
static void says(const char *key, const char *want) {
    char got[200] = "not there";
    for (int i = 0; i < every_count; i++)
        if (!strcmp(every[i].key, key))
            find_where(every, every_count, &every[i], in_language, got, sizeof(got));
    if (strcmp(got, want))
        fail("each_says_where_it_is", key, got);
}
static void each_says_where_it_is(void) {
    chosen = NULL;
    every_count = find_all(whole_player("R1"), every, FIND_MAX);
    says("p-output", "Sound");
    says("p-display", "Appearance");
    says("theme", "Display");
    says("gapless", "Music playback");
    says("album-year", "Albums and artists › Albums");
    says("pod-back", "Audiobooks and podcasts › Podcasts");
    says("genre-marks", "Organize › Genres");
    says("rg-preamp", "Volume and replay gain › Replay gain");
    says("saver", "Display");
    every_count = find_all(whole_player("F28"), every, FIND_MAX);
    says("usb-dac", "USB");
    says("dac-charge", "USB › USB DAC");
}
/* Each player as it is and as a guest, by its name in the language chosen and in English: found, or its page is, by the same name. */
static void every_setting_is_found_by_its_name(void) {
    int settings = 0;
    for (int p = 0; p < PLAYER_COUNT * 2; p++) {
        SetFacts f = p % 2 ? guest_of(PLAYERS[p / 2].f) : PLAYERS[p / 2].f;
        every_count = find_all(&f, every, FIND_MAX + 1);
        settings += every_count;
        if (every_count > FIND_MAX)
            fail("every_setting_is_found_by_its_name", "more than FIND_MAX", PLAYERS[p / 2].name);
        for (int l = -1; l < (p % 2 ? 0 : (int)(sizeof(WORD_LANGUAGES) / sizeof(WORD_LANGUAGES[0]))); l++) { /* a guest has no more than the player */
            chosen = l < 0 ? NULL : &WORD_LANGUAGES[l];
            for (int i = 0; i < every_count; i++)
                for (int english = in_language(every[i].title) == every[i].title; english < 2; english++) {
                    find(english ? every[i].title : in_language(every[i].title), in_language);
                    bool there = false;
                    for (int k = 0; k < found_count; k++)
                        there = there || found[k] == i || (every[found[k]].opens == every[i].page && !strcmp(every[found[k]].title, every[i].title));
                    if (!there)
                        fail("every_setting_is_found_by_its_name", l < 0 ? "en" : WORD_LANGUAGES[l].code, every[i].key);
                }
        }
    }
    if (settings < PLAYER_COUNT * 2 * 110)
        fail("every_setting_is_found_by_its_name", "hardly any settings", NULL);
}
/* The keyboard has no Chinese or Japanese on it: each setting's name in those is found by its sound in Latin letters,
 * run together or with spaces. In pinyin that is a syllable for each character. */
static int characters(const char *s) {
    int n = 0;
    for (; *s; s++)
        n += (unsigned char)*s >= 0xE3 && (unsigned char)*s <= 0xE9; /* the first byte of one; “ and ） are not */
    return n;
}
static void every_setting_is_found_by_its_sound(void) {
    static const char *const SAMPLE[][3] = {
        {"zh", "yuyan", "language"}, {"zh", "wufeng", "gapless"}, {"zh", "xianshi", "p-display"}, {"zh", "shijian", "clock"},
        {"zh", "yin liang", "p-volume"}, {"zh", "lanya", "bluetooth"}, {"zh", "guanyu", "about"}, {"ja", "gengo", "language"},
        {"ja", "gamen", "p-display"}, {"ja", "onryou", "p-volume"}, {"ja", "ba-jon", "about-version"}, {"ja", "jikoku", "clock"},
        {"zh", "shengyin", "p-output"}, {"ja", "saundo", "p-output"}};
    for (int p = 0; p < PLAYER_COUNT * 2; p++)
        for (size_t l = 0; l < sizeof(WORD_LANGUAGES) / sizeof(WORD_LANGUAGES[0]); l++) {
            bool zh = !strcmp(WORD_LANGUAGES[l].code, "zh");
            if (!zh && strcmp(WORD_LANGUAGES[l].code, "ja"))
                continue;
            chosen = &WORD_LANGUAGES[l];
            SetFacts f = *whole_player(PLAYERS[p / 2].name);
            if (p % 2)
                f = guest_of(f);
            every_count = find_all(&f, every, FIND_MAX);
            for (int i = 0; i < every_count; i++) {
                const char *name = in_language(every[i].title), *sound[2];
                if (!characters(name))
                    continue;
                int sounds = set_sounds(name, sound, 2), syllables = 0;
                bool right = !zh;
                for (int k = 0; k < sounds; k++) {
                    syllables = 0;
                    for (const char *c = sound[k]; *c; c++) /* a word of small letters begins: DAC and mA are in the name too */
                        syllables += *c >= 'a' && *c <= 'z' && (c == sound[k] || c[-1] == ' ') && strncmp(c, "mA", 2);
                    right = right || syllables == characters(name);
                }
                if (!sounds || !right)
                    fail("every_setting_is_found_by_its_sound", every[i].title, sounds ? sound[0] : name);
                for (int k = 0; k < sounds; k++) {
                    char run[160];
                    int n = 0;
                    for (const char *c = sound[k]; *c && n < 159; c++)
                        if (*c != ' ')
                            run[n++] = *c;
                    run[n] = 0;
                    for (int spaced = 0; spaced < 2; spaced++) {
                        find(spaced ? sound[k] : run, in_language);
                        bool there = false;
                        for (int e = 0; e < found_count; e++)
                            there = there || found[e] == i || (every[found[e]].opens == every[i].page && !strcmp(every[found[e]].title, every[i].title));
                        if (!there)
                            fail("every_setting_is_found_by_its_sound", every[i].title, run);
                    }
                }
            }
            for (size_t i = 0; i < sizeof(SAMPLE) / sizeof(SAMPLE[0]); i++) {
                bool has = false;
                for (int e = 0; e < every_count; e++)
                    has = has || !strcmp(every[e].key, SAMPLE[i][2]);
                if (has && !strcmp(SAMPLE[i][0], WORD_LANGUAGES[l].code))
                    has_found(SAMPLE[i][1], in_language, SAMPLE[i][2]);
            }
        }
    const char *none[2];
    if (set_sounds("Brightness", none, 2))
        fail("every_setting_is_found_by_its_sound", "Brightness", none[0]);
}
/* Japanese as the Japanese keyboards type it (D514): kana. A name written in either kana is found by the other, and a
 * name in kanji by its reading in kana, as its reading in romaji found it and still does. */
static void hiragana_of(const char *name, char *out, size_t size) {
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p && n + 4 < size;) {
        if (p[0] == 0xE3 && p[1] && p[2]) {
            unsigned c = (p[0] & 0xFu) << 12 | (p[1] & 0x3Fu) << 6 | (p[2] & 0x3Fu);
            if (c >= 0x30A1 && c <= 0x30F6)
                c -= 0x60;
            out[n++] = (char)(0xE0 | c >> 12), out[n++] = (char)(0x80 | (c >> 6 & 0x3F)), out[n++] = (char)(0x80 | (c & 0x3F));
            p += 3;
        } else
            out[n++] = (char)*p++;
    }
    out[n] = 0;
}
static void kana_typed_finds(void) {
    static const char *const TYPED[][2] = {
        {"げんご", "language"},      {"がめん", "p-display"},     {"おんりょう", "p-volume"}, {"ばーじょん", "about-version"}, {"じこく", "clock"},
        {"さうんど", "p-output"},    {"あかるさ", "brightness"},  {"アカルサ", "brightness"}, {"じゅうでん", "dac-charge"},    {"ジュウデン", "dac-charge"},
        {"ばってりー", "power"},     {"バッテリー", "power"},     {"でんげん", "power"},      {"きーぼーど", "keyboard"},      {"すたんばい", "standby"},
        {"あーてぃすと", "split-artists"}, {"ぶんかつ", "split-artists"}, {"DAC もーど", "dac-charge"}, {"もーどでじゅうでん", "dac-charge"},
        {"juuden", "dac-charge"},    {"batteri", "power"},        {"充電", "dac-charge"}};
    for (size_t l = 0; l < sizeof(WORD_LANGUAGES) / sizeof(WORD_LANGUAGES[0]); l++)
        if (!strcmp(WORD_LANGUAGES[l].code, "ja"))
            chosen = &WORD_LANGUAGES[l];
    every_count = find_all(whole_player("R1"), every, FIND_MAX);
    for (size_t i = 0; i < sizeof(TYPED) / sizeof(TYPED[0]); i++) {
        find(TYPED[i][0], in_language);
        if (!found_has(TYPED[i][1]))
            fail("kana_typed_finds", TYPED[i][0], TYPED[i][1]);
    }
    /* Every name with kana in it, typed with its katakana as hiragana: itself, or the page of its name. */
    int tried = 0;
    for (int i = 0; i < every_count; i++) {
        const char *name = in_language(every[i].title);
        char typed[200];
        hiragana_of(name, typed, sizeof(typed));
        if (!strcmp(typed, name))
            continue;
        tried++;
        find(typed, in_language);
        bool there = false;
        for (int e = 0; e < found_count; e++)
            there = there || found[e] == i || (every[found[e]].opens == every[i].page && !strcmp(every[found[e]].title, every[i].title));
        if (!there)
            fail("kana_typed_finds", name, typed);
    }
    if (tried < 40)
        fail("kana_typed_finds", "too few names in katakana were tried", NULL);
    /* What is not kana is as it was: nothing found by a word that is nowhere, and English as typed. */
    find("ぬぬぬ", in_language);
    if (found_count)
        fail("kana_typed_finds", "ぬぬぬ", found_key(0));
    has_found("keyboard", in_language, "keyboard");
    chosen = NULL; /* and in English a reading is no word */
    find("じゅうでん", in_language);
    if (found_count)
        fail("kana_typed_finds", "じゅうでん in English", found_key(0));
}
/* The other words for a page are of what this player has, by the list just made: "fn" found Buttons where there is no Fn slider, and "dre"
 * the DAC page where there is no DRE. */
static bool also_has(const Findable *it, const char *word) {
    size_t n = strlen(word);
    for (int a = 0; a < SET_ALSO && it->also[a]; a++)
        for (const char *at = it->also[a]; (at = strstr(at, word)); at += n)
            if ((at == it->also[a] || at[-1] == ' ') && (!at[n] || at[n] == ' '))
                return true;
    return false;
}
static void other_words_are_of_this_player(const SetFacts *f) {
    const struct {
        const char *key, *word;
        bool there;
    } OF[] = {{"p-controls", "keys", true},  {"p-controls", "lock", true},  {"p-controls", "fn", f->fn_slider}, {"p-controls", "slider", f->fn_slider},
              {"p-controls", "wheel", !f->volume_buttons}, {"p-controls", "remote", f->headphone_remote}, {"dac", "converter", true},
              {"dac", "dre", f->dre},        {"dac", "nos", f->nos}};
    for (int i = 0; i < every_count; i++)
        for (size_t k = 0; k < sizeof(OF) / sizeof(OF[0]); k++)
            if (!strcmp(every[i].key, OF[k].key) && also_has(&every[i], OF[k].word) != OF[k].there)
                fail("other_words_are_of_this_player", OF[k].key, OF[k].word);
}
/* Every row of the map is there with a name, each once; what one needs is on its page; other words and an "i"'s are of settings there are. */
static void the_list_is_whole(const SetFacts *f) {
    SetPage pages[32];
    int page_count = reached(f, pages), rows = 0;
    every_count = find_all(f, every, FIND_MAX + 1);
    other_words_are_of_this_player(f);
    for (int p = 0; p < page_count; p++) {
        SetSection s[12];
        int n = set_sections(pages[p], f, s, 12);
        for (int i = 0; i < n; i++)
            for (int k = 0; k < s[i].count; k++) {
                int times = 0;
                for (int e = 0; e < every_count; e++)
                    times += every[e].page == (int)pages[p] && !strcmp(every[e].key, s[i].rows[k]) && every[e].title && every[e].title[0];
                if (times != 1)
                    fail("the_list_is_whole", current, s[i].rows[k]);
                rows++;
            }
    }
    for (int e = 0; e < every_count; e++) {
        rows -= every[e].page < SP_COUNT && !every[e].needs; /* that one shows with another */
        bool there = !every[e].needs;
        for (int k = 0; k < every_count; k++) {
            there = there || (every[k].page == every[e].page && !strcmp(every[k].key, every[e].needs));
            if (k != e && every[k].page == every[e].page && !strcmp(every[k].key, every[e].key))
                fail("the_list_is_whole", "twice", every[e].key);
        }
        if (!there)
            fail("the_list_is_whole", "needs what isn't there", every[e].key);
    }
    if (rows - f->detailed)
        fail("the_list_is_whole", current, "a row the map doesn't have");
    /* what is said of a setting is found with it */
    SetWord w[WORDS_MAX];
    int n = set_words(f, w, WORDS_MAX);
    static const char *const ELSEWHERE[] = {"btdevice/", "btrx/", "computer/", "syncdetails/", "picksend/"}; /* a device's or a computer's own page */
    for (int i = 0; i < n; i++) {
        bool skip = !w[i].key[0] || !strcmp(w[i].key, "key-lock"), there = false; /* that one is a choice of the rows above it */
        for (int k = 0; k < 5; k++)
            skip = skip || !strncmp(w[i].section, ELSEWHERE[k], strlen(ELSEWHERE[k]));
        skip = skip || (!strncmp(w[i].section, "backup/", 7) && !f->backups) || (!strncmp(w[i].section, "clock/", 6) && !f->clock) ||
               (!strncmp(w[i].section, "bt/", 3) && !f->bluetooth) || (!f->alone && (!strncmp(w[i].section, "backup/", 7) ||
               !strncmp(w[i].section, "about/", 6) || !strncmp(w[i].section, "organize/", 9))); /* no such page, or part of one */
        for (int e = 0; e < every_count && !skip; e++)
            there = there || (every[e].word && !strcmp(every[e].word->key, w[i].key) && !strcmp(every[e].word->section, w[i].section));
        if (!skip && !there)
            fail("the_list_is_whole", w[i].section, w[i].key);
    }
}
static void other_words_are_of_settings(void) {
    static const char *const KEYS[] = {"eq", "theme", "brightness", "volume-limit", "darwin", "dac", "mseb", "lineout", "digital-out", "volume-start", "wifisync",
                                       "transfer", "picks", "usb-transfer", "usb-dac", "power", "check-card", "format-card", "p-controls"};
    for (size_t i = 0; i < sizeof(KEYS) / sizeof(KEYS[0]); i++)
        if (!also_of(KEYS[i]))
            fail("other_words_are_of_settings", KEYS[i], "none");
    if (also_of("no such setting"))
        fail("other_words_are_of_settings", "no such setting", NULL);
}
/* Nothing said names what this player hasn't got. Screen off after said "slide Fn" where there is no Fn slider, and
 * Wi-Fi "for AirPlay" where there is none. */
static void nothing_said_is_another_players(const SetFacts *f) {
    SetWord w[WORDS_MAX];
    int n = set_words(f, w, WORDS_MAX);
    for (int i = 0; i < n; i++) {
        const char *said[] = {w[i].line, w[i].text[0], w[i].text[1], w[i].text[2], set_line(w[i].key, f), set_why(w[i].key, f)};
        for (int k = 0; k < 6; k++)
            if (said[k] && ((!f->fn_slider && strstr(said[k], "Fn")) || (!f->airplay && strstr(said[k], "AirPlay"))))
                fail("nothing_said_is_another_players", w[i].section, said[k]);
    }
}
/* What a section or a row says holds this. */
static bool explains(const SetFacts *f, const char *section, const char *key, const char *part) {
    SetWord w[WORDS_MAX];
    for (int i = 0, n = set_words(f, w, WORDS_MAX); i < n; i++)
        if (!strcmp(w[i].section, section) && !strcmp(w[i].key, key))
            for (int k = 0; k < SET_ABOUT_TEXTS - 1 && w[i].text[k]; k++)
                if (strstr(w[i].text[k], part))
                    return true;
    return false;
}
/* Four that said more than is so (D476): Wi-Fi rests for a phone on the AP80 Pro Max alone (D420), the bottom player is on
 * neither Now Playing nor Up next, and a computer paired for Wi-Fi sync shares its library without a code. The fourth,
 * Check card's, is ui.c's and in the offscreen test. */
static void what_is_said_is_so(void) {
    for (int i = 0; i < PLAYER_COUNT; i++) {
        const SetFacts *f = &PLAYERS[i].f;
        if (explains(f, "btrx/Receive from a phone", "", "Wi-Fi is off while a phone plays here") != !strcmp(PLAYERS[i].name, "AP80 Pro Max"))
            fail("what_is_said_is_so", "Wi-Fi while a phone plays", PLAYERS[i].name);
        const char *line = set_line("bar", f);
        if ((!f->pocket && (!line || strcmp(line, "Not on Now Playing or Up next"))) ||
            !explains(f, "nowplaying/Now Playing", "bar", "every page but Now Playing and Up next"))
            fail("what_is_said_is_so", "the bottom player", PLAYERS[i].name);
        if (f->picks && (!explains(f, "picks/Libraries", "", "paired for Wi-Fi sync needs no code") || explains(f, "picks/Libraries", "", "It pairs once with a code")))
            fail("what_is_said_is_so", "a library's code", PLAYERS[i].name);
    }
}
/* Charge in DAC mode has its name alone on the row: what Off does is behind the page's "i" (D516). */
static void dac_charge_has_no_line(const SetFacts *f) {
    SetWord w[WORDS_MAX];
    for (int i = 0, n = set_words(f, w, WORDS_MAX); i < n; i++)
        if (!strcmp(w[i].key, "dac-charge") && (w[i].line || !w[i].text[0] || !strstr(w[i].text[0], "plays on its own battery")))
            fail("dac_charge_has_no_line", current, w[i].line ? w[i].line : "nothing behind the i");
}
/* Sliding Fn darkens the screen only while it is set to: it comes as Key lock, which leaves the screen alone. */
static void fn_is_said_where_it_darkens(void) {
    for (int set = 0; set < 2; set++) {
        SetFacts f = *player("RS2 II");
        SetWord w[WORDS_MAX];
        f.fn_slider = true;
        f.fn_screen = set;
        f.screen_off = false;
        bool said = false;
        for (int i = 0, n = set_words(&f, w, WORDS_MAX); i < n; i++)
            said = said || (w[i].text[0] && strstr(w[i].text[0], "slide Fn"));
        if (said != f.fn_screen)
            fail("fn_is_said_where_it_darkens", set ? "set to Screen on/off" : "as it comes", NULL);
    }
}
/* What a section says is said of a row of its name only where that row is its own: Albums and artists › Albums had the
 * words of Organize's ALBUMS, and Genres' Split at those of Artists'. */
static void a_section_speaks_for_its_own(void) {
    static const char *const OWN[][2] = {{"p-albums", "(nothing)"}, {"artist-marks", "artistmarks/Split at"}, {"genre-marks", "genremarks/Split at"},
                                         {"saver", "saver/Screensaver"}, {"limit-on", "limit/Volume limit"}, {"wifi", "wifi/Wi-Fi"}};
    chosen = NULL;
    every_count = find_all(whole_player("R1"), every, FIND_MAX);
    for (size_t k = 0; k < sizeof(OWN) / sizeof(OWN[0]); k++) {
        const char *at = "(no such row)";
        for (int i = 0; i < every_count; i++)
            if (!strcmp(every[i].key, OWN[k][0]))
                at = every[i].word ? every[i].word->section : "(nothing)";
        if (strcmp(at, OWN[k][1]))
            fail("a_section_speaks_for_its_own", OWN[k][0], at);
    }
    find("files changed", in_language); /* Organize's: "Your files aren't changed by anything on this page" */
    if (found_has("p-albums"))
        fail("a_section_speaks_for_its_own", "files changed", "p-albums");
    /* Darwin's Filter row has no page of its own name, and keeps the words of the sheet it opens */
    every_count = find_all(whole_player("RS2 II"), every, FIND_MAX);
    for (int i = 0; i < every_count; i++)
        if (!strcmp(every[i].key, "filter") && (!every[i].word || strcmp(every[i].word->section, "filters/Filter")))
            fail("a_section_speaks_for_its_own", "filter", every[i].word ? every[i].word->section : "(nothing)");
}
/* And so what is typed finds a page by them only there. */
static void other_words_find_what_is_there(void) {
    static const struct {
        const char *who, *typed, *key;
        bool found;
    } FOUND[] = {{"RS2 II", "fn", "p-controls", true},        {"RS2 II", "wheel", "p-controls", true}, {"RS2 II", "remote", "p-controls", true},
                 {"R1", "fn", "p-controls", false},           {"R1", "slider", "p-controls", false},   {"R1", "lock", "p-controls", true},
                 {"R1", "dre", "dac", true},                  {"AP80 Pro Max", "dre", "dac", false},   {"AP80 Pro Max", "converter", "dac", true},
                 {"M1 Plus", "remote", "p-controls", false},  {"M1 Plus", "fn", "p-controls", false}};
    chosen = NULL;
    for (size_t i = 0; i < sizeof(FOUND) / sizeof(FOUND[0]); i++) {
        SetFacts f = *player(FOUND[i].who); /* as the players are: PLAYERS.md */
        f.headphone_remote = strcmp(FOUND[i].who, "M1 Plus") != 0;
        f.dre = !strcmp(FOUND[i].who, "R1") || !strcmp(FOUND[i].who, "R3 Pro II");
        f.fn_slider = !strcmp(FOUND[i].who, "RS2 II");
        every_count = find_all(&f, every, FIND_MAX);
        find(FOUND[i].typed, in_language);
        if (found_has(FOUND[i].key) != FOUND[i].found)
            fail("other_words_find_what_is_there", FOUND[i].who, FOUND[i].typed);
    }
}
int main(void) {
    pages_are_as_planned();
    a_guest_has_its_own();
    each_fact(check_one_place);
    each_fact(check_one_row);
    each_fact(check_reset);
    page_titles();
    each_one(a_line_is_short);
    each_one(a_paragraph_is_short);
    each_one(the_words_have_a_heading);
    each_one(pocket_has_its_line_in_the_i);
    each_one(nothing_said_is_another_players);
    each_one(dac_charge_has_no_line);
    fn_is_said_where_it_darkens();
    what_is_said_is_so();
    the_i_explains_only_what_is_there();
    a_page_of_one_heading_has_it_when_it_needs_an_i();
    no_words_are_lost();
    same_as_android();
    each_one(the_list_is_whole);
    other_words_are_of_settings();
    what_is_typed_finds();
    a_section_speaks_for_its_own();
    other_words_find_what_is_there();
    a_page_and_its_switch_once();
    each_says_where_it_is();
    every_setting_is_found_by_its_name();
    every_setting_is_found_by_its_sound();
    kana_typed_finds();
    if (wrong)
        return 1;
    puts("OASIS_SETTINGS_MAP_OK pages guest one_place one_row reset titles words found");
    return 0;
}
