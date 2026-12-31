# Japanese keyboard and DAC charging switch: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Two Japanese keyboards (romaji on the letter keys, and a ten-key kana pad) with Search matching hiragana and
katakana, and a switch that stops charging while the player is a USB DAC.

**Architecture:** The keyboards are Oasis's own keys in `ui.c`, driven by the engine's `src/system/input/kana.c`, which
is already linked. Search's fold is one commit in the `the Sonix fork` fork. The charging switch is one more reason for
`charger.c`'s existing stop, with the R3 Pro II's figure in `mp2731_charge.c`, a preference, a row on the USB DAC page
and the status line told of a held charge.

**Tech stack:** C, LVGL as the engine carries it, the self-checks inside `ui.c` (`--offscreen-test`), the C tests under
`native/rs2ii/tools` run by `tools/asan-check.sh` in WSL as root.

**Specs:** `docs/superpowers/specs/2026-12-30-japanese-keyboard-design.md`,
`docs/superpowers/specs/2026-12-30-dac-charge-switch-design.md`.

## Global constraints

- Charging does as HiBy's firmware does, with no margin of Oasis's own: 100 from the cable and 0 into the battery on
  the AXP2101 players; 10,000 µA on the R3 Pro II's MP2731.
- No flash, no visible trial on a player, no release, no push and no pull request without the user's word then.
- The fork's commits go on new branches (`kana-search`, `kana-search-f28`) in `<path>`, never to
  upstream, and are not pushed without the user's word.
- Every page is checked on every player (480x800, 480x720, 360x640, 320x480, 240x320) in 12 languages with Larger text
  and Larger controls off and on, and the pictures of changed pages are looked at.
- English is the key of every word (`T("...")`); new words go at the end of `lang/strings.txt` by
  `tools/words-extract.py`, with a line in each of the 11 language files.
- Decision numbers: D513 (charging in DAC mode), D514 (Japanese keyboard), D515 (kana in Search), after a fetch shows
  them free.
- Docs say plainly that nothing was tried on a player.

## Review focus

1. Leaving DAC mode, pulling the cable or a wall charger going in while the hold is on: charging is back within a
   poll, and the 80 % limit is asserted again. (Task 1)
2. The hold and the heat's stop together: leaving one does not switch charging on while the other still holds.
   (Task 1)
3. A romaji letter still waiting when the keys change, the field is cleared, or the text is at its 60 bytes: nothing
   stale is left, nothing overflows. (Task 4)
4. A slide off a pad key that ends over another key, or at the screen's edge: one kana, no second tap, no Back. (Task 5)
5. A password or an address with a Japanese layout chosen: Latin letters, no kana, no pad. (Tasks 4, 5)

---

### Task 1: The charger holds for DAC mode

**Files:** `native/rs2ii/src/charger.c`, `charger.h`, `mp2731_charge.c`, `mp2731_charge.h`; test
`native/rs2ii/tools/charger-test.c`.

**Interfaces (produced):**

```c
/* charger.h */
void charger_dac_hold(bool hold); /* DAC mode is on and its switch says not to charge; told before each poll */
bool charger_holding(void);       /* a cable in and nothing going in: the heat's stop, or DAC mode's */
bool charger_can_hold(void);      /* after setup: this player's charger can be held for DAC mode */
/* mp2731_charge.h */
void mp2731_charge_poll(ChargeCable cable, bool hold, long long now);
bool mp2731_charge_holding(void);
```

- [ ] Add cases to `charger-test.c` (they fail to compile first, then fail by figure):
  - `dac_hold_on_a_computer`: RS2 II, computer, `charger_dac_hold(true)`, `run(2)`: `input() == 100 && current() == 0
    && !charging() && charger_holding()`; `run(30)`: still off; `charger_dac_hold(false)`, `run(2)`: `500, 500,
    charging(), !charger_holding()`.
  - `dac_hold_cable_not_known`: hold with a cable not yet told apart: held at once; after 20 s as a wall charger:
    `2000, 2000, charging()`.
  - `dac_hold_wall_charger`: hold on a wall charger changes nothing.
  - `dac_hold_unplugged`: hold, cable out: `500, 500`, not holding; cable in again as a computer: held again.
  - `dac_hold_keeps_the_limit`: 80 % limit on and the battery at its hold (as `limit_kept` sets it up), hold on then
    off: the limit's own stop is back (`!charging()`), as after the heat's stop.
  - `dac_hold_and_heat`: hot and held; the hold ends while hot: still off; cooled: on.
  - `dac_hold_r1`: the same first case on the R1's row.
  - `dac_hold_unmanaged`: `charger_setup(root, 0, false, false, NULL)`: `!charger_can_hold()`, nothing written.
  - `level_dac_hold`: R3 Pro II, computer, hold: `get(CABLE) == 10000 && charger_holding()`, the battery's steps not
    followed while held; hold off: `500000`; a wall charger with hold: `2000000`.
  - `heat_stop_holds`: at 50 degrees `charger_holding()` is true.
- [ ] Run `tools/asan-check.sh` up to the charger test (or its gcc line alone): the new cases FAIL.
- [ ] Implement. In `charger_poll`: `bool dac = dac_hold && cable && kind != CHARGE_WALL; bool stop = cable && (heat
  == HOT || dac);`. `charger_dac_hold` clears `polled_at` when the value changes. `charger_can_hold` is `managed ||
  by_level`. In `mp2731_charge.c` a hold that changes counts as a cable that changed; held, the figure is
  `NO_CABLE_UA` and the battery's steps are skipped.
- [ ] Run: `OASIS_CHARGER_TEST_OK` with the new count.
- [ ] Commit.

### Task 2: The switch

**Files:** `src/model.h`, `model.c`, `prefs.c`, `ui.c` (the USB DAC page, the action, the self-checks), `ui.h` or
wherever `oasis_charge_controls` is declared, `session.c`, `settings_map.h`, `settings_words.c`, `settings_find.c`,
`tools/settings-map-test.c`, `lang/*.txt`.

**Interfaces:** consumes Task 1's three functions. Produces `Model.dac_charge` (bool, true as it starts, `dac_charge=`
in prefs), `bool oasis_dac_charge_control` (ui.c), action `A_DAC_CHARGE`, settings key `dac-charge`,
`SetFacts.dac_charge`.

Words: `Charge in DAC mode`; `Off: takes almost nothing from the phone or computer, and plays on its own battery.`;
search words `battery phone drain power`.

- [ ] Self-checks in `ui.c` beside the DAC page's (D397), failing first: with `oasis_dac_charge_control` false the
  page has no "Charge in DAC mode"; true, it has it with its line, on; a tap turns `oasis.dac_charge` off and a
  prefs round trip keeps it; a prefs text without the key reads as on; Settings' search finds it by "battery".
  `settings-map-test.c`: the row is there with `dac_charge` and gone without.
- [ ] Implement the row (a group of one switch between the converter's rows and the button), the action, prefs,
  facts, words and search.
- [ ] `session.c`: after `charger_setup`, `oasis_dac_charge_control = !oasis_device()->no_dac_mode &&
  charger_can_hold()`; in `battery_poll` before `charger_poll`, `charger_dac_hold(usbdac_is_active() &&
  !oasis.dac_charge)`; `done` also where `charger_holding()`. The F28's row has `no_charge_controls` and no
  `charge_wall_ma`, so it has no switch.
- [ ] The 11 languages' lines.
- [ ] Run the offscreen test and the settings and variations passes; look at the DAC page's pictures at each size.
- [ ] Commit.

### Task 3: Kana in Search (the fork)

**Files:** in a WSL clone of `<path>`: `sonix-player/src/system/library/library.c`. In Oasis:
`native/rs2ii/tools/kana-search-test.c`, `tools/asan-check.sh`.

- [ ] `kana-search-test.c`, on the engine's `library.c` and SQLite as `number-order-test.c` is: a made-up library with
  tracks, albums and artists named in hiragana, katakana and both; `library_index_open(..., LIBRARY_FILTER_SEARCH,
  "ひかる", ...)` counts the rows named ヒカル and ひかる alike, and the other way round; ゔ/ヴ and ー are matched as
  written; Latin, Cyrillic and accents as before; two albums named ひかり and ヒカリ are still two albums. Prints
  `OASIS_KANA_SEARCH_OK`.
- [ ] Run it on the pin `a5e4a61`: FAILS on the kana cases.
- [ ] The commit, on `kana-search` from `a5e4a61` and cherry-picked to `kana-search-f28` from `f72c0b4`: a
  `fold_search` over `fold_text` that takes U+30A1 to U+30F6 down by 0x60 and U+30FD, U+30FE to U+309D, U+309E, used
  by `foldcase_sql` and `search_pattern` only. `fold_text` itself, the sort key and the album key are untouched.
- [ ] Run on the new commit: passes. `asan-check.sh` runs it where the checkout has `fold_search`, and says "skipped"
  where not.
- [ ] Commit in both; record both hashes for Task 8.

### Task 4: 日本語 ローマ字

**Files:** `src/model.h` (`KEYBOARD_LAYOUTS` 9), `src/ui.c`, `tools/asan-check.sh` and `tools/settings-list.sh` (add
`$SONIX/src/system/input/kana.c`), `build.py` with `vendor/src/system/input/kana.c`, `kana.h` (copies at the pin, their
hashes in `provenance/dependencies.json`, compared with the engine's by `asan-check.sh`), `docs/THIRD-PARTY.md`.

**Interfaces (produced, in `ui.c`):** `enum { KEYBOARD_ROMAJI = 7, KEYBOARD_KANA = 8 }`; `static bool naming_latin`
(the あ/A key: Latin letters on a Japanese layout); `static kana_t naming_kana`; `naming_key("Mode")`; `KEY_MODE`;
`static bool kana_typing(void)` (a Japanese layout, not Latin, not a password or an address, not the signs' page:
letters go through the engine); `static void kana_settle(void)` (what waits is finished).

- [ ] Self-checks beside the keyboard's (D117), failing first, with the layout at 7:
  - the page lists `日本語 ローマ字` and `日本語 かな`, and prefs keep 7 and 8;
  - keys `k`,`a` give `か`; `s`,`h`,`i` give `し`; `k`,`i`,`t`,`t`,`e` give `きって`; `k`,`o`,`n`,`n`,`i`,`c`,`h`,`i`
    give `こんにちは` less its last (`こんにち`); `n` then Space gives `ん `; `n` then Done leaves `ん`;
  - `k` then Del leaves nothing; `か` then Del leaves nothing;
  - Shift then `k`,`a` gives `カ`, and Shift is still lit; again: `カカ`;
  - `-` from the signs' page gives `ー`;
  - Mode: the key reads `あ`, with Shift `ア`, after Mode `A`; then `k`,`a` gives `ka`, Shift a capital for one letter;
  - 20 kana fill a name and a 21st changes nothing, with no letter left waiting;
  - a network's password and a computer's address: `k`,`a` gives `ka`, and no Mode key shows;
  - the mode key and every letter's key lie inside the panel, none over another, at every player's size.
- [ ] Implement: the two table rows (romaji's rows are English's), `key_layout()` giving English's rows for both
  Japanese layouts, the mode key in the foot row for them, `naming_key` routing letters through `kana_edit_key` with a
  sink over `typed_text()` that honours `typed_most`, Shift staying lit in kana, `keys_start` starting in hiragana.
- [ ] Run the offscreen test; captures `keyboard-7.ppm` at each size looked at.
- [ ] Commit.

### Task 5: 日本語 かな

**Files:** `src/ui.c`.

**Interfaces:** consumes Task 4's. Produces the pad panel (`pad_panel`, `pad_key[KANA_KEY_COUNT]`), `KEY_NEXT`,
`KEY_PAD` (+ key number), `naming_key("Pad:<n>")`, `naming_key("Flick:<n>:<dir>")`, `naming_key("Next")`,
`PAD_CYCLE_MS` 1000.

- [ ] Self-checks, failing first, with the layout at 8:
  - the pad shows 12 keys, →, Shift, the mode key, 123, Delete, Space and Done; all inside the panel, none over
    another, each at least 37 px tall and 45 wide at 240x320; the letter keys are hidden;
  - `Pad:0` three times gives `う`; `Pad:0`, `Next`, `Pad:0` gives `ああ`; `Pad:0`, `Pad:1` gives `あか`; `Pad:0`, a
    wait past `PAD_CYCLE_MS`, `Pad:0` gives `ああ`;
  - `Flick:0:1` (left) gives `い`, up `う`, right `え`, down `お`; `Flick:7:2` gives `ゆ`; `Flick:11:4` gives `ー`; the
    fifth mark of the last key (・) is never typed;
  - `Pad:1` then Mark gives `が`; `は` Mark Mark gives `ぱ`; `つ` Mark gives `っ`; Mark after a Latin letter changes
    nothing;
  - Shift: the keys read `ア カ サ`, `Pad:1` gives `カ`;
  - Mode: the letter keys show, typing Latin; Mode again: the pad;
  - 123 and back: the pad again; a password: the letter keys, no pad;
  - a press, a drag of 30 px left and a release on key 0 (sent to the key as events) types `い` once, and the page is
    still Search with no Back begun.
- [ ] Implement the panel (five columns, four rows; Done two rows tall), taps stepping a row, flicks by
  `kana_flick_dir` with a threshold of two fifths of the key's shorter side, the kana shown above the key while the
  finger is down, the mark key by `kana_prev_char` and `kana_cycle_mark`.
- [ ] Choosing 日本語 as the language sets the keyboard to 8 (`KEYBOARD_OF`), with its check.
- [ ] Run the offscreen test and the variations pass; captures of the pad at each size, in Night and Day, looked at.
- [ ] Commit.

### Task 6: Everything, on the exact binaries

- [ ] `tools/asan-check.sh` whole, against the new fork commit: every line it prints, none failed.
- [ ] `Makefile.sonix` builds for the HiBy players, the M1 Plus (`TOOLCHAIN=codescape`) and the F28 (`GLIBC=2.16`,
  the F28's fork commit), each with `check-abi` passing; the hash of each binary noted.
- [ ] `build.py`, if Zig 0.15.2 is on this PC; said plainly if not.

### Task 7: Docs

- [ ] `docs/DECISIONS.md` D513 to D515; `docs/FEATURES.md`; `docs/ROADMAP.md`; `docs/TEST-HISTORY.md` (what was run,
  and that no player has tried either); `docs/SONIXOS-FEATURES.md` (keyboard layouts: nine); `docs/BUILD-AND-TEST.md`
  and `AGENTS.md` (the fork's new branches and pin, the new tests); `docs/THIRD-PARTY.md`; `docs/PARITY.md` or
  `docs/parity/` and `docs/settings-words-firmware.md` where they list settings; D56's and D117's rows left as written,
  the new rows saying what changed.
- [ ] The two specs' "Calls made while building".
- [ ] Commit. No push, no pull request.
