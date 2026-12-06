#include "jackpins.h"

#include "src/system/device/sysinfo.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

// Ingenic's /dev/gpio, as libhardware2's gpio_open/gpio_set_func/
// gpio_get_value drive it (disassembled from the M1 Plus's stock library,
// M1PLUS.md "Jacks"). set_func takes the pin's name and a list of function
// names; get_value takes the name alone and returns the level as the ioctl's
// result.
#define GPIO_DEV "/dev/gpio"
#define GPIO_SET_FUNC 0x20004778
#define GPIO_GET_VALUE 0x2000477a

typedef struct {
	const char *name; // "PB08"
	int count;
	const char *funcs[2]; // {"input", "pull_hiz"}
} gpio_set_func_t;

static const char *balanced, *single;
static int gpio_fd = -1;
static bool configured, failed;

bool jackpins_applies(void) {
	static int answer = -1;
	if (answer < 0) {
		const sysinfo_model_t *model = sysinfo_model();
		balanced = model ? model->jack_pin_balanced : NULL;
		single = model ? model->jack_pin_single : NULL;
		answer = balanced && single;
	}
	return answer != 0;
}

static bool set_input(const char *name) {
	gpio_set_func_t req = {.name = name, .count = 2, .funcs = {"input", "pull_hiz"}};
	if (ioctl(gpio_fd, GPIO_SET_FUNC, &req) < 0) {
		fprintf(stderr, "jackpins: %s as input: %s\n", name, strerror(errno));
		return false;
	}
	return true;
}

// Opens the driver and configures both pins, once; a failure is said once.
static bool ready(void) {
	if (configured) {
		return true;
	}
	if (failed) {
		return false;
	}
	gpio_fd = open(GPIO_DEV, O_RDWR | O_CLOEXEC);
	if (gpio_fd < 0) {
		fprintf(stderr, "jackpins: %s: %s\n", GPIO_DEV, strerror(errno));
		failed = true;
		return false;
	}
	if (!set_input(balanced) || !set_input(single)) {
		close(gpio_fd);
		gpio_fd = -1;
		failed = true;
		return false;
	}
	printf("jackpins: %s (4.4 mm) and %s (3.5 mm) read through %s\n", balanced, single, GPIO_DEV);
	configured = true;
	return true;
}

// 1 plugged, 0 not, -1 unreadable.
static int read_pin(const char *name) {
	if (!ready()) {
		return -1;
	}
	int value = ioctl(gpio_fd, GPIO_GET_VALUE, name);
	return value < 0 ? -1 : (value ? 1 : 0);
}

int jackpins_state(void) {
	if (!jackpins_applies()) {
		return -1;
	}
	int bal = read_pin(balanced);
	if (bal == 1) {
		return 2; // the balanced socket wins, as in the stock app
	}
	int se = read_pin(single);
	if (se == 1) {
		return 1;
	}
	return (bal < 0 && se < 0) ? -1 : 0;
}
