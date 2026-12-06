/* A pointer for a touch panel whose driver says "finger down" by ABS_PRESSURE alone (D200).
 *
 * The Shanling M1 Plus's Goodix driver ("Goodix-CTP") sends a tap as ABS_X, ABS_Y, ABS_PRESSURE 1, then
 * ABS_PRESSURE 0 at the lift, with no BTN_TOUCH and no multi-touch positions, though it advertises a slot. LVGL's
 * evdev reader takes a press only from BTN_TOUCH or a tracking id, so there every touch would be a move and nothing
 * pressed. This is Sonix's touchpanel.c, read on the unit (M1PLUS.md), over the descriptor Oasis already has rather
 * than one of its own: a lease grabs the inputs it is given, and a second client on the same node would then hear
 * nothing. The HiBy panels have BTN_TOUCH and stay on LVGL's reader. */
#ifndef OASIS_TOUCH_PRESSURE_H
#define OASIS_TOUCH_PRESSURE_H
#include <stdbool.h>
#include "lvgl/lvgl.h"

/* Absolute X, Y and pressure, and no BTN_TOUCH: the panels this reader is for. */
bool touch_pressure_wanted(int fd);
/* A pointer reading `fd`, which it owns from here on and closes when the pointer is deleted. NULL on failure, the
 * descriptor then closed. Raw ranges from the driver until a calibration replaces them. */
lv_indev_t *touch_pressure_create(int fd);
/* Whether a pointer is one of these. */
bool touch_pressure_is(lv_indev_t *indev);
/* The raw values at the top-left and bottom-right pixels, as lv_evdev_set_calibration() takes them: a min above its
 * max turns the axis around. */
void touch_pressure_set_calibration(lv_indev_t *indev, int min_x, int min_y, int max_x, int max_y);
/* Either reader's calibration, whichever the pointer is. */
void oasis_touch_calibrate(lv_indev_t *indev, int min_x, int min_y, int max_x, int max_y);

#endif
