#ifndef BTFORMAT_H
#define BTFORMAT_H

#include <stddef.h>
#include <stdint.h>

// The samples of a stream received from a phone, as bluealsa hands them over,
// and as the DAC takes them.
//
// bluealsa decodes SBC, AAC and aptX to 16 bits, aptX HD to 24 and, from 4.3,
// LDAC to 32. Its 24-bit samples are not packed three bytes to a sample: each
// sits in the low three bytes of a 32-bit word, ALSA's S24_LE, so a stereo
// frame is eight bytes, not six. Read as six, every frame after the first is
// taken from the wrong place, and aptX HD comes out as noise.
//
// The DAC takes 32-bit words, so a narrower sample is moved up to the top of
// one: 16 bits by 16, 24 by 8. Nothing is scaled, so the level is the sender's.

// The bytes one sample takes in what bluealsa hands over; 0 for a width this
// receiver does not read.
static inline unsigned btformat_sample_bytes(unsigned bits) {
	switch (bits) {
	case 16:
		return 2;
	case 24:
	case 32:
		return 4;
	default:
		return 0;
	}
}

// Sample `i` of `src`, `bits` wide, as a 32-bit word for the DAC.
static inline int32_t btformat_widen(const void *src, size_t i, unsigned bits) {
	if (bits == 16) {
		return (int32_t)((uint32_t)(uint16_t)((const int16_t *)src)[i] << 16);
	}
	if (bits == 24) {
		// The word's top byte is the sign's extension or nothing: shifted out.
		return (int32_t)((uint32_t)((const int32_t *)src)[i] << 8);
	}
	return ((const int32_t *)src)[i];
}

#endif
