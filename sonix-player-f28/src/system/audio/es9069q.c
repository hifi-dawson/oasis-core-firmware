#include "es9069q.h"

#include "src/system/device/sysinfo.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define DAC_DEV "/dev/shanling_dac"
#define FPGA_DEV "/dev/shanling_fpga"
#define FPGA_BITSTREAM "/usr/data/shanlingmcu"
#define FPGA_PROGRAM 1

#define DAC_IOW(n) (0xC0044D00u + (n))
#define DAC_VOLUME 0x00
#define DAC_OUTPUT 0x06
#define DAC_GAIN 0x0D
#define DAC_FILTER 0x19
#define DAC_POWER 0x1A
#define DAC_MUTE 0x1F

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int dac_fd = -1;
static bool powered;

// What the DAC has been told, so a repeat is free and the log says only what
// changed. -1: not yet.
static int cur_volume = -1, cur_filter = -1, cur_gain = -1, cur_balanced = -1, cur_mute = -1;

bool es9069q_applies(void) {
	static int answer = -1;
	if (answer < 0) {
		const sysinfo_model_t *model = sysinfo_model();
		answer = model && model->es9069q ? 1 : 0;
	}
	return answer != 0;
}

// The ioctl, with the device opened on first use. Under the lock.
static bool put(unsigned nr, int value, const char *what) {
	if (dac_fd < 0) {
		dac_fd = open(DAC_DEV, O_RDWR | O_CLOEXEC);
		if (dac_fd < 0) {
			fprintf(stderr, "es9069q: %s: %s\n", DAC_DEV, strerror(errno));
			return false;
		}
	}
	int v = value;
	if (ioctl(dac_fd, DAC_IOW(nr), &v) < 0) {
		fprintf(stderr, "es9069q: %s %d: %s\n", what, value, strerror(errno));
		return false;
	}
	return true;
}

static bool load_bitstream(void) {
	FILE *f = fopen(FPGA_BITSTREAM, "rb");
	if (!f) {
		fprintf(stderr, "es9069q: %s: %s\n", FPGA_BITSTREAM, strerror(errno));
		return false;
	}
	int fd = open(FPGA_DEV, O_WRONLY | O_CLOEXEC);
	if (fd < 0) {
		fprintf(stderr, "es9069q: %s: %s\n", FPGA_DEV, strerror(errno));
		fclose(f);
		return false;
	}
	static char buf[4096];
	size_t total = 0, n;
	bool ok = true;
	while (ok && (n = fread(buf, 1, sizeof(buf), f)) > 0) {
		ok = write(fd, buf, n) == (ssize_t)n;
		total += n;
	}
	fclose(f);
	if (!ok) {
		fprintf(stderr, "es9069q: writing the bitstream: %s\n", strerror(errno));
		close(fd);
		return false;
	}
	// The module reads the JTAG id and programs the SRAM; the stock app gives
	// it three attempts.
	int rc = -1;
	for (int attempt = 0; attempt < 3 && rc < 0; attempt++) {
		rc = ioctl(fd, FPGA_PROGRAM, 0);
		if (rc < 0) {
			fprintf(stderr, "es9069q: fpga program attempt %d: %s\n", attempt + 1, strerror(errno));
			usleep(200 * 1000);
		}
	}
	close(fd);
	if (rc >= 0) {
		printf("es9069q: fpga programmed (%zu bytes of bitstream)\n", total);
	}
	return rc >= 0;
}

bool es9069q_power_up(void) {
	pthread_mutex_lock(&lock);
	if (powered) {
		pthread_mutex_unlock(&lock);
		return true;
	}
	bool ok = put(DAC_POWER, 1, "power") && load_bitstream() && put(DAC_POWER, 2, "power");
	if (ok) {
		powered = true;
		// power 2 wrote the module's own defaults for these; what the player
		// wants comes through the setters below, which must not be skipped
		// as repeats.
		cur_volume = cur_filter = cur_gain = cur_balanced = cur_mute = -1;
		// The module's mute flag starts at 1 (dac_muteflag in its .data), and
		// power 2 unmutes the output only when it is 0: without this the
		// board is up, the stream runs, and the sockets stay silent. The
		// unmute is the module's delayed work, 5 ms after the call.
		if (put(DAC_MUTE, 0, "mute")) {
			cur_mute = 0;
		}
		printf("es9069q: powered up\n");
	} else {
		fprintf(stderr, "es9069q: power-up failed; no sound from the board\n");
	}
	pthread_mutex_unlock(&lock);
	return ok;
}

// A setter: powers the board first, skips a repeat, logs a change.
static void set(unsigned nr, int value, int *cur, const char *what) {
	if (!es9069q_power_up()) {
		return;
	}
	pthread_mutex_lock(&lock);
	if (*cur != value && put(nr, value, what)) {
		*cur = value;
		printf("es9069q: %s %d\n", what, value);
	}
	pthread_mutex_unlock(&lock);
}

void es9069q_set_volume(int index) {
	if (index < 0) {
		index = 0;
	}
	if (index > 100) {
		index = 100;
	}
	set(DAC_VOLUME, (index << 8) | index, &cur_volume, "volume");
}

void es9069q_set_mute(bool muted) { set(DAC_MUTE, muted ? 1 : 0, &cur_mute, "mute"); }

void es9069q_set_filter(int filter) {
	if (filter < 0 || filter > 7) {
		return;
	}
	set(DAC_FILTER, filter, &cur_filter, "filter");
}

void es9069q_set_gain(bool high) { set(DAC_GAIN, high ? 1 : 0, &cur_gain, "gain"); }

void es9069q_set_balanced(bool balanced) { set(DAC_OUTPUT, balanced ? 1 : 0, &cur_balanced, "balanced"); }
