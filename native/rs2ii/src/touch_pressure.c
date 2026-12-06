/* A pointer for a touch panel that says "finger down" by ABS_PRESSURE alone (touch_pressure.h, D200). */
#include "touch_pressure.h"
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <unistd.h>

typedef struct {
    int fd;
    int x, y;      /* the last coordinates seen, raw */
    int pressure;  /* the last ABS_PRESSURE value */
    bool pressed;  /* what the last complete frame said */
    bool rose;     /* the pressure went above zero inside the frame being read */
    int min_x, min_y, max_x, max_y;
} TouchPressure;

static bool bit_set(const unsigned long *bits, int bit) {
    return (bits[bit / (8 * (int)sizeof(long))] >> (bit % (8 * (int)sizeof(long)))) & 1UL;
}

bool touch_pressure_wanted(int fd) {
    unsigned long keys[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0};
    unsigned long axes[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0};
    bool ok = ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) >= 0 && ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(axes)), axes) >= 0;
    return ok && !bit_set(keys, BTN_TOUCH) && bit_set(axes, ABS_PRESSURE) && bit_set(axes, ABS_X) && bit_set(axes, ABS_Y);
}

/* Raw to pixel as LVGL's evdev reader maps it: linear from min..max onto 0..out_max, clamped, turned round when
 * min > max. */
static int calibrate(int v, int in_min, int in_max, int out_max) {
    if (in_min != in_max)
        v = (v - in_min) * out_max / (in_max - in_min);
    return v < 0 ? 0 : v > out_max ? out_max : v;
}

static void read_cb(lv_indev_t *indev, lv_indev_data_t *data) {
    TouchPressure *tp = lv_indev_get_driver_data(indev);
    struct input_event ev;
    while (read(tp->fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
        if (ev.type == EV_ABS) {
            if (ev.code == ABS_X || ev.code == ABS_MT_POSITION_X)
                tp->x = ev.value;
            else if (ev.code == ABS_Y || ev.code == ABS_MT_POSITION_Y)
                tp->y = ev.value;
            else if (ev.code == ABS_PRESSURE) {
                tp->pressure = ev.value;
                if (ev.value > 0)
                    tp->rose = true;
            }
        } else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
            /* A touch's first frame carries pressure 1 and then 0 before the SYN; the frames after carry 1 while the
             * finger stays and 0 alone at the lift (read on the unit). So a frame where the pressure rose is a press
             * whatever it ended on, and only a frame that merely says 0 is the release: one tap, one press. */
            tp->pressed = tp->rose || tp->pressure > 0;
            tp->rose = false;
        }
    }
    lv_display_t *disp = lv_indev_get_display(indev);
    if (!disp)
        disp = lv_display_get_default();
    int w = disp ? (int)lv_display_get_horizontal_resolution(disp) : 1;
    int h = disp ? (int)lv_display_get_vertical_resolution(disp) : 1;
    data->point.x = calibrate(tp->x, tp->min_x, tp->max_x, w - 1);
    data->point.y = calibrate(tp->y, tp->min_y, tp->max_y, h - 1);
    data->state = tp->pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void deleted(lv_event_t *e) {
    lv_indev_t *indev = lv_event_get_target(e);
    TouchPressure *tp = lv_indev_get_driver_data(indev);
    if (!tp)
        return;
    close(tp->fd);
    free(tp);
    lv_indev_set_driver_data(indev, NULL);
}

lv_indev_t *touch_pressure_create(int fd) {
    TouchPressure *tp = calloc(1, sizeof(*tp));
    lv_indev_t *indev = tp ? lv_indev_create() : NULL;
    if (!indev) {
        free(tp);
        close(fd);
        return NULL;
    }
    tp->fd = fd;
    struct input_absinfo info;
    if (!ioctl(fd, EVIOCGABS(ABS_X), &info))
        tp->min_x = info.minimum, tp->max_x = info.maximum;
    if (!ioctl(fd, EVIOCGABS(ABS_Y), &info))
        tp->min_y = info.minimum, tp->max_y = info.maximum;
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read_cb);
    lv_indev_set_driver_data(indev, tp);
    lv_indev_add_event_cb(indev, deleted, LV_EVENT_DELETE, NULL);
    printf("TOUCH_INFO read through ABS_PRESSURE (no BTN_TOUCH) x=%d..%d y=%d..%d\n", tp->min_x, tp->max_x, tp->min_y,
           tp->max_y);
    return indev;
}

bool touch_pressure_is(lv_indev_t *indev) { return indev && lv_indev_get_read_cb(indev) == read_cb; }

void touch_pressure_set_calibration(lv_indev_t *indev, int min_x, int min_y, int max_x, int max_y) {
    TouchPressure *tp = touch_pressure_is(indev) ? lv_indev_get_driver_data(indev) : NULL;
    if (!tp)
        return;
    tp->min_x = min_x, tp->min_y = min_y, tp->max_x = max_x, tp->max_y = max_y;
}

void oasis_touch_calibrate(lv_indev_t *indev, int min_x, int min_y, int max_x, int max_y) {
    if (touch_pressure_is(indev))
        touch_pressure_set_calibration(indev, min_x, min_y, max_x, max_y);
    else
        lv_evdev_set_calibration(indev, min_x, min_y, max_x, max_y);
}
