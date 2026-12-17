# Files: album covers on rows, and a switch for lyrics and pictures: design

2026-12-16. From issue 16 on `hifi-dawson/oasis-core-firmware` (opened 2026-12-16 by a listener on an RS2 II). The listener asked for each song in the folder browser to show "a small album cover thumbnail on the left ... same style as the native all-songs list", read from `cover.jpg` / `folder.jpg` or the file's own picture. In the same thread the user said they are working on it and are "thinking of adding an option to hide .lrc and image files from view, to make it easier and cleaner to use the Files app." Both changes are to the Files page (D82, `native/rs2ii/src/ui.c`, `files_page`, `files_row`, `files_fill`).

A separate report in that thread (a `cover.jpg` showing "This picture cannot be shown" on an AP80 Pro Max, beta.16) waits for the reporter's file and is not part of this work.

## Intent

Files is the card as folders. A folder of music in it today is a column of identical music notes, so a listener finding an album by eye has only file names. With covers, a song's row looks like the library's own rows, and a folder that is one album shows that album's cover one level up. The switch is for listeners who use Files to play music and find a column of `.lrc` files and `cover.jpg` between their songs clutter; it lets them have the songs alone.

## Goals

1. **Covers on song rows.** An audio file the library knows (scanned into Music) shows its album's cover in the place of the music icon.
2. **Covers on album folders.** A folder whose first and last audio files (in Files' own order) belong to the same album in the library shows that album's cover in the place of the folder icon.
3. **The switch.** Music settings › Browsing, under "Oasis's folders in Files": **Lyrics and pictures in Files**, a switch, **on** (everything listed) unless changed. Off, Files leaves out `.lrc` files and pictures (`.jpg`, `.jpeg`, `.png`, `.gif`, the kinds `files_kind` calls `FILE_IMAGE`).
4. **Pictures while a picture is being chosen.** While Files is walked to choose a playlist cover (D267, `cover_pick >= 0`), pictures are listed whatever the switch says. `.lrc` files stay hidden there if the switch is off (they cannot be chosen anyway).

## Non-goals

- Song titles in place of file names. The issue's mockup shows titles; Files shows the card's names, as a file manager does, and keeps doing so.
- Reading `cover.jpg`, `folder.jpg` or a file's embedded picture for a row. Covers come only from the library's made-ahead thumbnails (D60).
- Covers for books, podcast episodes or anything outside the music library. A file the library does not know keeps its icon: not scanned yet, in `Podcasts` (kept out of the music scan, D321), in `Audiobooks`, or in a folder not chosen in Library folders.
- Covers for albums kept as one file with a cue sheet (an image `.flac`, `.ape` or `.iso` beside its `.cue`). The library files their tracks as `x.cue?track=N`, under the sheet, so `file_album` finds nothing for the image file: its row and its folder keep their icons. The user chose icons for now on 2026-12-16; covers for them can come later, on their own (a `.cue` of the same name looked up at `?track=1`).
- Hiding anything else (`.cue`, `.log`, `.nfo`, `.txt`, `.m3u`, other files). The user chose lyrics and pictures over "music and folders only" on 2026-12-16.
- Moving a song's `.lrc` with it. With the switch off, a song moved or deleted alone leaves its `.lrc` behind, unseen; a folder moved or deleted takes everything in it, as now (D229, D358).
- The separate Sonix port.

## Anti-goals

- **Covers that slow scrolling.** No decode per row, no library lookup inside a scroll frame, nothing that makes a Files frame later than it is today.
- **A file manager that hides by default.** D82 and D371: a file manager that hides files is not one. The switch shows everything until a listener turns it off.
- **A cover that lies.** A folder of mixed singles must not wear its first song's cover; an album with no picture keeps the icon rather than a letter tile.
- **Memory growth on 64 MB players.** The R1 has about 39 MB free. Files must not hold a cover reference per row of a long folder.

## Constraints and what the code does today

- **Rows.** `files_row` builds each row with `grow()`: a 40×40 icon tile at x 12 (`icon_tile`), the name at x 62, 64 px high for a folder and 76 px for a file (its size under its name), taller when a long name wraps (D184, D348). Rows are built as they are scrolled to (`files_fill`, two screens ahead of the scroll) and never freed while the page is up. `files_card_fit` sizes the card from rows built plus 64/76 for each row not yet built.
- **Tick mode (D358).** While ticking, rows are built with `UNDER_ICON` and a tick box drawn in the icon's place; a hold redraws the page.
- **Widths.** The M1 Plus's 320 (D233) and the AP80 Pro Max's 360 lay out from `WD`; the icon tile is at a fixed x and size on all of them, and Pocket uses the same `grow()`.
- **Covers.** `lib->cover(album, size)` returns a picture or NULL while it is made on the covers' thread; `lib_covers_changed` then fires and the page's waiting tiles are filled (`fill_waiting`). `cover_release` lets a reference go; `cover_none` says there is no picture to wait for. The library makes every album's cover ahead at 164, 64 and 256 px (`lib_sonix.c` `ART_SIZES`); a size between, such as 40, is shrunk in memory from the next size up, a few milliseconds on the covers' thread, never a decode (D303, `cover_from_cache`). The cover cache has 96 slots and a 3 MB budget (`COVERS`, `COVER_BUDGET`); references held stop it freeing. The page-wide list `shown` is capped at 96 (`SHOWN_MAX`).
- **Covers wait for a still list.** `rows_scrolled` stamps `lib_list_moved_ms` and `lib_list_fast_ms`, and the covers' thread waits on them (D49, D303). `files_scrolled` stamps neither today.
- **Path to album.** The library maps a song's path to its album with `library_track_album_value(path, ...)` and `album_id(value, path, NULL)` (`lib_sonix.c` `track_album`). Each lookup is about 2 ms on the RS2 II's interface thread (64 lookups, 150 ms, `docs/TEST-HISTORY.md`; 66 to 74 ms a pass on the AP80, D312). Paths are the card's full paths, the same form Files builds (`files_paths_moved` relies on this).
- **Back's preview (D366).** The page above is drawn out of sight 120 ms after each page, with `files_list`, `files_group` and `files_built` saved and put back around it (`ui.c`, the `kept_files` block). Anything new Files keeps per page must be saved and put back the same way, and covers the preview took must be let go.
- **The picture picker.** `cover_pick >= 0` while a playlist's picture is chosen (D267); its bar is `move_bar`. `files_pick_bar` is the tick bar (D358), not the picker. No other page walks Files to pick a file: the boot logo and screensaver have their own picture list (D118).
- **Settings.** D371's switch is `oasis.files_own`, saved by `prefs.c` as `files_own`, toggled by `A_PLAYLIST_FILES` with value `FILES_OWN` (every action byte is taken). Defaults are set in `model.c` (`m->playlist_files = true` is the pattern for one on by default).
- **Words.** Every new line goes at the end of `native/rs2ii/lang/strings.txt` and at the same line of all 11 language files (`cs de es fr it ja nl pl pt ru zh`).
- **Decisions.** The next free number is D406 (checked on every branch, local and `origin`, 2026-12-16; check again before committing, as `docs/DECISIONS-ON-BRANCHES.md` says).

## Approaches

**Where covers come from.**

- **A. The library's made-ahead thumbnails, by album (chosen).** One new library call maps a file's path to its album; the row draws `lib->cover_cached(album, 40)` (section 1). No picture is ever decoded for Files: a 40 px cover is shrunk from the 64 px one already on the card. A file the library does not know keeps its icon. Chosen by the user (on the issue and in the brief) for memory and scrolling on 64 MB players.
- **B. Decode `cover.jpg` / `folder.jpg` / embedded art per folder or row.** Works for files the library never scanned, but a large progressive JPEG takes seconds to decode (D129), there is one decoder, and every new folder would decode again. Ruled out.

**When the album is looked up.**

- **A. At rest, a few rows a frame (chosen).** Rows are drawn with their icon at once; after the list has been still a moment, the main loop looks up a few rows' albums (those built and near the screen) and binds their covers. Scroll frames do no lookups.
- **B. As each row is built.** Simplest, but `files_fill` runs in the scroll handler, so a 2 ms lookup lands in the frame that scrolls. Ruled out by the anti-goal.
- **C. A worker thread for the whole folder, as D312 reads ahead.** Fastest to fill, but needs the library's lock dance and a hand-back per folder for what A does within a frame budget. Not worth it for a folder of a few dozen rows; kept as the fallback if A measures slow on a player.

**Which covers are held.**

- **A. Files' own per-row covers, held only near the screen (chosen).** A row more than one screen above or below lets its cover go and shows its icon; coming back near, it binds again (a cache read, the 64 px made-ahead cover shrunk). Files never holds more than about 24 references whatever the folder's length.
- **B. Every built row in the page-wide `shown` list.** Breaks at 96 rows (a folder of 200 singles exhausts `SHOWN_MAX` and the cache's 96 slots). Ruled out.

**The switch's scope.** Lyrics and pictures (chosen by the user, 2026-12-16) against music and folders only.

## The design

### 1. The library call

`lib.h` gains, beside `files_root` / `file_play`:

```c
/* The album a file on the card is filed under in the music library (D406), as album_of gives it for its track; -1 when
 * the library does not know the file. A lookup in the library's index, never a read of the file. */
int (*file_album)(const char *path);
```

- `lib_sonix.c`: a track already in `tracks_table` (interned by path) answers from its row (`track_album`); otherwise `library_track_album_value` then `album_id`, as `playlist_first_shown` does, counted in `perf.albums`. It does not intern the file as a track (a folder of loose files must not grow the track table); the builder may intern if `album_id` needs a track, as long as nothing else changes. Returns -1 when the value is empty or not found.
- `lib_demo.c`: maps a demo card path to a demo album so the offscreen tests see covers: the test's `Album` folder's songs to one demo album, and the `Many` folder's 200 files to a handful of albums in runs (so the hold window and the folder rule are both tested); anything else -1.
- `NULL` in a library that has none; Files then shows icons as today.

**A cover from the card's cache only (my call, from the brief's "no decode per row").** `lib->cover` is not enough: on the covers' thread, a size whose made-ahead cover is not on the card yet falls through `load_cover` to `cover_thumb_load` and `cover_load_for_file`, which decode the music file's picture (D303). That is right for the library's own rows and wrong for Files. So `lib.h` also gains a cache-only request, `const lv_image_dsc_t *(*cover_cached)(int album, int size)`, counted and let go with `cover_release` as `cover` is (or a flag on the same slot; builder's call). On the covers' thread it uses `cover_from_cache` alone. A miss is not a failure: the slot is let go without marking the album as having no picture, so `cover_none` stays false, and the row keeps its icon. Files asks again for rows still on icons when the page is drawn again and whenever `lib_covers_changed` fires, so covers appear as the made-ahead pass reaches their albums after a scan. `lib_demo.c` gets the same call, with one demo album held back as missing from the cache, so the tests can check a miss.

### 2. Song rows

- `files_row` draws a song's row as today, icon and all. The row also gets an empty, hidden cover tile (`cover_tile`, 40×40, at the icon tile's place and size: x 12, y `(h - 40) / 2`, the row's real height after wrapping).
- Files keeps, per row of `files_list`, the album (`FILES_ALBUM_UNKNOWN` until looked up, -1 for none) and the row's `Shown` cover tile, in arrays allocated with the list (as `files_ticks.boxes` is). Folder rows use the same arrays (below).
- **Looking up.** A function called from the main loop each frame (beside the covers' fill): if the Files page is up, not ticking, not `drawing_preview`, and the list has been still for at least 150 ms (`lib_list_moved_ms`, which `files_scrolled` now stamps along with `lib_list_fast_ms`, as `rows_scrolled` does), it looks up the albums of up to 4 audio rows that are built and within the held window, nearest the screen first. Its budget is 8 ms a frame: it stops early when that is spent.
- **Binding.** A row with an album and inside the window: bound to it as `cover_rebind` does, through `cover_cached`. When the picture comes (`lib->cover_cached` returns it, or Files asks again after `lib_covers_changed`), the tile shows and the icon tile hides. While waiting, the icon stays (no letter tile, no blank square). If `cover_none` says the album has no picture, the icon stays for good.
- **The window.** Rows whose top is within one body height above the scroll position to one body height below the bottom of the screen hold their covers (about 24 rows at 76 px). A row that leaves the window lets its cover go (`cover_release`), hides the tile and shows its icon again; it keeps its album so binding again is free of lookups. The window is checked when the list comes to rest and after each fill, not in the scroll frame.
- **Tick mode.** As now: rows are built with `UNDER_ICON` and their tick boxes; no covers are bound while ticking, and covers held are let go when ticking starts (the page is drawn again then). Leaving tick mode draws the page again, and its covers come back at rest; every drawing of the page looks its albums up afresh, so none is stale after a scan.
- **Leaving the page,** reading the folder again (a move, a delete, a scan's end with `lib_library_changed`), or the library changing: every Files cover is let go, and the albums are forgotten when the library changed.
- **Back's preview (D366).** The preview draws the folder above with icons only: no lookups, no covers bound. The arrays are saved and put back around the preview as `files_list` and `files_group` are. Builder's call whether the preview may show covers whose albums are already known from an earlier visit.

### 3. Album folders

- A folder row's album is found at rest after its song rows' (same budget): `files_read` the folder (one card read, about 8 ms, so at most one folder a frame and only when nothing else in the budget is waiting), take its first and last audio files in Files' order, look up both. Same album, and not -1: the folder's album is that one. Otherwise -1, and the folder keeps its icon.
- An artist folder (folders inside, no audio) and a folder of mixed singles (first and last differ) keep the folder icon. A folder with one audio file takes that file's album.
- Bound, held and let go exactly as song rows. The chevron stays.
- Not while choosing where to move something (D229's move bar is up): those folders are what is being chosen, and their icons stay. Builder's call whether this is worth the condition or covers show there too.

### 4. The switch

- `model.h`: `bool files_extras; /* lyrics and pictures listed in Files (D406) */`; `model.c` sets it **true**; `prefs.c` saves and reads it as `files_extras`. An older settings file without it reads as true.
- Music settings › Browsing, directly under "Oasis's folders in Files": `grow(&g, IC_PICTURE, T("Lyrics and pictures in Files"), T(".lrc files and JPEG, PNG and GIF pictures"), END_SWITCH, oasis.files_extras, NULL, A_PLAYLIST_FILES, FILES_EXTRAS)`, with `#define FILES_EXTRAS 2`, handled in `A_PLAYLIST_FILES` beside `FILES_OWN`.
- `files_page`: after `files_read` (and D371's `files_hide_own`), when `!oasis.files_extras`, drop entries that are not folders and are either `files_kind == FILE_IMAGE` or end in `.lrc` (case ignored), except that pictures stay while `cover_pick >= 0`. Same freeing pattern as `files_hide_own`.
- Everything after works on what is listed: playing a song queues its folder's listed audio (unchanged, as pictures and lyrics were never queued), ticks and All tick what is listed, and Delete and Move act on the ticked rows only. A folder delete's question counts what is in the folder on the card (D229's `files_count`), hidden files included, as it says "everything in it".
- **A folder left empty by hiding** says **"Nothing shown here"** and, under it, **"Lyrics and pictures are hidden. Music settings, Browsing."** in place of "Nothing here". A folder with nothing in it at all still says "Nothing here".

### 5. Words (new lines, every language)

1. `Lyrics and pictures in Files`
2. `.lrc files and JPEG, PNG and GIF pictures`
3. `Nothing shown here`
4. `Lyrics and pictures are hidden. Music settings, Browsing.`

### 6. The decision (D406)

Recorded in `docs/DECISIONS.md` and `docs/FEATURES.md`'s Files entry: covers on Files rows from the library's thumbnails, the folder rule, the held window, and the switch, **on by default** because a file manager that hides files is not one (D82, D371); pictures listed whenever Files is choosing a picture. Reason column: issue 16, the user's reply there, and their choice of lyrics and pictures on 2026-12-16.

**Measuring (my call, from `AGENTS.md`).** The work is done in this order: build approach A with the numbers above, pass every offscreen check and the exact binary's `session.py check`, then a dev session on the RS2 II at the user's go-ahead, timing Files' frames while scrolling a large folder and a music folder (the slowest frame, and lookups and covers per rest). D406 first records the numbers as unmeasured, and the trial's results replace them. The worker thread (approach C) is not in this plan; it becomes a plan of its own only if the trial shows Files' frames late.

### 7. Offscreen tests (in `ui.c`'s test section, beside D82's and D358's Files checks)

- A song whose album's cover is not in the card's cache keeps its icon, is not marked as having no cover, and shows its cover once the cache has it and covers change.
- A song the demo library knows shows its cover after the list rests (tile shown, icon hidden); one it does not know (`notes.txt`'s folder, a `Podcast` file) keeps its icon; rows keep the heights they had (76 / 64, and a wrapped name's height).
- The `Album` folder row at the top shows its album's cover; a folder whose first and last songs differ, and one with only folders in it, keep the folder icon.
- `Many` (200 files): scrolled to the foot and rested, Files holds no more covers than the window allows, the first rows have let theirs go and show icons; scrolled back, they bind again without new lookups (count `file_album` calls in the demo).
- No `file_album` call happens in a frame where the list moved.
- Tick mode: holding a row shows tick boxes and no covers; the bar works as before; leaving it shows covers again.
- Back's preview of a Files page leaves the arrays and held covers as they were.
- The switch: on by default; off hides `cover.jpg` and an `.lrc` in `Album` and keeps the songs and `notes.txt`; a folder of only a picture says "Nothing shown here" and the line under it; while choosing a playlist cover with the switch off, `cover.jpg` is listed and can be chosen; the setting survives a save and load of preferences.
- The page pass at 320 and 360 wide (M1 Plus, AP80 Pro Max) finds no label cut on Files or Music settings that was not cut before.

## What is left to the builder

- Exact names of the new arrays and functions, and where the at-rest function sits in the main loop.
- Whether `file_album` interns a track in `lib_sonix.c` (see 1).
- The window's exact margins and the per-frame lookup count and budget, within "no lookup in a moving frame" and "about 24 covers at most"; measure on the RS2 II and say so in D406.
- Whether Back's preview shows covers already known, and whether folders show covers during a move.
- How the empty-by-hiding note is laid out (a `note()` under the label, as `files_more` is, is the expected pattern).
