/* The player Oasis is running on: what tells one HiBy player from another where
 * Sonix's model table (src/system/device/sysinfo.h) says nothing. One row per
 * player, chosen by the "device-name" in system-info.json, as Sonix chooses
 * its own. The RS2 II's row is the default: the demo build has no such file. */
#ifndef OASIS_DEVICE_H
#define OASIS_DEVICE_H
#include <stdbool.h>

typedef struct {
    const char *device_name; /* as system-info.json writes it: "HiBy RS2 II" */
    const char *product;     /* the name without the maker's: "RS2 II", for USB and for words */
    const char *touch;       /* the touch panel's input name (EVIOCGNAME) */
    /* The range the panel's driver says it has, refused if it says otherwise; 0 takes whatever it
     * says, for a panel not yet measured. */
    int touch_max_x, touch_max_y;
    /* The range its positions really come in, where that is not what it says: the R1's says 720x1280
     * and reports screen pixels. 0 for the range it says. */
    int touch_real_x, touch_real_y;
    bool fn_slider;      /* the RS2 II's Fn slider */
    bool prev_button;    /* a key for previous: the R1 has none */
    bool volume_buttons; /* the volume on two buttons, remappable like the rest, not a wheel */
    bool large_controls; /* Larger controls on at first (D145) */
    /* The backlight's top level never used, one below it at most (D165). At the top the PWM driver
     * stops pulsing and holds the pin high, and after some screen off and on sequences the R1's
     * backlight stays dark at that level until it sees pulses again. */
    bool backlight_pulsed;
    bool radios; /* Wi-Fi and Bluetooth: their tiles in the pull-down at first (D167) */
    /* The skip keys report the other's code: the upper one KEY_NEXTSONG, the lower KEY_PREVIOUSSONG, as
     * under the RS2 II's knob (D71) and on the R3 Pro II (D171). Not the headphone remote. */
    bool skip_keys_swapped;
    int height; /* the screen's height in pixels: 800, 720 on the R3 Pro II (D171), 640 on the AP80 Pro Max (D175) */
    /* Its own copy of the settings in the card's .oasis (D108): "settings" on the RS2 II, where it began, and one of
     * each other player's own, so a card moved between players never brings one's settings to another (D172). */
    const char *settings_dir;
    int width; /* the screen's width in pixels: 480, or 360 on the AP80 Pro Max (D175) */
    /* The framebuffer's line in pixels, and the first of them the glass shows: the screen's own width and 0, except
     * where the panel is driven wider than its glass. The AP80 Pro Max's panel driver sets 480 for a 360-wide screen,
     * so its 360 sit somewhere in a 480 line; where is read on the unit (D175). */
    int fb_width, fb_x;
    /* The name in HiBy's own /usr/resource/config.json ("device"), for a player with no SonixOS to name it in
     * system-info.json: the AP80 Pro Max runs HiBy OS as Hidizs ships it. On the older HiBy OS, with no config.json,
     * the <model> in /usr/resource/model_info.ini: the Surfans F28 (D275). NULL where only Sonix names it. */
    const char *stock_name;
    /* Where the card is mounted, and the MMC host its slot hangs from: NULL for HiBy's /mnt/sd_0 on mmc1. The Shanling
     * M1 Plus's firmware mounts its card itself at /mnt/mmc, from the slot on mmc4 (mmc3 is its Wi-Fi), D200. */
    const char *card, *card_host;
    /* The framebuffer's bits per pixel: 0 for the HiBys' 16 (RGB565), 32 on the M1 Plus (XRGB8888). Oasis draws in
     * RGB565 everywhere; the display lease widens each line as it copies it (D200). */
    int fb_bpp;
    /* The compact size (D204): type and the page's frame a step smaller, for a screen whose pixels are larger than
     * the RS2 II's, where its sizes looked too big. On the M1 Plus; off on the HiBys. */
    bool compact;
    /* A panel that keeps its own picture and is sent each frame (the M1 Plus's): powered up, it shows noise until the
     * first frame reaches it, so a wake lights the backlight only once the guardian's next flip has gone (D211). */
    bool panel_keeps_picture;
    /* Line out on the 4.4 mm socket as well as the 3.5 mm one, where the maker's newest firmware offers it (D193, D384):
     * a balance_lineout port in HiBy's output table on the RS2 II, and on the R3 Pro II since HiBy 1.4 b4 (none in 1.4;
     * its driver has the setting in each); Shanling's own switch, which asks nothing of the socket, on the M1 Plus. None
     * on the AP80 Pro Max and the V1; the R1 has no 4.4 mm socket. Last in the row, set by name: the rows give the
     * fields before it in order. */
    bool balanced_lineout;
    /* No line out at all, said when it is asked for (D384): the F28, whose output table has headset, balance and spdif
     * alone. HiBy's for the R1 has none either, but Oasis has it there at the user's word (D193). Set by name. */
    bool no_lineout;
    /* The 3.5 mm socket gives coaxial S/PDIF too, in place of the headphones' sound, when Digital output is on (D494):
     * the M1 Plus, by Shanling's own command through Sonix's es9069q.c. Only where the engine drives it; the F28 and
     * the R3 II 2025 have an S/PDIF output that nothing here does. Set by name. */
    bool digital_out;
    /* No DAC mode for a computer: none of its row, tile or Home entry (D226). Sonix's (usbdac.c) makes a second USB
     * gadget with HiBy's uac_sa function; the M1 Plus's kernel takes one gadget at a time and has the standard UAC2
     * instead. Set by name. */
    bool no_dac_mode;
    /* The player's own system is HiBy OS, whoever makes it: HiBy's, Hidizs' AP80 Pro Max, Surfans' F28 (the older HiBy
     * OS), TempoTec's V1. Only these offer MSEB, HiBy's own sound shaping (D346, D347): on a row without it, none of its
     * row, tile, Home entry or page, and off where an older build had it on. Off unless a row says so, so a new player
     * of another system has no MSEB until someone says otherwise. Set by name. */
    bool hiby_os;
    /* No boot logo of the user's own: none of its row or page (D252). Sonix writes the picture and a marker that
     * Sonix's own boot script reads; a player whose image has its maker's boot script shows only that maker's
     * pictures, and Sonix leaves its flash alone there (no boot_marker in its model row). Set by name. */
    bool no_boot_logo;
    /* The output kept closed: nothing opens the sound device or the converter's controls, whatever asks (D276). The
     * Surfans F28's first sessions, until Sonix has a row of its own for its ES9018K2M: Sonix's fallback is the R3 Pro
     * II's path, whose controls share their names with the F28's. Kept by output_gate.c, in the F28's build. Set by
     * name. */
    bool output_closed;
    /* The backlight class's name under /sys/class/backlight: NULL for the HiBys' backlight_pwm0, "pwm-backlight.0" on
     * the F28 (D276). Set by name. */
    const char *backlight;
    /* One input more for the keys, besides the names every player's session tries (session.c's KEY_DEVICES): a name
     * too general to try everywhere, the F28's "gpio-keys" (D276). NULL for none. Set by name. */
    const char *key_device;
    /* The 32-bit framebuffer carries RGB565 in each pixel's low half, nothing above it, though its driver says
     * XRGB8888: the F28's, whose smart-LCD controller sends the panel the low 16 bits (D276). Set by name. */
    bool fb_565_in_32;
    /* A panel powered down and up again gets no more frames until its mode is set again: the F28's smart-LCD
     * controller, whose pans go on answering yes while nothing is sent (D264). Set by name. */
    bool lcd_restart_on_wake;
    /* Bluetooth and no Wi-Fi offered, whatever the radio chip could do: the F28 (D271). No Wi-Fi page, tile or service
     * rides on it. Set by name. */
    bool no_wifi;
    /* No charge limit or charge current to offer, though Sonix's row says the PMIC is its: the F28 has no /dev/i2c-* for
     * Oasis to reach it by (D271). Set by name. */
    bool no_charge_controls;
    /* DAC mode's output buffer in ms, where the player's one slow core needs more than the usual 40: 0 for the usual. A
     * computer's player sending small exclusive buffers ran the F28's 40 ms dry, heard as pops (D298). Set by name. */
    int dac_output_ms;
    /* The options the firmware's own mount gives an exFAT card, for Oasis's mount of it after the card has been away:
     * without them the same card could read back with other names than the library holds (D273). NULL for none. Set by
     * name. */
    const char *card_options;
    /* Bluetooth as a way out for the sound and nothing more: no "Receive from a phone" and no "Shared volume". The F28's
     * BlueZ 4 (Sonix's btstack_bz4.c, D278) has neither a sink role here nor a level to share. Set by name. */
    bool bt_output_only;
    /* Pocket (D257): the pages that carry the player laid out for a 240x320 screen rather than stepped down from 320, on
     * the TempoTec Variations V1. Its other pages take the compact size (D204) and Pocket's frame. Set by name. */
    bool pocket;
    /* The Type-C controller's I2C driver and device, "typec_fusb302/0-0022" on the RS2 II: taken off while a computer
     * resets the port by PD again and again, and put back once the cable is out (D272). NULL leaves the port's driver
     * alone. Set by name. */
    const char *pd_driver;
    /* The status light Oasis drives (D54, D279), through Sonix's led.c, where the kernel has its nodes: the SGM31324's
     * pattern node, the RS2 II's RGB light and the default, or the R1's two PWM LEDs, red and blue (leds_pwm_add).
     * Settings shows its row only where those nodes can be written (status_light.h). Set by name. */
    int status_light;
    /* Oasis runs from the card (the Shanling M1 Plus, D216): its launcher starts the card's oasis/ folder first, so
     * Format card is refused there (D292) unless the image has an Oasis to start after it (D333). Set by name. */
    bool oasis_on_card;
    /* The settings' version from which the row has its radios' tiles (ui.c player_defaults): 9 when 0 (D167); 12 on the
     * M1 Plus, whose row had none until D305, so settings from before get them once. Set by name. */
    int radio_tiles_from;
    /* Its USB controller becomes the host end of the cable only with no gadget bound to it: ADB's is taken off while the
     * port is quiet, for a USB DAC or USB-C headphones to be seen (usb_release.h). The AP80 Pro Max (D317) and the R1
     * (D319). Set by name. */
    bool usb_out_frees_gadget;
    /* The converter board left powered through a sleep, only muted, instead of Sonix's park, which powers the M1 Plus's
     * ES9069Q board down (D316): the M1 Plus froze within a few wakes with that power cycle and the panel blanked
     * together, and ran 399 sleeps clean with the board kept up (D350). Set by name. */
    bool converter_on_while_asleep;
    /* The battery's level worked out from its voltage, not taken from the gauge (battery_voltage.h): the M1 Plus's
     * AXP2101 charges to 4.35 V but its gauge says full from about 4.2 V, so it read 100 % through a night off the
     * cable (D365). Set by name. */
    bool battery_from_voltage;
    /* A second card slot whose card is read as music beside the first's (D411): the MMC host it hangs from, NULL with
     * one slot. Format card and Check card never look at it. Set by name. */
    const char *second_host;
    /* Wi-Fi off while a phone plays here over Bluetooth, and back as the receiver closes (wifi_rest.h, D420): the AP80
     * Pro Max, whose one chip and aerial has both, measured on the user's unit. The other players with both radios have
     * not been measured. Set by name. */
    bool wifi_rests_receiving;
    /* What HiBy's own player app has a wall charger put into the battery, in mA, on a player HiBy's axp2101.ko charges:
     * 2000 on the RS2 II, 1000 on the R1, AP80 Pro Max and V1, read from each stock hiby_player (D464). The driver
     * itself starts at 700 and takes 500 from the cable, and leaves the rest to that app, whose place Oasis has
     * (charger.h). 0 leaves the driver's settings alone. Set by name. */
    int charge_wall_ma;
    /* That app slows the charge from 40 degrees and stops it from 50: the RS2 II's alone. The R1's reads the
     * temperature only for a warning on the screen, and the AP80 Pro Max's and V1's never read it. Set by name. */
    bool charge_by_heat;
    /* What is taken from the cable follows the battery's level and temperature, on the MP2731 of the R3 Pro II, as
     * HiBy's 1.6 has it there (D467, mp2731_charge.h). Set by name. */
    bool charge_by_level;
} OasisDevice;
/* STATUS_LIGHT_PLAIN: one plain LED, on or off by its brightness file, which Oasis writes itself: the F28's pwr_led,
 * as HiBy's own setting drives it (D273). STATUS_LIGHT_RGB: one colour, written by Oasis itself as the stock player
 * writes it: the M1 Plus's KTD2026 through Shanling's led_ktd2026.ko (D305). */
enum { STATUS_LIGHT_PATTERN, STATUS_LIGHT_RED_BLUE, STATUS_LIGHT_PLAIN, STATUS_LIGHT_RGB };

/* The screen's height on the player chosen (device.h's row): what every page is laid out against. */
#define SCREEN_H (oasis_device()->height)
/* Its width, and how much narrower than the 480 every page was first laid out on (D175): 0 on the RS2 II, R1 and
 * R3 Pro II, 120 on the AP80 Pro Max. A place measured from the right edge, or a width that reaches it, gives up
 * WD; one measured from the middle, WD / 2; one from the left, nothing. */
#define SCREEN_W (oasis_device()->width)
/* On Pocket (D257) the page has 12 px either side, not 24: laid out as a page 216 wide (WD 216, not 240) and placed 12 px
 * in (PAGE_X), so the rest of the arithmetic holds. The screen's own width is SCREEN_W, never 480 - WD. */
#define WD (oasis_device()->pocket ? 456 - SCREEN_W : 480 - SCREEN_W)
#define PAGE_X (oasis_device()->pocket ? 12 : 24)
/* How much narrower the screen itself is than 480: WD everywhere but on Pocket, where the page is 24 px wider than WD
 * would make it. For what is placed against the screen's right edge rather than the page's: the bottom bar, the sheets,
 * the heading's buttons and the status line. */
#define SW (480 - SCREEN_W)

const OasisDevice *oasis_device(void);
/* The row's card, its slot's host and its framebuffer's depth, with the HiBys' where the row says nothing (D200). */
const char *oasis_card_root(void);
const char *oasis_card_host(void);
int oasis_fb_bpp(void);
/* The backlight's folder, with its slash: "/sys/class/backlight/backlight_pwm0/" where the row says nothing (D276). */
const char *oasis_backlight_dir(void);
/* For the offscreen tests: another player's row, by its name, NULL for the usual one. */
void oasis_device_choose(const char *name);
/* The touch panel's node once main.c has found it ("/dev/input/event4"), NULL before. */
const char *oasis_touch_node(void);
void oasis_touch_node_set(const char *node);

#endif
