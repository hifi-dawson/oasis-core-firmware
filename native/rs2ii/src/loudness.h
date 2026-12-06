#ifndef OASIS_LOUDNESS_H
#define OASIS_LOUDNESS_H
/* Loudness as ITU-R BS.1770-4 and EBU R128 measure it, which is what ReplayGain 2.0 is
 * worked out from (D148): each channel through the K-weighting filter, its power over
 * blocks of 400 ms every 100 ms, and the blocks gated, absolutely at -70 LUFS and then
 * at 10 LU under what is left, before they are averaged. Plain C with no Sonix in it,
 * so the demo's checks test it too. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LOUD_CHANNELS 8
#define LOUD_NONE (-1000.0) /* nothing to measure: silence, or under 400 ms */

typedef struct {
    double b0, b1, b2, a1, a2;
} LoudBiquad;

typedef struct {
    int rate, channels, hop; /* hop: the frames in 100 ms */
    LoudBiquad shelf, pass;
    double z[LOUD_CHANNELS][4]; /* each channel's two filters, two states each */
    double weight[LOUD_CHANNELS];
    double sub[4];   /* the last four 100 ms sums, weighted across the channels */
    long subs;       /* how many there have been */
    int filled;      /* frames into the one being summed */
    double acc;
    float *blocks;   /* each block's mean weighted square: one every 100 ms */
    size_t count, cap;
    double peak;     /* the largest sample, from 0 to 1 */
    uint64_t frames;
} Loudness;

bool loud_init(Loudness *l, int rate, int channels);
/* Interleaved samples, left-justified in 32 bits, as Sonix's decoder gives them. */
void loud_feed_s32(Loudness *l, const int32_t *pcm, size_t frames);
void loud_free(Loudness *l);
/* Gated, in LUFS, of any blocks: one track's, or an album's gathered together. */
double loud_integrated(const float *blocks, size_t count);
/* A track's blocks added to an album's. */
bool loud_append(Loudness *album, const Loudness *track);
/* 0 when the filters and the gating give what the standard says they should. */
int loudness_self_test(void);
#endif
