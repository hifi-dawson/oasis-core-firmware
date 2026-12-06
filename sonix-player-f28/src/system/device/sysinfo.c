#include "sysinfo.h"

#include "src/system/core/respath.h"
#include "src/system/core/lang.h"

#include "src/system/device/system.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/statvfs.h>

#define SYSINFO_FILE SONIX_RESOURCE_DIR "/components/system-info.json"
// HiBy's own description of the player, on every HiBy OS image: {"type":"product", "device":"AP80 PRO MAX", ...}.
#ifndef STOCK_CONFIG_FILE /* a test points it elsewhere */
#define STOCK_CONFIG_FILE "/usr/resource/config.json"
#endif
// The older HiBy OS's, where there is no config.json: "<model>F28</model>" among a few other lines (the F28's).
#ifndef STOCK_MODEL_FILE
#define STOCK_MODEL_FILE "/usr/resource/model_info.ini"
#endif

static char os_version[64];
static char build_version[64];
static char device_name[64];
static char dac_info[96];
static char ota_repo[128];

// Every player this binary knows how to be. The R3 Pro II's and the R1's serial
// prefixes are the ones printed on the box.
static const sysinfo_model_t MODELS[] = {
	{
		.name = "HiBy R3 Pro II",
		.panel_width = 480,
		.panel_height = 720,
		.update_stem = "r3proii",
		.serial_prefix = "R3PII",
		.pmic_charger = false,
		.cs43131 = false,
		.tap_wake = true,
		.one_flank = false,
		.media_keys_swapped = true,
		.boot_marker = true,
	},
	{
		.name = "HiBy R1",
		.panel_width = 480,
		.panel_height = 800,
		.update_stem = "r1",
		.serial_prefix = "R1",
		.pmic_charger = true,
		.cs43131 = true,
		.tap_wake = false,
		.one_flank = true,
		.media_keys_swapped = false,
		.boot_marker = true,
	},
	// The RS2 II's serial prefix is a guess at the box, not yet checked against
	// a unit. Its keys are the stock module_driver's: power and previous on
	// GPIOs, play and next on the ADC, and the volume on a wheel.
	{
		.name = "HiBy RS2 II",
		.panel_width = 480,
		.panel_height = 800,
		.update_stem = "rs2ii",
		.serial_prefix = "RS2II",
		.pmic_charger = true,
		.cs43131 = false,
		.darwin = true,
		.tap_wake = false,
		.one_flank = false,
		.media_keys_swapped = false,
		.volume_wheel = true,
		.no_wireless = true,
		.second_slot_host = "mmc0", // the card the player reads is on mmc1
		.fn_key = true,
		.flank_knob = true,
		.boot_marker = true,
	},
	// Shanling M1 Plus (M1PLUS.md): Ingenic X2000, a 3.2" 320x480 panel, an
	// ES9069Q behind a Gowin FPGA, an AXP2101 that is also the charger, buttons
	// on "md-gpio-keys", a volume encoder ("md-rotary-knob") that reports plain
	// volume keys, a Goodix panel. Not a HiBy: no .upt, no serial prefix known,
	// the card is mounted by the firmware at /mnt/mmc.
	{
		.name = "Shanling M1 Plus",
		.panel_width = 320,
		.panel_height = 480,
		.update_stem = "m1plus",
		.serial_prefix = "",
		.pmic_charger = true,
		.cs43131 = false,
		.darwin = false,
		.tap_wake = false,
		.one_flank = false,
		.media_keys_swapped = false,
		.volume_wheel = false,
		.no_wireless = false,
		.second_slot_host = NULL,
		.fn_key = false,
		.flank_knob = false,
		.sd_root = "/mnt/mmc",
		.es9069q = true,
		.boot_marker = false, // mtd5 is "userid" here; the boot script reads no marker
		.pmic_bus = "/dev/i2c-6",
		.backlight_pwm = "PC00", // the stock app's initToolsModule: 10 kHz, 101 levels
		.jack_pin_balanced = "PB08", // the stock app's check_headset_status reads them through /dev/gpio,
		.jack_pin_single = "PB09",   // input + pull_hiz, 1 = plugged (jackpins.h)
		// Realtek's RTL8733BS: its driver keeps wlan0 from boot, and Shanling's own
		// wpa_supplicant 2.9 scans and joins with nl80211 on Shanling's config
		// (wifi_connect.sh). No sys_server and no wifi_on.sh: wifi.c does their work.
		.wifi_conf = "/usr/data/wpa_supplicant.conf",
		// Its Bluetooth: Shanling's rtk_hciattach (H5, ttyS0, 115200), its BlueZ 5.66
		// and bluealsa 4.0.0, its dbus-daemon already running at boot.
		.bt_rtk_h5 = true,
		.bt_reset_pin = "PD20", // "rtl_bt_en", which rtl8733bs.ko holds high from boot
	},
	// The Hidizs AP80 Pro Max, read from Hidizs' stock image 1.2 (ap80max.upt) with no unit yet: HiBy OS
	// under licence on the X1600E, a 360x640 screen (an ST7701S its driver runs at 480x640), one ES9219C
	// codec driver for the two converters, 3.5 mm and 4.4 mm sockets, the AXP2101 charging alone, the
	// volume on a ring as the RS2 II's ("sa-ring-keys", up 106 and down 105 on the user's unit), Broadcom
	// Wi-Fi and Bluetooth, one card slot. On the user's unit, November 10, 2026: the button marked Previous
	// reports KEY_NEXTSONG (GPIO PC28) and the one marked Next KEY_PREVIOUSSONG (1650 mV on the ADC line),
	// as on the R3 Pro II. No SonixOS image exists for it: HiBy's config.json names it. Not known yet: its
	// serial prefix.
	{
		.name = "Hidizs AP80 Pro Max",
		.panel_width = 360,
		.panel_height = 640,
		.update_stem = "ap80max",
		.serial_prefix = "",
		.pmic_charger = true,
		.cs43131 = false,
		.darwin = false,
		.es9219 = true,
		.tap_wake = false,
		.one_flank = false,
		.media_keys_swapped = true,
		.volume_wheel = true,
		.no_wireless = false,
		.second_slot_host = NULL,
		.fn_key = false,
		.flank_knob = false,
		.stock_name = "AP80 PRO MAX",
	},
	// The Surfans F28, read from Surfans' firmware V2.5 and on the user's unit, November 17, 2026 (Oasis Core's
	// F28-PORT.md): the older HiBy OS on the X1000 (Linux 3.10.14), named by the <model> in its
	// model_info.ini, with no config.json. A 320x480 ST7796S on the smart-LCD controller; an ES9018K2M at 0x48
	// on I2C bus 1 behind HiBy's tyin_x1 card; the AXP2101 at 0x34 and a CW2015 gauge on bus 2; the volume a
	// ring ("sa-ring-keys", up 106 and down 105 on the unit); power 116, play 164, next 163 and previous 165 on
	// gpio-keys, as named; a headset and a balance jack switch and S/PDIF beside them (sa_spdif); Broadcom
	// AP6212A radios on HiBy's scripts; one card slot, on mmc0. Its update is update.upt in a format of its
	// own (an ISO with update.txt), which firmware.c does not read: no stem. Not known: a serial prefix.
	{
		.name = "Surfans F28",
		.panel_width = 320,
		.panel_height = 480,
		.update_stem = NULL,
		.serial_prefix = "",
		.pmic_charger = true,
		.cs43131 = false,
		.darwin = false,
		.es9219 = false,
		.es9018k2m = true,
		.tap_wake = false,
		.one_flank = false,
		.media_keys_swapped = false,
		.volume_wheel = true,
		.no_wireless = false,
		.second_slot_host = NULL,
		.fn_key = false,
		.flank_knob = false,
		.stock_name = "F28",
		.pmic_bus = "/dev/i2c-2",
	},
};

// ---------------------------------------------------------------------------
// the version file
// ---------------------------------------------------------------------------

// Case-insensitive strstr. Needed because the key name is typed by hand by
// whoever assembles the firmware image, and "os_version" instead of
// "OS_version" would leave the page showing two dashes and no explanation.
// (strcasestr exists but is a GNU extension needing a feature-test macro; ten
// lines cost less.)
static const char *find_nocase(const char *haystack, const char *needle) {
	size_t n = strlen(needle);
	if (n == 0) {
		return haystack;
	}
	for (const char *p = haystack; *p; p++) {
		size_t i = 0;
		while (i < n && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
			i++;
		}
		if (i == n) {
			return p;
		}
	}
	return NULL;
}

// A miniature JSON reader, deliberately so: it looks for "key", then the colon,
// then the string that follows. It handles no numbers, nesting or escape
// sequences, and does not need to -- the file is defined here and holds two
// strings. All it has to do is survive a badly written file: on anything
// unexpected the field stays empty and the page shows a dash.
static bool json_string_field(const char *text, const char *key, char *out, size_t out_size) {
	out[0] = '\0';

	// The key in quotes, so "Build_version" is not matched inside a longer key
	// that contains it.
	char quoted[64];
	if (snprintf(quoted, sizeof(quoted), "\"%s\"", key) >= (int)sizeof(quoted)) {
		return false;
	}

	const char *p = find_nocase(text, quoted);
	if (!p) {
		return false;
	}
	p += strlen(quoted);

	while (*p && isspace((unsigned char)*p)) {
		p++;
	}
	if (*p != ':') {
		return false;
	}
	p++;
	while (*p && isspace((unsigned char)*p)) {
		p++;
	}
	if (*p != '"') {
		return false;
	}
	p++;

	const char *end = strchr(p, '"');
	if (!end) {
		return false;
	}

	size_t len = (size_t)(end - p);
	if (len >= out_size) {
		len = out_size - 1;
	}
	memcpy(out, p, len);
	out[len] = '\0';
	return true;
}

// The <model> in the older HiBy OS's model_info.ini, or false.
static bool model_info_name(char *out, size_t size) {
	FILE *f = fopen(STOCK_MODEL_FILE, "rb");
	if (!f) {
		return false;
	}
	char buf[1024];
	size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = '\0';
	const char *p = strstr(buf, "<model>");
	const char *end = p ? strstr(p + 7, "</model>") : NULL;
	if (!end || (size_t)(end - (p + 7)) >= size || end == p + 7) {
		return false;
	}
	memcpy(out, p + 7, (size_t)(end - (p + 7)));
	out[end - (p + 7)] = '\0';
	return true;
}

// A player with no system-info.json, or one that names none: what HiBy's own config.json calls it, or on the
// older HiBy OS its model_info.ini, for a row that knows that name. The row's name is then the device name, as
// if the file had said it.
static void stock_name_fallback(void) {
	if (device_name[0]) {
		return;
	}
	char stock[64];
	const char *from = STOCK_CONFIG_FILE;
	FILE *f = fopen(STOCK_CONFIG_FILE, "rb");
	bool named = false;
	if (f) {
		char buf[2048];
		size_t n = fread(buf, 1, sizeof(buf) - 1, f);
		fclose(f);
		buf[n] = '\0';
		named = json_string_field(buf, "device", stock, sizeof(stock));
	}
	if (!named) {
		from = STOCK_MODEL_FILE;
		named = model_info_name(stock, sizeof(stock));
	}
	if (!named) {
		return;
	}
	for (size_t i = 0; i < sizeof(MODELS) / sizeof(MODELS[0]); i++) {
		if (MODELS[i].stock_name && strcasecmp(stock, MODELS[i].stock_name) == 0) {
			snprintf(device_name, sizeof(device_name), "%s", MODELS[i].name);
			printf("sysinfo: no device-name; %s calls it '%s': %s\n", from, stock, device_name);
			return;
		}
	}
}

void sysinfo_load(void) {
	os_version[0] = '\0';
	build_version[0] = '\0';
	device_name[0] = '\0';
	dac_info[0] = '\0';
	ota_repo[0] = '\0';

	FILE *f = fopen(SYSINFO_FILE, "rb");
	if (!f) {
		printf("sysinfo: %s missing, versions not available\n", SYSINFO_FILE);
		stock_name_fallback();
		return;
	}

	// The file is a handful of lines; anything longer is not the expected file
	// and gets truncated without ceremony.
	char buf[1024];
	size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = '\0';

	// The names the file uses, matched case-insensitively by find_nocase.
	json_string_field(buf, "OS_version", os_version, sizeof(os_version));
	json_string_field(buf, "Build_version", build_version, sizeof(build_version));
	json_string_field(buf, "device-name", device_name, sizeof(device_name));
	json_string_field(buf, "dac-info", dac_info, sizeof(dac_info));
	json_string_field(buf, "ota-repo", ota_repo, sizeof(ota_repo));
	stock_name_fallback();

	const sysinfo_model_t *model = sysinfo_model();
	printf("sysinfo: device '%s' (%s), system '%s', build '%s'\n", device_name,
		   model ? "known" : "NOT a model this build knows", os_version, build_version);
}

const char *sysinfo_os_version(void) { return os_version; }
const char *sysinfo_build_version(void) { return build_version; }
const char *sysinfo_device_name(void) { return device_name; }
const char *sysinfo_dac_info(void) { return dac_info; }
const char *sysinfo_ota_repo(void) { return ota_repo; }

// Matched without regard to case or to the spelling of "HiBy": the name is
// typed by hand into a text file, and "Hiby R1" is the same player as
// "HiBy R1".
const sysinfo_model_t *sysinfo_model(void) {
	if (!device_name[0]) {
		return NULL;
	}
	for (size_t i = 0; i < sizeof(MODELS) / sizeof(MODELS[0]); i++) {
		if (strcasecmp(device_name, MODELS[i].name) == 0) {
			return &MODELS[i];
		}
	}
	return NULL;
}

const sysinfo_model_t *sysinfo_model_by_panel(int width, int height) {
	for (size_t i = 0; i < sizeof(MODELS) / sizeof(MODELS[0]); i++) {
		if (MODELS[i].panel_width == width && MODELS[i].panel_height == height) {
			return &MODELS[i];
		}
	}
	return NULL;
}

// ---------------------------------------------------------------------------
// space on the card
// ---------------------------------------------------------------------------

bool sysinfo_sd_usage(sysinfo_storage_t *out) {
	if (!out) {
		return false;
	}
	memset(out, 0, sizeof(*out));

	const char *root = storage_sd_root();
	if (!root) {
		return false;
	}

	struct statvfs st;
	if (statvfs(root, &st) != 0) {
		return false;
	}

	// f_frsize is the block size f_blocks is counted in; f_bsize is the
	// preferred I/O size and not the same thing, even though they match on many
	// filesystems. Some leave f_frsize at zero.
	uint64_t unit = st.f_frsize ? (uint64_t)st.f_frsize : (uint64_t)st.f_bsize;
	if (unit == 0 || st.f_blocks == 0) {
		return false;
	}

	out->present = true;
	out->total = (uint64_t)st.f_blocks * unit;
	// f_bfree counts reserved blocks too, f_bavail only those an ordinary
	// process can really use. For "how much is left" f_bavail is the honest
	// answer; used space is measured against f_bfree, or the figures would not
	// add up to the total.
	out->free = (uint64_t)st.f_bavail * unit;
	out->used = out->total - (uint64_t)st.f_bfree * unit;

	if (out->used > out->total) {
		out->used = out->total;
	}
	out->used_percent = (int)((out->used * 100 + out->total / 2) / out->total);
	if (out->used_percent > 100) {
		out->used_percent = 100;
	}
	return true;
}

void sysinfo_format_size(uint64_t bytes, char *out, size_t out_size) {
	const uint64_t KB = 1024;
	const uint64_t MB = KB * 1024;
	const uint64_t GB = MB * 1024;

	if (bytes >= GB) {
		// One decimal: "58.9 GB" says what is needed, "58.94 GB" does not.
		unsigned long long whole = bytes / GB;
		unsigned long long tenths = ((bytes % GB) * 10) / GB;
		snprintf(out, out_size, "%llu.%llu GB", whole, tenths);
	} else if (bytes >= MB) {
		snprintf(out, out_size, "%llu MB", (unsigned long long)((bytes + MB / 2) / MB));
	} else {
		snprintf(out, out_size, "%llu KB", (unsigned long long)((bytes + KB / 2) / KB));
	}
}

// ---------------------------------------------------------------------------
// serial number
// ---------------------------------------------------------------------------

const char *sysinfo_serial_number(void) {
	// Read once and kept: the efuses are burned at the factory.
	static char serial[24];
	static bool tried;
	if (tried) {
		return serial;
	}
	tried = true;
	serial[0] = '\0';

	const sysinfo_model_t *model = sysinfo_model();
	if (!model) {
		return serial; // no prefix to build it from
	}

	FILE *f = fopen("/proc/jz/efuse/efuse_chip_id", "r");
	if (!f) {
		return serial; // build host, or firmware without the efuse module
	}
	char line[96] = "";
	if (!fgets(line, sizeof(line), f)) {
		fclose(f);
		return serial;
	}
	fclose(f);

	// "CHIP_ID: 90a70a428496c4012f146c0404000001" -- the serial printed on the
	// box is the model's prefix plus the first eight hex digits, uppercased
	// (verified on a real R3 Pro II).
	const char *hex = strchr(line, ':');
	hex = hex ? hex + 1 : line;
	while (*hex == ' ' || *hex == '\t') {
		hex++;
	}

	char id[9];
	int n = 0;
	while (n < 8 && isxdigit((unsigned char)hex[n])) {
		id[n] = (char)toupper((unsigned char)hex[n]);
		n++;
	}
	id[n] = '\0';
	if (n == 8) {
		snprintf(serial, sizeof(serial), "%s%s", model->serial_prefix, id);
	}
	return serial;
}

// ---------------------------------------------------------------------------
// the second card slot
// ---------------------------------------------------------------------------
//
// Presence is the host's child device, /sys/class/mmc_host/<host>/<host>:<rca>,
// which the kernel makes when a card answers and removes when it goes. The
// size is the block device under it, in 512-byte sectors.
bool sysinfo_second_slot(char *out, size_t out_size) {
	if (!out || out_size == 0) {
		return false;
	}
	out[0] = '\0';
	const sysinfo_model_t *model = sysinfo_model();
	if (!model || !model->second_slot_host) {
		return false;
	}

	char host_dir[128];
	snprintf(host_dir, sizeof(host_dir), "/sys/class/mmc_host/%s", model->second_slot_host);
	DIR *dir = opendir(host_dir);
	if (!dir) {
		snprintf(out, out_size, "%s", tr("system_slot_empty"));
		return true;
	}

	char card[128] = "";
	size_t prefix = strlen(model->second_slot_host);
	struct dirent *de;
	while ((de = readdir(dir)) != NULL) {
		if (strncmp(de->d_name, model->second_slot_host, prefix) == 0 && de->d_name[prefix] == ':') {
			snprintf(card, sizeof(card), "%s", de->d_name);
			break;
		}
	}
	closedir(dir);
	if (!card[0]) {
		snprintf(out, out_size, "%s", tr("system_slot_empty"));
		return true;
	}

	// The block device's name is not fixed, so its folder is listed.
	char block_dir[256];
	snprintf(block_dir, sizeof(block_dir), "%s/%s/block", host_dir, card);
	uint64_t bytes = 0;
	DIR *blocks = opendir(block_dir);
	if (blocks) {
		while ((de = readdir(blocks)) != NULL) {
			if (de->d_name[0] == '.') {
				continue;
			}
			char size_path[384];
			snprintf(size_path, sizeof(size_path), "%s/%s/size", block_dir, de->d_name);
			FILE *f = fopen(size_path, "r");
			unsigned long long sectors = 0;
			if (f) {
				if (fscanf(f, "%llu", &sectors) != 1) {
					sectors = 0;
				}
				fclose(f);
			}
			bytes = (uint64_t)sectors * 512;
			break;
		}
		closedir(blocks);
	}
	if (bytes) {
		sysinfo_format_size(bytes, out, out_size);
	} else {
		snprintf(out, out_size, "%s", tr("system_slot_card"));
	}
	return true;
}
