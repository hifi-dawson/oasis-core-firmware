#ifndef TOUCHPANEL_H
#define TOUCHPANEL_H

#include "lvgl/lvgl.h"

#include <stdbool.h>

// A pointer device for a touch panel whose driver says "finger down" through
// ABS_PRESSURE alone.
//
// The Shanling M1 Plus's Goodix driver (gt9xx_touch.ko, "Goodix-CTP") sends a
// tap as ABS_X, ABS_Y, ABS_PRESSURE 1, then ABS_PRESSURE 0 at the lift, with
// no BTN_TOUCH and no ABS_MT_POSITION_* (it advertises a slot and a tracking
// id but never sends them; read from the node on a unit, M1PLUS.md). LVGL's
// evdev reader takes a press only from BTN_TOUCH or ABS_MT_TRACKING_ID, so on
// such a panel every touch is a move and nothing is ever pressed. The stock
// app reads the pressure through tslib ("module pthres pmin=1"), and so does
// this: pressure above zero at the end of a frame is a press.
//
// The driver's first frame of a touch carries pressure 1 and then 0 before
// the SYN, and the frames that follow carry 1 while the finger stays and 0
// alone when it lifts. So a frame in which the pressure rose is a press
// whatever value it ended on, and only a frame that merely reports 0 is the
// release: one tap, one press, one release.
//
// touchpanel_wanted() picks the panels this applies to by their capabilities
// (ABS_X, ABS_Y and ABS_PRESSURE, and no BTN_TOUCH); the HiBy panels have
// BTN_TOUCH and stay on LVGL's reader.

// True when the node reports absolute X and Y and a pressure axis but no
// BTN_TOUCH, which is the case this reader exists for.
bool touchpanel_wanted(const char *node);

// Opens the node and registers a pointer device for it. NULL when the node
// cannot be opened. Raw axis ranges come from the driver (EVIOCGABS) until
// touchpanel_set_calibration() replaces them.
lv_indev_t *touchpanel_create(const char *node);

// The raw values that map to the display's corners, in the sense of
// lv_evdev_set_calibration(): min is the raw value at the top-left pixel and
// max at the bottom-right, and a min above its max turns the axis around.
void touchpanel_set_calibration(lv_indev_t *indev, int min_x, int min_y, int max_x, int max_y);

#endif /* TOUCHPANEL_H */
