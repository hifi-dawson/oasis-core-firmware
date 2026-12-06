# Oasis Core

A clean, music-first interface for dedicated audio players, inspired by the iPod Classic. It replaces the player's stock interface and runs from the player's firmware, offline, with your music on a microSD card.

**Status:** in daily use on the **HiBy RS2 II**, where it is the only interface. The same program also runs on the **HiBy R1**, the **HiBy R3 Pro II** and the **Hidizs AP80 Pro Max**, and a build of its own on the **Shanling M1 Plus**. The **Surfans F28** has a build of its own too. The build script in this copy makes all three programs, and a firmware image for the RS2 II.

## What it does

- Your library: albums, artists, genres, playlists, favorites, audiobooks and podcasts, with search, and Sleeves, every cover in a row as the iPod showed them
- A home screen with a cover wall that follows what's playing
- Now Playing with album color, lyrics, swipe to skip, a volume bar beside the wheel, and an immersive layout
- Each player's own converter page (Darwin on the RS2 II), equalizer, parametric EQ, MSEB, replay gain measured on the player, line out and volume limits
- Playlists kept in step with `.m3u` files, and Files, which deletes and moves
- USB DAC mode, USB transfer, updates and firmware installs from the card
- Wi-Fi and Bluetooth on players that have them (the RS2 II has neither)
- Sync with Oasis Core on a computer: plays, favorites and places
- 12 languages

## Built on Sonix

Oasis Core's interface and device handling are its own, but its engine is [Sonix Player](https://github.com/Jepl4r/sonix-player), by M4ttiA and contributors. Sonix's system layer provides audio, decoding, playback and the library, and is compiled into Oasis Core. Thank you to everyone who built it. Without it, this project wouldn't exist.

Sonix's source, as Oasis builds with it, is in `sonix-player/` (the F28's in `sonix-player-f28/`), and its firmware packer in `sonix-packer/`. All are changed from upstream for the players Oasis runs on and for Oasis, as listed in [docs/SONIX-CHANGES.md](docs/SONIX-CHANGES.md).

Oasis Core is an independent project. It isn't made by or affiliated with HiBy, Hidizs or Shanling, or with the Sonix project.

## License

Oasis Core is free software under the [GNU General Public License, version 3](LICENSE). It comes with no warranty.

It also includes third-party components under their own terms, listed in [docs/THIRD-PARTY.md](docs/THIRD-PARTY.md) and on the player under Settings, About, Licenses. Darwin and HiBy are HiBy's names, and the Darwin emblem is HiBy's artwork.

## Installing

> **Flashing firmware carries risk, and you do so at your own.** Back up anything you care about, and keep the stock firmware for your player on hand.

Full instructions come with each release. In short, for the RS2 II: copy the firmware to the top of the microSD card as `rs2ii.upt`, then install it through the player's firmware update.

## Building

Everything it builds with is in this repository, Sonix's source and firmware packer included. On Linux or WSL, `./build.sh` makes the HiBy players' program, `./build.sh m1plus` the M1 Plus's, `./build.sh f28` the F28's, and `./build.sh image` a firmware image for the RS2 II from HiBy's stock firmware. The details, and how to run the tests on a PC, are in [docs/BUILDING.md](docs/BUILDING.md).

## Documentation

| Document | What's in it |
| --- | --- |
| [docs/FEATURES.md](docs/FEATURES.md) | What it does, by area and by player |
| [docs/PLAYERS.md](docs/PLAYERS.md) | The players it runs on, how it starts on each, and the ways back |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | How it fits together |
| [docs/DESIGN-GOALS.md](docs/DESIGN-GOALS.md) | What it's trying to be |
| [docs/DECISIONS.md](docs/DECISIONS.md) | Every decision, and why it was made |
| [docs/OASIS-IN-IMAGE-PLAN.md](docs/OASIS-IN-IMAGE-PLAN.md) | How it runs from the firmware, and the ways back |
