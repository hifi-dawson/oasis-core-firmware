# Oasis in the image, then SonixOS out

Written November 4, 2026, as a plan, for the user to agree or change; no flash happens without the user's word at that moment. **Done since: image 8 was flashed on 2026-11-04 and image 9 on 2026-11-05, each at the user's word (the stages below). The RS2 II has run image 9, with no SonixOS, since then.**

This follows [FLASH-PLAN.md](FLASH-PLAN.md), whose stage 4 was where the player was when this was written: Oasis at every power-on, from `/usr/data/oasis`, with SonixOS as the way back.

## Why

On November 4, 2026, the settings partition failed to mount and `mount_ubifs.sh` erased it, taking Oasis with it (TEST-HISTORY). SonixOS came up, and a reinstall from the PC brought Oasis back. Without SonixOS, the same thing leaves no interface until the recovery button. So Oasis has to be in the system partition, which an erase does not touch, before SonixOS can go.

## What was measured

A trial on the PC, with no repo touched and nothing near the player: image 7's root filesystem unpacked, changed, and packed with the packer's own options (`mksquashfs -comp lzo -all-root`). Packing it unchanged gives the same size as image 7, so the figures can be compared. The partition holds 47,185,920 bytes.

| Root filesystem | Bytes | Spare |
|---|---|---|
| Image 7, today | 43,548,672 | 3.6 MB |
| Image 7 plus Oasis's program | 45,649,920 | 1.5 MB |
| Oasis's program in, SonixOS out | 40,890,368 | 6.3 MB |

**Oasis fits beside SonixOS.** Earlier notes said it did not, counting 19 MB for Oasis with its fonts and art. The art is only for tests, and the two fonts are already in the image, byte for byte (`/usr/resource/sonix/fonts/default.otf`, `bold.otf`), so only the 4 MB program is new, about 2 MB packed. The largest root filesystem this player has taken is 44,720,128 bytes (the public build), so 45,649,920 would be a new high, though within the partition.

## What Oasis takes from SonixOS

The user's rule, November 4, 2026: anything Oasis relies on in SonixOS gets built into Oasis, as that is the point of the project. Sonix's system layer stays, compiled into Oasis as its backend. What SonixOS adds on top of it does not.

| What | How Oasis leaned on it | Now |
|---|---|---|
| Which folders a scan reads | SonixOS's page and its `/usr/data/scan_folders.txt`. Copied to a place the library does not look, so on its own Oasis has been ignoring the list and reading the whole card | Oasis's own file and its Library folders page (D111). Starts as SonixOS's list, once |
| The library | Replaced from `.local/library.db` whenever that was newer, so a run of SonixOS could overwrite it | Its own. SonixOS's only seeds it when it has none, and it can scan by itself (D111) |
| First settings | `config.ini` starts as a copy of `device_config.ini` | Only when it is there. With none, Oasis's defaults |
| Darwin at the end of a session | Read from `device_config.ini` to hand back to SonixOS | Guest sessions only (D111) |
| Starting, power, clock, USB, updates, firmware | All were SonixOS's | Oasis's own (D70 to D77, D107, D109) |
| `session.py` check and stop | Assert a SonixOS process to pause | With no SonixOS: the player at rest, by the boot script (D134) |

Still in the image after SonixOS goes, as the backend's and not SonixOS's: `sonix_launch`, `bootmode.sh`, `amixer`, `cmd_jpeg_display`, `/usr/resource/filter/`, `/etc/boot-logo/`, and `components/system-info.json`, `language/` and `fonts/` under `/usr/resource/sonix`, which the compiled-in system layer reads by that path. Only `sonix_player`, `fonts/ebook` and `gui/` go.

**Features only SonixOS has, which Oasis does not rely on,** go with it unless built. The user chose on November 4, 2026 to build languages, keyboard layouts, the screensaver, choosing a boot logo, a page of system details, the second card slot's state, button remapping, and library settings such as "use track artist". The rest are listed for the user to choose from in [SONIXOS-FEATURES.md](SONIXOS-FEATURES.md). Books were already let go, by the user's choice.

## The idea: two flashes, not one

**Image 8** adds Oasis to image 7 and changes the boot script. SonixOS stays. **Image 9**, later, takes SonixOS out. Each is small, each can be compared file by file with the one before, and the new boot logic gets proven with SonixOS still there to fall back on. Image 8 protects the player from another erase straight away, whenever image 9 happens.

## Image 8: what changes

Compared with image 7, only these, and the build stamp and checksums that follow:

- **New:** `/usr/oasis/oasis-ui`, a link `/usr/oasis/fonts` to the fonts already there, and `/usr/oasis/alone.sh`, which stops living in `/usr/data/oasis`, as it must work whatever is or is not there.
- **Changed:** `sonix_player.sh`.

The boot script's choice, in order:

```sh
H=/usr/data/oasis   # its own folder: settings, and an update if one was installed
B=/usr/oasis        # the copy in the image: always there, never changes
mkdir -p $H         # an erase leaves no folder

boot-skip there:            SonixOS, this once
lowest side button held:    SonixOS
boot-off there:             SonixOS until told otherwise (session.py boot off)
tries 0 to 2:               Oasis, the update in $H if there is one, otherwise $B
tries 3 to 5:               Oasis, $B, whatever $H holds
tries 6 or more:            SonixOS
```

**This turns the default around.** Today a missing `boot` file means SonixOS, which is why the erase ended there. In image 8, Oasis is what starts unless told otherwise, so after an erase it comes up from the image and brings its settings back from the card (D108) with no PC.

## Image 9: what changes

Compared with image 8: `sonix_player`, `fonts/ebook` and `gui/` go. Where the script said SonixOS:

- `boot-skip`, `boot-off`: gone.
- `boot-rest`, new, one time, for `session.py stop`: nothing started, the logo, ADB and the card (D134).
- The lowest side button: starts `$B`, past any update, and clears the count.
- Tries 6 or more: stops, with the logo up and ADB running, rather than restarting forever, and clears the count, so the next power-on tries afresh. Off after ten minutes unless `/tmp/oasis-stay` is there.

## What Oasis needs first, with no flash

Each of these can be built and tested on today's image:

1. **Tap Install on the firmware page.** Install again, on image 7, over itself. It is the one part of D109 not tried, and later images could use it. Done November 4, 2026, at the user's word (TEST-HISTORY).
2. **Oasis started from anywhere:** its program in one place, its fonts by its working directory, and its settings in `/usr/data/oasis` either way. Done (D112).
3. **Updates with no program in `$H`.** Done (D112): going back sets the update aside and the image's copy runs.
4. **`session.py` for image 8:** `boot on` puts a checked build in `$H` as an update, without fonts. Written (D120), and tried on image 8 (TEST-HISTORY).
5. **Before image 9 only:** `session.py check` and `stop` with no SonixOS process to pause. Done (D134): `check` tried on the player with SonixOS hidden; `stop`'s rest can only run on image 9.

## The stages

- **Stage 0.** The list above, no flash, except its first item.
- **Stage 1. Build image 8, no flash.** Done November 4, 2026, on `oasis-in-image`, as the user agreed (D120, TEST-HISTORY). Unpack it and compare with image 7: only the files above may differ. Look for `\r` in the scripts. Run the firmware page's check against it on the player: it should say ready.
- **Stage 2. Flash image 8, at the user's word.** Done November 4, 2026, through the firmware page's Install, back at +44 s. Cable in, over 50 %, screen visible. `rs2ii-oasis-logo.upt` stays on the card under that name as the way back.
- **Stage 3. Prove it, one at a time.** Done November 4, 2026 (TEST-HISTORY), except way 2 on image 8 and a real erase. Found: after six failed starts nothing on the player clears the count, so SonixOS stays until `session.py` clears it, which image 9 has to answer. A normal start. Way 1 and way 2. Three failed starts of a bad update, then the image's copy. Six failed starts, then SonixOS. `rm -rf /usr/data/oasis`, standing in for an erase. A real erase of the settings partition only if the user wants one tried.
- **Stage 4. Daily use of image 8.** Under way since November 4, 2026.
- **Stage 5. Image 9.** Flashed November 5, 2026, at the user's word, from the Sonix branch `oasis-only` (TEST-HISTORY). On the card, `rs2ii.upt` is image 9 and `rs2ii-image8.upt` the way back. Since 2026-11-13 the card holds only `rs2ii.upt`; image 8 and HiBy's stock image are kept on the user's PC. Tried on it: an ordinary start, an update's removal at Install, `session.py stop` to rest and back, six failed starts, and music.

## Image 10: the card driver corrected (a plan, November 27, 2026)

Asked for by the user after the card driver's trial stopped at its swap ("Yes, plan the image", TEST-HISTORY, November 27). Nothing is built or flashed yet; the flash waits for the user's word at that moment, and the decision gets its D-number (D318, the next free one) when the user agrees.

**Why an image.** With a card in, the RS2 II loses about 43 mA in some of its sleeps, as HiBy's `soc_msc.ko` keeps the card's power switch (PC27) on through every sleep. `native/rs2ii/tools/rs2ii_msc_patch.py` makes a copy with its count corrected (`53abbef6`). It cannot be swapped in on a running player, as HiBy's driver never frees PC27 (TEST-HISTORY), and the boot loads `/module_driver/*.ko` from the image before anything of Oasis's runs. So the copy has to be in the image.

**What changes, against image 9 (md5 `a74df9f3…`, the one the RS2 II runs: its `/usr/oasis/oasis-ui` is `853b90ec` and its driver `bff89201`):** `/module_driver/soc_msc.ko` alone, replaced by the copy the script makes from image 9's own file, and the build stamp that follows. The kernel (`xImage`) is image 9's chunks unchanged. Nothing else: the image's Oasis stays `853b90ec`, and the update in `/usr/data/oasis` (`b7159846`) is replaced at the Install, as with image 9, and goes back on after (`session.py boot on`). Built by hand, not by the packer, so nothing else can change: image 9's rootfs chunks joined, `unsquashfs`, the one file replaced, `mksquashfs -comp lzo -all-root` as the packer packs it, the chunks and their md5 lists made again as the packer makes them.

**The ways back.** Each is as on image 9, as only the main `kernel` and `rootfs` are written. The recovery is its own pair of partitions (`kernel2`, `rootfs2` in `/proc/mtd`), with its own card driver, so the recovery key and `bootmode.sh Recovery` still read the card whatever image 10's driver does.
- Image 9 kept on the card as `rs2ii-image9.upt` and on the PC. To go back: the card in a computer, image 9 named `rs2ii.upt`, then the firmware page, or the recovery key (the button under the knob at power-on), which reflashes whatever `rs2ii.upt` is.
- A card that does not start after a wake: a restart powers it from cold, as every start does now.

**What could go wrong, and how it would show.**
- **The card does not start after a sleep.** Sonix's open driver holds the bus lines low while the card is off and waits 100 ms before power returns, "for cards that sometimes stay busy after a cold start on battery"; HiBy's does neither, having never cut the power. It would show as `OASIS_CARD gone` after a wake, or errors in `dmesg`. A restart brings the card back; if it happens at all, image 9 goes back on.
- **The card is fed through its lines while off**, so the drain stays. It would show in the night's mV, the card-in nights' bad sleeps against the card-out day's 2 to 5 mV.
- **The count goes to 0 while a card is in use.** The second slot's controller (`msc0`, no card) powers up and off at the start: with the count balanced that is +1 and -1 around the card slot's own +1. It would show as the card failing at the start; image 9 goes back on.

**The stages.**
1. **Build on the PC, no flash.** Image 10 made; unpacked again and compared with image 9 entry by entry: only `module_driver/soc_msc.ko` and the build stamp may differ, and the new driver must be `53abbef6`. `\r` looked for in nothing new, as no script changes.
2. **Before the flash, on the player, read only and at the user's word:** the battery over 80 % on the cable; the settings and `queue.txt` copied to the PC (as before image 9); on the card, image 10 as `rs2ii.upt` and image 9 as `rs2ii-image9.upt`, each md5 checked; the firmware page's own check says it is whole and made for this player.
3. **The flash, at the user's word at that moment:** Settings, Software update, Firmware update, Install, as image 9 was installed.
4. **After it:** `/module_driver/soc_msc.ko` is `53abbef6`; Oasis starts from the image, the card mounts with its 11,120 tracks; `session.py boot on` puts `b7159846` back as the update. Then, awake, the card pulled for ten seconds: PC27 should read `lo` with no card and `hi` again with it (HiBy's driver kept it `hi`). debugfs's GPIO list is safe to read while the driver is loaded.
5. **A night off the cable,** volume 0, the watcher with PC27 in its lines; read the next morning, read only: each sleep's mV, the card after each wake, a track's first seconds.

**Stage 1, done on November 27, 2026, at the user's word ("Yes, build it"); no flash.** `native/rs2ii/tools/rs2ii_image10.sh`, in WSL, from image 9's `rs2ii.upt` in `/root/oasis-build/image9-sonix/sonix-packer` (it refuses any other): `rs2ii-image10.upt`, 45,293,568 bytes like image 9, md5 `14393f533ce57be8c9e00b0072954106`, `build_version` `271120261908`; its rootfs 41,111,552 bytes (md5 `5d363ab6…`, 79 chunks), in a 47,185,920-byte partition. Kept on the PC in `/root/oasis-build/image10/`, not in Git. Unpacked again from the two `.upt` files alone and compared: each chunk named after the md5 of the one before and listed in its `ota_md5_` file, the joined images matching `ota_update.in`, for both images and both parts; the kernel byte for byte image 9's; nothing differs in the image outside the rootfs's chunks, their list and its line in `ota_update.in`; in the root filesystems only `module_driver/soc_msc.ko` (`bff89201` to `53abbef6`) and `system-info.json`'s `build_version` (`051120261207` to `271120261908`) differ, and all 2,486 entries keep their modes, owners and links. The image's Oasis is still `853b90ec`.

**Stage 2, done on November 27, 2026, at the user's word ("Yes, do stage 2"); no flash.** The RS2 II on the cable at 93 %. `/usr/data` (10 files, with the update `b7159846`) and the card's `.oasis` (29 files: the settings' copy, `queue.txt`, the library) copied to the PC, `<path> RS2 II\backup-2026-11-27\before-image10`, each file's SHA-256 the same as on the player (the settings' copy, rewritten during the copy, taken again). On the card, image 10 copied as `rs2ii-image10.upt.part` and its md5 checked there (`14393f53…`), then image 9 renamed `rs2ii-image9.upt` (`a74df9f3…`) and image 10 `rs2ii.upt`. The firmware page's own look (`oasis-ui --firmware-look`, D109, which changes nothing): `rs2ii.upt` `state=2`, ready (whole, for this player, not what it runs), in 8.0 s; `rs2ii-image9.upt` `state=3`, the same as it runs. From here the recovery key would reflash image 10; to go back to image 9 by it, rename the two on a computer first.

**Stage 3, done on November 27, 2026, at the user's word ("Flash it now"); D318.** The user tapped Install on the RS2 II's Firmware update page at 92 % on the cable: `OASIS_FIRMWARE checked /mnt/sd_0/rs2ii.upt: 2` twice, `install asked: battery 92, cable 1`, gone from USB at 19:28:09 UTC and back 42 s later. On it: `build_version` `271120261908`, `/module_driver/soc_msc.ko` `53abbef6` and loaded, the image's Oasis `853b90ec` running (the update in `/usr/data/oasis` gone with the install, as with image 9), the card found by the kernel at 1.97 s and mounted, `OASIS_CARD ready`, ready in 3.2 s with 11,120 tracks and the queue resumed, no error in `dmesg`.

**Stage 4, November 27, 2026.** The update put back: `b7159846` (from the backup, sha256 the same) passed `session.py check` on image 10, with the `session.py` of its own commit (`7ba4ae9`), as today's asks for a `--library-scan` that build does not have: ABI, the lease's self-test, touch, the offscreen test in 123 s at a peak of 19,464 KiB, the splash test, and the backend check in 76 s with the card readable in its slot (`OASIS_CARD slot=1 readable=1`, 851 albums, 11,120 tracks). `session.py boot on`, a restart: both processes `b7159846`, ready in 5.1 s with the queue resumed, `soc_msc.ko` `53abbef6`. The card pulled by the user and put back, PC27 read each second (`native/rs2ii/evidence/image10-20261127/`): `hi` with the card in, `lo` 0.3 s after it came out (HiBy's driver kept it `hi`), `hi` again when it went back, the card mounted again by Oasis 3.4 s later (`OASIS_CARD come: starting again`, `ready`). In between, at the first insertion 4.8 s after the removal, the kernel logged `mmc1: error -1 whilst initialising SD card` and the card left again 0.16 s after; the next insertion started at once. A card put in partway, or a card that does not start after only seconds without power: the night's wakes will show. The watcher (`tools/railwatch.sh`, now with PC27) started from `/tmp` for the night.

**For the user to decide:** nothing now; the night's sleeps off the cable will say whether image 10 stays.

## Image 11: HiBy's 1.3 kernel and drivers, and 100 volume steps (a plan, December 10, 2026)

Asked for by the user on December 10, 2026, after HiBy's 1.3 update for the RS2 II was read ("Yes, plan it", and "definitely bring over the volume step change"). Each stage waits for the user's word at that moment. **Where it stands (December 10, 2026): stages 0 to 3 are done and the RS2 II runs image 11 (D357, D359), with release 0.9.0-beta.7 as its update. Stage 4's by-hand part and stage 5 are still to do.** The record of each stage is under "The stages" below; where it corrects the plan (the flash goes by the recovery, not the Firmware update page), the record is the one to read.

**What was read.** HiBy's `rs2ii.upt` 1.3 (44,193,792 bytes, sha256 `c6ad45db…`, in `<path> RS2 II\1.3` on the user's PC; kernel md5 `43fb80ea…`, 3,768,384 bytes, built December 1, 2026; system md5 `f6152551…`), unpacked in WSL under `/root/rs2ii-13` beside stock 1.2 (sha256 `4db1330d…`) and compared file by file, the drivers function by function and the kernels by their strings. Image 10's root filesystem (`/root/oasis-build/image10/squashfs-root`) was compared with stock 1.2 the same way: every driver in it is stock 1.2's but `soc_msc.ko`, and so are `cw2015.sh`, `driver_default_init_script.sh`, `S440adb`, `sys_server` and `ot_devices.json`. All of it is read from the files. None of it has run on a player.

**Why an image.** The RS2 II runs HiBy's own kernel and drivers under Oasis, and the boot loads `/module_driver/*.ko` from the read-only image before anything of Oasis's runs. What 1.3 brings that Oasis can use is all there:

| In 1.3 | What changed | Why take it |
| --- | --- | --- |
| `xImage` | USB-C negotiation in the FUSB302 and TCPM code (a PD 3.0 GoodCRC workaround, CC debounce), and the DAC gadget's handling of a reset or disconnect | HiBy's "iPhone compatibility" and "re-enter USB DAC" notes, the kernel's share |
| `axp2101.ko` | The cable's plug and unplug as interrupts of their own, plug-in as a wake source, the battery and charge checks moved to work items, a resume step, `dcdc4_always_pwmmode` (off unless asked for) | HiBy's "long uptime" and "wake with USB" notes. D341's charge limit writes the same chip: see the risks |
| `soc_i2c.ko` | Waits for the bus to be disabled, and names the address and rate in a timeout | The likeliest of the "hangups after long uptimes" |
| `soc_msc.ko` | `ingenic_mmc_thread_handle` only, with a new line for a stuck request. `ingenic_mmc_set_ios` is word for word 1.2's, 0x3c further on: **HiBy did not correct the power count** | A card request that never ends. Image 10's patch is made again for this file |
| `volume_nju72315.ko`, `x1600_hiby_rs2ii_sound_card.ko` | The chip's tables have 53 entries, not 51, and "Playback Volume" runs 0 to 52 where 1.2's control ran to 100 and was clamped at 50: the two 4 dB steps at -80 and -76 dB became four of 2 dB | The 100 volume steps, below |
| `sa_sound_switch.ko`, `soc_aic.ko`, `fusb302b_add.ko` | A 6.35 mm notifier nothing here uses; shifted structure offsets | Only because they pair with the kernel: taken as a set |
| `cw2015.sh` | A new battery profile for the fuel gauge (`cw2015.ko` itself is the same) | The battery's percentage |
| `driver_default_init_script.sh` | `sau.sh` (USB audio) loaded before the Type-C driver | Load order, with the kernel's DAC changes |

**The drivers go with the kernel, as a set.** `soc_aic.ko` and `fusb302b_add.ko` differ only in structure offsets (80 to 84, a platform record four bytes longer), which says a shared header changed. The 24 drivers HiBy left alone are byte for byte 1.2's and ship beside the new kernel, so they stay. No 1.3 driver is tried on the 1.2 kernel.

**What is not taken.** `hiby_player` and its layouts and strings (image 10 has none). `sys_server`, `dmrd`, `shairport`, `bluetoothd` and `main.conf`: their changes are Bluetooth, AirPlay and DLNA, and this player has no radio. `bootmode.sh`'s Fastboot (it needs a program the image has not). `S39_recovery.recovery`. `uac_device_config.sh` (its change is for another player). `config.json` and `ot_devices.json`: Oasis's volume law is its own code, and `config.json` keeps saying what the image was made from. HiBy's boot guard (`recovery` and `boot_guard_ota.sh` at the image's top): Oasis has its own failed starts (D107, D134).

### The 100 volume steps

**How HiBy makes them.** The chip's steps are 2 dB from -84 dB up (index 10 to 52) and 4 dB below. `ot_devices.json` maps a volume of 0 to 100 onto chip index 0 to 52 (`HDB`, the same list for all three gains) and gives each volume a trim in tenths of a dB (`ANALOG_VOLUME_TRIM_DB10`: 0, -5, -10 or -15), which `hiby_player` takes off the samples themselves. The result:

| Volume | Chip index | Step | Level at high gain |
| --- | --- | --- | --- |
| 0 to 10 | 0 to 10 | 4 dB, no trim | mute, then -120 to -84 dB |
| 11 to 22 | 11 to 13, four each | 0.5 dB | -83.5 to -78 dB |
| 23 to 50 | 14 to 27, two each | 1 dB | -77 to -50 dB |
| 51 to 60 | 28 to 37 | 2 dB, no trim | -48 to -30 dB |
| 61 to 80 | 38 to 47, two each | 1 dB | -29 to -10 dB |
| 81 to 100 | 48 to 52, four each | 0.5 dB | -9.5 to 0 dB |

The range is the one the 50 steps had (-120 to 0 dB; middle gain 6 dB under, low 12). The in-between levels are made in the samples, by at most 1.5 dB; one volume in two or four, and all of 0 to 10 and 51 to 60, leaves the samples alone.

**In Oasis.** Sonix's volume is already 0 to 100 inside; on Darwin it shows half and writes half (`volume_shown`, `volume_step_scale`, `percent_to_raw` in `alsa-controls.c`). The change, in the Sonix fork and Oasis:
- At start, read "Left Playback Volume"'s top. 52 is image 11's driver; any other top (100 on image 10, whose driver clamps what it is given to 50), or one that cannot be read, keeps everything as it is, with no conversion. (Corrected December 10, 2026: this said 50 for image 10, read from the driver's clamp and not from the control's range.) On 52 the volume shows 0 to 100 in steps of one, the chip gets HiBy's `HDB` index, and the trim goes on the samples as a gain of its own (the arithmetic `swvolume.c` already has), eased over a few milliseconds so a step does not click.
- **A saved volume is converted once, by level, never by number.** Every one of the 50 old levels has a new volume at exactly the same dB (old 39, -22 dB, is new 68). Without it an old 78 inside (39 shown) would be read as new 78, -12 dB: 10 dB louder. The volume, the volume limit, Volume at start (D168) and line out's saved level are converted together, the scale they were saved in is written beside them, and a move back to image 10 converts them back. This is the part that can hurt ears, so it has a test of its own for all 50 levels in both directions, and a start never raises the level: a value it cannot place is taken down.
- DSD, and anything else sent to the converter untouched: no trim can be applied, so an in-between volume plays at its chip step and the level shown says so.
- **The wrong pairings are quiet, not loud.** An Oasis without this work on image 11 writes 0 to 50 into a table two entries longer: every level 4 dB quieter and the top 4 dB short. An Oasis with it on image 10 sees 100, not 52, and does what it does today. A top that cannot be read on image 11 falls to today's law too, which is the quiet side.

### What changes, against image 10

Image 10 (md5 `14393f53…`) with, and nothing else:
- the kernel's chunks: 1.3's `xImage` (3,768,384 bytes in a 5,242,880-byte partition);
- in `/module_driver`: 1.3's `axp2101.ko`, `soc_i2c.ko`, `volume_nju72315.ko`, `x1600_hiby_rs2ii_sound_card.ko`, `sa_sound_switch.ko`, `soc_aic.ko`, `fusb302b_add.ko`, `cw2015.sh` and `driver_default_init_script.sh`, and `soc_msc.ko` made from 1.3's (sha256 `3d3b1658…`) by `rs2ii_msc_patch.py` with the same six words 0x3c further on (checked: the seven words there are 1.2's);
- the build stamp;
- as the user decided (below): `/usr/oasis/oasis-ui` replaced by a release build that has the volume work, and the ADB serial from the chip's ID as D322 gives the R1 and R3 Pro II.

Built as image 10 was, by hand and not by the packer: `native/rs2ii/tools/rs2ii_image11.sh`, which takes image 10 and HiBy's 1.3 by their md5s and refuses anything else. The root filesystem grows by about 12 KiB before packing (41,111,552 bytes now, in 47,185,920).

### The ways back

Only the main `kernel` and `rootfs` are written, as with every image so far; the recovery's own kernel and system (`kernel2`, `rootfs2`) are untouched, so the recovery key and `bootmode.sh Recovery` work as they do now.
- Image 10 stays on the card as `rs2ii-image10.upt` and on the PC. Back through the firmware page, as before.
- **New with this image: the kernel itself changes.** If it did not start there would be no ADB and no firmware page. The recovery key reflashes whatever `rs2ii.upt` is, and that would be image 11: the card goes to a computer, image 10 is renamed `rs2ii.upt`, then the button under the knob at power-on. No other button is held at power-on (PLAYERS.md).
- HiBy's stock 1.2 and 1.3 are both on the PC, and either installs the same way.

### What could go wrong, and how it would show

| What | How it would show | What then |
| --- | --- | --- |
| The kernel does not start with this root filesystem | Logo and nothing after, no ADB | The recovery key with image 10 as `rs2ii.upt`, above. HiBy ships this kernel for this board, so the risk is in what the image adds (`S12zram.sh`, `S91adb_always`, `sonix_launch`) |
| The card power patch misbehaves on 1.3's driver | The card missing at a start or after a wake; PC27 not going `lo` with the card out | Image 10 back. The patched function is unchanged, so this should be image 10's behaviour |
| `axp2101.ko`'s new charge and battery work fights D341's charge limit | The limit not holding, or the battery cut off again as before D341 | Read REG64 and REG18 after a start, a plug and a wake before trusting it. If they fight, image 10 back, and the limit is worked out again for this driver |
| Standby changes: the cable as a wake source, the new resume step | A sleep that ends at once, or more drain in a night | The night off the cable, as for image 10; `railwatch.sh` |
| The volume conversion is wrong | A level that jumps at the first start | The test above before any flash; at the first start the volume is read from the log before anything plays, with headphones off |
| The trim's gain clicks or is audible as a step | Heard while turning the wheel | Fixed in an update, no flash |
| The new battery profile reads differently | The percentage jumps once after the flash | Expected once. Watched over a full charge and discharge |
| The recovery refuses the image | The firmware page or the recovery says so, nothing written | `tools/ota-sim.sh` with the unit's recovery dump at stage 1 looks for this first |

### The stages

0. **The volume work, no flash.** In the Sonix fork and Oasis, as "In Oasis" above, with the conversion test and the offscreen checks against a stand-in card that says 52. Released as an ordinary update. On image 10 it changes nothing, which is checked on the RS2 II with `session.py check` and by ear. No image is built until this is on `main`.
1. **Build on the PC, no flash.** `rs2ii_image11.sh`; the image unpacked again and compared with image 10 entry by entry: only the kernel, the ten files above, the stamp and whatever the decisions add may differ, with every mode, owner and link kept. `modinfo`'s `vermagic` the same on all 32 drivers. `tools/ota-sim.sh` with `backup-2026-10-27/mtd4-rootfs2.bin` says the recovery would install it to the byte.
2. **Before the flash, on the player, read only and at the user's word.** The battery over 80 % on the cable. `/usr/data` and the card's `.oasis` copied to the PC and checked by SHA-256. REG64, REG18, the battery's percentage and voltage, and the volume, limit and gain written down. On the card, image 11 as `rs2ii.upt` and image 10 as `rs2ii-image10.upt`, each md5 checked there; the firmware page's own look says ready.
3. **The flash, at the user's word at that moment.** Settings, Software update, Firmware update, Install. Headphones off the player.
4. **After it, the same day.** `uname -v` says build 171; the ten files by hash; no error in `dmesg`; the card and its library; the update put back with `session.py check` and `boot on`. The log's volume line before any sound: the same dB as written down at stage 2. Then by hand: the wheel through 0 to 100 at each gain, a DSD track, line out on both sockets, the limit. The card pulled and put back with PC27 read, as for image 10. The charge limit's registers after a plug and after a wake. USB DAC with the PC, entered twice without unplugging, and with an iPhone if the user has one to hand. A PD charger.
5. **A night off the cable, then days of use.** The sleeps' mV against image 10's nights; the battery's percentage over a full cycle. Then the decision's row, PLAYERS.md, TEST-HISTORY.md, and whether the public release and the site say 100 steps for the RS2 II.

**Stage 0, done on the PC on December 10, 2026; untried on a player (D357).** The Sonix fork's `volume-steps` branch (`94c73f2`, on `oasis-transfer` `97b3b9e`) and Oasis's `feature/rs2ii-volume-steps`, as "In Oasis" above, with the correction there: the test is 52 against anything else. The conversion and the law: `tools/volume-law-test.c` (all 51 old levels, mute included, to the same dB and back to the same index; every new volume back to the loudest old level not louder; a stand-in config settled on a card at 100, at 52, at 52 again and back at 100) and `tools/volume-law-check.py` (every volume's chip index and trim held against 1.3's `ot_devices.json`, both chip tables against the drivers, and the old-to-new index map the same at all three gains). The offscreen checks with stand-in cards at 52 and 50. Line out keeps no saved level (D193), so it has nothing to convert; its index 100 is 0 dB on both. A settings reset now keeps the scale with the volumes it keeps. Results in TEST-HISTORY. Not done: anything on the RS2 II (`session.py check` of the exact program, the try under image 10, by ear), the merges and the release.

**Stage 1, done on December 10, 2026, as a trial; no flash.** `native/rs2ii/tools/rs2ii_image11.sh`, in WSL, from image 10 (md5 `14393f53…`) and HiBy's 1.3 (md5 `ddf1362b35e48da97bd27944a90b6cec`, sha256 `c6ad45db…`); it refuses any other. `rs2ii_msc_patch.py` now takes 1.3's `soc_msc.ko` too: its `ingenic_mmc_set_ios` is 1.2's 0x558 bytes 0x3c further on but for two string labels and two line numbers, none near the patch; the six words go in once each stock word, and the seventh kept between them, is checked, and the result is pinned at `ea80172ec87c98e22344564759421b7984efa4944afb65fa1ac7302d0b0956a2`, its branches landing where image 10's do. **The image's Oasis is a trial:** stage 0 is not merged or released, so the image carries the branch's development build `befb3d16` (`0.9.0-beta.5+development`) and is named `rs2ii-image11-trial.upt`: 46,288,896 bytes, md5 `b4e39a0eb9f124ea1109044d8681a9df`, `build_version` `101220261428`; the kernel 1.3's, 3,768,384 bytes (md5 `43fb80ea…`, `Linux-4.4.94+`); the root filesystem 42,102,784 bytes (md5 `ba9b343b…`, 81 chunks) in a 47,185,920-byte partition, about 1 MB larger than image 10's for the new Oasis, not the 12 KiB the plan guessed. Kept in WSL in `/root/oasis-build/image11/` and on the PC in `<path> RS2 II\image11-trial-2026-12-10`, not in Git. Unpacked again from the two `.upt` files alone and compared (`tools/rs2ii_image_compare.sh`): every chunk of both parts named after the one before and listed, the joined parts matching `ota_update.in`; nothing differs outside `ota_v0`; of 2,486 entries 2,473 keep their type, mode, owner, link and contents, and the rest are the planned ones: the ten files in `/module_driver`, `/usr/oasis/oasis-ui`, `system-info.json`, `S440adb` with D322's one line, and the new `/usr/bin/oasis_adb_serial`. All 32 drivers' `vermagic` is `4.4.94+ preempt mod_unload MIPS32_R2 32BIT`. `tools/ota-sim.sh` with `backup-2026-10-27/mtd4-rootfs2.bin`: the recovery would write the kernel and system to the byte and set an ordinary start. The final image is the same script with the release that has D357 in place of the trial's program, without `--trial`.

**The final image, December 10, 2026.** Release `0.9.0-beta.6` (tag `v0.9.0-beta.6`, `ef1b4a0`; tagged, not yet signed or published) has D357, and its `hiby` program `a1f82d8d` passed `session.py check` on the RS2 II and runs there as its update on image 10. Image 11 made with it, without `--trial`: `rs2ii-image11.upt`, 46,288,896 bytes, md5 `a0ac81207a3d3b36afa7cc30dc9e6b08`, compared with image 10 and passed by `ota-sim.sh` as the trials were; in WSL at `/root/oasis-build/image11-final/` and on the PC in ``<path> RS2 II\image11-2026-12-10`. Stage 2 is next, at the user's word.

**Stage 2, done on December 10, 2026, at the user's word ("do stage 2 now"); no flash.** The RS2 II on the cable at 91 %, charging (4,162 mV); REG64 `0x05`, REG18 `0x08`, REG62 `0x0d`, REG00 `0x28`, REG01 `0x15`. In `config.ini`: volume 68 (raw 34 of 50), 4.4 mm 38, USB-C 38, gain 0, the limit off, Stop at 80 % on, no `volume_scale`; it runs release 0.9.0-beta.6 (`a1f82d8d`) as its update. `/usr/data` (21 files and the `localtime` link) and the card's `.oasis` (22 files, 337 MB) copied to `<path> RS2 II\backup-2026-12-10\before-image11`, every file's SHA-256 the same on the PC as on the player. The card had no `rs2ii.upt` at its top (only `Oasis-Core-Firmware-0.9.0-beta.5-hiby.bin`, left as it was). Image 10 (`14393f53…`) and image 11 (`a0ac8120…`) each put on it as a `.part`, its md5 read there, then named: **`rs2ii.upt` is image 11 and `rs2ii-image10.upt` image 10.** Both are also on the PC in `<path> RS2 II\image11-2026-12-10`. The firmware page's own look (`oasis-ui --firmware-look`, the installed `a1f82d8d`): `rs2ii-image10.upt` state 2, ready, in 8.0 s; **`rs2ii.upt` state 6, `FIRMWARE_OTHER_KERNEL`, in 0.4 s**. **This plan was wrong about stage 3:** since D345, Software update's Install refuses any image whose kernel is not the one the player runs and says it needs the recovery key, so image 11, with HiBy's 1.3 kernel, cannot be installed from the Firmware update page. It goes on by the recovery, which reads `rs2ii.upt` from the card: the button under the knob held as the player powers on, or `bootmode.sh Recovery` from ADB. That is the path `ota-sim.sh` simulated at stage 1, and it is the way back too (image 10 renamed `rs2ii.upt`, on a computer). Which of the two, at the user's word. Seen as well: the look calls image 10's file ready (2) rather than the same (3), though the player runs image 10; not looked into. From here the recovery key, pressed by mistake, would install image 11.

**Stages 3 and 4, December 10, 2026, at the user's word ("You run it over ADB", then "Unplugged, go"); D359.** Before: the 3.5 mm socket read plugged, so the flash waited until the user emptied it; both sockets empty, battery 91 % on the cable, `rs2ii.upt` read `a0ac8120…` on the card. `bootmode.sh Recovery` moved `/dev/mtd5` from `ota:kernel` to `ota:kernel2` at 15:41:54 UTC, then `reboot`; the RS2 II was back on ADB 47 s later. After it: `uname` `4.4.94+ #171 PREEMPT Tue Dec 1 19:23:43 CST 2026`, `build_version` `101220261533`, `ota:kernel` again; the ten changed files by hash, 1.3's and `soc_msc.ko` `ea80172e`, the drivers loaded; the chip-ID ADB serial (D322); Oasis `a1f82d8d` running from `/usr/data/oasis` (the image's copy is the same program), with the card and its 894 albums and 11,235 tracks, the queue resumed. Its log before any sound: `darwin: Playback Volume tops at 52: HiBy 1.3's law, volume 0..100`, `player volume 60 -> 55 (-40.0 dB -> -40.0 dB at high gain)`, `player volume_balanced 38 -> 38 (-62.0 dB -> -62.0 dB at high gain)`, `set volume to 55 (chip 32 of 52, trim 0.0 dB, -40.0 dB at high gain)`, `OASIS_SESSION_READY ms=4031 volume=55`. In the kernel's log, eight `nju72315_write_reg:[i2c-gpio3] addr:[64|65] error:[-6]` at 9.166 to 9.172 s, Oasis's first two volume writes, 11 ms before `hm200_power_ctrl:enable`; none after. The chip driver's sysfs `volume` read `L: 0 (0.1dB)` throughout, which looked like full level; read from the driver, that file shows only what was written through it (`nju72315_volume_store` alone sets it). With nothing in either socket, a step of the mixer to 31 and back to 32 logged no error, and the user played a track: two stream starts (`hm200_start` at 577.97 and 585.09 s) with no error. Both of HiBy's sound card drivers call `codec_volume_set` at `hw_params` and at `aic_trigger_start`, and at a route change, so a stream always starts at the mixer's level. Not tried yet, stage 4's by-hand part: the wheel through 0 to 100 at each gain, a DSD track, line out on both sockets, the limit, the card pulled with PC27 read, the charge limit's registers after a plug and a wake, USB DAC twice without unplugging, a PD charger; then stage 5.

**Release 0.9.0-beta.7 on image 11, read on December 10, 2026.** Stage 0's merges are done (Sonix fork PR 1, `c8d43f7`; Oasis PR 199, `1d4d4ad`), and the volume work went out in 0.9.0-beta.7 (tag `v0.9.0-beta.7`, `5740915`, PR 204), which another session signed, published and installed. Read from the RS2 II over ADB afterwards: `uname` still `#171`; the chip-ID serial; the running program is the update in `/usr/data/oasis`, `c69ef655`, which names itself `version=0.9.0-beta.7 program=hiby`; `previous.txt` and the image's own copy in `/usr/oasis` are beta.6's `a1f82d8d`; `soc_msc.ko` `ea80172e`; no `boot-tries`. Its log: `darwin: Playback Volume tops at 52: HiBy 1.3's law, volume 0..100`, and the user's own turns of the wheel from 67 down to 62 in steps of one, the trim going -1.0 and 0.0 dB by turns (`set volume to 62 (chip 38 of 52, trim 0.0 dB, -28.0 dB at high gain)`). `config.ini`: volume 62, 4.4 mm 38, USB-C 38, `volume_scale = 52`, the limit off. The image itself still carries beta.6, so a start from the image's copy would run beta.6, which has D357 too. **Still to do:** the rest of stage 4 by hand, as listed above (the wheel has only been seen from 67 to 62 at one gain, in the log and not by ear here), and stage 5.

**The public image on image 11, prepared on December 14, 2026; nothing published, flashed or signed.** To 0.9.0-beta.14 the public `rs2ii.upt` was made from image 10, so no public build gives 100 steps (issue 14 on the public firmware repository asks for them). The release scripts' `rebuild_images.sh` for the next version takes image 11 (md5 `a0ac8120…`) instead and checks that what it writes carries 1.3's kernel; a trial made by it with beta.14's program differs from image 11 in `/usr/oasis/oasis-ui` alone, and `ota-sim.sh` says the recovery would install it ([Test history](TEST-HISTORY.md)). The public README says how to move to it. **It goes out in the next beta, for testers to try (D394, the user, the same day): 0.9.0-beta.15, published that evening.** The recovery key, the only way in for a player already on Oasis Core, was used by hand on the user's RS2 II the same day, with a trial of this image, and worked. Still untried on image 11, so to be said to testers: a night off the cable; the card pulled and put back; the charge limit after a plug and a wake; the wheel above 79 and below 21, and at Mid and High gain. The freeze of December 14 on the RS2 II came under image 11, and its cause isn't known.

### Decided by the user, December 10, 2026 ("OK" to each)

1. **The image's own Oasis.** Image 10 still carries `853b90ec` of November 5. Image 11 carries the release build that has the volume work in `/usr/oasis`, so the copy that runs after an Install, or after failed starts, knows the 52-step driver.
2. **The ADB serial from the chip's ID** (D322's hash), so this RS2 II no longer says `ingenic_` beside the R1.
3. **DSD at an in-between volume** plays at the chip step, and the level shown says so.
4. **The trim is on every PCM track,** as HiBy has it, so the levels are HiBy's. No switch.

## The ways back

| # | Way back | Image 8 | Image 9 |
|---|---|---|---|
| 1 | Power menu, Restart in SonixOS | Stays | Row hides itself, already built |
| 2 | Lowest side button once the logo shows, the knob first. Held before the chip starts it gave the chip's USB boot mode and a blank screen (TEST-HISTORY) | SonixOS | The image's Oasis, past any update |
| 3 | Failed starts | Update, then the image's Oasis, then SonixOS | Update, then the image's Oasis, then stops with ADB up |
| 4 | ADB | Stays | Stays |
| 5 | `bootmode.sh Recovery` from ADB | Stays | Stays |
| 6 | Recovery button | Stays, and needs a good `rs2ii.upt` | Stays, and needs a good `rs2ii.upt` |

## What could go wrong

| What happens | What you would see | What then |
|---|---|---|
| The new script has a mistake | Logo, then black | ADB is up before it: way 5. Stage 1 looks for this |
| Recovery refuses a root filesystem this size | The flash fails, and recovery says so or starts again | `rs2ii.upt` is then image 8 itself, so way 6 would only try it again: take the card to a computer, name `rs2ii-oasis-logo.upt` `rs2ii.upt`, then way 6. The packed size is under the partition's, but no image this large has been tried |
| The image's Oasis has a fault an update does not | A failed start, then SonixOS | Fixed by an update in `$H`, with no flash |
| The settings partition is erased | Oasis comes up, settings from the card | Nothing to do. Anything changed in the last 30 seconds is lost |
| No card in at that first start | Oasis with default settings, until the card comes | They come back then, over the defaults (D111) |
| Image 9 turns out to miss something of SonixOS's | Found in use | Back to image 8 through the firmware page: copy it to the card as `rs2ii.upt` |

## Decisions for the user

Settled by 2026-11-05: two flashes; the Sonix branches `oasis-in-image` and `oasis-only`; Oasis as the default in image 8; the features in [SONIXOS-FEATURES.md](SONIXOS-FEATURES.md); stand-ins only, as a real erase of the settings partition was not tried.

1. **Two flashes rather than one?** Recommended.
2. **A new branch of the Sonix repo** for images 8 and 9.
3. **Oasis as the default in image 8,** with SonixOS only when asked for or after six failed starts? Recommended, as it is what makes an erase harmless.
4. **Which more of SonixOS's own features** to build before image 9: [SONIXOS-FEATURES.md](SONIXOS-FEATURES.md).
5. **A real erase test** at stage 3, or stand-ins only? Stand-ins are recommended unless there is a reason to doubt them.
