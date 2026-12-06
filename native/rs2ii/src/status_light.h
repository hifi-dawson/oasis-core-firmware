/* The status light (D54, D279), of the kind a player's row in device.h names: whether Oasis can drive it, and how it
 * stands before a session, for the guardian to put back. Sonix's led.c lights it and finds the same nodes itself:
 * the SGM31324's pattern number on the RS2 II, the R1's red trigger and blue brightness. Nothing here writes. */
#ifndef OASIS_STATUS_LIGHT_H
#define OASIS_STATUS_LIGHT_H
#include <stdbool.h>

#define STATUS_LIGHT_PATTERN_NODE "/sys/class/leds/sgm31324-leds/led_pattern"
#define STATUS_LIGHT_RED_TRIGGER "/sys/class/leds/red/trigger"
#define STATUS_LIGHT_RED_BRIGHTNESS "/sys/class/leds/red/brightness"
#define STATUS_LIGHT_BLUE_BRIGHTNESS "/sys/class/leds/blue/brightness"
#define STATUS_LIGHT_PLAIN_NODE "/sys/class/leds/pwr_led/brightness" /* the F28's (D273) */
/* The M1 Plus's KTD2026 (D305), through Shanling's led_ktd2026.ko, which its firmware loads at every start: one colour,
 * 0xRRGGBB written as a decimal number, as the stock player's config_atmosphere_light writes it, and read back as
 * "red[r]green[g]blue[b]". */
#define STATUS_LIGHT_RGB_NODE "/sys/class/led_ktd2026/led_config_rgb"
/* Its colours, at the stock player's own levels (its reset_atmosphereled_rgb): blue 13 lit, red 17 while a charge goes
 * in. */
#define STATUS_LIGHT_RGB_LIT 13
#define STATUS_LIGHT_RGB_CHARGING (17 << 16)
#define STATUS_LIGHT_STEPS 3

/* A file and what it held, newline ended, as the guardian writes it back; name says which, for the log. */
typedef struct {
    const char *path, *name;
    char value[24];
} StatusLightStep;

/* Whether the light of this kind is there and can be written: the row in Settings, Power. */
bool status_light_drivable(int kind);
/* How it stands now, as the writes that bring it back, in order; their count, 0 when nothing could be read. The
 * pattern's number; or the red's trigger, its brightness after it only when it has no trigger and is lit, and the
 * blue's brightness. */
int status_light_saved(int kind, StatusLightStep steps[STATUS_LIGHT_STEPS]);
/* Lit or dark from the setting (LED_* in model.h) and the screen: on; off while the screen is dark; off. */
bool status_light_lit(int mode, bool screen_off);
/* The M1 Plus's colour from the setting, the screen and the charge (0 no cable, 1 full or held, 2 going in, below 0 not
 * known yet): a charge's red whatever the setting, as the HiBys show it; else the blue while lit; else 0, dark. */
int status_light_rgb(int mode, bool screen_off, int charge);

#endif
