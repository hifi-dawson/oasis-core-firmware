# Files covers and the lyrics-and-pictures switch: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Files rows show their album's cover from the library's made-ahead thumbnails, and Music settings gains a switch that hides `.lrc` files and pictures from Files (issue 16, D406).

**Architecture:** Two new library calls (`file_album`, `cover_cached`) in `lib.h`, implemented in `lib_sonix.c` and `lib_demo.c`. `ui.c`'s Files page keeps per-row albums and 40 px cover tiles, looks albums up and binds covers only while the list is at rest, and holds covers only for rows near the screen. The switch is a new preference, filtered in `files_page` after `files_read`.

**Tech Stack:** C11, LVGL 9, Sonix's backend (`library.h`, the cover cache), the host offscreen test (`tools/asan-check.sh`, in WSL), `tools/words-gen.py`.

**Spec:** `docs/superpowers/specs/2026-12-16-files-covers-design.md`. Read it first: its Constraints section names every function and value this plan touches.

## Global Constraints

- Work in this worktree's branch only. Local commits as each task ends; **push, PR or merge only at the user's word**.
- Every new English line goes at the **end** of `native/rs2ii/lang/strings.txt` (nothing moves), and the same line number goes in all 11 `lang/<code>.txt` files (`cs de es fr it ja nl pl pt ru zh`) as `NUMBER=text`; then `python native/rs2ii/tools/words-gen.py` rebuilds `src/words_tables.inc` with no format errors.
- Covers in Files are **40 px** (the icon tile's size, x 12, y `(h - 40) / 2`), only through `lib->cover_cached`, never `lib->cover` (no decode of a music file's picture for Files).
- No `lib->file_album` call and no cover bind in a frame where the Files list moved: at rest means `clock_ms() - lib_list_moved_ms >= FILES_REST_MS` (150).
- Lookups per frame: at most `FILES_LOOKUPS` (4) and `FILES_LOOKUP_BUDGET_MS` (8 ms); folder reads at most 1 a frame.
- Files holds at most `FILES_COVERS_MAX` (24) covers at once.
- The switch is `oasis.files_extras`, **true by default**, saved as `files_extras`; toggled by `A_PLAYLIST_FILES` with value `FILES_EXTRAS` (2).
- Pictures are listed whenever `cover_pick >= 0`, whatever the switch says.
- The four new English lines, exactly: `Lyrics and pictures in Files` / `.lrc files and JPEG, PNG and GIF pictures` / `Nothing shown here` / `Lyrics and pictures are hidden. Music settings, Browsing.`
- Decision number D406 (check again on every branch before committing the decision: `git fetch`, then look for the highest `| D` on every ref, as `docs/DECISIONS-ON-BRANCHES.md` says).
- Cue-sheet albums, song titles, `.lrc` moving with its song, and hiding other kinds are **out of scope** (spec, Non-goals).
- The UI check, run from WSL at the repository root: `bash native/rs2ii/tools/asan-check.sh` → its log ends with `OASIS_UI_TEST_OK` and no `ERROR: AddressSanitizer`. Per-task runs may stop at the UI test's result; the full script runs in Task 6.

## Review Focus

1. **A folder read again while covers are held** (a move, a delete, a scan's end, a language change redrawing the page): every held reference must be let go before the arrays are freed, or the cover cache leaks slots until the 96 are gone. Test in Task 3 (`files_covers_held()` back to 0 after a redraw and after leaving Files).
2. **Back's out-of-sight preview of a Files page (D366)** allocating and freeing its own arrays while the page on the screen keeps its own: a swap that misses one array leaves the screen's rows pointing at freed tiles. Test in Task 3.
3. **A miss in the cache followed by a normal request for the same album and size** (Pocket's library rows are also 40 px): the slot must not stay cache-only, or Pocket's rows never get their cover. Test in Task 1 (the demo's slot flag), and the Sonix build in Task 1 compiles the shared path.
4. **The switch off in a folder that has only pictures, while choosing a playlist cover**: the picture must be listed and choosable, not "Nothing shown here". Test in Task 2.
5. **Tick mode started on a page with covers bound, then All and Delete**: covers let go, tick boxes in the icon's place, rows re-read after the delete with no stale tiles. Test in Task 3.

---

### Task 1: The library calls `file_album` and `cover_cached`

**Files:**
- Modify: `native/rs2ii/src/lib.h` (the `Lib` struct, beside `files_root` / `file_play`, and the cover calls)
- Modify: `native/rs2ii/src/lib_sonix.c` (`Cover` struct, `cover_thread`, a new `cover_cached`, a new `file_album`, the `Lib` table)
- Modify: `native/rs2ii/src/lib_demo.c` (both calls, counters for the tests, the `Lib` table)
- Test: `native/rs2ii/src/ui.c` (test section, after D371's Files checks, before D321's "Into the card's own folders")

**Interfaces:**
- Produces:
  - `int (*file_album)(const char *path);` — the album a card path is filed under in the music library, -1 when not known. Never reads the file.
  - `const lv_image_dsc_t *(*cover_cached)(int album, int size);` — as `cover`, counted and let go with `cover_release`, but made from the card's cache alone (`cover_from_cache`). A miss is not a failure: `cover_none` stays false, the slot stops being queued, and the miss does **not** set `lib_covers_changed`.
  - In `lib_demo.c`: `int lib_demo_file_album_calls;` (counts `file_album` calls), `int lib_demo_uncached_album = -1;` (`cover_cached` returns NULL for it, `cover_none` false).
  - Demo mapping: a path under `demo_files_root` ending in `/Album/<name>` with an audio extension → album 0; `/Many/NNN.<ext>` → album `(NNN / 20) % ALBUM_COUNT`; `/Covers/<folder>/<name>`: folder `One` → album 1, folder `Mixed` → album 2 for names starting `a`, album 3 otherwise; anything else, and any non-audio name, → -1. Audio is `files_kind(name) == FILE_AUDIO`.

- [ ] **Step 1: Write the failing test** (in `ui.c`'s test section, in the D82 Files block after D371's)

```c
/* D406: a file's album, and a cover from the cache alone */
{
    char p[600];
    snprintf(p, sizeof(p), "%s/Album/01 Song.flac", demo_files_root);
    assert(lib->file_album(p) == 0);
    snprintf(p, sizeof(p), "%s/Album/liner.txt", demo_files_root);
    assert(lib->file_album(p) == -1);
    snprintf(p, sizeof(p), "%s/Many/045.flac", demo_files_root);
    assert(lib->file_album(p) == 2);
    snprintf(p, sizeof(p), "%s/Podcast/Show/ep.mp3", demo_files_root);
    assert(lib->file_album(p) == -1);
    assert(lib->cover_cached(0, 40) != NULL);
    lib_demo_uncached_album = 1;
    assert(lib->cover_cached(1, 40) == NULL && !lib->cover_none(1, 40));
    lib->cover_release(1, 40);
    lib_demo_uncached_album = -1;
    assert(lib->cover_cached(1, 40) != NULL); /* the cache has it now */
    lib->cover_release(1, 40);
    lib->cover_release(0, 40);
}
```

- [ ] **Step 2: Run the UI check to see it fail**

Run (WSL, repository root): `bash native/rs2ii/tools/asan-check.sh`
Expected: compile error, `file_album` / `cover_cached` not members of the library.

- [ ] **Step 3: Add both members to `lib.h`** with the comments in Interfaces, `file_album` after `file_picture`, `cover_cached` after `cover_none`. Declare `extern int lib_demo_file_album_calls, lib_demo_uncached_album;` beside `lib_demo_late_album`.

- [ ] **Step 4: Implement them in `lib_demo.c`** as Interfaces says; `cover_cached` returns `cover(album, size)` unless `album == lib_demo_uncached_album`. Add both to the `Lib` table.

- [ ] **Step 5: Run the UI check**

Run: `bash native/rs2ii/tools/asan-check.sh`
Expected: `OASIS_UI_TEST_OK`, no AddressSanitizer error.

- [ ] **Step 6: Implement them in `lib_sonix.c`**
  - `file_album`: a row already interned in `tracks_table` for this path answers with `track_album(id)` (look it up without interning; add a lookup-only helper beside `intern` if there is none). Otherwise `library_track_album_value(path, value, sizeof(value))`, counted in `perf.albums` / `perf.album_us`, then `album_id(value, path, NULL)` when found and not empty; else -1. Paths containing `?track=` return -1.
  - `Cover` gains `bool cache_only, missed;`. `cover_cached` is `cover()` with the slot marked `cache_only` when it is new or `missed`; a missed slot asked again is queued again. `cover()` on a slot clears `cache_only` and `missed` (and queues it if not ready), so a normal request always gets the decode path back.
  - In `cover_thread`, a `cache_only` slot (moving or not) uses `cover_from_cache(path, size, &image)` alone, outside `decode_lock`. On a miss: `queued = false`, `missed = true`, not `failed`, and `lib_covers_changed` / `covers_ready` are **not** signalled for it.
  - Add both to the `Lib` table.

- [ ] **Step 7: Build the RS2 II program against Sonix** (WSL, as `docs/BUILD-AND-TEST.md`):

```bash
make -C native/rs2ii -f Makefile.sonix -j SONIX=/root/oasis-build/sonix/sonix-player \
     TOOLS=/root/sonix-rs2ii/sonix-player OUT=/root/oasis-build/out-files-covers
```
Expected: links with no warnings in `lib_sonix.c`; the glibc check passes.

- [ ] **Step 8: Commit**

```bash
git add native/rs2ii/src/lib.h native/rs2ii/src/lib_sonix.c native/rs2ii/src/lib_demo.c native/rs2ii/src/ui.c
git commit -m "Library: a file's album and a cover from the cache alone (D406)"
```

---

### Task 2: The switch for lyrics and pictures

**Files:**
- Modify: `native/rs2ii/src/model.h` (`bool files_extras;` after `files_own`), `model.c` (default true), `prefs.c` (save and read `files_extras`, both tables beside `files_own`)
- Modify: `native/rs2ii/src/ui.c` (`FILES_EXTRAS`, the settings row, `A_PLAYLIST_FILES`, `files_page`'s filter and empty note)
- Modify: `native/rs2ii/lang/strings.txt` and the 11 `lang/<code>.txt`; regenerate `src/words_tables.inc`
- Test: `native/rs2ii/src/ui.c` (test section, after Task 1's block)

**Interfaces:**
- Produces: `oasis.files_extras` (bool, default true); `#define FILES_EXTRAS 2`; `static void files_hide_extras(FileList *list)` in `ui.c` beside `files_hide_own`, which drops non-folder entries whose `files_kind` is `FILE_IMAGE` (unless `cover_pick >= 0`) or whose name ends in `.lrc` (case ignored), freeing names as `files_hide_own` does; `int hidden` returned (how many it dropped).

- [ ] **Step 1: Write the failing test.** Before it, the test writes `Album/song.lrc` (1 byte) and makes `Pics/` with `Pics/only.jpg` (1 byte) under `demo_files_root`; after it, it removes both.

```c
/* D406: lyrics and pictures in Files */
assert(oasis.files_extras); /* on unless changed */
action(A_NAV, NAV_FILES); /* the card's top, then Album */
/* ... open Album as the D82 block does ... */
assert(find_text(root, "cover.jpg") && find_text(root, "song.lrc"));
action(A_PLAYLIST_FILES, FILES_EXTRAS);
oasis_update(38);
assert(!oasis.files_extras && !find_text(root, "cover.jpg") && !find_text(root, "song.lrc") &&
       find_text(root, "01 Song.flac") && find_text(root, "liner.txt"));
/* Pics: only a picture */
/* ... back, open Pics ... */
assert(find_text(root, "Nothing shown here") && find_text(root, "Lyrics and pictures are hidden. Music settings, Browsing."));
/* choosing a playlist cover: the picture is listed and can be taken */
/* ... start cover_pick as D267's test does, walk to Pics ... */
assert(cover_pick >= 0 && find_text(root, "only.jpg") && !find_text(root, "Nothing shown here"));
/* ... cancel the pick ... */
/* the setting is kept, and a file without it reads as on */
static char kept_extras[16384];
prefs_write(&oasis, kept_extras, sizeof(kept_extras));
Model read_back;
model_init(&read_back);
prefs_read(&read_back, kept_extras);
assert(!read_back.files_extras);
model_init(&read_back);
prefs_read(&read_back, "version=1\n");
assert(read_back.files_extras);
action(A_PLAYLIST_FILES, FILES_EXTRAS);
assert(oasis.files_extras);
/* Music settings shows the row under Oasis's folders in Files */
/* ... navigate to Music settings, assert(find_text(root, "Lyrics and pictures in Files")) ... */
```
The `/* ... */` lines follow the D82, D267 and D371 blocks' own navigation, which this block sits beside; the assertions are the task's.

- [ ] **Step 2: Run the UI check to see it fail**

Run: `bash native/rs2ii/tools/asan-check.sh`
Expected: compile error on `files_extras` / `FILES_EXTRAS`.

- [ ] **Step 3: Model and preferences.** `model.h` field with comment `/* lyrics and pictures listed in Files (D406) */`; `model.c` sets it true beside `m->playlist_files = true`; `prefs.c` adds `{"files_extras", m->files_extras}` and the read entry beside `files_own`'s. A settings file without the key keeps the default.

- [ ] **Step 4: The settings row and the action.** Directly after D371's row in Music settings' Browsing group: `grow(&g, IC_PICTURE, T("Lyrics and pictures in Files"), T(".lrc files and JPEG, PNG and GIF pictures"), END_SWITCH, oasis.files_extras, NULL, A_PLAYLIST_FILES, FILES_EXTRAS); /* D406 */`. In `A_PLAYLIST_FILES`, `v == FILES_EXTRAS` flips `oasis.files_extras` and breaks, beside `FILES_OWN`. Extend the comment on `A_PLAYLIST_FILES` in the action enum with `FILES_EXTRAS: lyrics and pictures (D406)`.

- [ ] **Step 5: The filter and the empty note in `files_page`.** After D371's `files_hide_own` line: `int hidden = oasis.files_extras ? 0 : files_hide_extras(&files_list);`. In the `!files_list.count` branch, when `read && hidden`, the label says `T("Nothing shown here")` and a `note(T("Lyrics and pictures are hidden. Music settings, Browsing."), <y under the label>)` follows; otherwise as today. Pictures stay while `cover_pick >= 0` (inside `files_hide_extras`).

- [ ] **Step 6: Words.** Run `python native/rs2ii/tools/words-extract.py`; expect exactly the four new lines appended to `strings.txt`. Add each line number to all 11 language files with a translation (machine-written, as D119 records), then `python native/rs2ii/tools/words-gen.py`.
Expected: words-extract adds 4 lines; words-gen reports no format errors.

- [ ] **Step 7: Run the UI check**

Run: `bash native/rs2ii/tools/asan-check.sh`
Expected: `OASIS_UI_TEST_OK`; with `OASIS_TEST_ALL_WORDS=1` (the script sets it) no label cut on Files or Music settings in any language.

- [ ] **Step 8: Commit**

```bash
git add native/rs2ii/src/model.h native/rs2ii/src/model.c native/rs2ii/src/prefs.c native/rs2ii/src/ui.c native/rs2ii/src/words_tables.inc native/rs2ii/lang
git commit -m "Files: a switch for lyrics and pictures, on unless changed (D406)"
```

---

### Task 3: Covers on song rows

**Files:**
- Modify: `native/rs2ii/src/ui.c` (Files' state beside `files_group`; `files_row`; `files_page`; `files_scrolled`; the main loop's covers block in `oasis_update`; `build_screen`'s release beside `rows_release()`; the Back preview's save and restore beside `kept_files`)
- Test: `native/rs2ii/src/ui.c` (test section, after Task 2's block)

**Interfaces:**
- Consumes: `lib->file_album`, `lib->cover_cached`, `lib->cover_release`, `lib->cover_none` (Task 1); `lib_demo_file_album_calls`, `lib_demo_uncached_album`.
- Produces (used by Task 4):
  - `#define FILES_ALBUM_UNKNOWN (-2)`, `FILES_REST_MS 150`, `FILES_LOOKUPS 4`, `FILES_LOOKUP_BUDGET_MS 8`, `FILES_COVERS_MAX 24`, `FILES_COVER_RETRY_MS 5000`.
  - `typedef struct { int count; int *album; lv_obj_t **row; lv_obj_t **tile; bool *held; int held_n; } FilesArt;` and `static FilesArt files_art;` — per row of `files_list`, allocated in `files_page` with the list.
  - `static void files_art_free(FilesArt *a);` — lets every held cover go, frees the arrays, zeroes the struct.
  - `static bool files_row_near(int i);` — the row's top within one body height above the scroll position to one body height below the screen's foot.
  - `static void files_cover_bind(int i);` / `static void files_cover_drop(int i);` — hold and show, or let go and hide, row i's cover; bind does nothing past `FILES_COVERS_MAX` held.
  - `static void files_covers_rest(uint32_t now);` — the at-rest work, called each frame from `oasis_update`.
  - `static int files_covers_held(void);` — `files_art.held_n`, for the tests.

- [ ] **Step 1: Write the failing tests.** Fixture made in the block: nothing new (`Album` and `Many` exist). Settle helper: `for (int t = 0; t < 10; t++) { lib_list_moved_ms = clock_ms() - 1000; oasis_update(38); }`.

```c
/* D406: covers on song rows */
/* ... open Album ... */
settle();
int song = /* index of "01 Song.flac" in files_list */;
int text = /* index of "liner.txt" */;
assert(files_art.album[song] == 0 && files_art.held[song] && !lv_obj_has_flag(files_art.tile[song], LV_OBJ_FLAG_HIDDEN));
assert(files_art.album[text] == -1 && !files_art.held[text]);
assert(lv_obj_get_width(files_art.tile[song]) == 40 && lv_obj_get_height(files_art.row[song]) == 76);
/* no lookups in a moving frame */
int calls = lib_demo_file_album_calls;
lv_obj_scroll_by(body, 0, -10, LV_ANIM_OFF); /* stamps lib_list_moved_ms through files_scrolled */
oasis_update(38);
assert(lib_demo_file_album_calls == calls);
/* a miss in the cache keeps the icon and is not "no cover" */
/* ... back, set lib_demo_uncached_album = 0, open Album again, settle ... */
assert(files_art.album[song] == 0 && lv_obj_has_flag(files_art.tile[song], LV_OBJ_FLAG_HIDDEN) && !lib->cover_none(0, 40));
lib_demo_uncached_album = -1;
/* ... advance clock_ms past FILES_COVER_RETRY_MS as other timed tests do, settle ... */
assert(!lv_obj_has_flag(files_art.tile[song], LV_OBJ_FLAG_HIDDEN));
/* Many: the window */
/* ... open Many, scroll to the foot (lv_obj_scroll_to_y(body, LV_COORD_MAX)), files_fill() via settle ... */
assert(files_covers_held() > 0 && files_covers_held() <= FILES_COVERS_MAX && !files_art.held[0]);
calls = lib_demo_file_album_calls;
/* ... scroll to the top, settle ... */
assert(files_art.held[0] && lib_demo_file_album_calls == calls); /* bound again, no new lookups */
/* tick mode */
lv_obj_send_event(files_art.row[0], LV_EVENT_LONG_PRESSED, NULL);
oasis_update(38);
assert(files_ticking() && files_covers_held() == 0);
/* ... All, then the bar's close ... */
settle();
assert(!files_ticking() && files_art.held[0]);
/* Back's preview leaves the page as it was */
int held = files_covers_held();
FilesArt before = files_art;
/* ... draw the preview as the D366 test does ... */
assert(files_art.album == before.album && files_art.tile == before.tile && files_covers_held() == held);
/* leaving Files lets everything go */
action(A_NAV, NAV_HOME);
oasis_update(38);
assert(files_covers_held() == 0 && files_art.count == 0);
```

- [ ] **Step 2: Run the UI check to see it fail**

Run: `bash native/rs2ii/tools/asan-check.sh`
Expected: compile error on `files_art` / `files_covers_held`.

- [ ] **Step 3: State and lifetime.** Add `FilesArt` and the constants beside `files_group`. `files_page` calls `files_art_free(&files_art)` before `files_free(&files_list)` and allocates the arrays (`count = files_list.count`, `album[]` filled with `FILES_ALBUM_UNKNOWN`) after the list is read and filtered; on allocation failure Files runs as today, with no covers. Every drawing of the page starts the albums afresh (a redraw for tick mode or a language looks them up again at rest; a few milliseconds, and never stale after a scan). `build_screen` calls `files_art_free(&files_art)` beside `rows_release()` when the page being built is not the same Files folder. The Back preview saves `files_art`, zeroes it before drawing, then `files_art_free`s the preview's and puts the saved one back, beside `kept_files` / `kept_group`.

- [ ] **Step 4: Rows.** In `files_row`, keep `files_art.row[i] = row` and, for a file that is audio and not while ticking, add a hidden 40×40 `lv_image` at x 12, y `(lv_obj_get_height(row) - 40) / 2` (the row's height after `grow` has sized it), not clickable, `files_art.tile[i]`. Folder rows get a tile too (Task 4 binds them); nothing is bound in `files_row`.

- [ ] **Step 5: Scroll stamping.** `files_scrolled` stamps `lib_list_moved_ms` and `lib_list_fast_ms` exactly as `rows_scrolled` does (same speed rule with `LIB_LIST_FAST_PX_S`), then `files_fill()`.

- [ ] **Step 6: Bind and drop.** `files_cover_bind(i)`: if not held, `held_n < FILES_COVERS_MAX`, the tile exists and `album[i] >= 0`, call `lib->cover_cached(album[i], 40)`; keep the reference (`held[i] = true`, `held_n++`); if it returned an image, `lv_image_set_src` and unhide the tile. `files_cover_drop(i)`: if held, `cover_release`, hide the tile, `held[i] = false`, `held_n--`. `files_art_free` drops every held one first.

- [ ] **Step 7: At rest.** `files_covers_rest(now)` returns at once unless `route.page == FILES`, `files_art.count`, `!files_ticking()`, `!drawing_preview` and `now - lib_list_moved_ms >= FILES_REST_MS`. Then, in order:
  1. Drop every held row that is not `files_row_near`.
  2. Look up `album[i]` for built audio rows still `FILES_ALBUM_UNKNOWN` and near, nearest the screen first (`folder/name` path as `files_row` builds it), at most `FILES_LOOKUPS` and until `FILES_LOOKUP_BUDGET_MS` is spent (`clock_ms()`).
  3. Bind near rows with an album and no reference held.
  4. For held rows whose tile is still hidden: when `lib_covers_changed` was seen this frame, or `FILES_COVER_RETRY_MS` has passed since the last retry, release and ask again (`cover_cached`), unhiding on an image. A row whose `lib->cover_none(album, 40)` is true is dropped and its album set to -1, keeping its icon for good.
  Call it from `oasis_update` right after the `lib_covers_changed` block (pass whether that block fired). Mark the frame for redraw when a tile was shown or hidden.

- [ ] **Step 8: Run the UI check**

Run: `bash native/rs2ii/tools/asan-check.sh`
Expected: `OASIS_UI_TEST_OK`, no AddressSanitizer error, and D82's, D229's, D358's and D371's Files checks unchanged and passing.

- [ ] **Step 9: Commit**

```bash
git add native/rs2ii/src/ui.c
git commit -m "Files: album covers on song rows, at rest and near the screen (D406)"
```

---

### Task 4: Covers on album folders

**Files:**
- Modify: `native/rs2ii/src/ui.c` (`files_covers_rest`; a new `files_folder_album`)
- Test: `native/rs2ii/src/ui.c` (test section, after Task 3's block)

**Interfaces:**
- Consumes: Task 3's `FilesArt`, `files_cover_bind`, `files_row_near`, constants; `files_read`, `files_free`, `files_kind` (`files.h`); `lib->file_album`.
- Produces: `static int files_folder_album(const char *folder);` — `files_read(folder)`, the first and last entries with `files_kind == FILE_AUDIO` in that list's order; both looked up; their album when equal and >= 0, else -1. A folder with one audio file: that file's album. No audio: -1. The list is freed before returning.

- [ ] **Step 1: Write the failing test.** Fixture made in the block: `Covers/One/a.flac`, `Covers/One/b.flac` (album 1 by the demo's map); `Covers/Mixed/a.flac`, `Covers/Mixed/b.flac` (albums 2 and 3); `Covers/Artist/Inner/` (folders only).

```c
/* D406: a folder that is one album */
/* ... open Covers, settle ... */
int one = /* index of "One" */, mixed = /* index of "Mixed" */, artist = /* index of "Artist" */;
assert(files_art.album[one] == 1 && files_art.held[one] && !lv_obj_has_flag(files_art.tile[one], LV_OBJ_FLAG_HIDDEN));
assert(files_art.album[mixed] == -1 && !files_art.held[mixed]);
assert(files_art.album[artist] == -1 && !files_art.held[artist]);
assert(lv_obj_get_height(files_art.row[one]) == 64); /* a folder's row, unchanged */
/* not while a move is choosing its folder (the spec's builder's call, taken: icons there) */
/* ... start a move of a file as D229's test does, open Covers, settle ... */
assert(files_moving_shown() && !files_art.held[one]);
/* ... cancel the move; remove the fixture ... */
```

- [ ] **Step 2: Run the UI check to see it fail**

Run: `bash native/rs2ii/tools/asan-check.sh`
Expected: the `files_art.album[one] == 1` assertion fails.

- [ ] **Step 3: Implement `files_folder_album`** as Interfaces says, with the path built as `files_open` builds a subfolder's.

- [ ] **Step 4: Folders in `files_covers_rest`.** After step 2's song lookups, when nothing in the frame's lookup budget is left waiting for a song row, look up at most one near folder row still `FILES_ALBUM_UNKNOWN` with `files_folder_album`. Folder rows bind and drop as song rows do. Skip folders entirely (no lookup, no bind) while `files_moving_shown()`.

- [ ] **Step 5: Run the UI check**

Run: `bash native/rs2ii/tools/asan-check.sh`
Expected: `OASIS_UI_TEST_OK`.

- [ ] **Step 6: Commit**

```bash
git add native/rs2ii/src/ui.c
git commit -m "Files: an album folder shows its album's cover (D406)"
```

---

### Task 5: Narrow screens, captures and the record

**Files:**
- Modify: `docs/DECISIONS.md` (D406 row), `docs/FEATURES.md` (Files entry), `docs/TEST-HISTORY.md` (the PC results)
- Test: the existing page passes at 360 and 320 and the captures

- [ ] **Step 1: Add captures** in Task 3's and Task 2's blocks: `capture("files-covers.ppm")` on Album after it settles, `capture("files-hidden.ppm")` on Pics with the switch off.

- [ ] **Step 2: Run the full check against `main` and this branch.**
Run: `bash native/rs2ii/tools/asan-check.sh` on this branch, and on a checkout of `main` into a scratch folder with the same script.
Expected: this branch `OASIS_UI_TEST_OK`; the 360 and 320 passes' cut labels on Files and Music settings are the same as `main`'s (no new cuts).

- [ ] **Step 3: Record D406.** Fetch, check the highest decision on every ref, then add the row: what was built (spec's Goals, the library calls, the window and limits, the folder rule, the switch on by default because a file manager that hides files is not one, D82, D371; pictures listed while choosing a picture), and, in the reason column, issue 16, the user's reply there, their choices of 2026-12-16 (lyrics and pictures; icons for cue-sheet albums), the PC results from Step 2, and "Not yet timed on a player". Add the Files lines to `FEATURES.md` and the run to `TEST-HISTORY.md`.

- [ ] **Step 4: Commit**

```bash
git add docs/DECISIONS.md docs/FEATURES.md docs/TEST-HISTORY.md native/rs2ii/src/ui.c
git commit -m "Record D406: covers in Files and the lyrics-and-pictures switch"
```

---

### Task 6: The device build and its checks (a trial only at the user's word)

- [ ] **Step 1: Build the RS2 II program** with Task 1 Step 7's command, copy `OUT/oasis-ui` to `native/rs2ii/build/sonix/`.

- [ ] **Step 2: Exact-binary checks.**
Run (PowerShell, `native/rs2ii`): `python session.py check`
Expected: passes for this exact binary.

- [ ] **Step 3: Stop and ask the user** for a dev session (`python session.py start --ready`, fingers off the screen during startup). In it: a music folder, a large album folder and `Many`-like folder scrolled fast and slow; read `OASIS_PAGE_TIMES` / perf lines for the slowest Files frame, lookups and covers per rest. Nothing is installed or flashed.

- [ ] **Step 4: Record the trial** in D406's reason column and `TEST-HISTORY.md`, replacing "Not yet timed on a player". If Files' frames come late, stop and tell the user: the worker-thread approach (spec, approach C) is a plan of its own.

- [ ] **Step 5: Commit** the record: `git commit -m "D406: the RS2 II trial" -- docs/DECISIONS.md docs/TEST-HISTORY.md`
