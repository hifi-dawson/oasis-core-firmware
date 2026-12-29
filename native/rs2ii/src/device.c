/* The player Oasis is running on (device.h). */
#include "device.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef OASIS_SONIX
#include "src/system/device/sysinfo.h"
#endif

static const OasisDevice DEVICES[] = {
    /* Its panel reports exactly the screen (TEST-HISTORY). */
    {"HiBy RS2 II", "RS2 II", "sitronix_ts_i2c", 479, 799, 0, 0, true, true, false, true, true, false, true, 800, "settings",
     480, 480, 0, NULL, .balanced_lineout = true, .pd_driver = "typec_fusb302/0-0022", .hiby_os = true,
     .second_host = "mmc0:", .charge_wall_ma = 2000, .charge_by_heat = true},
    /* Read on the user's unit, November 5, 2026: Hynitron's CST8xx driver, event1. It says 720x1280,
     * but its positions are screen pixels: scaled from 720x1280, every touch landed short of the
     * finger, toward the top left, and SonixOS calibrates it to the screen (its main.c). */
    /* Its keys, read in the first session: volume up and down, play, and next; no previous, no Fn. */
    /* Its 3.0" screen has the RS2 II's 480x800 in less room, about 311 pixels to the inch against 263:
     * the same controls are 15% smaller under the finger. Larger controls starts on here and on the RS2 II,
     * where the user tried it and kept it (D145). */
    /* Its backlight at the top level, the pin held high rather than pulsed, can stay dark after a
     * screen off and on, its boot logo or its charging screen (D165). Broadcom Wi-Fi and Bluetooth (D138). */
    /* Its status light is two PWM LEDs, no RGB controller: red on PC01 and blue on PC02, 0..100, as SonixOS 1.3.0's
     * image loads leds_pwm_add (D279). Read from the image; the nodes seen on the user's unit, November 19, 2026. */
    /* Its USB controller is the AP80 Pro Max's dwc2 13500000.otg_new, host only with no gadget bound, so ADB's comes off
     * while the port is quiet, for a USB DAC (D319, as D317). */
    {"HiBy R1", "R1", "hyn_ts", 720, 1280, 479, 799, false, false, true, true, true, true, false, 800, "settings-r1",
     480, 480, 0, NULL, .status_light = STATUS_LIGHT_RED_BLUE, .usb_out_frees_gadget = true, .hiby_os = true,
     .charge_wall_ma = 1000},
    /* Read on the user's unit, November 9, 2026 (D171): a 480x720 screen, the same 16-bit framebuffer with
     * its second page below; Goodix's gt9xx, "goodix-ts", reporting positions only as multi-touch. Keys:
     * power 116 and the lower skip key 165 on GPIOs, play 164, volume down 114, volume up 115 and the
     * upper skip key 163 on the ADC line; the skip keys the other way round, as Sonix and HiBy have them.
     * Its panel says 0..480 by 0..720 and reports screen pixels, calibrated to the screen as SonixOS does.
     * Dual CS43198, Broadcom Wi-Fi and Bluetooth. Its backlight is the R1's pwm_backlight at 101 levels,
     * kept off its top level the same way until it is known not to need it. */
    {"HiBy R3 Pro II", "R3 Pro II", "goodix-ts", 480, 720, 479, 719, false, true, true, true, true, true, true, 720, "settings-r3proii",
     480, 480, 0, NULL, .balanced_lineout = true, .hiby_os = true, .charge_by_level = true},
    /* Read from Hidizs' stock image 1.2 (ap80max.upt), November 9, 2026 (D175, docs/AP80-PORT.md), and on the user's
     * unit, November 10 (D177): a 360x640 screen on an ST7701S whose driver sets 480x640, 16 bits, two pages; HiBy draws
     * its 360 at columns 60..419 of each 480 line, so that is where the glass is. Hynitron's cst8xx_touch, "hyn_ts" as
     * on the R1, and like the R1's it says 720x1280 but reports screen pixels: corner taps landed from 39,20 to 342,614.
     * Keys: power 116 and the button marked Previous (163, KEY_NEXTSONG, GPIO PC28) on GPIOs, play 164 and the button
     * marked Next (165, KEY_PREVIOUSSONG, 1650 mV) on the ADC line: the skip keys the other way round, as on the RS2 II
     * and R3 Pro II, the same in three tries. The volume a ring as on the RS2 II ("sa-ring-keys"): up 106, down 105.
     * Broadcom Wi-Fi and Bluetooth (CYW43438). The R1's pwm_backlight at 101 levels, kept off its top the same way until
     * known not to need it. */
    {"Hidizs AP80 Pro Max", "AP80 Pro Max", "hyn_ts", 720, 1280, 359, 639, false, true, false, true, true, true, true, 640,
     "settings-ap80max", 360, 480, 60, "AP80 PRO MAX", .no_boot_logo = true, .usb_out_frees_gadget = true,
     .hiby_os = true, .wifi_rests_receiving = true, .charge_wall_ma = 1000},
    /* Read on the user's unit, October 27 and 28, 2026, under the L1 and L2 launcher images (Sonix's M1PLUS.md), D200:
     * a 3.2" 320x480 panel on jzfb at 32 bits (XRGB8888), two pages. Goodix's gt9xx as "Goodix-CTP", which sends
     * positions as ABS_X and ABS_Y and the finger as ABS_PRESSURE alone, no BTN_TOUCH (session.c reads it so); its range
     * taken as it says until corner taps say otherwise. Keys on md-gpio-keys: power 116 (the wheel's push), play 164,
     * next 163, previous 165, as their codes say until a unit says otherwise; the wheel on md-rotary-knob as volume up
     * 115 and down 114 a detent, a wheel rather than two buttons. ES9069Q behind a Gowin FPGA, through Sonix's
     * es9069q.c. Realtek RTL8733BS Wi-Fi and Bluetooth, which Sonix brings up itself on Shanling's wpa_supplicant
     * (D212) and Shanling's rtk_hciattach, BlueZ and bluealsa (D213); their tiles in the pull-down at first since D305,
     * and once on settings from before it (version 12). Its
     * backlight is a PWM channel Sonix's pwmbacklight.c drives, no backlight class. At about 180 pixels to the inch
     * its controls are already large under the finger: Larger controls off at first. The card at /mnt/mmc. Its status
     * light a KTD2026 through Shanling's led_ktd2026.ko, one colour Oasis writes itself (D305). */
    {"Shanling M1 Plus", "M1 Plus", "Goodix-CTP", 0, 0, 0, 0, false, true, false, false, false, true, false, 480,
     "settings-m1plus", 320, 320, 0, NULL, "/mnt/mmc", "mmc4:", 32, true, true, .no_dac_mode = true, .no_boot_logo = true,
     .oasis_on_card = true, .radio_tiles_from = 12, .status_light = STATUS_LIGHT_RGB, .converter_on_while_asleep = true,
     .battery_from_voltage = true, .balanced_lineout = true, .digital_out = true},
    /* Read on the user's unit, November 17, 2026 (D275, docs/F28-PORT.md): the older HiBy OS on the X1000, which names
     * itself in /usr/resource/model_info.ini ("<model>F28</model>") and has neither SonixOS nor config.json. A 320x480
     * ST7796S on the X1000's smart-LCD controller, jzfb at 32 bits (XRGB8888, red at 16), the M1 Plus's size; the driver
     * keeps two pages' memory but shows one, and the panel keeps its own picture until a pan sends it a frame (D276).
     * The driver says XRGB8888, but the controller sends the panel each pixel's low 16 bits as RGB565, which is how
     * HiBy fills it: XRGB8888 there came out as wrong colours on the user's unit (D276).
     * Hynitron's cst3xx as "cst3xxx", single touch with BTN_TOUCH, 0..320 by 0..480 as the screen. Keys on gpio-keys: power 116, play 164, next 163 (PB28), previous 165 (PC24, the loader's recovery key),
     * named as their codes; the volume a wheel on "sa-ring-keys", 105 and 106 as the AP80 Pro Max's. ES9018K2M, the
     * AXP2101 and a CW2015 gauge; Broadcom Wi-Fi and Bluetooth, no radio tiles at first. Its pixels are the M1 Plus's
     * size: the compact size, Larger controls off. The card at HiBy's /mnt/sd_0, from the slot on mmc0. No DAC mode
     * and no boot logo row until they are tried. Silent at first, the output kept closed (D276); open since Sonix's
     * f28-oasis has its row and its ES9018K2M board (D277), which its build is made against. */
    {"Surfans F28", "F28", "cst3xxx", 0, 0, 0, 0, false, true, false, false, true, false, false, 480, "settings-f28",
     320, 320, 0, "F28", NULL, "mmc0:", 32, true, true, .no_boot_logo = true,
     .output_closed = false, .backlight = "pwm-backlight.0", .key_device = "gpio-keys", .fb_565_in_32 = true,
     .lcd_restart_on_wake = true, .no_wifi = true, .no_charge_controls = true, .dac_output_ms = 150,
     .status_light = STATUS_LIGHT_PLAIN,
     .card_options = "fmask=0022,dmask=0022,iocharset=utf8,namecase=1,errors=remount-ro", .bt_output_only = true,
     .no_lineout = true, .hiby_os = true},
    /* Read from TempoTec's stock image 1.2 (v1.upt), November 17, 2026 (docs/V1-PORT.md), and on the user's unit the same
     * day (D260). A 2" 240x320 ST7789 on an 8-bit 8080 bus: jzfb 240x320 at 60 Hz, 240x640 virtual, 16 bits, stride 480,
     * the glass from column 0. HiBy's config.json names it "V1". Hynitron's cst8xx_touch, "hyn_ts" as on the R1 and AP80,
     * and like theirs it says 0..720 by 0..1280 but reports screen pixels: the user's corner taps landed from 8,36 to
     * 203,290. Keys: power 116 and 165 on GPIOs (165 on PC28), play 164, 163 (2200 mV), volume up 115 (1750 mV) and down
     * 114 on the ADC line; the button marked Previous sends 163 and the one marked Next 165, so the skip keys are the
     * R3 Pro II's way round. One CS43198 at I2C 3-0030 behind HiBy's HBC3000 (the R3 Pro II's path), 3.5 and 4.4 mm;
     * Broadcom CYW43438 (AP6212A) Wi-Fi and Bluetooth on BlueZ; the R1's pwm_backlight at 101 levels. Pocket (D257). */
    {"TempoTec Variations V1", "V1", "hyn_ts", 720, 1280, 239, 319, false, true, true, false, true, true, true, 320,
     "settings-v1", 240, 240, 0, "V1", NULL, NULL, 0, true, false, .no_boot_logo = true, .pocket = true, .hiby_os = true,
     .charge_wall_ma = 1000},
};

const char *oasis_card_root(void) { return oasis_device()->card ? oasis_device()->card : "/mnt/sd_0"; }
const char *oasis_card_host(void) { return oasis_device()->card_host ? oasis_device()->card_host : "mmc1:"; }
int oasis_fb_bpp(void) { return oasis_device()->fb_bpp ? oasis_device()->fb_bpp : 16; }
const char *oasis_backlight_dir(void) {
    static char dir[80];
    snprintf(dir, sizeof(dir), "/sys/class/backlight/%s/",
             oasis_device()->backlight ? oasis_device()->backlight : "backlight_pwm0");
    return dir;
}

/* The file's first 2 KB, or "" when it is missing. */
static const char *read_head(const char *path, char *text, size_t size) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return "";
    size_t n = fread(text, 1, size - 1, f);
    fclose(f);
    text[n] = 0;
    return text;
}

/* What the stock firmware calls the player, case and all, or "" when it says nothing, as on the PC: the "device" in
 * HiBy's own config.json ("AP80 PRO MAX"), or on the older HiBy OS, which has none, the <model> in its model_info.ini
 * ("F28", D275). */
static const char *stock_config_name(void) {
    static char name[48];
    char text[2048];
    const char *p = strstr(read_head("/usr/resource/config.json", text, sizeof(text)), "\"device\"");
    const char *end = NULL;
    if (p && (p = strchr(p + 8, ':')) && (p = strchr(p, '"')))
        end = strchr(++p, '"');
    if (!end && (p = strstr(read_head("/usr/resource/model_info.ini", text, sizeof(text)), "<model>")))
        end = strstr(p += 7, "</model>");
    if (!end || end - p >= (int)sizeof(name))
        return "";
    memcpy(name, p, (size_t)(end - p));
    name[end - p] = 0;
    return name;
}

static const OasisDevice *chosen;
static const char *test_name;
void oasis_device_choose(const char *name) {
    test_name = name;
    chosen = NULL;
}
const OasisDevice *oasis_device(void) {
    if (chosen)
        return chosen;
    const char *name = test_name;
#ifdef OASIS_SONIX
    if (!name) {
        sysinfo_load();
        name = sysinfo_device_name();
    }
#else
    if (!name)
        name = getenv("OASIS_DEVICE"); /* the demo build only: to look at another player's pages on the PC */
#endif
    chosen = NULL;
    for (size_t i = 0; name && i < sizeof(DEVICES) / sizeof(DEVICES[0]); i++)
        if (!strcmp(name, DEVICES[i].device_name) || !strcmp(name, DEVICES[i].product))
            chosen = &DEVICES[i];
    /* No SonixOS to say (D175): what the stock firmware calls itself, for a row that knows that name. Never on a
     * player Sonix names, nor in the checks, which choose by name. */
    if (!chosen && !test_name) {
        const char *stock = stock_config_name();
        for (size_t i = 0; stock[0] && i < sizeof(DEVICES) / sizeof(DEVICES[0]); i++)
            if (DEVICES[i].stock_name && !strcasecmp(stock, DEVICES[i].stock_name))
                chosen = &DEVICES[i];
    }
    if (!chosen)
        chosen = &DEVICES[0];
    return chosen;
}

static char touch_node[32];
const char *oasis_touch_node(void) { return touch_node[0] ? touch_node : NULL; }
void oasis_touch_node_set(const char *node) { snprintf(touch_node, sizeof(touch_node), "%s", node ? node : ""); }
