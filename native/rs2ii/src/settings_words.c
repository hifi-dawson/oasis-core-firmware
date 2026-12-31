#include "settings_words.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#define W(s) s /* English, said through T(): tools/words-extract.py */

typedef struct {
    const SetFacts *f;
    SetWord *out;
    int n, max;
    const char *section, *caps, *title;
    bool mapped, there;  /* on settings_map.c's pages, and shown now */
    SetSection rows;     /* which has these */
} Words;
/* The words after are this section's: "page/Title", its heading, and its name. */
static void in(Words *w, const char *section, const char *caps, const char *title) {
    SetSection s[12];
    char key[40];
    w->section = section, w->caps = caps, w->title = title;
    snprintf(key, sizeof(key), "p-%.*s", (int)strcspn(section, "/"), section);
    SetPage page = set_page_of(key);
    w->mapped = page != SP_COUNT;
    w->there = !w->mapped;
    int count = w->mapped ? set_sections(page, w->f, s, 12) : 0;
    for (int i = 0; i < count; i++)
        if (!strcmp(s[i].title, title))
            w->rows = s[i], w->there = true;
}
static void say(Words *w, const char *key, const char *name, const char *line, const char *a, const char *b, const char *c) {
    bool there = w->there;
    if (there && w->mapped && key[0]) {
        there = false;
        for (int i = 0; i < w->rows.count; i++)
            there = there || !strcmp(w->rows.rows[i], key);
    }
    if (there && w->n < w->max)
        w->out[w->n++] = (SetWord){w->section, w->caps, w->title, key, name, line, {a, b, c}};
}
/* The section itself: what isn't one row's. */
static void whole(Words *w, const char *a, const char *b, const char *c) { say(w, "", w->title, NULL, a, b, c); }

static void sound(Words *w) {
    const SetFacts *f = w->f;
    in(w, "volume/Volume", W("VOLUME"), W("Volume"));
    if (!f->no_lineout)
        say(w, "lineout", W("Line out"), W("Fixed full level, for an amplifier"), W("Puts the jack at a fixed full level, for an amplifier."), NULL, NULL);
    if (f->digital_out)
        say(w, "digital-out", W("Digital output"), W("3.5 mm jack as coaxial S/PDIF"),
            W("Sends the sound out of the 3.5 mm jack as coaxial S/PDIF, for an amplifier or DAC with a coaxial input."),
            W("Headphones are silent in both jacks while it is on, and the volume doesn't change it."),
            W("DSD needs a DAC that takes DoP, or DSD output set to PCM."));
    in(w, "balance/Channel balance", W("CHANNEL BALANCE"), W("Channel balance"));
    whole(w, W("Leaning one way turns the other side down, so nothing clips."), NULL, NULL);
    in(w, "limit/Volume limit", W("VOLUME LIMIT"), W("Volume limit"));
    whole(w, f->volume_buttons ? W("The volume can't be raised past these, from the buttons or the screen.")
                               : W("The volume can't be raised past these, from the wheel or the screen."), NULL, NULL);
    in(w, "replaygain/Replay gain", W("REPLAY GAIN"), W("Replay gain"));
    whole(w, W("Track evens out every track. Album keeps an album's loud and quiet parts as they were made. Track when shuffled is Track "
               "while shuffle is on and Album while it is off."), NULL, NULL);
    say(w, "rg-preamp", W("Pre-amp"), NULL, /* a slider's card, with no line under its name */
        W("Added to every track's replay gain, before its peak keeps it from clipping. Tracks without replay gain are left as they are."), NULL, NULL);
    in(w, "replaygain/Tracks without replay gain", W("TRACKS WITHOUT REPLAY GAIN"), W("Tracks without replay gain"));
    say(w, "rg-measure", W("Measure while charging"), W("By itself, at the lowest priority"), NULL, NULL, NULL);
    if (f->rg_files)
        say(w, "rg-save", W("Save measured values"), W("Writes tags into your music files"),
            W("FLAC and MP3 files get replay gain tags of their own, and other formats keep Oasis's figures."),
            W("The files on the card change, so a computer that copies its own back over them undoes it."), NULL);
    else
        say(w, "rg-save", W("Save measured values"), NULL,
            W("Kept beside the library and used as the tags would be. Your music files are not changed."), NULL, NULL);
    in(w, "replaygain/Rescan", W("RESCAN"), W("Rescan"));
    say(w, "rg-redo", W("Redo what's missing"), W("Measures what has no replay gain"), W("Every track is read again, and what has none is measured."), NULL, NULL);
    say(w, "rg-all", W("Measure everything"), W("In place of the tags' own"), W("Every track is measured, and Oasis's figures take the place of the tags'."), NULL, NULL);
    whole(w, W("A rescan starts at once, on battery too, and waits for a charge under 20%. It takes time: measuring everything takes about a "
               "day for 10,000 tracks."), NULL, NULL);
}
static void converter(Words *w) {
    const SetFacts *f = w->f;
    const char *filter = NULL;
    switch (f->converter) {
    case SET_CONV_NONE:
        break;
    case SET_CONV_CS43131:
        filter = W("The CS43131's own filter. It changes the highest frequencies and the delay a little; fast roll-off, low latency is the "
                   "factory setting.");
        break;
    case SET_CONV_CS43198: /* D236: the R3 Pro II's two, with the R1's filters */
        filter = W("The CS43198's own filter. It changes the highest frequencies and the delay a little; fast roll-off, low latency is the "
                   "factory setting.");
        break;
    case SET_CONV_ES9018K2M: /* D261: the F28's, its driver's two */
        filter = W("The ES9018K2M's own filter. Its driver offers fast and slow roll-off; fast roll-off is the factory setting.");
        break;
    case SET_CONV_ES9069Q:
        filter = W("The ES9069Q's own filter, as Shanling names it. Linear phase fast roll-off low ripple is the factory setting.");
        break;
    case SET_CONV_ES9219C:
        filter = W("The ES9219C's own filter. HiBy's slow roll-off and minimum phase are the same setting here; fast roll-off is the factory "
                   "setting.");
        break;
    }
    if (f->dac) {
        in(w, "dac/Filter", W("FILTER"), W("Filter"));
        if (filter)
            whole(w, filter, NULL, NULL);
        if (f->nos)
            say(w, "nos", W("NOS"), W("Non-oversampling: the filter steps aside"), NULL, NULL, NULL);
        if (f->dre)
            say(w, "dre", W("DRE"), W("Less hiss in quiet passages"), W("Dynamic range enhancement: less hiss in quiet passages."), NULL, NULL);
        in(w, "dac/Gain", W("GAIN"), W("Gain"));
        whole(w, W("High gain lifts the whole volume scale by 6 dB, for headphones that need more."), NULL, NULL);
    }
    if (f->darwin) {
        in(w, "darwin/Filter", W("FILTER"), W("Filter"));
        say(w, "nos", W("NOS"), W("Non-oversampling: the filter steps aside"), NULL, NULL, NULL);
        in(w, "darwin/Harmonic controller", W("HARMONIC CONTROLLER"), W("Harmonic controller"));
        whole(w, W("Adds even harmonics by easing the negative half of the wave, on the headphone and line outputs only. Subtle by design."),
              f->guest ? W("Sonix gets its own Darwin settings back when the session ends.") : NULL, NULL);
        in(w, "filters/Filter", W("FILTER"), W("Filter"));
        whole(w, W("The oversampling filter the Darwin FPGA runs. A file of the same name in the card's filter folder replaces the built-in "
                   "one."), NULL, NULL);
    }
}
static void playback(Words *w) {
    in(w, "playing/Between tracks", W("BETWEEN TRACKS"), W("Between tracks"));
    say(w, "gapless", W("Gapless playback"), W("No silence between tracks"),
        W("Runs one track straight into the next where both have the same format. Off, each track plays to its end and the next starts "
          "afresh, with a short silence between them."), NULL, NULL);
    say(w, "crossfade", W("Crossfade"), NULL, W("Fades each track in and out over its first and last seconds."), NULL, NULL);
    in(w, "playing/Albums", W("ALBUMS"), W("Albums"));
    say(w, "albums-in-order", W("Albums play in order"), W("Turns shuffle off as an album starts"),
        W("Turns shuffle off as an album starts, so its tracks play in order."), NULL, NULL);
    say(w, "shuffle-albums", W("Shuffle albums"), W("The next album is picked at random"),
        W("At the end of an album or folder, the next one is picked at random. It and Next album in order are never both on."), NULL, NULL);
    say(w, "next-album-in-order", W("Next album in order"), W("Goes on to the next album or folder"),
        W("At the end of an album, the next in the album order plays; in Files, the next folder. It and Shuffle albums are never both on."),
        NULL, NULL);
    in(w, "playing/Starting and skipping", W("STARTING AND SKIPPING"), W("Starting and skipping"));
    say(w, "resume", W("Resume where you left off"), NULL,
        W("The last track goes on from where it stopped. Off, it starts from its beginning."), NULL, NULL);
    say(w, "skip-paused", W("Stay paused when skipping"), W("Skipping doesn't start the music"),
        W("Next and previous don't start the music while it is paused."), NULL, NULL);
    in(w, "speech/Audiobooks", W("AUDIOBOOKS"), W("Audiobooks"));
    say(w, "book-back", W("Audiobooks"), NULL,
        W("Books go in an Audiobooks folder at the top of the card, each in a folder of its own."),
        W("In Now Playing the skips take the place of previous and next, the keys too; speed and the sleep timer sit either side."), NULL);
    say(w, "book-rewind", W("Rewind after a pause"), NULL, W("Goes back a little as a paused book plays again."), NULL, NULL);
    in(w, "speech/Podcasts", W("PODCASTS"), W("Podcasts"));
    say(w, "pod-back", W("Podcasts"), NULL,
        W("Shows go in a Podcasts folder at the top of the card, each in a folder of its own."),
        W("In Now Playing the skips take the place of previous and next, the keys too; speed and the sleep timer sit either side."), NULL);
    say(w, "pod-rewind", W("Rewind after a pause"), NULL, W("Goes back a little as a paused episode plays again."), NULL, NULL);
}
static void library(Words *w) {
    const SetFacts *f = w->f;
    in(w, "library/Scan", W("SCAN"), W("Scan"));
    say(w, "scan-look", W("Look for changes"), W("New, removed and retagged files"), NULL, NULL, NULL);
    say(w, "scan-folders", W("Scan folders"), W("Read chosen folders again"), NULL, NULL, NULL);
    say(w, "scan-card", W("Scan the card"), W("All your library folders, from scratch"), NULL, NULL, NULL);
    if (f->guest)
        whole(w, W("Oasis scans its own copy of the library. SonixOS keeps its own up to date itself."), NULL, NULL);
    in(w, "library/Tools", W("TOOLS"), W("Tools"));
    say(w, "statistics", W("Statistics"), W("Formats, sample rates and missing files"), NULL, NULL, NULL);
    say(w, "duplicates", W("Duplicates"), W("Tracks that are here more than once"), NULL, NULL, NULL);
    in(w, "library/Options", W("OPTIONS"), W("Options"));
    say(w, "scan-auto", W("When Oasis opens"), W("Look for changes, a few seconds in"), NULL, NULL, NULL);
    say(w, "scan-retagged", W("Notice retagged files"), W("Read again when edited"), NULL, NULL, NULL);
    say(w, "m3u", W("Keep M3U files in step"), W("Each playlist as a file, both ways"),
        W("Keeps each playlist as an .m3u file in the card's Playlist folder. One changed on a computer is read in at the next scan."), NULL, NULL);
    say(w, "same-song", W("Same song check"), W("When adding to a playlist"),
        W("Asks before a song goes in a playlist that has it from another album, by its title and artist. A live version or a remix is another song."),
        W("Album artist suits a library whose track artists also name guests. On compilations, the track's artist is compared."), NULL);
    in(w, "library/Reset", W("RESET"), W("Reset"));
    say(w, "clear-library", W("Clear library"), W("Empty it, then scan to fill it again"), NULL, NULL, NULL);
    if (!f->alone)
        return;
    in(w, "organize/Artists", W("ARTISTS"), W("Artists"));
    say(w, "track-artist", W("Use track artist"), W("In Now Playing, not the album's"),
        W("Names the track's own artist in Now Playing. Off, it names the album's, though a compilation's tracks keep their own."), NULL, NULL);
    say(w, "split-artists", W("Split artists"), W("“A feat. B” is listed under both"), W("Lists “A feat. B” under both in All artists."), NULL, NULL);
    say(w, "split-album-artists", W("Split album artists"), W("Files an album under each artist"),
        W("Files an album by “A & B” under each in Artists."), NULL, NULL);
    in(w, "organize/Genres", W("GENRES"), W("Genres"));
    say(w, "split-genres", W("Split genres"), W("“Rock; Blues” is listed under both"), W("Lists a track tagged “Rock; Blues” under both."), NULL, NULL);
    in(w, "organize/Albums", W("ALBUMS"), W("Albums"));
    say(w, "join-albums", W("Join albums"), W("By name and folder, whatever the artist"),
        W("Groups tracks by album name and folder, whatever their artists."), NULL, NULL);
    say(w, "articles", W("Ignore articles"), W("The Beatles is filed under B"), W("Files The Beatles under B, after the next card scan."), NULL, NULL);
    in(w, "organize/Chinese names", W("CHINESE NAMES"), W("Chinese names"));
    say(w, "pinyin", W("Sort by pinyin"), W("周杰伦 is filed under Z"), W("Puts Chinese names among the others by their pinyin, at once and in Files too."),
        W("On by itself while Oasis Core is in Chinese, until you switch it."),
        W("A character read in more than one way goes by its commonest reading."));
    whole(w, W("Your files aren't changed by anything on this page: the lists are made again from their tags when you leave it."), NULL, NULL);
    in(w, "artistmarks/Split at", W("SPLIT AT"), W("Split at"));
    whole(w, W("An artist tag is split wherever one of these appears. Words count only on their own, so “x” splits “A x B” but not “Max”. "
               "Names in Artists not to split stay whole."), NULL, NULL);
    in(w, "genremarks/Split at", W("SPLIT AT"), W("Split at"));
    whole(w, W("A genre tag is split wherever one of these appears."), NULL, NULL);
    in(w, "nosplit/Artists not to split", W("ARTISTS NOT TO SPLIT"), W("Artists not to split"));
    whole(w, W("These names stay whole wherever they appear, marks and all."), NULL, NULL);
}
static void appearance(Words *w) {
    const SetFacts *f = w->f;
    in(w, "display/Appearance", W("APPEARANCE"), W("Appearance"));
    say(w, "theme-auto", W("Automatic"), f->clock_24h ? W("Day from 7:00 to 19:00") : W("Day from 7 AM to 7 PM"),
        f->clock_24h ? W("By the player's clock: Day from 7:00 to 19:00, Oasis Core at night.")
                     : W("By the player's clock: Day from 7 AM to 7 PM, Oasis Core at night."), NULL, NULL);
    say(w, "album-colour", W("Album color"), W("Behind Now Playing"), W("Puts the color of the album playing behind Now Playing."), NULL, NULL);
    say(w, "album-colour-pages", W("Album color behind pages"), W("Music, albums, artists and playlists"),
        W("Puts it behind Music and its lists, albums, artists and playlists too."), NULL, NULL);
    say(w, "status-volume", W("Volume in the status bar"), W("On the left"), NULL, NULL, NULL);
    say(w, "status-time", W("Time in the status bar"), W("In the middle"), NULL, NULL, NULL);
    in(w, "display/Screen", W("SCREEN"), W("Screen"));
    say(w, "bars-hide", W("Hide bars while scrolling"), W("In lists of music"),
        W("Folds the page's heading and the player bar away as you scroll down a list of music, so more of it shows, and brings them back "
          "as you scroll up."),
        f->skip_keys ? W("Not while the keys light a row, nor with Reduced motion.") : W("Not with Reduced motion."), NULL);
    say(w, "flip", W("Vertical flip (180°)"), W("The picture and the touch turn over"), NULL, NULL, NULL);
    in(w, "display/Accessibility", W("ACCESSIBILITY"), W("Accessibility"));
    say(w, "larger-text", W("Larger text"), W("A step up for every size of type"), NULL, NULL, NULL);
    say(w, "long-names", W("Long names"), NULL,
        f->skip_keys ? W("Wrap gives a name two lines, and one still too long is cut in the middle so its end shows. Scroll keeps one line, and the "
                         "name playing, or lit by the keys, moves to show it whole.")
                     : W("Wrap gives a name two lines, and one still too long is cut in the middle so its end shows. Scroll keeps one line, and the "
                         "name playing moves to show it whole."), NULL, NULL);
    say(w, "larger-controls", W("Larger controls"), W("Bigger buttons on Now Playing"),
        W("Makes Now Playing's buttons and seek bar bigger, and the player bar taller; the cover makes room."), NULL, NULL);
    say(w, "reduced-motion", W("Reduced motion"), W("Pages change without sliding"),
        W("Changes pages, Now Playing and menus at once, keeps Home's covers still (no playing album across it) and lands Sleeves where it is "
          "thrown."), NULL, NULL);
    in(w, "screenoff/Screen off after", W("SCREEN OFF AFTER"), W("Screen off after"));
    say(w, "screen-off", W("Turn the screen off"), W("After a while left alone"), NULL, NULL, NULL);
    if (f->screen_off)
        whole(w, f->screen_off_minutes ? W("From 1 to 30 minutes. Playback and the buttons keep working while it is dark.")
                                       : W("From 10 to 90 seconds, in steps of 5 on the slider; type any value. Playback and the buttons keep "
                                           "working while it is dark."), NULL, NULL);
    else
        whole(w, f->fn_slider && f->fn_screen ? W("The screen stays on until you press power or slide Fn.")
                                             : W("The screen stays on until you press power."), NULL, NULL);
    if (f->alone) { /* both read the card's folders */
        in(w, "saver/Screensaver", W("SCREENSAVER"), W("Screensaver"));
        whole(w, W("Shown when the screen wakes, with the time and what is playing. Swipe up or tap to carry on."),
              W("Pictures come from a folder called Screensaver at the top of the card, JPEG or PNG, one at random each time."), NULL);
        in(w, "logo/Boot logo", W("BOOT LOGO"), W("Boot logo"));
        whole(w, W("Shown as the player starts, fitted to the screen."),
              f->boot_pictures ? W("It stays on the player, so the picture can leave the card.")
                               : W("Put JPEG or PNG pictures in a folder called Bootlogo at the top of the card, and they show here."), NULL);
    }
    in(w, "nowplaying/Now Playing", W("NOW PLAYING"), W("Now Playing"));
    say(w, "bar", W("Bottom player bar"), W("Not on Now Playing or Up next"),
        W("The track playing along the foot of every page but Now Playing and Up next. A tap or a swipe up opens Now Playing."),
        f->bottom_player || f->home_player ? NULL
                                           : W("With both players off, Now Playing and Up next can be added to the pull-down menu, in Settings › Quick "
                                               "controls."), NULL);
    say(w, "next-bar", W("Next track on Now Playing"), NULL,
        W("Names the next track on the Up next row at its foot; off, the row just says Up next."), NULL, NULL);
    say(w, "track-opens-np", W("Track opens Now Playing"), W("When you tap a track in a list"),
        W("Goes to Now Playing when you tap a track to play it; off, the page stays."), NULL, NULL);
    say(w, "immersive", W("Immersive Now Playing"), W("Only the art, the track and controls"),
        W("Shows only the art, the track and the controls; tap the art for the lyrics."), NULL, NULL);
    if (f->home_wall) { /* no pins on the wall, and no covers that change, in the other views */
        in(w, "home/Home style", W("HOME STYLE"), W("Home style"));
        whole(w, W("Your pins come first on the wall, after what is playing."), NULL, NULL);
        say(w, "wall-every", W("Covers change"), NULL, W("While nothing plays, one of the covers changes this often."), NULL, NULL);
    }
}
static void browsing(Words *w) {
    in(w, "browsing/Lists", W("LISTS"), W("Lists"));
    say(w, "track-lengths", W("Show track lengths"), W("In lists, albums and Up next"), NULL, NULL, NULL);
    say(w, "queue-numbers", W("Show numbers in Up next"), W("Each track's place in the queue"), NULL, NULL, NULL);
    in(w, "browsing/Files", W("FILES"), W("Files"));
    say(w, "files-own", W("Oasis's folders in Files"), W("Its library, sync record and backups"),
        W("Shows the folders Oasis keeps on the card: its library, sync record and backups."), NULL, NULL);
    say(w, "files-extras", W("Lyrics and pictures in Files"), W(".lrc files and pictures"),
        W("Shows .lrc files, and JPEG, PNG and GIF pictures."), NULL, NULL);
    in(w, "albums/Albums", W("ALBUMS"), W("Albums"));
    say(w, "albums", W("Albums"), NULL, W("As a list or as covers. The button on the Albums page switches it too."), NULL, NULL);
    say(w, "album-columns", W("Columns of covers"), NULL,
        W("How many stand side by side where albums or artists show as covers; Automatic is two."), NULL, NULL);
    say(w, "album-year", W("Show year"), W("In album lists"), W("Puts the year after the artist in album lists."), NULL, NULL);
    say(w, "album-detailed", W("Detailed album pages"), W("Year, genre, tracks and format"),
        W("An album page has the year, the genre, the tracks and the format under its title."), NULL, NULL);
    say(w, "discs", W("Multi-disc albums"), NULL, W("Pick a disc shows one disc of an album at a time."), NULL, NULL);
    in(w, "artists/Artists", W("ARTISTS"), W("Artists"));
    say(w, "artists-style", W("Show artists as"), NULL, W("As a list or as covers. The button on the Artists page switches it too."), NULL, NULL);
    say(w, "artist-head", W("Artist page header"), W("Cover, name, Play and Shuffle on top"), NULL, NULL, NULL);
    say(w, "artist-choice", W("Show this choice on artist pages"), W("List, Covers or Sleeves, on the page"), NULL, NULL, NULL);
    in(w, "sleeves/Sleeves", W("SLEEVES"), W("Sleeves"));
    say(w, "flow-immersive", W("Immersive Sleeves"), W("The covers alone, and larger"),
        W("The covers alone: no names, letters or years, so the covers are larger. A tap on the middle one still turns it round to its "
          "tracks."), NULL, NULL);
    say(w, "flow-slider", W("Sleeves slider"), NULL, W("Puts a slider along the bottom, to move through the albums quickly."), NULL, NULL);
    say(w, "flow-own-shape", W("Covers keep their shape"), W("Not cut square"),
        W("Shows a cover that isn't square as it is, standing on the floor, rather than cut square; other pages keep them square."), NULL, NULL);
    in(w, "playlistorder/Playlist order", W("PLAYLIST ORDER"), W("Playlist order"));
    if (w->f->demo)
        whole(w, W("The demo's playlists were made a day apart."), NULL, NULL);
    else
        whole(w, W("Oasis keeps when each playlist was made and changed. One made before takes the date of its backup in the Playlist folder, "
                   "or the day Oasis first saw it."), NULL, NULL);
}
static void controls(Words *w) {
    const SetFacts *f = w->f;
    in(w, "controls/Buttons", W("BUTTONS"), W("Buttons"));
    if (f->fn_slider)
        say(w, "fn-slider", W("Fn slider"), W("What each slide does"), NULL, NULL, NULL);
    say(w, "volume-touch", W("Touch the volume bar"),
        f->volume_buttons ? W("Drag it as well as pressing the buttons") : W("Drag it as well as turning the wheel"), NULL, NULL, NULL);
    if (f->headphone_remote)
        say(w, "headphone-remote", W("Headphone remote"), W("Play, skip and volume from the cable"), NULL, NULL, NULL);
    say(w, "dark-lock", W("Lock buttons when dark"), W("Power always works"), NULL, NULL, NULL);
    if (f->skip_keys)
        say(w, "keys-select", W("Skip keys move the selection"), W("Play opens what is selected"), NULL, NULL, NULL);
    if (f->fn_slider)
        say(w, "key-lock", W("Key lock"), NULL,
            f->guest ? W("Key lock on the Fn slider turns the other buttons off until the slider is moved again. Holding power still ends the session.")
                     : W("Key lock on the Fn slider turns the other buttons off until the slider is moved again. Holding power still opens the power "
                         "menu."), NULL, NULL);
    else
        say(w, "key-lock", W("Key lock"), NULL,
            f->guest ? W("Key lock on a button turns the others off until it is pressed again. Holding power still ends the session.")
                     : W("Key lock on a button turns the others off until it is pressed again. Holding power still opens the power menu."), NULL, NULL);
    in(w, "double/Double click", W("DOUBLE CLICK"), W("Double click"));
    whole(w, W("A second press soon after the first does something else. That button's own action then waits a moment, to see if one comes."),
          NULL, NULL);
    in(w, "quick/Quick controls", W("QUICK CONTROLS"), W("Quick controls"));
    if (!f->pocket) /* its own are always there */
        say(w, "quick-foot", W("Home and Close at the bottom"), W("Large buttons, away from the gain"), NULL, NULL, NULL);
    whole(w, W("Pull down from the top of the screen to open the menu. A tile for one of the equalizers opens its page, and is lit while it is "
               "on."), NULL, NULL);
}
static void connections(Words *w) {
    const SetFacts *f = w->f;
    if (f->wifi) {
        in(w, "wifi/Wi-Fi", W("WI-FI"), W("Wi-Fi"));
        whole(w, f->airplay ? W("Wi-Fi joins a network for AirPlay, Wi-Fi transfer and the clock. It goes off by itself while the screen is "
                                "dark and nothing is using it, to save the battery.")
                            : W("Wi-Fi joins a network for Wi-Fi transfer and the clock. It goes off by itself while the screen is dark and "
                                "nothing is using it, to save the battery."), NULL, NULL);
    }
    if (f->bluetooth) {
        in(w, "bt/Bluetooth", W("BLUETOOTH"), W("Bluetooth"));
        whole(w, W("Bluetooth sends the music to headphones and speakers. It goes off by itself while the screen is dark and nothing is "
                   "connected, to save the battery."), W("While this page is open, other devices can find this player."), NULL);
        if (f->bt_receive) {
            say(w, "bt-volume", W("Shared volume"), W("The headphones and player move one level"),
                W("The headphones' buttons and this player's move one level."), NULL, NULL);
            say(w, "bt-receive", W("Receive from a phone"), W("For a phone's or a computer's music"),
                W("This player as headphones for a phone or computer."), NULL, NULL);
        }
        in(w, "btdevice/Codec", W("CODEC"), W("Codec"));
        whole(w, W("For this connection. The next one starts from the best both ends have."), NULL, NULL);
        in(w, "btdevice/Press and hold", W("PRESS AND HOLD"), W("Press and hold"));
        whole(w, W("Holding a stem moves between the modes checked, two or more."), NULL, NULL);
        in(w, "btdevice/Receive from a phone", W("RECEIVE FROM A PHONE"), W("Receive from a phone"));
        whole(w, W("A phone or computer plays to this player: open Receive from a phone, then choose this player on it."), NULL, NULL);
        in(w, "btrx/Receive from a phone", W("RECEIVE FROM A PHONE"), W("Receive from a phone"));
        whole(w, W("The music plays out of this player's own DAC, and its buttons control the phone. Leaving this page ends it."),
              f->wifi_rests ? W("Wi-Fi is off while a phone plays here, as it can make the sound break up. It comes back when you leave this page.")
                            : NULL, NULL);
    }
    if (f->airplay) {
        in(w, "airplay/AirPlay", W("AIRPLAY"), W("AirPlay"));
        whole(w, W("A phone or a computer on the same network plays out of this player's own DAC. It stays on until switched off, and what plays "
                   "here stops when a phone starts."), NULL, NULL);
    }
    if (f->dlna) {
        in(w, "dlna/DLNA", W("DLNA"), W("DLNA"));
        whole(w, W("A controller app on a phone or computer on the same network plays its music here, out of this player's own DAC. The queue "
                   "stays on the controller: next and previous are its."), NULL, NULL);
    }
    if (f->transfer) {
        in(w, "transfer/Wi-Fi transfer", W("WI-FI TRANSFER"), W("Wi-Fi transfer"));
        whole(w, W("On a computer on the same network, open the address in a browser to add music and files to the card."),
              W("Music here stops while it is on, and leaving this page stops it."), NULL);
    }
    if (f->wifi_sync) {
        in(w, "wifisync/Computers", W("COMPUTERS"), W("Computers"));
        whole(w, W("Oasis Core on a Mac or a PC on the same network syncs this player's card as it does a card in a reader. Pair once, from the "
                   "player's page in its Devices."),
              W("Music here plays on: the computer waits while it plays. Wi-Fi rests with the screen dark, as ever, unless a sync is under way "
                "or the player is charging."), NULL);
        if (f->syncing) {
            in(w, "syncdetails/Syncing now", W("SYNCING NOW"), W("Syncing now"));
            whole(w, W("The computer sends the music and this player writes it, then takes in the computer's plays and favorites (Finishing). How "
                       "far is the music's bytes against the computer's plan."),
                  W("Music added shows in the library once the folders that changed are read, after the sync."), NULL);
        } else {
            in(w, "syncdetails/Last sync", W("LAST SYNC"), W("Last sync"));
            whole(w, f->sync_other ? W("This is what the computer wrote on the card as it synced. What it copied shows in Oasis Core on the computer.")
                                   : W("No sync is running. A Wi-Fi sync from Oasis Core on a Mac or a PC shows here as it runs. The last sync shows here "
                                       "however it was done: over Wi-Fi, by cable or in a card reader."), NULL, NULL);
        }
        in(w, "computer/Computer", W("COMPUTER"), W("Computer"));
        whole(w, W("Disconnected, it doesn't sync this player until Reconnect, here or on the computer. Forgotten, it pairs again with a new "
                   "code."), NULL, NULL);
    }
    if (f->last_sync && !f->wifi_sync) { /* the RS2 II and the F28 (D462) */
        in(w, "syncdetails/Last sync", W("LAST SYNC"), W("Last sync"));
        whole(w, f->sync_other ? W("This is what the computer wrote on the card as it synced. What it copied shows in Oasis Core on the computer.")
                               : W("The last sync from Oasis Core on a Mac or a PC shows here, by cable or in a card reader."), NULL, NULL);
    }
    if (f->picks) {
        in(w, "picks/Libraries", W("LIBRARIES"), W("Libraries"));
        whole(w, W("Browse a computer's library here, tick the music this card should have, and send it: Oasis Core there then syncs the card."),
              W("On the computer, turn on Share my library, and Let this player choose its music in the player's Sync page."),
              W("A computer paired for Wi-Fi sync needs no code here. Any other pairs once, with a code of its own."));
        in(w, "picksend/Send", W("SEND"), W("Send"));
        whole(w, f->picks_ready ? W("Sending asks the computer to sync this card. It waits for a click there if it doesn't fit.")
                                : W("Wi-Fi sync is off, or no computer is paired for it: what is sent is kept on the card, and the next sync takes "
                                    "it in."), NULL, NULL);
    }
    if (f->dac_mode) {
        in(w, "usbdac/USB DAC", W("USB DAC"), W("USB DAC"));
        whole(w, !f->guest && f->volume_buttons ? W("Music here stops while it is on, and the volume buttons set the volume.")
                                                : W("Music here stops while it is on, and the wheel sets the volume."),
              f->guest ? W("In a dev session the computer's ADB link is off until DAC mode stops.") : NULL, NULL);
        if (f->dac_charge) /* D513; its name alone on the row, what Off does behind the "i" (D516) */
            say(w, "dac-charge", W("Charge in DAC mode"), NULL,
                W("Off: takes almost nothing from the phone or computer, and plays on its own battery."), NULL, NULL);
    }
}
static void system_pages(Words *w) {
    const SetFacts *f = w->f;
    in(w, "power/Battery", W("BATTERY"), W("Battery"));
    if (f->charge_controls)
        say(w, "charge-limit", W("Stop at about 80%"), NULL,
            f->limit_only ? W("Charging stops there and starts again a little below.") : W("The charge ends at 4.20 V."), NULL, NULL);
    if (f->charge_controls && f->charge_slow)
        say(w, "charge-slow", W("Charge at 500 mA"), W("Slower and cooler"), NULL, NULL, NULL);
    if (f->guest)
        whole(w, W("These are Oasis's: outside a session, SonixOS's own Power settings apply again."), NULL, NULL);
    if (f->alone) {
        in(w, "power/Power saving", W("POWER SAVING"), W("Power saving"));
        say(w, "auto-off", W("Auto power-off"), NULL, W("Only when nothing is playing and the player has been left alone."), NULL, NULL);
    }
    if (f->led && (f->guest || !f->led_plain)) { /* the F28's is one plain LED: what it does on charge is its own */
        in(w, "power/Status light", W("STATUS LIGHT"), W("Status light"));
        whole(w, f->guest ? W("A charge going in still shows its red, as in SonixOS.") : W("The light still shows red while charging."), NULL, NULL);
    }
    if (f->network_time && f->clock_auto) {
        in(w, "clock/Set automatically", W("SET AUTOMATICALLY"), W("Set automatically"));
        whole(w, W("The player asks the network for the time when it joins Wi-Fi, and keeps the time itself in between, also when it's off."), NULL,
              NULL);
    } else {
        in(w, "clock/Time zone", W("TIME ZONE"), W("Time zone"));
        if (!f->clock_place) {
            say(w, "clock-place", W("Choose a place"), W("Daylight saving then changes by itself"), NULL, NULL, NULL);
            say(w, "clock-dst", W("Daylight saving"), W("An hour on top of the zone"), NULL, NULL, NULL);
        }
        whole(w, f->network_time ? W("You set the time yourself, and Wi-Fi leaves it alone. The player keeps it, also when it's off.")
                                 : W("There is no network on this player, so it keeps this time itself, and across a power off."),
              f->clock_place ? W("If a place changes its daylight saving, an update of Oasis Core brings the new dates.") : NULL, NULL);
    }
    if (f->alone && f->backups) {
        in(w, "backup/Backups", W("BACKUPS"), W("Backups"));
        say(w, "backup-library", W("Include the library"), W("Plays, favorites, playlists and more"),
            W("Its index, plays, favorites, playlists and replay gain."), NULL, NULL);
        say(w, "backup-daily", W("Back up every day"), W("Keeps the last 7"), W("The last 7 are kept, and one before each update."), NULL, NULL);
        whole(w, W("Backups are in the Oasis Backups folder on the card. Copy one to a computer or another card to keep it safe from this one."),
              NULL, NULL);
        in(w, "backup/Reset", W("RESET"), W("Reset"));
        say(w, "reset", W("Reset all settings"), W("Your library and playlists stay"), NULL, NULL, NULL);
    }
    if (f->alone) {
        in(w, "about/Troubleshooting", W("TROUBLESHOOTING"), W("Troubleshooting"));
        say(w, "about-log", W("Log to the card"), W("Copied every 30 seconds"), NULL, NULL, NULL);
        whole(w, W("Logs and screenshots go in the .oasis folder on the card."),
              f->fn_slider ? W("To take a screenshot, set the Fn slider to Screenshot in Settings › Buttons.") : NULL, NULL);
    } else {
        in(w, "about/Oasis Core", W("OASIS CORE"), W("Oasis Core"));
        whole(w, f->demo ? W("A native test of the interface on demo media. Audio and Darwin controls stay in your player.")
                         : W("Your card's music through Sonix's backend. Oasis keeps its own settings, favorites, queue and playlists; Sonix gets its "
                             "own back, Darwin included, when the session ends."), NULL, NULL);
    }
}
int set_words(const SetFacts *f, SetWord *out, int max) {
    Words w = {.f = f, .out = out, .max = max};
    sound(&w);
    converter(&w);
    playback(&w);
    library(&w);
    appearance(&w);
    browsing(&w);
    controls(&w);
    connections(&w);
    system_pages(&w);
    return w.n;
}
const char *set_why(const char *key, const SetFacts *f) {
    if (!strcmp(key, "dsd") && f->dsd_fixed)
        return W("Always PCM: this converter has no DoP");
    if (!strcmp(key, "lineout") && f->no_lineout)
        return W("No line out on this player");
    if (!strcmp(key, "bars-hide") && f->reduced_motion)
        return W("Off while Reduced motion is on");
    if (!strcmp(key, "bar") && !f->bottom_player && !f->home_player)
        return W("Quick controls can open Now Playing");
    if (!strcmp(key, "status-time") && f->clock_unset)
        return W("Shown once the date and time are set");
    return NULL;
}
const char *set_line(const char *key, const SetFacts *f) {
    const char *why = set_why(key, f);
    if (why || f->pocket)
        return why;
    SetWord all[SET_WORDS];
    int n = set_words(f, all, SET_WORDS);
    for (int i = 0; i < n && key[0]; i++)
        if (!strcmp(all[i].key, key))
            return all[i].line;
    return NULL;
}
int set_about(const char *section, const SetFacts *f, SetAbout *out, int max) {
    SetWord all[SET_WORDS];
    int n = set_words(f, all, SET_WORDS), count = 0;
    for (int i = 0; i < n && count < max; i++) {
        if (strcmp(all[i].section, section))
            continue;
        SetAbout a = {.key = all[i].key, .name = all[i].name};
        int at = 0;
        if (f->pocket && all[i].line)
            a.text[at++] = all[i].line;
        for (int t = 0; t < SET_ABOUT_TEXTS - 1 && all[i].text[t]; t++)
            a.text[at++] = all[i].text[t];
        if (at)
            out[count++] = a;
    }
    return count;
}
