# Same song check Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every product that adds tracks to playlists asks first when a song is already there from another album.

**Architecture:** One small pure unit per product turns a track into a song key and is proved by one shared list of cases. The add path compares the going tracks' keys with the playlist's, then uses each product's own question.

**Tech Stack:** C# / WinUI, Kotlin / Compose, C / LVGL, Swift / SwiftUI.

**Spec:** `docs/superpowers/specs/2026-12-23-same-song-check-design.md`

## Global Constraints

- Setting: "Same song check", line "When adding to a playlist", choices "Artist" (default) and "Album artist"; beside "Keep M3U files in step".
- No commit, push, pull request, merge or release without the user's word. No tester's name anywhere.
- No test takes the USB DAC (FiiO K11). Nothing here plays sound.
- Branch `claude/same-song-check` in a worktree of its own in oasis-windows, the Launcher and the Mac app; this worktree for the firmware and docs.
- The firmware needs no change in the Sonix fork; if it turns out to, stop and ask.

## Review Focus

- A playlist holding tracks no longer in the library: they are passed over, no crash.
- Kana and other scripts whose marks change the letter ("はは", "ばば"): not the same song.
- A song going in twice by quick double taps on Android: asked or left out, never a crash.
- The playlist deleted or renamed while the question is up: nothing is added elsewhere.
- A name with a quote, `%` or a very long title in the firmware's question: shown whole or cut, never overrun.

## Shared list

`same-song.tsv`: UTF-8, one case a line, `#` a comment, nine tab-separated fields: title, artist, album artist of the track there; the same of the one going in; `same`/`-` by artist; `same`/`-` by album artist; why. Made by Task 1 in `oasis-windows/sync-spec/`, copied to the other two apps' `sync-spec/` and to `native/rs2ii/tests/`.

### Task 1: Windows, the key

**Files:** Create `sync-spec/same-song.tsv`, `src/OasisCore.Core/Model/SameSong.cs`, `src/OasisCore.SelfTest/Tests/SameSongTests.cs`. Modify `src/OasisCore.Core/Model/Prefs.cs`.

**Produces:** `enum SameSongBy { Artist, AlbumArtist }`; `static class SameSong { string WithoutCredits(string); string? Key(string? title, string? artist, string? albumArtist, SameSongBy by); }` (null: never matches); `Prefs.SameSongBy`.

- [ ] Write the list and a test that runs every line both ways round; run it; it fails to build
- [ ] Implement; run `OasisSelfTest --selftest-same-song`; all lines pass

### Task 2: Windows, the add, the question and the setting

**Files:** Modify `LibraryPlaylistEdits.cs`, `AppModel.PlaylistDrawer.cs`, `PlaylistSheets.cs`, `LibrarySettings.cs`, `Checks/PlaylistDrawerCheck.cs`.

**Produces:** `Library.SameSongsIn(IEnumerable<Guid> ids, Guid playlist, SameSongBy by) : List<(Guid Going, Guid There)>`; `PlaylistAdd` gains `Same` (that list, empty by default); `DuplicateChoice.Skip` also leaves out `Same`.

- [ ] Checks: found from another album; not for a version; exact tracks not counted twice; Skip and Add anyway; the notice "1 added, 2 already there"; the five wordings; a track gone from the library; podcasts passed over; 10,000 by 2,000 timed
- [ ] Run, see them fail; implement; run `--selftest-playlist-drawer` and `--selftest-same-song`

### Task 3: Android

**Files:** Create `library/SameSong.kt`, `library/SameSongTest.kt` (test), `sync-spec/same-song.tsv`. Modify `Library.kt`, `Prefs.kt`, `OasisApp.kt`, `ui/Menus.kt`, `SettingsLayout.kt`, `SettingsRows.kt`, `SettingsWords.kt`.

**Produces:** `SameSong.key(title, artist, albumArtist, by): String?`; `SameSong.words(...)`; `Library.sameSongs(playlistId, tracks): AddCheck(fresh, same)`; `Library.addToPlaylist` unchanged.

- [ ] Unit tests for the list and the wordings; fail; implement; pass
- [ ] The question as a sheet; the setting; `gradlew testDebugUnitTest`; tried on the emulator by touch and by wheel

### Task 4: Firmware

**Files:** Create `src/same_song.c/.h`, `tests/same-song-test.c`, `tests/same-song.tsv`. Modify `lib.h`, `lib_sonix.c`, `lib_demo.c`, `ui.c`, `prefs.c`, the 12 languages' words, the Makefiles.

**Produces:** `bool same_song_key(const char *title, const char *artist, const char *album_artist, bool by_album_artist, char *out, size_t size)`.

- [ ] The list as a C test; fail; implement; pass, also under the sanitizers
- [ ] The add's worker looks before it adds and hands the question to the interface; captures at every screen size and language; the documented checks

### Task 5: Mac and iPhone

**Files:** Create `Sources/OasisKit/Model/SameSong.swift`, `sync-spec/same-song.tsv`. Modify `PlaylistDrawerModel.swift`, `Sheets.swift`, `MorePages.swift`, `PlaylistDrawerTest.swift`, the iPhone's `PlaylistPages.swift`, its settings and `SelfTest.swift`.

- [ ] Tests, then code, read against Windows' line by line; the build and test handed to the user's Mac

### Task 6: Docs and hand-over

- [ ] `docs/PARITY.md` (the row, G27), a decision in each repository's log, FEATURES.md, `docs/parity/*.md`, and a hand-over note for the Mac
