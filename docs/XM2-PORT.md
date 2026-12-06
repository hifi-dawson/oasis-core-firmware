# Oasis Core on the Shanling ONIX XM2: the stock image read

Written November 29, 2026, at the user's word ("Yes, read it"), from the stock firmware alone; nothing was built, and nothing was written to the player. The unit was on the PC's cable but showed only as a USB disk (Shanling's firmware has no ADB, and the disk seen was the M1 Plus's card), so this is the image, not the unit.

**The image.** `ONIX XM2 Firmware V1.2/update.tar` in the user's folder (md5 `555ba601…`, 56,545,280 bytes), copied to `/root/xm2-stock` in WSL and unpacked there; the original is not changed. It is Shanling's format, as the M1 Plus's: a tar with `firmware_v20.info` ("ONIX XM2", "V1.2", an md5 line for each part) and `recovery-update/xImage` (5,410,880 bytes, md5 `1d8f1ddb…`) and `recovery-update/rootfs.squashfs` (51,122,176 bytes, md5 `604730e7…`), both lines matching. No signature was seen.

## 1. The player, as the image has it

| What | In the image | Against the M1 Plus |
|---|---|---|
| SoC and system | Kernel `5.10.21+ SMP preempt mod_unload MIPS32_R5` (Ingenic X2000), glibc 2.28 | The same kernel's modules and C library: the M1 Plus's Codescape build should run as it is |
| Stock player | `S90play` starts `/release/bin/demo &` (AWTK, `libawtk.so`) | `S90play` is the M1 Plus's byte for byte: the M1 Plus's launcher image (L3, D216) has its place to start Oasis from the card |
| Screen | `lcd_amoled720x720.ko`, reset PD05, no power, PWM or enable pin for a backlight (`-1` each); `soc_fb` with two frames on layer 0, no rotation | A square 720x720 AMOLED, where the M1 Plus is 320x480. Brightness is the panel's own: the driver has a class `backlight_amoled` with `backlight` and `configbacklight` |
| Touch | `atmel_mxt_touch.ko` (its script is named `ft6236_touch.sh`); the stock player reads `/dev/input/event1` to `event4` | Goodix on the M1 Plus: a new touch reader's range and pressure, read on the unit |
| Converter | `codec_cs4308p.ko`: supply PB10, DAC enable PC20, reset PC01, mutes PB11 and PB12, FPGA enable PC21, S/PDIF enable PB21, I2C 0; `x2000_510_cs4308p_sound_card.ko`; the FPGA loaded by `gw_fpgadown.ko` (TCK PC11, TMS PC12, TDI PC10, TDO PC09) from `/usr/data/shanlingmcu` (a Gowin bitstream) | The M1 Plus's way (D208): the stock player drives it through `/dev/shanling_dac` and `/dev/shanling_fpga`, and here `/dev/shanling_spdif` too; the codec module has the same ioctl entry (`codec_cs4308p_ioctl`) to be read as `es9069q.c`'s was |
| Keys | `keyboard_gpio_add`: power PE31 (116, wakes), play PB24 (164), next PB27 (163), previous PB25 (165), and a fourth, PE26, as `KEY_F1` (59); `keyboard_encoder`: volume down PB19 (114), up PB18 (115) | The M1 Plus's codes and encoder, with a fourth button for Oasis to give a use |
| Battery | `bq25890_one.ko` (interrupt PA15, I2C 3); the stock player reads a CW2015 gauge (`cw2015_battery`, `cw2015_voltage`) and `/sys/class/power_supply/battery` | Not the AXP2101: Sonix's BQ25890 and CW2015 reader, which the M1 Plus did not need |
| Radio | `rtl8733bs.ko`, Wi-Fi's line PD01 and Bluetooth's PD20; `hci_uart_h5` | The M1 Plus's chip, lines and parameters |
| Card | `soc_msc.ko` the M1 Plus's byte for byte (`f251ccd8…`): the card on `msc2`, its power PE24; the radio's `msc1` with `msc1_keep_power_in_suspend=y` | So the XM2 would have the M1 Plus's radio standby drain (TEST-HISTORY, November 28 to 29; D320 withdrawn) |
| Storage | The system on squashfs, `/usr/data` on UBI (`mount_ubifs.sh userdata`) | As the M1 Plus |

Of its 24 modules, 7 are the M1 Plus's byte for byte (the card host, the keys and encoder, ADC, I2C, `soc_utils`, the watchdog), 12 are the same drivers built again, and 5 are the XM2's own: the panel, touch, charger and the converter's two.

## 2. What a port would take

In order; each line after the first waits for the one before.

1. **This reading** (done, no flash).
2. **A way back, settled before any flash.** On the M1 Plus the launcher image keeps the stock player at a key held at power-on, and Shanling's own System update takes a stock `update.tar` from the card; the XM2's way is to be read the same way (the launcher's key, the stock updater's model check against `firmware_v20.info`), and the Ingenic X2000's USB boot as a last resort is not known. No changed XM2 image is known to have been flashed. The biggest risk of the port.
3. **Sonix's side:** an XM2 model row (720x720, the AMOLED's brightness through `backlight_amoled`, the BQ25890 and CW2015, the keys and encoder, the fourth key); the CS4308P board read from Shanling's `codec_cs4308p.ko` as the ES9069Q's was from its module, its power, volume, filters and mute through `/dev/shanling_dac`, and S/PDIF if it is wanted. A Sonix branch for it, at the user's word. About 1 to 3 days.
4. **Oasis's side:** a device row; touch through `atmel_mxt`; the fourth button; and a square layout at 720x720, which Oasis has not had (every layout is portrait, 480 to 240 wide): design work with the user's decisions in it, several days.
5. **A launcher image** for the XM2, made from this V1.2 as the M1 Plus's L3 was from its V2.1: Oasis started from the card at power-on, with its own `adbd`. A flash, at the user's word, and only once step 2 has its answer.

About as much as the M1 Plus's port (two to three weeks of sessions, October 27 to November 14), and the square layout besides.
