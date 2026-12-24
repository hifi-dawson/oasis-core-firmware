# Sync details: the last sync, however it was done

D462. Approved by the user on 2026-12-23 ("Build it"). Android and the firmware. The Mac, Windows, iPhone and Apple TV do not change.

## Why

Sync details (D445, Android's page of 2026-12-21) only knows Wi-Fi syncs. After a sync by cable or in a card reader it still shows an older Wi-Fi sync, or "No sync yet on this player", and someone who only uses the cable may never find the page.

## What the listener sees

**Last sync** shows the newest sync, however it was done.

| Row | A Wi-Fi sync | Any other |
|---|---|---|
| Computer | as before | the record's `library.computer` |
| How it ended | as before | Finished, Stopped on the computer, or Not finished |
| When | as before | the record's `synced`; left out for Not finished |
| How it was synced | Wi-Fi | see below; left out when it isn't known |
| Synced | as before | The player, or The card |
| Took, tracks added and taken away, plays, favorites, places | as before | left out, never 0 |

How it was synced: on Android **Cable** for the player's own storage and **Cable or card reader** for a card. On the firmware **Cable** when the record changed while the player was lending the card (D73), and **Card reader** when it changed while the card was out.

**Where.** Android: the same row on Settings > Connections > Sync over Wi-Fi, there with the switch off too, and found by Settings' search. Without All files access the page says it needs it. Firmware: the row on the Wi-Fi sync page, as before; on a player with no Wi-Fi (RS2 II, F28), a row under USB transfer.

**Not part of this:** a live page for a cable sync, and totals for one (the computer writes `last` only for a sync the player asked for).

## What the record says

`.oasis-sync/sync.json`, written by the computer and never trusted:

- `synced` is set only as a sync ends. While one runs, and after one cut off, it is the time of the sync before. So **Not finished** (`inProgress` with `copying` missing or not empty) has no When.
- `inProgress` with an empty `copying` was stopped on the computer, and its `synced` is right.
- After a format, a computer writes a record with a `synced` of that moment, no files and no `changed`. That is no sync. A sync that ended always writes `changed`.
- `sync.json` missing or damaged with a `sync-previous.json` that reads is a sync cut off.
- It can be tens of megabytes with its fields in any order: read in pieces, off the interface's thread, when the page is open, and kept by the file's size and date.
- One that is there and can't be read is said to be so, never "No sync yet".

## Whose sync it was

Nothing in the record says how it was written. The player serves its Wi-Fi syncs itself, so:

1. When a Wi-Fi sync has written a storage, the player reads that record and keeps a **mark** by `cardID`: a key of its `synced`, `inProgress`, number of files and `copying`. This holds after a sync that changed nothing and after one cut off, too.
2. A record that equals its Wi-Fi mark is that Wi-Fi sync. One that differs was written another way, **and later**, whatever the clocks say.
3. A record from the same computer with a `synced` before its Wi-Fi mark's is an Undo there, not a newer sync.
4. With no mark (the first look after the update, or a card from elsewhere), how it was synced is not said, unless no Wi-Fi sync can have been: no Wi-Fi on the player, or none kept and no computer paired. A `synced` within ten minutes of the Wi-Fi sync kept is that sync.
5. A Wi-Fi sync's start is noted, so one that the program did not live to end is still a Wi-Fi sync.
6. Between storages, times are compared; for a record not finished, its file's date.

On the firmware, as built: a mark is the record's file size and date, so a start reads no record it knows. A date moved by whole quarters of an hour, 14 hours at most, with the size the same, is the same file: a card's dates follow the time zone. A card lent or put in starts Oasis again, so one look at each start is enough.

A Wi-Fi sync the program did not live to end (5) shows as Not finished with Started and no counts, on both.

## Tasks

1. Android `sync/CardSync.kt`, with `CardSyncTest`: reading a record; marks kept and read back; the newest chosen.
2. Android `WifiSync`: the marks taken as a sync ends; the start noted. `SyncDetailsPage`, the row, the search and its words.
3. Android: unit tests in both builds, and the page on the emulator.
4. Firmware `last_sync.c` and `.h`, with `tools/last-sync-test.c`, under AddressSanitizer too: the same rules.
5. Firmware: the session reads on a thread; the page, the row, the words in every language; the offscreen check of the page on every size and language.
6. Decision logs, Android's README, `docs/PARITY.md`, `docs/parity/firmware.md`, the test history.

## Most likely to go wrong

- A Wi-Fi sync that changed nothing, then read as a cable sync.
- A second sync cut off at the same `synced` as the first.
- The page opened between a sync's `done` and its mark being kept.
- A card swapped for another player's while the page is open.
- A record of tens of megabytes on the R1's 58 MB of memory.
