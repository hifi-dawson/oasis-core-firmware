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
