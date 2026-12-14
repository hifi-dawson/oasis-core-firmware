#include "src/system/audio/filterhold.h"

#include "src/system/audio/alsa-controls.h"

#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/eventfd.h>
#include <time.h>
#include <unistd.h>

// The AP80 Pro Max's filter is lost as a stream starts.
//
// Read from its stock driver, codec_es9219_v2.ko (HiBy OS 1.2). Register 7 of
// the ES9219C holds the filter (bits 7:5, 6 for Slow roll-off) and the mute
// (bit 0). "Digital Filter" writes the filter bits and keeps a copy of them;
// the codec's trigger handler queues mute_work_schedule(), at once when a
// stream stops and 10 jiffies after it starts (100 ms at the stock kernel's HZ
// of 100), and that writes the whole register past the copy: 1 to mute, 0 to
// unmute. So 100 ms into every stream the filter is 0, Fast roll-off, whatever
// was chosen, until the control is written again. The control writes the chip
// each time, also with the value it had.
//
// So it is written again after each start: once as soon as the driver should
// be done, and once more for an unmute that came late, its work waiting its
// turn on the one core behind a cover being decoded. Each is one register
// write, half of a step of the volume, from a thread of its own: a control
// write waits for the codec's bus, and the playback thread may not.
//
// A stream that is stopped by then is no matter: the driver has the converter's
// volume at its lowest as well, and the next start comes through here again.
static const int AFTER_START_MS[] = {150, 1000};
#define WRITES ((int)(sizeof(AFTER_START_MS) / sizeof(AFTER_START_MS[0])))

// The built-in card, as audio.c opens it. A USB DAC and Bluetooth have names of
// their own, and their start is not this codec's.
#define BUILT_IN_PCM "default"

static int started_fd = -1; // set once, before the thread is made

static int64_t now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void *hold_thread(void *unused) {
	(void)unused;
	int64_t started = 0;
	int next = WRITES; // nothing to write until a stream starts

	for (;;) {
		int wait = -1;
		if (next < WRITES) {
			int64_t left = started + AFTER_START_MS[next] - now_ms();
			wait = left > 0 ? (int)left : 0;
		}
		struct pollfd fd = {.fd = started_fd, .events = POLLIN};
		int r = poll(&fd, 1, wait);
		if (r > 0) {
			// Any number of starts since the last look are one: the latest.
			uint64_t count;
			if (read(started_fd, &count, sizeof(count)) == (ssize_t)sizeof(count)) {
				started = now_ms();
				next = 0;
			}
		} else if (r == 0 && next < WRITES) {
			dac_filter_write_again();
			if (next++ == 0) {
				fprintf(stderr, "audio: the converter's filter written again after the stream's start\n");
			}
		}
	}
	return NULL;
}

static void started_now(void) {
	uint64_t one = 1;
	if (started_fd >= 0 && write(started_fd, &one, sizeof(one)) < 0) {
		// Full counter: a start is already waiting to be seen.
	}
}

void filter_hold_wrote(snd_pcm_t *pcm, snd_pcm_state_t before) {
	if (!pcm || before == SND_PCM_STATE_RUNNING || before == SND_PCM_STATE_DRAINING || !dac_filter_undone_by_start()) {
		return;
	}
	const char *name = snd_pcm_name(pcm);
	if (!name || strcmp(name, BUILT_IN_PCM) != 0 || snd_pcm_state(pcm) != SND_PCM_STATE_RUNNING) {
		return;
	}
	started_now();
}

static void make_thread(void) {
	int fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
	if (fd < 0) {
		fprintf(stderr, "audio: the filter will not be kept across streams: %s\n", strerror(errno));
		return;
	}
	started_fd = fd;

	pthread_t thread;
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&attr, 256 * 1024); // alsa-lib reads its configuration on it
	int err = pthread_create(&thread, &attr, hold_thread, NULL);
	pthread_attr_destroy(&attr);
	if (err != 0) {
		fprintf(stderr, "audio: the filter will not be kept across streams: %s\n", strerror(err));
	}
}

void filter_hold_chosen(void) {
	static pthread_once_t once = PTHREAD_ONCE_INIT;
	pthread_once(&once, make_thread);
	started_now();
}
