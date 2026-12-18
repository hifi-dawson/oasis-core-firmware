# Second card slot: plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Play music from the RS2 II's second microSD card, in one library with the first.

**Architecture:** Sonix's scan takes an optional second root. Oasis mounts the card, sets its entries aside in
`library.db` while it is out, and tells Sonix where it is. Everything else goes by full path already.

**Tech Stack:** C11, SQLite (Sonix's copy), LVGL; WSL builds.

**Spec:** [2026-12-18-second-card-design.md](../specs/2026-12-18-second-card-design.md)

## Global constraints

- With no second root set, Sonix's scan does exactly what it did. Players other than the RS2 II set none.
- Oasis builds against a Sonix without the change (`#ifdef LIBRARY_HAS_SECOND_ROOT`): the F28's pin has none.
- Format card, Check card, backups, sync and updates never touch the second slot.
- Mount point `/data/mnt/sd_1`, host `mmc0:`.
- Nothing is run on a player, flashed or released from here.

## Review focus

- The second card pulled in the middle of a scan: none of its tracks, nor the first card's, are taken out.
- The first card moved to a player with one slot: the second card's songs are not listed there.
- A card swapped for another while the player is off: neither's songs show under the other.
- An `.m3u` edited on a computer while the second card is out: its songs from that card stay in the playlist.
- Sonix's tables gaining a column between two versions: entries set aside by the old one do not break the library.

## Tasks

1. **Sonix: a second root** (`library.c`, `library.h`, `playlists.c`, `playlists.h`; test `sonix-player/tools/second-root-test.c`).
   `#define LIBRARY_HAS_SECOND_ROOT 1`; `void library_set_second_root(const char *root)`;
   `void library_set_away_root(const char *root)` (favourites under it not listed);
   `void playlists_set_away_root(const char *root)` (its entries believed in an import).
   A scan and a look walk each root in turn; chosen folders are the first root's; "leave the index alone" is judged
   root by root. Tests: both scanned; look finds a change on each; the second unreadable, its rows stay; the first
   emptied, its rows stay; none set, as before.
2. **Oasis: the second slot's card** (`device.h`, `device.c`, `card.c`, `card.h`). `second_card`, `second_host` in the
   row; `card_second_in_slot/bring_up/readable/release/lend`, `card_second_id`.
3. **Entries set aside** (`second_card.c/.h`; test `tools/second-card-test.c`).
   `int second_card_follow(const char *db, const char *root, const char *card, SecondCard *out)`. Tests: out and back;
   swapped; names shared by both cards; a column added; filed under other settings; another player; no table made
   where there was never a second card.
4. **Session and library** (`session.c`, `lib_sonix.c`, `prefs.c`): mount, poll, come and gone, look on a card that came,
   lend by number, pins kept, scan count and progress, About, firmware refusal.
5. **Interface** (`ui.c`, `files.c`, `lib.h`, `lib_demo.c`, `lang/`): Files' row, moves, Share's two rows, words in every
   language; offscreen assertions for each.
6. **Checks and record**: `asan-check.sh`, the HiBy, F28 and M1 Plus builds, `tools/pc-timing` with a second card;
   decision D411, `BUILD-AND-TEST.md`, `FEATURES.md`, `PARITY.md`, `PLAYERS.md`, `AGENTS.md`; the PR.
