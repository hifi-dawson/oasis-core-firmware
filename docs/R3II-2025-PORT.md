# Oasis Core on the HiBy R3 II 2025

Written December 14, 2026. **Information for a future port, not begun and not agreed.** Read from HiBy's stock image and spec pages only: no unit has been seen, and nothing was built, run or flashed. The answer to "can it be done" is yes, most likely: inside it is nearly the [AP80 Pro Max](AP80-PORT.md) with a screen of the M1 Plus's size.

**The 2025 model only.** The image names itself `R3II_2025`. The original R3 II is another player (X1000E, the older HiBy OS; [Players](PLAYERS.md), "Not looked at"), though this image also carries a `config_r3ii.json` for it. Never put an image made from this one on it.

## 1. What the stock image says

`<path> Firmware\HiBy r3 ii 2025\r3ii_2025.upt`, 46,759,936 bytes, sha256 `764f0c6724675d4c0009c065576fd8a5d21564396f531a1440f261d46dd8b81a`, HiBy OS 1.3, built March 2, 2026. HiBy's specs: <https://guide.hiby.com/en/docs/products/audio_player/hiby_r3ii_2025/spec>.

| What | Read |
| --- | --- |
| Identity | `config.json`: `"company":"HiBy"`, `"device":"R3II_2025"`, `"version":"1.3"`, `"ota_name":"HiBy R3II_2025"`; USB `vid` 0x32BB, `usb_pid` 0x0101, `dac_pid` 0x0004. No `firmware_name` |
| Chip, memory | X1600E, 64 MB, 1 Gbit flash (spec page); the modules are the X1600's |
| Kernel, userland | Linux 4.4.94+, Buildroot 2020.02.1, glibc 2.22 (`libc-2.22.so` is the R3 Pro II's, byte for byte), OpenSSL 1.1 |
| Drivers | Of the 26 modules it shares by name with the AP80 Pro Max's image 1.2, **25 are the same byte for byte** (all but `sa_config_module.ko`): AXP2101, CW2015, `cywdhd`, backlight, ring, keys, framebuffer, card, TCS1421, `sau`, LED and the rest |
| Screen | **320x480** in the panel driver's mode, the touch range and the boot logos. **HiBy's spec page says 360x480**; nothing in the image does |
| Panel | `lcd_st77903_8bit.ko`, a Sitronix ST77903 on an 8-bit interface; its mode appears to say **45 Hz**, where the AP80's says 62. Reset PB05, SPI PB04, PA00, PA01; supplies `bldo1`, `bldo2` |
| Framebuffer | `soc_fb.ko frame_num=2 pan_display_sync=1`, the AP80's module: two pages. Depth and line not read; 16 bits and 320 expected |
| Backlight | `backlight_pwm0`, 101 levels, PC00 at 10 kHz |
| Touch | Goodix `gt9xx_touch.ko`, I2C 1, 0..320 by 0..480, one finger, reset PA17, IRQ PA16 |
| Keys, GPIO | Power 116 on PC31; **165 (KEY_PREVIOUSSONG) on PC28** |
| Keys, ADC | Channel 0, 3300 mV at rest: play 164 at 0 mV, **163 (KEY_NEXTSONG) at 2150 mV**. No other |
| Volume | A wheel, `keyboard_ring.ko`: 105 and 106, on PC25 and PB21 |
| Converter | **ES9219** (`codec_es9219.ko`, `es9219.3-0048`, I2C 3), the only converter driver in the image. **The spec page says two CS43198.** Power PA10, **the balanced side's own power PA11**, no reset. Controls `Left/Right Playback Volume`, `Digital Filter`, `Mute Output`, `Soft Mute`; no `DOP_EN` in the codec, as the card has it. An older build than the AP80's `codec_es9219_v2.ko` |
| Sound path | **HiBy's HBC3000 in front of it** (`sa_sound_hbc3000.ko`, power PA14), which the AP80 has not |
| Card driver | `x1600_hiby_r3ii_sound_card.ko`: `Output Port Switch`, `DOP_EN`; `ch_sel` PA15, mute PC27, supply `aldo3`. From part of its code: 1 and 2 are one route with no step between them, 3 is handled apart (4.4 mm on the AP80), 4 puts the HBC3000 in S/PDIF mode. To be read in full before use |
| Outputs | 3.5 mm (ADC 1, 2800..3300) and 4.4 mm (ADC 3, 200..3300). `ot_devices_2025.json` has `headset`, `balance`, `lineout` and `spdif` and no `balance_lineout`; PCM to 768 kHz, DSD as DoP; HDB, MDB, LDB and DSD gain tables. HiBy uses `ot_devices_2025.json` for this model and `ot_devices.json` for the R3 II |
| Volume defaults | 20 and 15 (3.5 and 4.4 mm), warning at 34 and 28, lock at 50 and 40 |
| Power | AXP2101 alone (charge to 4.40 V, 100 mA cut-off), CW2015 with its own profile; 1,150 mAh and 5 V 1 A by the spec page |
| LED | SGM31324, white LED PC01 |
| Headphone remote | `sa_earpods_adc.ko`, channel 2 |
| Wi-Fi, Bluetooth | `cywdhd` with CYW43438 firmware (`nvram_ap6212a.txt`); WL_REG_ON PA19, BT_REG_ON PA18. `bt_init` runs BlueZ's `bt-agent` |
| Card | One slot, `msc1`, detect PB22, power PA13 |
| Boot | `hiby_player.sh` (**reboots when `hiby_player` exits**), `rcS`, `sys_server`, `adbon` and `S440adb` are the AP80's byte for byte, so ADB does not start by itself (`T90adb` never runs). How HiBy's player turns it on here is not read: the V1's way ([V1 port](V1-PORT.md)) is the first to try |
| Update file | ISO 9660 `ota_v0`, 512 KB chunks, no signature; the `ota_bin` scripts are the AP80's. Kernel 3,731,520 B (md5 `5612f37f…`), system 42,610,688 B (md5 `848db3f5…`), lzo |
| Room | If the system partition is the other HiBys' 47,185,920 B, 4.6 MB is spare; HiBy's fonts and interface (30 MB unpacked) and its player (5.4 MB) go in an image with no HiBy OS, as the AP80's (D340) |

## 2. Settled only by the unit

- The framebuffer's depth, line and where the glass is; the real refresh rate, and how lists and Sleeves look at it.
- The touch panel's input name, and whether it reports screen pixels.
- Which skip key is which. The codes suggest they are swapped, as on the R3 Pro II.
- The sound on both sockets: each route, the balanced side's power, the filter, line out, mute clicks, DSD.
- Which converter is on the board, the image and the spec page disagreeing.
- The partitions, the boot loader and the recovery system.

## 3. The main risk: the way back

The loaders read so far start the recovery for a range of voltages on the key line at power-on: 1600 to 1800 mV on the RS2 II, R1, R3 Pro II and AP80, 1650 to 1850 mV on the V1. **If this one's does the same, no button gives it**: its two ADC keys are at 0 and 2150 mV, and the wheel is not on that line. A bad image would then leave only ADB with `bootmode.sh Recovery`, where the system still starts, or the chip's USB boot mode.

The skip key on **PC28** is the USB boot pin on the RS2 II: **never hold it at power-on**, and no other key until the loader is read.

Nothing is flashed before all the partitions are backed up, the loader is read, and a way back that does not need the new system to start is known.

## 4. What a port would take

- **Oasis:** a row in `native/rs2ii/src/device.c`: 320x480, `stock_name` `"R3II_2025"`, the compact size as on the M1 Plus (D204), the wheel, radios, `hiby_os`, no boot logo of the user's own, its own settings folder, very likely `usb_out_frees_gadget` as the AP80. 320x480 is laid out already. A `session.py` entry and image scripts after `image-ap80/`.
- **Sonix, on a branch of `the Sonix fork` at the user's agreement:** a model row with that `stock_name`, the ES9219 path (`alsa_board_is_es9219`), and what the HBC3000 and the balanced power ask that the AP80 does not. Whether this codec loses its filter at each start of a stream, as the AP80's does (D387), is to be looked at.

## 5. Stages, if it is taken up

Each waits for the user's word; the flash waits for it at that moment.

| Stage | What | Where |
| --- | --- | --- |
| 1 | The card and codec drivers read in full; both rows; every page offscreen at 320x480 | PC |
| 2 | ADB on; section 2 read; the partitions backed up and checked; the loader and the recovery read | the unit, read only |
| 3 | `session.py check`, then bounded runs over HiBy OS with no flash: screen, touch, keys, then sound at low volume, radios, standby | the unit |
| 4 | The image, checked with `tools/ota-sim.sh` against the backup | PC |
| 5 | The flash | the unit |

## 6. What Compás does on this player

Added December 16, 2026. [Compás](https://github.com/Starnished66/compas-player) (CompásOS, GPL v3) is another project's firmware for the HiBy players, and its README gives the R3 II 2025 a "full feature pass". Read from its source at `529e919` (December 14, 2026). **Nothing here has been checked on a player by us**: Compás was not built or run, and section 2 stays open until the unit answers it.

| What | In Compás | Against this page |
| --- | --- | --- |
| Screen | 320x480, from HiBy's touch script and boot logos | Agrees with section 1, not with HiBy's spec page |
| Touch | Input name `goodix-ts`, the same as it uses on the R3 Pro II | New: a likely answer for section 2 |
| Wheel | Input name `sa-ring-keys`; each click is one press, so it can't be held | The name is new |
| Skip keys | 163 is Next and 165 is Previous, **not swapped** | Against section 2's guess. Weak evidence: Compás does not swap them on the R3 Pro II either, where Oasis does. Press them on the unit |
| Sockets | `Output Port Switch` 2 for 3.5 mm, 3 for 4.4 mm; 4.4 mm is told by `/sys/devices/virtual/switch/balance/state` | Fits section 1. Its comments name only the R3 Pro II for these values |
| Filter | `Digital Filter` takes 6 for linear phase; anything else is the default, apodizing | The values Oasis writes on the AP80 Pro Max (D180) |
| NOS, DRE | Not offered | Fits an ES9219, not two CS43198 |
| DSD | The card reads `DOP_EN` as the stream's format is set, so it must be on **before** the stream is opened, and off again before PCM | Sonix already sets it before the open (`audio.c` at `904fd93`) |
| Charging | 4.40 V as stock | Agrees with section 1 |
| Recovery | Calls Play/Pause with Power the stock combination, and enters the recovery when both are held and an update file is found | See below |

**The recovery combination is not a way back yet.** Compás looks for those keys in its own program, after the system has started. That says nothing about the boot loader, and would not help with an image that does not start. Section 3 stands: the loader is read before any flash, and no key is held at power-on until then.

If any of its code is used, and not only these facts, its notices and source go in [Third-party provenance](THIRD-PARTY.md).
