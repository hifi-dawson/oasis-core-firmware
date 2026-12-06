#include "loudness.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* The two stages of K-weighting, for any sample rate: a shelf of about +4 dB from 1.5 kHz,
 * then a high-pass near 38 Hz. These are BS.1770's own figures, as libebur128 works them
 * out for rates other than 48 kHz. In double precision: at 44.1 kHz the high-pass's poles
 * sit close enough to the unit circle that floats would drift. */
static void shelf_design(LoudBiquad *q, double fs) {
    const double f0 = 1681.974450955533, gain = 3.999843853973347, quality = 0.7071752369554196;
    double k = tan(M_PI * f0 / fs), vh = pow(10.0, gain / 20.0), vb = pow(vh, 0.4996667741545416);
    double a0 = 1.0 + k / quality + k * k;
    q->b0 = (vh + vb * k / quality + k * k) / a0;
    q->b1 = 2.0 * (k * k - vh) / a0;
    q->b2 = (vh - vb * k / quality + k * k) / a0;
    q->a1 = 2.0 * (k * k - 1.0) / a0;
    q->a2 = (1.0 - k / quality + k * k) / a0;
}
static void pass_design(LoudBiquad *q, double fs) {
    const double f0 = 38.13547087602444, quality = 0.5003270373238773;
    double k = tan(M_PI * f0 / fs), a0 = 1.0 + k / quality + k * k;
    q->b0 = 1.0;
    q->b1 = -2.0;
    q->b2 = 1.0;
    q->a1 = 2.0 * (k * k - 1.0) / a0;
    q->a2 = (1.0 - k / quality + k * k) / a0;
}

bool loud_init(Loudness *l, int rate, int channels) {
    memset(l, 0, sizeof(*l));
    if (rate < 8000 || channels < 1 || channels > LOUD_CHANNELS)
        return false;
    l->rate = rate;
    l->channels = channels;
    l->hop = rate / 10;
    shelf_design(&l->shelf, rate);
    pass_design(&l->pass, rate);
    for (int c = 0; c < channels; c++)
        l->weight[c] = 1.0;
    if (channels == 1)
        l->weight[0] = 2.0; /* mono as dual mono, heard in both ears, as ReplayGain 2.0 has it */
    if (channels == 6) {    /* 5.1: no LFE, and the surrounds 1.5 dB up, BS.1770's weights */
        l->weight[3] = 0.0;
        l->weight[4] = l->weight[5] = 1.41;
    }
    return true;
}

static double run(const LoudBiquad *q, double *z, double x) {
    double y = q->b0 * x + z[0];
    z[0] = q->b1 * x - q->a1 * y + z[1];
    z[1] = q->b2 * x - q->a2 * y;
    return y;
}

static bool add_block(Loudness *l, float energy) {
    if (l->count == l->cap) {
        size_t cap = l->cap ? l->cap * 2 : 4096;
        float *more = realloc(l->blocks, cap * sizeof(float));
        if (!more)
            return false;
        l->blocks = more;
        l->cap = cap;
    }
    l->blocks[l->count++] = energy;
    return true;
}

void loud_feed_s32(Loudness *l, const int32_t *pcm, size_t frames) {
    const double scale = 1.0 / 2147483648.0;
    for (size_t f = 0; f < frames; f++) {
        double sum = 0.0;
        for (int c = 0; c < l->channels; c++) {
            double x = pcm[f * (size_t)l->channels + (size_t)c] * scale, a = fabs(x);
            if (a > l->peak)
                l->peak = a;
            double y = run(&l->pass, &l->z[c][2], run(&l->shelf, &l->z[c][0], x));
            sum += l->weight[c] * y * y;
        }
        l->acc += sum;
        if (++l->filled == l->hop) {
            l->sub[l->subs % 4] = l->acc;
            l->subs++;
            l->acc = 0.0;
            l->filled = 0;
            if (l->subs >= 4)
                add_block(l, (float)((l->sub[0] + l->sub[1] + l->sub[2] + l->sub[3]) / (4.0 * l->hop)));
        }
    }
    l->frames += frames;
}

void loud_free(Loudness *l) {
    free(l->blocks);
    l->blocks = NULL;
    l->count = l->cap = 0;
}

double loud_integrated(const float *blocks, size_t count) {
    const double absolute = pow(10.0, (-70.0 + 0.691) / 10.0);
    double sum = 0.0;
    size_t n = 0;
    for (size_t i = 0; i < count; i++)
        if (blocks[i] > absolute) {
            sum += blocks[i];
            n++;
        }
    if (!n)
        return LOUD_NONE;
    double relative = sum / (double)n * 0.1; /* 10 LU under the loudness of what passed the first gate */
    sum = 0.0;
    n = 0;
    for (size_t i = 0; i < count; i++)
        if (blocks[i] > absolute && blocks[i] > relative) {
            sum += blocks[i];
            n++;
        }
    return n ? -0.691 + 10.0 * log10(sum / (double)n) : LOUD_NONE;
}

bool loud_append(Loudness *album, const Loudness *track) {
    for (size_t i = 0; i < track->count; i++)
        if (!add_block(album, track->blocks[i]))
            return false;
    if (track->peak > album->peak)
        album->peak = track->peak;
    return true;
}

/* ---- What it should give, to the standard ---- */

static void tone(Loudness *l, double amplitude, double seconds) {
    int32_t buf[1024 * LOUD_CHANNELS];
    long total = (long)(seconds * l->rate), done = 0;
    while (done < total) {
        int n = total - done < 1024 ? (int)(total - done) : 1024;
        for (int f = 0; f < n; f++) {
            double v = amplitude * sin(2.0 * M_PI * 997.0 * (double)(done + f) / l->rate);
            for (int c = 0; c < l->channels; c++)
                buf[f * l->channels + c] = (int32_t)lrint(v * 2147483647.0);
        }
        loud_feed_s32(l, buf, (size_t)n);
        done += n;
    }
}
static int near(const char *what, double got, double want, double within) {
    if (fabs(got - want) <= within)
        return 0;
    printf("OASIS_LOUDNESS_FAIL %s: %.4f, wanted %.4f\n", what, got, want);
    return 1;
}
int loudness_self_test(void) {
    int bad = 0;
    Loudness a, b, album;
    /* BS.1770's own coefficients at 48 kHz */
    loud_init(&a, 48000, 2);
    bad += near("shelf b0", a.shelf.b0, 1.53512485958697, 1e-6);
    bad += near("shelf b1", a.shelf.b1, -2.69169618940638, 1e-6);
    bad += near("shelf b2", a.shelf.b2, 1.19839281085285, 1e-6);
    bad += near("shelf a1", a.shelf.a1, -1.69065929318241, 1e-6);
    bad += near("shelf a2", a.shelf.a2, 0.73248077421585, 1e-6);
    bad += near("high-pass a1", a.pass.a1, -1.99004745483398, 1e-6);
    bad += near("high-pass a2", a.pass.a2, 0.99007225036621, 1e-6);
    /* A 997 Hz tone at -20 dBFS in both channels is -20 LUFS */
    tone(&a, 0.1, 10.0);
    bad += near("tone, 48 kHz", loud_integrated(a.blocks, a.count), -20.0, 0.05);
    bad += near("its peak", a.peak, 0.1, 0.001);
    loud_free(&a);
    loud_init(&a, 44100, 2);
    tone(&a, 0.1, 10.0);
    bad += near("tone, 44.1 kHz", loud_integrated(a.blocks, a.count), -20.0, 0.05);
    /* silence after it is gated away; the three blocks across the join still count, and
     * pull it 0.07 dB down, as they should */
    tone(&a, 0.0, 10.0);
    bad += near("tone then silence", loud_integrated(a.blocks, a.count), -20.066, 0.03);
    loud_free(&a);
    /* mono counts twice */
    loud_init(&a, 44100, 1);
    tone(&a, 0.1, 10.0);
    bad += near("mono", loud_integrated(a.blocks, a.count), -20.0, 0.05);
    loud_free(&a);
    /* 20 dB quieter for as long: under the relative gate, so left out */
    loud_init(&a, 44100, 2);
    tone(&a, 0.1, 10.0);
    tone(&a, 0.01, 10.0);
    bad += near("relative gate", loud_integrated(a.blocks, a.count), -20.0, 0.2);
    loud_free(&a);
    /* An album of a -20 and a -30 track: both pass the gate, and average as power */
    loud_init(&a, 44100, 2);
    loud_init(&b, 44100, 2);
    loud_init(&album, 44100, 2);
    tone(&a, 0.1, 10.0);
    tone(&b, 0.1 / sqrt(10.0), 10.0);
    bad += near("track at -30", loud_integrated(b.blocks, b.count), -30.0, 0.05);
    loud_append(&album, &a);
    loud_append(&album, &b);
    bad += near("album", loud_integrated(album.blocks, album.count), -20.0 + 10.0 * log10(0.55), 0.1);
    bad += near("album peak", album.peak, 0.1, 0.001);
    loud_free(&a);
    loud_free(&b);
    loud_free(&album);
    /* nothing to measure */
    loud_init(&a, 44100, 2);
    tone(&a, 0.0, 2.0);
    bad += near("silence", loud_integrated(a.blocks, a.count), LOUD_NONE, 0.0);
    loud_free(&a);
    if (!bad)
        puts("OASIS_LOUDNESS_OK bs1770 gating album");
    return bad;
}
