#include "settings_find.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define W(s) s /* English, said through T(): tools/words-extract.py */

/* ---- Every setting ---- */
/* The rows of settings_map.c's pages, as settings_pages.inc draws them, and the page each opens; the ones with none
 * open a sheet or are the setting. */
static const struct {
    const char *key, *title;
    int opens;
} ROWS[] = {
    {"p-library", W("Scan and folders"), FIND_LIBRARY},
    {"p-organize", W("Organize"), FIND_ORGANIZE},
    {"p-display", W("Display"), FIND_DISPLAY},
    {"p-home", W("Home"), FIND_HOME},
    {"p-controls", W("Buttons"), FIND_CONTROLS},
    {"quick", W("Quick controls"), FIND_QUICK},
    {"wifi", W("Wi-Fi"), FIND_WIFI},
    {"bluetooth", W("Bluetooth"), FIND_BLUETOOTH},
    {"power", W("Battery and power"), FIND_POWER},
    {"language", W("Language"), FIND_LANGUAGE},
    {"keyboard", W("Keyboard"), FIND_KEYBOARD},
    {"clock", W("Date and time"), FIND_CLOCK},
    {"p-backup", W("Backup and restore"), FIND_BACKUP},
    {"p-update", W("Software update"), -1},
    {"about", W("About"), FIND_ABOUT},
    {"darwin", W("Darwin"), FIND_DARWIN},
    {"dac", W("DAC"), FIND_DAC},
    {"dsd", W("DSD output"), -1},
    {"eq", W("Equalizer"), FIND_EQ},
    {"peq", W("Parametric EQ"), FIND_PEQ},
    {"mseb", W("MSEB"), FIND_MSEB},
    {"volume-limit", W("Volume limit"), FIND_LIMIT},
    {"volume-start", W("Volume at start"), -1},
    {"balance", W("Channel balance"), FIND_BALANCE},
    {"lineout", W("Line out"), -1},
    {"digital-out", W("Digital output"), -1},
    {"rg", W("Replay gain"), FIND_REPLAY_GAIN},
    {"gapless", W("Gapless playback"), -1},
    {"crossfade", W("Crossfade"), -1},
    {"albums-in-order", W("Albums play in order"), -1},
    {"shuffle-albums", W("Shuffle albums"), -1},
    {"next-album-in-order", W("Next album in order"), -1},
    {"resume", W("Resume where you left off"), -1},
    {"skip-paused", W("Stay paused when skipping"), -1},
    {"book-back", W("Skip back"), -1},
    {"book-ahead", W("Skip ahead"), -1},
    {"book-rewind", W("Rewind after a pause"), -1},
    {"pod-back", W("Skip back"), -1},
    {"pod-ahead", W("Skip ahead"), -1},
    {"pod-rewind", W("Rewind after a pause"), -1},
    {"bar", W("Bottom player bar"), -1},
    {"next-bar", W("Next track on Now Playing"), -1},
    {"track-opens-np", W("Track opens Now Playing"), -1},
    {"immersive", W("Immersive Now Playing"), -1},
    {"music-view", W("Music page"), -1}, /* the choice at its top, with no name of its own */
    {"categories", W("Categories"), FIND_CATEGORIES},
    {"music-counts", W("Show category counts"), -1},
    {"playlist-order", W("Playlist order"), FIND_PLAYLIST_ORDER},
    {"track-lengths", W("Show track lengths"), -1},
    {"queue-numbers", W("Show numbers in Up next"), -1},
    {"files-own", W("Oasis's folders in Files"), -1},
    {"files-extras", W("Lyrics and pictures in Files"), -1},
    {"album-order", W("Album order"), -1},
    {"albums", W("Albums"), -1},
    {"album-columns", W("Columns of covers"), -1},
    {"album-year", W("Show year"), -1},
    {"album-detailed", W("Detailed album pages"), -1},
    {"album-genre", W("Show genre"), -1},
    {"track-numbers", W("Show track numbers"), -1},
    {"discs", W("Multi-disc albums"), -1},
    {"artists-list", W("Artists page"), -1},
    {"artists-style", W("Show artists as"), -1},
    {"artist-counts", W("Album counts for artists"), -1},
    {"artist-head", W("Artist page header"), -1},
    {"artist-albums", W("Albums on artist pages"), -1},
    {"artist-choice", W("Show this choice on artist pages"), -1},
    {"flow-immersive", W("Immersive Sleeves"), -1},
    {"flow-slider", W("Sleeves slider"), -1},
    {"flow-own-shape", W("Covers keep their shape"), -1},
    {"wifisync", W("Wi-Fi sync"), FIND_WIFI_SYNC},
    {"picks", W("Pick music"), FIND_PICKS},
    {"transfer", W("Wi-Fi transfer"), FIND_TRANSFER},
    {"airplay", W("AirPlay"), FIND_AIRPLAY},
    {"dlna", W("DLNA"), FIND_DLNA},
    {"usb-dac", W("USB DAC"), FIND_USB_DAC},
    {"usb-transfer", W("USB transfer"), -1},
    {"sync-details", W("Sync details"), -1},
    {"check-card", W("Check card"), -1},
    {"format-card", W("Format card"), -1},
    {"reset", W("Reset all settings"), -1},
};
typedef struct {
    Findable *out;
    int n, max, page;
    const char *caps, *section;
} List;
static void on(List *l, int page) { l->page = page, l->caps = l->section = ""; }
static void under(List *l, const char *caps, const char *section) { l->caps = caps, l->section = section; }
static void item(List *l, bool there, const char *key, const char *title, const char *needs, int opens) {
    if (there && l->n < l->max)
        l->out[l->n++] = (Findable){l->page, opens, l->caps, l->section, key, title, needs, NULL, {NULL}};
}
static void own(List *l, bool there, const char *key, const char *title, const char *needs) { item(l, there, key, title, needs, -1); }
/* The map's pages that can be reached, from the first on. */
static void mapped(List *l, const SetFacts *f, SetPage page) {
    SetFacts all = *f;
    SetSection s[12];
    all.detailed = true; /* the rows that show with another are found without it */
    int n = set_sections(page, &all, s, 12);
    for (int i = 0; i < n; i++) {
        on(l, page);
        under(l, s[i].caps, s[i].title);
        for (int k = 0; k < s[i].count; k++) {
            const char *key = s[i].rows[k];
            SetPage opens = set_page_of(key);
            const char *title = opens != SP_COUNT ? set_page_title(opens) : NULL;
            int to = opens != SP_COUNT ? (int)opens : -1;
            for (size_t r = 0; r < sizeof(ROWS) / sizeof(ROWS[0]) && !title; r++)
                if (!strcmp(ROWS[r].key, key))
                    title = ROWS[r].title, to = ROWS[r].opens;
            item(l, true, key, title, !strcmp(key, "album-genre") ? "album-detailed" : NULL, to);
        }
    }
    for (int i = 0; i < n; i++)
        for (int k = 0; k < s[i].count; k++)
            if (set_page_of(s[i].rows[k]) != SP_COUNT)
                mapped(l, f, set_page_of(s[i].rows[k]));
}
static bool opened(const List *l, int page) {
    for (int i = 0; i < l->n; i++)
        if (l->out[i].opens == page)
            return true;
    return false;
}
/* The pages that make their own rows: each row as its page names it (check_find_opens in settings_checks.inc). */
static void library_rows(List *l, const SetFacts *f) {
    on(l, FIND_LIBRARY);
    under(l, W("SCAN"), W("Scan"));
    own(l, true, "scan-look", W("Look for changes"), NULL);
    own(l, true, "scan-folders", W("Scan folders"), NULL);
    own(l, true, "scan-card", W("Scan the card"), NULL);
    own(l, true, "library-folders", W("Library folders"), NULL);
    under(l, W("AUDIOBOOKS AND PODCASTS"), W("Audiobooks and podcasts"));
    own(l, true, "scan-books", W("Scan audiobooks"), NULL);
    own(l, true, "scan-episodes", W("Look for new episodes"), NULL);
    under(l, W("TOOLS"), W("Tools"));
    item(l, true, "statistics", W("Statistics"), NULL, FIND_STATISTICS);
    item(l, true, "duplicates", W("Duplicates"), NULL, FIND_DUPLICATES);
    under(l, W("OPTIONS"), W("Options"));
    own(l, true, "scan-auto", W("When Oasis opens"), NULL);
    own(l, true, "scan-retagged", W("Notice retagged files"), NULL);
    own(l, true, "m3u", W("Keep M3U files in step"), NULL);
    own(l, true, "same-song", W("Same song check"), NULL);
    under(l, W("RESET"), W("Reset"));
    own(l, true, "clear-library", W("Clear library"), NULL);
    if (!f->alone)
        return;
    on(l, FIND_ORGANIZE);
    under(l, W("ARTISTS"), W("Artists"));
    own(l, true, "track-artist", W("Use track artist"), NULL);
    own(l, true, "split-artists", W("Split artists"), NULL);
    own(l, true, "artist-marks", W("Split at"), "split-artists");
    own(l, true, "no-split", W("Artists not to split"), "split-artists");
    own(l, true, "split-album-artists", W("Split album artists"), "split-artists");
    under(l, W("GENRES"), W("Genres"));
    own(l, true, "split-genres", W("Split genres"), NULL);
    own(l, true, "genre-marks", W("Split at"), "split-genres");
    under(l, W("ALBUMS"), W("Albums"));
    own(l, true, "join-albums", W("Join albums"), NULL);
    own(l, true, "articles", W("Ignore articles"), NULL);
    under(l, W("CHINESE NAMES"), W("Chinese names"));
    own(l, true, "pinyin", W("Sort by pinyin"), NULL);
}
static void appearance_rows(List *l, const SetFacts *f) {
    on(l, FIND_DISPLAY);
    under(l, W("APPEARANCE"), W("Appearance"));
    own(l, true, "theme", W("Theme"), NULL);
    own(l, true, "theme-auto", W("Automatic"), NULL);
    own(l, true, "album-colour", W("Album color"), NULL);
    own(l, true, "album-colour-pages", W("Album color behind pages"), NULL);
    own(l, true, "status-volume", W("Volume in the status bar"), NULL);
    own(l, true, "status-time", W("Time in the status bar"), NULL);
    under(l, W("SCREEN"), W("Screen"));
    own(l, true, "brightness", W("Brightness"), NULL);
    item(l, true, "screen-off-after", W("Screen off after"), NULL, FIND_SCREEN_OFF);
    item(l, f->alone, "saver", W("Screensaver"), NULL, FIND_SAVER);
    item(l, f->alone && f->boot_logo, "logo", W("Boot logo"), NULL, FIND_LOGO);
    own(l, true, "bars-hide", W("Hide bars while scrolling"), NULL);
    own(l, true, "flip", W("Vertical flip (180°)"), NULL);
    under(l, W("ACCESSIBILITY"), W("Accessibility"));
    own(l, true, "larger-text", W("Larger text"), NULL);
    own(l, true, "long-names", W("Long names"), NULL);
    own(l, true, "larger-controls", W("Larger controls"), NULL);
    own(l, true, "reduced-motion", W("Reduced motion"), NULL);
    on(l, FIND_SCREEN_OFF);
    under(l, W("SCREEN OFF AFTER"), W("Screen off after"));
    own(l, true, "screen-off", W("Turn the screen off"), NULL);
    on(l, FIND_HOME);
    under(l, W("HOME STYLE"), W("Home style"));
    own(l, true, "home-style", W("Home style"), NULL);
    under(l, W("MENU WHILE PLAYING"), W("Menu while playing"));
    own(l, true, "wall-menu", W("Menu while playing"), "home-style"); /* with the cover wall */
    own(l, true, "wall-every", W("Covers change"), "home-style");
    under(l, W("ON HOME"), W("On Home")); /* and without it */
    own(l, true, "home-player", W("Player card on Home"), "home-style");
    own(l, f->darwin, "home-darwin", W("Darwin card on Home"), "home-style");
    own(l, true, "home-pins", W("Pins"), "home-style");
    under(l, W("YOUR PINS"), W("Your pins"));
    own(l, true, "pins", W("Your pins"), NULL);
    under(l, W("SECTIONS"), W("Sections"));
    own(l, true, "home-sections", W("Sections"), NULL);
}
static void control_rows(List *l, const SetFacts *f) {
    on(l, FIND_CONTROLS);
    under(l, W("BUTTONS"), W("Buttons"));
    own(l, f->fn_slider, "fn-slider", W("Fn slider"), NULL);
    own(l, f->fn_slider, "fn-held", W("Fn slider, held"), NULL);
    own(l, f->prev_button, "button-previous", W("Previous"), NULL);
    own(l, true, "button-play", W("Play"), NULL);
    own(l, true, "button-next", W("Next"), NULL);
    own(l, f->volume_buttons, "button-up", W("Volume up"), NULL);
    own(l, f->volume_buttons, "button-down", W("Volume down"), NULL);
    item(l, true, "double-click", W("Double click"), NULL, FIND_DOUBLE);
    own(l, true, "volume-touch", W("Touch the volume bar"), NULL);
    own(l, f->headphone_remote, "headphone-remote", W("Headphone remote"), NULL);
    own(l, true, "dark-lock", W("Lock buttons when dark"), NULL);
    own(l, f->skip_keys, "keys-select", W("Skip keys move the selection"), NULL);
    under(l, W("LOCKED WITH THE SCREEN OFF"), W("Locked with the screen off"));
    own(l, !f->volume_buttons, "lock-wheel", W("Volume wheel"), "dark-lock");
    own(l, true, "lock-play", W("Play and pause"), "dark-lock");
    own(l, f->prev_button, "lock-previous", W("Previous"), "dark-lock");
    own(l, true, "lock-next", W("Next"), "dark-lock");
    own(l, f->fn_slider, "lock-fn", W("Fn slider"), "dark-lock");
    own(l, f->headphone_remote, "lock-remote", W("Headphone remote"), "dark-lock");
    own(l, f->volume_buttons, "lock-volume", W("Volume buttons"), "dark-lock");
    on(l, FIND_QUICK);
    own(l, !f->pocket, "quick-foot", W("Home and Close at the bottom"), NULL);
}
static void sound_rows(List *l, const SetFacts *f) {
    if (f->darwin) {
        on(l, FIND_DARWIN);
        under(l, W("FILTER"), W("Filter"));
        own(l, true, "filter", W("Filter"), NULL);
        own(l, true, "nos", "NOS", NULL);
        under(l, W("GAIN"), W("Gain"));
        own(l, true, "gain", W("Gain"), NULL);
        under(l, W("DSD GAIN COMPENSATION"), W("DSD gain compensation"));
        own(l, true, "dsd-gain", W("DSD gain compensation"), NULL);
        under(l, W("HARMONIC CONTROLLER"), W("Harmonic controller"));
        own(l, true, "harmonic", W("Harmonic controller"), NULL);
    }
    if (f->dac) {
        on(l, FIND_DAC);
        under(l, W("FILTER"), W("Filter"));
        own(l, true, "filter", W("Filter"), NULL);
        own(l, f->nos, "nos", "NOS", NULL);
        own(l, f->dre, "dre", "DRE", NULL);
        under(l, W("GAIN"), W("Gain"));
        own(l, true, "gain", W("Gain"), NULL);
        under(l, W("DSD GAIN COMPENSATION"), W("DSD gain compensation"));
        own(l, f->dsd_gain, "dsd-gain", W("DSD gain compensation"), NULL);
    }
    on(l, FIND_EQ);
    own(l, true, "eq-on", W("Equalizer"), NULL);
    own(l, true, "eq-presets", W("Presets"), NULL);
    own(l, true, "eq-reset", W("Reset to flat"), NULL);
    on(l, FIND_PEQ);
    own(l, true, "peq-on", W("Parametric EQ"), NULL);
    own(l, true, "peq-presets", W("Presets"), NULL);
    own(l, true, "peq-gain", W("Pre-gain"), NULL);
    own(l, true, "peq-reset", W("Reset every band"), NULL);
    on(l, FIND_MSEB);
    own(l, f->mseb, "mseb-on", W("MSEB"), NULL);
    own(l, f->mseb, "mseb-presets", W("Presets"), NULL);
    own(l, f->mseb, "mseb-range", W("Range"), NULL);
    own(l, f->mseb, "mseb-reset", W("Reset to flat"), NULL);
    on(l, FIND_LIMIT);
    under(l, W("VOLUME LIMIT"), W("Volume limit"));
    own(l, true, "limit-on", W("Volume limit"), NULL);
    on(l, FIND_BALANCE);
    under(l, W("CHANNEL BALANCE"), W("Channel balance"));
    own(l, true, "balance-on", W("Channel balance"), NULL);
    own(l, true, "balance-level", W("Left and right"), NULL);
    own(l, true, "balance-center", W("Back to the center"), NULL);
    on(l, FIND_REPLAY_GAIN);
    under(l, W("REPLAY GAIN"), W("Replay gain"));
    own(l, true, "rg-mode", W("Replay gain"), NULL);
    own(l, true, "rg-preamp", W("Pre-amp"), NULL);
    under(l, W("TRACKS WITHOUT REPLAY GAIN"), W("Tracks without replay gain"));
    own(l, true, "rg-measure", W("Measure while charging"), NULL);
    own(l, true, "rg-save", W("Save measured values"), NULL);
    under(l, W("RESCAN"), W("Rescan"));
    own(l, true, "rg-redo", W("Redo what's missing"), NULL);
    own(l, true, "rg-all", W("Measure everything"), NULL);
}
static void connection_rows(List *l, const SetFacts *f) {
    on(l, FIND_WIFI);
    under(l, W("WI-FI"), W("Wi-Fi"));
    own(l, f->wifi, "wifi-on", W("Wi-Fi"), NULL);
    on(l, FIND_BLUETOOTH);
    under(l, W("BLUETOOTH"), W("Bluetooth"));
    own(l, f->bluetooth, "bt-on", W("Bluetooth"), NULL);
    under(l, "", "");
    own(l, f->bluetooth && f->bt_receive, "bt-volume", W("Shared volume"), "bt-on");
    own(l, f->bluetooth && f->bt_receive, "bt-receive", W("Receive from a phone"), "bt-on");
    on(l, FIND_WIFI_SYNC);
    own(l, f->wifi_sync, "sync-on", W("Wi-Fi sync"), NULL);
    own(l, f->wifi_sync, "sync-now", W("Sync now"), "sync-on");
    own(l, f->wifi_sync, "sync-details", W("Sync details"), NULL);
    on(l, FIND_PICKS);
    under(l, W("LIBRARIES"), W("Libraries"));
    own(l, f->picks, "picks-address", W("Enter an address"), NULL);
    on(l, FIND_TRANSFER);
    under(l, W("WI-FI TRANSFER"), W("Wi-Fi transfer"));
    own(l, f->transfer, "transfer-on", W("Wi-Fi transfer"), NULL);
    on(l, FIND_AIRPLAY);
    under(l, W("AIRPLAY"), W("AirPlay"));
    own(l, f->airplay, "airplay-on", W("AirPlay"), NULL);
    on(l, FIND_DLNA);
    under(l, W("DLNA"), W("DLNA"));
    own(l, f->dlna, "dlna-on", W("DLNA"), NULL);
    on(l, FIND_USB_DAC);
    under(l, "", W("USB DAC")); /* under the page's button, and no heading: GAIN, above that, is not its */
    own(l, f->dac_mode && f->dac_charge, "dac-charge", W("Charge in DAC mode"), NULL); /* D513 */
}
static void system_rows(List *l, const SetFacts *f) {
    on(l, FIND_POWER);
    under(l, W("BATTERY"), W("Battery"));
    own(l, f->charge_controls, "charge-limit", W("Stop at about 80%"), NULL);
    own(l, f->charge_controls && f->charge_slow, "charge-slow", W("Charge at 500 mA"), NULL);
    own(l, true, "battery-view", W("Battery display"), NULL);
    under(l, W("POWER SAVING"), W("Power saving"));
    own(l, true, "standby", W("Standby"), NULL);
    own(l, f->alone, "auto-off", W("Auto power-off"), NULL);
    under(l, W("STATUS LIGHT"), W("Status light"));
    own(l, f->led, "led", W("Status light"), NULL);
    if (f->clock) {
        const char *off = f->network_time ? "clock-auto" : NULL; /* these are there while that is off */
        on(l, FIND_CLOCK);
        under(l, W("SET AUTOMATICALLY"), W("Set automatically"));
        own(l, f->network_time, "clock-auto", W("Set automatically"), NULL);
        under(l, "", "");
        own(l, true, "clock-24h", W("24-hour clock"), NULL);
        under(l, W("TIME ZONE"), W("Time zone"));
        own(l, true, "clock-zone", W("Time zone"), off);
        own(l, !f->clock_place, "clock-place", W("Choose a place"), off);
        own(l, !f->clock_place, "clock-dst", W("Daylight saving"), off);
        own(l, true, "clock-set", W("Set date and time"), off);
    }
    if (f->alone && f->backups) {
        on(l, FIND_BACKUP);
        own(l, true, "backup-now", W("Back up now"), NULL);
        own(l, true, "backup-library", W("Include the library"), NULL);
        own(l, true, "backup-daily", W("Back up every day"), NULL);
        under(l, W("RESET"), W("Reset"));
        own(l, true, "reset", W("Reset all settings"), NULL);
    }
    on(l, FIND_ABOUT);
    own(l, f->alone, "about-version", W("Version"), NULL);
    own(l, true, "about-library", W("Library"), NULL);
    item(l, true, "about-licenses", W("Licenses"), NULL, FIND_LICENSES);
    under(l, W("TROUBLESHOOTING"), W("Troubleshooting"));
    own(l, f->alone, "about-log", W("Log to the card"), NULL);
}
/* What is said of it: the words with its key, on its own page where two pages have one, or the section's of its name.
 * Several sections may have that name (ALBUMS is on three pages, SPLIT AT on two). Where one of them is on a page
 * named as its key, "albums/" for "p-albums" and "genremarks/" for "genre-marks", only that one's words are its own,
 * and it has none where that one says nothing. */
static const SetWord *said_of(const Findable *it, const SetWord *said, int n) {
    const char *page = it->page == FIND_DARWIN ? "darwin/" : it->page == FIND_DAC ? "dac/" : it->page == FIND_BACKUP ? "backup/" : NULL;
    const SetWord *found = NULL, *whole = NULL, *own = NULL;
    char named[40];
    size_t len = 0;
    for (const char *k = it->key + (strncmp(it->key, "p-", 2) ? 0 : 2); *k && len < sizeof(named) - 2; k++)
        if (*k != '-')
            named[len++] = *k;
    named[len++] = '/';
    bool has_own = false;
    for (int i = 0; i < n; i++) {
        bool same = !strcmp(said[i].title, it->title), its = same && !strncmp(said[i].section, named, len);
        has_own = has_own || its;
        if (!said[i].key[0]) {
            whole = !whole && same ? &said[i] : whole;
            own = !own && its ? &said[i] : own;
        } else if (!strcmp(said[i].key, it->key) && (!found || (page && !strncmp(said[i].section, page, strlen(page)))))
            found = &said[i];
    }
    return found ? found : has_own ? own : whole;
}
int find_all(const SetFacts *f, Findable *out, int max) {
    static SetWord said[SET_WORDS];
    List l = {.out = out, .max = max};
    mapped(&l, f, SP_FIRST);
    library_rows(&l, f);
    appearance_rows(&l, f);
    control_rows(&l, f);
    sound_rows(&l, f);
    connection_rows(&l, f);
    system_rows(&l, f);
    int n = 0, words = set_words(f, said, SET_WORDS);
    for (int i = 0; i < l.n; i++) { /* only of pages there is a way to */
        if (out[i].page != SP_FIRST && !opened(&l, out[i].page))
            continue;
        out[n] = out[i];
        out[n].word = said_of(&out[n], said, words);
        for (int a = set_also(out[n].key, f, out[n].also, SET_ALSO); a < SET_ALSO; a++)
            out[n].also[a] = NULL;
        n++;
    }
    return n;
}
int set_also(const char *key, const SetFacts *f, const char **out, int max) {
    static const struct {
        const char *key, *words;
    } ALSO[] = {
        {"p-equalizers", W("eq bass treble")},
        {"p-sleeves", W("cover flow")},
        {"p-receiver", W("dlna airplay")},
        {"p-sync", W("computer mac pc windows wireless")},
        {"p-backup", W("export import save")},
        {"p-card", W("microsd sd erase")},
        {"p-update", W("new version upgrade install")},
        {"p-library", W("refresh update rescan")},
        {"p-controls", W("keys lock")},
        {"eq", W("graphic bass treble")},
        {"peq", W("parametric equalizer autoeq apo")},
        {"mseb", W("sound tuning warm")},
        {"darwin", W("fpga filter gain nos harmonic")},
        {"dac", W("converter filter gain")},
        {"volume-limit", W("maximum loudest hearing")},
        {"volume-start", W("power on boot")},
        {"balance", W("left right")},
        {"lineout", W("amplifier amp dock")},
        {"digital-out", W("coaxial coax spdif amplifier")},
        {"pinyin", W("chinese mandarin hanzi alphabetical order")},
        {"rg", W("replaygain normalize loudness pre-amp")},
        {"crossfade", W("fade mix")},
        {"library-folders", W("card location directory")},
        {"theme", W("dark light night day mode")},
        {"album-colour", W("background tint")},
        {"brightness", W("backlight dim")},
        {"saver", W("clock pictures art")},
        {"larger-text", W("font type bigger")},
        {"larger-controls", W("big buttons")},
        {"reduced-motion", W("animations effects")},
        {"bar", W("mini player")},
        {"music-view", W("tiles list")},
        {"wifisync", W("computer mac pc windows wireless")},
        {"transfer", W("browser upload copy")},
        {"picks", W("choose computer library")},
        {"usb-transfer", W("drive card reader copy mass storage")},
        {"same-song", W("duplicate twice already there single other album")},
        {"usb-dac", W("sound card external dongle")},
        {"dac-charge", W("battery phone drain power")},
        {"power", W("charge battery standby auto off led light")},
        {"check-card", W("repair fsck errors")},
        {"format-card", W("erase exfat fat32")},
        {"reset", W("defaults factory")},
        {"about-log", W("bug report")},
    };
    /* Those of what only some players have. DRE and NOS are names, the same in every language. */
    const struct {
        const char *key, *words;
        bool there;
    } SOME[] = {
        {"p-controls", W("fn slider"), f->fn_slider},
        {"p-controls", W("wheel"), !f->volume_buttons},
        {"p-controls", W("remote"), f->headphone_remote},
        {"dac", "dre", f->dre},
        {"dac", "nos", f->nos},
    };
    int n = 0;
    for (size_t i = 0; i < sizeof(ALSO) / sizeof(ALSO[0]) && n < max; i++)
        if (!strcmp(ALSO[i].key, key))
            out[n++] = ALSO[i].words;
    for (size_t i = 0; i < sizeof(SOME) / sizeof(SOME[0]) && n < max; i++)
        if (SOME[i].there && !strcmp(SOME[i].key, key))
            out[n++] = SOME[i].words;
    return n;
}

int set_sounds(const char *name, const char **out, int max) {
    static const struct {
        const char *name, *sound;
    } SOUNDS[] = {
#include "settings_sounds.inc"
    };
    const int count = (int)(sizeof(SOUNDS) / sizeof(SOUNDS[0]));
    int low = 0, high = count, n = 0;
    while (low < high) { /* the first of that name */
        int mid = (low + high) / 2;
        if (strcmp(SOUNDS[mid].name, name) < 0)
            low = mid + 1;
        else
            high = mid;
    }
    for (; low < count && n < max && !strcmp(SOUNDS[low].name, name); low++)
        out[n++] = SOUNDS[low].sound;
    return n;
}
/* ---- The matching: Android's SettingsSearch.kt, rank for rank ---- */
/* A text's letters and digits run together, with no capitals or accents, and where a word may be begun from: its first
 * letter, or any in a script written without spaces. */
#define FOLDED 640
typedef struct {
    int n;
    uint16_t c[FOLDED];
    bool start[FOLDED];
} Folded;
static uint32_t next_char(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    int more = *p >= 0xF0 && *p < 0xF8 ? 3 : *p >= 0xE0 && *p < 0xF0 ? 2 : *p >= 0xC2 && *p < 0xE0 ? 1 : 0;
    uint32_t c = more == 3 ? *p & 7u : more == 2 ? *p & 15u : more ? *p & 31u : *p < 0x80 ? *p : ' ';
    for (int i = 1; i <= more; i++) {
        if ((p[i] & 0xC0) != 0x80) {
            *s += i;
            return ' ';
        }
        c = c << 6 | (p[i] & 63u);
    }
    *s += 1 + more;
    return c;
}
/* One letter as it is compared, 0 for what stands between words, and in second the other of ß or æ. */
static uint32_t folded(uint32_t c, uint32_t *second) {
    /* À to ÿ, then Ā to ſ */
    static const char LATIN[] = "aaaaaaaceeeeiiiidnooooo ouuuuytsaaaaaaaceeeeiiiidnooooo ouuuuyty"
                                "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkklllllll"
                                "lllnnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
    *second = 0;
    if (c >= 'A' && c <= 'Z')
        return c + 32;
    if (c < 0x80)
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : 0;
    if (c >= 0xC0 && c <= 0x17F) {
        *second = c == 0xDF ? 's' : c == 0xC6 || c == 0xE6 || c == 0x152 || c == 0x153 ? 'e' : 0;
        c = (uint32_t)LATIN[c - 0xC0];
        return c == ' ' ? 0 : c;
    }
    if (c >= 0x410 && c <= 0x42F)
        c += 32;
    if (c == 0x401 || c == 0x451) /* ё */
        return 0x435;
    if (c == 0x439) /* й, as и: the accents off, and the capital's the same */
        return 0x438;
    if ((c >= 0x30A1 && c <= 0x30F6) || c == 0x30FD || c == 0x30FE) /* katakana as the hiragana it sounds like (D514) */
        return c - 0x60;
    if ((c >= 0x400 && c <= 0x52F) || (c >= 0x3041 && c <= 0x30FE && c != 0x30FB) || c == 0x3005 || (c >= 0x3400 && c <= 0x9FFF) ||
        (c >= 0x370 && c <= 0x3FF))
        return c;
    return 0;
}
static bool unspaced(uint32_t c) { return c >= 0x3005; }
/* Kana as the romaji the sounds are written in (settings_sounds.inc), so that a name in kanji is found by its reading
 * typed on a Japanese keyboard (D514): Hepburn, n for ん whatever follows, a doubled letter after っ, and nothing for the
 * long mark. What is not kana is copied as it is. False when there was no kana. */
static bool kana_romaji(const char *typed, char *out, size_t size) {
    /* ぁ to ゖ, U+3041 to U+3096. A capital is a small one, which joins what is before it; T is っ. */
    static const char *const KANA[] = {"A",  "a",  "I",  "i",  "U",  "u",  "E",   "e",  "O",  "o",  "ka", "ga", "ki",  "gi",  "ku", "gu", "ke", "ge",
                                       "ko", "go", "sa", "za", "shi", "ji", "su", "zu", "se", "ze", "so", "zo", "ta",  "da",  "chi", "ji", "T",  "tsu",
                                       "zu", "te", "de", "to", "do", "na", "ni",  "nu", "ne", "no", "ha", "ba", "pa",  "hi",  "bi", "pi", "fu", "bu",
                                       "pu", "he", "be", "pe", "ho", "bo", "po",  "ma", "mi", "mu", "me", "mo", "YA",  "ya",  "YU", "yu", "YO", "yo",
                                       "ra", "ri", "ru", "re", "ro", "wa", "wa",  "i",  "e",  "wo", "n",  "vu", "ka",  "ke"};
    size_t n = 0;
    int syllable = -1; /* where the kana before this one began in out, if a kana it was */
    bool any = false, doubled = false;
    while (*typed && n + 8 < size) {
        const char *from = typed;
        uint32_t c = next_char(&typed);
        if (c >= 0x30A1 && c <= 0x30F6)
            c -= 0x60;
        if (c == 0x30FC) { /* the long mark */
            any = true;
            syllable = -1;
            continue;
        }
        if (c < 0x3041 || c > 0x3096) {
            memcpy(out + n, from, (size_t)(typed - from));
            n += (size_t)(typed - from);
            syllable = -1;
            doubled = false;
            continue;
        }
        const char *k = KANA[c - 0x3041];
        any = true;
        if (k[0] == 'T') {
            doubled = true;
            syllable = -1;
        } else if (k[0] >= 'A' && k[0] <= 'Z') { /* ゃ ゅ ょ and ぁ ぃ ぅ ぇ ぉ */
            bool y = k[1] != 0;
            char vowel = (char)((y ? k[1] : k[0]) + 32);
            if (syllable >= 0 && n > (size_t)syllable && strchr("aiueo", out[n - 1])) {
                char last = out[--n];
                size_t had = n - (size_t)syllable; /* the consonants left: sh, ch and j take the vowel alone */
                bool soft = had && (out[n - 1] == 'j' || (had >= 2 && out[n - 1] == 'h' && (out[n - 2] == 's' || out[n - 2] == 'c')));
                if (y && !soft)
                    out[n++] = 'y';
                else if (!y && !had && last == 'u') /* うぃ is wi */
                    out[n++] = 'w';
            } else if (y)
                out[n++] = 'y';
            out[n++] = vowel;
        } else {
            syllable = (int)n;
            if (doubled && !strchr("aiueo", k[0]))
                out[n++] = k[0];
            doubled = false;
            memcpy(out + n, k, strlen(k));
            n += strlen(k);
        }
    }
    out[n] = 0;
    return any;
}
static void respell(Folded *t, const char *from, const char *to) {
    int n = (int)strlen(from), m = (int)strlen(to);
    for (int i = 0; i + n <= t->n; i++) {
        int k = 0;
        while (k < n && t->c[i + k] == (uint16_t)from[k] && (!k || !t->start[i + k]))
            k++;
        if (k < n)
            continue;
        for (k = 0; k < m; k++)
            t->c[i + k] = (uint16_t)to[k];
        memmove(t->c + i + m, t->c + i + n, (size_t)(t->n - i - n) * sizeof(t->c[0]));
        memmove(t->start + i + m, t->start + i + n, (size_t)(t->n - i - n) * sizeof(t->start[0]));
        t->n -= n - m;
    }
}
static void fold(Folded *t, const char *s) {
    bool begins = true;
    t->n = 0;
    while (s && *s && t->n + 2 <= FOLDED) {
        uint32_t second, c = next_char(&s);
        if (c >= 0x300 && c <= 0x36F) /* an accent apart from its letter */
            continue;
        c = folded(c, &second);
        if (!c) {
            begins = true;
            continue;
        }
        t->start[t->n] = begins || unspaced(c);
        t->c[t->n++] = (uint16_t)c;
        if (second)
            t->start[t->n] = false, t->c[t->n++] = (uint16_t)second;
        begins = false;
    }
    respell(t, "colour", "color");
    respell(t, "favourit", "favorit");
    respell(t, "licence", "license");
    respell(t, "normalis", "normaliz");
}
/* Whether what is typed is how one of the words starts, or it and those after it do, run together: "wifi" is Wi-Fi. */
static bool starts_at(const Folded *t, int at, const uint16_t *typed, int n) {
    return at + n <= t->n && !memcmp(t->c + at, typed, (size_t)n * sizeof(*typed));
}
static bool has(const Folded *t, const uint16_t *typed, int n) {
    for (int i = 0; i + n <= t->n; i++)
        if (t->start[i] && starts_at(t, i, typed, n))
            return true;
    return false;
}
/* A text in the language chosen and in English: either may have the word. */
static bool said_has(const char *english, FindWords words, const uint16_t *typed, int n) {
    if (!english || !english[0])
        return false;
    Folded t;
    fold(&t, english);
    if (has(&t, typed, n))
        return true;
    const char *chosen = words(english);
    if (chosen == english || !strcmp(chosen, english))
        return false;
    fold(&t, chosen);
    return has(&t, typed, n);
}
/* A name, by its words or, in Chinese and Japanese, by how it sounds. */
static bool name_has(const char *english, FindWords words, const uint16_t *typed, int n) {
    if (said_has(english, words, typed, n))
        return true;
    const char *sound[2];
    Folded t;
    for (int i = english && english[0] ? set_sounds(words(english), sound, 2) : 0; i-- > 0;) {
        fold(&t, sound[i]);
        if (has(&t, typed, n))
            return true;
    }
    return false;
}
static const Findable *opener(const Findable *all, int n, int page) {
    for (int i = 0; i < n && page != SP_FIRST; i++)
        if (all[i].opens == page)
            return &all[i];
    return NULL;
}
#define TYPED_WORDS 12
typedef struct {
    const Findable *all;
    int n;
    FindWords words;
    const Folded *typed;
    int from[TYPED_WORDS], length[TYPED_WORDS], count;
} Search;
/* Words of a question that say nothing of the setting. */
static bool small_word(const uint16_t *c, int n) {
    static const char *const SMALL[] = {"a", "an", "and", "change", "do", "for", "how", "i", "in", "is", "my", "of", "on", "the", "to", "turn", "with"};
    for (size_t i = 0; i < sizeof(SMALL) / sizeof(SMALL[0]); i++) {
        int k = 0;
        while (k < n && SMALL[i][k] && c[k] == (uint16_t)SMALL[i][k])
            k++;
        if (k == n && !SMALL[i][k])
            return true;
    }
    return false;
}
/* How well it fits, 0 best; -1 when a word is nowhere in it, or they only say where it is. */
static int rank(const Search *s, const Findable *f) {
    bool in_title = true, all_named = true, any = false, by_section = true, by_path = true, by_about = true;
    Folded t;
    for (int l = 0; l < 2; l++) {
        fold(&t, l ? s->words(f->title) : f->title);
        if (starts_at(&t, 0, s->typed->c, s->typed->n))
            return 0;
    }
    const char *sound[2];
    for (int i = set_sounds(s->words(f->title), sound, 2); i-- > 0;) {
        fold(&t, sound[i]);
        if (starts_at(&t, 0, s->typed->c, s->typed->n))
            return 0;
    }
    for (int i = 0; i < s->count; i++) {
        const uint16_t *w = s->typed->c + s->from[i];
        int n = s->length[i];
        bool title = name_has(f->title, s->words, w, n);
        /* the first page's headings are what people call the pages under them; elsewhere a heading only says where */
        bool also = false;
        for (int a = 0; a < SET_ALSO && f->also[a] && !also; a++)
            also = said_has(f->also[a], s->words, w, n);
        bool named = title || also || (f->word && said_has(f->word->line, s->words, w, n)) ||
                     (f->page == SP_FIRST && name_has(f->section, s->words, w, n));
        bool section = named || said_has(f->section, s->words, w, n), path = section;
        const Findable *way = opener(s->all, s->n, f->page);
        for (int deep = 0; way && !path && deep < 4; deep++, way = opener(s->all, s->n, way->page))
            path = name_has(way->title, s->words, w, n);
        bool about = false;
        /* two letters start too many words of an explanation to say anything */
        for (int a = 0; a < SET_ABOUT_TEXTS - 1 && f->word && (n > 2 || unspaced(w[0])) && !named && !about; a++)
            about = said_has(f->word->text[a], s->words, w, n);
        in_title = in_title && title;
        all_named = all_named && named;
        any = any || named || about;
        by_section = by_section && section;
        by_path = by_path && path;
        by_about = by_about && (path || about);
    }
    return in_title ? 1 : all_named ? 2 : !any ? -1 : by_section ? 3 : by_path ? 4 : by_about ? 5 : -1;
}
int find_settings(const Findable *all, int n, const char *typed, FindWords words, int *out, int max) {
    Folded t;
    fold(&t, typed);
    if (!t.n)
        return 0;
    signed char ranks[FIND_MAX * 2];
    if (n > (int)sizeof(ranks))
        n = (int)sizeof(ranks);
    /* As typed, and with its kana as romaji: the sounds of the names in kanji are written so (D514). */
    char sounded[FOLDED];
    Folded r;
    bool kana = kana_romaji(typed, sounded, sizeof(sounded));
    if (kana)
        fold(&r, sounded);
    for (int way = 0; way < (kana && r.n ? 2 : 1); way++) {
        const Folded *as = way ? &r : &t;
        Search s = {.all = all, .n = n, .words = words, .typed = as};
        for (int small = 0; small < 2 && !s.count; small++) /* a name that is only such words is found by them */
            for (int i = 0, end; i < as->n; i = end) {
                for (end = i + 1; end < as->n && (!as->start[end] || (unspaced(as->c[end]) && unspaced(as->c[end - 1]))); end++)
                    ;
                if (s.count < TYPED_WORDS && (small || !small_word(as->c + i, end - i)))
                    s.from[s.count] = i, s.length[s.count++] = end - i;
            }
        for (int i = 0; i < n; i++) {
            int found = rank(&s, &all[i]);
            if (!way || (found >= 0 && (ranks[i] < 0 || found < ranks[i])))
                ranks[i] = (signed char)found;
        }
    }
    /* A page and a setting on it of the same name (Wi-Fi, its switch) are found once, by the page. */
    for (int i = 0; i < n; i++)
        for (int k = 0; k < n && ranks[i] >= 0; k++)
            if (ranks[k] >= 0 && all[k].opens >= 0 && all[k].opens == all[i].page && !strcmp(all[k].title, all[i].title))
                ranks[i] = -1;
    int count = 0;
    for (int r = 0; r <= 5; r++)
        for (int i = 0; i < n && count < max; i++)
            if (ranks[i] == r)
                out[count++] = i;
    return count;
}
void find_where(const Findable *all, int n, const Findable *f, FindWords words, char *out, size_t size) {
    if (f->page == SP_FIRST) {
        snprintf(out, size, "%s", words(f->section));
        return;
    }
    const Findable *way[4];
    int deep = 0, twice = 0;
    for (const Findable *w = opener(all, n, f->page); w && deep < 4; w = opener(all, n, w->page))
        way[deep++] = w;
    size_t at = 0;
    out[0] = 0;
    while (deep-- > 0 && at < size)
        at += (size_t)snprintf(out + at, size - at, "%s%s", at ? " › " : "", words(way[deep]->title));
    for (int i = 0; i < n; i++)
        twice += all[i].page == f->page && !strcmp(all[i].title, f->title);
    if (twice > 1 && f->section[0] && at < size)
        snprintf(out + at, size - at, " › %s", words(f->section));
}
