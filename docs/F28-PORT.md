# The Surfans F28 port

Written 2026-11-17. The F28 is the first player on Ingenic's older X1000 and on the older HiBy OS (Linux 3.10.14, glibc 2.16). Section 1 is read from Surfans' firmware V2.5, section 1a from the unit over ADB. The unit was flashed once, at the user's word, with D274's image (V2.5 with ADB from boot); nothing of Oasis's has run on it. Where this page proposes, it is marked **proposed**: nothing in section 4 is agreed.

## 1. What the stock image says

Read from `<path> F28\F28_V2.5\update.upt` (48,295,936 bytes, md5 `15fefc6c4d65436713e87e7b70fe0ff5`, sha256 `9641bca6…`, the unit's own firmware version), unpacked in WSL under `/root/f28-stock` (the system with `ubi_reader`, the kernel from its uImage). No repo touched.

| What | Read from the image | Where |
| --- | --- | --- |
| Update file | An ISO 9660 with Rock Ridge (mkisofs on Windows): `system.ubi` first, then `uboot.bin`, `uimage.bin`, `update.txt`, `version.txt`, `_gitigno`. `update.txt` names the kernel and the system (`full_upgrade=yes`) with each one's md5; `version.txt` is `name=k2p`, `ver=2025-09-08T10:39:00+08:00`. **No signature.** The loader file is in the ISO but not in `update.txt`, so an update does not write it | the ISO |
| Chip and loader | Ingenic **X1000**, one XBurst core at about 1 GHz (`lpj=5009408`). U-Boot `k2p-sfcnand` on SPI NAND: the kernel at 3 MB (4 MB long), **a recovery kernel at 9 MB (5 MB long)**, the system on UBI (`mtd4`, `ubi0:rootfs`) and the user's data on a second (`mtd5`, mounted at `/data`). Its built-in command line says `mem=32M@0x0`, **but the loader rewrites it at start: the unit's kernel runs with `mem=64M@0x0`** (section 1a) | `uboot.bin` |
| Kernel | Linux 3.10.14, gzip uImage loading at `0x80010000`; a board file, not a device tree | `uimage.bin` |
| System | Buildroot 2014.05, **glibc 2.16**, o32 MIPS32r2 (`hiby_player`'s flags `0x70001005`); UBIFS format 4, LZO, LEB 126,976 bytes, 349 LEBs of at most 1,024, 2,479 entries (no hard links, no device nodes, no setuid) | `system.ubi` |
| Player | HiBy's `hiby_player` (6.6 MB), `model_info.ini` "F28 V2.5"; its layouts are 320 wide: **320x480**, the M1 Plus's size (the unit's framebuffer agrees, section 1a) | `usr/resource` |
| Converter | **ES9018K2M** (`ES9018_K2M Digital Filter`, `I2S_DSD In`, `LOUT` controls); its driver has two filters, fast and slow roll-off; HiBy's own four filters do not move its filter register (D261); gain is two of HiBy's volume tables (D265) | kernel, `hiby_player` |
| Power | **AXP2101** (the R1's) and a **CW2015** fuel gauge | kernel |
| Radios | **AP6212A**: BCM43438 Wi-Fi (`fw_bcm43438a1.bin`) and Bluetooth (`BCM4343A1….hcd`), the AP80 Pro Max's family. The firmware carries a fixed Wi-Fi address (`/firmware/wifimac.txt`), the same on every F28; the unit's `wlan0` shows Broadcom's placeholder `00:90:4c:11:22:33` instead | `firmware`, `lib/firmware` |
| Touch | Hynitron **cst3xx** | kernel |
| Chip ID | `/proc/jz/efuse/efuse_chip_id`, as on the X1600: `tools/players.py` tells F28s apart by it (D256) | kernel |
| Start | `rcS` runs `S??*` in order and **stops the whole start at the first that fails**: `S10mdev`, `S30_mount_userdata` (`/data`), `S39_recovery` (a factory reset when `/data/recovery_all` exists), `S40bt_init`, `S50sys_server`, `S91_early_mount.sh` (the card at `/mnt/sd_0`), `S92_03_start_music_player` (`/ui_data/player` if it is there, else `hiby_player.sh`, which **reboots when `hiby_player` exits**), `S99__99__end` (clears the loader's watchdog flag) | `etc/init.d` |

### The buttons (the kernel's gpio-keys)

| Button | GPIO | Code | At power-on |
| --- | --- | --- | --- |
| Power | PB31 | 116 | the only button to hold, for about a second |
| Play | PB6 | 164 | nothing known |
| Next | PB28 | 163 | **never**: PB28 may be one of the X1000's boot-select pins (not verified) |
| **Previous** | **PC24** | 165 | **the recovery key** (below) |

The volume keys are an input of their own, `sa-ring-keys` (the RS2 II's name for its knob's input); their codes are to be read with a press.

## 1a. Read on the unit, November 17, 2026

Over ADB on Only charge, with D274's image, read only (`players.py`, a shell script from `/tmp`, deleted after).

| What | Read |
| --- | --- |
| Identity | `players.py`: model `F28`, firmware `F28 V2.5`, unit `u-433e95ec26` by its chip ID (`/proc/jz/efuse/efuse_chip_id` prints `--------> chip id: …`). ADB serial `F28`, the same on every F28 (`iSerial`). Bluetooth address from the loader's `bt_mac` on the command line, the unit's own; Wi-Fi the placeholder |
| Chip | `system type: k2p`, Xburst V4.15 with FPU, BogoMIPS 1001.88: one core at about 1 GHz |
| Memory | Command line `mem=64M@0x0`; **57,764 kB to Linux**, as the AP80 Pro Max. With HiBy running: 8.2 MB free and 19.7 MB with the caches; `hiby_player` holds 21.5 MB (peak 23.9 MB), `adbd` 0.9 MB |
| Flash | `uboot` 512 KB, `logo` 2.5 MB, `kernel` 6 MB, `recovery` 7 MB, `rootfs` 64 MB, `data` 48 MB |
| Storage | The system's UBI volume holds 488 LEBs (54 MB as a file system, **14 MB free**); `/data` 39 MB, **32 MB free**; the card at `/mnt/sd_0` |
| Screen | `jzfb`, **320x480, 32 bits**, stride 1280, **one page** (virtual size 320x480: nothing to pan to; asked for 960 lines, the driver says yes and keeps 480). An **ST7796S on the smart-LCD (SLCD) controller**: it keeps its own picture and is sent a frame on a pan. The driver says XRGB8888, but HiBy writes RGB565 in each pixel's low 16 bits, the top 16 zero, and that is what the panel shows (D276) |
| Inputs | `sa-ring-keys` (event0, the volume), `cst3xxx` (event1, touch, 0..320 by 0..480 as the screen), `gpio-keys` (event2) |
| Sound | ALSA cards `tyin_x1` (HiBy's name for the board, as `tyin_x1.upt` in `hiby_player`) and `sa_spdif` |
| ADB beside HiBy | `adbd` started by `S90adb` holds the function (`adb_open` in the kernel log); `hiby_player` at 6 % of the processor with it 91 % idle, so its `sa_adb` does not spin on finding it taken |

| Keys | `gpio-keys`: 116, 163, 164, 165 (Power, Next, Play, Previous). `sa-ring-keys`: **105 and 106, a wheel**, the AP80 Pro Max's codes for its wheel. Which way is which, by a turn, in stage B |
| Touch | `cst3xxx`: single touch, `ABS_X`, `ABS_Y`, `ABS_PRESSURE` and `BTN_TOUCH`; its range (this `getevent` has no `-p`: it waits for events) by `touch.py` in stage B |
| Converter | ALSA card 0 controls: `ES9018_K2M Digital Filter` (0 to 4, but two filters in fact: 0 fast roll-off, anything else slow, register 7's bit `0x20`; HiBy's four filters leave it at fast, D261), `Left` and `Right Playback Volume` (0 to 255 each), `Output Port Switch` (0 to 5), `Hardware Mute`, `isDSD` |
| Memory, HiBy stopped | `hiby_player.sh` stopped first, then `hiby_player`: **34.3 MB free, 37.9 MB with the caches** (8.2 and 19.7 with HiBy). What stays: the Bluetooth daemons (about 8 MB together), `sys_server`, `adbd`. A restart (`reboot`) brought HiBy back, ADB up about 20 s after |
| Flash backup | All six partitions, read with `dd` to a folder in the card's `.oasis` (removed after, with `.oasis`, which was not there before), each md5 checked on the player and on the PC: `<path> F28\backup-2026-11-17` with `md5sums.txt` (128 MB). Taken after D274's flash, so `rootfs` is D274's system; `uboot`, `logo`, `recovery` and `data` are the unit's own |
| Loader in flash | **Not** the update's `uboot.bin`: the factory loader, which no update writes (its built-in command line is the same; it sets `mem=64M` and the unit's `bt_mac` at start). The kernel in flash is the update's `uimage.bin` byte for byte |
| I2C from user space | **None**: no `/dev/i2c-*` at all, so nothing outside the kernel can talk to the ES9018K2M or the AXP2101. The converter's registers can still be read from the driver's own copy in memory through `/dev/mem`: pairs of (register, value) words, register 7 at physical `0x68e758` (D261) |

Still to read, in stage B: touch's range, the wheel's direction, the filter's five values (read since: two filters, D261), the output port's six, and whether the one-page screen tears.

## 2. ADB

**Stock has none that answers.** Settings, USB mode offers three choices, and `hiby_player`'s USB code (`system_if_usb_select_device`, read 2026-11-17) sets the gadget for each:

| Choice | Its value | USB | What runs |
| --- | --- | --- | --- |
| DAC decoding | 0 | `C502:0087`, `uac_sa` | the USB DAC |
| Data transfer | 1 | `C502:0086`, `mass_storage` | the card; `kill_adbserver.sh` if ADB was up |
| Only charge | 2 | `18D1:0D02`, `adb` | **no `adbd`**: `hiby_player` keeps the ADB function for its own `sa_adb` protocol |

So on Only charge the PC lists the unit as `F28` and offline: an ADB trace showed its connect never answered. A fourth setting, `mass_storage,adb` with `adbserver.sh` started, is in `hiby_player` but no choice uses it. The firmware's `K90adb`, which starts `adbd`, is in `init.d` under a `K` name `rcS` never runs, and nothing calls it; no menu, card file or key starts it.

**The image that adds it (D274).** `native/rs2ii/image-f28/make-image.sh` takes Surfans' V2.5 and adds two files to its system, nothing else: `/etc/init.d/S90adb`, which runs `K90adb start` before the player (unless `/data/disableadb` is there, and always succeeding, as `rcS` requires), and `/etc/oasis-image`, which says what the image is. The system is unpacked with its owners kept, packed again with the stock superblock's own settings, and checked entry by entry against the stock one (`image-f28/ubifs-manifest.py`): the two files and the two folders' sizes are the only differences. It goes back in the ISO in the stock system's own extent (it is the same length, 44,314,624 bytes), with `update.txt`'s sum for it changed; every other byte of the ISO is Surfans'.

Built 2026-11-17: `<path> F28\image-f28-adb-2026-11-17\update.upt`, md5 `12bb157eface6660e4b03d6e9f5a54e0`, sha256 `2ebe97c8…`, its system md5 `ed83c001…`. **Flashed 2026-11-17 at the user's word**, by Firmware update, Via SD-card, after the recovery had been tried (section 3). The card keeps the stock image as `f28-stock-v2.5.upt`; `update.upt` on it is this image.

With it, ADB answers when USB mode is **Only charge** (the PC lists `F28` as a device); Data transfer and DAC decoding are as they were. `hiby_player`'s `sa_adb` does not spin on finding the function taken (section 1a).

**From the PC while Oasis runs (D261).** `adbw` knows the unit as `ADB_PLAYER=F28`, and `native/rs2ii/tools/f28remote.sh` (in WSL) drives it, as `m1remote.sh` does the M1 Plus:

- `key CODE`: a key on `gpio-keys` (116 power, 164 play, 163 next, 165 previous).
- `hold CODE MS`: a key held. Power held for a second opens the power menu, which closes itself after 15 s.
- `wheel up|down N`: the ring.
- `tap X Y` and `drag X Y DX DY`: `touch.py` on the `cst3xxx`, in screen pixels.
- `regs`: the ES9018K2M's registers 0 to 16 as its driver last wrote them.
- `page`: the screen, named by the nearest offscreen render. It compares edges, so it works in either colours.
- `log N`: the end of Oasis's log.

With it the DAC page, the pull-down, the keys, the screen and every sample rate on the card were tried with nobody at the unit (TEST-HISTORY).

## 3. The loader, the recovery and the ways back

Read from `uboot.bin` (U-Boot proper at offset `0x6000`, linked at `0x80100000`), the function at `0x80101c14`:

1. If the CPM scratch register (`0xb0000034`) holds `0x1a1a`, the recovery signature, it is cleared and the **recovery kernel** starts (`sfcnand read 0x900000 0x500000`). Firmware update, Via SD-card writes it (`echo recovery > /proc/jz/reset/reset`) and restarts.
2. Otherwise GPIO 88, **PC24, the button marked Previous**, is read 20 times; held (low), the recovery kernel starts.
3. Otherwise the kernel at 3 MB.

The recovery kernel is in its own place in the flash (`mtd3`, 7 MB), which an update does not write (`update.txt` names only the kernel and the system). **Read 2026-11-17 from the flash copy:** Linux 3.10.14 with an xz initramfs whose `S90user` starts `recoveryd`. Its card scripts mount the card at `/mnt/sdcard` and loop-mount **`/mnt/sdcard/update.upt`** as the ISO at `/mnt/autoupdate/autoupdate`; `recoveryd` reads `autoupdate/update.txt` and `version.txt` (product and version names), and for each section it finds checks the file's md5 and writes it: **configure, bootloader, kernel, splash, rootfs and userfs**. So an image can also carry the boot logo (splash, the `logo` partition) or a loader, which Surfans' update does not. That it installs `update.upt` from the top of the card was also seen on the unit (below).

**The ways back**, in the order they should be tried:

- **The stock image** stays on the PC (`F28_V2.5\update.upt`) and on the card as `f28-stock-v2.5.upt`; renamed `update.upt`, it undoes anything: Settings, Firmware update, Via SD-card, or Previous held at power-on. The recovery leaves `update.upt` on the card after installing it.
- **Previous held at power-on** starts the recovery with whatever is on the card: the way back when the system will not start. **Tried 2026-11-17** with the stock image on the card: the recovery reinstalled V2.5 and the player came back by itself.
- **`/data/disableadb`** turns ADB off in the changed image without a flash.
- A system that never reaches `S99` leaves the loader's watchdog flag set; what the loader then does is not read.

**Never at power-on:** Next (PB28, possibly a boot-select pin). Previous is the recovery key and reinstalls whatever `update.upt` the card holds: hold it only with a good image there.

## 4. What Oasis on the F28 would be (proposed)

Everything here is **proposed**, not agreed, and the rest of stage A (section 5) can still change it.

- **One program, one more row.** An `F28` row in `native/rs2ii/src/device.c` and a model row on a Sonix branch made for it (`f28-oasis` in `the Sonix fork`, with the user's agreement), told by `model_info.ini`, as the AP80 is by `config.json` (D175). The ES9018K2M on the DAC page (D181's naming: **DAC**) with the filters its control offers (five; HiBy names three, the other two to be told by ear or from the driver), gain if `Output Port Switch` carries one, DSD by `isDSD`; the volume on the converter's own 0 to 255 per channel; the wheel as the AP80's (105, 106); the AXP2101 as the R1's; the CW2015 for the battery.
- **A boot logo** can go in through the recovery's splash section (section 3), into the `logo` partition, as D118's logo on the HiBys; not before the user asks for it.
- **The layout is the M1 Plus's.** 320x480 with the M1 Plus's passes (D231, D233, D234) as they are; the framebuffer is 32 bits as the M1 Plus's, so Oasis's RGB565 is widened as it is copied, as on the M1 Plus. It has **one page**, where every other player has two: the guardian copies each frame into the page being shown, so a frame can tear. Whether it does, and whether the panel keeps its own picture, is seen in stage B. Touch `cst3xxx` calibrated if it reports the panel's range rather than the screen's (as D137, D177).
- **Oasis alone, as on the AP80.** 57.7 MB to Linux, as the AP80 Pro Max, and HiBy holds 21.5 MB of it: there is no room for Oasis beside HiBy, so the F28 runs Oasis **alone**, HiBy stopped (the AP80's `alone`, D178, and its boot choice, D186). With HiBy stopped there are 37.9 MB with the caches (section 1a), about twice the 18 MB an AP80 check peaks at, so Oasis needs **no lean profile** to fit; the cover caches are sized as the AP80's and measured in stage C.
- **One core at about 1 GHz.** Lists are timed on the unit (D232's pacing); if 60 frames a second does not hold, the F28 gets Reduced motion's timings by default, not a slower UI everywhere.
- **glibc 2.16.** Oasis is built against glibc 2.22 (the RS2 II's toolchain). Either it carries its own 2.22 runtime in its folder and starts through it, or it is built against a 2.16 sysroot; stage B tries the first, as it changes no toolchain. Same o32 MIPS32r2 hard-float ABI, to be confirmed with `readelf` on the unit.
- **Where it lives.** `/data/oasis` (the F28's user data mounts at `/data`, not `/usr/data`: D72's place for this player; 32 MB free), the card's `.oasis` (D21), settings copy `settings-f28`. The system has 14 MB free, less than Oasis with its fonts (about 18.5 MB on the M1 Plus), so Oasis is not in the image, as on the AP80 (D186).
- **How it starts.** `S92` already starts `/ui_data/player` in place of HiBy when it exists: an image can use that hook for the boot choice, HiBy kept as the way back, Play held at power-on for HiBy (if Play is safe there: to read).
- **The radios:** Bluetooth only (D271). The F28 offers no Wi-Fi in Oasis, though its AP6212A has it and the kernel shows `wlan0`. Bluetooth has not been tried yet.

## 5. Stages

As the AP80's (its page, section 5). Nothing is flashed without the user's word at that moment.

- **0. The recovery tried with the stock image** (Previous held at power-on, stock `update.upt` on the card). **Done 2026-11-17**: V2.5 reinstalled, the player back by itself.
- **F0. The ADB image (D274)**, at the user's word: `update.upt` from `image-f28-adb-2026-11-17` on the card, Firmware update, Via SD-card. **Done 2026-11-17**: ADB answers on Only charge; the stock image kept on the card as `f28-stock-v2.5.upt`.
- **A. Read only**, over ADB on Only charge. **Done 2026-11-17** (section 1a): memory with and without HiBy, flash, storage, screen, inputs and their codes, the converter's controls, identity, every partition copied to the PC, and the recovery's updater read (section 3). Left for B: touch's range and the wheel's direction, which need the screen or a hand.
- **B. The bounded trial**, offscreen then on screen, HiBy stopped (its script first, as it reboots at `hiby_player`'s exit). **Offscreen half done 2026-11-17 (D275):** `session.py check` passed with build `a0892de5`, the F28's own build for glibc 2.16 (no runtime of its own was needed: one symbol, `clock_gettime`, asked of `librt` as before 2.17), its row chosen by `model_info.ini`. The offscreen pages at 320x480, 5,808 tracks scanned in 189 s by the new `--library-scan`, the backend check, and HiBy back after the restart.
  **On-screen half done 2026-11-17 (D276), silent:** `session.py alone --ready` with build `9491f30e`, Oasis alone on the F28 with HiBy stopped, ready in 1.6 s with the card's 5,808 tracks and 519 albums; the user found the pages, colours and taps right, and every key reached it. What it took, each found on the unit: the output kept closed by a gate at the link (`src/output_gate.c`: every PCM and control open refused, the converter left as HiBy had it); one page drawn in place, as the driver says yes to a second page and keeps one; a pan after each frame, as the ST7796S on the smart-LCD controller keeps its own picture until a pan sends it one; RGB565 in each pixel's low 16 bits, as the controller reads it and HiBy writes it, though the driver says XRGB8888; and from the row, `gpio-keys`, `pwm-backlight.0` and `/data/oasis`. The keys: Play 164, Next 163, Previous 165, the wheel up 106 and down 105, as the AP80's. Not looked at yet: whether scrolling tears (a frame is drawn into the page the panel is being sent), standby and its wake, a day's use. Tried from the PC since (D261): the power key turns the screen off and on, and the screen goes off by itself after its five minutes. After a wake the panel stayed frozen until D264; with it, the light comes on about 350 ms after the key. Standby is refused while the cable is in, so it needs the unit off the cable.
- **C, D.** The card's library (scanned, D275). **Sound, begun 2026-11-17 (D277):** the F28's row in Sonix on the fork's `f28-oasis` (`0d77561`), made at the user's word, and Oasis's F28 build against it with the output open. The converter's controls, read from the kernel's handlers: the volume the value plus 11 into registers 15 and 16 (attenuation, 0.5 dB a step, 0 loudest; HiBy's volume tables on the F28 are the AP80's byte for byte); the filter control two filters in fact (0 fast roll-off, anything else slow); Output Port Switch the AP80's pattern, and it always reads back 0; mute and DSD handlers that do nothing, and **no DoP switch, so DSD always as PCM** (DoP the converter is not told of is white noise at full level). On the unit: a FLAC through the 3.5 mm socket, clean on both sides by the user's ear, the wheel moving the level, no playback errors.
  **Higher rates, tried from the PC (D261):** 48, 88.2, 96 and 192 kHz FLAC at 24 bit, an MP3 and a WAV each went out at its own rate (`S24_LE`, or `S16_LE` for the MP3) with no write recoveries. At 192 kHz the playback thread takes about 12 % of the core. Nobody listened to these: the check was the log.
  Not yet tried: the balance socket, S/PDIF (a card of its own, `sa_spdif`, which Sonix does not drive), line out (HiBy's level there is index 95), DSD files (as PCM; the card has none), listening above 44.1 kHz, Bluetooth, standby with sound. The charge settings are not offered (D271): Sonix asks the AXP2101 on `/dev/i2c-2`, and the F28 has no `/dev/i2c-*` at all.
  **The DAC page (D261):** the ES9018K2M's two filters, Fast and Slow roll-off, and Low and High gain since D265. Oasis finds the board from the device's product, so `main` needs no Sonix with the F28's board, and the F28's build writes the filter through `f28-oasis`. The pull-down keeps its gain buttons (D265). HiBy's four filters are not offered: tried on the unit, none of them moves register 7 off fast. The other registers were not compared, so what they do is not known. `session.py check` passed with build `bd3915ee`. On the unit, driven from the PC with nobody at it (`tools/f28remote.sh`), both the page and the pull-down set register 7: Slow `0xa0`, Fast `0x80`. Slow stays chosen across a restart, set again by Oasis at its start after HiBy leaves it at fast.
- **E.** Standby, the battery, the radios.
- **F.** An image with the boot choice, at the user's word.

## 7. Parity, as of 2026-11-18

Against HiBy's F28 firmware (its home screen on the unit, its settings layouts and `ot_devices.json`; injected touch does not open HiBy's menus, so its sub-pages were not walked) and against Oasis Core on the other players.

| Feature | On the F28 in Oasis |
| --- | --- |
| Library, playlists, folders, search, play modes, gapless, resume, crossfade, volume limit and start volume, balance, ReplayGain, EQ, MSEB | Yes |
| Language, brightness, themes, text size, screen timeout, key lock, clock, sleep timer, auto power-off, battery display, screensaver, reset | Yes |
| Digital filter | Yes, fast and slow: all the driver has (D261) |
| Gain | Yes, Low and High (D265) |
| USB DAC | Yes (D298), bit-perfect included. A change of sample rate still gives a pop |
| USB data transfer | Yes (D273). Tried from Windows: reads, an 8 MB write read back, eject, and the card back in Oasis with the library whole. Unplugging while shared is not tried |
| Coaxial (S/PDIF) output | **Not added.** HiBy has it (card `sa_spdif`, which opens and runs here); Sonix has no output for it. It needs a new output path and a coax receiver to verify it |
| Balanced socket, line out | Offered, not tried. Line out is now index 95, as under HiBy (D273) |
| Bluetooth | **Written, not proven (D278).** The radio starts and HiBy's paired devices are listed. Connecting, sound, volume and the headphones' buttons have not been tried. No codec choice (HiBy offers LDAC and aptX), receiver mode or Shared volume |
| Status light | Yes (D273): the file follows all three settings. The light itself has not been watched |
| In-line remote | None on this player: it has only its three input devices |
| DSD gain | Not offered: HiBy's applies to DoP, and DSD goes to this converter as PCM |
| Standby | Offered; needs the unit off the cable to try |
| Electronic text (HiBy's reader) | Not in Oasis, as with the EPUB reader left out by choice |
| What `main` had gained (Sleeves, playlist covers, list changes) | Yes: merged 2026-11-18 and running on the unit. Its decisions D257 to D260 are Pocket and the V1, so the F28's first four became D274 to D277. Merged again 2026-11-22 with main to D296 |
| Starting into Oasis by itself, boot logo, software update | Need an image of its own, flashed at the user's word (stage F) |

Not possible as things stand:

- **Charge limit and charge current:** no `/dev/i2c-*` reaches the AXP2101.
- **A third filter (minimum phase):** the driver's control has two outcomes.
- **Native DSD or DoP:** the card has no switch to tell the converter.
- **Windows naming it other than "Headphones":** the terminal type is fixed in the kernel's USB audio function.

Each of these would need a changed kernel, which means a flash.
