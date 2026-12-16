# Check card and card repair Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Check card in Settings, System, and a repair after the user's yes, by exfatprogs' `fsck` and dosfstools' `fsck.fat` compiled into Oasis and run as a child process at the top of a start.

**Architecture:** The two checkers are vendored unchanged and linked into the one program, each as a single relocatable object whose only global is its renamed `main`. A new plain-C unit, `src/card_check.c`, holds everything that can be tried on the PC: the child's entry, running it with a memory limit while beating the guardian, telling the outcome, the memory estimate, the repair marker and the read-only watch's rule; it builds on `card_format.c`'s guards. `session.c` does the steps around it as Format card does (D292): the ask in an environment variable, `card_changed()`, the work at the top of the next start, the result told once the session is up. `ui.c` has the row, the sheets and the read-only offer.

**Tech Stack:** C11 on glibc 2.16 / 2.22 / 2.28 (the F28, the HiBys, the Shanlings), LVGL 9 for the sheets, `tools/asan-check.sh` in WSL as root for the PC tests, `tools/words-extract.py` and `tools/words-gen.py` for the words.

**Spec:** `docs/superpowers/specs/2026-12-16-card-repair-design.md` (approved by the user, 2026-12-16, with Check card offered on every player where Oasis runs alone, as Format card is). This plan approved by the user, 2026-12-16.

## Global Constraints

- Oasis always asks before it repairs. Nothing repairs by itself, and a repair cut short is never started again by itself.
- Never a checker against a real block device on the PC: image files only, as `card-format-test` does.
- No flash, no install and no trial on a player without the user's word at that moment (Stage 2).
- exfatprogs 1.4.5 and dosfstools 4.2, unchanged, each file's licence read; both in `docs/THIRD-PARTY.md` with source URL, version and hashes. No Compás code.
- exFAT and FAT32 only. NTFS, ext and anything else are refused with "Check this one on a computer."
- The checker is never killed by Oasis. The parent beats the guardian at least once a second while it waits (`STALL_MS` is 20 s).
- A repair needs the battery at 50 %, or 20 % on the cable, and the disk's `/sys/block/<disk>/ro` at 0. A no-change check needs neither.
- Memory: refuse when the estimate is over what is free less 4 MiB; the child's `RLIMIT_AS` is the estimate plus the program file's size plus 16 MiB.
- What the user is told after a repair is the second, no-change check's result.
- New words through `tools/words-extract.py`, a line in each of the 11 `lang/<code>.txt`; no word cut at 480, 360, 320 or 240 wide.
- Every new binary passes its own checks (`check-abi`, `--self-test`, `session.py check`) before it runs on a screen.
- The decision row takes the next free number when it is written (`main` ends at D400; open PR 269 holds D401): fetch and look on every branch first.

## Review Focus

- **A card with accented and Japanese names** (most music libraries): a no-change check must call it fine, not damaged, whatever the locale. Test in Task 3 (`names_not_damage`).
- **The card pulled, or another put in, between the ask and the restart, or during the check:** no repair runs on a card that was not the one checked; a pull mid-check tells "couldn't be read". Tests in Task 2 (`marker_other_card`) and Task 3 (`cut_short_reads`), and the CID compare in Task 5.
- **A card mounted read-only at the start** (the read-write mount refused) must not set off the in-session offer as well as the problem card's: offered once, from the problem card. Test in Task 2 (`ro_watch`).
- **The screen dark when the card turns read-only:** nothing wakes it, and the sheet comes at the next lit screen, once per card per start. Test in Task 5.
- **The unmount refused** (a file still held): nothing runs, the start goes on with the card as it was, and the result says the card was busy. Pure part tested in Task 2 (`busy_outcome`); the session path read in review and tried in Stage 2.

---

## Stage 1: built and checked on the PC

### Task 1: The checkers vendored and linked

**Files:**
- Create: `native/rs2ii/vendor/exfatprogs/` (exfatprogs 1.4.5's `fsck/`, `lib/`, `include/`, `COPYING`, a hand-written `config.h`)
- Create: `native/rs2ii/vendor/dosfstools/` (dosfstools 4.2's `src/` files `fsck.fat` needs, `COPYING`, a hand-written `config.h`)
- Create: `native/rs2ii/vendor/README-card-check.md` (where each came from, the hashes, what was left out)
- Modify: `native/rs2ii/Makefile.sonix` (two objects), `native/rs2ii/tools/asan-check.sh` (host builds), `docs/THIRD-PARTY.md` (two rows)

**Interfaces:**
- Produces: `int card_check_exfat_main(int argc, char **argv);` and `int card_check_fat_main(int argc, char **argv);`, each the checker's own `main` renamed by `-Dmain=…`, each the only global symbol of `$(OUT)/vendor/exfat-fsck.o` and `$(OUT)/vendor/fat-fsck.o` (`$(LD) -r` of the group, then `$(OBJCOPY) --keep-global-symbol=<name>`).

- [ ] **Step 1:** Download `https://github.com/exfatprogs/exfatprogs/releases/download/1.4.5/exfatprogs-1.4.5.tar.xz` and `https://github.com/dosfstools/dosfstools/releases/download/v4.2/dosfstools-4.2.tar.gz` into a new empty scratch folder; check each against its published signature or checksum; record the SHA-256s. Read every file to be vendored and its licence line; stop and report if any is not GPL-2.0-or-later or GPL-3.0-or-later.
- [ ] **Step 2:** Copy only what `fsck` and `fsck.fat` compile from, unchanged. dosfstools without iconv (its own code pages only).
- [ ] **Step 3: Write the failing check.** In `asan-check.sh`, after the card-format block: build both groups for x86 with ASan into `$OUT/card-check-host` through a three-line test main that calls `card_check_exfat_main` or `card_check_fat_main` by `argv[1]`, make a 64 MiB exFAT and a 64 MiB FAT32 image with Oasis's own `card_format_write`, and expect `card-check-host exfat -n <part>` and `card-check-host fat -n <part>` to exit 0. Run `tools/asan-check.sh`; expected: fails, nothing vendored is wired yet.
- [ ] **Step 4:** Wire the host build and the `Makefile.sonix` objects (`-Dmain=`, `ld -r`, `objcopy`), `OASIS_OBJS` gaining both.
- [ ] **Step 5:** Run `tools/asan-check.sh`; expected: both exit 0, `asan-check exit: 0`.
- [ ] **Step 6:** Build all three programs (`hiby`, `GLIBC=2.16` for the F28, `TOOLCHAIN=codescape`) with the documented commands. Expected: each `check-abi: ok`, with its size; note the growth against `main`'s for the Test history. A glibc symbol past 2.16 is answered in `src/glibc216_compat.h` as `clock_gettime` was, or reported.
- [ ] **Step 7:** Rows in `docs/THIRD-PARTY.md`, then commit: `Card check: exfatprogs 1.4.5 and dosfstools 4.2 vendored and linked`.

### Task 2: `card_check.c`, everything but the run

**Files:**
- Create: `native/rs2ii/src/card_check.h`, `native/rs2ii/src/card_check.c`
- Create: `native/rs2ii/tools/card-check-test.c`
- Modify: `native/rs2ii/tools/asan-check.sh`

**Interfaces:**
- Consumes: `card_format_check()`, `card_format_read()`, `CardFormatPlaces`, `CardFormatCard`, `CARD_FORMAT_*`, `CARD_FS_*` (`card_format.h`).
- Produces (`card_check.h`):

```c
enum { CARD_CHECK_OTHER_FS = CARD_FORMAT_REASONS, CARD_CHECK_MEMORY, CARD_CHECK_BATTERY, CARD_CHECK_REASONS };
enum { CARD_CHECK_LOOK, CARD_CHECK_REPAIR };                       /* the mode */
enum { CHECKED_FINE, CHECKED_FINE_UNEJECTED, CHECKED_PROBLEMS, CHECKED_REPAIRED, CHECKED_LEFT,
       CHECKED_UNREADABLE, CHECKED_NO_MEMORY, CHECKED_UNFINISHED, CHECKED_BUSY, CHECKED_OUTCOMES };
enum { RO_WATCH_NONE, RO_WATCH_OFFER, RO_WATCH_LOCKED };
typedef struct { char cid[40]; int fs; long long when; int pid; long long pid_start; } CardCheckMarker;

uint64_t card_check_estimate(int fs, uint64_t clusters, uint64_t fat_bytes);
bool card_check_geometry(int fd, int *fs, uint64_t *clusters, uint64_t *fat_bytes); /* the first partition's boot sector */
uint64_t card_check_free(const char *meminfo_path);              /* MemAvailable, else MemFree + Buffers + Cached, bytes */
int card_check_guards(const CardFormatPlaces *p, CardFormatCard *c, int mode, uint64_t free_bytes,
                      int battery, bool cable, int *fs, char *detail, size_t size); /* CARD_FORMAT_OK or a reason */
bool card_check_marker_write(const char *path, const CardCheckMarker *m); /* written, synced, its folder synced */
bool card_check_marker_read(const char *path, CardCheckMarker *m);
bool card_check_marker_live(const CardCheckMarker *m, const char *proc); /* that pid, that start time, a --card-check */
bool card_check_marker_mine(const CardCheckMarker *m, const char *cid);  /* this card's: anything else waits for its card */
int card_check_ro_watch(bool rw_at_start, bool ro_now, int disk_ro);
```

- [ ] **Step 1: Write the failing tests** in `card-check-test.c` (made-up `/sys`, `/dev`, `/proc` as `card-format-test.c` makes them):
  - `estimate`: `card_check_estimate(CARD_FS_FAT32, 1048576, 4194304)` is 17 MiB within 1 MiB (one FAT plus 8 bytes a cluster, a quarter more, 2 MiB: Compás's rule, the larger of that and two FATs); `card_check_estimate(CARD_FS_EXFAT, 2097152, 0)` is under 6 MiB (three bitmaps of a bit a cluster plus 4 MiB).
  - `geometry`: on images from `card_format_write` of 64 MiB, 7.9 GB and 31.9 GB, both file systems, the clusters and FAT size the layout says (`card_format_layout`); an NTFS-signed and a zeroed boot sector give false.
  - `free`: a meminfo with `MemAvailable` gives it; one without gives `MemFree + Buffers + Cached` (the F28's kernel).
  - `guards`: each of `card_format_check`'s refusals comes through; an NTFS partition gives `CARD_CHECK_OTHER_FS`; an estimate over free less 4 MiB gives `CARD_CHECK_MEMORY`; in `CARD_CHECK_REPAIR` mode, `ro` at 1 gives `CARD_FORMAT_LOCKED`, battery 49 without the cable and 19 with it give `CARD_CHECK_BATTERY`, 50 and 20 pass; in `CARD_CHECK_LOOK` mode `ro` at 1 and battery 5 pass.
  - `marker`: written then read back the same; `marker_live` true for this test's own child running as `--card-check`, false once it has exited, false for a live pid whose start time differs (reused); `marker_other_card`: `card_check_marker_mine` false for another CID and for an empty one, true for the same.
  - `ro_watch`: `(true, true, 0)` is OFFER, `(true, true, 1)` LOCKED, `(false, true, 0)` NONE (mounted read-only at the start: the problem card offers it), `(true, false, 0)` NONE.
  - `busy_outcome`: a guard refusal of `CARD_FORMAT_BUSY` or `CARD_FORMAT_IN_USE` maps to `CHECKED_BUSY` through `int card_check_refusal_outcome(int refused)`.
- [ ] **Step 2:** Add the block to `asan-check.sh` (`-DCARD_FORMAT_TEST`, the two `.c` files and the test); run; expected: fails to link.
- [ ] **Step 3:** Implement the functions in `card_check.c`. `card_check_guards` calls `card_format_check` first and adds its own after it, in the order above. Add `int card_check_refusal_outcome(int refused)` to the header.
- [ ] **Step 4:** Run `tools/asan-check.sh`; expected: `CARD_CHECK_TEST_OK <n> checks`, `asan-check exit: 0`.
- [ ] **Step 5:** Commit: `Card check: the guards, the estimate, the marker and the read-only rule, tried on the PC`.

### Task 3: The run and the outcome, on damaged images

**Files:**
- Modify: `native/rs2ii/src/card_check.c`, `card_check.h`, `native/rs2ii/src/main.c`
- Modify: `native/rs2ii/tools/card-check-test.c`, `tools/asan-check.sh`

**Interfaces:**
- Consumes: Task 1's two mains; Task 2's header.
- Produces:

```c
int card_check_child_main(int argc, char **argv); /* argv: --card-check exfat|fat look|repair <node> */
int card_check_run(const char *exe, int fs, int mode, const char *node, uint64_t limit,
                   const char *output_path, int *pid, void (*beat)(void *), void *user); /* the wait status */
int card_check_outcome(int fs, int mode, int status, const char *output, bool *rescued, bool *unejected);
```

`card_check_child_main` builds the checker's own argv: exFAT look `fsck.exfat -n <node>`, repair `fsck.exfat -y -s <node>`; FAT look `fsck.fat -n <node>`, repair `fsck.fat -a -f <node>`. `card_check_run` forks, sets `RLIMIT_AS` to `limit` in the child, sends stdout and stderr to `output_path`, execs `exe` with `--card-check`, and in the parent waits with `waitpid(WNOHANG)` and a sleep of at most 250 ms, calling `beat` each time; it never signals the child. `main.c` calls `card_check_child_main` for `argv[1]` `--card-check`, beside `--card-up`.

- [ ] **Step 1: Write the failing tests.** Images made with `card_format_write` (64 MiB, 1 GiB), filled as root through a loop mount with folders and short files of known SHA-256 (the test skips the filled cases with a line when not root, as `card-format-test` does), then one damage an image by byte edits at offsets from the boot sector. For each: a look (`card_check_run` with the host build of the child as `exe`), the outcome, the image's hash unchanged by the look; then a repair, then a look, and every undamaged file the same.
  - `clean`: FINE, both file systems.
  - `dirty_only`: the volume dirty bit alone: FINE_UNEJECTED, both.
  - `fats_differ` (FAT32): PROBLEMS; after repair REPAIRED.
  - `cross_linked`: PROBLEMS; REPAIRED.
  - `lost_chain`: PROBLEMS; after repair REPAIRED with `rescued` true, and a `FSCK0000.REC` (FAT) or a `LOST+FOUND` entry (exFAT) on the image.
  - `size_past_chain`: PROBLEMS; REPAIRED.
  - `bad_entry_checksum` (exFAT): PROBLEMS; REPAIRED.
  - `bitmap_disagrees` (exFAT): PROBLEMS; REPAIRED.
  - `backup_boot_differs`: PROBLEMS; REPAIRED.
  - `cut_short_reads`: the image truncated to half: UNREADABLE.
  - `no_memory`: a look with `limit` 2 MiB: NO_MEMORY, and the parent goes on.
  - `names_not_damage`: folders and files named `Café`, `Björk`, `日本語.flac`, `Ünïcödé.m4a`, with the locale unset (`LANG`, `LC_ALL` empty): FINE.
  - `beats`: `beat` called at least once a second of the run (count against the run's time).
- [ ] **Step 2:** Run `tools/asan-check.sh`; expected: fails (no `card_check_run`).
- [ ] **Step 3:** Implement `card_check_child_main`, `card_check_run`, `card_check_outcome`. The lines each outcome is told by are read from the vendored sources (exfatprogs' closing line, `fsck.fat`'s `"%s: %u files, %u/%u clusters"` and its dirty-bit lines), each pinned by the tests above; how `-f` combines with `-a` in 4.2 is read in its source, and `lost_chain` decides it.
- [ ] **Step 4:** Run `tools/asan-check.sh` as root; expected: `CARD_CHECK_TEST_OK`, all cases, `asan-check exit: 0`. Note each case's time and the checker's peak (`ru_maxrss` from `wait4`) for the Test history.
- [ ] **Step 5:** Measure `fsck.fat -w` against without on a 31.9 GB FAT32 image (peak and time); keep without unless `-w` lowers the peak by more than 10 %. Record either way.
- [ ] **Step 6:** Commit: `Card check: the checker as a child, never killed, and its outcome told from damaged images`.

### Task 4: The session's steps

**Files:**
- Modify: `native/rs2ii/src/session.c`, `native/rs2ii/src/ui.h`

**Interfaces:**
- Consumes: Tasks 2 and 3.
- Produces (`ui.h`), for Task 5:

```c
typedef struct { int refused; char label[48], maker[24], product[16]; long long bytes; int fs; bool locked; } OasisCardCheckLook;
extern bool (*oasis_card_check_look)(OasisCardCheckLook *out, int mode);
extern int (*oasis_card_check)(int mode);        /* CARD_FORMAT_OK when Oasis starts again for it, else why not */
void oasis_card_check_told(int outcome, bool rescued, bool unejected); /* the result sheet, once the session is up */
void oasis_card_turned_read_only(bool locked);   /* the in-session offer, or the notice */
const char *oasis_card_check_words(int refused);
```

- [ ] **Step 1:** `check_look()` and `check_asked(int mode)` beside `format_look()` and `format_asked()`: the same look and compare of disk, numbers, size and CID; `OASIS_CHECK_CARD` holds `"<mode> <disk> <maj>:<min> <bytes> <cid>"`; then `card_changed(live, "to be checked")`.
- [ ] **Step 2:** `check_now(const char *asked)` at the top of a start, after `format_now()`'s place and before `LEND_ENV`: `unsetenv` first; the marker of this card's CID looked at (live: wait, beating, for it to end; dead: `CHECKED_UNFINISHED`, marker removed); the guards again with `card_check_free("/proc/meminfo")` and `battery_level()` / `usb_vbus_present()`; the free memory and the estimate logged (`OASIS_CARD_CHECK free=… need=…`); for a repair the marker is written (pid 0); `card_unmount(CARD)` (refused: `CHECKED_BUSY`, nothing run); `card_format_open()` with the card confirmed, exclusively, to prove it is that block device of that size and that nothing holds it, closed just before the run (refused: `CHECKED_BUSY`); `card_check_run(exe, …, format_beat)`, the marker written again with the child's pid and start time once it is forked (`card_check_run`'s `*pid` is set before its first beat, so the beat callback writes it); for a repair a second look; marker removed after `card_bring_up(CARD)`; for a repair `look_owed_mark(DATA)`. The checker's output copied to `ALONE_HOME "/last-card-check.txt"` and its last 40 lines to the log.
- [ ] **Step 3:** Once the session is up, beside `format_outcome`'s notice: `oasis_card_check_told(...)` when a check or repair ran or a marker was found.
- [ ] **Step 4:** In `card_poll()`, every `CARD_READ_EVERY`th check while the card is in and not lent: `statvfs(CARD)`'s `ST_RDONLY` and `/sys/block/<disk>/ro` through `card_check_ro_watch(rw_at_start, …)`; on OFFER or LOCKED, once per start, `oasis_card_turned_read_only(locked)` and an `OASIS_CARD turned read-only (disk ro=%d)` line with the kernel's last card lines.
- [ ] **Step 5:** Hooks set where `oasis_card_format_look` is (`oasis_alone` only).
- [ ] **Step 6:** Build the three programs; expected: each `check-abi: ok`. Run `tools/asan-check.sh`; expected: exit 0. Commit: `Card check: the session's steps, at the top of a start as Format card's`.

### Task 5: The row, the sheets and the words

**Files:**
- Modify: `native/rs2ii/src/ui.c`, `native/rs2ii/lang/strings.txt` and the 11 `lang/<code>.txt`

**Interfaces:**
- Consumes: Task 4's `ui.h` block.

- [ ] **Step 1: Write the failing tests** in the offscreen test, with a test session like Format card's (`test_format_look`), `test_check_look`, `test_check`:
  - Settings, System has **Check card** above **Format card**, alone only; not in the demo without the hook.
  - The row opens **Check this card?** with the label, size and maker and the spec's words; **Check** calls `oasis_card_check(CARD_CHECK_LOOK)` once; **Cancel** calls nothing.
  - Each refusal, `CARD_CHECK_OTHER_FS`, `CARD_CHECK_MEMORY`, `CARD_CHECK_BATTERY`, `CARD_FORMAT_LOCKED` in repair mode, `CARD_FORMAT_CHANGED` ("This isn't the card you checked, so nothing was changed."), and the reused Format card ones, shows its words with **OK**.
  - `oasis_card_check_told` for each outcome shows its title and words from the spec; PROBLEMS shows the warning box and **Repair** (the destructive colour) and **Not now**; **Repair** calls `oasis_card_check(CARD_CHECK_REPAIR)`; REPAIRED with `rescued` shows the LOST+FOUND line for exFAT and the FSCK files line for FAT.
  - `oasis_card_turned_read_only(false)` with the screen lit: **This card has turned read-only.**, **Check card** opens the ask; with `oasis_screen_dark` true: nothing shown until it is lit, then the sheet once; a second call in the same start shows nothing. `(true)`: the notice **The card has stopped taking changes.**
  - The problem card for `CARD_READ_ONLY` with the disk writable has **Check card**.
- [ ] **Step 2:** Run `tools/asan-check.sh`; expected: fails.
- [ ] **Step 3:** Implement: modals `CHECK_ASK`, `CHECK_RESULT`, `CHECK_READ_ONLY`; the steps as new values of `A_ASK_RESET` and `A_RESET` after `FORMAT_PICK_FAT32` (`CHECK_OPEN`, `CHECK_GO`, `REPAIR_GO`), as every action byte is taken; the words exactly as the spec drafts them.
- [ ] **Step 4:** `python3 tools/words-extract.py`, then a line for each new word in all 11 languages, then `tools/words-gen.py`.
- [ ] **Step 5:** Run `tools/asan-check.sh`; expected: `OASIS_UI_TEST_OK` with no word cut at 480, 360, 320 or 240 wide in any language, `asan-check exit: 0`.
- [ ] **Step 6:** Commit: `Card check: Check card, its sheets and the read-only offer, in every language`.

### Task 6: Records

**Files:**
- Modify: `docs/DECISIONS.md` (one row), `docs/FEATURES.md`, `docs/PLAYERS.md` (Check card: built, checked on the PC, tried on none), `docs/TEST-HISTORY.md` (the PC checks, sizes, times and peaks), `docs/THIRD-PARTY.md` if Task 1 left anything.

- [ ] **Step 1:** Fetch; take the next free decision number across `origin` and local branches; write the row: what it does, the guards, the marker, the memory rule, every player alone, and "Not tried on a player".
- [ ] **Step 2:** The other pages, keeping built, checked on the PC and tried on a player apart.
- [ ] **Step 3:** Commit: `Card check: decision, features and the PC's results recorded`. No push or pull request until the user says so.

## Stage 2: tried on one player, at the user's word

Not code. Each step waits for the user's word at that moment, and is read back from the player's log and files before the next.

- [ ] **Step 1:** The user chooses the player and a spare card (never the one with their library). Build that player's program from the branch; `session.py check` on it passes.
- [ ] **Step 2:** On the user's word, `boot on` and a restart, as any checked build (not a flash).
- [ ] **Step 3:** A no-change check of the spare card as it is: the log's `free=` and `need=`, the time, the outcome FINE.
- [ ] **Step 4:** The user writes one of Task 3's damaged images (`lost_chain`, the size the card allows) to the spare card with their own card writer on the PC; the card back in the player; a check: PROBLEMS; **Repair**: REPAIRED, the rescued piece where the sheet says, a look for changes after.
- [ ] **Step 5:** The card pulled during a check (with the user, fingers ready): the start after it tells the right thing and the card mounts again when put back.
- [ ] **Step 6:** Recorded in Test history and Players: the free memory at the top of a start on that player, the times and the peaks; the memory table in the spec brought up to date.
