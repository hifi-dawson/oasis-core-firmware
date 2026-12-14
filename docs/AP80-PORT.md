# Oasis Core on the Hidizs AP80 Pro Max

**Since: the unit arrived and was read on November 10, 2026 (section 2a), flashed with the image of D186 the same day, and runs Oasis at every power-on; the port reached `main` on November 14, 2026 (D235). On November 15 its last open item, the charging screen at a start by the cable, was done without a flash (D250), with Sonix's words beside Oasis (D251), a pass over its pages (D253) and its speed (D254). On November 26 it had a large library for the first time, the RS2 II's 11,120 tracks: a UI pass and a performance test (D301, [Test history](TEST-HISTORY.md)). Where it stands is in [Players](PLAYERS.md). What follows is the plan as it was written and amended.**

Written November 9, 2026, on `feature/ap80-port` (from `feature/r3p2-port` at `647850c`, which carries the R3 Pro II's screen height work this builds on). A plan, for the user to agree or change. **No AP80 Pro Max has been connected.** Nothing here has been installed, run or flashed on any player, and nothing is to be without the user's word at that moment.

Decision D175 records what was built on the PC. Section 1 is what the stock image says; section 2 what is guessed until there is a unit; sections 3 to 7 the plan.

## 1. What the stock image says

Read from Hidizs' stock firmware 1.2, `<path> AP80 PRO MAX\ap80max.upt` (44,605,440 bytes, md5 `c863aa72…`, sha256 `5636f36e…`, built March 12, 2026), unpacked in WSL under `/root/ap80-stock` (no repo touched). It is HiBy OS under licence: `hiby_player` (sha256 `be3a36eb71c1a33b6b2b96627f3f99c5f0dbd55adbea2f0c3254849076046608`, "HiBy Engine 5e4c22e Build Aug 15 2025"), HiBy's `config.json` naming it `"company":"Hidizs"`, `"device":"AP80 PRO MAX"`, `"version":"1.2"`, `"firmware_name":"ap80max"`.

| What | Read from the image | Where |
|---|---|---|
| SoC | Ingenic X1600 (`x1600_hidizs_ap80max_card.ko`, `x1600-i2s`); X1600E per Hidizs and hifioasis.com | modules |
| Memory | 64 MB (hifioasis.com; the R3 Pro II's, which runs Oasis) | not in the image |
| Screen | **360x640** in HiBy's `config.json` (`"hor":360,"ver":640`), the touch driver's range, the boot logo (`logo.jpeg` 360x640) and HiBy's layouts (360 wide). 2.95" per hifioasis.com, so about 249 pixels to the inch, coarser than the RS2 II's 263 | `usr/resource/config.json`, `etc/logo.jpeg`, `module_driver/cst8xx_touch.sh` |
| Panel and its mode | `lcd_st7701.ko` (Sitronix ST7701S, set up over 3-wire SPI on PA30/PA00/PA01, reset PA31, supplies `bldo1`/`bldo2`). **Its video mode is 480x640** at 62 Hz (`.data`: xres 0x1E0, yres 0x280), its init sets 640 lines (`C0h 4F 00`) and a 16-bit interface (`3Ah 55`), `36h 08` (BGR order). Its data is laid out as the R3 Pro II's ST7701 driver's, which says 480x720 for the R3 Pro II's 480x720 framebuffer. So the AP80's framebuffer is most likely **480 wide with 360 of each line on the glass** | `module_driver/lcd_st7701.ko` |
| Framebuffer | `soc_fb.ko lcd_is_inited=0 frame_num=2 pan_display_sync=1`: two pages, as on the RS2 II, R1 and R3 Pro II | `module_driver/soc_fb.sh` |
| Backlight | `pwm_backlight.ko`, `backlight_pwm0`, 101 levels, PC00 at 30 kHz: the R1's and R3 Pro II's module, byte for byte | `module_driver/pwm_backlight.sh` |
| Touch | Hynitron `cst8xx_touch.ko`, input name **`hyn_ts`** (the R1's name; a different build of the module), I2C bus 1 at 0x15, range **0..360 by 0..640**, no flip or swap, **two fingers**, reset PA17, IRQ PA16, supply `aldo2` | `module_driver/cst8xx_touch.sh` |
| Keys, GPIO | `keyboard_gpio_add.ko` (the R1's module, so the input is `md-gpio-keys`): **power 116 on PC31** (active low, wakes), **next 163 on PC28** (active high, wakes) | `module_driver/keyboard_gpio_add.sh` |
| Keys, ADC | `keyboard_adc.ko` ("jz adc keyboard"), ADC channel 0, 3300 mV at rest: **play 164 at 0 mV**, **previous 165 at 1650 mV** | `module_driver/keyboard_adc.sh` |
| Volume | `keyboard_ring.ko`, input **`sa-ring-keys`** as on the RS2 II, debounce 200, **cw 105, ccw 106** (the RS2 II's codes and debounce, on other pins: PC25 and PA18 against PB04 and PB05) | `module_driver/keyboard_ring.sh` |
| Headphone remote | `sa_earpods_adc.ko` (the RS2 II's module, byte for byte), ADC channel 2 | `module_driver/sa_earpods_adc.sh` |
| Outputs | `sa_sound_switch.ko` (the RS2 II's module): headset detected on ADC channel 1 (2500..3300), **balanced on ADC channel 3** (200..3300); no line out. So 3.5 mm and 4.4 mm, as Hidizs says | `module_driver/sa_sound_switch.sh` |
| Converter | `codec_es9219_v2.ko`, "Soc ES9219 driver" by ringsd, on a GPIO I2C bus 3 (PB30/PB31, 200 kHz) at **0x48** (`es9219.3-0048`); power PB02, reset PB21; no separate balanced power or reset. It has `es9219_set_power_dac1/dac2`, `write_lr_flag` and per-channel THD controls, so the two ES9219C Hidizs lists (one a channel) answer as one codec | `module_driver/codec_es9219_v2.*` |
| ALSA controls | Decoded from the modules' control tables and handlers. Codec: **`Left/Right Playback Volume`** 0..255, written to register 15 as it is: an attenuation in 0.5 dB steps, 0 loudest, as the CS43198's. **`Digital Filter`** 0..6 by its range, but the handler writes shape 6 for 6 and shape 0 for anything else (register 7, bits 7:5): two filters. **`DOP_EN`** 0/1. `Mute Output`, `Soft Mute`, `MQA Enable`, `MQA Lock` 0/1; `ES9219 THD C2/C3` per channel 0..65535; a `reg_val`/`write_reg_val` node. Card `hidizs-ap80max-card`: **`Output Port Switch`** 0..5: 1 and 2 the 3.5 mm socket (`ch_sel` PC27 high; the driver moves between them without a step), 3 the 4.4 mm socket (`ch_sel` low), 0, 4 and 5 muted (PA02). A real change mutes, powers the codec, runs its register setup again (which writes back the volume and filter it saved) and unmutes. No `DRE_EN`, `NOS_EN`, gain or `Balance Lineout En` control. HiBy's player opens `hw:0,0`, names three filters ("fast rolloff (default)", "slow rolloff", "minimum phase"), and its `ot_devices.json` has the R3 Pro II's HDB, MDB and LDB volume tables and DSD gain table, value for value | module tables, `hiby_player`, `ot_devices.json` |
| Volume defaults | HiBy's `config.json`: default 20 (3.5 mm) and 15 (4.4 mm), a warning at 34 and 28, a lock at 50 and 40 | `usr/resource/config.json` |
| Power | AXP2101 (`axp2101.ko`, I2C 0, IRQ PB23, charge to 4.35 V at 100 mA cut-off, DCDC4 1.2 V), no MP2731: charged by the AXP2101 alone, as the RS2 II and R1 | `module_driver/axp2101.sh` |
| Fuel gauge | CW2015 (`cw2015.ko`, I2C 0, its own battery profile) | `module_driver/cw2015.sh` |
| LED | SGMicro SGM31324 (`leds_sgm31324_add.ko`, I2C 0, enable PC01, white LED PC02, its patterns set by the script), as the RS2 II and R3 Pro II (`sgm31324-leds`) | `module_driver/leds_sgm31324_add.sh` |
| USB-C | TCS1421 (`tcs1421_add.ko`, the R1's module) | `module_driver/tcs1421.sh` |
| Wi-Fi and Bluetooth | Broadcom/Cypress **CYW43438** (`cywdhd.ko`, SDIO on msc0, `aldo3`, WL_REG_ON PB03, BT_REG_ON PB04; firmware `fw_bcm43438a1.bin`, `cyw43438-7.46.58.35.bin`, `BCM4343A1_*.hcd`). Stock Bluetooth is Broadcom's `bsa_server` (`bt_enable_bsa.sh`, the R3 Pro II's stock script byte for byte) on `/dev/ttyS0`; BlueZ (`bluetoothctl`, `btattach`, `hciattach`) and `bluealsa` are in the image too. Wi-Fi by `wpa_supplicant` and `udhcpc` (`wifi_up.sh`, the R3 Pro II's) | `module_driver/cywdhd.sh`, `usr/bin`, `lib/firmware` |
| Card | One slot, `msc1` (`mmc1`), removable, detect PB22 low, supply `aldo1`. `msc0` is the Wi-Fi's SDIO, not a card | `module_driver/soc_msc.sh` |
| Kernel | `xImage`: u-boot legacy uImage "Linux-4.4.94+", MIPS, 3,731,520 bytes; modules' vermagic `4.4.94+ preempt mod_unload MIPS32_R2 32BIT` | `ota_v0/xImage.*` |
| Userland | Buildroot 2020.02.1, glibc 2.22 (`libc-2.22.so`), the same as the RS2 II, R1 and R3 Pro II | `etc/os-release`, `lib` |
| `.upt` | HiBy's ISO 9660 `ota_v0`: `ota_update.in` (kernel `xImage` 3,731,520 B, root filesystem `rootfs.squashfs` 40,456,192 B, lzo, 128 KB blocks), 512 KB chunks, the first named by the whole image's md5 and each later one by the md5 of the chunk before, `ota_md5_<image>.<md5>` listing them, `ota_v0.ok`. **No signature.** The `ota_bin` scripts are the RS2 II's and R3 Pro II's, byte for byte | `/root/ap80-stock/iso` |
| Boot scripts | `S11module_driver_default` (the modules above), `S11jpeg_display_shell` (the logo chosen by `theme:N` at 0x20000 on `mtd5`, brightness 60), `S21mount_ubifs` (`userdata` on `/usr/data`), `S39_recovery.recovery` (a factory reset when `/data/recovery_all` exists), `S43wifi_bcm_init_config`, `S50sys_server`, `S80_bt_init`, `S92_03_start_music_player` (`hiby_player.sh`: **when `hiby_player` exits, the script reboots**), `T90adb` | `etc/init.d` |
| ADB | `adbd` from `T90adb` unless `/usr/data/disableadb` exists (whether HiBy's USB mode setting writes it is not known); VID 18d1, PID d002. The serial is `ingenic_` plus the last four hex digits of the Wi-Fi MAC when `wlan0` is up, otherwise the first four of the chip id. So not the bare `ingenic_` of the R1 and RS2 II | `etc/init.d/adb`, `etc/profile.d/env_setup.sh` |
| Recovery and flashing | `bootmode.sh` (the RS2 II's): `Recovery` writes `ota:kernel2` to `mtd5` and the next start runs the second kernel, which writes the update. HiBy's player looks for **`/mnt/sd_0/ap80max.upt`** (`%s/sd_0/%s.upt` with `firmware_name`) for System settings, Firmware update | `usr/bin/bootmode.sh`, `etc/ota_bin`, `hiby_player` strings |
| HiBy's own settings | `set_functions.json` offers LED, line control, lock key, volume key lock, standby, screensaver; no rotation, no car mode | `usr/resource/set_functions.json` |

Sonix's `ROADMAP.md` lists the AP80 Pro Max as a fourth model row with its panel, audio and radio open; this answers all three from the image. Two things it had are not what the image shows: the update file is `ap80max.upt`, not `update.upt`, and the kernel is HiBy's 4.4.94, not an older one.

## 2. Guesses until there is a unit

| What | Best guess | How it is settled |
|---|---|---|
| Framebuffer | 480x640 visible, 480x1280 virtual, 16 bits, stride 960: the panel driver's mode, the R3 Pro II's driver's pattern | `/sys/class/graphics/fb0/{virtual_size,bits_per_pixel,stride}` |
| Which 360 of the 480 the glass shows | From column 0 (`fb_x` 0 in `src/device.c`) | A capture of the framebuffer while HiBy shows its pages: where HiBy draws is where the glass is. Then, at the user's word, the bounded trial with a numbered test page |
| Touch range and positions | 0..360 by 0..640, in screen pixels (taken as it says: `touch_max` 0 in the row) | `getevent -p`, then corner taps by the user |
| Which skip key is which | As their codes say: the GPIO key next, the ADC key previous (`skip_keys_swapped` false) | The user presses each |
| The power button | `PC31` alone; Sonix's roadmap thought the knob might press for power | The user |
| Partition sizes | The R1's and RS2 II's: a 47,185,920-byte root filesystem partition, which would leave about 6.7 MB beside the stock 40.5 MB | `/proc/mtd` |
| The bootloader's keys | The R1's: recovery for 1600..1800 mV on the ADC key line, which is **Previous (1650 mV)**; **PC28 (Next)** the USB-boot pin it is on the RS2 II and R1 | Only by reading the loader (not in the `.upt`), or never: no button is to be held at power-on |
| `hiby_player` paused with its output closed | It closes its PCM when paused, as the RS2 II's stock player did for the first trials | `ls -l /proc/<pid>/fd` while paused |
| Wi-Fi and Bluetooth under the stock kernel | **Settled (D182):** both work as Sonix's code has them, on HiBy's own `sys_server`, scripts and BlueZ stack (HiBy's boot already runs BlueZ, not `bsa_server`); the guess was `cywdhd` with `wpa_supplicant` as stock does; Bluetooth through BlueZ (`btattach`/`hciattach` on `ttyS0`) rather than `bsa_server`, for Sonix's `bluetooth.c` | On the unit, Oasis alone |
| The filters | The driver has two (6, and the rest as 0) where HiBy names three. Which name each value is, and what HiBy writes for the third | `amixer cget name='Digital Filter'` while each is chosen in HiBy's settings. **Read from HiBy's own code instead (D180):** its filter setter (`hiby_player` 0x480b40) writes 0 for "fast rolloff (default)" and 6 for both "slow rolloff" and "minimum phase" |
| Backlight top level | Needs the R1's cap one below the top (D165), being the same driver (`backlight_pulsed` on) | On the unit |
| Memory free while playing | Like the R3 Pro II (64 MB) | `free` while playing |

## 2a. Read on the unit, November 10, 2026 (D177)

The user's AP80 Pro Max, over ADB after HiBy's USB device mode was set to Dock (its serial `ingenic_2233`: `ingenic_` and four hex digits, as the image said). Read only: three small probe programs were run from `/tmp` and deleted, and nothing was written to flash or to the card.

| What | Read |
|---|---|
| Firmware | HiBy OS 1.2 (`config.json`), kernel `4.4.94+ #30 PREEMPT Thu Mar 12 18:38:28 CST 2026`. The kernel and root filesystem as flashed are Hidizs' `ap80max.upt` 1.2 byte for byte, so that file is an exact way back |
| Command line | `console=ttyS2,3000000n8 quiet mem=64M@0x0 init=/linuxrc flashtype=nand root=/dev/mtdblock_bbt_ro2 rootfstype=squashfs ro` |
| Partitions | `uboot` 512 KB, `kernel` 5 MB, `rootfs` 47,185,920 B (the R1's and RS2 II's), `kernel2` 5 MB, `rootfs2` 24 MB (the recovery system), `ota` 512 KB (`ota:kernel`), `userdata` 45 MB on UBI at `/usr/data`. All seven backed up, each 2 MB piece's md5 checked against the player's: `<path> AP80 PRO MAX\backup-2026-11-10` |
| Memory | 56,936 kB to Linux; about 15 MB available with HiBy running |
| Framebuffer | `jzfb`, 480x640 at 62 Hz, 480x1280 virtual, 16 bits RGB565, stride 960, `smem_len` 1,228,800 (two pages; HiBy flips between them). Exactly what the display lease accepts for 360x640 in a 480 line |
| Where the glass is | HiBy draws its screen at **columns 60..419**, 60 black columns either side: `fb_x` 60 |
| Touch | `hyn_ts` on event1, says 0..720 by 0..1280 and two fingers, but reports **screen pixels**, as the R1's: the user's corner taps landed from 39,20 to 342,614 in three tries. Calibrated to 359 by 639 |
| Keys | `md-gpio-keys` event0 (116, 163), `jz adc keyboard` event2 (164, 165), `sa-ring-keys` event3 (105, 106), `earpods_adc` event4 (114, 115, 163, 164, 165, 168, 208). The user pressed Previous, Play, Next three times: **163 (KEY_NEXTSONG), 164, 165 (KEY_PREVIOUSSONG)**. So the button marked Previous is the GPIO key on PC28 and reports next, the one marked Next is the ADC key at 1650 mV and reports previous: swapped, as on the RS2 II and R3 Pro II. The wheel: up 106, down 105, the RS2 II's way; once one click sent two events, to watch in a session |
| Sound | The controls exactly as decoded (section 1). `/proc/asound/cards` is not there. Nothing plugged in: `headset` and `balance` switches 0, route 0 |
| Card | `/dev/mmcblk0p1` on host `mmc1` (as Oasis already expects), exFAT, mounted at **`/usr/data/mnt/sd_0`**; `/mnt/sd_0` is an empty folder. A session will need `/mnt/sd_0` bound onto it (in RAM, nothing written). The card in it is the R1's, with its `r1*.upt` way-back images; left alone |
| `hiby_player` | pid 978 under `hiby_player.sh`; holds `/dev/fb0` and the five input devices, and no audio device while idle on its USB screen |
| Backlight, LED | `backlight_pwm0` at 45 of 101; `sgm31324-leds` |
| Boot loader | U-Boot SPL `2013.07-g2a44fbe (Nov 15 2025)`. Against the R1's (`g3fccbcd`, Jan 16 2025) only 17 of 524,288 bytes differ: the version stamp and the header's checksum. **The same code**: recovery for 1600..1800 mV on the ADC key line at power-on, which on the AP80 is the button marked **Next** (1650 mV). The button marked **Previous** is on PC28, the pin that started the RS2 II's USB boot mode. Neither is to be held at power-on |
| Recovery system | `rootfs2`, its own (Nov 15 2025), starts `recoveryd`, which mounts `update.upt` or the model's `.upt` from `/mnt/sd_0` and runs `local_ota_update.sh` |

## 3. What Sonix's system layer needs

Oasis links Sonix's system layer (`libsonix-system.a` from the pinned clone) and leans on its model table for anything Oasis's own row does not say. Items 1 and 2 are written, on a new Sonix branch as `r1-dre-dsd` was: `ap80-es9219`, from the pinned `35488bf`, in its own clone at `/root/oasis-build/sonix-ap80` (the shared `/root/oasis-build/sonix` that other builds use is untouched), committed there as `765b578`, not pushed to `sonix-rs2ii` or GitHub. Oasis on this branch calls nothing new from it yet, so it builds against either; a build for the AP80 itself should use `ap80-es9219`, for the model row. Items 3 to 5 are for the unit.

1. **A model row**, done on Sonix's `ap80-es9219` branch (D176): `"Hidizs AP80 Pro Max"`, panel 360x640, `update_stem` `"ap80max"`, `pmic_charger`, `volume_wheel`, radios, one card slot, no Fn key, the skip keys as their codes say, `tap_wake` off until tried, an empty serial prefix until the box is read. With no SonixOS on the player there is no `system-info.json`: a new `stock_name` in the row (`"AP80 PRO MAX"`) lets `sysinfo_load` take the name from HiBy's own `config.json`, only where the file names nothing.
2. **The ES9219C sound path**, done on the same branch: `alsa_board_is_es9219()` from the row's `es9219`. Every rule the R3 Pro II's board has holds, with three differences, all read from the drivers: no DRE, no NOS, no balanced line-out flag (line out is the fixed level on the socket's own route). The volume needs nothing new: the same attenuation law and the same tables (`ot_devices.json`). `set_dac_filter()` takes the control's own value, 0..6, on this board; Oasis offers 0 as Fast roll-off and 6 as Slow roll-off (D180). Not done: anything the unit shows about mute clicks or the route change. By its code the driver keeps the converter muted for the first 100 ms of each stream that starts; not heard on the unit, and the fix kept in case it is elsewhere (D380).
3. **Standby**: `power.c`'s path is the R1's (AXP2101, radios parked and back, `bluetooth_notify_resume`), and the R3 Pro II's codec mute around a suspend has an ES9219 equivalent in `Mute Output`. To be tried, not assumed: the RS2 II's stock kernel has no radios, so standby with radios on a stock kernel has not been done before. **Tried November 10 (D183):** it sleeps and wakes on the stock kernel, once Oasis's radio switches are made true at start and Wi-Fi is judged by `wlan0` being up; Sonix's own path otherwise unchanged (no `Mute Output`: the volume at 255 and the park on the other socket, as on the R3 Pro II).
4. **The radios**: Sonix's `wifi.c` and `bluetooth/*` work on the R1 and R3 Pro II with Sonix's own kernel (`brcmfmac`). Here the plan is the stock kernel with `cywdhd`, so its scripts may differ: Wi-Fi through `wpa_supplicant` and `udhcpc` should hold; Bluetooth needs BlueZ to reach the chip, by `btattach` with the `.hcd` patch or `brcm_patchram_plus`, which are in the image. If the stock kernel cannot, Sonix's R1 kernel is the fallback, which then also brings its open drivers and needs its own DCDC4 check (`oasis-core-device-ports` memory: the R1's AXP2101 setting by chip).
5. **LED**: `led.c` already drives `sgm31324-leds`.

## 4. What Oasis needs

**Done on this branch (D175), PC only:**

- **The device row** in `src/device.c`: `"Hidizs AP80 Pro Max"` / `"AP80 Pro Max"`, `hyn_ts` taken as it says, previous key, no volume buttons (the ring), Larger controls and the radio tiles at first, the backlight kept off its top, skip keys as their codes say, 360x640, settings in the card's `settings-ap80max` (D172), framebuffer line 480 with the glass from column 0. New row fields: `width`, `fb_width`, `fb_x`, `stock_name`. A player with no SonixOS is chosen by HiBy's own `config.json` (`"device":"AP80 PRO MAX"`), only where Sonix names nothing.
- **The width** (`SCREEN_W`, and `WD` = 480 less it): every page had been laid out on 480. A script (`tools/widen.pl`) rewrote the x and width arguments of the layout calls (369 of them) so that a place measured from the right or a width reaching the right edge gives up `WD`; about 90 more were set by hand: things measured from the middle give up `WD / 2`, rows of two or three share what is left (tiles, the clock's wheels, the theme cards, the pull-down's tiles, the pinned covers), and the slides end at the screen's width. On the RS2 II, R1 and R3 Pro II `WD` is 0, so nothing there can move: with the clock pinned, every one of the 250 captures `feature/r3p2-port` makes is the same byte for byte.
- **Now Playing at 360**: its five buttons a step smaller (play 72, skips 56, modes 44 with Larger controls; 60, 48 and 36 without), the skips halfway between the play button and the modes; the art takes the R3 Pro II's rule, smaller by the 160 px the screen is shorter, with the 24 px the smaller buttons save given back: 164 with Larger controls, 204 without. Immersive's art is 312. The book player's pills and skips the same way.
- **The cover wall at 360**: the menu and the column of covers each give up half, 214 and 146; no "CORE" beside "oasis" there, as Search sits close. Home's player card has Up next as its icon.
- **The screensaver** follows the screen's height and width (it was placed for 800 tall, which put its "Swipe up" below the R3 Pro II's screen).
- **The display lease** takes a framebuffer line wider than the screen and copies each line from the glass's first column (`rs2ii_display_lease_set_geometry`); its self-test has a case for it. The boot logo maker gets the screen's width.
- **The offscreen test**: an AP80 section (`OASIS_AP80_PAGES_OK`) with 20 captures of the main pages and 12 more reported, and a report of anything drawn past the right edge (`OASIS_NARROW`): none on the main pages, the wall's drifting album and its 1 px outline apart.

**Still to do:**

1. ~~Set `fb_x`, the touch range and the skip keys from the unit.~~ Done November 10 (D177, section 2a): `fb_x` 60, touch 720x1280 reported as 359x639 screen pixels, skip keys swapped, in Oasis's row and Sonix's.
2. `session.py`: a third case beside "SonixOS behind it" and "the player at rest", **stock HiBy OS behind it**: pause `hiby_player` (the lease already accepts it, as in the RS2 II's first trials on its stock HiBy 1.2) and never kill it, since `hiby_player.sh` reboots when it exits. A `PLAYERS` entry `AP80 PRO MAX` checked against the stock player's sha256 above, not Sonix's. The R1-style evidence and redaction.
3. `/root/oasis-build/adbw`: the serial `ingenic_XXXX`, and the player told by `config.json` where there is no `system-info.json`. `tools/touch.py`: `hyn_ts` is both the R1's (480x800) and the AP80's (360x640), so choose by player, not by panel name. `tools/shot.py`: crop the 480-wide framebuffer at `fb_x`.
4. Darwin's settings put back at a guest session's end (`!board || board->darwin` in `session.c`): settled by the model row, as the AP80 now has one with `darwin` false.
5. ~~A **Converter page** for the ES9219C.~~ Done (D180), and called **DAC** (D181): Fast roll-off (0) and Slow roll-off (6), HiBy's minimum phase being the same setting; the gain and DSD compensation as the R1's; no NOS or DRE; both sockets on the volume limit's page. DoP or PCM for DSD stays in Music settings (D170). Tried on the unit November 10: the choices reach the codec, and are kept at once. `amixer` cannot show the filter: the control has no read handler of its own, so it reads 0 even after 6 is written, and the driver's `reg_val` node reads registers without printing them.
6. ~~The rest of the pages at 360: all 32 captured pass the edge report; some words are cut where they fit at 480 (the Home style choice "Cover w…", Audiobooks' tabs, a few long setting names). The keyboard's keys are 29 px wide.~~ Done November 10 (D184): every page that applies and every sheet, 137 captures with `OASIS_AP80_PASS=1`, nothing past the right edge, and every word of Oasis's own in full in both sizes of type; only names from the library are cut, as at 480.
7. Every new string goes in all 12 language files: the converter's three (D180) are in.

**Pages that apply on the AP80**: all of Oasis's pages, with Wi-Fi, Bluetooth and their services as on the R1; the 4.4 mm row in volume limits (it has the socket); no Darwin, no Fn slider, no second card slot. The wheel words ("the wheel") are right here.

**The button map**, until the unit says otherwise: power 116 (`md-gpio-keys`), next 163 (`md-gpio-keys`), play 164 and previous 165 (`jz adc keyboard`), volume 105 and 106 (`sa-ring-keys`, the RS2 II's wheel path, one step a detent), the headphone remote on `earpods_adc`. All remappable as on the R1.

## 5. How it is installed and tested on the player

Nothing is flashed until stage F, and nothing at all without the user's word at that moment. Until then every run is from `/tmp` or the card, and a restart returns the player to HiBy OS as Hidizs shipped it.

- **A. Read only** (ADB, nothing written): section 2's list, `cat /proc/bus/input/devices`, `amixer contents`, `cat /proc/asound/cards`, `lsmod`, `dmesg | head -300`, `cat /proc/cmdline`, `uname -a`, `cat /proc/mtd`, `free`, `df`, and a framebuffer capture while HiBy shows Home.
- **B. The bounded trial** (`device.py`'s 38-second offscreen and on-screen trial, the demo library, no sound): `hiby_player` paused by the lease and resumed by its guardian. First the offscreen half (`--offscreen-test`, nothing on screen), then the on-screen one, the user told first. Settles where the glass is and touch.
- **C. A guest session** with the card's library through Sonix's backend, over the paused `hiby_player`, no sound: library, screen, touch, keys.
- **D. Sound**, once the Sonix branch has the ES9219 board: a guest session at low volume, the volume brought down from the PC first (`tools/keys.py sa-ring-keys`), both sockets.
- **E. Oasis alone** for the radios and standby, `hiby_player` stopped by stopping its script first, so it does not reboot; a restart brings HiBy back.
- **F. An image** with Oasis at power-on, as the R1's (D166): the stock `ap80max.upt` with Oasis and Sonix's layer added, HiBy OS kept as the way back. Only at the user's word, and only after section 6's ways back are read and tried. **Built November 10 (D186):** not with Oasis in it, for want of room, but HiBy OS 1.2 with a boot choice; Oasis goes in the player's own storage (`session.py install`, `boot on`). Play held at power-on is HiBy OS. **Since December 5 (D340), the image with no HiBy OS**: Oasis in it, HiBy's player gone, flashed at the user's word by `bootmode.sh Recovery` from ADB. **Flashed November 10 at the user's word**, Oasis installed and on at power-on (`9141e2cb`); updates by `session.py check` and `boot on` with Oasis held, no Dock (D187). The way back: `ap80max-stock-1.2.upt` on the card, renamed `ap80max.upt` and `bootmode.sh Recovery`, or HiBy's Firmware update; for one start, Play held or Restart in HiBy OS.

## 6. How to recover it

- Stages A to E change nothing in flash: a restart (power held, or `adb reboot`) brings HiBy OS back. After Oasis, HiBy comes back only by a restart: started again in place it has no picture (D185). `/usr/data` is touched only by `session.py`'s own folder.
- **ADB** from `T90adb`, unless `/usr/data/disableadb` is there.
- **`bootmode.sh Recovery`** from ADB: the second kernel reinstalls from the card, so the card must hold a good `ap80max.upt`: the stock one, kept on the card from the start.
- **HiBy's Firmware update** from System settings with `ap80max.upt` on the card: Hidizs' own way.
- **A button at power-on**: the loader is the R1's (section 2a): the button marked **Next** (1650 mV) is the recovery key and would reflash from `ap80max.upt` or `update.upt` on the card; the button marked **Previous** is on PC28, the RS2 II's USB-boot pin. **Neither is to be held at power-on**, and the recovery key is not to be tried without a good `ap80max.upt` on the card and the user's word. Power alone, for about a second, as on the R1.
- For the image (stage F): the R1's ways back, rebuilt here: the stock image kept on the card under its own name, a count of failed starts falling back to HiBy OS, a key read at start (`oasis_boot_key`) on a key that is safe to hold.

## 7. The first steps when the unit arrives

Where it stands, November 10, 2026: 1 done (1.2, the stock image exactly); 2 done but for `adbw` (HiBy's USB device mode set to Dock; the serial is `ingenic_2233`); 3 done, and at the user's word the stock `ap80max.upt` copied to the top of the card and its md5 checked there (`c863aa72…`), beside the R1's images, which were left as they were; 4 done (D177); 6 half done (the Sonix branch, D176; not `session.py`'s stock case). The PC tools know it (November 10): `/root/oasis-build/adbw` takes `ingenic_` and any hex digits and names the AP80 by HiBy's `config.json` (`ADB_PLAYER=AP80`; the old one kept as `adbw.bak-20261110`); `session.py` has a stock-HiBy case for `check` and `status` only, every other action refusing on the AP80; `tools/shot.py` keeps its 360 columns; `tools/touch.py` maps one to one. `session.py check` passed on the AP80 at the user's word (November 10, build `69a5ef50`): stage B's offscreen half. Next: the first time on its screen. A guest session beside a paused HiBy has no room, so it will be Oasis with HiBy stopped (the lease with no stock process, as D70), the card bound, and HiBy started again at its end: `session.py alone --ready` does it (D178, November 10): HiBy stopped (its script first), Oasis and its fonts run from the card's `.oasis/session`, its settings in `/usr/data/oasis`, the card's mount moved (not bound) to `/mnt/sd_0` by `stock-alone.sh`, which, whatever ends Oasis, moves it back and starts HiBy again; `session.py stop` ends it. While Oasis runs from the card, the card cannot be lent to a computer (refused as busy). First run November 10 at the user's word: everything worked (touch, the five buttons, the wheel, the screen off and on); at its end HiBy restarted the player, which was HiBy crashing on Oasis's `LD_BIND_NOW=1` (D179, fixed: Oasis's limits in a subshell); with that, HiBy comes back with no restart and ADB stays. Sound on both sockets works.

1. Charge it; note the firmware version (System settings, About). If it is not 1.2, read that image before anything else.
2. The user turns on ADB if HiBy has it off, and plugs it in alone (it shares `ingenic_` with the R1 and RS2 II). Teach `adbw` its serial and its `config.json`.
3. Stage A, read only, and the loader with it: a read-only copy of the first-stage loader's partition (`/dev/mtd0` from `/proc/mtd`, by `nanddump` or `dd`) to the PC, to find which key at power-on means recovery and which means USB boot, as was done for the R1. Copy the stock `ap80max.upt` to the card, under that name, as the way back.
4. Set `fb_x`, touch and the keys in `src/device.c` from what A found; build; rerun `tools/asan-check.sh`.
5. Stage B, at the user's word.
6. Sonix branch: the model row and the ES9219 board, its PC checks; `session.py`'s stock-HiBy case.
7. Stages C and D.
8. Then E (radios, standby), the Converter page, a pass over the pages on the player itself, and only later F. **Done November 10:** E (D182, D183) and the page, now DAC (D180, D181). The pass over every page at 360 (D184). Left: Bluetooth headphones, then F at the user's word.

## 8. Risks

- **The screen.** If the framebuffer is not 480x640 at 16 bits, or the glass does not show a plain 360 of it, the lease refuses it (it checks the size exactly) and stage B changes. Nothing is drawn until A has read it.
- **No SonixOS.** Every port so far ran beside or after SonixOS. Here Oasis runs on stock HiBy OS with Sonix's layer compiled in; whatever SonixOS's image set up for that layer (its `system-info.json`, scripts, `/usr/resource/sonix`) is not there. `session.py check` will show what is missing.
- ~~**Radios on the stock kernel**: untried anywhere (section 3).~~ Tried November 10 (D182): they work, and `stock-alone.sh` gives HiBy its radios back as they were.
- **Small screen, small targets**: Now Playing's mode buttons are 44 px (4.5 mm) at 360. The captures are for the user to judge, and Immersive (312 px art) may be the better start here.
- **`hiby_player.sh` reboots** when `hiby_player` exits: a session must pause it, never kill it, until stage E stops the script first.
- **Collisions**: this branch changes about 500 lines of `ui.c`, each a no-op at 480. Work on `ui.c` elsewhere merges with it by hand where lines meet; the rewrite script, `native/rs2ii/tools/widen.pl`, can be run again over new code (`perl tools/widen.pl src/ui.c "static void gesture_test(void (*capture)"` and over the `.inc` pages), and what it cannot reach is found by the offscreen test's edge report.

## 9. Decided

The user, November 9, 2026:

1. **The plan is agreed**, in this order.
2. **Now Playing is regular at first** on the AP80 (art 164 with Larger controls), Immersive a choice in Music settings as on the other players. This is how it is built: Immersive is off unless changed (D174).
3. **The Sonix branch**: at first to wait for the unit; then, the same day, the user asked for it now, as it needs no player. Done as D176 on `ap80-es9219` (section 3), with what only a unit can say left marked.
4. **The loader is read** from the unit in stage A, read only, before any image is built and before any button is held at power-on.
