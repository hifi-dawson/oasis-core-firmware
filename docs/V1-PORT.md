# Oasis Core on the TempoTec Variations V1

Written November 17, 2026, on `feature/v1-port` (from `main` at `7b8feec`). **A plan, for the user to agree or change.** Nothing has been installed, run or flashed on the V1, and nothing is to be without the user's word at that moment. The UI direction for its screen is [Pocket](DESIGN-POCKET.md), drawn in [`design/v1-pocket.html`](../design/v1-pocket.html), agreed by the user the same day (D257, D258).

The user's V1 was on ADB earlier on November 17, in another session's work (`feature/player-identity`, its D256): its serial was `ingenic_2233` and its chip ID was read. While this plan was written it was connected as a card reader instead (`Linux File-Stor Gadget`, USB `32BB:0004`, serial `HIBY_R1`, its card as drive G:: the card reader `adboff` makes, so Test mode had been turned off; section 1, "Turning ADB on"), so nothing of section 2 has been read here. Its card is one the user also uses in their other HiBy players. Section 1 is read from the stock image and the user's DAP database; section 2 is what only the unit can settle.

## 1. What the stock image says

Read from `<path> Variations V1\v1.upt` (38.9 MB, md5 `d3301d39…`), unpacked in a scratch folder; nothing in the repository or on the player touched.

| What | Read | Where |
| --- | --- | --- |
| Identity | HiBy's `config.json`: `"company":"TempoTec"`, `"device":"V1"`, `"version":"1.2"`, `"ota_name":"TempoTec V1"`; USB `vid` 0x22E1, `usb_pid` 0x0101, `dac_pid` 0xF008; FCC ID 2BOLA-V1. No `firmware_name` | `usr/resource/config.json` |
| Player | `hiby_player` sha256 `920ec0fa…`, "HiBy Engine 5e4c22e Build Aug 15 2025": the AP80 Pro Max's engine build | `usr/bin/hiby_player` |
| Kernel, userland | `xImage` "Linux-4.4.94+", 3,731,520 B; Buildroot 2020.02.1, glibc 2.22: the HiBy players' platform | `ota_v0`, `etc/os-release` |
| SoC, memory | Ingenic X1600 family by its modules (`x1600_tempotec_v1_sound_card.ko`); X1600E and 64 MB per the user's database, the memory marked unconfirmed there | modules |
| Screen | **240x320**, 2" (about 200 pixels to the inch): `config.json` `"hor":240,"ver":320`, the touch range, the boot logo `logo.jpeg` 240x320 | |
| Panel | Sitronix **ST7789 on an 8-bit 8080 bus** (`lcd_st7789_8080_8bit.ko`: reset PB05, CS PB04, RD PA24, supplies `bldo1`, `bldo2`). A panel with its own memory, sent each frame, like the M1 Plus's (D211) rather than the HiBys' RGB panels | `module_driver` |
| Framebuffer | `soc_fb.ko lcd_is_inited=0 frame_num=2 pan_display_sync=1`: two pages, as on every HiBy | `soc_fb.sh` |
| Backlight | `pwm_backlight.ko`, `backlight_pwm0`, 101 levels, PC00 at **10 kHz**, power PA22; the boot logo lights it at 60 | `pwm_backlight.sh`, `S11jpeg_display_shell` |
| Touch | Hynitron `cst8xx_touch.ko`, I2C 1 at 0x15, range **0..240 by 0..320**, no flip or swap, **one finger**, reset PA17, IRQ PA16, supply `aldo2` | `cst8xx_touch.sh` |
| Keys, GPIO | `keyboard_gpio_add.ko`: **power 116 on PC31** (active low, wakes); **165 (KEY_PREVIOUSSONG) on PC28** (active high, wakes) | `keyboard_gpio_add.sh` |
| Keys, ADC | `keyboard_adc.ko`, channel 0, 3300 mV at rest: **play 164 at 0 mV**, **163 at 2200 mV**, **volume up 115 at 1750 mV**, **volume down 114 at 1115 mV**. With the GPIO keys, this is the R3 Pro II's key map code for code, volume up at 1750 mV where the R3 Pro II's is at 1700 | `keyboard_adc.sh` |
| Headphone remote | `sa_earpods_adc.ko`, ADC channel 2 | |
| Outputs | **3.5 mm and 4.4 mm** (the user; 123 mW and 215 mW at 32 Ω per their database). `sa_sound_switch.ko` watches only a headset line (ADC 1, 0..3300 mV, so always "in") and nothing for balanced or line out; the card module `x1600_tempotec_v1_sound_card.ko` has an `Output Port Switch` control and logs "[V1] The current output is headset". HiBy's `ot_devices.json` lists `headset`, `balance` and `lineout` ports with the HDB, MDB and LDB volume tables and a DSD gain table. How the two sockets are told apart is for the unit | `sa_sound_switch.sh`, the card module, `ot_devices.json` |
| Converter | **Sold as two CS43131; the image drives two CS43198** (`codec_cs43198_dual.ko`, I2C 3) **behind HiBy's HBC3000** (`sa_sound_hbc3000.ko`, power PA14, its JTAG pins used as SPI): the R3 Pro II's sound path. Controls: `Left/Right Playback Volume`, `Digital Filter`, `NOS_EN`, `DRE_EN`, `Mute Output`, `Soft Mute`. Which chips are on the board is for the unit (their ID registers) | `codec_cs43198_dual.*`, `sa_sound_hbc3000.sh` |
| Power | AXP2101 (I2C 0, IRQ PB23), **charge to 4.40 V**, 100 mA cut-off; CW2015 fuel gauge with its own battery profile; 1,400 mAh (database) | `axp2101.sh`, `cw2015.sh` |
| LED | SGMicro SGM31324 (I2C 0, white LED PC01), as on the RS2 II, R3 Pro II and AP80 | `leds_sgm31324_add.sh` |
| USB-C | TCS1421 (PA20, PA21), the R1's module; `sau.ko`, HiBy's USB audio, so a DAC mode for a computer as on the HiBys (the database says USB DAC: yes) | |
| Wi-Fi, Bluetooth | Broadcom/Cypress by `cywdhd.ko` on SDIO `msc0` (WL_REG_ON PA19, BT_REG_ON PA18), firmware under `bt_bcm` and `wifi_bcm`; the chip is not named in what was read. Bluetooth 5.1 with SBC, AAC, aptX, LDAC and UAT, and a Bluetooth receiver mode (database). Both `bsa_server` and BlueZ with `bluealsa` are in the image, as on the AP80, where Sonix's code ran on HiBy's BlueZ (D182) | `cywdhd.sh`, `usr/bin` |
| Card | One microSD slot; `msc0` is the radio's. HiBy OS 1.2 mounts the card at `/usr/data/mnt/sd_0` on the AP80; the same is expected here | `soc_msc.sh` |
| Boot | The AP80's scripts: `S11module_driver_default`, `S11jpeg_display_shell`, `S21mount_ubifs` (`userdata` on `/usr/data`), `S39_recovery.recovery`, `S43wifi_bcm_init_config`, `S50sys_server`, `S80_bt_init`, `S92_03_start_music_player` (`hiby_player.sh`, which **reboots when `hiby_player` exits**). `T90adb` is there too but **never runs**: `rcS` starts only `S??*` | `etc/init.d` |
| ADB | `S440adb` makes the gadget, unless `/usr/data/disableadb` exists; 18d1:d002; serial `ingenic_` and four hex digits (the end of the Wi-Fi address with `wlan0` up, else the chip id). **On the unit it is `ingenic_2233`**, its Wi-Fi keeping Broadcom's placeholder address `00:90:4c:11:22:33`, as the AP80's does: the two say the same serial (D256). **Nothing turns it on at start-up.** HiBy's player alone runs `adbon` and `adboff`, from a hidden Test mode (below). Its "USB working mode" (Auto, Device, OTG) is the one USB choice shown; "USB device mode" (Storage, Audio, Dock) is hidden (`usb_mode` 0). The card reader is `22E1:0101`, serial `TempoTec V1`, when HiBy's player makes it, and `32BB:0004`, serial `HIBY_R1`, when `adboff` does; HiBy's USB DAC is most likely `22E1:F008` (`dac_pid`) | `etc/init.d/rcS`, `etc/init.d/adb`, `usr/bin/adbon`, `adboff`, `usb_dev_mass_storage.sh`, `uac_device_config.sh`, `hiby_player`, `set_functions.json` |
| Update file | `bootmode.sh` and the `ota_bin` scripts by name as on the AP80; HiBy's player looks for `%s/sd_0/%s.upt`. With no `firmware_name` the stem is most likely `v1` (the player has `v1:\version.txt`), so `v1.upt`. To confirm | `usr/bin`, `etc/ota_bin` |
| Room | Root filesystem 35,762,176 B in the image. If its partition is the HiBys' 47,185,920 B, about 11 MB is spare: not room for Oasis and its fonts (about 18.5 MB on the M1 Plus) | `ota_update.in` |

**Turning ADB on** (read from the firmware, and done on the unit on November 17 at 20:08). HiBy's player has one switch for ADB, on its About screen: the title (`about_dev_tv_title`), tapped 10 times in one visit, flips a Test mode. "Test mode turn on" runs `adbon` (the card reader off, ADB on) and shows a USB mark; "Test mode turn off" runs `adboff` (ADB off, a card reader of its own on). The way that worked:

1. The V1 restarted from its power menu, the cable in, nothing held as it starts (never volume up or Next).
2. The pull-down menu's USB button left alone; the card ejected on the PC once it shows.
3. System settings, About: the title tapped 10 times. The first 10 after a restart always say "Test mode turn on". ADB took the card reader's place within seconds, with no replug (`adbd` binds the port itself, `usb_adb_enable.sh`); `ADB_PLAYER=V1` through `adbw` found it, and the only gadget left was `adb_demo`.

Once ADB is up, 10 taps ("turn off") give `adboff`'s card reader (`32BB:0004`, `HIBY_R1`) so HiBy can play, and 10 more ("turn on") bring ADB back, with no restart: twice on the afternoon of November 17. After anything that rebuilds HiBy's own card reader (a restart, a change of the USB button), start again from step 1.

Why it missed four times that evening, from the scripts and the player:

- **"Off" adds, "on" removes one.** `adboff` adds the whole card (`/dev/mmcblk0`) as one more slot to whatever card reader is there. `adbon`'s `usb_dev_mass_storage.sh stop /dev/mmcblk0` removes the slot holding `/dev/mmcblk0` (else `mass_storage.0`); if any slot is left it binds the reader again and returns, and `S440adb start` gives up while configfs is mounted ("usb configfs already mounted"), whatever the screen says. So with HiBy's own reader there, off and on only add and take away the extra slot: two drives seen at 20:03 (the card and an empty slot), then the empty one alone.
- **HiBy builds its reader only at its start and when its USB setting changes** (`system_if_usb_select_device`: 1 Storage, 0 USB DAC, any other value nothing), never on a replug. So a restart gives one slot that `adbon` removes whole.
- **It flips, it does not set.** HiBy keeps the state in memory only, off at every start, and never looks at the port, so 10 taps can just as well turn it off.
- **From USB DAC it fails with no sign:** `adbon` has no card reader to stop, the DAC's gadget (`uac_device_config.sh`) stays, and so does configfs.
- **With the cable out** while ADB started, nothing at all came up on the PC once it went in. Not read why; the cable stays in.
- The very first try that evening, turning it on from HiBy's own reader with the V1 up since the afternoon, gave the reader back with no ADB, which these reasons do not fully explain. Restarting first is what worked.

Turning it on also copies HiBy's library database to the card (`cp /data/usrlocal_media.db /data/mnt/sd_0/`, when HiBy finds its card): 13,295,616 B at the top of the card at 20:08. The card is one the user shares with their other players; the file is safe to delete. The only other caller of the switch is HiBy's factory test screen (`hiby_test`, opened by a `hiby_linux_factory_mode` file on the card), which is not for this.

**Against the PC's tools:** `main`'s `adbw` would take the V1's `ingenic_2233` for the AP80 Pro Max. D256 (`feature/player-identity`, not yet merged) tells players by what they are: `tools/players.py` and the new `tools/adbw` know `ADB_PLAYER=V1`. `session.py` knows the AP80 by its `hiby_player` hash and would refuse the V1.

## 2. Settled only by the unit

Read only, over ADB, as on the AP80 (section 2a there). Nothing written to flash or the card; probe programs, if any, run from `/tmp` and are deleted.

| What | Best guess | How |
| --- | --- | --- |
| ADB at all | Seen (D256, then D260); HiBy's player turns it on only from its hidden Test mode | The user: a restart, then the About title tapped 10 times (section 1, "Turning ADB on"); then `ADB_PLAYER=V1` through D256's `adbw` |
| Chip, memory | X1600E, 64 MB, about 15 MB free with HiBy | `/proc/cpuinfo`, `/proc/cmdline`, `free` |
| Partitions | The AP80's seven: `rootfs` 47,185,920 B, `userdata` about 45 MB | `/proc/mtd`; then a backup of all seven to the PC, each piece's md5 checked, before anything else |
| Framebuffer | 240x320, 240x640 virtual, 16 bits, stride 480 | `/sys/class/graphics/fb0/*`; a capture while HiBy draws |
| Frame rate | Lower than the HiBys': each frame crosses an 8-bit bus | Timed in the first session |
| Touch | The input name (`hyn_ts`, as on the R1 and AP80?), its range, screen pixels | `getevent -p`, then corner taps by the user |
| Which button is which | As on the R3 Pro II: the skip keys reporting each other's codes (`skip_keys_swapped`) | The user presses each, in order, top to bottom |
| The sockets | Both live at once, or one chosen by `Output Port Switch` | `amixer` with each socket plugged in turn; the switch states; the card module's control table decoded, as the AP80's was |
| The chips | CS43198 behind the HBC3000, as stock drives them | The codecs' ID registers over I2C, read only |
| The loader's keys | The R1's code: recovery for 1600..1800 mV on the ADC line, which here is **volume up (1750 mV)**; the PC28 key the USB boot pin | Read the `uboot` partition from the backup and compare it with the R1's and AP80's (D241's way) |
| `hiby_player` paused | Closes its PCM | `/proc/<pid>/fd` while paused |

## 2a. Read on the unit, November 17, 2026 (D260)

The user's V1 over ADB, serial `ingenic_2233`, HiBy's `config.json` saying `"device":"V1"`. Read only: a probe script and a 20-line program (`EVIOCGABS`) were run from `/tmp` and deleted, the event recordings made there deleted after; nothing written to flash or the card. The F28, on ADB at the same time, was left alone.

| What | Read |
| --- | --- |
| Firmware | The kernel and root filesystem as flashed are TempoTec's `v1.upt` 1.2 byte for byte (`53e35f94…`, `b628db74…`): that file is an exact way back. Kernel `4.4.94+ #36 PREEMPT Thu Mar 26 18:47:48 CST 2026`, machine `ingenic,x1600_halley6_module_base` |
| Command line | `console=ttyS2,3000000n8 quiet mem=64M@0x0 init=/linuxrc flashtype=nand root=/dev/mtdblock_bbt_ro2 rootfstype=squashfs ro`: the AP80's |
| Memory | 56,936 kB to Linux; 18.6 MB available with HiBy, Bluetooth and the rest running |
| Partitions | The AP80's seven: `uboot` 512 KB, `kernel` 5 MB, `rootfs` 47,185,920 B (35,762,176 used: 11.4 MB spare), `kernel2` 5 MB, `rootfs2` 24 MB, `ota` 512 KB, `userdata` 45 MB on UBI at `/usr/data` (28 MB free). All seven backed up to `<path> Variations V1\backup-2026-11-17` in 2 MB pieces, every piece's md5 the same on the player and the PC (`uboot` `3402df74…`, `kernel` `c5e30bd3…`, `rootfs` `b8b0e5c0…`, `kernel2` `b8ecbecc…`, `rootfs2` `82ff7cf6…`, `ota` `f22552f4…`, `userdata` `020b74b9…`; `md5-pieces.txt` beside them) |
| Chip ID | Read from `/proc/jz/efuse/efuse_chip_id`: 32 hex digits, the unit's own, kept only as `players.py`'s hash (D256) |
| Framebuffer | `jzfb`, `U:240x320p-60`, 240x640 virtual, 16 bits, stride 480: two pages, the glass from column 0 (`fb_width` 240, `fb_x` 0) |
| Backlight | `backlight_pwm0` at 37 of 101 |
| Touch | `hyn_ts` on event1, multi-touch only. It says `ABS_MT_POSITION` 0..720 by 0..1280, as on the R1 and AP80, but reports screen pixels: the user's corner taps landed at 8,42, 203,36, 198,271 and 31,290, no flip or swap. Calibrated to 239 by 319 in the row |
| Keys | `md-gpio-keys` event0 (116, 165), `jz adc keyboard` event2 (114, 115, 163, 164), `earpods_adc` event3. Pressed by the user in order: the button **marked Previous sends 163** (`KEY_NEXTSONG`, the ADC key at 2200 mV), the button **marked Next sends 165** (`KEY_PREVIOUSSONG`, the GPIO key on **PC28**), Play 164: the skip keys the other way round, as on the R3 Pro II (`skip_keys_swapped`) |
| Sound | One `cs43198` at I2C 3-0030 (the module drives "dual"); the card's controls `Left/Right Playback Volume`, `Digital Filter`, `NOS_EN`, `DRE_EN`, `DOP_EN`, `Mute Output`, `Soft Mute`, `Output Port Switch` (0 at rest); **no gain control**. One switch, `headset`, at 1. `hiby-hifi-board: cs43198-hifi <-> ingenic-aic`. With HiBy playing through the 3.5 mm socket, `Output Port Switch` read 2; at rest 0, once 5 (the user's headphones, in the Sleeves session's reading). The 4.4 mm reading is in a log left in the V1's `/tmp`, unread, as ADB did not come back: but the card's driver makes the same calls for 1, 2 and 3 (section 3), so both sockets are driven on any headphone route |
| Radios | AMPAK AP6212A (Cypress CYW43438: `fw_bcm43438a1.bin`, `nvram_ap6212a.txt`); Wi-Fi `wlan0` on Broadcom's placeholder `00:90:4c:11:22:33` (D256); Bluetooth by `brcm_patchram_plus` on `ttyS0` with its own address, then **BlueZ** (`bluetoothd`, `bt-agent`, `bluealsa`), not `bsa_server`: the AP80's way (D182) |
| Card | `mmcblk0p1` on `mmc1`, FAT, 233 GB, 98 % full, at `/usr/data/mnt/sd_0`; `/mnt/sd_0` an empty folder, as on the AP80. FAT's "not properly unmounted" at each mount: the card is moved between players |
| `hiby_player` | pid 982 under `hiby_player.sh`; holds `/dev/fb0`, the four input devices (not exclusively: a second reader sees every event) and `/dev/sa_hgl_dma`, and no PCM device while idle |
| USB | The configfs gadget with FunctionFS (`/dev/usb-ffs/adb`), as on the AP80 |
| Boot loader | U-Boot SPL `2013.07-g2a44fbe (Jun 17 2025)`. Against the AP80's, 12 of 524,288 bytes differ: the header's checksum, the build's date, and **one instruction at 0x296c**, `addiu s1, s1, -1650` where the AP80's has `-1600`, before the same `sltiu s1, s1, 201`. So the V1's **recovery window is 1650 to 1850 mV** on the ADC key line: **volume up (1750 mV)** is its recovery key. The USB boot pin is the same code's, **PC28: the button marked Next** |
| Recovery | `rootfs2`'s `recoveryd` mounts `update.upt` or `%s.upt` (the player's name) from the card's top |

## 3. What Sonix's system layer needs

On a new branch of the `the Sonix fork` fork made for it, `v1`, from `m1plus-oasis` at `ef4bd79`, with the user's agreement, as `ap80-es9219` was (D176):

1. **A model row:** `"TempoTec Variations V1"`, `stock_name` `"V1"` (HiBy's `config.json`, as the AP80's), panel 240x320, `update_stem` `"v1"`, `pmic_charger`, volume buttons, radios, one slot, no Fn, the skip keys as the unit shows them.
2. **The sound path:** the R3 Pro II's CS43198 board, with the V1's card module's port values in place of the R3 Pro II's. Filters, NOS, DRE and DSD's compensation as the R3 Pro II has them (D236), gain as the unit shows it.
3. **Standby and the radios:** the AP80's path on the stock kernel (D182, D183), to be tried, not assumed.
4. **The LED:** `led.c` already drives `sgm31324-leds`.

**Made, November 17, 2026, at the user's word ("make the Sonix v1 branch"):** `v1` at `3811169`, in its own clone, `/root/oasis-build/sonix-v1` (the shared checkouts untouched), not pushed.

- **The row** (`sysinfo.c`): `"TempoTec Variations V1"`, `stock_name` `"V1"`, 240x320, `update_stem` `"v1"`, `pmic_charger`, `media_keys_swapped` (as read, D260), two volume keys rather than a wheel, radios, one slot, no Fn, no boot marker (HiBy's boot script shows only its own pictures, D252).
- **The board** (`alsa-controls.c`, `alsa_board_is_cs43198_no_flag()`): the R3 Pro II's CS43198 rules less `Balance Lineout En`, which TempoTec's card lacks. Its `Output Port Switch`, read from `x1600_tempotec_v1_sound_card.ko`'s `codec_board_ot_put`: 1 and 2 log "headset" and 3 "balance", and all three make the same calls (the HBC3000's S/PDIF mode off, the bridge enabled, GPIO 11 pulsed, its GPOs 28 and 20 low then high), so both sockets are driven on any of them and the number only names the output for HiBy's player; 4 is S/PDIF, 0 and above 4 none; the R3 Pro II's numbers and "X == X" shortcut, so its route writing holds. (`3811169`'s first reading had route 3 setting GPO 20 alone: corrected in `8fe2221`, a comment only.) Its `DOP_EN` is stored by the card and does nothing more. Filters, NOS and DRE take the R3 Pro II's path, their controls being the same; by ear, not yet.
- **Standby, the radios and the LED:** nothing of the row's own, checked against the code and the V1's files. Wi-Fi takes HiBy's own path (`sys_server`, `wifi_on.sh`, `wpa_cli` in `/usr/sbin`, on the path) on any row without `wifi_conf`; Bluetooth the Broadcom one (`brcm_patchram_plus` with `BCM4343A1_001.002.009.1010.1030.hcd`, the file the V1's own boot loads, then `/usr/libexec/bluetooth/bluetoothd`) on any row without `bt_rtk_h5`; all of them are in the V1's image. Oasis's handling of a stock system's radios (D183) keys off `stock_name`, not the AP80, so it holds here. `power.c` asks only `tap_wake` (false, as on the AP80); `led.c` drives `sgm31324-leds`, the module the V1 loads.
- **Finished, the same day, at the user's word ("have the V1 session finish the Sonix v1 branch"):** `v1` is `3811169` and `8fe2221`. At `8fe2221`, `tools/sysinfo-test.c` passes under ASan and Oasis's player build against it passes its glibc 2.22 check (`oasis-ui` sha256 `052726cf…`). `3811169` is on the fork; `8fe2221` is not pushed.
- **Checked:** `tools/sysinfo-test.c` finds it by HiBy's name, under ASan; Oasis's player build against the branch passes its glibc 2.22 check (`oasis-ui` 5.5 MB).
- **Which socket has a plug in:** nothing tells them apart, and nothing needs to. The kernel reports one switch, `headset`, at 1 whatever is in it, and no `balance`; the driver drives both sockets on any headphone route; and HiBy itself sets 2 while it plays through the 3.5 mm socket. So the branch gives route 2, HiBy's own. By ear on the 4.4 mm socket under Oasis: not yet.
- **The V1's `/tmp`:** the Sleeves session's `portlog.sh` and `portlog.txt`, from its 4.4 mm reading, went unread with the restart of the evening of November 17 (none there after it); the card's driver had settled that socket.

## 4. What Oasis needs

1. **The device row** in `src/device.c`: `"TempoTec Variations V1"` / `"V1"`, the touch as the unit names it, a previous key, volume buttons (`volume_buttons`), radios, the backlight kept off its top (`backlight_pulsed`, the R1's module), `width` 240, `height` 320, `settings_dir` `"settings-v1"` (D172), `stock_name` `"V1"`, `fb_width` and `fb_x` as read, `panel_keeps_picture` if a wake shows noise (D211), `no_boot_logo` (HiBy's boot script shows only its own, D252). Larger controls off at first, as on the M1 Plus.
2. **Pocket** ([Pocket](DESIGN-POCKET.md)): the `pocket` flag and the pages it draws itself, built and checked on the PC with the demo library before the unit: the page pass at 240x320 and every other player's captures the same byte for byte.
3. **The PC tools:** `ADB_PLAYER=V1` comes with D256's `players.py` and `adbw`, once merged; `session.py` a stock-HiBy case for the V1 by its `hiby_player` hash (`920ec0fa…`), `check`, `status` and `alone` as the AP80 has them (D178); `tools/shot.py` and `tools/touch.py` for 240x320 and one finger.

## 5. How Oasis would start, and the ways back

As on the AP80 (D186), the image being HiBy OS as TempoTec ships it: **stock `v1.upt` with only `hiby_player.sh`'s boot choice and `oasis_boot_key` changed**, Oasis itself in `/usr/data/oasis` with its fonts, not in the image (section 1, Room). At power-on `hiby_player.sh` starts Oasis unless the safe key is held, `boot-skip` (Restart in HiBy OS) or `boot-off` is there, or six starts never stayed up a minute; then HiBy OS. Before any image, Oasis runs beside a stopped HiBy through `session.py alone`, the card's mount moved and given back, HiBy started again at its end, as the AP80's first runs did.

**Ways back,** once the image is on: Restart in HiBy OS for one start; the safe key held at power-on, for one start; for good, TempoTec's own `v1.upt` (md5 `d3301d39…`, kept on the user's PC) through HiBy's Firmware update or `bootmode.sh Recovery`.

**Never at power-on** (read November 17, D260): **volume up** (1750 mV, inside the loader's 1650 to 1850 mV window) reflashes the card's update file; **the button marked Next** is on PC28, the USB boot pin. Never hold either. Play (0 mV), volume down (1115 mV) and the button marked Previous (2200 mV) are outside the window and on no boot pin; Play would be the safe key, as on the AP80, once the image reads it. Power alone, for about a second.

**The shared card.** This card goes between the user's HiBy players. Every HiBy's recovery reads `update.upt` from the top of the card as well as its own file: **never put an `update.upt` there.** The V1's image goes on the card only as `v1.upt`, only when it is to be installed, and the other players' images on the card are left as they are. Oasis's library under `.oasis` is shared; the V1 keeps its own settings copy, `settings-v1`.

## 6. Stages

Each stage waits for the user's word; the flash waits for it at that moment.

| Stage | What | Where |
| --- | --- | --- |
| 0 | This plan, and Pocket agreed or changed. **Pocket agreed, November 17 (D257, D258)** | PC |
| 1 | ADB on; section 2 read; the seven partitions backed up to the PC and checked. **Done November 17 (section 2a, D260)**, the sockets with it: both driven on any headphone route, HiBy using 2 (section 3) | the V1, read only |
| 2 | Pocket built with the demo library: the page pass at 240x320, every other player unchanged. **Begun November 17**: the frame, rows, bar, Home's card, Now Playing and its sheet ([Pocket](DESIGN-POCKET.md), "Built so far") | PC |
| 3 | The Sonix branch `v1`: the model row and the sound path. **Made November 17, `3811169`, not pushed** (section 3) | PC |
| 4 | `session.py check` on the V1 (offscreen), then a bounded first run with `session.py alone --ready`. **The check passed November 17, build `0d077a8f`**, at the second try: the first stopped on Folders ([test history](TEST-HISTORY.md)). The first run not yet | the V1, HiBy restored at the end |
| 5 | The loader read; the image made and checked with `tools/ota-sim.sh` against the backup | PC |
| 6 | The flash, at the user's word | the V1 |

## 7. Not decided

- Whether the V1 gets Pocket alone, or Pocket becomes a choice on the M1 Plus too; and whether the skip keys' selection (D258) is offered on other players once tried.
- Gain: the database and the controls read do not show one; HiBy's player may set it through the HBC3000. For the unit.
- Line out: `ot_devices.json` has a `lineout` port and no `balance_lineout`, so the 3.5 mm socket alone (D384). The V1 does not tell its sockets apart, so a cable in the 4.4 mm one can't be refused; to be looked at on the unit.
- The Bluetooth receiver and DAC mode on the stock kernel.
