# Check card and card repair: design

2026-12-16. The idea came from reading Compás (`Starnished66/compas-player`, GPLv3, at commit `529e919`), which repairs a card by itself when the kernel turns it read-only. The design below was approved by the user in chat on 2026-12-16, including its one open question: Oasis always asks before it repairs. This page fills in the detail. Nothing here is built, checked on the PC or tried on a player yet.

## Intent

A card damaged by being pulled out, or by the battery running out while something was being written, can be put right on the player, with no computer, and without putting the music on it at risk.

## Goals

- **Check card** in Settings, System, beside Format card. Oasis restarts, reads the card through without changing anything, and says what it found.
- The same check offered when the card turns read-only while Oasis runs, playback included, and when it is already read-only at a start.
- A repair only after the user says yes, with a warning to copy the music off first if they can.
- A plain refusal, with the reason and "use a computer", wherever Oasis can't help.
- No loops: a repair cut short is never started again by itself.
- The checkers arrive by Software update, with no flash.

## Non-goals

- Repairing by itself. Oasis always asks (the user, 2026-12-16).
- NTFS, ext2/3/4 or any other file system. Oasis mounts some of these (`card.c`), but checks only exFAT and FAT32.
- Recovering deleted files, or reading a card the kernel can't see at all.
- Marking bad sectors (`fsck.fat -t` reads every cluster: hours on a large card, and no help with a pulled card).
- The internal storage, and the separate Sonix port.

## Anti-goals

- Saying the card is fine when the check didn't finish, or "repaired" without a second look afterwards.
- A checker killed part of the way through a repair, by Oasis, by the display guardian or by anything Oasis starts.
- Words that blame the user or promise the music is safe.

## Constraints

- **One program.** Software update carries one file, the program (D107, D315). Tools beside it would not travel, so the checkers are compiled into the program and run as a child process: `/proc/self/exe --card-check …`, as `--library-scan` and `--card-up` are today (`main.c`).
- **The card's one way in is a start from the top (D72).** Playback, the library, a scan, the radios and backups all hold the card. As with Format card (D292) and a share (D73), the request goes in an environment variable, `card_changed()` ends the session, and the check runs at the top of the next start, before anything opens the card.
- **The display guardian** kills a program whose heartbeat stops for 20 s (`STALL_MS`, `session.c`). Format card beats as it writes (`format_beat()`); the parent waiting for a checker must do the same, often enough that a slow card never looks hung.
- **Memory.** The 64 MB players have 50 to 58 MB for Linux, and the checker runs while Oasis's own process is still there (see "Memory" below).
- **Toolchains.** glibc 2.22 on the HiBys, 2.16 on the F28, 2.28 on the Shanlings, each refused past its limit by `check-abi` (`Makefile.sonix`).
- **Licences.** Oasis Core is GPLv3 (D135). exfatprogs says GPL-2.0-or-later and dosfstools GPL-3.0-or-later, both compatible; each vendored file's own notice is to be read when it is vendored, and both go in [Third-party provenance](../../THIRD-PARTY.md) with source, version and hashes.
- **Compás:** its ideas are used, not its code. Any code copied later carries its notices and is recorded.
- Profile-aware: offered only where Oasis runs alone (as Format card is, `oasis_card_format_look`), on every player's own slot by `card_format.c`'s rules.

## What was found (read 2026-12-16, nothing run)

**The images have no checker Oasis can use.** The R1, R3 Pro II, AP80 Pro Max and RS2 II (0.9.0-beta.16) have only busybox's `fsck` wrapper: no exFAT or FAT checker, `ntfs-3g` but no `ntfsfix`. The M1 Plus's stock 2.1 root has `exfatfsck`, `fsck.exfat` and `mkdosfs` (relan's exfat-utils by their names) and no FAT checker. On none could a checker be added without a flash.

**Every kernel turns a damaged card read-only by itself.** Read from the kernels' own strings:

| Player | Kernel | exFAT driver | Read-only on damage |
| --- | --- | --- | --- |
| RS2 II | 4.4.94 (HiBy's build) | `fs/exfat`, Samsung's (`exfat_bdev_mread`) | "file-system has been set to read-only" |
| R1 | 4.4.94-sonix | the same | the same |
| R3 Pro II | 4.4.94-sonix | the same | the same |
| AP80 Pro Max | 4.4.94 (HiBy's build) | the same | the same |
| Surfans F28 | 3.10.14 | `fs/exfat` (`exfat_blkdev.c`, an older Samsung one) | `errors=remount-ro` given by HiBy's mount and by Oasis's (`device.c`) |
| M1 Plus | 5.10.21 | built in, which one not read | to be read on the unit |

**Read on the units, 2026-12-16:** the R1 and the RS2 II mount the card with `errors=remount-ro`. On the R1, an exFAT entry's broken chain read by playing the file gave `invalid access to FAT free cluster` and turned the card read-only, but only its file system: the mount stays `rw` in `/proc/self/mountinfo`, so the watch reads that rather than `statvfs()` (fixed in `3652b9a5`). The M1 Plus's 5.10 exFAT leaves VolumeDirty set after a clean unmount, so "not ejected" comes only from the checker (fsck.fat), never from Oasis's own reading of the mark (`544e0611`).

All carry FAT's `errors=remount-ro` and "fs panic from previous error". In both driver families `errors=remount-ro` is the default where no option is given, so a card whose file system is found damaged while in use turns read-only rather than going on writing. That is what the read-only trigger below watches for. **To be read on the unit:** the options `/proc/mounts` shows for the card on each player, and the M1 Plus's driver. An I/O error, as opposed to damage the driver notices, may only fail that one read: a failing card is told by other means (below).

**A card that refuses writes can be told from a file system that does.** `/sys/block/<disk>/ro` is 1 when the card itself is write-protected or the controller has stopped writing to it (worn out); Format card's guard already reads it (`card_format.c`, `CARD_FORMAT_LOCKED`). A file system turned read-only by its driver leaves that at 0 and shows `ro` in `/proc/mounts` and `ST_RDONLY` in `statvfs`.

**What Oasis watches today.** `card_problem()` (`session.c`) runs once at a start and tells full, read-only and of no use apart. `card_poll()` sees the card go, come and stop answering (`card_readable()` every 4 s), but nothing sees it turn read-only during a session. `mount_device()` (`card.c`) mounts exFAT, FAT, then ext4/3/2 read-write, then the same read-only, then through `sys_server` (NTFS).

## Approaches considered

1. **The standard Linux checkers, compiled into Oasis (chosen).** exfatprogs' `fsck` for exFAT (1.4.5, 2026-11-19) and dosfstools' `fsck.fat` for FAT32 (4.2). They are what Linux distributions use, they have a change-nothing mode (`-n`), and they arrive by Software update.
2. Adding them to each image. Rejected: every player would need a flash.
3. A checker of Oasis's own. Rejected: repairing a file system is where mistakes cost music.
4. The M1 Plus's own `exfatfsck`. Rejected: one player only, no FAT, and what it repairs was not read.
5. Repairing by itself, as Compás does. Rejected by the user: Oasis always asks.
6. Checking without a restart, the card remounted read-only under a running session. Rejected: whatever holds a file open stops the remount or unmount, and D72's restart is the one way in that is already tested.

## How it works

### The check

1. **The ask.** Check card's sheet looks at the card as it opens, with Format card's look (`format_look()`): which card, its label, size and maker, and the guards below. A refusal is said in the sheet, as Format card's are.
2. **Confirmed.** Everything is looked at again, the card's disk, numbers, size and CID go into `OASIS_CHECK_CARD`, and `card_changed()` starts Oasis again.
3. **At the top of the start**, before the library or anything else opens the card, as `format_now()` does: the variable is taken away first (so nothing can run it twice), the guards again, the same card by its CID, the memory estimate from the boot sector, then a clean unmount (never lazy, never read-only).
4. **The checker** runs as a child: `/proc/self/exe --card-check exfat|fat check <node>`, with `-n` (change nothing). Its output goes to a file in `/tmp` and into the log. The parent waits with a timeout of a second or less, beating the guardian each time.
5. **After it**, the card is mounted again as `card_bring_up()` always does, and the start goes on as any other. The result is kept in memory and shown once the session is up.

### The repair

The same path with `OASIS_REPAIR_CARD`, asked only from the result of a check that found damage, and with these differences:

- **More guards:** the card itself takes writes (`ro` is 0), the battery is at 50 %, or 20 % on the cable (the firmware update's rule, D109), and the card is the one checked, by its CID.
- **The marker.** Before the unmount, `/usr/data/oasis/card-repair` (`ALONE_HOME`; `/data/oasis` on the F28) is written and synced, with the file and its folder: the card's CID, its file system, the time, and the checker's process id once it starts. It is taken away only after the checker has ended and the card is mounted again.
- **The checker** runs to repair: exfatprogs with `-y` and `-s`, so orphaned clusters are kept in `LOST+FOUND` rather than freed; `fsck.fat` with `-a` and the option that keeps lost chains as files (`-f`; how it combines with `-a` in 4.2 is to be read in its source when vendored).
- **A second look.** Straight after, the same checker runs again with `-n`. What the user is told is that second result, not the first's word.
- **Never killed.** Nothing in Oasis stops it, whatever the time. The parent keeps beating. If the parent dies anyway (the guardian, a crash), the next start finds the marker with a live process id that is the checker (`/proc/<pid>/cmdline`) and waits for it to end, beating, before anything mounts the card. **Found in the final review (2026-12-16):** on the players as they are, a UI that ends for any reason ends in its launcher's reboot (D70, `alone.sh`), which ends the checker too, so beating is the real protection and the wait covers only a start that comes without a reboot; a repair cut off that way is told as one that didn't finish. Making each launcher wait for a live `--card-check` is a launcher change, left for later.
- **After it**, the library is owed a look for changes (`look_owed_mark()`, D325), since files may have been shortened, moved to `LOST+FOUND` or removed.

### The read-only trigger

- **During a session:** `card_poll()` also asks, every few seconds, whether a card mounted read-write at the start is now read-only (`statvfs`'s `ST_RDONLY`). If so, it reads `/sys/block/<disk>/ro`:
  - **0, the file system turned read-only:** a sheet offers Check card. Playback goes on; the sheet does not wake a dark screen, and waits for the next time it is lit. Once per card per start.
  - **1, the card refuses writes:** a notice says it may be locked or worn out, with no offer of a repair.
- **At a start:** where `card_problem()` finds the card read-only and the disk's `ro` is 0, the card's problem card (the empty state and the "It plays. Changes can't be saved on it." notice) gets Check card.
- The log says which case it was, with the kernel's last lines about the card (`/dev/kmsg` or `dmesg`) where they can be read.

### Telling the outcome

The exit code is not enough by itself: `fsck.fat` exits 1 both after a repair and when it gives up, and exfatprogs exits 8 for an operation error, a read that failed among them. So each outcome is told from three things together: how the child ended (`waitpid`: an exit code, or a signal, which for this child means it ran out of the memory it was allowed), its exit code, and its closing lines (`fsck.fat`'s summary, `"%s: %u files, %u/%u clusters"`; exfatprogs' own). The lines read are fixed in tests against the vendored versions.

| Outcome | Told by |
| --- | --- |
| Fine | exit 0 |
| Fine, last taken out without ejecting | the volume's dirty mark the only finding. A pulled card is common, and its mark alone is not damage |
| Problems found | exfatprogs 4 in `-n`; `fsck.fat` 1 with its summary line |
| Repaired | the second look exits 0 |
| Problems left | the second look still finds some |
| Couldn't read the card | exfatprogs 8, `fsck.fat` without its summary line, or the kernel's log naming I/O errors on the card |
| Out of memory | the child ended by a signal, or its allocation failure line |
| Didn't finish | the marker found at a start, its checker no longer running |

## What the user sees

Draft wording in English; all 11 translations come with the build, through `tools/words-extract.py`. Where Format card's words already say it, they are reused.

**Settings, System:** a row **Check card**, with the card mark, above Format card.

**The ask** (sheet):
- Title: **Check this card?**
- The card: its label, size and maker, as Format card's sheet shows them.
- "Oasis restarts and reads the whole card, without changing anything. The music stops while it does. A large card can take a few minutes."
- Buttons: **Check** and **Cancel**.

**While it runs:** the start picture, as for a format. A line such as "Checking the card…" on it, if the guardian's splash can take one (left to the builder). Fingers off the power key is not asked for: the key does nothing until the session is up.

**After a check** (sheet, once the session is up):
- Fine: **The card is fine.** "Oasis found nothing wrong with it." When only the mark was set: "It was taken out without being ejected last time, which did no harm."
- Damage: **This card has problems.** "Some of its folders or files are damaged. Oasis can try to repair it." Then, in a box set apart: "A repair can shorten or remove damaged files. If you can, copy your music to a computer first." And: "It takes a few minutes. Keep the player charged." Buttons: **Repair** (in the colour of what can't be undone, as Erase is) and **Not now**.
- Couldn't read: **The card couldn't be checked.** "Parts of it couldn't be read, so it may be failing. Copy what you can to a computer."
- Out of memory: **The card couldn't be checked.** "This player ran out of memory checking a card this large. Check it on a computer."

**After a repair** (sheet, once the session is up):
- **The card is repaired.** "A second check found nothing wrong. Oasis now looks for changes in your library." Where pieces were kept: "Pieces it couldn't place are in the LOST+FOUND folder" (exFAT), or "…in FSCK files at the top of the card" (FAT, the names `fsck.fat` gives them).
- **Some problems are left.** "Repair it on a computer, or copy what you can to a computer and format it."
- **The repair didn't finish.** (the marker, at a start) "Oasis won't try again by itself. Check the card again, or use a computer." Said once; the marker goes after that, the request having long gone.

**Refusals,** said in the sheet with **OK**, with Format card's words where they fit:
- "There's no card in the player."
- "The card is shared with your computer. Eject it there first."
- "Oasis can't tell for sure which card this is, so it won't check it."
- "The card is busy: a backup is being made, or another program has it open. Try again in a moment."
- "Oasis checks exFAT and FAT32 cards. Check this one on a computer." (NTFS, ext or not read)
- "This player doesn't have the memory to check a card this large. Check it on a computer."
- For a repair, the card refusing writes: "The card won't take changes. It may be locked or worn out, so a repair can't help. Copy what you can to a computer." A no-change check of such a card is still allowed: it only reads.
- For a repair, the battery: "Charge the player to 50% first" or "Charge the player to 20% first", as the firmware update says.
- "This isn't the card you checked, so nothing was changed."

**During playback, the card turned read-only** (sheet, at the next lit screen): **This card has turned read-only.** "It plays, but nothing can be saved on it. Oasis can check it for damage." **Check card** and **Not now**. For a card refusing writes, a notice: **The card has stopped taking changes.** "It may be worn out. Copy what you can to a computer."

## The guards

Every check and repair passes these, looked at as the sheet opens, again when it is confirmed, and again at the top of the start just before the unmount. Any doubt refuses. Most are Format card's (D292), from `card_format_check()`:

1. The block device is the one on this player's own slot host, and only one.
2. Its type is `SD`, it has a CID, and it is the card confirmed: disk, numbers, size and CID.
3. It isn't lent to a computer, and no USB gadget holds it.
4. No backup is being made, and no other program holds a file on it (`card_held_elsewhere()`).
5. No partition of it is mounted anywhere but the card's place, and none is swap.
6. Its file system is exFAT or FAT32, read from the boot sector (`card_format_read()`).
7. The memory estimate fits (below).
8. It unmounts cleanly. If it won't, nothing runs and the start goes on with the card as it was.
9. For a repair only: the disk's `ro` is 0, the battery rule, and no repair marker of this card left from before that hasn't been said.
10. Last, the node opened exclusively (`O_EXCL` on the block device, as `card_format_open()` does), so the kernel refuses while anything holds it; the checker is given that node.

Format card refuses on the M1 Plus where Oasis runs from the card itself and the image has none. That reason does not apply here: the card's Oasis is copied to `/tmp` at each start (D216), and a check or repair erases nothing. **To be read on the unit:** whether `run-oasis.sh`'s copying of its log to the card every five seconds stops the unmount, and that Shanling's `mdev` does nothing when the card is unmounted and mounted again with no new partition table.

## A repair cut short

- The request is taken out of the environment before anything else, so a start that ends for any reason never runs it again.
- The marker on the player's own storage, written and synced before the unmount, is how a later start knows. It is keyed by the card's CID: another card in the slot is not this one's business, and the marker waits for its card.
- Found with its checker still running, the start waits for it. Found with none, the user is told once, the marker goes, and nothing is started. The user can ask for a check again, and a repair after it, as any time.
- Boot counting (D83, D107): a check or repair is part of one start, which stays up the minute it needs once the session is up. A start that dies during one counts as a failed start like any other.

## Memory

The checker is a child of the running Oasis, before its library opens: what it can use is what is free at that moment. Each check estimates its need from the boot sector before the unmount, refuses if that won't fit, and gives the child a matching `RLIMIT_AS`, so a wrong estimate ends the child with an allocation failure rather than waking the kernel's out-of-memory killer, which might take Oasis or the guardian instead. The limit counts the program's own mapping, which the child shares and does not fill.

**Estimates, from the sources' structures, not measured:**
- **exFAT (exfatprogs):** about three bitmaps of one bit a cluster, plus the folders being walked and the program's buffers. A 256 GB card with 128 KB clusters is 2 M clusters, 256 KB a bitmap: a few MB in all, for any card to 2 TB.
- **FAT32 (`fsck.fat`):** the whole FAT read in (4 bytes a cluster, and the second copy to compare), and an owner for each cluster (4 bytes on these 32-bit players), plus a record for each file and folder. Compás's rule, one FAT copy plus 8 bytes a cluster plus a quarter plus 2 MB, gives about 17 MB for 32 GB and 32 MB for 64 GB with 32 KB clusters, about 60 MB for 128 GB. Oasis's own Format makes FAT32 with 32 KB clusters at any size; Windows makes FAT32 only to 32 GB.

| Player | Memory | Known free | Likely to fit |
| --- | --- | --- | --- |
| RS2 II | 64 MB | about 25 MB free with Oasis's session running (D267) | exFAT any size; FAT32 to about 32 GB |
| R1 | 58 MB to Linux | to be read | the same, to be confirmed |
| R3 Pro II | 64 MB | to be read | the same, to be confirmed |
| AP80 Pro Max | 56,936 kB to Linux | about 15 MB free beside a running HiBy (D178); with Oasis alone, to be read | exFAT; FAT32 perhaps not to 32 GB |
| F28 | 57,764 kB to Linux | 34 to 38 MB free with HiBy stopped, before Oasis (F28-PORT) | exFAT; FAT32 to about 32 GB, to be confirmed |
| M1 Plus | 128 MB | about 93 MB free at boot (M1PLUS-PORT); Oasis's program and fonts in `/tmp` take part of it | exFAT; FAT32 to about 64 GB |

**To be read on the unit:** the free memory at the top of a start on each player (logged as the check begins, `MemAvailable` or, where the kernel has none, free plus buffers plus cache, as `session.py` reads it on the F28), and each checker's peak on real cards. If the 64 MB players fall short, the builder can look at starting the check earlier in the start, before the fonts and the interface are loaded.

## Testing

**On the PC first**, in WSL, against image files only, never a block device:
- A test like `tools/card-format-test.c`: the vendored checkers built for the PC from the same sources, images made by Oasis's own formatter and by `mkfs.exfat` and `mkfs.fat`, filled with folders and audio files whose hashes are kept, then damaged on purpose, one damage an image: the dirty mark alone; the two FATs differing; a cluster in two files; a lost chain; a file longer than its chain; a folder entry with a bad checksum (exFAT); the allocation bitmap disagreeing; a backup boot region differing; an image cut short (reads fail); an NTFS image and an ext4 image (refused). Each is checked (outcome as in the table above, nothing on the image changed, by its hash), repaired, and checked again: clean, and every file that was not damaged byte for byte the same.
- The guards against a made-up `/sys`, `/dev` and `/proc`: the disk's `ro` at 1, a CID that changed, a second card, a lent card, a marker left with a live and a dead process id, a memory estimate over what is free.
- The memory limit: a child given less than it needs ends with the out-of-memory outcome, and the parent goes on.
- The UI's offscreen test: each sheet, each refusal, the read-only sheet and notice, and the words in all languages at 480, 360, 320 and 240 wide, as `tools/asan-check.sh` runs them.
- `check-abi` for each toolchain, and the program's size before and after.

**Then on one player, at the user's word at that moment:** a spare card the user chooses, never the one with their library, in one player after that build passes `session.py check`. The card's damage is made on the PC as an image and written to the card by the user with their own card writer. Read from the player's log after each step: the free memory, the time, the checker's own lines and the outcome, compared with what the step should have left. The other players are tried as each is next plugged in, and their notes say which have been.

## Left to the builder

- Vendoring: exfatprogs 1.4.5's `fsck/` and `lib/` and dosfstools 4.2's `fsck.fat` sources, unchanged where possible, with each file's licence read and recorded. Both have a `main()`, globals and names that may meet Oasis's or each other's (Oasis's own `exfat_upcase.inc` among them): rename `main` and keep each one's symbols local (a partial link, or `objcopy`).
- Each checker's glibc needs against 2.16 (the F28), and their names printed in a C locale (exfatprogs converts with the locale; build `fsck.fat` without iconv).
- Whether `fsck.fat -w` (write at once rather than keep the changes in memory) is wanted for memory, measured on the PC.
- The exact lines each checker's outcomes are told by, pinned in tests.
- The modals' and actions' places in `ui.c` (the action bytes are full: Format card's steps share `A_ASK_RESET`), and the result sheets' layout at each width.
- The log's lines (`OASIS_CARD_CHECK …`), and a copy of the last checker's output in `/usr/data/oasis` for the user to send if asked.
- The decision row, at the next free number when it is written (`main` ends at D400; open PR 269 holds D401), and the Features, Players and Third-party pages.

## Decided with the user

- The design as written, and Check card offered at first on every player where Oasis runs alone, as Format card is, with the release notes saying which players it has been tried on (the user, 2026-12-16). Build plan: `docs/superpowers/plans/2026-12-16-card-repair.md`.
