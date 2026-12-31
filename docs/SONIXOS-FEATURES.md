# What SonixOS has and Oasis does not

Written November 4, 2026, and decided with the user the same day. Taken from SonixOS's pages and its English language file, and checked against Oasis's code. SonixOS itself came out of the RS2 II with image 9 on 2026-11-05 ([OASIS-IN-IMAGE-PLAN.md](OASIS-IN-IMAGE-PLAN.md)), and what was not built by then went with it. Some of what is listed below as not built has been built since, marked with its decision; everything Oasis does today is in [Features](FEATURES.md).

## To build: the user's choice

Marked "in force" where the setting already applies in Oasis at the value SonixOS last gave it, with no way to change it.

| Feature | What it means here | State |
|---|---|---|
| Genres | A list to browse | Built (D113) |
| All artists | Oasis's Artists has always been album artists; this is the other list, guests too | Built (D113) |
| Most played | A list, and plays counted again | Built (D113) |
| History | What was played, with the day on each row | Built (D113) |
| Track details | Bitrate, size, file, disc, replay gain and the rest | Built (D113) |
| Music sleep timer | In the menu of what is playing | Built (D114) |
| Replay gain | Off, track, album, or track when shuffled | Built (D114) |
| Volume limit | For each of the 3.5 mm, 4.4 mm and USB-C outputs | Built (D114) |
| Channel balance | | Built (D114) |
| Auto power-off | When idle and not playing | Built (D114) |
| System details | Device, serial number, firmware and system versions, card size and state | Built (D115) |
| Second card slot's state | Shown with the system details | Built (D115); its music too, which SonixOS does not read (D411) |
| Factory reset | Oasis's settings, keeping music, library, volume and the time | Built (D115) |
| Screenshots | A choice for the Fn slider, for testing | Built (D115) |
| Log to the card | For testing | Built (D115) |
| Library settings | Use track artist, split artists, split album artists, split genres, artists not to split, join albums, ignore articles | Built (D116) |
| Button remapping | What each button does, double clicks, and the Fn button on a press and held | Built (D117); the wheel stays the volume |
| Keyboard layouts | A choice of layout for the on-screen keyboard | Built (D117), nine: two Japanese ones since D514, by the engine's own romaji and kana rows, without its kanji conversion |
| Screensaver | Album art or the card's pictures, when the screen wakes | Built (D118) |
| Choosing a boot logo | From a folder of pictures on the card | Built (D118) |
| Languages | The same 12 as SonixOS | Built (D119), written by Claude, not yet read by a native speaker |

## Not building: the user's choice

Metronome, the Game Boy emulator (Gearboy), the easter egg, theme packs, rounded corners on or off, and clock position.

## Not asked for

Neither chosen nor ruled out, so these go with SonixOS unless the user asks for them. "In force" as above: those stay at the value they have, with no way to change them.

- **Sound:** gapless on or off (in force, on; a switch since D168), volume steps, mono, crossfeed, soundfield, line out (built since, D193), DAC DRE (built since for the R1, D170).
- **Playing:** albums back to back, random album, a random track added to the queue, remember track and remember volume as switches (in force, both on; Resume where you left off and Volume at start since D168), go to the current track.
- **Browsing:** years, more ways to sort lists (albums in six orders since D191), deleting tracks (Files deletes since D229).
- **Playlists:** import from M3U, back up to a file (both since D154: playlists kept in step with `.m3u` files on the card).
- **Audiobooks:** bookmarks, a book's summary, chapter or book duration, sorting by recently listened or series.
- **Look:** accent color, status bar always on, other Now Playing layouts (Immersive since D174), a second album view.
- **Screen and power:** double tap to wake.
- **For a developer:** ADB on or off, a page of processes and memory.
- **Extras:** a welcome screen on the first start.

## Not on this player

The RS2 II has no Wi-Fi or Bluetooth, so these cannot work and are not offered: Wi-Fi setup and transfer; Bluetooth audio, AirPods and receiver; AirPlay; DLNA; SonixLink; Tidal; Qobuz; internet radio; Last.fm; podcast search, following and OPML; AutoEq's download; lyrics download; and firmware by download.

The players that have radios, from the R1 on, have Wi-Fi, Wi-Fi transfer, Bluetooth with its receiver and AirPods, AirPlay and DLNA (D138 to D142). SonixLink was left out by the user (2026-11-05), and the streaming services are not built.

## Chosen earlier

- **Books,** the EPUB reader: let go (November 2, 2026).
- **Files read-only** (D82, 2026-11-02): rename, delete, move, copy and new folder left to a computer over USB. Changed by the user on 2026-11-13: Files deletes and moves (D229). Rename, copy and new folder are still left to a computer.

## Already in Oasis, for comparison

Albums, artists, tracks, playlists, favorites, the queue, search, shuffle and repeat; audiobooks with authors, series, finished, speed, chapters and a sleep timer; podcasts from the card; lyrics; Darwin, its filters, NOS, harmonic and gain; EQ, parametric EQ and MSEB; USB DAC and USB transfer; Files; library scan and Library folders; themes, album color, larger text, flip, Home and Music arrangement and quick controls; brightness, screen off, standby, LED, charge limit and the buttons with the screen dark; the clock; the power menu; updates and firmware from the card.
