#include "darwinvol.h"

#include "src/system/core/config.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

// The NJU72315's level at each index, high gain, in tenths of a dB: the sum of the driver's two stages
// (nju72315_2stages_1 and _2 in volume_nju72315.ko; index 0 is the chip's mute). Read from HiBy's drivers, 1.2
// (sha256 b0fb73ef...) and 1.3 (sha256 0958d1f3...). From index 10 up both are 2 dB a step, but 1.2 has two
// steps of 4 dB at -80 and -76 that 1.3 makes four of 2: so 1.2's index 13 and up is 1.3's two higher.
// tools/volume-law-test.c in Oasis checks these against the files themselves.
static const short CHIP_DB10_12[51] = {
	-2480, -1200, -1160, -1120, -1080, -1040, -1000, -960, -920, -880, -840, // 0..10
	-800,  -760,  -740,  -720,  -700,  -680,  -660,  -640, -620, -600, -580, // 11..21
	-560,  -540,  -520,  -500,  -480,  -460,  -440,  -420, -400, -380, -360, // 22..32
	-340,  -320,  -300,  -280,  -260,  -240,  -220,  -200, -180, -160, -140, // 33..43
	-120,  -100,  -80,   -60,   -40,   -20,   0};                            // 44..50
static const short CHIP_DB10_13[53] = {
	-2480, -1200, -1160, -1120, -1080, -1040, -1000, -960, -920, -880, -840, // 0..10
	-820,  -800,  -780,  -760,  -740,  -720,  -700,  -680, -660, -640, -620, // 11..21
	-600,  -580,  -560,  -540,  -520,  -500,  -480,  -460, -440, -420, -400, // 22..32
	-380,  -360,  -340,  -320,  -300,  -280,  -260,  -240, -220, -200, -180, // 33..43
	-160,  -140,  -120,  -100,  -80,   -60,   -40,   -20,  0};               // 44..52

// HiBy 1.3's ot_devices.json: the chip index for each volume (VOLUMES HW, HDB; MDB and LDB are the same list),
// and what is taken off the samples there, in tenths of a dB (ANALOG_VOLUME_TRIM_DB10).
static const unsigned char HDB_13[101] = {
	0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 11, 11, 11, 12, 12, 12, 12, 13, //
	13, 13, 13, 14, 14, 15, 15, 16, 16, 17, 17, 18, 18, 19, 19, 20, 20, 21, 21, 22, //
	22, 23, 23, 24, 24, 25, 25, 26, 26, 27, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, //
	37, 38, 38, 39, 39, 40, 40, 41, 41, 42, 42, 43, 43, 44, 44, 45, 45, 46, 46, 47, //
	47, 48, 48, 48, 48, 49, 49, 49, 49, 50, 50, 50, 50, 51, 51, 51, 51, 52, 52, 52, //
	52};
static const signed char TRIM_DB10_13[101] = {
	0,   0,   0,  0,   0,   0,   0,  0,   0,   0,   0,  -15, -10, -5,  0,   -15, -10, -5, 0,   -15, //
	-10, -5,  0,  -10, 0,   -10, 0,  -10, 0,   -10, 0,  -10, 0,   -10, 0,   -10, 0,   -10, 0,  -10, //
	0,   -10, 0,  -10, 0,   -10, 0,  -10, 0,   -10, 0,  0,   0,   0,   0,   0,   0,   0,   0,  0,   //
	0,   -10, 0,  -10, 0,   -10, 0,  -10, 0,   -10, 0,  -10, 0,   -10, 0,   -10, 0,   -10, 0,  -10, //
	0,   -15, -10, -5, 0,   -15, -10, -5, 0,   -15, -10, -5, 0,   -15, -10, -5,  0,   -15, -10, -5, //
	0};

static int scale = DARWIN_SCALE_HALF;

static int clamp_percent(int percent) { return percent < 0 ? 0 : (percent > 100 ? 100 : percent); }

void darwin_volume_set_top(long top) {
	scale = top == DARWIN_TOP_FINE ? DARWIN_SCALE_FINE : DARWIN_SCALE_HALF;
	fprintf(stderr, "darwin: Playback Volume tops at %ld: %s\n", top,
			scale == DARWIN_SCALE_FINE ? "HiBy 1.3's law, volume 0..100" : "HiBy 1.2's law, volume 0..50 shown");
}

int darwin_volume_scale(void) { return scale; }

bool darwin_volume_fine(void) { return scale == DARWIN_SCALE_FINE; }

long darwin_volume_chip(int percent) {
	percent = clamp_percent(percent);
	return scale == DARWIN_SCALE_FINE ? HDB_13[percent] : (percent + 1) / 2;
}

int darwin_volume_trim_db10(int percent) { return scale == DARWIN_SCALE_FINE ? TRIM_DB10_13[clamp_percent(percent)] : 0; }

int darwin_volume_db10(int in_scale, int percent) {
	percent = clamp_percent(percent);
	if (in_scale == DARWIN_SCALE_FINE) {
		return percent == 0 ? DARWIN_VOLUME_MUTE : CHIP_DB10_13[HDB_13[percent]] + TRIM_DB10_13[percent];
	}
	int raw = (percent + 1) / 2;
	return raw == 0 ? DARWIN_VOLUME_MUTE : CHIP_DB10_12[raw];
}

int darwin_volume_convert(int from_scale, int to_scale, int percent) {
	percent = clamp_percent(percent);
	if (from_scale == to_scale) {
		return percent;
	}
	int level = darwin_volume_db10(from_scale, percent);
	if (level == DARWIN_VOLUME_MUTE) {
		return 0;
	}
	// The loudest of the other scale that is no louder: both lists only rise, so the last one at or under.
	int best = 0;
	if (to_scale == DARWIN_SCALE_FINE) {
		for (int v = 1; v <= 100; v++) {
			if (darwin_volume_db10(DARWIN_SCALE_FINE, v) <= level) {
				best = v;
			}
		}
	} else {
		for (int raw = 1; raw <= 50; raw++) {
			if (CHIP_DB10_12[raw] <= level) {
				best = raw * 2; // the percent stock's 0..50 writes as this index: (2r + 1) / 2 = r
			}
		}
	}
	return best;
}

int darwin_volume_shown(int percent, bool untrimmed) {
	percent = clamp_percent(percent);
	if (scale != DARWIN_SCALE_FINE) {
		return (percent + 1) / 2;
	}
	if (untrimmed && TRIM_DB10_13[percent] != 0) {
		for (int v = percent + 1; v <= 100; v++) {
			if (HDB_13[v] == HDB_13[percent] && TRIM_DB10_13[v] == 0) {
				return v;
			}
		}
	}
	return percent;
}

int darwin_volume_limit_least(void) { return scale == DARWIN_SCALE_FINE ? 5 : 10; }

// The saved values that are levels on the chip. Oasis's Volume at start (D168) is in the same file and on the
// same jacks; 0 there is "the level last used" and converts to 0.
static const struct {
	const char *section;
	const char *key;
} CHIP_LEVELS[] = {
	{"player", "volume"},				// 3.5 mm
	{"player", "volume_balanced"},		// 4.4 mm
	{"audio", "volume_limit_phones"},	// the limits of those two
	{"audio", "volume_limit_balanced"}, //
	{"player", "start_volume"},			// Oasis's Volume at start
};

int darwin_volume_settle(void) {
	long saved = config_get_int("audio", "volume_scale", DARWIN_SCALE_HALF);
	if (saved == scale) {
		return 0;
	}
	if (saved != DARWIN_SCALE_HALF && saved != DARWIN_SCALE_FINE) {
		// A scale this build does not know: nothing is converted and nothing is written, so a build that does
		// know it still finds the levels as they were saved.
		fprintf(stderr, "darwin: volume levels saved on a scale of %ld, unknown here: left as they are\n", saved);
		return 0;
	}
	int converted = 0;
	for (size_t i = 0; i < sizeof(CHIP_LEVELS) / sizeof(CHIP_LEVELS[0]); i++) {
		const char *text = config_get(CHIP_LEVELS[i].section, CHIP_LEVELS[i].key, NULL);
		if (!text || !*text) {
			continue;
		}
		int from = (int)strtol(text, NULL, 10);
		int to = darwin_volume_convert((int)saved, scale, from);
		int from_db10 = darwin_volume_db10((int)saved, from), to_db10 = darwin_volume_db10(scale, to);
		config_set_int(CHIP_LEVELS[i].section, CHIP_LEVELS[i].key, to);
		converted++;
		if (from_db10 == DARWIN_VOLUME_MUTE) {
			fprintf(stderr, "darwin: %s %s %d -> %d (silent)\n", CHIP_LEVELS[i].section, CHIP_LEVELS[i].key, from, to);
		} else {
			fprintf(stderr, "darwin: %s %s %d -> %d (%.1f dB -> %.1f dB at high gain)\n", CHIP_LEVELS[i].section,
					CHIP_LEVELS[i].key, from, to, from_db10 / 10.0, to_db10 / 10.0);
		}
	}
	config_set_int("audio", "volume_scale", scale);
	config_save();
	fprintf(stderr, "darwin: volume levels moved from the scale of %ld to %d (%d converted)\n", saved, scale, converted);
	return converted;
}

// ---------------------------------------------------------------------------
// The trim on the samples (1.3's law only)
//
// HiBy's player takes the trim off the samples themselves, and so does this: a gain of its own, 0, -0.5, -1 or
// -1.5 dB, on PCM going to the jacks. Never on a DoP stream (scaling one would make it noise: its volume is the
// chip step, darwin_volume_shown), never over USB-C or Bluetooth, where the chip is not in the path.
//
// A step of the wheel moves the chip and the trim together; the chip's own change is the chip's, but the trim's
// is eased over TRIM_EASE_MS, a straight line from one gain to the next, so a 1 dB step in the samples does not
// click. The target is one int written by whoever moves the volume and read by the playback thread, a word-sized
// handoff as in swvolume.c; everything else here belongs to the playback thread alone.
// ---------------------------------------------------------------------------

#define TRIM_EASE_MS 5
#define TRIM_UNITY 2147483648LL

static volatile int trim_target_db10;
static int64_t trim_now = TRIM_UNITY, trim_from = TRIM_UNITY, trim_to = TRIM_UNITY;
static int trim_said_db10, trim_left, trim_len;

void darwin_trim_set_db10(int db10) { trim_target_db10 = db10 > 0 ? 0 : db10; }

int64_t darwin_trim_q31(int db10) {
	if (db10 >= 0) {
		return TRIM_UNITY;
	}
	return (int64_t)(pow(10.0, (double)db10 / 200.0) * 2147483648.0);
}

// The gain for this buffer's next frame: the target taken up when it moves, and the line walked a frame at a time.
static int64_t trim_step(void) {
	if (trim_left > 0) {
		trim_left--;
		trim_now = trim_from + (trim_to - trim_from) * (int64_t)(trim_len - trim_left) / trim_len;
	}
	return trim_now;
}

// Whether there is anything to do, and the ease begun if the target has moved since the last buffer.
static bool trim_begin(int rate) {
	int want = trim_target_db10;
	if (want != trim_said_db10) {
		trim_said_db10 = want;
		trim_from = trim_now;
		trim_to = darwin_trim_q31(want);
		trim_len = rate > 0 ? rate * TRIM_EASE_MS / 1000 : 1;
		if (trim_len < 1) {
			trim_len = 1;
		}
		trim_left = trim_len;
	}
	return trim_left > 0 || trim_now != TRIM_UNITY;
}

void darwin_trim_apply_s16(short *samples, int count, int channels, int rate) {
	if (channels < 1 || !trim_begin(rate)) {
		return;
	}
	for (int i = 0; i + channels <= count; i += channels) {
		int64_t gain = trim_step();
		for (int c = 0; c < channels; c++) {
			samples[i + c] = (short)(((int64_t)samples[i + c] * gain) >> 31);
		}
	}
}

void darwin_trim_apply_s32(int32_t *samples, int count, int channels, int rate) {
	if (channels < 1 || !trim_begin(rate)) {
		return;
	}
	for (int i = 0; i + channels <= count; i += channels) {
		int64_t gain = trim_step();
		for (int c = 0; c < channels; c++) {
			samples[i + c] = (int32_t)(((int64_t)samples[i + c] * gain) >> 31);
		}
	}
}
