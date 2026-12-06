# Building Oasis Core

Everything needed is in this repository:
- **Oasis Core:** `native/rs2ii`.
- **Sonix Player:** `sonix-player`, the engine Oasis compiles in, and `sonix-player-f28`, the Surfans F28's.
- **Sonix's firmware packer:** `sonix-packer`.

How the Sonix folders differ from upstream Sonix is in [SONIX-CHANGES.md](SONIX-CHANGES.md).

## What you need

Linux, or WSL on Windows, with Ubuntu. Use a checkout with LF line endings: an image packed from scripts with Windows line endings won't boot.

Sonix's build needs these packages. The first one builds its cross-compiler, a GCC for the player's MIPS chip.

```bash
sudo apt install build-essential git libtool-bin gtk-doc-tools gettext autoconf automake xz-utils bzip2 patch texinfo \
                 libgmp-dev libmpfr-dev libmpc-dev pkg-config libfreetype-dev p7zip-full squashfs-tools
```

## The programs

Three programs cover the players: one for the HiBy-system players (the RS2 II, R1, R3 Pro II and AP80 Pro Max), each a row in `native/rs2ii/src/device.c`, one for the Shanling M1 Plus, and one for the Surfans F28.

```bash
./build.sh
```

That makes the HiBy players' program. The first run builds Sonix's toolchain, FreeType and the audio libraries with Sonix's own build, and takes a while. LVGL v9.6.0 is fetched from GitHub the first time, as Sonix's build does. The program ends up in `native/rs2ii/build/sonix/oasis-ui`.

```bash
./build.sh m1plus
```

That makes the M1 Plus's, in `native/rs2ii/build/sonix-m1plus/oasis-ui`. Its chip, the Ingenic X2000, takes the toolchain Shanling's firmware was built with: Codescape GNU Tools 2020.06-01 for MIPS MTI Linux, unpacked under `/root/toolchains/mips-mti-linux-gnu/2020.06-01` (or where `CODESCAPE` says). Sonix's build makes FreeType, the audio libraries and alsa-lib for it the first time, beside the HiBy players' with an `-x2000` suffix.

```bash
./build.sh f28
```

That makes the F28's, in `native/rs2ii/build/sonix-f28/oasis-ui`. It is built from `sonix-player-f28`, Sonix with the F28's row, its USB DAC mode and its Bluetooth, using the HiBy players' toolchain and libraries from `sonix-player` (built the first time, as above), and checked against the F28's glibc 2.16.

If you already have a Sonix tree with its toolchain and libraries built, `TOOLS=/path/to/sonix-player ./build.sh` uses those and builds only Oasis.

Each build ends with a check that the program asks for no newer glibc than the player has (2.22 on the HiBy players, 2.28 on the M1 Plus, 2.16 on the F28).

## A firmware image

1. Download HiBy's stock firmware for the RS2 II, and put it at `sonix-packer/rs2ii_original.upt`.
2. Run `./build.sh image`.

That writes `sonix-packer/rs2ii.upt`, with Oasis Core in it and SonixOS's interface left out. Flashing it is at your own risk; see the README.

## Testing on the PC

The interface runs, and is tested, on the PC with demo media, with AddressSanitizer:

```bash
cd native/rs2ii
bash tools/asan-check.sh "$PWD/../../sonix-player" /tmp/oasis-asan
```

It ends with `asan-check exit: 0` when every check passes. The tests take a few minutes.

`tools/boot-script-test.sh` runs the image's boot script through each way a start can go, with stand-ins:

```bash
bash native/rs2ii/tools/boot-script-test.sh sonix-packer/assets/RS2II/usr/bin/sonix_player.sh no-sonixos
```
