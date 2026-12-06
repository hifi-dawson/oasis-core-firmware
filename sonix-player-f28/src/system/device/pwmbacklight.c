#include "pwmbacklight.h"

#include "src/system/device/sysinfo.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define PWM_DEV "/dev/jz_pwm"
#define PWM_REQUEST 0x8001500Bu   // char name[12] -> channel id
#define PWM_CONFIG 0x80185021u    // struct pwm_config
#define PWM_SET_LEVEL 0xC004502Cu // struct { int id; int level; }
#define PWM_RELEASE 0x80045016u   // the id itself as the argument, not a pointer to it

// The stock app's settings for the panel: 10 kHz, levels 0..100, idle low.
#define PWM_FREQ_HZ 10000
#define PWM_LEVELS 101

struct pwm_config {
	int shutdown_mode;	   // 1 in the stock app (graceful)
	int idle_level;		   // 0: the pin rests low, backlight off
	int accuracy_priority; // 0
	int freq;
	int levels;
	int id; // filled in from the request
};

static int fd = -1;
static int channel = -1;
static bool failed;
static long current = -1;

bool pwmbacklight_applies(void) {
	static int answer = -1;
	if (answer < 0) {
		const sysinfo_model_t *model = sysinfo_model();
		answer = model && model->backlight_pwm ? 1 : 0;
	}
	return answer != 0;
}

long pwmbacklight_max(void) { return PWM_LEVELS - 1; }

static bool open_channel(void) {
	if (channel >= 0) {
		return true;
	}
	if (failed) {
		return false;
	}
	const sysinfo_model_t *model = sysinfo_model();
	const char *pin = model ? model->backlight_pwm : NULL;
	if (!pin) {
		failed = true;
		return false;
	}
	fd = open(PWM_DEV, O_RDWR | O_CLOEXEC);
	if (fd < 0) {
		fprintf(stderr, "pwmbacklight: %s: %s\n", PWM_DEV, strerror(errno));
		failed = true;
		return false;
	}
	char name[12] = {0};
	snprintf(name, sizeof(name), "%s", pin);
	int id = ioctl(fd, PWM_REQUEST, name);
	if (id < 0) {
		fprintf(stderr, "pwmbacklight: requesting %s: %s\n", pin, strerror(errno));
		close(fd);
		fd = -1;
		failed = true;
		return false;
	}
	struct pwm_config cfg = {
		.shutdown_mode = 1,
		.idle_level = 0,
		.accuracy_priority = 0,
		.freq = PWM_FREQ_HZ,
		.levels = PWM_LEVELS,
		.id = id,
	};
	// The channel belongs to the module, not to the process that asked for it:
	// a player that ended without letting go of it (Oasis started again in
	// place, or Sonix after Oasis in the same boot) leaves it requested, and
	// running at whatever level the screen had. The request above is then
	// granted again, but the driver will not configure a channel at work
	// ("Cannot configure at working", EPERM), and a player that gave up there
	// could never dim the panel nor put it out: the panel powered down with
	// the backlight still on behind it, a glow through the black screen, until
	// the next boot. Level 0 stops the channel (the pin becomes a plain low
	// output), after which it configures as at boot.
	bool configured = ioctl(fd, PWM_CONFIG, &cfg) == 0;
	if (!configured) {
		struct {
			int id;
			int level;
		} stop = {id, 0};
		if (ioctl(fd, PWM_SET_LEVEL, &stop) == 0) {
			configured = ioctl(fd, PWM_CONFIG, &cfg) == 0;
			if (configured) {
				printf("pwmbacklight: channel %d was left running by another player; stopped and taken over\n", id);
			}
		}
	}
	if (!configured) {
		fprintf(stderr, "pwmbacklight: configuring channel %d: %s\n", id, strerror(errno));
		ioctl(fd, PWM_RELEASE, (unsigned long)id); // by value: soc_pwm.ko reads the argument as the id
		close(fd);
		fd = -1;
		failed = true;
		return false;
	}
	channel = id;
	printf("pwmbacklight: %s is channel %d, %d Hz, %d levels\n", pin, id, PWM_FREQ_HZ, PWM_LEVELS);
	return true;
}

void pwmbacklight_set(long level) {
	if (level < 0) {
		level = 0;
	}
	if (level > PWM_LEVELS - 1) {
		level = PWM_LEVELS - 1;
	}
	if (!open_channel() || level == current) {
		return;
	}
	struct {
		int id;
		int level;
	} arg = {channel, (int)level};
	if (ioctl(fd, PWM_SET_LEVEL, &arg) < 0) {
		fprintf(stderr, "pwmbacklight: level %ld: %s\n", level, strerror(errno));
		return;
	}
	current = level;
}
