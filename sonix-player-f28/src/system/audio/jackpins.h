#ifndef JACKPINS_H
#define JACKPINS_H

#include <stdbool.h>

// Headphone sockets sensed through two GPIOs, for a player whose kernel
// publishes no jack switch (the M1 Plus: /sys/class/switch is empty and the
// DAC's own status read fails on its I2C bus). The stock app's
// check_headset_status reads PB08 for the 4.4 mm socket and PB09 for the
// 3.5 mm one, a 1 meaning plugged, and lets the balanced socket win
// (M1PLUS.md, "Jacks"). It does so through Ingenic's /dev/gpio driver, the
// same way libhardware2 does: the pin is named by its string ("PB08"), first
// configured as an input with no pull (stock's platform_init: "input",
// "pull_hiz"; the boot default is pull_down, which holds an open socket
// switch at 0 for good), then read. This does the same; the model row names
// the pins (jack_pin_balanced, jack_pin_single).

// Whether the model row names the pins.
bool jackpins_applies(void);

// What is plugged in: 2 for the 4.4 mm socket, 1 for the 3.5 mm one, 0 for
// nothing, -1 when the pins cannot be read.
int jackpins_state(void);

#endif /* JACKPINS_H */
