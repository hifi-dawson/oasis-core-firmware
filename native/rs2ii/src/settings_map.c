#include "settings_map.h"
#include <stddef.h>
#include <string.h>
#define W(s) s /* English, said through T(): tools/words-extract.py */

static const struct {
    const char *key, *title;
} PAGES[SP_COUNT] = {
    [SP_FIRST] = {"", W("Settings")},
    [SP_OUTPUT] = {"p-output", W("Output and DAC")},
    [SP_EQUALIZERS] = {"p-equalizers", W("Equalizers")},
    [SP_VOLUME] = {"p-volume", W("Volume and replay gain")},
    [SP_PLAYING] = {"p-playing", W("Music playback")},
    [SP_SPEECH] = {"p-speech", W("Audiobooks and podcasts")},
    [SP_NOW_PLAYING] = {"p-nowplaying", W("Now Playing")},
    [SP_MUSIC_PAGE] = {"p-musicpage", W("Music page")},
    [SP_BROWSING] = {"p-browsing", W("Albums and artists")},
    [SP_ALBUMS] = {"p-albums", W("Albums")},
    [SP_ARTISTS] = {"p-artists", W("Artists")},
    [SP_SLEEVES] = {"p-sleeves", W("Sleeves")},
    [SP_SYNC] = {"p-sync", W("Sync")},
    [SP_RECEIVER] = {"p-receiver", W("Play from other apps")},
    [SP_USB] = {"p-usb", W("USB")},
    [SP_CARD] = {"p-card", W("Card")},
};
const char *set_page_title(SetPage page) { return (unsigned)page < SP_COUNT ? PAGES[page].title : ""; }
const char *set_page_name(SetPage page) { return page != SP_FIRST && (unsigned)page < SP_COUNT ? PAGES[page].key + 2 : ""; }
SetPage set_page_of(const char *key) {
    for (int i = 1; i < SP_COUNT; i++)
        if (!strcmp(PAGES[i].key, key))
            return (SetPage)i;
    return SP_COUNT;
}

typedef struct {
    SetSection *out;
    int n, max;
} Sections;
/* One more section; the rows put after are its own. One left with none gives its place to the next. */
static void head(Sections *s, const char *caps, const char *title) {
    if (s->n && !s->out[s->n - 1].count)
        s->n--;
    if (s->n == s->max)
        return;
    s->out[s->n++] = (SetSection){.caps = caps, .title = title};
}
static void row(Sections *s, const char *key, bool there) {
    SetSection *at = &s->out[s->n - 1];
    if (there && at->count < SET_ROWS)
        at->rows[at->count++] = key;
}
/* A page of what there is of up to three things: none, no row; one, that thing's own; more, the page. */
static void page_row(Sections *s, SetPage page, const char *const keys[3], const bool there[3]) {
    const char *only = NULL;
    int n = 0;
    for (int i = 0; i < 3; i++)
        if (keys[i] && there[i])
            only = keys[i], n++;
    row(s, n == 1 ? only : PAGES[page].key, n > 0);
}
static void first_page(Sections *s, const SetFacts *f) {
    head(s, W("SOUND"), W("Sound"));
    row(s, "p-output", true);
    row(s, "p-equalizers", true);
    row(s, "p-volume", true);
    head(s, W("PLAYBACK"), W("Playback"));
    row(s, "p-playing", true);
    row(s, "p-speech", true);
    head(s, W("LIBRARY"), W("Library"));
    row(s, "p-library", true);
    row(s, "p-organize", f->alone); /* a guest's settings are SonixOS's, copied afresh each time */
    head(s, W("APPEARANCE"), W("Appearance"));
    row(s, "p-display", true);
    row(s, "p-nowplaying", true);
    row(s, "p-home", true);
    row(s, "p-musicpage", true);
    row(s, "p-browsing", true);
    head(s, W("CONTROLS"), W("Controls"));
    row(s, "p-controls", true);
    row(s, "quick", true);
    head(s, W("CONNECTIONS"), W("Connections"));
    row(s, "wifi", f->wifi);
    row(s, "bluetooth", f->bluetooth);
    page_row(s, SP_SYNC, (const char *const[3]){"wifisync", "picks", "transfer"}, (const bool[3]){f->wifi_sync, f->picks, f->transfer});
    page_row(s, SP_RECEIVER, (const char *const[3]){"airplay", "dlna"}, (const bool[3]){f->airplay, f->dlna});
    page_row(s, SP_USB, (const char *const[3]){"usb-dac", "usb-transfer", "sync-details"}, (const bool[3]){f->dac_mode, f->alone, f->last_sync && !f->wifi_sync});
    head(s, W("SYSTEM"), W("System"));
    row(s, "power", true);
    row(s, "language", true);
    row(s, "keyboard", true);
    row(s, "clock", f->clock);
    row(s, "p-backup", f->alone && f->backups);
    page_row(s, SP_CARD, (const char *const[3]){"check-card", "format-card"},
             (const bool[3]){f->alone && f->card_check, f->alone && f->card_format});
    row(s, "reset", f->alone && !f->backups); /* else the last section of Backup and restore */
    row(s, "p-update", f->alone);
    row(s, "about", true);
}
int set_sections(SetPage page, const SetFacts *f, SetSection *out, int max) {
    Sections s = {out, 0, max};
    switch (page) {
    case SP_FIRST:
        first_page(&s, f);
        break;
    case SP_OUTPUT:
        head(&s, W("OUTPUT"), W("Output"));
        row(&s, "darwin", f->darwin);
        row(&s, "dac", f->dac);
        row(&s, "dsd", true);
        break;
    case SP_EQUALIZERS:
        head(&s, W("EQUALIZERS"), W("Equalizers"));
        row(&s, "eq", true);
        row(&s, "peq", true);
        row(&s, "mseb", f->mseb);
        break;
    case SP_VOLUME:
        head(&s, W("VOLUME"), W("Volume"));
        row(&s, "volume-limit", true);
        row(&s, "volume-start", f->alone); /* a guest starts at SonixOS's level */
        row(&s, "balance", true);
        row(&s, "lineout", true);
        row(&s, "digital-out", f->digital_out);
        head(&s, W("REPLAY GAIN"), W("Replay gain"));
        row(&s, "rg", true);
        break;
    case SP_PLAYING:
        head(&s, W("BETWEEN TRACKS"), W("Between tracks"));
        row(&s, "gapless", true);
        row(&s, "crossfade", true);
        head(&s, W("ALBUMS"), W("Albums"));
        row(&s, "albums-in-order", true);
        row(&s, "shuffle-albums", f->shuffle_albums);
        row(&s, "next-album-in-order", f->next_in_order);
        head(&s, W("STARTING AND SKIPPING"), W("Starting and skipping"));
        row(&s, "resume", true);
        row(&s, "skip-paused", true);
        break;
    case SP_SPEECH:
        head(&s, W("AUDIOBOOKS"), W("Audiobooks"));
        row(&s, "book-back", true);
        row(&s, "book-ahead", true);
        row(&s, "book-rewind", true);
        head(&s, W("PODCASTS"), W("Podcasts"));
        row(&s, "pod-back", true);
        row(&s, "pod-ahead", true);
        row(&s, "pod-rewind", true);
        break;
    case SP_NOW_PLAYING:
        head(&s, W("NOW PLAYING"), W("Now Playing"));
        row(&s, "bar", true);
        row(&s, "next-bar", true);
        row(&s, "track-opens-np", true);
        row(&s, "immersive", true);
        break;
    case SP_MUSIC_PAGE:
        head(&s, W("MUSIC PAGE"), W("Music page"));
        row(&s, "music-view", true);
        row(&s, "categories", true);
        row(&s, "music-counts", true);
        break;
    case SP_BROWSING:
        head(&s, W("PAGES"), W("Pages"));
        row(&s, "p-albums", true);
        row(&s, "p-artists", true);
        row(&s, "p-sleeves", true);
        head(&s, W("LISTS"), W("Lists"));
        row(&s, "playlist-order", true);
        row(&s, "track-lengths", true);
        row(&s, "queue-numbers", true);
        head(&s, W("FILES"), W("Files"));
        row(&s, "files-own", true);
        row(&s, "files-extras", true);
        break;
    case SP_ALBUMS:
        head(&s, W("ALBUMS"), W("Albums"));
        row(&s, "album-order", true);
        row(&s, "albums", true);
        row(&s, "album-columns", true);
        row(&s, "album-year", true);
        row(&s, "album-detailed", true);
        row(&s, "album-genre", f->detailed); /* only a detailed page has the line it is on */
        row(&s, "track-numbers", true);
        row(&s, "discs", true);
        break;
    case SP_ARTISTS:
        head(&s, W("ARTISTS"), W("Artists"));
        row(&s, "artists-list", true);
        row(&s, "artists-style", true);
        row(&s, "artist-counts", true);
        row(&s, "artist-head", true);
        row(&s, "artist-albums", true);
        row(&s, "artist-choice", true);
        break;
    case SP_SLEEVES:
        head(&s, W("SLEEVES"), W("Sleeves"));
        row(&s, "flow-immersive", true);
        row(&s, "flow-slider", true);
        row(&s, "flow-own-shape", true);
        break;
    case SP_SYNC:
        head(&s, W("SYNC"), W("Sync"));
        row(&s, "wifisync", f->wifi_sync);
        row(&s, "picks", f->picks);
        row(&s, "transfer", f->transfer);
        break;
    case SP_RECEIVER:
        head(&s, W("PLAY FROM OTHER APPS"), W("Play from other apps"));
        row(&s, "airplay", f->airplay);
        row(&s, "dlna", f->dlna);
        break;
    case SP_USB:
        head(&s, W("USB"), W("USB"));
        row(&s, "usb-dac", f->dac_mode);
        row(&s, "usb-transfer", f->alone);
        row(&s, "sync-details", f->last_sync && !f->wifi_sync); /* else on Wi-Fi sync's own page (D462) */
        break;
    case SP_CARD:
        head(&s, W("CARD"), W("Card"));
        row(&s, "check-card", f->alone && f->card_check);
        row(&s, "format-card", f->alone && f->card_format);
        break;
    case SP_COUNT:
        break;
    }
    if (s.n && !s.out[s.n - 1].count)
        s.n--;
    return s.n;
}
