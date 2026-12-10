#ifndef DARWINVOL_H
#define DARWINVOL_H

#include <stdbool.h>
#include <stdint.h>

// The RS2 II's volume law, from the top of its card's "Left Playback Volume".
//
// HiBy 1.2's sound card driver (x1600_hiby_rs2ii_sound_card.ko) tops the control at 100 and its NJU72315 driver
// has 51 steps, 0 to 50; the stock player counts 0..50 and writes that number. HiBy 1.3's tops it at 52, with 53
// steps: the two 4 dB steps at -80 and -76 dB became four of 2 dB. 1.3's player shows 0..100 and writes the chip
// index from its HDB list, taking a trim of up to 1.5 dB off the samples for the volumes in between
// (ANALOG_VOLUME_TRIM_DB10 in its ot_devices.json). Both lists are compiled in here; nothing is read at run time.
//
// A top of 52 is that law ("fine"). Any other top, and a card that cannot be read, is the 1.2 law, which is
// today's: the volume 0..100 inside, half of it shown and written. Keep the fallback this way round: it is the
// safe one. Today's law on 1.3's card writes 0..50 into a table two entries longer, so every level comes out 4 dB
// quieter and the top 4 dB short, never louder. The other way round is the dangerous one: 1.3's index read by
// 1.2's driver is 4 dB louder from index 13 up (1.2's table is two entries shorter there), so 1.3's law is chosen
// only on the one top that says it is 1.3's card. Every volume is a percent 0..100 inside either
// way; what changes is what a percent means on the jacks, so a level saved under one law is converted to the
// other by its level in dB, never by its number (darwin_volume_convert, darwin_volume_settle).
#define DARWIN_TOP_FINE 52
#define DARWIN_SCALE_HALF 50 // the scale key's value for the 1.2 law: the top the stock player counts to
#define DARWIN_SCALE_FINE 52

// The scale in force, once the card has been read: DARWIN_SCALE_HALF or DARWIN_SCALE_FINE.
void darwin_volume_set_top(long top);
int darwin_volume_scale(void);
bool darwin_volume_fine(void);

// What goes into "Playback Volume" for a percent under the law in force, and what is taken off the samples (in
// tenths of a dB, 0 or negative). The trim is 0 on the 1.2 law and wherever the chip is exactly at the level.
long darwin_volume_chip(int percent);
int darwin_volume_trim_db10(int percent);

// The level on the jacks at high gain, in tenths of a dB, for a percent under a scale (DARWIN_SCALE_*), the trim
// included; DARWIN_VOLUME_MUTE at 0. Middle and low gain sit 6 and 12 dB under at the top and differ only in the
// bottom steps, where the two drivers agree: a conversion by this level is the same at all three gains.
#define DARWIN_VOLUME_MUTE (-100000)
int darwin_volume_db10(int scale, int percent);

// A percent saved under one scale, as the percent at the same level under another. Every 1.2 level is exactly a
// 1.3 one; a 1.3 level between two 1.2 ones goes to the one below, so a conversion never makes a level louder.
int darwin_volume_convert(int from_scale, int to_scale, int percent);

// The number shown for a percent. On the 1.2 law half of it, as stock; on 1.3's the percent itself, or, while the
// samples cannot be trimmed (a DoP stream), the volume whose level the chip is at, which is the next one up with
// no trim: the level shown is the level played.
int darwin_volume_shown(int percent, bool untrimmed);

// The floor of the volume limit for the jacks: 10 percent on the 1.2 law is -104 dB, which is 5 on 1.3's.
int darwin_volume_limit_least(void);

// Once, before any level is used: the saved levels converted from the scale they were saved in (the config's
// "audio" "volume_scale", 50 when there is none) to the one in force, and the scale written beside them. The
// jacks' levels, their limits and Oasis's Volume at start are levels on the chip and are converted; USB-C and
// Bluetooth levels do not go through the chip and keep their numbers. Nothing is written when the scales agree.
// Returns the number of values converted.
int darwin_volume_settle(void);


// The trim taken off PCM samples going to the jacks under 1.3's law (see darwinvol.c): the target set from the
// volume, eased over a few milliseconds by the playback thread. COUNT is samples, all channels together.
void darwin_trim_set_db10(int db10);
int64_t darwin_trim_q31(int db10);
void darwin_trim_apply_s16(short *samples, int count, int channels, int rate);
void darwin_trim_apply_s32(int32_t *samples, int count, int channels, int rate);

#endif
