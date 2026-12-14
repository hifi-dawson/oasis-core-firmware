/* Slow roll-off kept on the AP80 Pro Max (D387), the whole engine: Sonix's real audio.c and alsa-controls.c, built for
 * x86, play to a made-up card and converter. tools/filter-hold-e2e.sh builds and runs it, and says what it needs.
 *
 *   filter-hold-e2e <settings file> <A: 44.1 kHz WAV, 2 s> <B: the same> <C: 96 kHz FLAC> <D: a WAV shorter than the buffer>
 *
 * The converter does what codec_es9219_v2.ko does with register 7, whose top three bits are the filter (6 is Slow) and
 * whose bottom bit is the mute: "Digital Filter" writes it at once, the same value or not, and keeps a copy; a stream
 * that stops has 1 written to it at once, and one that starts 0, 100 ms later, neither from the copy. For each start it
 * prints how long the converter played on Fast, past those 100 ms, while Slow was chosen. */
#define _GNU_SOURCE
#include <alsa/asoundlib.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "src/system/audio/alsa-controls.h"
#include "src/system/audio/audio.h"
#include "src/system/core/config.h"
#include "src/system/device/sysinfo.h"

#define UNMUTE_MS 100 /* 10 jiffies at the stock kernel's HZ of 100 */
#define FAST_MS 120   /* the longest a start may stay on Fast once it is heard */

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* --- The player: an AP80 Pro Max -------------------------------------------------------------------------------- */

const sysinfo_model_t *__wrap_sysinfo_model(void) {
    static const sysinfo_model_t ap80 = {.name = "Hidizs AP80 Pro Max", .es9219 = true};
    return &ap80;
}

/* --- The converter ------------------------------------------------------------------------------------------------ */

static pthread_mutex_t chip = PTHREAD_MUTEX_INITIALIZER;
static int reg7, muting, pending, writes, from_player;
static double due;
static volatile pthread_t player; /* the thread that writes the stream */

static void queue_mute_work(int mute, double after) { /* queue_delayed_work(): one that is waiting stays as it is */
    pthread_mutex_lock(&chip);
    muting = mute;
    if (!pending) pending = 1, due = now() + after;
    pthread_mutex_unlock(&chip);
}
int __wrap_snd_ctl_open(snd_ctl_t **c, const char *name, int mode) { (void)name, (void)mode; *c = (snd_ctl_t *)&chip; return 0; }
int __wrap_snd_ctl_close(snd_ctl_t *c) { (void)c; return 0; }
int __wrap_snd_ctl_elem_write(snd_ctl_t *c, snd_ctl_elem_value_t *v) {
    (void)c;
    if (strcmp(snd_ctl_elem_value_get_name(v), "Digital Filter")) return 0;
    pthread_mutex_lock(&chip);
    reg7 = (snd_ctl_elem_value_get_integer(v, 0) == 6 ? 6 : 0) << 5;
    writes++;
    if (pthread_equal(pthread_self(), player)) from_player++;
    pthread_mutex_unlock(&chip);
    return 0;
}

/* --- The card ------------------------------------------------------------------------------------------------------- */

static snd_pcm_uframes_t buffer;
static unsigned rate;
static volatile snd_pcm_state_t state = SND_PCM_STATE_OPEN;
static size_t written;
static volatile double started;
static volatile int starts;
static volatile double fast_ms, heard_ms; /* of this start */
static int wrong, expect_slow = 1, writes_before;

static void start(void) {
    started = now();
    fast_ms = heard_ms = 0;
    writes_before = writes;
    starts++;
    state = SND_PCM_STATE_RUNNING;
    queue_mute_work(0, UNMUTE_MS / 1000.0);
}
static void stop(snd_pcm_state_t then, const char *why) {
    if (state == SND_PCM_STATE_RUNNING) {
        state = then;
        queue_mute_work(1, 0);
        int again = writes - writes_before;
        /* two for each start, and one the start before had left, in a run of seeks */
        int ok = (!expect_slow || fast_ms <= FAST_MS) && again <= 3;
        printf("  %s start %d at %u Hz, heard for %.0f ms: %.0f ms of it on Fast; the filter written %d times (%s)\n", ok ? "ok  " : "FAIL",
               starts, rate, heard_ms, fast_ms, again, why);
        fflush(stdout);
        wrong += !ok;
    }
    state = then;
    written = 0;
}
static void *converter(void *unused) { /* the driver's workqueue, and an ear */
    double last = now();
    for (;;) {
        usleep(1000);
        double t = now();
        pthread_mutex_lock(&chip);
        if (pending && t >= due) pending = 0, reg7 = muting;
        if (state == SND_PCM_STATE_RUNNING && t - started > UNMUTE_MS / 1000.0 + 0.005) {
            heard_ms += (t - last) * 1000;
            if (reg7 >> 5 != 6) fast_ms += (t - last) * 1000;
        }
        pthread_mutex_unlock(&chip);
        last = t;
    }
    return unused;
}
static size_t played(void) {
    if (state != SND_PCM_STATE_RUNNING) return 0;
    size_t n = (size_t)((now() - started) * rate);
    if (n >= written) {
        size_t all = written;
        stop(SND_PCM_STATE_XRUN, "ran dry");
        written = all;
        return all;
    }
    return n;
}

int __real_snd_pcm_hw_params(snd_pcm_t *p, snd_pcm_hw_params_t *h);
int __wrap_snd_pcm_hw_params(snd_pcm_t *p, snd_pcm_hw_params_t *h) {
    int e = __real_snd_pcm_hw_params(p, h);
    snd_pcm_hw_params_get_rate(h, &rate, NULL);
    snd_pcm_hw_params_get_buffer_size(h, &buffer);
    stop(SND_PCM_STATE_PREPARED, "reopened");
    return e;
}
int __wrap_snd_pcm_prepare(snd_pcm_t *p) { (void)p; stop(SND_PCM_STATE_PREPARED, "prepared"); return 0; }
int __wrap_snd_pcm_drop(snd_pcm_t *p) { (void)p; stop(SND_PCM_STATE_SETUP, "dropped"); return 0; }
int __wrap_snd_pcm_start(snd_pcm_t *p) { (void)p; start(); return 0; }
int __wrap_snd_pcm_drain(snd_pcm_t *p) {
    (void)p;
    while (state == SND_PCM_STATE_RUNNING && (now() - started) * rate < (double)written) usleep(2000);
    stop(SND_PCM_STATE_SETUP, "played out");
    return 0;
}
int __real_snd_pcm_close(snd_pcm_t *p);
int __wrap_snd_pcm_close(snd_pcm_t *p) { stop(SND_PCM_STATE_OPEN, "closed"); return __real_snd_pcm_close(p); }
snd_pcm_state_t __wrap_snd_pcm_state(snd_pcm_t *p) { (void)p; played(); return state; }
snd_pcm_sframes_t __wrap_snd_pcm_avail_update(snd_pcm_t *p) { (void)p; return (snd_pcm_sframes_t)(buffer - (written - played())); }
int __wrap_snd_pcm_delay(snd_pcm_t *p, snd_pcm_sframes_t *d) { (void)p; *d = (snd_pcm_sframes_t)(written - played()); return 0; }
snd_pcm_sframes_t __wrap_snd_pcm_writei(snd_pcm_t *p, const void *data, snd_pcm_uframes_t n) {
    (void)p, (void)data;
    player = pthread_self();
    for (snd_pcm_uframes_t i = 0; i < n; i++) {
        while (written - played() >= buffer) usleep(2000);
        if (state == SND_PCM_STATE_XRUN) return i ? (snd_pcm_sframes_t)i : -EPIPE;
        if (++written == buffer && state == SND_PCM_STATE_PREPARED) start();
    }
    return (snd_pcm_sframes_t)n;
}

/* --- What is played -------------------------------------------------------------------------------------------------- */

static void say(const char *s) { printf("%s\n", s); fflush(stdout); }
static void ended(void) { while (!audio_take_completion()) usleep(5000); }

int main(int c, char **v) {
    if (c != 6) return 64;
    pthread_t t;
    pthread_create(&t, NULL, converter, NULL);
    config_init(v[1]);
    audio_init();
    audio_set_gapless(true);
    say("Slow chosen, as it is kept, before anything plays");
    set_dac_filter(6);
    say("A, and B as it ends: one start, gapless");
    audio_play(v[2]); ended();
    audio_play(v[3]); ended();
    say("C, at another rate");
    audio_play(v[4]); usleep(2000000);
    say("a seek"); audio_seek(4); usleep(2000000);
    say("seeks, one after another"); for (int i = 0; i < 6; i++) audio_seek(1 + i % 3), usleep(220000);
    usleep(1500000);
    say("a pause and play"); audio_pause(); usleep(400000); audio_resume(); usleep(2000000);
    say("D, shorter than the buffer, started by hand");
    audio_play(v[5]); ended(); usleep(1800000);
    say("another source: AirPlay, a phone, DAC mode");
    audio_external_begin(44100, 2, 16);
    static const short quiet[441 * 2];
    for (int i = 0; i < 250; i++) audio_external_write(quiet, 441);
    audio_external_end();
    player = 0; /* that was this thread, which also chooses the filter */
    say("Fast chosen, then Slow 40 ms into a stream, before the driver's unmute");
    expect_slow = 0;
    set_dac_filter(0);
    usleep(1200000); /* past whatever the last start had left to write */
    int before = writes, seen = starts;
    audio_play(v[4]);
    while (starts == seen) usleep(1000);
    usleep(1500000);
    if (writes != before) wrong++, say("  FAIL the filter written again with Fast chosen");
    seen = starts;
    audio_seek(2);
    while (starts == seen) usleep(1000);
    usleep(40000);
    expect_slow = 1;
    set_dac_filter(6);
    fast_ms = 0;
    writes_before = writes; /* that one was asked for */
    usleep(1500000);
    say("back to Fast, 40 ms into a stream: it stays so");
    seen = starts;
    audio_seek(1);
    while (starts == seen) usleep(1000);
    usleep(40000);
    expect_slow = 0;
    set_dac_filter(0);
    usleep(1500000);
    if (reg7 != 0) wrong++, say("  FAIL the converter is not on Fast");
    audio_stop(); usleep(500000);
    if (from_player) wrong++, printf("  FAIL %d writes to the converter from the thread that plays\n", from_player);
    printf("%s starts=%d wrong=%d\n", wrong || starts < 12 ? "FAIL" : "OASIS_FILTER_HOLD_ENGINE_OK", starts, wrong);
    fflush(stdout);
    _exit(wrong || starts < 12);
}
