/* An MQA track told by its tags as it plays (D423): Oasis's own library (lib_sonix.c) on Sonix's whole engine, built for
 * x86, gapless, to a made-up card that takes its samples in real time. tools/mqa-gapless-test.sh builds and runs it.
 *
 *   mqa-gapless-test <card folder>    its Files folder: 1.flac and 3.flac tagged as MQA, 2.flac not, disc.cue over 3.flac
 *
 * Each file is one steady level, twice the one before, so the card knows which is being heard. At every look the mark must
 * be the named track's own, and the name may run ahead of what is heard by no more than the card holds. */
#define _GNU_SOURCE
#include <alsa/asoundlib.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "lib.h"
#include "sonix_glue.h"
#include "src/system/audio/audio.h"
#include "src/system/playback/playlist.h"

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* --- The card ---------------------------------------------------------------------------------------------------- */

static pthread_mutex_t card = PTHREAD_MUTEX_INITIALIZER;
static snd_pcm_uframes_t buffer;
static unsigned rate;
static int sample_bytes, opens;
static snd_pcm_state_t state = SND_PCM_STATE_OPEN;
static size_t written;
static double started;
static struct {
    size_t from;
    double level;
} heard_from[64]; /* where each level began, in frames since the card started */
static int levels;

static size_t played(void) { /* under the lock */
    if (state != SND_PCM_STATE_RUNNING)
        return 0;
    size_t n = (size_t)((now() - started) * rate);
    return n < written ? n : written;
}
static void stop(snd_pcm_state_t then) {
    pthread_mutex_lock(&card);
    state = then;
    written = 0;
    levels = 0;
    pthread_mutex_unlock(&card);
}
static double level_heard(void) {
    pthread_mutex_lock(&card);
    size_t at = played();
    double level = 0;
    for (int i = 0; i < levels && heard_from[i].from <= at; i++)
        level = heard_from[i].level;
    pthread_mutex_unlock(&card);
    return level;
}
static double sample(const uint8_t *p) {
    if (sample_bytes == 2)
        return *(const int16_t *)p / 32768.0;
    if (sample_bytes == 3)
        return (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) / 2147483648.0;
    return *(const int32_t *)p / 2147483648.0;
}
int __real_snd_pcm_hw_params(snd_pcm_t *p, snd_pcm_hw_params_t *h);
int __wrap_snd_pcm_hw_params(snd_pcm_t *p, snd_pcm_hw_params_t *h) {
    int e = __real_snd_pcm_hw_params(p, h);
    snd_pcm_hw_params_get_rate(h, &rate, NULL);
    snd_pcm_hw_params_get_buffer_size(h, &buffer);
    snd_pcm_format_t f;
    snd_pcm_hw_params_get_format(h, &f);
    sample_bytes = snd_pcm_format_physical_width(f) / 8;
    opens++;
    stop(SND_PCM_STATE_PREPARED);
    return e;
}
int __wrap_snd_pcm_prepare(snd_pcm_t *p) { (void)p; stop(SND_PCM_STATE_PREPARED); return 0; }
int __wrap_snd_pcm_drop(snd_pcm_t *p) { (void)p; stop(SND_PCM_STATE_SETUP); return 0; }
static void start(void) { started = now(); state = SND_PCM_STATE_RUNNING; }
int __wrap_snd_pcm_start(snd_pcm_t *p) { (void)p; pthread_mutex_lock(&card); start(); pthread_mutex_unlock(&card); return 0; }
int __wrap_snd_pcm_drain(snd_pcm_t *p) {
    (void)p;
    for (bool left = true; left; usleep(2000)) {
        pthread_mutex_lock(&card);
        left = state == SND_PCM_STATE_RUNNING && played() < written;
        pthread_mutex_unlock(&card);
    }
    stop(SND_PCM_STATE_SETUP);
    return 0;
}
int __real_snd_pcm_close(snd_pcm_t *p);
int __wrap_snd_pcm_close(snd_pcm_t *p) { stop(SND_PCM_STATE_OPEN); return __real_snd_pcm_close(p); }
snd_pcm_state_t __wrap_snd_pcm_state(snd_pcm_t *p) { (void)p; return state; }
static snd_pcm_sframes_t held(void) {
    pthread_mutex_lock(&card);
    size_t n = written - played();
    pthread_mutex_unlock(&card);
    return (snd_pcm_sframes_t)n;
}
snd_pcm_sframes_t __wrap_snd_pcm_avail_update(snd_pcm_t *p) { (void)p; return (snd_pcm_sframes_t)buffer - held(); }
int __wrap_snd_pcm_delay(snd_pcm_t *p, snd_pcm_sframes_t *d) { (void)p; *d = held(); return 0; }
snd_pcm_sframes_t __wrap_snd_pcm_writei(snd_pcm_t *p, const void *data, snd_pcm_uframes_t n) {
    (void)p;
    for (snd_pcm_uframes_t i = 0; i < n; i++) {
        while (held() >= (snd_pcm_sframes_t)buffer)
            usleep(2000);
        pthread_mutex_lock(&card);
        double v = fabs(sample((const uint8_t *)data + i * 2 * (size_t)sample_bytes)), was = levels ? heard_from[levels - 1].level : 0;
        if (v > 0.0001 && fabs(v - was) > 0.2 * was && levels < 64) {
            heard_from[levels].from = written;
            heard_from[levels++].level = v;
        }
        if (++written == buffer && state == SND_PCM_STATE_PREPARED)
            start();
        pthread_mutex_unlock(&card);
    }
    return (snd_pcm_sframes_t)n;
}

/* --- What is played ------------------------------------------------------------------------------------------------ */

int main(int c, char **v) {
    if (c != 2 || chdir(v[1]))
        return 64;
    char config[600], data[600], files[600];
    snprintf(config, sizeof(config), "%s/config.ini", v[1]);
    snprintf(data, sizeof(data), "%s/.oasis", v[1]);
    snprintf(files, sizeof(files), "%s/Files", v[1]);
    lib_sonix_kept_config = config;
    if (!lib_sonix_open(v[1], data))
        return puts("FAIL the library would not open"), 1;
    audio_set_gapless(true);
    static const char *const NAMES[] = {"1.flac", "2.flac", "3.flac", "disc.cue?track=1", "2.flac"};
    static const char *const TITLES[] = {"One", "Two", "Three", NULL, "Two"};
    static const bool MQA[] = {true, false, true, true, false};
    if (!lib_sonix.file_play(files, NAMES, 5, 0))
        return puts("FAIL not played"), 1;
    int wrong = 0, place = -1, seen = 0, formats = 0, parts = 0, looks = 0;
    double began = now(), named_at = 0, heard = 0, ahead_most = 0;
    while (now() - began < 40) {
        gui_post_service();
        lib_sonix.poll(38);
        int track = lib_sonix.now_track(), at = playlist_current_index();
        double level = level_heard();
        if (heard > 0 && level > 0 && fabs(level - heard) > 0.2 * heard) { /* heard changing, after its name */
            double ahead = now() - named_at;
            printf("  heard changing %.2f s after the name\n", ahead);
            if (ahead > ahead_most)
                ahead_most = ahead;
        }
        if (level > 0)
            heard = level;
        if (track >= 0) {
            const char *title = lib_sonix.title((Item){ITEM_TRACK, track});
            char format[48];
            lib_sonix.format(format, sizeof(format));
            static char shown[256];
            static bool mark;
            if (strcmp(shown, title) || mark != lib_sonix.now_mqa()) {
                snprintf(shown, sizeof(shown), "%s", title);
                mark = lib_sonix.now_mqa();
                place++;
                named_at = now();
                bool ok = place < 5 && (!TITLES[place] || !strcmp(title, TITLES[place])) && mark == MQA[place];
                printf("%s %.2f s: \"%s\", %s (queue %d)\n", ok ? "ok  " : "FAIL", now() - began, title, mark ? "MQA" : "not MQA", at);
                wrong += !ok;
                seen++;
            }
            if (format[0]) {
                formats++;
                /* For a moment as a track starts the rate is still the last one's and the codec not known yet. */
                if (!strcmp(format, "44.1 kHz"))
                    parts++;
                else if (strcmp(format, "FLAC \xC2\xB7 24-bit \xC2\xB7 44.1 kHz"))
                    wrong++, printf("FAIL the format \"%s\"\n", format);
            }
            looks++;
        }
        if (place >= 4 && lib_sonix.elapsed() >= 2)
            break;
        usleep(10000);
    }
    bool gapless = opens == 1, near = ahead_most <= (double)buffer / rate + 0.25;
    printf("the card opened %d time(s), holding %.2f s; %d looks, %d with a format, %d of them the rate alone\n", opens, (double)buffer / rate, looks,
           formats, parts);
    bool good = !wrong && seen == 5 && gapless && near && formats > 0;
    printf("%s\n", good ? "OASIS_MQA_GAPLESS_OK" : "FAIL");
    fflush(stdout);
    _exit(!good);
}
