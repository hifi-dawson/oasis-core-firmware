# Settings on the Firmware Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Oasis Core's Settings on all seven players in the approved layout: seven groups on the first page, no Music settings page, no paragraph under a section, an "i" on the headings that need explaining, and a search of its own.

**Architecture:** What is on each page, what each row says and what the search knows become plain C data with no LVGL in it (`settings_map.c`, `settings_words.c`, `settings_find.c`), worked out from one small `SetFacts`, so a host test can read them for every player. `settings_pages.inc`, included by `ui.c`, draws the pages from that data with today's `grow()` and `dropdown()` calls. Pages that make their own rows (Display, Battery and power, Scan and folders and the like) keep their code and only change their words.

**Tech Stack:** C11, LVGL, Zig (demo build), GCC in WSL (session builds, host tests), Python (`words-extract.py`, `words-gen.py`, `session.py`).

**Spec:** [`docs/superpowers/specs/2026-12-22-settings-redesign-design.md`](../specs/2026-12-22-settings-redesign-design.md), "Firmware" throughout, as changed on 2026-12-23 (D457). Read in the code at `42d55bd4`.

## Global Constraints

- "No setting is added, removed or renamed (pages are), and no default, saved value or behavior changes." The one exception is the Home row "Music settings" (Task 7).
- A line under a name: "up to 40 characters in English, no full stop". A name or a number put into it isn't counted.
- In the "i": "the setting's name in bold, then up to 40 words"; what doesn't fit "takes a second paragraph". "A fact true today isn't dropped to meet a length."
- On the page, never behind the "i": why a setting has no effect now, what is missing and its fix, what is under way or failed, what an empty page needs, what can't be undone (in the question).
- "The same setting has the same line and the same explanation in every product, apart from what differs there." Android's are in `the Launcher` `main` at `284c459`: `SettingsWords.kt`, `SettingsLayout.kt`, `SettingsSearch.kt`. Take the words from there, in American spelling.
- The "i"'s target is at least 40x40 px and doesn't overlap the row below. Its name is "About" and the section's name.
- No new look: today's colors, rows, icons, switches and sheets. Reduced motion, Larger text and Larger controls apply. Gesture and button alternatives stay, and Queue stays reachable with both players hidden.
- `ui.c`'s actions enum is full (`A_EXIT` is the last that fits an event's top byte): every new action is a value of `A_SERVICE_PAGE` from `SE_ACT` (2000) on, as Wi-Fi sync's and Pick music's are.
- Saved numbers don't move: the `NAV_` enum, `home=` and `PREFS_VERSION` 13 stay.
- These keep their words, as on Android, being tools or reached from elsewhere: the equalizers' pages, Customize Music, the pull-down menu, Statistics, Duplicates, Folders, the licenses, and the one-line hints for lists you arrange ("Drag to move.", "Tap to add.", "Tap to hide. Drag to move.").
- Host checks run in WSL: `native/rs2ii/tools/asan-check.sh` builds `/root/oasis-build/asan/oasis-asan`, run from `/root/oasis-build/asan/run`. Anything over two minutes runs in the background.
- The work is on this plan's branch, with `origin/main` brought in first.
- Nothing in Sonix changes: `main` stays on `shuffle-ends-shows` at `947b232` and the F28 on `7ed0bd0`. Nothing goes to the separate Sonix port.
- Every new binary passes its own offscreen checks before it is seen. **No push, pull request, merge, visible trial, flash or release without the user's word for that step.** No test takes the user's USB DAC.

## Review Focus

1. **A search in Chinese or Japanese:** those words have no spaces, and the on-screen keyboard has neither script. A part of a word must match there, and the pinyin or romaji must find the setting (Tasks 8 and 9).
2. **A long "i" on the V1 by its keys:** today the keys do nothing in a sheet. They must scroll it and close it, a held skip key mustn't seek the track, and the headphone remote must still be the track's (Task 2).
3. **Music settings on Home twice over:** a Home with it and no Settings, with both, with it alone, and an old backup put back later. Never two Settings, never a hole, never another row moved (Task 7).
4. **A guest or dev session, where half of System isn't there** (no Software update, backups or USB transfer): no page with one row, no empty group, and Reset still somewhere when there are no backups (Task 3).
5. **Covers being made, or a scan running, while Settings is open:** Music settings' row said so and was redrawn. Scan and folders' row must say it now, at 240 px too, and the redraw mustn't close an open drop-down or lose the place on the page (Task 5).

## Files

`S/` is `native/rs2ii/src/`, `T/` is `native/rs2ii/tools/`.

| File | Holds |
|---|---|
| Create `S/settings_map.h`, `S/settings_map.c` | `SetFacts`; each page's title, sections and row keys |
| Create `S/settings_words.h`, `S/settings_words.c` | The line under each row, why a row is off, and the "i" of each section |
| Create `S/settings_find.h`, `S/settings_find.c` | What can be found, other words for it, and the matching |
| Create `S/settings_pages.inc` | The facts of this player, a row for each key, the heading with its "i", the sheet's words, the search page |
| Create `S/settings_checks.inc` | The offscreen checks of all this |
| Create `T/settings-map-test.c`, `T/settings-before/<player>.txt` | The host test, and today's settings on each player |
| Modify `S/ui.c` | Page and sheet enums, `settings()`, the header buttons, `grow()`'s line on the V1, the selection; `music_settings()` and the pages it replaces go |
| Modify `S/*_pages.inc` (radios, services, sync, picks) | Their notes, behind the "i" |
| Modify `S/model.c` | Home's first rows, without Music settings |
| Modify `T/words-extract.py`, `lang/*.txt`, `S/words_tables.inc` | New words and their translations |
| Modify `build.py`, `Makefile.sonix`, `T/asan-check.sh`, `T/pc-timing/timing.sh`, `tools/make_public_copy.py` if it lists files | The three new `.c` files |

## Every setting, and where it goes

Task 1 makes this list from the program; this table is what it must agree with. Rows marked with a condition are there only on players that have them.

| Today | Setting | New place |
|---|---|---|
| Music settings, Sound | Darwin (RS2 II) or DAC (the others); DSD output (a fixed line on the F28) | Output and DAC, Output |
| | Equalizer, Parametric EQ, MSEB (not the M1 Plus) | Equalizers |
| Music settings, Volume | Volume limit, Volume at start (Oasis alone), Channel balance, Line out (off and saying why on the F28) | Volume and replay gain, Volume |
| | Replay gain › | Volume and replay gain, Replay gain |
| Music settings, Playback | Gapless playback, Crossfade | Music playback, Between tracks |
| | Albums play in order, Shuffle albums, Next album in order | Music playback, Albums |
| | Resume where you left off, Stay paused when skipping | Music playback, Starting and skipping |
| | Track opens Now Playing, Immersive Now Playing | Now Playing |
| Music settings, Library | Library scan › | Scan and folders, on the first page |
| | Organize › (alone) | Organize, on the first page |
| | Keep M3U files in step | Scan and folders, Options |
| Music settings, Browsing | Music page › (Tiles or List, Categories, Show category counts) | Music page, on the first page |
| | Albums › (Album order, Albums, Columns of covers, Show year, Detailed album pages, Show genre, Show track numbers, Multi-disc albums) | Albums and artists › Albums |
| | Artists page, Show artists as, Album counts for artists, Artist page header, Albums on artist pages, Show this choice on artist pages | Albums and artists › Artists |
| | Playlist order ›, Show track lengths, Show numbers in Up next | Albums and artists, Lists |
| | Oasis's folders in Files, Lyrics and pictures in Files | Albums and artists, Files |
| Music settings, Sleeves | Immersive Sleeves, Sleeves slider, Covers keep their shape | Albums and artists › Sleeves |
| Music settings, Audiobooks and podcasts | Audiobooks ›, Podcasts › (Skip back, Skip ahead, Rewind after a pause in each) | Audiobooks and podcasts, a section each |
| Now Playing | Bottom player bar, Next track on Now Playing | Now Playing, with the two above |
| Display, Home, Quick controls | All they have | The same pages |
| Controls | All it has, with Skip keys move the selection on the V1 | Buttons |
| Connections | Wi-Fi, Bluetooth (its page: Shared volume, Receive from a phone, codecs, AirPods) | The same, on the first page |
| | Wi-Fi sync ›, Pick music ›, Wi-Fi transfer › | Sync |
| | AirPlay ›, DLNA › | Play from other apps |
| | USB DAC › (not the M1 Plus), USB transfer (alone) | USB, or the one there is |
| System | Battery and power, Language, Keyboard, Date and time | The same, on the first page |
| | Backup and restore › (alone) | The same, on the first page |
| | Check card, Format card (alone) | Card |
| | Software update (alone) | The same, just above About |
| | Reset all settings (alone) | Backup and restore, last section; on the first page where there are no backups |
| About | Oasis Core, Version, Library, This player, Licenses, Log to the card | The same |

## Each player

| | RS2 II | R1, R3 Pro II | AP80 Pro Max | V1 | M1 Plus | F28 |
|---|---|---|---|---|---|---|
| Screen | 480x800 | 480x800, 480x720 | 360x640 | 240x320 | 320x480 | 320x480 |
| Output and DAC | Darwin, DSD output | DAC, DSD output | as the R1 | as the R1 | as the R1 | DAC, DSD output fixed |
| Equalizers | three | three | three | three | no MSEB | three |
| Connections | USB | Wi-Fi, Bluetooth, Sync, Play from other apps, USB | as the R1 | as the R1 | as the R1, "USB transfer" for USB | Bluetooth, USB |
| Display's Boot logo | yes | yes | no | no | no | no |
| Battery and power's charge switches | both | R1 both; R3 Pro II the limit alone | those it has now | those it has now | those it has now | none |
| Rows on the first page | 23 | 27 | 27 | 27 | 27 | 24 |

No player has a wheel that moves through menus: the RS2 II's, AP80 Pro Max's, M1 Plus's and F28's is the volume. The V1's skip keys are the only ones that select (D258), so "wheel and keys" in the spec is touch on six players, and touch and keys on the V1.

---

### Task 1: The list of settings as they are today

**Files:**
- Create: `S/settings_checks.inc`, `T/settings-before/{rs2ii,r1,r3proii,ap80promax,m1plus,f28,v1}.txt`
- Modify: `S/ui.c` (`oasis_offscreen_test`, the include)

**Interfaces:**
- Produces: `static void settings_dump(FILE *out)`: for the player chosen, every settings page there is, reached by opening every row from `SETTINGS` down (a route seen once isn't opened again; `A_BACK` is never followed). A line for each thing a tap answers, tab-separated: page title, heading, name, line under it, value, switch (`on`, `off`, `-`), action and value; and a `note` line for each paragraph. In English, `oasis_by_itself` true, demo radios, services, sync, clock, backups, card and update hooks set, so all rows are there.
- Produces: `OASIS_SETTINGS_DUMP=<folder>` runs it for the seven rows of `S/device.c` and nothing else.

- [ ] **Step 1: Write the check, failing**

```c
static void settings_dump_check(void) { /* every row of the table in the plan, on the player that has them all but the radios' */
    static const char *const MUST[] = {"Gapless playback", "Sleeves slider", "Lyrics and pictures in Files", "Rewind after a pause",
                                       "Stop at about 80%", "Lock buttons when dark", "Reset all settings", "Log to the card"};
    /* settings_dump() into a buffer as the R1; each of MUST is there, and "Skip back" twice */
}
```

- [ ] **Step 2: Run it**: `OASIS_DEVICE=R1 OASIS_SETTINGS_DUMP=/tmp/s ./oasis-asan --offscreen-test`. Expected: it doesn't build, `settings_dump` isn't there.
- [ ] **Step 3: Write `settings_dump`.** It reads the page as drawn: the labels of a clickable row in order, the row's action and value from its event's user data, the switch from its track's color, the heading above from its place. Sliders and theme cards are listed by the label beside them.
- [ ] **Step 4: Run it on this commit, before anything else changes,** and keep the seven files in `T/settings-before/`. Check each by eye against the two tables above; a setting in the program and not in the table is added to the table and told to the user.
- [ ] **Step 5: Commit** "The firmware's settings as they are, listed for each player".

### Task 2: The "i", its sheet, and the V1's keys in it

**Files:**
- Create: `S/settings_pages.inc`
- Modify: `S/ui.c` (`section`, `modal_ui`, `select_collect`, `select_first_shown`, `oasis_selecting`, `oasis_key`; `ABOUT_SHEET` at the end of the sheets' enum)
- Test: `S/settings_checks.inc`

**Interfaces:**
- Produces: `typedef struct { const char *key, *name; const char *text[4]; } SetAbout;` (`settings_words.h`; `text` ends at NULL).
- Produces: `static int about_heading(lv_obj_t *p, const char *caps, const char *title, int y, const SetAbout *a, int n)`: the heading, its "i" when `n > 0`, and the y its card starts at (`y + 28`; the first heading of a page starts 12 lower when it has an "i", 20 with Larger controls).
- The checks are a `settings` entry in `PARITY_CHECKS`. `A_SERVICE_PAGE` looks for `SE_ACT` before `PK_ACT`.
- Produces: `static void about_open(const char *title, const SetAbout *a, int n)`; `SE_ACT` 2000 and `SE_ABOUT` (`SE_ACT + 200` + the heading's place on the page) under `A_SERVICE_PAGE`.

- [ ] **Step 1: Write the failing checks**, at each size of `PARITY_ON`, with Larger text and Larger controls off and on:

```c
static void check_about_target(void);  /* 40x40 at least, 48 with Larger controls; ends at or above the card's top; its hidden label is "About Volume" */
static void check_about_fits(void);    /* the longest heading there is, in every language: heading and "i" inside the page, nothing cut */
static void check_about_sheet(void);   /* title "Volume", names in bold, in the page's order; too long: the words scroll, the title and the x stay */
static void check_about_keys(void);    /* V1: first Next lights the first row; Previous the "i"; Play opens it; Next and Previous move the words by
                                          three quarters of what shows, held within the ends; Play closes it, the "i" lit again;
                                          oasis_selecting() true while it is open; with oasis_key_remote true Next is the track's */
static void check_about_closes(void);  /* the x, a tap outside, a swipe down and Back, as other sheets; Reduced motion: no slide */
```

- [ ] **Step 2: Run** `OASIS_PARITY_ONLY=settings OASIS_TEST_ALL_WORDS=1 ./oasis-asan --offscreen-test`. Expected: FAIL, no `about_heading`.
- [ ] **Step 3: Implement.** The mark is `IC_INFO` in the heading's color at 20 px, 6 px after the heading's last letter. Its button spans from 12 px above the heading to the card's top (20 above with Larger controls), in the 16 px already between a card and the next heading. The sheet uses `sheet_head(20, title, "", false)` over a scrolling box, as `PLAYLIST_PICKER`'s list; its height is what the words need, up to the screen's less 40.
- [ ] **Step 4: The keys.** `select_first_shown()` passes over an "i" the first time, so the light begins on a setting. `oasis_key()` takes Previous, Next and Play for `ABOUT_SHEET` when `POCKET && oasis.keys_select && !oasis_key_remote`. `select_offered()` stays false in every other sheet.
- [ ] **Step 5: Run again.** Expected: PASS. Then without `OASIS_PARITY_ONLY`: the old checks pass unchanged.
- [ ] **Step 6: Commit** "An i beside a section's heading, its sheet, and the V1's keys in it".

### Task 3: The map

**Files:**
- Create: `S/settings_map.h`, `S/settings_map.c`, `T/settings-map-test.c`
- Modify: `T/asan-check.sh` (builds and runs the test, needing nothing of Sonix's)

**Interfaces:**
- Produces:

```c
typedef enum { SP_FIRST, SP_OUTPUT, SP_EQUALIZERS, SP_VOLUME, SP_PLAYING, SP_SPEECH, SP_NOW_PLAYING, SP_MUSIC_PAGE, SP_BROWSING,
               SP_ALBUMS, SP_ARTISTS, SP_SLEEVES, SP_SYNC, SP_RECEIVER, SP_USB, SP_CARD, SP_COUNT } SetPage;
typedef struct {
    bool darwin, dac, dsd_fixed, no_lineout, mseb, shuffle_albums, next_in_order; /* the player and its engine */
    bool wifi, bluetooth, airplay, dlna, transfer, wifi_sync, picks, dac_mode, pocket;
    bool alone, clock, backups, card_check, card_format;                          /* Oasis alone, and the hooks there are */
    bool detailed, bottom_player, next_bar, reduced_motion, guest;                /* settings others depend on */
} SetFacts;
typedef struct { const char *caps, *title; const char *rows[10]; int count; } SetSection;
int set_sections(SetPage page, const SetFacts *f, SetSection *out, int max); /* sections with something in them */
const char *set_page_title(SetPage page);
SetPage set_page_of(const char *key); /* "p-usb" → SP_USB; SP_COUNT: the row opens a page of its own, or a sheet */
```

- Row keys are Android's where the setting is the same (`gapless`, `albums-in-order`, `p-playing`, `p-musicpage`, `p-browsing`, `queue-numbers`, …); the firmware's own are `darwin`, `dac`, `dsd`, `mseb`, `volume-limit`, `volume-start`, `lineout`, `files-own`, `files-extras`, `wifi`, `bluetooth`, `wifisync`, `picks`, `transfer`, `airplay`, `dlna`, `usb-dac`, `usb-transfer`, `power`, `language`, `keyboard`, `clock`, `check-card`, `format-card`, `reset`, `about`, `quick`.

- [ ] **Step 1: Write the failing test** `settings-map-test.c`, whose facts for the seven players are the table "Each player" (alone; then as a guest):

```c
/* the first page, on the R1: */
expect(SP_FIRST, r1, "SOUND: p-output p-equalizers p-volume | PLAYBACK: p-playing p-speech | LIBRARY: p-library p-organize | "
    "APPEARANCE: p-display p-nowplaying p-home p-musicpage p-browsing | CONTROLS: p-controls quick | "
    "CONNECTIONS: wifi bluetooth p-sync p-receiver p-usb | SYSTEM: power language keyboard clock p-backup p-card p-update about");
/* RS2 II: CONNECTIONS: p-usb. F28: bluetooth p-usb. M1 Plus: wifi bluetooth p-sync p-receiver usb-transfer */
expect(SP_VOLUME, r1, "VOLUME: volume-limit volume-start balance lineout | REPLAY GAIN: rg");
expect(SP_PLAYING, r1, "BETWEEN TRACKS: gapless crossfade | ALBUMS: albums-in-order shuffle-albums next-album-in-order | STARTING AND SKIPPING: resume skip-paused");
expect(SP_NOW_PLAYING, r1, "NOW PLAYING: bar next-bar track-opens-np immersive");
expect(SP_BROWSING, r1, "PAGES: p-albums p-artists p-sleeves | LISTS: playlist-order track-lengths queue-numbers | FILES: files-own files-extras");
expect(SP_SYNC, r1, "SYNC: wifisync picks transfer");
```

- Also: `each_key_is_in_one_place` (over all pages and players), `no_page_holds_one_row` (a page of one thing is replaced by that thing's row; a guest gets "USB DAC", not "USB"), `reset_is_somewhere` (alone with no backups: a row of System above Software update; as a guest: nowhere, as today), `page_titles` ("Output and DAC", "Volume and replay gain", "Music playback", "Scan and folders", "Buttons", "Play from other apps", …).
- [ ] **Step 2: Run** `T/asan-check.sh`'s line for it. Expected: FAIL to build.
- [ ] **Step 3: Write `settings_map.c`.** Rule for `p-sync`, `p-receiver`, `p-usb`, `p-card`: count what the facts leave; none, no row; one, that thing's key; more, the page.
- [ ] **Step 4: Run.** Expected: `OASIS_SETTINGS_MAP_OK`.
- [ ] **Step 5: Commit** "Which settings are on which page, for each player".

### Task 4: The words

**Files:**
- Create: `S/settings_words.h`, `S/settings_words.c`
- Test: `T/settings-map-test.c`

**Interfaces:**
- Produces: `const char *set_why(const char *key, const SetFacts *f)`, `const char *set_line(const char *key, const SetFacts *f)` (why first, then the line, NULL for none), `int set_about(const char *section, const SetFacts *f, SetAbout *out, int max)` (`section` is `page/Title`, the own pages' too). Strings are marked `W("…")`, which is the string itself, for `words-extract.py`.

Lines the same as Android's, by key: `rg-preamp`, `gapless`, `albums-in-order`, `shuffle-albums`, `next-album-in-order`, `skip-paused`, `m3u`, `album-colour`, `album-colour-pages`, `bars-hide`, `bar`, `track-opens-np`, `immersive`, `track-lengths`, `queue-numbers`, `album-year`, `album-detailed`, `artist-head`, `artist-choice`, `flow-immersive`, `flow-own-shape`, `track-artist`, `split-artists`, `split-album-artists`, `split-genres`, `join-albums`, `articles`, `reset`. The firmware's own:

| Row | Line |
|---|---|
| DSD output, on the F28 | Always PCM: this converter has no DoP |
| Line out / on the F28 | Fixed full level, for an amplifier / No line out on this player |
| Bottom player bar, both players off | Quick controls can open Now Playing |
| Hide bars while scrolling, Reduced motion on | Off while Reduced motion is on |
| Oasis's folders in Files / Lyrics and pictures in Files | Its library, sync record and backups / .lrc files and pictures |
| Automatic (theme), by the clock's form | Day from 7 AM to 7 PM / Day from 7:00 to 19:00 |
| Larger controls | Bigger buttons on Now Playing |
| NOS / DRE | Non-oversampling: the filter steps aside / Less hiss in quiet passages |
| Shared volume | The headphones and player move one level |
| Receive from a phone | For a phone's or a computer's music |
| Receiving, on its page | Wi-Fi is off while a phone plays here |
| Back up every day / Include the library | Keeps the last 7 / Plays, favorites, playlists and more |
| Redo what's missing / Measure everything | Measures what has no replay gain / In place of the tags' own |
| Save measured values, in the files | Writes tags into your music files |
| Stop at about 80%, Resume where you left off | none: the name says it, the rest is in the "i" |

Every other line on the own pages is already within 40 and stays as it is. Values that say how a row stands (a preset, "Filter · High gain", "3 shown, in your order") stay, as values.

What the "i"s hold: Android's words where the setting is the same and does the same here (Sleeves' slider still shows with Immersive Sleeves on the firmware, so that sentence isn't taken; the wheel's isn't either). For the rest, today's note word for word where it is under 40 words a paragraph, split by setting where it is about two:

| Today's note, on | Goes behind the "i" of |
|---|---|
| Replay gain (three notes), Channel balance, Volume limit | Replay gain, Pre-amp, Tracks without replay gain, Rescan; Channel balance; Volume limit |
| Battery and power (auto power-off, the light's two) | Power saving; Status light |
| Backup and restore; Organize; Split at, Artists not to split | Backups; Albums; the page's one heading |
| Scan and folders (the guest's note; covers under way stays on the page) | Scan |
| Date and time (four, by network and place) | Time zone, or Set automatically |
| Now Playing (Quick controls when both are off) | Now Playing |
| Screen off after, Screensaver, Boot logo, Double click, Buttons (key lock's four) | the page's one heading; Buttons |
| Home ("Your pins come first"), Quick controls ("Pull down from the top") | Home style; Shown |
| Playlist order; About (session, logs and screenshots) | Order; Troubleshooting |
| USB DAC (three, by volume buttons and session) | USB DAC |
| DAC (the five converters' filters, gain), Darwin's filters | Filter; Gain |
| Wi-Fi, Bluetooth (its page, device, codec, receiver, AirPods), AirPlay, DLNA, Wi-Fi transfer | the page's first heading, or its own (Codec, Press and hold) |
| Wi-Fi sync (page, details, a computer), Pick music (libraries, sending) | Computers; Last sync; Libraries; Send |

Staying on the page, as rule 3 has it: "This needs a Wi-Fi network joined.", "None yet.", "This computer is no longer paired.", "The library could not be read.", "The menu is full. Hide one to add another.", "Always PCM…", "This player has no charge controls…", what a scan, a sync or a search is doing, and every question asked before something is done.

- [ ] **Step 1: Write the failing tests:** `a_line_is_short` (every key, every player: 40 characters at most counted as letters, no full stop), `a_paragraph_is_short` (40 words), `the_i_explains_only_what_is_there` (Show genre with Detailed album pages off), `a_page_of_one_heading_has_it_when_it_needs_an_i`, `pocket_has_its_line_in_the_i` (with `f.pocket`, every row with a rule 2 line has that line as the first sentence of its `SetAbout`, and `set_line()` gives only `set_why()`), `same_as_android` (the 28 lines above against a list copied from `284c459`).
- [ ] **Step 2: Run.** Expected: FAIL to build. **Step 3: Write the words. Step 4: Run.** Expected: PASS.
- [ ] **Step 5: Commit** "What Settings says: a line, why it's off, and the i".

### Task 5: The pages, drawn from the map

**Files:**
- Modify: `S/settings_pages.inc`, `S/ui.c`, `S/settings_checks.inc`; build lists in `build.py`, `Makefile.sonix`, `T/asan-check.sh`, `T/pc-timing/timing.sh`

**Interfaces:**
- Consumes: Tasks 2 to 4.
- Produces: page `SET_PAGE` (id: a `SetPage`) at the end of the pages' enum, opened by `SE_PAGE + page` (`SE_PAGE` is `SE_ACT`); `static void set_facts(SetFacts *f)`; `static void set_row(Group *g, const char *key, const SetFacts *f)`, today's `grow()` or `dropdown()` call for each key; `static void set_page(SetPage page)`.
- Removes: `music_settings`, `music_page_settings`, `albums_settings`, `books_settings`, `podcasts_settings`, `playback_settings`, and the pages `SET_MUSIC`, `SET_MUSIC_PAGE`, `SET_ALBUMS`, `SET_BOOKS`, `SET_PODCASTS`, `SET_PLAYBACK`.

- [ ] **Step 1: Write the failing check** `settings_nothing_lost`: `settings_dump()` for each player against `T/settings-before/`. Each setting of before (its action and value) is there exactly once after, with the same name, switch and value. The only names that may go are Music settings, and the rows Audiobooks, Podcasts and Library scan that became pages of other names. No `note` line but those kept in Task 4.
- [ ] **Step 2: Run it.** Expected: FAIL, "Gapless playback: Music settings, wanted Music playback".
- [ ] **Step 3: Draw the pages.** `SETTINGS` draws `SP_FIRST` with a heading for each group, no "i" and no line. At the right of a row, how it stands: Output and DAC the gain; Equalizers the one that is on, or Off; Volume and replay gain nothing; Display the theme; Home its view; Music page Tiles or List; Albums and artists nothing; Quick controls nothing; Sync and Play from other apps On or Off; USB what is going on, as USB transfer and USB DAC say it now; Card nothing; System as now. D247's rule moves it under the name where it has no room.
- [ ] **Step 4: Scan and folders' row** says a scan or covers under way (`scan_words`, `art_words`), at its right or under it; the two lists that name `SET_MUSIC` for that (`ui.c:7608`, `ui.c:18033`) name `SETTINGS` and `LIBRARY_PAGE`. Check: with `demo_art_making` on and a drop-down open further down Music playback, a second passes, and the drop-down and the scroll are as they were.
- [ ] **Step 5: Titles and names.** `LIBRARY_PAGE` is titled "Scan and folders" and `SET_CONTROLS` "Buttons". Library scan keeps its name on Home and in Music, and opens that page.
- [ ] **Step 6: On the V1** `grow()` leaves out a row's line when it is one of rule 2's, so its settings are 44 px and one line again.
- [ ] **Step 7: The old checks.** Those that open `SET_MUSIC` or tap "Music settings" (about 50 places: `ui.c`, `flow_page.inc:1455`, `parity_checks.inc`) go to the page that has the setting, by a helper `static void open_setting(const char *key)`. Their assertions stay as they are; a check that has to assert something else is listed in the commit's message.
- [ ] **Step 8: Run** the whole offscreen test, then `OASIS_SETTINGS_DUMP`. Expected: both pass. **Step 9: Commit** "Settings in seven groups; Music settings goes".

### Task 6: The pages that make their own rows

**Files:**
- Modify: `S/ui.c` (`power_settings` 6331, `dac_page`, `balance_page`, `volume_limit_page`, `backup_page` 7127, `replay_gain_page` 7297, `organize_page` 7908, `separators_page`, `unsplit_page`, `library_page` 7987, `clock_settings` 8580, `display_settings` 10361, `screen_off_page`, `double_page`, `saver_page`, `logo_page`, `controls_settings` 10885, `playlist_order_page`, `about_page` 10983, `converter_page` 11284, `filters_page`, `customize`, `quick_settings`), `wireless_pages.inc`, `bluetooth_pages.inc`, `services_pages.inc`, `wifi_sync_pages.inc`, `picks_pages.inc`

**Interfaces:**
- Consumes: `about_heading`, `set_line`, `set_about`.
- Produces: `static int own_section(const char *section, int y)`: `about_heading` with that section's words.

- [ ] **Step 1: Write the failing check** `settings_no_paragraphs`: on every settings page of every player, no label of more than 40 characters outside a sheet, in English, but those Task 4 keeps.
- [ ] **Step 2: Run.** Expected: FAIL, listing today's notes. Keep the list: it is the "before" of Task 10's words.
- [ ] **Step 3: Move them,** a page at a time, by Task 4's table; run the check after each.
- [ ] **Step 4: Two rows move.** Keep M3U files in step is under Scan and folders' Options. Reset all settings is the last section of Backup and restore, `RESET`, with the same question.
- [ ] **Step 5: Run** the whole test. Expected: PASS. **Step 6: Commit** "The notes go behind the i".

### Task 7: What else points at Settings

**Files:**
- Modify: `S/ui.c` (`features_tidy` 19295, `customize` 12156, `nav` 3397, the header button 14262, words at 4887 and 9498), `S/model.c` (56), `S/wifi_sync.c` (1640), `S/session.c` (1110), `S/update.c` (581)
- Test: `S/settings_checks.inc`

**Interfaces:**
- Produces: `static void home_music_settings_go(Model *m)`, called first in `features_tidy()`, which runs at every start and so after a backup is restored.

- [ ] **Step 1: Write the failing checks:**

```c
/* Home before → after, by name: */
"Music, Music settings, Files, Settings" → "Music, Files, Settings"        /* Settings is there: it goes */
"Music, Music settings, Files"           → "Music, Settings, Files"        /* it becomes Settings, in its place */
"Music settings"                         → "Settings"
"version=2 home=0,8,7" (an old backup)   → the same as today's, less Music settings
/* and: pins, music=, every other line of the settings file byte for byte the same; run twice, the same; written at the next save */
```

- [ ] **Step 2: Run.** Expected: FAIL. **Step 3: Implement.** `NAV_MUSIC_SETTINGS` keeps its number, is never offered in Customize Home, and leaves `model_init()`'s Home; `add_before_settings()` in `prefs.c` stays, as the tidy comes after it. `nav()` opens Settings for it.
- [ ] **Step 4: The Music page's button,** two sliders, opens Music page and is named "Music page". Check: tapped at every size, `route` is `SET_PAGE`, `SP_MUSIC_PAGE`; Back returns to Music.
- [ ] **Step 5: Paths,** each naming the page and the setting: "Choose what Music shows in Settings › Music page." · "Lyrics and pictures are hidden: Settings › Albums and artists." · "… there, in Settings › Sync." · "… Settings › Software update" (both) · "Set it in Settings › Date and time." · "… set the Fn slider to Screenshot in Settings › Buttons." The fonts have ›. A check reads `lang/strings.txt`'s lines in use and refuses "Music settings", and "Settings, " before a page's name.
- [ ] **Step 6: Run,** then `T/asan-check.sh`'s backup test. Expected: PASS. **Step 7: Commit** "Music settings leaves Home; its button and paths lead to the new pages".

### Task 8: Settings' search

**Files:**
- Create: `S/settings_find.h`, `S/settings_find.c`
- Modify: `S/settings_pages.inc`, `S/ui.c` (`typed_text`, `keyboard_up`, `naming_key`'s Done, `one_button`, the header buttons, the selection's way to the heading)
- Test: `T/settings-map-test.c`, `S/settings_checks.inc`

**Interfaces:**
- Consumes: `set_sections`, `set_line`, `set_about`.
- Produces:

```c
typedef struct { int page, id; const char *section, *key, *title, *needs; } Findable;             /* page, id: a route of ui.c's */
int find_all(const SetFacts *f, Findable *out, int max);                                           /* the map's, then the own pages' */
int find_settings(const Findable *all, int n, const char *typed, FindWords words, int *out, int max); /* places in all, best first */
typedef const char *(*FindWords)(const char *english);                                             /* T(), so the test can give its own */
const char *set_also(const char *key);                                                             /* other words, one line, W("…") */
```

- Page `SET_FIND`; actions `SE_FIND` (`SE_ACT + 100`), `SE_FIND_FIELD`, `SE_FIND_CLEAR`, `SE_FOUND` (`SE_ACT + 400` + the result's place).

**The matching** is Android's `SettingsSearch.kt`, rank for rank (`rank`, `has`, `SMALL`, `words`), with three differences:
- Each text is tried in the chosen language and in English; the better rank counts.
- Letters are folded for all twelve languages: capitals of Latin, Czech, Polish and Russian letters, accents off, ß as ss, ё as е. `tools_fold()` drops spaces, so this is a function of its own.
- In a word written in Chinese or Japanese, a match may begin at any character.

**Other words** are Android's `ALSO` where the setting is the same, and the firmware's own: `darwin` "fpga filter gain nos harmonic"; `dac` "converter filter gain dre nos"; `mseb` "sound tuning warm"; `lineout` "amplifier amp dock"; `volume-start` "power on boot"; `wifisync` "computer mac pc windows wireless"; `transfer` "browser upload copy"; `picks` "choose computer library"; `usb-transfer` "drive card reader copy mass storage"; `usb-dac` "sound card external"; `power` "charge battery standby auto off led light"; `check-card` "repair fsck errors"; `format-card` "erase exfat fat32"; `p-controls` "keys fn slider wheel lock remote".

- [ ] **Step 1: Write the failing host tests:** "gapless" → Gapless playback first; "wifi" → Wi-Fi first; "dark" → Theme; "podcast skip" → Podcasts' Skip back and Skip ahead, not Audiobooks'; "albums" alone doesn't list every row of that page; "bass" → Equalizer; "ruckgabe" and "RÜCKGABE" alike with German words; "gapless" with German words; "яркость" by "ярк"; "亮度" by "度"; "liangdu" by the other words of Chinese; nothing typed → nothing; `every_setting_is_found_by_its_name` on all seven players, in every language the tables have, and in English with each language chosen; a page and its one switch of the same name once (Wi-Fi, Bluetooth, Wi-Fi sync, Channel balance, Volume limit).
- [ ] **Step 2: Run.** Expected: FAIL to build. **Step 3: Write `settings_find.c`. Step 4: Run.** Expected: PASS.
- [ ] **Step 5: Write the failing offscreen checks:**

```c
static void check_find_page(void);     /* the button at the top right of Settings; the keyboard up; "gap" typed key by key shows its row over the
                                          keyboard, at 240x320 two rows; Done gives the page to the results; the x empties it */
static void check_find_opens(void);    /* every Findable of every player: its page opens, its row is in the middle or as near as the page goes,
                                          lit, and the settings file is the same after as before */
static void check_find_needs(void);    /* Show genre with Detailed album pages off lights Detailed album pages; Split at, Split artists */
static void check_find_back(void);     /* Back: the results, the words and the scroll as they were; Settings, search again: empty */
static void check_find_keys(void);     /* V1: from the first row Previous reaches the search button, then Back; after Done the keys go
                                          through the results and Play opens one */
static void check_find_apart(void);    /* the library's search finds no setting, and its words are untouched by this one's */
```

- [ ] **Step 6: Implement.** The page is `search_page()`'s field and keyboard with a list under it, 30 results at most, each an icon, a name and where it is ("Display", "Albums and artists › Albums", or the first page's group). `find_all()` is made once as the page opens. `grow()` and the sliders' labels tell a page being opened from the search which object has the heading and name looked for; the light is the selection's look (`accent` at 14 %) for 1.2 s, with no fade under Reduced motion.
- [ ] **Step 7: Run** everything. Expected: PASS. **Step 8: Commit** "A search of Settings' own".

### Task 9: Twelve languages

**Files:**
- Modify: `T/words-extract.py` (the `.inc` list gains `settings_pages.inc`; `W("…")` in the three `.c` files), `lang/strings.txt`, `lang/{cs,de,es,fr,it,ja,nl,pl,pt,ru,zh}.txt`, `S/words_tables.inc`

- [ ] **Step 1:** Run `words-extract.py`, which adds new English at the end and moves nothing. Keep the list of new lines for the user.
- [ ] **Step 2:** Translate them. Page names take words the language has already ("Playback" and "Settings" from their own lines); the same thing keeps the same word. Headings in capitals follow each language's own headings. The other words for the search are written for that language, not translated word by word: what people there call the thing. Chinese and Japanese lines also give the names in pinyin and romaji, as the keyboard has neither script.
- [ ] **Step 3: Write the check** `settings_words_translated`: with each language chosen, no string of the map, the words or `set_also()` comes back in English, but names (DSD, MSEB, DLNA, AirPlay, USB DAC, Darwin, DAC, NOS, DRE).
- [ ] **Step 4:** Run `words-gen.py` (formats must match), then `OASIS_TEST_ALL_WORDS=1` over the whole offscreen test. Expected: no `OASIS_CUT` line at any size.
- [ ] **Step 5: Commit** "Settings' new words in twelve languages". The translations are Claude's, not read by a native speaker, as the rest are.

### Task 10: Proof, on the PC and offscreen on the players

**Files:**
- Modify: `S/ui.c` (`words_in_full`, `ui_pass`, `screen_pass`, the `LOOK` list: every settings page, every "i" and the search), `S/settings_checks.inc`
- Create: `docs/settings-words-firmware.md`

- [ ] **Step 1: Nothing changes by looking.** `settings_untouched`: with settings that are all off their first values, every page and every "i" of every player opened, the settings, pins and play settings written before and after are the same bytes; and a settings file of `0.9.0`'s read by this build and saved differs only in `home=`, by Task 7.
- [ ] **Step 2: Captures** of every settings page (top and end), every "i" and the search, empty and with results, at 480x800, 480x720, 360x640, 320x480 and 240x320, in the 12 languages, plain, with Larger text and with Larger controls: nothing cut, past the right edge or under the foot (`cut_labels`, `narrow_overflow_in`, `low_overflow`). Look at the English set, and German's, Russian's and Japanese's at 240x320 and 320x480, by eye.
- [ ] **Step 3: The host's whole check,** on the desktop, in the background: `T/asan-check.sh`, then the offscreen test again with `OASIS_DEVICE=` each other player. Expected: `OASIS_UI_TEST_OK`, no AddressSanitizer error. Raise its 300 s if the run is slower, not the tests' reach.
- [ ] **Step 4: Both builds** by `docs/BUILD-AND-TEST.md`: every player's against `947b232`, the F28's against `7ed0bd0`. Look at C:'s free space first, and ask before clearing any old build folder.
- [ ] **Step 5: The exact binary, offscreen, on each player connected:** `session.py check` for the RS2 II, R1, R3 Pro II, AP80 Pro Max and V1, and the M1 Plus's and F28's own scripts. It changes nothing on the screen, and the player goes on as it was. On a player only that player's size runs, with one language, so as to stay within the test's time; `OASIS_TEST_ALL_WORDS` is the PC's. Compare Settings' `OASIS_PAGE_TIMES` on `T/pc-timing/timing.sh` with `main`'s: the first page has up to 5 more rows (the RS2 II's 23, from 18).
- [ ] **Step 6: The words for the user:** `docs/settings-words-firmware.md`, a table of each setting's line and note today, and its line and "i" after, in English.
- [ ] **Step 7: Ask the user** for a visible trial on a player they name, telling them which binary passed, and to leave fingers off the screen as it starts: `session.py start --ready`, never before their word. To try: Settings by touch; the longest "i"; the search with a word of theirs; on the V1 all of it by the keys.

### Task 11: The docs

**Files:**
- Modify: `docs/DECISIONS.md`, `docs/FEATURES.md` (28 to 30, 42, 43, 54, 55, 105, 109, 138), `docs/parity/firmware.md`, `docs/PARITY.md` (G67, section 9), `docs/DESIGN-POCKET.md` (the "i" and the keys in its sheet), `docs/DESIGN-GOALS.md` (22), `docs/BUILD-AND-TEST.md` (the host test, `OASIS_SETTINGS_DUMP`), `docs/TEST-HISTORY.md`

- [ ] **Step 1:** A new decision, the next number free on `main`: the firmware has D455 to D457's layout; what the user said of it; the calls made here (below).
- [ ] **Step 2:** Every path that names Music settings, or Controls as a page, in those files names the new page. D126's row says what D455 changed. In the spec, the firmware's System row takes the order in "Calls made here", and the line on Home's "Music settings" says it was there from the start.
- [ ] **Step 3:** The guides and their pictures wait until a release has it; the release note is shown to the user first.
- [ ] **Step 4: Commit** "Docs: Settings' new layout on the firmware". Then stop, and ask to push.

## Calls made here, for the user to change

1. **Home loses Music settings for nearly everyone.** The spec says that row "can be added by hand"; in the program it is on Home from the first start (`model.c:56`), and settings from before it gained it (`prefs.c:395`). By the approved rule it goes wherever Settings is on Home too. Nothing takes its place.
2. **System's order:** Battery and power, Language, Keyboard, Date and time, Backup and restore, Card, Software update, About. The spec's table had Software update higher, from before D457.
3. **On the V1** the first press of a skip key lights the first setting, and the "i" is one press back. In an "i" the skip keys scroll and Play closes it.
4. **One-line hints** for lists you arrange ("Tap to hide. Drag to move.") stay on the page, as on Android.

## Decided while building

What was decided, why, and what it costs if wrong, in the order it came up.

- Task 1: the lists have a second part, with radios, splitting and Reduced motion on, and leave out the equalizers' keypads — rows shown only then would be missed, keypads don't change — costs nothing.
- Task 2: a swipe down on the sheet doesn't close an "i" — no sheet on the firmware does that (a swipe down from the heading opens the pull-down menu); the x, a tap outside, Back and the back swipe close it, as every sheet — none.
- Task 2: a heading too long for its line wraps to two or three, with or without an "i" — at 240 px German's and Russian's ran out — the card starts a line lower there.
- Task 2: what a finger hits is the heading's words and the mark, not the mark alone — easier to hit, as on Android — none.
- Task 4: Show year's line is "In album lists", not Android's "In album lists and Now Playing" — on the firmware the year is on Now Playing whatever that switch says (now_byline), so 27 of the 28 are word for word — a line that differs from Android's by three words.
- Task 4: Android's words left out where untrue here: a swipe sideways on the player bar, discs in CD1/CD2 folders becoming separate albums, Columns' "by the screen's width" (two on every player) — the firmware doesn't do so — none.
- Task 4: one list of words (set_words) that set_line and set_about read, with facts for the words alone in SetFacts — the V1 needs each line in its i, so they must be one list — none.
- Task 5: "Keep M3U files in step" and "Reset all settings" moved to Scan and folders and Backup and restore here, not in Task 6 — the nothing-lost check needs them there — none.
- Task 5: Albums' row on Albums and artists keeps the album order at its right, and Output and DAC says "High gain", not "High" — the row said the order before; a bare "High" says nothing — none.
- Task 5: Software update's icon is an arrow, not the scan's — Scan and folders is now on the same page with that icon — a changed icon.
- Task 5: Music's header button (now "Music page") and the nav to Music settings changed here, the rest of Task 7 stays there — SET_MUSIC is gone, so they could not wait — none.
- Task 5: the V1's rows keep today's height and wrapped names (52 px and up), only the line under the name goes — the plan says 44 px and one line, but the icon and switch leave a name 66 px, and the spec allows no new look — V1 pages longer than the plan pictured.
- Task 5: Settings pages' titles run to the page's edge, step down in size and at last take two lines, at 480 too — "Audiobooks and podcasts" was cut with Larger text — none.
- Task 5: timing.sh, Makefile.sonix and make_public_copy.py need no change: they take src/*.c — build.py alone names files — none.
- Task 6: the pre-amp's card has no line under its name, all of it is in the "i" — it is a slider's card with no place for one — low: the words are one tap away.
- Task 6: "This player has no charge controls or status light to set." is not said any more — no other page names what a player lacks, and none of the seven lacks both — low: a sentence to put back.
- Task 6: Forgetting a Wi-Fi network says "Joining again takes its password", Bluetooth "Found as <name>", receiving "Wi-Fi is off while a phone plays here" — short status instead of paragraphs, the reasons in the "i" — low: words only.
- Task 6: quick controls' words are the section "Quick controls", its heading on the page still "2 OF 6"; Double click's heading still "BUTTON" — the sheet's title then says what it is about — low: words only.
- Task 6: a drop-down with a line puts it under the choice where the name has no room beside the choice — else the two collide at 320 and 360 — low: layout of one row.
- Task 6: on the V1 the pages with rows of their own lose their lines too, said first in the "i" — one rule for every page of Settings there — low: same words, one tap away.
- Task 7: Home's old row is named "Settings" in the names' table, its number kept — nothing says "Music settings" then, not even before the start's tidy — low: a name never shown.
- Task 7: "Library scan" in Music's own list, and the sentences naming it, stay — it is one of Music's categories, not a page of Settings, and the plan's list of paths leaves it out — low: a name differing from the page it opens, "Scan and folders".
- Task 7: the check of the old paths is in words-extract.py (--check), which knows the lines in use — the built words can't tell which are — none.
- Task 8: a Findable carries its page (FindPage: settings_map.h's pages, then the pages with rows of their own), the page it opens, the heading over it and its words, not a ui.c route — settings_find.c stays plain C that the host test reads, and ui.c maps a page to the action that opens it — costs a table (find_go) to keep in step, which check_find_opens covers for every player.
- Task 8: `needs` is decided by what is drawn: the row it shows with is lit when the setting's own row isn't on the page — no second copy of each page's conditions — cost if wrong: a light on the switch rather than the row; checked for all of them.
- Task 8: a result that only leads to a page opens that page; one that opens a sheet or acts (Software update, USB transfer, Check card, Format card, Reset) is lit and not done — as Android; "it changes nothing" — cost if wrong: one tap more.
- Task 8: each word is looked for in both languages and may be found in either, rather than ranking each language whole and taking the better — "gapless Musik" finds too, and the rank is never worse — cost if wrong: a result or two more.
- Task 8: Bluetooth's words name Shared volume and Receive from a phone only where the player has them (bt_receive), with three more facts the search needed — the F28's "i" explained two rows it doesn't have (a Task 6 slip) — cost if wrong: none seen.
- Task 8: "dongle", "mode", "tiles list" and Brightness's "backlight dim" are other words too; the volume limit's sliders for each output, the bands of the equalizers and the pull-down's tiles are not found — they are parts of a setting that is — cost if wrong: a word finds the page's setting instead.
- Task 8: with the keyboard up the first 8 results are drawn, all 30 at most after Done — each letter redraws them, and a row is about 6 ms on the slowest player — cost if wrong: Done pressed to see the ninth.
- Task 8: at 320x480 and 360x640 a result whose place takes two lines shows one whole over the keyboard and part of the next; two where it takes one — words are never cut (D66) — cost if wrong: a scroll.
- Task 8: a key pressed twice between two frames left the V1's selection drawn where it had been; found by check_find_keys and fixed in select_draw — an old slip on the way of this task — cost if wrong: none.
- Task 9: the check for a line not translated is words-extract.py --check, not a C check `settings_words_translated` — the built tables drop a line equal to the English, so C can't tell "the same word" from "missing" — cost if wrong: none; it fails the same run.
- Task 9: pinyin and romaji are in the other-words lines that exist, not one for every setting — English names always find too — cost if wrong: a Chinese or Japanese search typed in Latin letters finds a setting only by its English name. **Overturned after the final review:** every setting is found by its sound now.
- Task 9: on the V1's Settings page the time gives way where the page's name would break in the middle of a word beside the search button (Russian; Portuguese and some others with AM/PM; English only with both a dev session's Exit... and the 12-hour clock) — a word whole over the time, which every other page still shows — cost if wrong: no clock on that one page in those languages.
- Task 9: Japanese lines avoid the wave dash and the middle dot, which the players' font lacks; 16 older lines have them and are left, for a follow-up — none.
- Task 10: origin/main (53ebf15e) merged into the branch before the proofs — it added a setting to the page this branch removes (D461) and a row to Settings (D462) — if wrong, the merge is one commit to undo.
- Task 10: Same song check goes in Scan and folders › Options beside Keep M3U files in step, as D461 says; Android has it under Playlists and lyrics, a page the firmware has no use for — if wrong, one row to move in settings_find.c and library().
- Task 10: Sync details, on a player with no Wi-Fi sync, goes in Connections › USB under USB transfer (main had it under USB transfer in Settings) — if wrong, one line in settings_map.c.
- Task 10: nothing-cut is checked by a process for each language (OASIS_SETTINGS_FIT, run side by side by asan-check.sh), not inside words_in_full — if wrong, a slower check in one place.
- Task 10: older cut words the new check found (slider names at 360, sheet titles, switch groups, headings) were fixed in the shared pieces rather than left out of the check — if wrong, small layout changes on pages outside Settings that use the same pieces.
- Task 10: the decision is D463, as main took D458 to D462 meanwhile — none.
- Task 10: a player's --offscreen-test runs a short part of Settings' checks and the PC runs all of them — all of them would bring an RS2 II near the guard's 360 s — cost if wrong: something only a player's own build shows in those checks is not seen there.
- Task 10: the demo build (build.py) was not made: no Zig on this PC — its Python and its list of files were checked instead — cost if wrong: the demo build fails until a file is named in it.
- Task 10: page times were taken with -fcommon in scratch copies, as main's own host build no longer links — the repository's script is untouched — none.
- Final review: "The light still shows red while charging" is said only where the light can be set — its section is only there then, and that is every player as sold — cost if wrong: one sentence not said on a player whose light can't be reached.
- Final review: "in Settings › Sync" in the message to a computer stands — every player with Wi-Fi sync has Wi-Fi transfer beside it, so Sync is always a page there — none.
- Final review: settings from before version 3 with Settings hidden get a Settings row, in place of the Music settings row such an old file is given — the approved rule for Home — cost if wrong: one row to hide again.
- Final review: set aside by the reviewer: the fit of the Scan and folders state, of sheets' titles and of the shared rows of buttons — checked by OASIS_SETTINGS_FIT on every page at every size in 12 languages, with a scan under way in settings_covers_under_way — a longer number than the test's could be cut.
- Final review: set aside by the reviewer: a backup put back later — it is read at the restart that follows, through the same tidy, as settings_home_row checks — cost if wrong: Home's old row shows as Settings till the next start.
- Final review: set aside by the reviewer: the Wi-Fi "i" naming services by name — words from before the branch, true on every player with Wi-Fi — none.

### Left as they are

- On the V1 a long name beside a switch or a chevron breaks in the middle of a word ("Automati/c", "Lautstärkegr/enze").
- "Oasis Core", the theme, nearly touches the edges of its card at 240 and 360 wide.
- A letter typed in Settings' search has not been timed on a player.
