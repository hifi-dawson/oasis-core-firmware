#ifndef PANEL_H
#define PANEL_H

#include <stdbool.h>

// Who owns the touchscreen.
//
// Declared here, defined in main.c -- that is where touch is opened -- with an
// empty version for the host build. Same shape as display_rotation_supported()
// and friends in power.h, which live there for the same reason (and
// display_get_rotated() is what a caller reading the panel itself needs:
// rotation has to be applied by hand, or the controls come out upside down).
//
// They were written for the Game Boy emulator, which took the panel from LVGL
// to read multitouch itself, and outlived it: the button threads still use
// panel_touch_device() to leave the panel's node alone, and anything that
// wants the raw panel again has panel_touch_enable() to take it.

// Switches LVGL's touch indev on and off. Off, LVGL does not read the node and
// moves nothing: the panel is free.
void panel_touch_enable(bool enabled);

// The evdev node LVGL's indev opened: the one that reports itself as a touch
// panel, or event1 and then event0 when none does. NULL when there is no touch
// device.
const char *panel_touch_device(void);

#endif /* PANEL_H */
