# Oasis Core on the Shanling M1 Plus

Written November 11, 2026, on `feature/m1plus-port` at `65da2e7`, and kept up to D227; the branch was merged into `main` on November 14, 2026 (D235), and what came after D227 is in [Players](PLAYERS.md) and [Decisions](DECISIONS.md). Oasis runs on the user's M1 Plus **from its card**, behind the launcher image Sonix put on the unit; it is not in any image, and nothing of it is flashed. Decisions D200 to D227 record the work; Sonix's `M1PLUS.md` (branch `m1plus-oasis`) is the full reading of the player, of which section 1 is the part Oasis depends on.

## 1. The player

| What | On the unit | In Oasis |
|---|---|---|
| SoC, memory | Ingenic X2000, two XBurst II cores (MIPS32r5); 128 MB, 117,884 kB seen, about 93 MB free at boot | built with the Codescape toolchain, `-mfp64 -mnan=2008` (D200) |
| System | Shanling's V2.1: kernel `5.10.21+`, glibc 2.28; the stock player is "MTouch", an AWTK program called `demo` | the build checked against glibc 2.28 |
| Screen | 3.2" 320x480, about 180 pixels to the inch (`lcd_h320qn01.ko`, reset PB20, its power the AXP2101's `bldo1`). The panel is sent each frame and keeps its own copy, noise after it powers up (D211) | row 320x480; the compact size (D204); the pages below 640 tall and 360 wide (D201, D203); the light waits for the first frame after a wake (`panel_keeps_picture`, D211) |
| Framebuffer | `jzfb`, XRGB8888, two pages (320x960). `read()` serves only the first page; a pan blocks about 15 ms, until the frame has gone; `FBIO_WAITFORVSYNC` waits for nothing; powering the panel up puts the display back on the first page | the lease widens Oasis's RGB565 as it copies (`fb_bpp` 32, D200); `tools/fbgrab.c` maps the page shown (D206) |
| Backlight | no backlight class: PWM channel 0 on PC00 through `/dev/jz_pwm` (`soc_pwm.ko`), 10 kHz, levels 0..100 of 101. Level 0 makes the pin a plain low output; 100 still runs the PWM. The channel is the module's, kept across processes until a reboot (D210) | Sonix's `pwmbacklight.c`, which takes over a channel left running (D202, D210) |
| Touch | Goodix GT9xx, `Goodix-CTP`, 0..320 by 0..480, a finger said by `ABS_PRESSURE` alone (no `BTN_TOUCH`) | `touch_pressure.c` on Oasis's own descriptor (D200) |
| Keys | `md-gpio-keys`: power 116, play 164, next 163, previous 165; `md-rotary-knob`: the wheel, 115 and 114; `axp2101-pek` | the wheel is the volume (D200) |
| DAC | ESS ES9069Q behind a Gowin FPGA (`codec_es9069q.ko`, `/dev/shanling_dac`); 3.5 mm and 4.4 mm | the DAC page: Shanling's eight filters by its names, gain Low or High (D208); line out at the fixed level, on both sockets since D384 (D193, D225); the coaxial digital output since D494 (section 7) |
| Card | one slot, mounted by the firmware at `/mnt/mmc`, from `mmc4` (`mmc3` is the Wi-Fi) | `card` and `card_host` in the row (D200); shared in ADB's place (D217); DAP sync's files on a share, under a player ID from the Wi-Fi radio's address (D220, D225); Wi-Fi transfer's programs, Shanling's five, use `/mnt/mmc` itself (D227) |
| Power | AXP2101 (I2C 6): the battery's power supply class, the power key, the panel's supply | the battery level as on the HiBys |
| Wi-Fi, Bluetooth | Realtek RTL8733BS: Wi-Fi by `8733bs.ko` on SDIO, `wlan0` from boot, Shanling's `wpa_supplicant` 2.9 (nl80211) on `/usr/data/wpa_supplicant.conf`; Bluetooth over H5, attached by Shanling's `rtk_hciattach` on `ttyS0`, with BlueZ 5.66 and bluealsa 4.0.0. `rfkill0` is the Wi-Fi's | Wi-Fi: Sonix starts and stops `wpa_supplicant` itself (`wifi_conf`, D212). Bluetooth: Sonix restarts the controller by PD20, attaches it with `rtk_hciattach` and runs Shanling's daemons (`bt_rtk_h5`, `bt_reset_pin`, D213) |
| LED | KTD2026 RGB on I2C 5 at 0x30; it answers no reads | not used |
| ADB | none in the stock system | `adbd` brought by the card run (D206) |
| USB | one gadget at a time (a second is refused); the standard `usb_f_uac2`, not HiBy's `uac_sa` | the card lent in ADB's place (D217); no DAC mode for a computer (D226) |
| Language files | none: the image has no `/usr/resource/sonix/language` | Sonix's, from the card beside Oasis (D227) |

## 2. How Oasis runs on it

The unit carries Sonix's third launcher image, `V2.1-OASIS-L3` (D216; the second, L2, was flashed October 28, 2026): the stock V2.1 system with `/usr/bin/oasis_launch.sh` started where stock starts `demo`. At each boot it waits for the card; with no card or no `oasis/` folder it boots stock. With the folder, it runs `oasis/run.sh` once if it is there, then Oasis, at every boot, from `oasis/oasis-core/run-oasis.sh` unless `oasis-core/boot-off` is there; when Oasis ends, Sonix while `oasis/sonix/enable` is there (it is `enable.off` on the unit), otherwise `demo`. Its own log is `oasis/launch.log`. Nothing of the launcher's is open on the card while a player runs.

On the card:

```
oasis/
├── run.sh                run once at a boot, renamed run.done as it starts (D202)
├── oasis-core/           Oasis, started at every boot (D216)
│   ├── oasis-ui          the M1 Plus build
│   ├── oasis-ui.previous the one before, kept by Software update (D315)
│   ├── fonts/
│   ├── language/         Sonix's words (its .ini files), as the image has none (D227)
│   ├── run-oasis.sh      the run itself, copied to /tmp
│   └── adbd              ADB for the run (D206)
├── oasis-run.log         Oasis's log and the run's, copied every five seconds
├── launch.log            the launcher's
└── sonix/                Sonix, run after Oasis ends
```

A run, from `card-m1plus/run-oasis.sh`: Oasis, its fonts and Sonix's language files are copied into `/tmp` and run from there, so that nothing of Oasis's holds the card; userdata is bound over `/usr/data` as the launcher does for Sonix, and Oasis's settings go to `/usr/data/oasis` as on the HiBys; ADB comes up on the USB port (`18d1:d002`, serial `m1plus`), watched while Oasis runs (D218); then `oasis-ui --standalone` with `SONIX_NO_SYSSERVER` and `SONIX_NO_MOUNT`.

Software update (D315): the run tells Oasis where its program lives (`OASIS_PROGRAM_HOME`, `OASIS_RUN_DIR`, `OASIS_RESTART_MARK`). A signed file for the M1 Plus's program is tried in `/tmp`, written to `oasis-core/oasis-ui` with the one before renamed to `oasis-ui.previous` (a card keeps no hard links) and marked on trial (`update-trial`), and the run starts the card's program again without a restart. A program on trial has its starts counted on the card (`boot-tries`), at each power-on and each time it ends with an error, and at the third the one before is put back, as `alone.sh` does on the HiBys; Oasis then says the update would not start. Go back swaps the two the same way. If power goes between two renames, the run puts the one before back first. A `run-oasis.sh` from before D315 does not say where the program lives, so Oasis refuses to install and says to copy the new one to the card. Tried on the PC (`tools/update-test.c`, `tools/m1plus-run-test.sh`), not yet on the unit.

Ways out: **Play held for five seconds** ends Oasis, and the boot goes on to Sonix or the stock player as above; Oasis's own Power off; the power key held until the player is off. Play held is not counted while Check card repairs the card, and counts again once the repair has ended (D478).

Back to stock: Play/Pause held as the player powers on gives the stock player for that boot, whatever the card holds; `oasis/oasis-core/boot-off` on the card skips Oasis at every boot, with the image unchanged; or Sonix's restore package, the stock kernel and root filesystem labelled `V2.1-RESTORE`, through System Update (Sonix's `M1PLUS.md`, "Back to stock").

## 3. Building and checking it

In WSL, against Sonix's `m1plus-oasis` (the AP80's `ap80-es9219` merged with Sonix's `m1plus`, and `album-orders` for Sleeves; at least `1d31042`, D214, and `ef4bd79` for Wi-Fi transfer, D227):

```
make -f Makefile.sonix TOOLCHAIN=codescape \
  SONIX=/root/oasis-build/sonix-m1plus/sonix-player TOOLS=/root/sonix-rs2ii/sonix-player \
  OUT=/root/oasis-build/m1plus-out
```

The toolchain is Codescape GNU Tools 2020.06-01 under `/root/toolchains/mips-mti-linux-gnu/2020.06-01`; the build ends with its glibc 2.28 check (`check-abi`). Before a build goes on the unit: the display lease's self-test, `tools/asan-check.sh` (its M1 Plus section draws the pages as the demo stands for the M1 Plus, `demo_as_m1plus`, and the DAC page of D208), the other players' captures the same byte for byte, and the RS2 II build, which shares the Sonix checkout.

## 4. Working on it from the PC

While a run is up, the PC's `adbw` knows the player as `ADB_PLAYER=M1PLUS`, and `tools/m1remote.sh` is the way in: `shot OUT.png` (the page shown), `wake` (the power key), `key CODE`, `wheel up|down N`, `tap X Y`, `drag`, `log N`. Windows' `adb.exe` sees only `/mnt/<drive>` paths.

- A new build without a reboot: push it to `/tmp/oasis-core/oasis-ui`, `touch /tmp/oasis-again`, end the running one (`kill -TERM`); the run starts it again. Play held still ends the whole run.
- Taps reach Oasis only with the screen on: `wake` first. Wait at least 1.5 s after a page change before a screenshot that aims a tap: Now Playing's rise once put one 20 px low. Home's scroll is back at the top after a restart.
- `tools/jzpwm.c` drives the backlight channel (level, release, request); the stock `cmd_gpio get_func PC00` says what its pin is doing.
- Sharing the card with a computer works from Oasis (Settings, USB transfer): the L3 launcher holds nothing open on it (D216), and the card is lent in ADB's place, so ADB is gone until the card comes back (D217).
- Wi-Fi transfer: from a computer on the same network, `http://sonix-transfer.local/`. Leaving its page on the player stops it.

## 5. Not done

- **Pairing and sound over Bluetooth** have not been tried: Bluetooth comes up, searches and goes off again (D213), and pairing is Sonix's own as on the HiBys, but it needs the user's headphones.
- **Wi-Fi transfer** works (D227) but cannot move or rename: Shanling's firmware has no program for it, so the page does not offer either. Its fonts are the browser's.
- **DAC mode for a computer** is not offered (D226): the kernel has neither the second gadget nor HiBy's function Sonix's needs.
- **Standby**: Oasis's suspend to RAM had not run on the M1 Plus when this was written, every run having been on the cable. Since: it slept and woke by the knob with the cable out on November 12, 2026 (TEST-HISTORY, D218 and D219's section). Standby on beta.2 and beta.3 froze it a few wakes in, when the converter board was powered down for each sleep (D316) and the panel blanked; from D350 the board stays powered through a sleep, muted (TEST-HISTORY, "The M1 Plus froze after a sleep").
- **Oasis in the image**: flashed on 2026-12-03 (D331, [The M1 Plus's image](M1PLUS-IMAGE.md)). That it could not fit was the packer's limit and not the partition's. The card's copy still comes first (D216).
- **Sonix on the card** is its build of October 28, before D210, and set aside (`enable.off`): started after Oasis in the same boot, it could not dim or darken the backlight until the next reboot.

## 6. What M1+ Music's reading of the stock system adds

Read December 1, 2026, from the documentation of [M1+ Music](https://github.com/hifi-dawson/m1plus-music) at `fe0dea0` (a fork of imfing's, the same as its upstream that day; MIT). It is a mod of Shanling's own player: a payload added to `demo` and `hciplayer` in the V2.1 image, with its own pages on stock's state. Oasis runs in `demo`'s place on Sonix's layer, so its code (`patch/`, the hooks, the AWTK pages) has nothing to attach to here; what serves Oasis is what its `docs/firmware.md` and `docs/modules/` say of the stock system. **All of it is from those pages only: nothing below was built or tried on the unit, and no decision has been taken on any of it.**

What it says against section 5 and the roadmap:

| Ours | What its pages say | What that changes |
|---|---|---|
| DAC mode for a computer, not offered (D226) | `uac2.md`: the stock kernel's `f_uac2` writes what the computer sends straight to `pcmC0D0p` from a kernel worker; an adaptive sink with no feedback endpoint. After one underrun stock drops whole 125 ms blocks until the computer restarts the stream; its fix is a pinned edit of `soc_aic.ko` that raises the start threshold only after an underrun, from a kernel thread | D226 expected Oasis to pass the sound to the ES9069Q itself: by this the kernel does. What is left is the UAC2 function in the one gadget, in ADB's place as the card is lent (D217), the board readied, presumably as for playback, and the underrun fault, whose fix is a changed module in the image |
| Oasis in the image, "cannot be" (D216) | `firmware.md`: the root filesystem's partition (mtd2) is 75 MiB and stock's image 55,738,368 bytes (M1+ Music's own release fills 50.75 MiB). The limit of stock's size is its packing tool's own rule, as the 8 KB is ours. Under that limit it frees 2,596,864 bytes: `mksquashfs -tailends`, `.pdr` zeroed in `demo`, ten files nothing refers to removed (`strace`, `sqlite3`, `hcidump`, old glib and dbus copies) | The partition has about 19 MiB more than stock's image, near Oasis and its fonts' 18.5 MB before compression. Neither project has flashed a root filesystem larger than stock's, and no key at power-on is known to reach recovery (its pages say so too), so this is a question for the unit, at the user's word, not a plan |
| A computer's cable not seen (D316) | `charging.md`: the stock kernel registers a `battery` supply only, which agrees with `usb` and `ac` saying `online=0`. Stock reads external power from PD17: `open("/dev/gpio")`, `ioctl(fd, 0x2000477a, "PD17")`, 0 for external | A second sign of a cable beside the controller's `configured` |
| Wi-Fi transfer cannot move or rename | `wifi-transfer.md`: Shanling's five CGIs are removed and one of its own, `api.cgi` (`patch/webapi.c`), serves list, upload in chunks, rename, move, delete and a tar download, under stock's `thttpd` on 8888 | Source that could be adapted, with its notice in [Third party](THIRD-PARTY.md) |
| Wi-Fi by Shanling's `wpa_supplicant` 2.9 (D212) | `wifi.md`: that build has no SAE and no OWE, so a WPA3-only or Enhanced Open network cannot be joined; it ships hostap 2.12 beside it | The cause, should a WPA3-only network refuse |
| AirPlay and DLNA, "Shanling's image has neither program" (ROADMAP) | `pulldown.md`: stock has `airplay_switch` and `dlna_switch`, which only store a setting; its network-status timer starts and stops what serves them | The two disagree. What the timer starts was not found in its pages; read the image again before the roadmap's line is relied on |

What it adds that Oasis has no row for:

- **A charge limit.** `/sys/class/power_supply/battery/charger`: `0` sets the AXP2101 driver's disable flag and no charging current, anything else gives the current back. The flag is kept across a suspend, not a reboot. Stock's own DAC mode writes it too. The gauge is `battery/capacity`.
- **A tap to wake.** The Goodix driver's gestures are under `/sys/class/tpconfig/` (`ges_control`, `ges_switchflag`, `ges_state`); whether one tap or two is the touch chip's. Or the panel kept powered while dark and the taps counted, as its Double Tap does.
- **The clock.** The kernel has no `hctosys`: stock's player runs `hwclock -s` itself at each start, after `TZ` is set, and stock keeps the RTC in local time (M1+ Music changes both to UTC). `time_t` is 32 bits.
- **The status light.** Stock's modes for the KTD2026 (off, green, blue; red while charging and not full) and that a channel has 18 levels.
- **Bluetooth**, for the pairing and sound not yet tried: stock's codec choice applies only to a link made after it, its A2DP volume steps 10 of 127, and bluealsa needs one capability bit changed for AAC at 48 kHz (`mod_bluealsa.py`).
- **The image.** `update.bin` is unsigned, checked by MD5 only; the same version as the one installed is refused; mtd0 the loader, 1 the kernel, 2 the root filesystem, 3 and 4 the recovery kernel and its root filesystem, 5 `userid`, 6 the OTA flag, 7 userdata. Stock's `checkappprocess.sh`, started by `demo`, polls every 2 s and reboots the player when `demo` is gone. The console is `ttyS3` at 115200; its pads have not been found.

**Not to install on the unit as it stands:** M1+ Music's `update.bin` writes the kernel and the root filesystem, so it would replace the L3 launcher image (D216) and Oasis would no longer start at power-on.

## 7. The coaxial digital output (D494)

Read on December 28, 2026 from Shanling's own code, for the switch in Volume and replay gain. It was tried on the player the same day, with no receiver (below).

**Read:** the converter's driver `codec_es9069q.ko` of V2.1 (sha256 `27eadad9…`); the player `demo` of V2.1 (`29e23119…`) and of V2.3 (`e6d2f957…`); `hciplayer` of V2.1.

- **It is a plain switch,** "Digital Output" in the playback settings: no question, no look at the plug, no condition. It is off at first, written to Shanling's settings (`[PLAYSET] DIGITALMODE`) and kept: at a start the player tells the driver before the board has power. V2.3 does the same. A picture in the status bar says it is on.
- **The command** is ioctl `0x06` (`0xC0044D06`) on `/dev/shanling_dac`, with 1 or 0, from a function named `mclSetLineOut`; line out itself is another command, and neither looks at the other. The driver mutes, lowers or raises PC08, powers the board down and up, and with 1 turns the FPGA to the digital output and takes the ES9069Q's supply away. What the converter is told meanwhile is kept by the driver and written back at 0.
- **While it is on,** neither socket has analogue sound, whichever has a plug. The volume is the converter's alone, so the digital output has a fixed, full level.
- **Bluetooth and USB-C** power the board down as they always do. The driver keeps the switch, so the digital output comes back with the board.
- **Rates and DSD:** `hciplayer` knows nothing of the switch. It limits no rate, and DSD goes by the DSD setting, DoP or PCM. The FPGA has codes for 32 to 768 kHz.

**Not to be known from the code:** what a receiver gets above 192 kHz or with DoP; how V2.3's driver differs, as its module was not among the unpacked files; what `/dev/shanling_spdif` was for (`demo` opens it once, and no driver for it was found in the image); and whether the FPGA still answers on I2C while the converter has no power, which the check for a silent board (D361) rests on while the digital output is on. The player has since answered that: it does.

**Seen on the player** (V2.1's driver, both sockets empty, no receiver): with 1 the driver says `es9069q_set_digitalout digitalout[1]`, PC08 reads 1, the ES9069Q no longer answers at 0x48 and the FPGA still does at 0x0f; with 0, PC08 reads 0, both answer, and the driver writes the filter and the gain back and unmutes. A stream that was playing goes on through both. The driver's own waits come to about 0.36 s to switch on and 0.55 s to switch off. It ran at 44.1 kHz in 16 bits and at 96 and 192 kHz in 24, over a track change, a pause that powers the board down and a restart, with no write recovered and no needless power-up by the silent board's check.

**Still for the player, with a coaxial receiver but for the sleep and the plugs:** sound at 44.1, 48, 96 and 192 kHz and above; DSD as DoP and as PCM; the switch on and off with a plug in each socket, and the analogue sound back after it; a restart with it left on; Bluetooth and a USB-C DAC while it is on; a sleep and a wake; and how long the switch holds the screen up, some 0.3 to 0.5 s by the driver's own waits.
