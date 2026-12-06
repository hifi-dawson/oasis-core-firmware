#include "touchpanel.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

typedef struct {
	int fd;
	int x, y;		  // the last coordinates seen, raw
	int pressure;	  // the last ABS_PRESSURE value
	bool pressed;	  // what the last complete frame said
	bool rose;		  // the pressure went above zero inside the frame being read
	int min_x, min_y, max_x, max_y;
} touchpanel_t;

static bool bit_set(const unsigned long *bits, int bit) {
	return (bits[bit / (8 * (int)sizeof(long))] >> (bit % (8 * (int)sizeof(long)))) & 1UL;
}

bool touchpanel_wanted(const char *node) {
	int fd = open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) {
		return false;
	}
	unsigned long keys[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0};
	unsigned long axes[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0};
	bool ok = ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) >= 0 &&
			  ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(axes)), axes) >= 0;
	close(fd);
	return ok && !bit_set(keys, BTN_TOUCH) && bit_set(axes, ABS_PRESSURE) && bit_set(axes, ABS_X) &&
		   bit_set(axes, ABS_Y);
}

// Raw to pixel, the way LVGL's evdev reader does it: a linear map from
// min..max onto 0..out_max, clamped, and turned around when min > max.
static int calibrate(int v, int in_min, int in_max, int out_max) {
	if (in_min != in_max) {
		v = (v - in_min) * out_max / (in_max - in_min);
	}
	if (v < 0) {
		return 0;
	}
	return v > out_max ? out_max : v;
}

static void read_cb(lv_indev_t *indev, lv_indev_data_t *data) {
	touchpanel_t *tp = lv_indev_get_driver_data(indev);

	struct input_event ev;
	while (read(tp->fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
		if (ev.type == EV_ABS) {
			switch (ev.code) {
			case ABS_X:
			case ABS_MT_POSITION_X:
				tp->x = ev.value;
				break;
			case ABS_Y:
			case ABS_MT_POSITION_Y:
				tp->y = ev.value;
				break;
			case ABS_PRESSURE:
				tp->pressure = ev.value;
				if (ev.value > 0) {
					tp->rose = true;
				}
				break;
			default:
				break;
			}
		} else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
			// The driver's first frame of a touch carries pressure 1 and then
			// 0 before the SYN; the frames that follow carry 1 while the finger
			// stays and 0 alone when it lifts (read on a unit, M1PLUS.md). So
			// a frame in which the pressure rose is a press whatever it ended
			// on, and only a frame that merely says 0 is the release. Reading
			// the trailing 0 as a release made one tap into two presses, which
			// a list row does not take as a tap.
			tp->pressed = tp->rose || tp->pressure > 0;
			tp->rose = false;
		}
	}

	lv_display_t *disp = lv_indev_get_display(indev);
	if (!disp) {
		disp = lv_display_get_default();
	}
	int w = disp ? (int)lv_display_get_horizontal_resolution(disp) : 1;
	int h = disp ? (int)lv_display_get_vertical_resolution(disp) : 1;
	data->point.x = calibrate(tp->x, tp->min_x, tp->max_x, w - 1);
	data->point.y = calibrate(tp->y, tp->min_y, tp->max_y, h - 1);
	data->state = tp->pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

lv_indev_t *touchpanel_create(const char *node) {
	int fd = open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) {
		fprintf(stderr, "touchpanel: %s: %s\n", node, strerror(errno));
		return NULL;
	}
	touchpanel_t *tp = calloc(1, sizeof(*tp));
	if (!tp) {
		close(fd);
		return NULL;
	}
	tp->fd = fd;

	struct input_absinfo info;
	if (ioctl(fd, EVIOCGABS(ABS_X), &info) == 0) {
		tp->min_x = info.minimum;
		tp->max_x = info.maximum;
	}
	if (ioctl(fd, EVIOCGABS(ABS_Y), &info) == 0) {
		tp->min_y = info.minimum;
		tp->max_y = info.maximum;
	}

	lv_indev_t *indev = lv_indev_create();
	if (!indev) {
		close(fd);
		free(tp);
		return NULL;
	}
	lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
	lv_indev_set_read_cb(indev, read_cb);
	lv_indev_set_driver_data(indev, tp);

	printf("touchpanel: %s read through ABS_PRESSURE (no BTN_TOUCH), raw x %d..%d, y %d..%d\n", node, tp->min_x,
		   tp->max_x, tp->min_y, tp->max_y);
	return indev;
}

void touchpanel_set_calibration(lv_indev_t *indev, int min_x, int min_y, int max_x, int max_y) {
	touchpanel_t *tp = indev ? lv_indev_get_driver_data(indev) : NULL;
	if (!tp) {
		return;
	}
	tp->min_x = min_x;
	tp->min_y = min_y;
	tp->max_x = max_x;
	tp->max_y = max_y;
}
