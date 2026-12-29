#include "es9069q.h"

#include "src/system/device/sysinfo.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define DAC_DEV "/dev/shanling_dac"
#define FPGA_DEV "/dev/shanling_fpga"
#define FPGA_BITSTREAM "/usr/data/shanlingmcu"
#define FPGA_PROGRAM 1

#define DAC_IOW(n) (0xC0044D00u + (n))
#define DAC_VOLUME 0x00
#define DAC_DIGITAL 0x06
#define DAC_GAIN 0x0D
#define DAC_FILTER 0x19
#define DAC_POWER 0x1A
#define DAC_HEADSET 0x1C
#define DAC_MUTE 0x1F

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int dac_fd = -1;
static bool powered;

// What the DAC has been told, so a repeat is free and the log says only what
// changed. -1: not yet.
static int cur_volume = -1, cur_filter = -1, cur_gain = -1, cur_balanced = -1, cur_mute = -1, cur_digital = -1;
// What the player last asked for, kept across a power-down (es9069q_power_down()): the board comes back up with
// these rather than the module's defaults. -1: not asked yet.
static int want_volume = -1, want_filter = -1, want_gain = -1, want_balanced = -1, want_mute = -1, want_digital = -1;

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
	// The socket before power 2, which is where the module reads it: 4.4 mm only when that was asked for last.
	int balanced = want_balanced > 0 ? 1 : 0;
	// The digital output before power 1, where the stock player says it: only noted, and power 2 then leaves the
	// converter off.
	int digital = want_digital > 0 ? 1 : 0;
	if (digital) {
		put(DAC_DIGITAL, 1, "digital output");
	}
	bool ok = put(DAC_POWER, 1, "power") && load_bitstream() && put(DAC_HEADSET, balanced, "balanced") && put(DAC_POWER, 2, "power");
	if (ok) {
		powered = true;
		// power 2 wrote the module's own defaults for these: what was asked
		// for is written again just below.
		cur_volume = cur_filter = cur_gain = cur_balanced = cur_mute = cur_digital = -1;
		// Back up after a power-down (or with the first setter's value at the first power-up): what was asked for
		// before, the digital output first, as it re-powers the DAC, and the volume last before the mute. Off is
		// written though it starts off: the module outlives the player, and may have been left with it on. On is
		// written again: a module that was powered already took no notice of the power commands above, and the FPGA
		// just loaded has to be told. Either also has such a module take the socket above.
		if (put(DAC_DIGITAL, digital, "digital output")) {
			cur_balanced = balanced;
			cur_digital = digital;
		}
		if (want_filter >= 0 && put(DAC_FILTER, want_filter, "filter")) {
			cur_filter = want_filter;
		}
		if (want_gain >= 0 && put(DAC_GAIN, want_gain, "gain")) {
			cur_gain = want_gain;
		}
		if (want_volume >= 0 && put(DAC_VOLUME, want_volume, "volume")) {
			cur_volume = want_volume;
		}
		// The module's mute flag starts at 1 (dac_muteflag in its .data), and
		// power 2 unmutes the output only when it is 0: without this the
		// board is up, the stream runs, and the sockets stay silent. The
		// unmute is the module's delayed work, 5 ms after the call. Muted
		// only when that was asked for last.
		int mute = want_mute > 0 ? 1 : 0;
		if (put(DAC_MUTE, mute, "mute")) {
			cur_mute = mute;
		}
		printf("es9069q: powered up, the %s socket%s\n", balanced ? "4.4 mm" : "3.5 mm", digital ? ", digital output on" : "");
	} else {
		fprintf(stderr, "es9069q: power-up failed; no sound from the board\n");
	}
	pthread_mutex_unlock(&lock);
	return ok;
}

// The board off for a sleep (Oasis Core's D316): the module's power 0 mutes both outputs, puts the DAC in power-down,
// cuts its supply and powers the FPGA off, which loses its bitstream. Held up through mem it was most of the M1
// Plus's standby drain. The next setter powers it up again (about two seconds), with what was asked for before.
void es9069q_power_down(void) {
	pthread_mutex_lock(&lock);
	if (powered && put(DAC_POWER, 0, "power")) {
		powered = false;
		cur_volume = cur_filter = cur_gain = cur_balanced = cur_mute = cur_digital = -1;
		printf("es9069q: powered down\n");
	}
	pthread_mutex_unlock(&lock);
}

// The bus the two chips sit on, from the drivers' own devices in sysfs ("<bus>-0048" named es9069q): -1 not looked
// for yet, -2 not found.
static int board_bus = -1;

static int find_board_bus(void) {
	if (board_bus != -1) {
		return board_bus;
	}
	board_bus = -2;
	DIR *dir = opendir("/sys/bus/i2c/devices");
	if (!dir) {
		return board_bus;
	}
	struct dirent *e;
	while ((e = readdir(dir))) {
		int bus;
		unsigned addr;
		char tail;
		if (sscanf(e->d_name, "%d-%4x%c", &bus, &addr, &tail) != 2 || addr != 0x48) {
			continue;
		}
		char path[300], name[32] = "";
		snprintf(path, sizeof(path), "/sys/bus/i2c/devices/%s/name", e->d_name);
		FILE *f = fopen(path, "r");
		if (f) {
			if (!fgets(name, sizeof(name), f)) {
				name[0] = '\0';
			}
			fclose(f);
		}
		if (!strncmp(name, "es9069q", 7)) {
			board_bus = bus;
			break;
		}
	}
	closedir(dir);
	return board_bus;
}

// One byte read from a chip, alone: no register address first. The controller refuses the repeated start a register
// read needs (above), but a bare read is a transfer of its own, and a chip that is there acknowledges its address.
// 1 answers, 0 does not, -1 cannot tell.
static int chip_answers(int fd, int addr) {
	unsigned char b;
	if (ioctl(fd, I2C_SLAVE_FORCE, addr) < 0) {
		return -1;
	}
	return read(fd, &b, 1) == 1 ? 1 : 0;
}

// Oasis Core's D361: on the M1 Plus, kept powered through a sleep (D350), the board sometimes comes back from one
// with neither the ES9069Q (0x48) nor the FPGA (0x0f) acknowledging on its bus, though every power line still reads
// on. Every write the codec driver makes then fails with EIO and the stream never starts ("device wedged"): silence
// until the player is switched off. Only a power-down and up again (the stock bring-up) brings it back.
//
// With the digital output on the module has cut the ES9069Q's supply, so its silence says nothing and only the FPGA
// is asked: else the board would be powered down and up again before every stream.
int es9069q_board_answers(void) {
	pthread_mutex_lock(&lock);
	bool digital = want_digital > 0;
	pthread_mutex_unlock(&lock);
	int bus = find_board_bus();
	if (bus < 0) {
		return -1;
	}
	char dev[24];
	snprintf(dev, sizeof(dev), "/dev/i2c-%d", bus);
	int fd = open(dev, O_RDWR | O_CLOEXEC);
	if (fd < 0) {
		return -1;
	}
	int dac = digital ? 1 : chip_answers(fd, 0x48);
	int fpga = dac < 0 ? -1 : chip_answers(fd, 0x0f);
	close(fd);
	if (dac < 0 || fpga < 0) {
		return -1;
	}
	return dac && fpga;
}

bool es9069q_revive_if_silent(void) {
	pthread_mutex_lock(&lock);
	bool was_up = powered;
	pthread_mutex_unlock(&lock);
	if (!was_up || es9069q_board_answers() != 0) {
		return false; // not up (the next setter powers it), answering, or no way to tell
	}
	fprintf(stderr, "es9069q: the board does not answer: powered down and up again\n");
	pthread_mutex_lock(&lock);
	put(DAC_POWER, 0, "power"); // whatever it says: what follows is a power-up from cold
	powered = false;
	cur_volume = cur_filter = cur_gain = cur_balanced = cur_mute = cur_digital = -1;
	pthread_mutex_unlock(&lock);
	bool ok = es9069q_power_up();
	int now = ok ? es9069q_board_answers() : 0;
	fprintf(stderr, "es9069q: after the power-up the board %s\n", now > 0 ? "answers" : now < 0 ? "cannot be asked" : "still does not answer");
	return ok;
}

// A setter: notes what is asked for, powers the board first, skips a repeat, logs a change.
static void set(unsigned nr, int value, int *cur, int *want, const char *what) {
	pthread_mutex_lock(&lock);
	*want = value;
	pthread_mutex_unlock(&lock);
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
	set(DAC_VOLUME, (index << 8) | index, &cur_volume, &want_volume, "volume");
}

void es9069q_set_mute(bool muted) { set(DAC_MUTE, muted ? 1 : 0, &cur_mute, &want_mute, "mute"); }

void es9069q_set_filter(int filter) {
	if (filter < 0 || filter > 7) {
		return;
	}
	set(DAC_FILTER, filter, &cur_filter, &want_filter, "filter");
}

void es9069q_set_gain(bool high) { set(DAC_GAIN, high ? 1 : 0, &cur_gain, &want_gain, "gain"); }

// The socket, as the stock app changes it (set_outputchannel: mclSetHeadsetMode, then mclSetDacPwr(100)). 0x1C is
// only noted by the module; power 100 mutes both sockets, waits half a second and writes the DAC again with the
// volume, filter, gain and mute it keeps, the 4.4 mm amplifier on or off by that note.
void es9069q_set_balanced(bool balanced) {
	int value = balanced ? 1 : 0;
	pthread_mutex_lock(&lock);
	want_balanced = value;
	pthread_mutex_unlock(&lock);
	if (!es9069q_power_up()) {
		return;
	}
	pthread_mutex_lock(&lock);
	if (cur_balanced != value && put(DAC_HEADSET, value, "balanced") && put(DAC_POWER, 100, "power")) {
		cur_balanced = value;
		printf("es9069q: balanced %d\n", value);
	}
	pthread_mutex_unlock(&lock);
}

// The digital output, as the stock app turns it on and off (mclSetLineOut: 0x06 alone). On a powered board the module
// does the rest itself: the converter's supply off and the FPGA told to send S/PDIF, or the converter back up with the
// volume, filter, gain, socket and mute it keeps. On one not powered it is only noted here, and power-up says it: a
// start with it on never brings the converter up.
void es9069q_set_digital(bool on) {
	int value = on ? 1 : 0;
	pthread_mutex_lock(&lock);
	want_digital = value;
	if (powered && cur_digital != value && put(DAC_DIGITAL, value, "digital output")) {
		cur_digital = value;
		printf("es9069q: digital output %d\n", value);
	}
	pthread_mutex_unlock(&lock);
}
