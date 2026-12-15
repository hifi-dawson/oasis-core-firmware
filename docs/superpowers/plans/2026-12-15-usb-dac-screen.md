# USB DAC screen Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Grow the USB DAC page (`SET_DAC`) into a screen with the stream's rate and PCM or DSD, plus filter, gain and Darwin shortcuts, that takes Now Playing's place while DAC mode is on.

**Architecture:** All in `native/rs2ii/src/ui.c`. One rule in `render()` turns a `PLAYER` route into `SET_DAC` while `dac_on()`, so every way to Now Playing (navigate, Back, the rise gesture, the quick tile) lands on the screen. `dac_page()` gains the shortcuts, chosen by `darwin_board()` / `dac_board()`. `bottom()` and `player_card()` get DAC versions.

**Tech Stack:** C11, LVGL 9, the offscreen test in `ui.c` (`oasis_offscreen_test`), `tools/asan-check.sh` in WSL, `tools/words-extract.py` and `tools/words-gen.py`.

**Spec:** `docs/superpowers/specs/2026-12-15-usb-dac-screen-design.md`

## Global Constraints

- The screen states only what `OasisDac` reports: the state, `rate`, and `dsd`. No bit depth, no DoP.
- Shortcuts follow the board, never the screen size: Darwin's rows where `darwin_board()`, the converter's where `dac_board()`, nothing where neither.
- The M1 Plus (`no_dac_mode`) never sees any of it: `oasis_dac_get` is NULL there, so `dac_on()` is false.
- The demo still says "The demo cannot be a USB DAC; a session on the player can." when `oasis_dac_set`/`oasis_dac_get` are NULL.
- Once the user leaves the screen, nothing brings it back by itself: the rate changing or the computer starting does not navigate.
- Reduced motion: no new animation; the screen opens by `navigate()`.
- New words go through `tools/words-extract.py` (appended, nothing moves) and get a line in all 11 `lang/<code>.txt`.
- Build only with the documented commands. Nothing is installed on a player.

## Review Focus

- DAC mode turned on from the pull-down while Now Playing is open: Back from the screen must not land on a stale Now Playing; the `PLAYER` entry in history renders as the screen. Test in Task 1.
- DAC mode stops while the user is on the screen: the screen stays, shows "Off" and Start, and the mini-player comes back with the track. Test in Task 1.
- DAC mode failing (`error` set): the screen says "DAC mode did not start", the mini-player says "Failed", shortcuts still shown. Test in Task 3.
- Pocket and the 320 compact layout: the shortcuts and the mini-player's DAC version fit without cut words in every language. Covered by the words pass in Task 4.
- A track started while DAC mode is on: the backend refuses (`dac_owns_output`), the code breaks before `navigate(PLAYER)`; the redirect must not hide that refusal. No change needed; a tap on a track in the test should leave the route unchanged. Test in Task 1.

---

### Task 1: The screen takes Now Playing's place

**Files:**
- Modify: `native/rs2ii/src/ui.c`: `render()` (line ~12896), `bar_on_page()` (~2841), the rise start (~15390), `case A_DAC:` (~14065), the D56 test block (~23263)

**Interfaces:**
- Produces: `static bool dac_on(void)` (exists, line ~5325) is the one test of "DAC mode on" everywhere; it must be declared before `bar_on_page()` (add a prototype near the top if needed).

- [ ] **Step 1: Write the failing test**, in the D56 block after `assert(find_text(root, "Playing from the computer") && find_text(root, "44.1 kHz"));`:

```c
/* The screen takes Now Playing's place while DAC mode is on (D395). */
action(A_NAV, 100);
oasis_update(38);
assert(route.page == SET_DAC);
action(A_HOME, 0);
oasis_update(38);
action(A_QUICK, QUICK_NOW_PLAYING);
oasis_update(38);
assert(route.page == SET_DAC && !mini_bar); /* no mini-player over the screen itself */
/* Now Playing open as DAC mode comes on from the pull-down: the screen, and Back never a stale Now Playing. */
tap_text("Stop DAC mode");
action(A_HOME, 0);
navigate(PLAYER, 0);
oasis_update(38);
assert(route.page == PLAYER);
action(A_DAC, 1);
oasis_update(38);
assert(fake_dac.active && route.page == SET_DAC && modal == NONE);
action(A_BACK, 0);
oasis_update(38);
assert(route.page != PLAYER);
/* DAC mode stopping on the screen: it stays, Off and Start. */
action(A_NAV, 100);
oasis_update(38);
tap_text("Stop DAC mode");
oasis_update(38);
assert(route.page == SET_DAC && find_text(root, "Off") && find_text(root, "Start DAC mode"));
action(A_NAV, 100);
oasis_update(38);
assert(route.page == PLAYER);
/* The rate changing does not bring the screen back once left. */
action(A_DAC, 1);
action(A_HOME, 0);
fake_dac.streaming = true;
fake_dac.rate = 192000;
oasis_update(38);
assert(route.page == HOME);
fake_dac_set(false);
fake_dac.streaming = false;
```

(The demo's `play_list` does not refuse in DAC mode; the "track tapped" case is the session's `dac_owns_output()`, so here it is only a comment, and the real check is that `A_PLAY_FROM`'s `if (!ok) break;` precedes `navigate(PLAYER)`, which it does.)

- [ ] **Step 2: Run it to verify it fails**

Run in WSL: `bash native/rs2ii/tools/asan-check.sh /root/oasis-build/sonix-filter-hold/sonix-player /root/oasis-build/asan-dacscreen`
Expected: an assertion failure at `assert(route.page == SET_DAC)`, no `OASIS_UI_TEST_OK`.

- [ ] **Step 3: Implement**
- In `render()`, first thing: `if (route.page == PLAYER && dac_on()) route = (Route){SET_DAC, -1, 0, 0, 0};`
- `bar_on_page(int page)`: also false when `page == SET_DAC && dac_on()`.
- The rise start (`rise_candidate = ...` where `rise_up = route.page != PLAYER`): no rise when `route.page == SET_DAC && dac_on()`. The rise from other pages stays: its commit is `action(A_NAV, 100)`, which the render rule turns into the screen; `snapshot_route((Route){PLAYER, ...})` renders through `render()` and so pictures the screen.
- `case A_DAC:` when `v != 0`, the set succeeds, and `route.page != SET_DAC`: `modal = NONE; navigate(SET_DAC, 0);`. When `route.page == PLAYER`, replace the route rather than push it (`route = (Route){SET_DAC, -1, 0, 0, 0}; pending = true;`), so Back does not return to Now Playing.

- [ ] **Step 4: Run it to verify it passes**

Same command. Expected: `OASIS_UI_TEST_OK` and `OASIS_GESTURES_OK` in the output, no `AddressSanitizer` report.

- [ ] **Step 5: Commit**

```bash
git add native/rs2ii/src/ui.c
git commit -m "USB DAC: its screen in Now Playing's place while DAC mode is on"
```

### Task 2: The screen's shortcuts and format

**Files:**
- Modify: `native/rs2ii/src/ui.c`: `dac_page()` (~5352), the D56 test block, the R1 block (`demo_as_r1 = true`, ~27218)

**Interfaces:**
- Consumes: Task 1's routing.
- Produces: `static void dac_format_words(const OasisDac *d, char *out, size_t size)`: `dac_words()` plus ` · PCM` for PCM, via `T("%s · PCM")`; DSD unchanged ("DSD, %d Hz").

- [ ] **Step 1: Write the failing tests**
- D56 block (the demo is the RS2 II, Darwin), with DAC mode on and streaming at 44100:

```c
assert(find_text(root, "44.1 kHz · PCM"));
assert(find_text(root, "Filter") && find_text(root, "GAIN") && find_text(root, "Mid") && find_text(root, "Darwin"));
tap_text("Filter");
oasis_update(38);
assert(route.page == FILTERS);
action(A_BACK, 0);
tap_text("Darwin");
oasis_update(38);
assert(route.page == DARWIN);
action(A_BACK, 0);
DarwinState dw;
lib->darwin(&dw);
int kept_gain = dw.gain;
tap_text("High");
lib->darwin(&dw);
assert(dw.gain == 2);
action(A_GAIN, kept_gain);
fake_dac.dsd = true;
fake_dac.rate = 2822400;
oasis_update(38);
assert(find_text(root, "DSD, 2822400 Hz"));
fake_dac.dsd = false;
```

- Shortcuts while off: with `fake_dac_set(false)`, the page still shows "Filter" and "Darwin".
- R1 block: with `oasis_dac_set = fake_dac_set; oasis_dac_get = fake_dac_get; fake_dac_set(true);`, `navigate(SET_DAC, 0)`, then `find_text(root, "Filter") && find_text(root, "Low") && find_text(root, "High") && !find_text(root, "Mid") && !find_text(root, "Darwin")`; `tap_text("Filter")` gives `route.page == CONVERTER_PAGE`; `tap_text("High")` sets `DacState.high_gain`; put both pointers back to what they were.

- [ ] **Step 2: Run asan-check (as Task 1). Expected: fails at the first new assert.**

- [ ] **Step 3: Implement in `dac_page()`**, below the state card and above Start/Stop:
- The rate line uses `dac_format_words()`.
- Darwin board: a group with `grow(&g, NO_ICON, T("Filter"), <filter_parts name>, END_VALUE, ..., A_FILTERS, 0)`, then `section(T("GAIN"))` and `pills(..., GAIN_NAMES, DARWIN_GAINS, d.gain, A_GAIN)`, then a group with `grow(&g, TILE_DARWIN, T("Darwin"), NULL, END_CHEVRON, ..., A_DARWIN, 0)`.
- Converter (`dac_board()`): `T("Filter")` with `dac_filter_name()`, `A_DARWIN` (which opens `CONVERTER_PAGE`), then `section(T("GAIN"))` and `pills(..., DAC_GAINS, 2, high_gain, A_CONV_GAIN)`. No Darwin row.
- Neither: nothing.
- The Start/Stop button and its note move down below them. Positions follow the page's `432 - WD` grid.

- [ ] **Step 4: Run asan-check. Expected: `OASIS_UI_TEST_OK`, no AddressSanitizer report.**

- [ ] **Step 5: Commit** `"USB DAC: the screen's filter, gain and Darwin, by board"`

### Task 3: The mini-player and the Home card in DAC mode

**Files:**
- Modify: `native/rs2ii/src/ui.c`: `bottom()` (~2856), `player_card()` (~2794), the D56 test block

**Interfaces:**
- Consumes: `dac_state_words()` (exists) for the second line; `dac_on()`.

- [ ] **Step 1: Write the failing test**, in the D56 block, DAC mode on, streaming 96000, `oasis.bottom_player = oasis.home_player = true`, on `HOME`:

```c
assert(mini_bar && find_text(mini_bar, "USB DAC") && find_text(mini_bar, "96 kHz"));
assert(!mini_track && !mini_fill); /* no progress line, no transport */
assert(!find_text(root, "NOW PLAYING")); /* the card is the DAC's */
fake_dac.error[0] = 'x';
oasis_update(38);
assert(find_text(mini_bar, "Failed"));
fake_dac.error[0] = 0;
fake_dac_set(false);
oasis_update(38);
assert(!find_text(mini_bar, "USB DAC")); /* the track's again */
```

Also the tap: `action(A_NAV, 100)` from the card's button gives `route.page == SET_DAC` (already true by Task 1; here check the card's button carries `A_NAV, 100` by tapping `find_text(root, "USB DAC")` in the card).

- [ ] **Step 2: Run asan-check. Expected: fails at the first new assert.**

- [ ] **Step 3: Implement**
- `bottom()`: when `dac_on()`, both the Pocket and the regular bar draw the wave mark (`small_icon(open, IC_WAVE, ...)` in the cover's place), `T("USB DAC")` as the title and `dac_state_words()` as the second line; the open button is `A_NAV, 100`, as wide as the bar; no Up next, no play, no progress line (`mini_track = mini_fill = NULL`).
- `player_card()`: when `dac_on()`, one button card (`A_NAV, 100`) the height of the Pocket card (72) at every layout, with the wave mark, `T("USB DAC")` in bold and `dac_state_words()` under it; no transport, no Up next.
- `mini_width()` and the progress updater must cope with `mini_fill == NULL` (check the code that moves `mini_fill`).

- [ ] **Step 4: Run asan-check. Expected: `OASIS_UI_TEST_OK`, no AddressSanitizer report.**

- [ ] **Step 5: Commit** `"USB DAC: the mini-player and Home's card say it"`

### Task 4: Words, the passes, and the full check

**Files:**
- Modify: `native/rs2ii/lang/strings.txt` (by the tool), `native/rs2ii/lang/{zh,cs,de,es,fr,it,ja,nl,pl,pt,ru}.txt`, `native/rs2ii/src/words_tables.inc` (by the tool), `native/rs2ii/src/ui.c`: `words_in_full()` (~18636), `ui_pass()` (~18840), `screen_pass()` (~19188)

- [ ] **Step 1: Add the DAC states to the passes**
- `fake_dac`, `fake_dac_set`, `fake_dac_get` (~18970) move above `words_in_full()`.
- `words_in_full()`: with `oasis_dac_set/get` set to the fakes and `oasis.bottom_player = oasis.home_player = true`, for each of: waiting (`active`), PCM 44100 streaming, DSD 2822400 streaming, failed (`error = "x"`): render `SET_DAC` and `HOME` and `cut += cut_labels(root, where)`. Then put the pointers and the switches back.
- `ui_pass()` and `screen_pass()`: entries `"set-dac-playing"` and `"home-dac"`, shot with the fakes on and streaming at 96000, the pointers put back after.

- [ ] **Step 2: Run** `python3 native/rs2ii/tools/words-extract.py` (in WSL). Expected: `lang/strings.txt` gains `%s · PCM` at the end, and any other new `T()` words; nothing moves.

- [ ] **Step 3: Translate** each new line in all 11 files as `NUMBER=text`, keeping `%s`. "PCM" and "DSD" stay as they are in every language.

- [ ] **Step 4: Run** `python3 native/rs2ii/tools/words-gen.py`. Expected: no "formats differ" line, `src/words_tables.inc` rewritten.

- [ ] **Step 5: Run the full check**: `bash native/rs2ii/tools/asan-check.sh /root/oasis-build/sonix-filter-hold/sonix-player /root/oasis-build/asan-dacscreen`. Expected: `OASIS_UI_TEST_OK`, `OASIS_GESTURES_OK`, every sub-test passing, exit 0, no AddressSanitizer report, and no cut words reported for any language.

- [ ] **Step 6: Commit** `"USB DAC screen: its words in 11 languages, in the passes"`

### Task 5: The player build, and the records

**Files:**
- Modify: `docs/DECISIONS.md`, `docs/FEATURES.md`, `docs/TEST-HISTORY.md`

- [ ] **Step 1: Build the player program** with the documented command, against the pin, into a fresh `OUT`:

```bash
make -C native/rs2ii -f Makefile.sonix -j SONIX=/root/oasis-build/sonix-filter-hold/sonix-player \
     TOOLS=/root/sonix-rs2ii/sonix-player OUT=/root/oasis-build/out-dacscreen
```

Expected: `version: ...+development, program hiby` and the glibc check passing. Not installed; `session.py check` on the RS2 II waits for the user.

- [ ] **Step 2: Claim a D-number.** `git fetch origin`, then the highest `D` on every branch, local and `origin` (`git grep -h -o "| D[0-9]\{3\} |" $(git for-each-ref --format='%(refname)' refs/heads refs/remotes) -- docs/DECISIONS.md docs/DECISIONS-ON-BRANCHES.md | sort -u | tail`), and D393, D394 already taken. Use the next free number (this plan writes D395 in the test comments; change them if it is taken).

- [ ] **Step 3: Record**
- `DECISIONS.md`: a row with the screen, its place over Now Playing, the shortcuts by board, what is shown and not (no bit depth or DoP, why), and the DoP branch as later at the user's word.
- `FEATURES.md`: USB DAC's entry updated.
- `TEST-HISTORY.md`: the asan check's result, and that nothing was tried on a player.

- [ ] **Step 4: Commit** `"USB DAC screen: recorded as D<n>"`
