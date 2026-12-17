# Feature parity across Oasis Core

Read on 2026-11-14. What each Oasis Core product has that the others lack, and which gaps are worth closing. The aim, in the user's words: "get all of them to have as much of the same features and settings as possible (within reason)", leaving out what belongs to one device, such as Darwin.

The four products:

| Short name | Product | Repository | Code read |
| --- | --- | --- | --- |
| Firmware | Oasis Core for HiBy and Shanling players | this one | `main` 55d21a7 (RS2 II, R1, R3 Pro II), `feature/ap80-line-out` 01906c3 (AP80 Pro Max), `feature/m1plus-port` 6bf23a3 (M1 Plus) |
| Launcher | Oasis Core for Android | `the Launcher` | `main` e16117e (0.1.44) |
| Mac | Oasis Core for Mac | `the Mac app` | `main` 8fb9eb2 |
| Windows | Oasis Core for Windows | `the Windows app` | `main` 0c1316a |

Every feature and every Settings row of each product, with its options and default, is in the four lists this page was made from:

- [Firmware, by player](parity/firmware.md) (217 rows; its Part B is the HiBy and Shanling comparison in full)
- [Launcher](parity/android.md) (182 rows)
- [Mac](parity/mac.md) (233 rows)
- [Windows](parity/windows.md) (224 rows; its Part B is every difference from the Mac)

The lists were read from the source, not from the docs. They say what the code has; "untested" and "built" mark what has not been tried on a device. Where a list is silent about something the others have, this page says "not found" and the row wants a second look before work starts.

## 1. The firmware: HiBy and Shanling

The five players share one code base. As read on 2026-11-14 there were three code lines, with the same Settings rows on each (184 on `main` and on the M1 Plus branch, 183 on the AP80 branch); since the merge of D235 that day there is one, `main`. What differs comes from four causes, and only the last is a real gap.

**Hardware, leave as it is.** The RS2 II has no radios, so no Wi-Fi, Bluetooth, AirPlay, DLNA or Wi-Fi transfer. The Fn slider and the second card slot are the RS2 II's alone. The R1 has no Previous key and no 4.4 mm socket. NOS, DRE, DSD gain compensation and the filter lists follow each converter. The M1 Plus installs firmware through Shanling's own updater, lends its card in ADB's place, and takes its player ID from its Wi-Fi address.

**Small screen, decided.** On the M1 Plus (320x480): Larger controls off at first, compact type, rows without "..." (a hold opens the same menu), no Up next button in the bottom bar, no next-track card on Now Playing, the keyboard edge to edge (D201, D204, D221, D231, D233). Every action still has a way to it.

**Branch lag, closed in the code by D235.** `feature/m1plus-port` already held `main` and the AP80 port, and was merged into `main` on 2026-11-14 at the user's word: one code line for all five players. **On every player since 2026-11-14.** The merged build `db5bf092` passed `session.py check` on the RS2 II, R1, R3 Pro II and AP80 Pro Max and was installed on each; the M1 Plus already ran the merged code. What each gained, none of it tried by hand yet:

| Who gains | What |
| --- | --- |
| AP80 Pro Max | Sleeves and its settings, the six album orders, DAP sync and Sync with Oasis, Files' delete and move, line out from `main`'s own code (to be tried again there), the Mac card-sharing fix, quiet scans |
| RS2 II, R1, R3 Pro II | The password eye (D221), the Wi-Fi join fixes (D222), the Wi-Fi transfer lister (D227), the held-card check (D209), frame pacing and the idle loop (D232, D234), the converter page named "DAC" (D181), DAC choices saved at once (the R1 loses them today) |

**Real gaps.**

| # | Gap | Player | Size | What it needs |
| --- | --- | --- | --- | --- |
| 1 | ~~No DAC page; the pull-down's gain buttons, Now Playing's format chip and three button actions do nothing~~ **Closed by D236 (2026-11-14)**: the R3 Pro II has the R1's DAC page and its gain works | R3 Pro II | done | Tried on the player by its log; not yet by ear |
| 2 | ~~Software update from the card shows but cannot replace the program~~ **Closed in the code by D315 (2026-11-26)**: the install writes the card's copy and keeps the one before, and `run-oasis.sh` falls back after failed starts | M1 Plus | done on the PC | Tried on the PC (`tools/update-test.c`, `tools/m1plus-run-test.sh`), not yet on the unit; the new `run-oasis.sh` goes on the card once by hand |
| 3 | ~~Wi-Fi and Bluetooth tiles not in the pull-down at first~~ **Closed by D305 (2026-11-26)**: on at first, and once on settings from before | M1 Plus | done | With it, a smaller pull-down at 320 (D305) |
| 4 | ~~No "Restart in the stock player" in the power menu~~ **Not wanted (the user, 2026-11-26, D306)**: the official firmware is the way back | M1 Plus | none | Play/Pause held at power-on still gives the stock player for one boot |
| 5 | Wi-Fi transfer has no Move or Rename | M1 Plus | small | Shanling ships no `move` program; answer it inside Oasis as the lister is |
| 6 | ~~Boot logo row shows and has no effect~~ **Closed by D252 (2026-11-15)**: no row where the firmware's boot script never shows Oasis's logo | M1 Plus, AP80 Pro Max | done | D270 makes the AP80's image carry the boot screen; flashing it, and the M1 Plus, are still to do. A logo of Oasis's own there needs a new image, and so a flash |
| 7 | Status light setting missing. **R1: closed by D279 (2026-11-19)**: the row and its red and blue PWM LEDs, each setting tried on the R1 by its LEDs' nodes. **M1 Plus: closed in the code by D305 (2026-11-26)**: its KTD2026 through Shanling's own module, the colours not yet seen on the unit | M1 Plus | done in the code | Oasis drives the RS2 II's LED chip and, since D279, the R1's LEDs, as each player's `device.c` row says; the M1 Plus has a KTD2026, not driven |
| 8 | ~~Oasis does not start by itself~~ | R3 Pro II | done | Flashed on 2026-11-15 (D242): Oasis at power-on from its image, SonixOS kept as the way back |
| 9 | ~~No charging screen when powered on by a cable~~ **Closed by D250 (2026-11-15)**: Sonix's screen from `ap80-boot.sh`, no flash needed | AP80 Pro Max | done | Tried on the player from Power off with the cable; a start by plugging in a player that is off not yet tried |
| 10 | AirPlay and DLNA hidden | M1 Plus | large | Shanling's image has neither program. **After the first beta** (the user, 2026-11-26, D306) |
| 11 | No USB DAC mode | M1 Plus | large | Missing kernel pieces (D226). **After the first beta** (the user, 2026-11-26, D306) |

**Not tried, so not known.** Line out with a cable, USB audio out and the charging screen on the M1 Plus; the charge switches on the R3 Pro II (since settled: D238 gives it the limit, D243 the slower charge, the second not tried yet). AirPlay, DLNA and the AirPods page are untried on every player; the Bluetooth receiver has been tried on the AP80 Pro Max alone (2026-12-12, D369). Files' delete and move and Software update have been tried on the RS2 II and, since 2026-11-14, the R3 Pro II; sync on the RS2 II only. The player columns in [the firmware list](parity/firmware.md) mark each one.

## 2. Firmware, Launcher, Mac and Windows

### The same everywhere

Home's cover wall with the playing album; pins; customizing Home's and Music's places; Music as tiles or list with counts; the album page and its switches (year, genre, detailed, multi-disc); the letter and decade strips; Sleeves, also on artist pages; Now Playing with album colour, the heart, swipe to skip and Immersive Now Playing; Up next with Play next and Add to queue; playlists with the seven orders and M3U files kept in step; favourites; audiobooks and podcasts with skips, speed and the sleep timer; Resume, Albums play in order, Stay paused when skipping, Crossfade (the same seven choices); the 10-band equalizer with the same presets; the parametric EQ; channel balance; volume limits by output; lyrics from `.lrc`, tags and `.txt`; search over artists, albums and tracks; Files; the themes Oasis Core, Day and Night; play counting (half the track or 4 minutes). Windows matches the Mac row for row on every Settings page except those in the last table of this section.

Nothing has an accent colour choice or a speed for music. That is parity too.

### Where they differ

"yes" = there. "no" = not there. "n/a" = belongs to another kind of device. Bold marks a gap worth closing.

**Library and browsing**

| Feature or setting | Firmware | Launcher | Mac | Windows |
| --- | --- | --- | --- | --- |
| Choosing several rows (D155) | yes | **no** | yes | yes |
| Organize: use track artist, split artists and genres, artists not to split, join albums | yes | **no** (Ignore articles only) | yes | yes |
| All artists (guests included) | yes | **no** | yes | yes |
| Track details page | yes | **no** (a format line in the menu) | yes | yes |
| Star ratings | yes, in a track's menu (D290) | yes | yes | yes |
| Smart playlists | no | yes | yes | yes |
| Album order "Recently added"; recently added on Home | order yes (D288); on Home no | no | yes | yes |
| Shuffle all as a place | yes (D286) | yes | yes | yes |
| Playlists in search | yes | **no** | yes | yes |
| Statistics and Duplicates | yes (D291) | yes | yes | yes |
| Files: delete and move (D229) | yes | **no** (read-only) | no (Finder does it) | no (File Explorer does it) |
| Save Up next as a playlist | yes (D285) | no | yes | yes |
| Reorder Up next | yes (earlier, later) | **no** | yes (drag) | yes (drag) |
| Tracks pinned to Home | yes | no | no | no |
| Tag editing, details found online, tag backups | no | no | yes | yes |
| Playlist folders, track columns, quality filter | n/a | n/a | yes | yes |

**Now Playing and playback**

| Feature or setting | Firmware | Launcher | Mac | Windows |
| --- | --- | --- | --- | --- |
| Signal path sheet (what happens to the sound) | yes, a page from the chip (D289) | yes | yes | yes |
| Bit-perfect switch | no (nothing resamples) | yes | yes | yes |
| Sleep timer for music | yes | **no** (books and episodes only) | yes | yes |
| Sleep timer: End of track | yes (D283) | no | yes | yes |
| Gapless switch | yes | no (always on) | yes | yes |
| Replay gain: Track when shuffled | yes | **no** | yes | yes |
| Replay gain: pre-amp | yes (D287) | **no** | yes | yes |
| Replay gain: measuring | yes | no (reads tags) | yes | yes |
| Volume at start | yes | n/a (Android's volume) | yes | yes |
| Next track on Now Playing, as a switch | yes | no (always shown) | yes | yes |
| Album colour, as a switch | yes | no (always on) | yes | yes |
| Immersive Sleeves (D192) | yes | **no** | yes | yes |
| Rewind after a pause | on/off, books and podcasts apart | Off / 3 / 5 / 10 s, one for both | on/off, apart | on/off, apart |
| Lyrics found online (LRCLIB) | no | yes | yes | yes |

**Sound**

| Feature or setting | Firmware | Launcher | Mac | Windows |
| --- | --- | --- | --- | --- |
| DSD playback | yes (DoP or PCM) | **no** | yes (PCM or DoP, level) | yes |
| Parametric EQ filters | 10 | 10 | 20 | 20 |
| Parametric EQ: export | not found | yes (0.1.157, 2026-11-24) | yes | yes |
| MSEB | yes | no | no (left out on purpose) | no |
| An EQ with Bit-perfect on | n/a | Bit-perfect keeps the EQs off | allowed; the device stays at the file's rate | allowed |
| Line out (D193) | yes | no | n/a | n/a |
| Ogg Vorbis, Opus, WavPack | not checked | not checked | yes | **no** (listed, do not play) |

**Network and sync**

| Feature or setting | Firmware | Launcher | Mac | Windows |
| --- | --- | --- | --- | --- |
| Play to a network player (DLNA) | no | yes | yes (beta) | **no** (phase 7) |
| Be a network player (DLNA receiver) | yes on HiBy systems, untried; not the M1 Plus | yes | no (on hold) | no |
| Browse media servers | no | yes | no (on hold) | no |
| Sync with a computer: the computer's side | n/a | n/a | yes (beta) | **no** (phase 7) |
| Sync over Wi-Fi | **no** (planned) | yes | yes | no |
| Ratings carried by sync | yes (D290) | yes | yes | no |
| Equalizer presets kept the same at each sync (since 2026-12-10) | yes, received and sent back (0.9.0-beta.9) | yes (0.1.446) | yes, Pro | yes, Pro |
| Wi-Fi transfer page | yes | no | n/a | n/a |

**Appearance and system**

| Feature or setting | Firmware | Launcher | Mac | Windows |
| --- | --- | --- | --- | --- |
| Larger text, Larger controls, Reduced motion | yes | **no** | yes | yes |
| Theme: Automatic | yes (by the clock, D282) | yes | yes | yes |
| Languages | 12 | English | English | English |
| How often the wall's covers change, as a setting | yes (Automatic, 2 to 30 s, D284) | no (5 s; 3 s wide) | yes (Automatic, 1 to 15 s) | yes |
| Backup and restore of settings | yes | **no** | yes | yes |
| Reset all settings; Write a log | yes | **not found** | yes | yes |
| Quick controls tiles | yes (pull-down) | n/a (Android's shade) | yes | yes |
| Software update | yes, signed (D315); the M1 Plus's install built, not yet tried on it | no (left out by the user) | yes (no release yet) | yes |
| Screensaver (D118) | yes | yes | no (Fullscreen Cover Wall) | no |
| First-run tips | pinning tip only | **no** (planned) | **no** (planned) | yes |
| Licenses page | yes | **not found** | lists WavPack only | yes |

**Defaults that differ**

| Setting | Firmware | Launcher | Mac and Windows |
| --- | --- | --- | --- |
| Album order | Year, oldest first | A to Z | Year, oldest first |
| Player card on Home | off | on | off |
| Show track numbers | off | off | on |
| Keep M3U files in step | on | on | off (needs a folder chosen) |
| Home | Cover wall | Cover wall | Pins and recently added |

**Windows against the Mac.** Not ported yet: network players, all of DAP sync (devices, Wi-Fi sync with the Launcher, MTP, Send to), Import from Apple Music (as a Library.xml), WavPack, SACD ISO tracks in the library, a beta channel. Windows cannot play Ogg Vorbis or Opus. Windows has and the Mac lacks: first-run tips, Import from the Mac (the Mac is to get Import from Windows). The rest of [the Windows list's Part B](parity/windows.md) is Windows doing the same thing its own way.

## 3. Gaps worth closing, by product

Ranked within each product. Sizes are rough.

### Firmware

1. **One code line for five players.** Done in the code: `feature/m1plus-port` merged into `main` on 2026-11-14 (D235), which closes the branch lag in section 1. Every player runs it since 2026-11-14: the RS2 II, R1, R3 Pro II and AP80 Pro Max as `db5bf092`, each after `session.py check` on the player, and the M1 Plus as `bc2fa4cb`. **Left:** try by hand what each gained, above all Sleeves, sync, Files and line out on the AP80 Pro Max.
2. **The R3 Pro II's DAC page and gain** (section 1, gap 1). Done: D236, 2026-11-14.
3. ~~**Star ratings**: kept on the player, in the track menu, carried by sync. Medium. Ratings then round-trip across every product.~~ Done: D290, 2026-11-19, PC-tested.
4. ~~**A signal path sheet** behind Now Playing's format chip: the file, what is on (EQ, parametric EQ, MSEB, replay gain, crossfade, balance), the output and the converter. Medium. The page the other three have.~~ Done: D289, 2026-11-19, PC-tested.
5. **The M1 Plus small pass** (section 1, gaps 2 to 6). Gap 3 closed and the status light done in the code by D305; gap 4 not wanted (D306); Software update's install on the card (gap 2) built by D315, to try on the unit; left: Wi-Fi transfer's Move and Rename (gap 5).
6. **A small settings pass**: theme Automatic (by the clock, D282), sleep timer End of track (D283), how often the wall's covers change (D284), Save Up next as a playlist (D285) and Shuffle all as a place (D286) are done, PC-tested, on 2026-11-19. Replay gain pre-amp (D287, on a Sonix branch made for it) and album order Recently added (D288) followed the same day.
7. Later, to decide: status light on the M1 Plus (the R1's is done, D279); smart playlists (shown from the computer's sync before an editor is built); lyrics found online on the players with Wi-Fi; Wi-Fi sync (already planned). Music picked on the player, from a paired computer's library, is built in the firmware (D327, 2026-12-02, PC-tested), as on the Mac. Statistics and Duplicates are done: D291, 2026-11-19, PC-tested.

### Launcher

1. **DSD playback.** Large. The one kind of music the other three play and this one cannot.
2. **Choosing several rows** (D155). Medium.
3. **Backup and restore, Reset all settings, Write a log.** Medium.
4. **Larger text, Larger controls, Reduced motion.** Medium.
5. **Organize and All artists**, so the library is grouped the same way on every product. Medium.
6. **A small pass**: sleep timer for music; replay gain's Track when shuffled and pre-amp; a Gapless switch; switches for album colour and the next track; Immersive Sleeves; reorder Up next; playlists in search; a Track details page; a Licenses page; Files' delete and move.
7. **Defaults brought in line**: album order to Year, oldest first; the player card off. For the user to say.
8. Later, to decide: measuring replay gain (sync already brings the Mac's values); first-run tips (planned); languages.

### Mac

1. **The Licenses page**: add libmtp, libusb, LAME and mpg123. Small, and owed.
2. **First-run tips** (planned; Windows has them).
3. **Import from Windows** (asked for, not built).
4. To decide: the DLNA receiver and media servers (on hold; the Launcher has both); languages.

### Windows

1. **DAP sync** (phase 7): devices, Sync with Oasis, Wi-Fi sync with the Launcher, MTP, Send to. Large, planned.
2. **Network players** (phase 7). Planned.
3. **Ogg Vorbis, Opus and WavPack playback; SACD ISO tracks in the library.**
4. **Import a Library.xml** (phase 8).

### Across all four, for the user to decide

- **The parametric EQ's size**: 10 filters on the players, 20 on the computers. A 20-filter preset does not carry to a player.
- **An EQ with Bit-perfect on**: the Launcher keeps the EQs off while Bit-perfect is on; the Mac and Windows allow both and say so in the signal path.
- **Rewind after a pause**: one switch per kind (firmware, Mac, Windows) or one length for both (Launcher).
- **The defaults in the table above.**
- **Languages**: the firmware's twelve are the source for the other three, once a native speaker has read them.

### Left as they are

- Converter pages (Darwin, CS43131, ES9219C, ES9069Q), gain, filters, NOS, DRE, line out, brightness, standby, key lock, button actions, the Fn slider: the player's hardware.
- Wi-Fi, Bluetooth, the shade, volume at start on Android: Android's own.
- Apps, Recent apps, the wheel, direct output, the maker's modes: the Launcher's role.
- Tag editing, details found online, Import from Apple Music, track columns, playlist folders, exclusive access: a computer's work.
- MSEB: HiBy's, on the firmware only; left out of the Mac on purpose.
- Software update on the Launcher: left out by the user.
- Files' delete and move on the computers: Finder and File Explorer do it.
