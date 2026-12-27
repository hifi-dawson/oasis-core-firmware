/* Quiet DSD test tracks for listening to what a player does at a DSD track's start and end (oasis-core-firmware issue 27):
 * three .dsf files that are one signal cut in three, so that nothing in the files themselves can be heard at a join.
 * Each is 2 s of silence, 11 s of a soft chord of its own, faded in and out, and 2 s of silence.
 *
 *   dsd-tracks make MULTIPLE FOLDER    MULTIPLE: 64, 128 or 256
 *   dsd-tracks look FILE FILE FILE     read back by Sonix's own dsd.c, as DoP: their silences, joins and level
 *
 *   gcc -std=gnu11 -O2 -Wall -Wextra -I $SONIX tools/dsd-tracks.c $SONIX/src/system/decode/dsd.c -lm -lpthread */
#include "src/system/decode/dsd.h"
#include <complex.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BLOCK 4096
#define ORDER 5
#define QUIET 2.0
#define CHORD 11.0
#define FADE 0.7
#define PEAK 0.03 /* of full modulation: about -24 dB of an SACD's 0 dB */
#ifndef DITHER
#define DITHER 0.1 /* enough that silence is noise as a recording's is, not 1-0-1-0; the modulator runs away at 0.5 */
#endif

/* --- The modulator: one bit, fifth order, its noise pushed up by at most 1.5 (Lee's rule), as its error fed back. -------- */

static double top[ORDER + 1], under[ORDER + 1]; /* the noise's transfer: (1 - 1/z)^5 over a Butterworth's poles */
static double poles(double cut) { /* and its gain at the very top */
    double complex p[ORDER + 1] = {1};
    double w = tan(M_PI * cut / 2);
    for (int k = 0; k < ORDER; k++) {
        double complex s = w / cexp(I * M_PI * (2 * k + ORDER + 1) / (2.0 * ORDER)); /* high pass */
        double complex z = (1 + s) / (1 - s);
        for (int i = ORDER; i > 0; i--)
            p[i] -= z * p[i - 1];
    }
    double at = 0;
    for (int i = 0; i <= ORDER; i++)
        under[i] = creal(p[i]), at += i % 2 ? -under[i] : under[i];
    return pow(2, ORDER) / at;
}
static void design(void) {
    double lo = 1e-4, hi = 0.5;
    for (int i = 0; i < 80; i++) {
        double mid = (lo + hi) / 2;
        if (poles(mid) < 1.5) lo = mid; else hi = mid;
    }
    top[0] = 1;
    for (int i = 1; i <= ORDER; i++)
        top[i] = -top[i - 1] * (ORDER - i + 1) / i;
}
static double errors[ORDER + 1], shaped[ORDER + 1], furthest;
static uint32_t dice = 2463534242u;
static double chance(void) { dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5; return dice / 4294967296.0 - 0.5; }
static bool bit(double in) {
    double w = 0;
    for (int k = 1; k <= ORDER; k++)
        w += (top[k] - under[k]) * errors[k] - under[k] * shaped[k];
    double y = in + w;
    bool one = y + DITHER * (chance() + chance()) >= 0;
    for (int k = ORDER; k > 1; k--)
        errors[k] = errors[k - 1], shaped[k] = shaped[k - 1];
    errors[1] = (one ? 1 : -1) - y, shaped[1] = w;
    if (fabs(y) > furthest) furthest = fabs(y);
    return one;
}

/* --- The files -------------------------------------------------------------------------------------------------------- */

static void little(unsigned char *p, uint64_t v, int n) { for (int i = 0; i < n; i++) p[i] = (unsigned char)(v >> (8 * i)); }
static int frame(unsigned char *p, const char *id, const char *text) { /* ID3v2.3, plain letters */
    int n = (int)strlen(text) + 1;
    memcpy(p, id, 4), p[4] = p[5] = 0, p[6] = (unsigned char)(n >> 8), p[7] = (unsigned char)n, p[8] = p[9] = p[10] = 0;
    memcpy(p + 11, text, (size_t)n - 1);
    return 10 + n;
}
static int make(int multiple, const char *folder) {
    static const double NOTES[3][3] = {{220.00, 277.18, 329.63}, {246.94, 293.66, 369.99}, {261.63, 329.63, 392.00}};
    uint32_t rate = 44100u * (uint32_t)multiple;
    uint64_t blocks = (uint64_t)((2 * QUIET + CHORD) * rate / 8 / BLOCK + 0.5), bits = blocks * BLOCK * 8;
    design();
    for (int t = 0; t < 3; t++) {
        char path[600], text[80];
        unsigned char tag[600] = "ID3\3", h[92] = {0}, block[BLOCK];
        int n = 10;
        snprintf(text, sizeof(text), "DSD%d test %d of 3", multiple, t + 1);
        n += frame(tag + n, "TIT2", text);
        snprintf(path, sizeof(path), "%s/%d %s.dsf", folder, t + 1, text);
        snprintf(text, sizeof(text), "DSD%d pop test", multiple);
        n += frame(tag + n, "TALB", text);
        n += frame(tag + n, "TPE1", "Oasis Core test"), n += frame(tag + n, "TPE2", "Oasis Core test");
        snprintf(text, sizeof(text), "%d/3", t + 1);
        n += frame(tag + n, "TRCK", text);
        tag[8] = (unsigned char)((n - 10) >> 7), tag[9] = (unsigned char)((n - 10) & 127);
        uint64_t data = blocks * 2 * BLOCK;
        memcpy(h, "DSD ", 4), little(h + 4, 28, 8), little(h + 12, sizeof h + data + (uint64_t)n, 8), little(h + 20, sizeof h + data, 8);
        memcpy(h + 28, "fmt ", 4), little(h + 32, 52, 8), little(h + 40, 1, 4), little(h + 48, 2, 4), little(h + 52, 2, 4);
        little(h + 56, rate, 4), little(h + 60, 1, 4), little(h + 64, bits, 8), little(h + 72, BLOCK, 4);
        memcpy(h + 80, "data", 4), little(h + 84, 12 + data, 8);
        FILE *f = fopen(path, "wbx");
        if (!f) { perror(path); return 1; }
        fwrite(h, 1, sizeof h, f);
        double complex at[3], step[3];
        for (int i = 0; i < 3; i++)
            at[i] = 1, step[i] = cexp(I * 2 * M_PI * NOTES[t][i] / rate);
        uint64_t s = 0;
        for (uint64_t b = 0; b < blocks; b++) {
            for (int i = 0; i < BLOCK; i++) {
                block[i] = 0;
                for (int k = 0; k < 8; k++, s++) {
                    double sec = (double)s / rate - QUIET, in = 0;
                    if (sec > 0 && sec < CHORD) {
                        double edge = fmin(sec, CHORD - sec), gain = edge < FADE ? (1 - cos(M_PI * edge / FADE)) / 2 : 1;
                        for (int v = 0; v < 3; v++)
                            in += cimag(at[v]), at[v] *= step[v];
                        in *= PEAK / 3 * gain;
                    }
                    block[i] |= (unsigned char)(bit(in) << k); /* a .dsf's first bit is its byte's lowest */
                }
            }
            fwrite(block, 1, BLOCK, f), fwrite(block, 1, BLOCK, f); /* both channels alike */
        }
        fwrite(tag, 1, (size_t)n, f);
        if (ferror(f) | fclose(f)) { perror(path); return 1; }
        printf("%s: %.2f s\n", path, (double)bits / rate);
    }
    printf("the modulator went no further than %.2f\n", furthest);
    return furthest > 8;
}

/* --- Read back --------------------------------------------------------------------------------------------------------- */

/* What can be heard of the bits: all above 20 kHz off, six poles, at the bits' own rate. */
typedef struct { double x1, x2, y1, y2, in, b1, b2; } Two;
static double low(Two *s, double x, double q, double rate) {
    if (s->in == 0) {
        double w = 2 * M_PI * 20000 / rate, a = sin(w) / (2 * q), c = cos(w), g = 1 + a;
        s->in = (1 - c) / 2 / g, s->b1 = 2 * c / g, s->b2 = (1 - a) / g;
    }
    double y = s->in * (x + 2 * s->x1 + s->x2) + s->b1 * s->y1 - s->b2 * s->y2;
    s->x2 = s->x1, s->x1 = x, s->y2 = s->y1, s->y1 = y;
    return y;
}
static int look(char **files) {
    static int32_t words[32768 * 2];
    static Two two[3];
    double chord[3] = {0}, silence[4] = {0}, square[4] = {0}, counted[4] = {0};
    int mark = -1, turns = 0, apart = 0;
    uint64_t total = 0, length = 0;
    int rate = 0;
    for (int t = 0; t < 3; t++) {
        dsd_file_t *d = dsd_open(files[t]);
        if (!d) { printf("%s: not read\n", files[t]); return 1; }
        rate = dsd_output_rate(d), length = dsd_total_frames(d);
        if (mark >= 0) dsd_set_dop_phase(d, mark);
        uint64_t n, got = 0;
        while ((n = dsd_read(d, 32768, words)) > 0)
            for (uint64_t i = 0; i < n; i++, got++, total++) {
                uint32_t w = (uint32_t)words[i * 2];
                int m = w >> 24 == 0xFA;
                turns += (mark >= 0 && m != mark) || (w >> 24 != 0xFA && w >> 24 != 0x05), mark = !m;
                apart += words[i * 2] != words[i * 2 + 1];
                double x = 0;
                for (int k = 0; k < 16; k++) {
                    x = low(&two[0], w >> (23 - k) & 1 ? 1 : -1, 0.5176, rate * 16.0);
                    x = low(&two[1], x, 0.7071, rate * 16.0), x = low(&two[2], x, 1.9319, rate * 16.0);
                }
                double sec = (double)got / rate;
                /* the silences: before the first, over the two joins and after the last, the filters' own start left out */
                int q = sec < QUIET - 0.01 ? t : sec > QUIET + CHORD + 0.05 ? t + 1 : -1;
                if (q >= 0 && total > (uint64_t)rate / 20)
                    silence[q] = fmax(silence[q], fabs(x)), square[q] += x * x, counted[q]++;
                else if (q < 0)
                    chord[t] = fmax(chord[t], fabs(x));
            }
        printf("%s: DSD%d, %llu frames of %llu, %.2f s\n", files[t], dsd_multiple(d), (unsigned long long)got, (unsigned long long)length, (double)got / rate);
        if (got != length) return 1;
        dsd_close(d);
    }
    static const char *const WHERE[] = {"before the first", "over the first join", "over the second join", "after the last"};
    bool ok = !turns && !apart;
    for (int q = 0; q < 4; q++) {
        printf("  silence %-20s most %6.1f dB, rms %6.1f dB\n", WHERE[q], 20 * log10(silence[q] + 1e-12), 10 * log10(square[q] / counted[q] + 1e-24));
        ok = ok && silence[q] < 1e-4; /* -80 dB */
    }
    for (int t = 0; t < 3; t++) {
        printf("  chord %d: most %.1f dB\n", t + 1, 20 * log10(chord[t]));
        ok = ok && chord[t] > PEAK * 0.7 && chord[t] < PEAK * 1.1;
    }
    printf("%s wrong markers=%d frames whose channels differ=%d\n", ok ? "DSD_TRACKS_OK" : "FAIL", turns, apart);
    return !ok;
}
int main(int c, char **v) {
    if (c == 4 && !strcmp(v[1], "make")) return make(atoi(v[2]), v[3]);
    if (c == 5 && !strcmp(v[1], "look")) return look(v + 2);
    return 64;
}
