# Roadmap and known gaps

What is built and tried today, player by player, is in [Features](FEATURES.md) and [Players](PLAYERS.md).

**Reached on November 5, 2026, with image 9: Oasis Core is the only interface on the player (OASIS-IN-IMAGE-PLAN, TEST-HISTORY).** The goal (the user, November 1, 2026): Oasis Core as the only thing installed on the RS2 II, SonixOS gone, Sonix's system layer kept as Oasis's backend. Until then Oasis stays a guest: it writes only under `/.oasis` (D21) and keeps its own copies of its data. Whatever SonixOS's interface does on this model that is wanted needs an Oasis page first: USB transfer of the card, firmware update from a file on it, and the rest. The RS2 II has no radio (`RS2II.md` in the Sonix repository), so nothing on it can use a network: no Wi-Fi or Bluetooth page, no streaming, no online lookup. The players with radios taken on after it, from the R1 on, have Wi-Fi and Bluetooth pages (D138 to D142).

## Milestone 1: library and playback (done)

Built and checked offscreen on the RS2 II on October 28, 2026 (`evidence/sonix-check-*.json`): 850 albums, 187 album artists, 11,107 tracks and 15 playlists from the card, with covers. The first full live session the same day worked end to end and ended cleanly (`evidence/session-live-*.json`).

- UI: the Sleeve pass (D22) is built and checked offscreen; volume shows on Sonix's 0-50 scale; a press whose release LVGL never reports no longer holds gestures and the back preview. The Customize editors, the album page's artist and the Home player card now follow it too.

- Done in code: browsing albums (A-Z with strip, Sleeves), artists, tracks, favourites, playlists (browse and play); real playback through Sonix's queue; Now Playing with real progress, seek and format; queue view, select, move, remove, play next, add to end; wheel volume, play/pause, next/previous, Fn, power tap (screen off) and hold (end); brightness slider.
- Settings, pins and Oasis's favourites persist between sessions (D25).
- Darwin and gain are real in sessions and handed back to Sonix's values at the end (D26).
- A session resumes the last queue and position, paused (D28).
- The screen turns off after a quiet spell (D29).
- Add to playlist and New playlist, kept by Oasis and put back after a library refresh (D30).
- The refinement pass: palette, type, cards, a Settings hub, Music settings on Home, the item sheet (D31); playlist order (D32); the Fn slider's stock and extra actions, key lock and vertical flip (D33); the screen off and on through the panel's power, and notices as cards (D34); the screen-off delay in seconds or minutes, slid or typed (D35); an easier Back swipe (D36) and larger text (D37).
- Search across artists, albums, tracks and playlists (D39).
- Playlists renamed, deleted, and their tracks removed or moved (D41).
- A held skip key seeks (D42); artists show their album counts (D43); an album's year and genre come from the library, its year the one it is sorted by (D44).
- Music settings: Album order as a drop-down; album counts, genre and track numbers as switches (D45).
- Albums of more than one disc as one list with disc headings, or a disc at a time (D46, D47).
- A letter picker on Artists, All tracks and Albums from A to Z (D48), and a decade picker on Albums by year (D50).
- Smoother scrolling: no list opened per artist row, covers made after a scroll, larger draw passes (D49).

## Brightness made operational (done)

**Done.** The slider drives the backlight wherever Oasis runs on Sonix's backend, in sessions and alone, and the level is kept across starts (D86); on the R1 the top level is never used (D165). Only the 38-second UI trial of 2026-10-28, which has no backend, keeps a preview. What follows is the record from before.

**Observed:** the user moved the brightness slider in test 08 and the physical screen did not change. **Cause:** `preview_brightness` only changes a label/model value. This is not a failed hardware write; no hardware write is attempted.

Status: in a dev session the slider reads the driver, maps its 0-max range to 5-100%, writes with readback, and the guardian restores the starting level on every exit path. Still preview in the 38-second trial.

Acceptance criteria:

1. Verify the installed RS2 II backlight interface, range and current value against the running device/backend. The existing Sonix source is an investigation input, not sufficient runtime proof.
2. Initialize the slider from real readback and map its range correctly. Never present a hard-coded 50% as the device's current value.
3. Apply bounded, responsive updates without rebuilding the panel. Handle unavailable/failed writes explicitly.
4. For a temporary UI trial, preserve the original brightness and restore it on normal exit, timeout and failure through the guardian. Test restoration before a visible trial.
5. Replace the preview notice for brightness only after the binding works. Keep gain labelled as preview until its separate integration is complete.

## Native integration

Each item is marked with what is in sessions now. What is still open is listed under Next at the end.

- Durable native preferences: Home/Music ordering, pins, counts, layout, theme and player placement; migrate/version settings. In sessions (D25): saved by what they are, older and newer files still load.
- Real card/library scanning, artwork and metadata; large-library performance and empty/error states. Sonix's library and covers on the user's card (850 albums, 11,107 tracks), with faster scrolling (D49). Scanning in sessions: the card, chosen folders at any depth, or what changed, by hand or at each session's start, and covers made ahead (D60); the library cleared and filled again without resetting the player, and covers straight from the cache (D61).
- Audio backend, queue/playback synchronization, real seek and playback state; replace demo media. In sessions through Sonix's queue (Milestone 1), resumed where the last session stopped (D28).
- Route-aware native gain with verified Low/Medium/High availability, volume limits and readback. Do not map this to a generic binary gain switch. Gain Low/Mid/High through Sonix's `darwin.c` (D26). The session starts at Sonix's volume for the socket in use, capped at 50%, and hands back Sonix's level (D21).
- Darwin page/backend preserving the RS2 II-specific filter catalogue, Darwin Ultra, NOS, Harmonic Controller, DSD gain and output-specific settings. In sessions (D26, D27), handed back to Sonix's values at the end.
- USB DAC input and output/transfer roles as separate validated modes with clear connection and exit states. USB audio out with the unplug pause (D55) and DAC mode (D56) are in sessions; the card exported to a computer (transfer) is Sonix's, outside a session. Since D73, Oasis shares the card itself.
- Hardware keys/volume ring, charging, lock/suspend/resume and interruption behavior. Standby (suspend to RAM when dark and idle) is in sessions (D51), a button lock for the dark screen with a choice of buttons (D52), the battery, charger, status LED and charge limit (D53), and a Power page for the charge switches and the status light (D54).
- A longer-lived package: the checked build installed on the card and started from SonixOS's Open Oasis key action (D58). The SonixOS side is a patch to apply and flash; until then `session.py launch` starts the installed copy. Eventual OS packaging comes later. The current ZIP is not firmware. **Since:** Oasis is in the firmware image from image 8 (D120, 2026-11-04) and the only interface from image 9 (D134, 2026-11-05).

Next, still open:

1. Done: Open Oasis from a button on the flashed SonixOS (build 011120261037) starts a session (D58).
2. Done: the library empty or being scanned says so on every page, with the way on (D62). A missing card is part of interruptions below.
3. Interruptions beyond the unplug pause (D55), such as a card taken out during a session or the battery running out while playing. **Since:** alone, Oasis looks after a card going and coming (D72) and switches the player off at an empty battery (D76).
4. Seen once, not reproduced: during a card scan on battery, the screen lit by itself with no picture until the scan ended. The session logs what it needs to tell why (D63). D74 fixed a lit, black screen with a known cause, but not this one for certain: here later wakes showed the picture, and after D74's bug they did not.
5. SonixOS's DAC mode still has the fault fixed in Oasis by D75 (the forced reconnect, no ids of its own). If it stays as the way back after step 6, the flash can carry those few lines in Sonix. **Since:** moot on the RS2 II, which has no SonixOS from image 9 (D134); the R1's image keeps SonixOS 1.3.0 unchanged (D166).

## Replacing SonixOS: what was missing (done 2026-11-05)

Surveyed November 2, 2026, against SonixOS's interface on this model (the radio's parts are not on it). What a session leans on SonixOS for today:

Needed before SonixOS can go:

1. **Starting by itself.** Done: steps 1 to 6 below, then images 8 and 9. Oasis runs from the card (`/.oasis/session`), started from SonixOS, whose process it pauses to borrow the screen, the touch and the buttons, and hands back at the end. It needs a mode with no `sonix_player`: started at boot by the firmware in `sonix_launch`'s place, running from the player's own storage, doing the system start-up it now leaves to SonixOS (`system_start_services`: mounting the card, and what else that brings). Flashing goes through the stock route (`rs2ii.upt` on the card, `bootmode.sh Recovery`); while this settles, the image should keep SonixOS as a way back.
2. **USB transfer.** Done (D73). A computer on the cable gets the card from SonixOS (`usb_dev_mass_storage.sh`), and nothing fills the card otherwise: books and podcasts come this way. Oasis cannot give the card up while it runs from it, so this comes after 1.
3. **Power off and restart.** Done (D76). Holding power ends a session; an empty battery is handed back to SonixOS to switch off (`battery_low` in `session.c`). Oasis needs its own power menu, and the 1 % shutdown SonixOS has (`lowbattery.c`), since a flat cell otherwise resets and reboots into itself.
4. Done (D72). **The card out and in** while running (open item 3 above): also not testable until 1, as the program is on the card now.
5. **The date and time, set by hand.** Done (D77). There is no network to set them, and the clock is lost at power off; Sonix keeps a last-seen time and has a page for it (`timeset.c`). Dates on episodes and files lean on it.
6. **Firmware update from a file on the card** (`firmware.h`, `fwupdate.c`): how later versions, of Oasis too, get on. Built (D109), with checks SonixOS's page does not make.

### Starting by itself: the plan

Read from the player on November 2, 2026:

- **What runs at boot.** `S92_03_start_music_player` runs `sonix_player.sh`, which sets `ulimit -s 1024` and `MALLOC_ARENA_MAX=1` and execs `sonix_launch /usr/bin/sonix_player`. `sonix_launch` is a small static launcher that takes any program and arguments, and reboots through init when that program ends, however it ends. Nothing else restarts the player: init respawns only the serial console.
- **What is left without SonixOS.** `sys_server`, `dbus`, `adbd` and `mdev` are started by init and stay. The card stays mounted, since a mount outlives whoever made it. The paused `sonix_player` holds about 16 MB of RAM that Oasis gets back.
- **Where Oasis can live.** The system partition (`mtd2`) is 45 MiB and 41.6 MiB of it is used, so Oasis (19 MB with its fonts and art) was taken not to fit beside SonixOS. Corrected November 4, 2026: the art is only for tests and the two fonts are already in the image, so it fits with 1.5 MB spare (OASIS-IN-IMAGE-PLAN). The data partition (`/usr/data`, `mtd6`) has 33.9 MiB free and is writable without flashing. Oasis's home is `/usr/data/oasis`, which would be the first exception to D21 and needs the user's agreement.

The steps, each one tried on the player before the next. A reboot is always SonixOS until step 6.

1. **Alone, on the card, no flash (D70).** `oasis-ui --standalone` runs with no stock process: nothing to pause, back up or hand back, and no time limit. `session.py alone --ready` stops `sonix_launch` and then `sonix_player`, and runs Oasis under that same launcher with the firmware's limits. Whatever ends Oasis reboots, and the reboot brings SonixOS back. The card stays as SonixOS mounted it.
2. **Off the card, no flash (D72).** Oasis in `/usr/data/oasis`, agreed by the user, and run from there, with its own card handling: mounting as `mount_sd` does, starting itself again when a card goes or comes, and the same interface on an empty library with none in. Sonix's `system_start_services` cannot be called as it is, as it would start a second set of input threads and open Sonix's `.local` databases. Before step 6, the log in `/tmp` needs a limit, as it grows in memory for as long as Oasis runs.
3. **USB transfer, no flash (D73), working, an unplug while shared included.** The card offered to a computer as a drive, a page while it is away, and the library looked over when it returns. This works only with step 2, as a program on the card cannot give the card up. If `S91adb_always` is taken out of the image at step 6, the controller has no gadget to say a computer has come, so this will need an empty card reader bound, as Sonix's `usb.c` does.
4. **Power, no flash (D76), working.** A power menu (off, restart) and Oasis's own shutdown at 1 %, replacing the hand-back to SonixOS. At step 6 Oasis also has to run the charging screen at its start, as `sonix_player` does (`chargescreen_run_if_wanted`), or the player switched off on a cable has nothing to restart into.
5. **The clock, no flash (D77), working.** A page to set it, and the last time seen kept across a power off, as `timeset.c` does.
6. **Starting at boot: the one flash, with the user's approval. Plan in [FLASH-PLAN.md](FLASH-PLAN.md); stage 0 done (D83). Done: flashed 2026-11-02, Oasis at every power-on from 2026-11-03.** The image changes only `sonix_player.sh`, which starts `/usr/data/oasis/oasis-ui --standalone` when it is there and SonixOS otherwise. Two ways back are built in: a key held at boot starts SonixOS, and so does a run of starts that never reach a ready screen, so a bad build cannot become a boot loop. What SonixOS does at a cold boot and a session never saw (the output's mixer settings, the backlight, the clock) is found and done here. SonixOS still has next under the knob (D71); if the user wants it to match while it stays as the way back, this flash can carry that one-line fix in Sonix's model table.
7. **Updates from the card, no flash.** A new Oasis copied from the card into `/usr/data/oasis`, which also answers item 6 above for Oasis. Updating the firmware itself stays a separate path. Built (D107).
8. **SonixOS out of the image.** Done: image 9, flashed 2026-11-05 at the user's word (D134). Only when the user decides, and only after everything above and the kept features have held up in daily use. Oasis goes in the system partition first, with SonixOS still there, as the settings partition can be erased at a failed mount, which happened once. Plan: [OASIS-IN-IMAGE-PLAN.md](OASIS-IN-IMAGE-PLAN.md).

In SonixOS and not in Oasis. The user chose (November 2, 2026) to keep EQ, Files and Lyrics, and to let Books go:

- **EQ, PEQ and MSEB, working (D78, D79).** Pages for all three, on Sonix's engine, with presets in `/.oasis`; the Equalizer's are GraphicEQ files in `/.oasis/EQ`, its import and export (D363). AutoEq's search is left out, as there is no network.
- **Files, browse and open working (D82).** Folders, playing a folder, text and pictures. Read-only by the user's choice: rename, delete, move, copy and new folder are left to a computer, over USB. Since 2026-11-13 it deletes and moves (D229).
- **Books**, not kept: the EPUB reader (`gui/ebook`).
- **Lyrics, working (D81).** A page off Now Playing, timed or not, from `.lrc` and `.txt` files beside tracks and from the tags. Online search is left out, as there is no network.
- Not yet decided, **buttons**: remapping them; Oasis has the Fn slider's action and the buttons with the screen dark. Chosen and built since (D117).
- **Smaller ones**: languages, keyboard layouts, the screensaver, the boot logo, a page of system details and the second card slot's state; Sonix's own "use track artist" and similar library settings. Chosen and built (D113 to D119, 2026-11-04).

## Product refinements

- **The cover wall follows the music, after the system works (the user, November 4, 2026).** With nothing playing, today's column of covers (D110). With music playing, the iPod's look: one album, large, the one playing, panning slowly behind the menu's edge. A still of it was tried on the player at 678 px, decoded from the original, and it looks right, but cropped it cuts the cover's words, so it depends on the pan. Built (D121): 19 % of the processor while it drifts and being looked at, nothing extra with the screen dark. How it feels is for the user to judge on the player.
- **The album behind the menu (the user, November 4, 2026):** built (D123), frosted unless changed, with see-through and solid as choices. Clearer since (D125), about 10 px of blur, and the user says it looks right on the player.

- Retain optional workflows; continue visual cleanup based on hands-on feedback.
- The iPod's row of covers back, as Sleeves (D190 to D192, named in D259; merged into `main` by PR #9 on 2026-11-10): a Music section for every album, a choice on an artist's page, perspective drawn by flow.c, the turn to the tracks; measured on the players. A pass over every screen was made on November 1, 2026 (D59).
- Validate gesture thresholds, cancellation, animation and input handling across screens and long sessions. CPU render timings are not perceived-latency measurements.
- Expand configurable shade shortcuts using validated capabilities.
- Audiobooks (D67) and podcasts from the card (D68) are in. Deleting an episode from the player, which waited on the guest rule (D21, history on the RS2 II since image 9): built and tested on the PC (D280, 2026-11-19), from the episode's sheet with Files' question and Files' delete; not yet tried on a player. Still to do for them: an episode's chapter marks; audiobooks scanned by hand only, where they could join When Oasis opens; and filling the Podcast folder is left to the computer (gPodder and the like). Sonix's network side of podcasts stays unused unless a player with a radio is taken on.
- **The look, after D94 to D102, with the iPod classic and Apple's approach as the reference:** the slow pan across the covers, if the player can do it without cost; the iPod's row of covers back (D190, Sleeves); colored chips in Settings, as iOS has; a whole Home of the user's choice that is otherwise left alone. Also: a soft fade when album color changes, so it glides and does not snap, if the player can keep up; a medium weight of MiSans for row names; album color on Home's player card, which stays plain for now; audiobooks and podcasts where a cover has no color. Covers made after a scan (9 minutes on 848 albums) showed no progress anywhere: they now say how far they have got, "Making covers, 312 of 848" (D281), built and tested on the PC on 2026-11-19, not yet tried on a player.
- Themes: contrast raised and the small text a pixel larger (D65). A medium weight of MiSans would let more text be firmer without going bold.
- Validate compact layouts and additional HiBy/Shanling profiles individually. So far: the R1, the R3 Pro II, the AP80 Pro Max and the M1 Plus, all on `main` since D235 ([Players](PLAYERS.md)). Keep the three excluded M0 variants out of the initial target list.
- Decide the eventual distribution and integration plan after the standalone UI works. Decided: open source under GPLv3 on Sonix's engine, from a clean copy, when the user says (D135). Preserve third-party notices and dependency provenance.

- Music picked on the player (D327): built and tested on the PC, 2026-12-02. To try on a player with Wi-Fi, at the user's word: pairing with a real library, the time a full card's record takes to read, a long list scrolled over Wi-Fi, and a sync asked for and taken in, end to end. Left out for now: covers on its pages, and one pairing for both sync and sharing.

- **Loud pops at the start and end of every DSD track on a listener's RS2 II (hifi-dawson/oasis-core-firmware#27; mended in 1.0.0; the cause was the DSD stream restarting at each track).** **The listener on December 28, on 1.0.0 with DSD output back on DoP: the pops are "completely resolved".** How it went: The freeze in the same report is mended in 0.9.0-beta.25 (D488). The listener's answers (December 27): still there on beta.25, on both sockets, every time; gone with DSD output on PCM, which is the way round it for now; none with HiBy's own firmware. The listener's videos show DSD128 and DSD256. HiBy's player also sends DoP but keeps the stream open from one track to the next of the same format, where Oasis closes and reopens the card at every DSD track, and each start unmutes the FPGA in its DSD mode before any data runs. A trial build that keeps it open, `46757092` on the fork's local branch `dsd-stream-kept` (`3ec61df`), passed `session.py check` and is installed on the user's RS2 II since December 27. Test tracks at DSD128 and DSD256 are on its card (`Music/DSD pop test`, from `tools/dsd-tracks.c`). The user heard pops there with Gapless playback off, when the stream restarts at each track as on beta.25, and none with it on (December 27). A second trial, `ebced8b6` (`a29c6e9`, December 27), also keeps the stream open with Gapless playback off and over skips, seeks and short pauses, with DSD silence where there is no music. It passed `session.py check` on the RS2 II, which plays no DSD, and is not installed: it is in 1.0.0 (D489), released on December 27 at the user's word without a listening test first, and the listener was asked. It also mends a fault of beta.25, which left the converter told DSD when a paused DSD track gave the output up to a phone ([Test history](TEST-HISTORY.md)).
- **Two R1 listeners' requests (hifi-dawson/oasis-core-firmware#28 and #29; in 1.1.0, December 29, 2026):** Play and Shuffle on a genre's page (D493), and every sign on the keyboard with longer Wi-Fi passwords (D492). With them, a password holding a quote or a backslash reaches the radio as typed (D491). Still to try: a network with such a password, joined by a player.
- **Sort by pinyin and the percent in the battery icon (hifi-dawson/oasis-core-firmware#32; open).** Built and tried on an AP80 Pro Max on December 30, 2026 (D498, D499); not merged or released. The report's third wish, on AirPlay, was left out at the user's word.
- **A head-fi listener's two requests, on 1.1.0 on an RS2 II (open):** a Japanese kana keyboard (D514, with Search matching the two scripts, D515) and a switch for charging in DAC mode (D513). Built and checked on a computer and merged to main on December 30, 2026, and tried that day on an AP80 Pro Max; not released; the engine's two branches are on the fork. The user checked the AP80 Pro Max that day ("everything is good") and had the small line under the switch taken off (D516). Still to do: the switch on the other players; the current a player takes at HiBy's 100 mA while it plays, measured; the switch on the F28 once a trial shows its kernel stops the charge; kanji conversion, if it is wanted (the engine has a dictionary for it); ・ and 〜, which the fonts lack; the keyboards found in Settings' search by "japanese", "kana" or "romaji"; and, seen while checking, older than this work: "The new playlist starts with what you chose." is cut with dots at 360 wide and under when a playlist is made from a chosen item.
- **An AP80 Pro Max listener's report on AirPlay and Files (hifi-dawson/oasis-core-firmware#31; open; in 1.1.0).** Tried on an AP80 Pro Max on December 29, 2026 with a made-up sender: AirPlay back after a network drop or a new address (D495), its cover (D496), and Files' queue and playlist actions (D497). A plain drop did no harm there even before the change, so it is not known whether this is what the listener has. Still to be asked of the listener: whether AirPlay stutters, drops or goes from the phone's list, whether Bluetooth is on when it does, and whether switching AirPlay off and on mends it. Still to try: a real phone with a song and its cover, heard, and Wi-Fi switched off at the router and on again. A newer AirPlay is not planned for now: the player uses HiBy's own `shairport`, which is AirPlay 1, and an AirPlay 2 receiver would be a program of its own on a player with 64 MB of memory.
- **Covers in Files for files the library does not know (the user, December 18, 2026; not started, and not for now).** Files takes a row's cover from the library's cache alone (D406), so a file outside the music library keeps its icon: `Audiobooks`, `Podcasts`, a folder not chosen for music, a file not scanned yet. To add: for those rows only, the file's own picture, read off the main loop and only for rows on the screen, as SonixOS's folder browser does for every row (`browser.c`, `coverloader_request`, read at upstream `fe94fe7`). Rows the library knows stay as they are: the cache is the cheaper way, and it is what lets a one-album folder show its cover. Came up over issue 16 on the public firmware repository.

## The first beta and after it (the user, November 26, 2026)

- **In the first beta (firmware):** the HiBy R1, the HiBy R3 Pro II, the Hidizs AP80 Pro Max and the Shanling M1 Plus; the RS2 II, as it is. The Surfans F28 is later and not a priority; the TempoTec Variations V1 is left out for now (D306).
- **Before it:** each player's way in and way back tried on the owner's units, and a written guide for testers on how to do both, player by player; the public source copy (D135); signed update files with plain version numbers ([Release plan](RELEASE-PLAN.md), "Firmware"); the radios' features tried by hand by the user (AirPlay, DLNA, the Bluetooth receiver, AirPods, Wi-Fi sync).
- **After it, on the M1 Plus:** AirPlay and DLNA (Shanling's image has neither program), and USB DAC mode (its kernel lacks the pieces, D226). Not "Restart in the stock player": not wanted (D306). Its coaxial digital output (D494) switches and plays on the player, and waits for a try with a coaxial receiver ([The M1 Plus port](M1PLUS-PORT.md), section 7).

## Completed baseline

The user has accepted the latest page Back and shade motion direction, the icon shade organization, optional Music views/counts and customizable player placement. Test 08 remains a demo-only UI baseline. Repository creation/archiving does not imply completion of the integration tasks above.

## DAP sync with Oasis Core on a computer (D220)

The player's half of plays, favourites and places is written (snapshot as the card is lent, `to-player.json` taken
in as it comes back) and host-tested, not yet built for a player, when this was written. **Since:** built and tried on the RS2 II with Oasis Core Beta on a Mac (D220, 2026-11-12), and Sync with Oasis built and tried (D224, 2026-11-12 and 13). The next steps as they were:
- Build it with `Makefile.sonix` and run `session.py check`, then a share to a Mac running Oasis Core Beta and back:
  a play on the player counts once on the Mac after two syncs; a favourite changed on either side shows on the other.
- **Sync with Oasis:** the sheet for a computer on the cable offers it first; the card goes as a sync, the computer
  syncs and ejects, and the player reads again only the folders `sync.json` lists, with a page saying what came.
- Book places across the parts of a folder book, measured replay gain and presets back to the computer. Not recorded as done.
  **Presets since:** the user's parametric and graphic EQ presets go to the computer with the snapshot and the
  computer's agreed list comes back (D362, 2026-12-10), built and host-tested, not yet tried on a player or with a
  computer; MSEB presets stay on the player.

