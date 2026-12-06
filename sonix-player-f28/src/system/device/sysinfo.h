#ifndef SYSINFO_H
#define SYSINFO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// What the information page has to show: the two version numbers, and how much
// space is left on the card.

// ---------------------------------------------------------------------------
// versions
// ---------------------------------------------------------------------------
//
// Not compiled into the binary but read from /usr/resource/sonix/components/system-info.json, a
// text file next to the language directory:
//
//     {
//         "device-name": "HiBy R3 Pro II",
//         "dac-info": "Dual Cirrus Logic CS43198",
//         "OS_version": "1.0",
//         "Build_version": "182",
//         "ota-repo": "Jepl4r/sonix-player"
//     }
//
// This way updating the build number does not mean rebuilding, and whoever
// assembles a firmware image can write it from the build script. A missing or
// unreadable file is not an error: the entries show a dash.
//
// "device-name" is what tells one player from another. The firmware packer
// writes a different one into each image, and it is the whole of what this
// binary knows about which machine it woke up on -- see sysinfo_model(). On a
// player with no Sonix image (HiBy OS as its maker ships it, the system layer
// running inside another program), HiBy's own config.json names it instead,
// through a row's stock_name.

// Rereads the file. Called once at startup; the functions below do not touch
// the disk.
void sysinfo_load(void);

// "" when the file is missing or does not carry the key.
const char *sysinfo_os_version(void);
const char *sysinfo_build_version(void);

// The name of the player, verbatim from the file: "HiBy R3 Pro II", "HiBy R1".
// "" when the file does not say.
const char *sysinfo_device_name(void);

// The converter, verbatim from the file, for the information page to print.
// The player never decides anything by it.
const char *sysinfo_dac_info(void);

// The GitHub repository the update from the internet looks in, "owner/name",
// verbatim from the file (ota.h). "" when the file does not say.
const char *sysinfo_ota_repo(void);

// ---------------------------------------------------------------------------
// the models, and what differs between them
// ---------------------------------------------------------------------------
//
// One table, keyed on device-name.
//
// The panel is written here rather than read from the framebuffer: the pages
// subtract from screen_height in unsigned arithmetic, and LVGL's fbdev driver
// reports 800x480 until its file is set. The framebuffer size only picks a row
// of this table, by exact match, when the name is missing (panel_size() in
// main.c).
typedef struct {
	const char *name;		 // as written in system-info.json
	int panel_width;		 // the panel, on the device and on the simulator alike
	int panel_height;
	const char *update_stem; // "<stem>.upt" is the update file this player accepts
	const char *serial_prefix; // what the number on the box starts with
	bool pmic_charger;		   // charged by the AXP2101 alone, no MP2731 (axpcharge.h)
	bool cs43131;			   // one CS43131, 3.5 mm only, no HBC3000 (alsa-controls.h)
	bool darwin;			   // HM200 FPGA and R2R ladder, NJU72315 volume, no codec (alsa-controls.h)
	bool tap_wake;			   // the touch controller can wake the screen (power.h)
	bool one_flank;			   // every button on the right flank (remap.c)
	bool media_keys_swapped;   // KEY_NEXTSONG is the upper skip key, not next (system.c)
	bool volume_wheel;		   // the volume is the "sa-ring-keys" encoder, not two keys (system.c)
	bool no_wireless;		   // no Wi-Fi and no Bluetooth: the main menu shows neither (main_menu.c)
	const char *second_slot_host; // the MMC host of a second card slot ("mmc0"), NULL with one slot
	bool fn_key;				  // a shortcut key the kernel reports as KEY_FN (keymap.h, system.c)
	bool flank_knob;			  // every button on the right flank under a volume knob (remap.c)
	bool es9219;				  // one ES9219C codec, its own volume; no DRE, NOS or line-out flag (alsa-controls.h)
	bool es9018k2m;				  // the Surfans F28's ES9018K2M: the ES9219 board's rules, its own filter
								  // control and no DoP: DSD always as PCM (alsa-controls.h)
	// The "device" HiBy's own /usr/resource/config.json gives a player that runs HiBy OS as its maker
	// ships it, with no system-info.json beside it: sysinfo_load() then takes this row's name. On the
	// older HiBy OS, which has no config.json, the <model> in /usr/resource/model_info.ini (the F28's).
	// NULL where only Sonix names the player.
	const char *stock_name;
	const char *sd_root;		  // where the firmware itself mounts the card ("/mnt/mmc"), NULL
								  // where the player mounts it under HiBy's names (system.c)
	bool es9069q;				  // Shanling's ES9069Q behind /dev/shanling_dac (alsa-controls.h)
	bool boot_marker;			  // HiBy's boot script reads a theme marker from the OTA partition,
								  // /dev/mtd5 at 0x20000, and the player keeps it current (bootlogo.c).
								  // False where mtd5 is something else: the M1 Plus's is "userid".
	const char *pmic_bus;		  // the I2C bus the AXP2101 answers on ("/dev/i2c-6"), NULL for
								  // HiBy's /dev/i2c-0 (axpcharge.c)
	const char *backlight_pwm;	  // the pin of a backlight driven through /dev/jz_pwm ("PC00"),
								  // NULL where the kernel has a backlight class (pwmbacklight.h)
	const char *jack_pin_balanced; // GPIOs that read 1 with a plug in the 4.4 mm and the 3.5 mm
	const char *jack_pin_single;   // socket ("PB08", "PB09"), NULL where the kernel has a jack
								   // switch class (jackpins.h)
	const char *wifi_conf;		  // where neither sys_server nor HiBy's wifi_on.sh brings Wi-Fi up,
								  // the wpa_supplicant config Sonix starts it on itself, nl80211
								  // ("/usr/data/wpa_supplicant.conf", Shanling's); NULL on the HiBys
								  // (wifi.c)
	bool bt_rtk_h5;				  // Bluetooth as Shanling's firmware runs it: a Realtek controller
								  // attached over H5 by rtk_hciattach on ttyS0 at 115200 (it finds its
								  // own firmware), bluetoothd in /usr/bin, and no rfkill switch of its
								  // own: the M1 Plus's rfkill0 is the Wi-Fi's (bluetooth.c)
	const char *bt_reset_pin;	  // its Bluetooth enable (BT_DIS_N, "PD20"), pulsed low through
								  // Ingenic's /dev/gpio before each attach, as the stock player does:
								  // once its firmware is loaded the controller has left 115200 and
								  // answers nothing a new rtk_hciattach says (bluetooth.c)
} sysinfo_model_t;

// The entry for the name in the file, or NULL when the file says nothing or
// names a player this binary does not know. NULL is not a failure to paper
// over: see firmware_update_file_find().
const sysinfo_model_t *sysinfo_model(void);

// The entry whose panel is exactly width x height, or NULL. For sizing the
// interface when system-info.json names no model; not for choosing an update
// file or a serial prefix, which need the name itself.
const sysinfo_model_t *sysinfo_model_by_panel(int width, int height);

// The device serial number: the model's prefix plus the first eight hex digits
// (upper case) of the SoC efuse chip id (/proc/jz/efuse/efuse_chip_id, line
// "CHIP_ID: <32 hex>"). It is exactly the number printed on the box of either
// model (chip id 90a70a42... -> box R3PII90A70A42). "" when the node
// is absent (the host build, or a firmware without the efuse module) or the
// model is unknown. Read once and kept: efuses do not change.
const char *sysinfo_serial_number(void);

// ---------------------------------------------------------------------------
// microSD card
// ---------------------------------------------------------------------------

typedef struct {
	bool present;	 // false when no card is mounted
	uint64_t total;	 // bytes
	uint64_t used;	 // bytes
	uint64_t free;	 // bytes available to this process, not counting reserved
	int used_percent; // 0..100, rounded
} sysinfo_storage_t;

// false when there is no card or it cannot be queried.
bool sysinfo_sd_usage(sysinfo_storage_t *out);

// The second card slot, on the models that have one (second_slot_host): what
// is in it, as a line for the information page -- "Empty", or the card's
// size. The kernel reports a card there whether or not anything mounts it;
// reading it is a later matter. false when the model has no second slot.
bool sysinfo_second_slot(char *out, size_t out_size);

// "12.3 GB", "512 MB", "48 KB". Decimal point rather than comma: it is the same
// string in all five languages and does not pass through tr().
void sysinfo_format_size(uint64_t bytes, char *out, size_t out_size);

#endif /* SYSINFO_H */
