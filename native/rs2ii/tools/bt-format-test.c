// The samples of a stream received from a phone, read as bluealsa hands them over and widened for the DAC: Sonix's
// btformat.h (D398). aptX HD arrives as 24-bit samples each in a 32-bit word (ALSA's S24_LE); read as packed three-byte
// samples, every frame after the first was taken from the wrong place and the sound was noise.
//
//   gcc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -I $SONIX tools/bt-format-test.c -o bt-format-test
#include "src/system/bluetooth/btformat.h"

#include <stdio.h>
#include <string.h>

static int checks, failed;

static void check(int ok, const char *what) {
	checks++;
	if (!ok) {
		failed++;
		fprintf(stderr, "FAILED: %s\n", what);
	}
}

// A stereo stream of `frames` frames, as the bytes bluealsa writes, read the way btreceiver.c reads it: frames of
// channels * btformat_sample_bytes(bits) bytes, each sample widened.
static void read_stream(const unsigned char *bytes, size_t frames, unsigned bits, int32_t *out) {
	unsigned char chunk[64];
	size_t frame = 2 * btformat_sample_bytes(bits);
	memcpy(chunk, bytes, frames * frame);
	for (size_t i = 0; i < frames * 2; i++) {
		out[i] = btformat_widen(chunk, i, bits);
	}
}

int main(void) {
	check(btformat_sample_bytes(16) == 2, "16-bit samples take two bytes");
	check(btformat_sample_bytes(24) == 4, "24-bit samples take four bytes, not three");
	check(btformat_sample_bytes(32) == 4, "32-bit samples take four bytes");
	check(btformat_sample_bytes(8) == 0 && btformat_sample_bytes(0) == 0 && btformat_sample_bytes(20) == 0,
		  "other widths are not read");

	int16_t s16[] = {0, 1, -1, 32767, -32768};
	check(btformat_widen(s16, 0, 16) == 0, "16: silence");
	check(btformat_widen(s16, 1, 16) == 0x10000, "16: the least step at bit 16");
	check(btformat_widen(s16, 2, 16) == (int32_t)0xFFFF0000u, "16: -1");
	check(btformat_widen(s16, 3, 16) == 0x7FFF0000, "16: full scale up");
	check(btformat_widen(s16, 4, 16) == (int32_t)0x80000000u, "16: full scale down");

	// The word's top byte sign-extended, as the plugin may hand it, or left at nothing: the same sample either way.
	int32_t s24[] = {0, 1, -1, 0x007FFFFF, (int32_t)0xFF800000u, 0x00800000, 0x00FFFFFF};
	check(btformat_widen(s24, 0, 24) == 0, "24: silence");
	check(btformat_widen(s24, 1, 24) == 0x100, "24: the least step at bit 8");
	check(btformat_widen(s24, 2, 24) == (int32_t)0xFFFFFF00u, "24: -1, sign-extended");
	check(btformat_widen(s24, 6, 24) == (int32_t)0xFFFFFF00u, "24: -1, top byte empty");
	check(btformat_widen(s24, 3, 24) == 0x7FFFFF00, "24: full scale up");
	check(btformat_widen(s24, 4, 24) == (int32_t)0x80000000u, "24: full scale down, sign-extended");
	check(btformat_widen(s24, 5, 24) == (int32_t)0x80000000u, "24: full scale down, top byte empty");

	int32_t s32[] = {0x12345678, (int32_t)0x80000001u};
	check(btformat_widen(s32, 0, 32) == 0x12345678 && btformat_widen(s32, 1, 32) == (int32_t)0x80000001u,
		  "32: as it came");

	// aptX HD as it arrives: three stereo frames of S24_LE, left 0x123456, -2, 0x7FFFFF and right -0x123456, 3, -1.
	const unsigned char hd[] = {
		0x56, 0x34, 0x12, 0x00, 0xAA, 0xCB, 0xED, 0xFF, // frame 1
		0xFE, 0xFF, 0xFF, 0xFF, 0x03, 0x00, 0x00, 0x00, // frame 2
		0xFF, 0xFF, 0x7F, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, // frame 3
	};
	int32_t got[6];
	read_stream(hd, 3, 24, got);
	const int32_t want[6] = {0x12345600, (int32_t)0xEDCBAA00u, (int32_t)0xFFFFFE00u, 0x300, 0x7FFFFF00, (int32_t)0xFFFFFF00u};
	check(memcmp(got, want, sizeof(want)) == 0, "aptX HD: every frame in its place, each channel its own");

	// SBC, AAC and aptX as they arrive: two stereo frames of S16_LE.
	const unsigned char sbc[] = {0x34, 0x12, 0xCC, 0xED, 0xFF, 0x7F, 0x00, 0x80};
	read_stream(sbc, 2, 16, got);
	const int32_t want16[4] = {0x12340000, (int32_t)0xEDCC0000u, 0x7FFF0000, (int32_t)0x80000000u};
	check(memcmp(got, want16, sizeof(want16)) == 0, "16-bit: every frame in its place");

	if (failed) {
		fprintf(stderr, "%d of %d checks failed\n", failed, checks);
		return 1;
	}
	printf("BT_FORMAT_TEST_OK %d checks\n", checks);
	return 0;
}
