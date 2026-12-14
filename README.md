# Oasis Core

**A clean, music-first interface for dedicated audio players, inspired by the iPod Classic.** Oasis Core replaces the interface your player came with. It runs from the player itself, offline, with your music on a microSD card.

<p align="center">
  <img src="design/players/r3proii-home-playing.png" width="200" alt="Home: the menu beside the cover of the album that's playing">
  <img src="design/players/r3proii-now-playing.png" width="200" alt="Now Playing: the cover, the track, its format and the controls">
  <img src="design/players/r3proii-sleeves.png" width="200" alt="Sleeves: one album cover facing front, its neighbours turned away">
  <img src="design/players/r3proii-now-playing-immersive.png" width="200" alt="Now Playing, immersive: the art and the controls only">
</p>

<p align="center"><sub>On a HiBy R3 Pro II, read off its own screen. <a href="#on-each-player">On each player</a> shows the same pages on the others.</sub></p>

**Website:** [core.hifioasis.com](https://core.hifioasis.com/) · [The firmware](https://core.hifioasis.com/firmware) · [Support](https://core.hifioasis.com/support) · [Help test it](https://core.hifioasis.com/beta) · [HiFi Oasis](https://www.hifioasis.com/)

**Downloads:** [the latest release](https://github.com/hifi-dawson/oasis-core-firmware/releases/latest)

> **This is a beta.** It's free, it comes as it is, and it's still being worked on. Changing a player's firmware carries risk, and you do it at your own. Read your player's section below before you start.

## What it is

Oasis Core is firmware: the software that runs on the player. When it's installed, the player starts straight into Oasis Core, which looks after your library, playback and settings. Its engine is [Sonix Player](#built-on-sonix), which does the decoding and playback.

It runs on these players:

| Player | Screen | Wi-Fi and Bluetooth |
| --- | --- | --- |
| HiBy RS2 II | 480 × 800 | No |
| HiBy R1 | 480 × 800 | Yes |
| HiBy R3 Pro II | 480 × 720 | Yes |
| Hidizs AP80 Pro Max | 360 × 640 | Yes |
| Shanling M1 Plus | 320 × 480 | Yes |

### On each player

The same pages on three players, at one scale, so their screens show at their sizes: the HiBy R3 Pro II (480 × 720), the Hidizs AP80 Pro Max (360 × 640) and the Shanling M1 Plus (320 × 480). Each picture is read off the player's own screen.

| HiBy R3 Pro II | Hidizs AP80 Pro Max | Shanling M1 Plus |
| :---: | :---: | :---: |
| <img src="design/players/r3proii-home-playing.png" width="200" alt="Home on the HiBy R3 Pro II"> | <img src="design/players/ap80-home-playing.png" width="150" alt="Home on the Hidizs AP80 Pro Max"> | <img src="design/players/m1plus-home-playing.png" width="133" alt="Home on the Shanling M1 Plus"> |
| <img src="design/players/r3proii-now-playing.png" width="200" alt="Now Playing on the HiBy R3 Pro II"> | <img src="design/players/ap80-now-playing.png" width="150" alt="Now Playing on the Hidizs AP80 Pro Max"> | <img src="design/players/m1plus-now-playing.png" width="133" alt="Now Playing on the Shanling M1 Plus"> |
| <img src="design/players/r3proii-sleeves.png" width="200" alt="Sleeves on the HiBy R3 Pro II"> | <img src="design/players/ap80-sleeves.png" width="150" alt="Sleeves on the Hidizs AP80 Pro Max"> | <img src="design/players/m1plus-sleeves.png" width="133" alt="Sleeves on the Shanling M1 Plus"> |
| <img src="design/players/r3proii-now-playing-immersive.png" width="200" alt="Immersive Now Playing on the HiBy R3 Pro II"> | <img src="design/players/ap80-now-playing-immersive.png" width="150" alt="Immersive Now Playing on the Hidizs AP80 Pro Max"> | <img src="design/players/m1plus-now-playing-immersive.png" width="133" alt="Immersive Now Playing on the Shanling M1 Plus"> |
| <img src="design/players/r3proii-album.png" width="200" alt="An album on the HiBy R3 Pro II"> | <img src="design/players/ap80-album.png" width="150" alt="An album on the Hidizs AP80 Pro Max"> | <img src="design/players/m1plus-album.png" width="133" alt="An album on the Shanling M1 Plus"> |
| <img src="design/players/r3proii-artists.png" width="200" alt="Artists on the HiBy R3 Pro II"> | <img src="design/players/ap80-artists.png" width="150" alt="Artists on the Hidizs AP80 Pro Max"> | <img src="design/players/m1plus-artists.png" width="133" alt="Artists on the Shanling M1 Plus"> |
| <img src="design/players/r3proii-quick-controls.png" width="200" alt="Quick controls on the HiBy R3 Pro II"> | <img src="design/players/ap80-quick-controls.png" width="150" alt="Quick controls on the Hidizs AP80 Pro Max"> | <img src="design/players/m1plus-quick-controls.png" width="133" alt="Quick controls on the Shanling M1 Plus"> |
| <img src="design/players/r3proii-dac.png" width="200" alt="The converter's own page on the HiBy R3 Pro II"> | <img src="design/players/ap80-dac.png" width="150" alt="The converter's own page on the Hidizs AP80 Pro Max"> | <img src="design/players/m1plus-dac.png" width="133" alt="The converter's own page on the Shanling M1 Plus"> |

Every picture is in [design/players](design/players/), and the PC preview's pages are in [design/screens](design/screens/).

## What it does

- Your library: albums, artists, genres, playlists, favorites, audiobooks and podcasts, with search, and Sleeves, every cover in a row as the iPod showed them
- A home screen with a cover wall that follows what's playing
- Now Playing with album color, lyrics, swipe to skip, a volume bar beside the wheel, and an immersive layout
- Each player's own converter page (Darwin on the RS2 II), equalizer, parametric EQ, MSEB, replay gain measured on the player, line out and volume limits
- Playlists kept in step with `.m3u` files, and Files, which deletes and moves
- USB DAC mode, USB transfer, and updates and firmware installs from the card
- Wi-Fi and Bluetooth on players that have them
- Sync with [Oasis Core Player](https://core.hifioasis.com/player) on a Mac or PC: plays, favorites, playlists and places, and updates brought to the card
- 12 languages

## Two kinds of file

Oasis Core comes as two kinds of file. You need the first once, and the second from then on.

| | The image | The update file |
| --- | --- | --- |
| What it is | A whole system for the player: its maker's own system, with Oasis Core put in to start in place of the maker's interface | Oasis Core's program alone, signed by Oasis Core |
| Named | Your player's own firmware name: `rs2ii.upt`, `r1.upt`, `r3proii.upt`, `ap80max.upt`, or `update.bin` on the M1 Plus | `Oasis-Core-Firmware-<version>-<program>.bin` |
| When | Once, to move the player off its stock system. Now and then again, when a release brings a new one ([the RS2 II's 100 volume steps](#100-volume-steps-moving-to-the-new-image)) | Every new version after that |
| How | Flashed through the player's own firmware update, as a maker's update is | Settings › Software update, from the card. Oasis Core Player can put it on the card at a sync, and players with Wi-Fi can download it themselves |

An update file is only for a player that already runs Oasis Core from its image. A stock player can't install one.

There are two programs, and each update file is for one of them:

| Program | Players |
| --- | --- |
| `hiby` | HiBy RS2 II, HiBy R1, HiBy R3 Pro II, Hidizs AP80 Pro Max |
| `m1plus` | Shanling M1 Plus |

Software update refuses a file that isn't signed by Oasis Core, a file for another program, and a file older than the version it's running.

## Before you start

- **Use only the image for your player.** Each image is built from that player's own system and is wrong for any other.
- **Charge the player to at least half.** Leave it alone while it installs: no buttons, and the card stays in.
- **Keep your player's stock firmware.** Download it from the maker's website before you start, and keep it safe. It's how you go back.
- **Back up the card** if there's anything on it you can't replace.
- **Check the download.** Each release lists every file's SHA-256 in `SHA256SUMS`. To see a file's: `Get-FileHash rs2ii.upt` in PowerShell on Windows, or `shasum -a 256 rs2ii.upt` on a Mac.
- **Learn your player's buttons below.** Some players have a button that does something you didn't mean when it's held as the player powers on. Each section says which ones.

Each image is repacked from its maker's stock firmware, as SonixOS's own images are, so it carries the maker's own system software. That part is the maker's, and it isn't covered by this repository's licence.

## Installing, player by player

Every player follows the same three steps: put the image at the top of the card, install it through the player's own firmware update, then wait. The first start reads your music, which can take a few minutes on a large library.

Each image is the one that runs on our own player of that model, with this release's program put in. [docs/PLAYERS.md](docs/PLAYERS.md) has the full detail for each player.

### HiBy RS2 II

1. Copy `rs2ii.upt` to the top of the microSD card, not into a folder. If a stock `rs2ii.upt` is already there, rename it first, for example to `rs2ii-stock.upt`.
2. On the player, start HiBy's firmware update from the card, as for a HiBy update.
3. Wait. It restarts into Oasis Core.

**Going back, or if it won't start.** See [Going back](#going-back-to-the-makers-firmware-sonixos-or-another-image). Its recovery key is the button under the volume knob, held at power-on.

**If it already runs Oasis Core** and its volume goes from 0 to 50, see [100 volume steps](#100-volume-steps-moving-to-the-new-image).

**Never hold at power-on** the lowest side button. It puts the chip into a USB mode with a blank screen. When that happened to ours, unplugging it and a long press of the knob brought it back, though not at the first try.

The RS2 II has no Wi-Fi, so its updates come from Oasis Core Player at a sync, or by hand (see [Updating](#updating)).

#### 100 volume steps: moving to the new image

From 0.9.0-beta.15, the RS2 II's image is built on HiBy's firmware 1.3, where the earlier ones were built on 1.2. With it the volume goes from 0 to 100 in steps of one, where it went from 0 to 50. The steps come from HiBy's own drivers, which are in the image, so **an update file alone doesn't bring them**. Without the new image, everything else in a new version still works, with 50 steps.

Software update can't install this image over an earlier one, because it has another kernel. It says that the file needs the recovery key. That's expected, and this is how:

1. **Update first.** Install the newest `hiby` update file through Settings › Software update, as usual. An update already on the player keeps running after the new image goes on, and one from before beta 7 doesn't know the new steps.
2. Download `rs2ii.upt` from the same release, and check its SHA-256 against `SHA256SUMS`. The recovery doesn't check that it's the right file for you.
3. On a computer, look at the top of the card. If there's an `rs2ii.upt` there, rename it, for example to `rs2ii-old.upt`. Then copy the new `rs2ii.upt` to the top of the card, not into a folder.
4. Charge the player to at least half. Put the card in, and take out the cable and your headphones.
5. Turn the player off. Hold **the button under the volume knob**, then press the knob to power on as usual. Keep the button held until the player starts updating. Never hold the lowest side button instead.
6. Leave it alone. It takes about a minute, and starts into Oasis Core by itself.
7. Turn the knob before you put headphones on: the volume now goes to 100.

**Your music, playlists and settings stay.** Your saved volumes, their limits and Volume at start are moved to the new steps once, at the same loudness, so the numbers change and what you hear doesn't: 30 of 50 becomes 55 of 100, and 39 becomes 68.

**To go back to 50 steps,** put an earlier `rs2ii.upt` on the card and use the recovery key in the same way. The volumes are moved back too, as long as the player runs beta 7 or later. Where a level has no match among the 50, it goes to the one below, never louder.

### HiBy R1

1. Copy `r1.upt` to the top of the microSD card. Rename any `r1.upt` already there first.
2. Start the update from the card. On HiBy's firmware, use its firmware update. On SonixOS, use Settings › System › Update firmware › From SD card.
3. Wait. It restarts into Oasis Core.

**For one start without the installed update.** Hold Volume down as you power it on. The image's own Oasis Core starts, passing over any update installed since.

**Going back to HiBy's own firmware.** Use the recovery key: [way 2](#2-the-recovery-key-at-power-on-hiby-rs2-ii-r1-r3-pro-ii-hidizs-ap80-pro-max), Volume up held at power-on. Oasis Core's Software update can't install HiBy's firmware on this player, as it has a kernel of its own; Software update goes back to SonixOS only ([way 1](#1-from-oasis-core-software-update-same-kernel-only)).

**If it won't start.** The recovery key too: Volume up, held at power-on.

**Never hold at power-on** the Next button. Don't hold power for more than a second: at six seconds it cuts the power. And keep any other player's `update.upt` off the top of the card, because the R1's recovery reads that name too.

### HiBy R3 Pro II

1. Copy `r3proii.upt` to the top of the microSD card. Rename any `r3proii.upt` already there first.
2. Start the update from the card. On HiBy's firmware, use its firmware update. On SonixOS, use Settings › System › Update firmware › From SD card.
3. Wait. It restarts into Oasis Core.

**For one start without the installed update.** Hold Volume down as you power it on.

**Going back to HiBy's own firmware.** Use the recovery key: [way 2](#2-the-recovery-key-at-power-on-hiby-rs2-ii-r1-r3-pro-ii-hidizs-ap80-pro-max), Volume up held at power-on. Oasis Core's Software update can't install HiBy's firmware on this player, as it has a kernel of its own; Software update goes back to SonixOS only ([way 1](#1-from-oasis-core-software-update-same-kernel-only)).

**If it won't start.** The recovery key too: Volume up, held at power-on.

**Never hold at power-on** the lower skip button. Power alone, for about a second, is all a start needs.

### Hidizs AP80 Pro Max

1. Copy `ap80max.upt` to the top of the microSD card. Rename any `ap80max.upt` already there first, for example to `ap80max-stock.upt`.
2. On the player, start its firmware update from the card, as for a Hidizs update.
3. Wait. It restarts into Oasis Core.

**For one start without the installed update.** Hold Play as you power it on.

**Going back, or if it won't start.** See [Going back](#going-back-to-the-makers-firmware-sonixos-or-another-image). Its recovery key is the button marked Next, held at power-on.

**Never hold at power-on** the button marked Previous. Hold Next only when you mean to reinstall from the card.

### Shanling M1 Plus

1. Bring the player to Shanling's firmware V2.1 first. The image is built from that version.
2. Download the M1 Plus's image, `update.bin`, and copy it to the top of the microSD card. Keep the name `update.bin`: Shanling's System update finds no other. If the card already has an `update.bin` at its top, rename that one first, for example to `update-old.bin`.
3. On the player, use Shanling's System update › TF card update.
4. Wait. It restarts into Oasis Core.

Oasis Core starts from the player's own memory, with or without a card in.

**For one start of Shanling's player.** Hold Play/Pause as it powers on.

**Going back to Shanling's firmware.** Start Shanling's player (Play/Pause held at power-on) and use its System update › TF card update with Shanling's own V2.1 `update.bin` at the top of the card: [way 3](#3-the-shanling-m1-plus-shanlings-system-update-or-previous-at-power-on).

**If it won't start.** Previous held at power-on, with a way-back kit made from Shanling's own firmware, on a spare card: also [way 3](#3-the-shanling-m1-plus-shanlings-system-update-or-previous-at-power-on).

**Never hold at power-on** Previous with a folder named `recovery-update` on the card. That starts a recovery which writes whatever is in that folder, with no checks of any kind.

## Updating

Once a player runs Oasis Core, a new version comes as an update file. There are three ways to get it onto the card:

- **At a sync.** [Oasis Core Player](https://core.hifioasis.com/sync) for Mac and Windows brings the right file for the player.
- **Over Wi-Fi.** The R1, R3 Pro II, AP80 Pro Max and M1 Plus check for a new version about once a day while they're on Wi-Fi. They never turn Wi-Fi on to check. Settings › Software update › Over Wi-Fi chooses whether they check and download, only check, or wait until you ask.
- **By hand.** Download the file for your player's program from the [releases](https://github.com/hifi-dawson/oasis-core-firmware/releases) and copy it to the top of the card as it is. A player on 0.9 beta 1 or beta 2 finds it only when it is renamed `oasis-update.bin`; from the next release on, any name will do.

Then open Settings › Software update and choose Install update. We have updated this way, from the card, on every player in the beta. The new version is on trial for its first minute. If it fails to start three times, the one before it comes back. Go back, on the same page, returns to the version before.

## Going back to the maker's firmware, SonixOS or another image

You can leave Oasis Core whenever you like. There are three ways, below. None of them touches your music, and Oasis Core's own files on the card stay there in case you come back. We have gone back to the maker's own firmware, and then installed Oasis Core again, on every player in the beta.

### 1. From Oasis Core: Software update (same kernel only)

Software update installs only an image whose kernel is the same as the one the player runs now, because the kernel is what says which hardware an image is for. So check this table first: it says what each player can go back to this way.

| Player | The kernel Oasis Core's image runs | Goes back this way to |
| --- | --- | --- |
| HiBy RS2 II, volume 0 to 100 (the image from beta 15 on) | HiBy's own, from firmware 1.3 | HiBy's firmware 1.3. For HiBy's 1.2, SonixOS or an earlier Oasis Core image, use way 2 |
| HiBy RS2 II, volume 0 to 50 (images before beta 15) | HiBy's own, from firmware 1.2 | HiBy's firmware 1.2, which has been tried on our RS2 II, and SonixOS for the RS2 II. For HiBy's 1.3 or the newer Oasis Core image, use way 2 |
| HiBy R1 | SonixOS 1.3.0's | **SonixOS only.** For HiBy's own firmware, use way 2 |
| HiBy R3 Pro II | SonixOS 1.3.0's | **SonixOS only.** For HiBy's own firmware, use way 2 |
| Hidizs AP80 Pro Max | Hidizs' own, from firmware 1.2 | Hidizs' firmware 1.2 |

Then:

1. Download the firmware the table says this way reaches, from its maker's website or from SonixOS.
2. On a computer, rename any file at the top of the card that already has your player's firmware name, for example `rs2ii.upt` to `rs2ii-oasis.upt`.
3. Copy the new firmware to the top of the card under your player's name: `rs2ii.upt`, `r1.upt`, `r3proii.upt` or `ap80max.upt`.
4. Charge the player to at least half and put the card in.
5. Open Settings and, in the System group, Software update. A **Firmware update** row is there while the file is on the card. Choose it.
6. Oasis Core reads the whole file first, which takes a few seconds. When it says the firmware is whole and made for this player, choose **Install firmware**.
7. The player restarts and installs it, which takes about a minute. Don't turn it off. It starts into the firmware you chose.

If the kernel isn't the same, the page says that the file needs the recovery key (before beta 4, that it isn't for this player), and nothing is written. Use way 2 then.

### 2. The recovery key at power-on (HiBy RS2 II, R1, R3 Pro II, Hidizs AP80 Pro Max)

The player's own recovery, started by a key held at power-on, installs the image at the top of the card whatever its kernel, and whether or not the player starts. It checks nothing about what it's given, so the image must be the right one.

1. Put the firmware you want at the top of the card under your player's name, as in way 1, steps 1 to 3. Check its SHA-256 if the maker gives one.
2. Charge to at least half. Take the cable out, and put the card in.
3. Turn the player off. If it's stuck, hold power until it goes off.
4. Hold the recovery key, then press power as usual. Keep the key held until the player starts updating.
5. Leave it alone. It installs the image and comes back on by itself.

| Player | Recovery key | Never hold at power-on |
| --- | --- | --- |
| HiBy RS2 II | The button under the volume knob | The lowest side button |
| HiBy R1 | Volume up | Next |
| HiBy R3 Pro II | Volume up | The lower skip button |
| Hidizs AP80 Pro Max | The button marked Next | The button marked Previous |

The recovery key installs whatever is at the top of the card under that name, so **never leave a wrong or damaged image there**. On the R1, R3 Pro II and AP80 Pro Max the recovery also reads `update.upt`, so keep any other player's `update.upt` off the top of the card.

### 3. The Shanling M1 Plus: Shanling's System update, or Previous at power-on

Oasis Core's image keeps Shanling's own player, so the way back is the one you came in by: Shanling's System update, with Shanling's firmware. We have gone back this way on our M1 Plus.

**Going back with Shanling's System update:**

1. Download Shanling's firmware V2.1 for the M1 Plus. It's a file named `update.bin`.
2. On a computer, rename any `update.bin` already at the top of the card, for example Oasis Core's to `update-oasis.bin`. Then copy Shanling's `update.bin` to the top of the card. Your music can stay on it.
3. Charge the player to at least half. Take the cable out, and put the card in.
4. Turn the player off. Hold **Play/Pause**, press power as usual, and keep Play/Pause held until Shanling's player starts.
5. In Shanling's player, open System update and choose TF card update. It checks the file first, then restarts to install it.
6. Leave it alone until it starts again, into Shanling's firmware. Then you can delete `update.bin` from the card.

Coming back to Oasis Core later is the same, with Oasis Core's `update.bin`, as in [installing](#shanling-m1-plus).

**If it won't start: Previous at power-on, with a way-back kit.** The M1 Plus's recovery, started by Previous held at power-on, writes a folder named `recovery-update` from the top of the card: the kernel and the system inside it. It works whether or not the player starts, but it asks nothing and checks nothing, so keep it for a player that won't start. Shanling's own firmware package has that folder in it.

**Make the kit, on a computer:**

1. Download Shanling's firmware V2.1 for the M1 Plus. It's a file named `update.bin`.
2. Unpack it: it's a tar archive. On Windows, `tar -xf update.bin` in PowerShell or Command Prompt; on a Mac, `tar -xf update.bin` in Terminal. You get `firmware_v20.info` and a folder `recovery-update` holding `xImage` and `rootfs.squashfs`.
3. Take a **spare** microSD card, FAT32 or exFAT, 1 GB or more. Not your music card.
4. Copy the `recovery-update` folder to the top of the spare card, and nothing else.
5. Eject it, label it, and keep it out of the player until you mean to use it.

**Use it:**

1. Battery above half. Cable out.
2. Turn the player off. If it's stuck, hold power until it's off.
3. Put the spare card in.
4. Hold **Previous**, press power as usual, and keep Previous held for about five seconds.
5. It says "Updating". Leave it alone, with the card in and no keys pressed. It takes a minute or two.
6. It says "Update Success" and restarts by itself. The recovery takes the `recovery-update` folder off the card when it's done.
7. Turn the player off, put your music card back in, and turn it on.

| It says | What to do |
| --- | --- |
| Update Failed | Try again with the same card and key. If the folder has gone from the card, copy it again first |
| Fw. Not Found | The folder isn't at the top of the card, or has another name. Nothing was changed |
| No TF Card Found | Push the card in and try again. Nothing was changed |
| Nothing, a black screen | Hold power until it's off. Check that Previous was held before power, and try again |

**Never** hold Previous at power-on with a `recovery-update` folder on the card unless you mean to write it, never turn the player off or take the card out while it says "Updating", and never leave a `recovery-update` folder on your music card.

## Built on Sonix

Oasis Core's interface and device handling are its own, but its engine is [Sonix Player](https://github.com/Tartarus6/sonix-player), by M4ttiA and contributors. Sonix's system layer provides audio, decoding, playback and the library, and is compiled into Oasis Core. Thank you to everyone who built it. Without it, this project wouldn't exist.

Sonix's source, as Oasis builds with it, is in `sonix-player/`, and its firmware packer in `sonix-packer/`. Both are changed from upstream for the players Oasis runs on and for Oasis, as listed in [docs/SONIX-CHANGES.md](docs/SONIX-CHANGES.md).

Oasis Core is an independent project. It isn't made by or affiliated with HiBy, Hidizs or Shanling, or with the Sonix project.

## License

Oasis Core is free software under the [GNU General Public License, version 3](LICENSE). It comes with no warranty.

It also includes third-party components under their own terms, listed in [docs/THIRD-PARTY.md](docs/THIRD-PARTY.md) and on the player under Settings, About, Licenses. Darwin and HiBy are HiBy's names, and the Darwin emblem is HiBy's artwork. The images on the releases page carry each maker's own system software, which belongs to its maker.

## Building

Everything it builds with is in this repository, Sonix's source and firmware packer included. On Linux or WSL, `./build.sh` makes the HiBy players' program, `./build.sh m1plus` the M1 Plus's, and `./build.sh image` a firmware image for the RS2 II from HiBy's stock firmware. The details, and how to run the tests on a PC, are in [docs/BUILDING.md](docs/BUILDING.md).

## Documentation

| Document | What's in it |
| --- | --- |
| [docs/FEATURES.md](docs/FEATURES.md) | What it does, by area and by player |
| [docs/PLAYERS.md](docs/PLAYERS.md) | The players it runs on, how it starts on each, and the ways back, in full |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | How it fits together |
| [docs/DESIGN-GOALS.md](docs/DESIGN-GOALS.md) | What it's trying to be |
| [docs/DECISIONS.md](docs/DECISIONS.md) | Every decision, and why it was made |
| [docs/OASIS-IN-IMAGE-PLAN.md](docs/OASIS-IN-IMAGE-PLAN.md) | How it runs from the firmware, and the ways back |
