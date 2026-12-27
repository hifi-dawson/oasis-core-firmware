/* One DSD track after another of the same format on one open stream, as HiBy's player has it (oasis-core-firmware
 * issue 27), through the whole engine: Sonix's real audio.c, decode.c and dsd.c, built for x86, gapless, on a made-up
 * RS2 II's own card that takes its samples in real time. tools/dsd-stream-test.sh builds and runs it.
 *
 *   dsd-stream-test PART SETTINGS FOLDER    PART: 1 to 17; FOLDER: where the part's made files go
 *
 * What the card may never get: a sample of music while its converter is told DSD, a DoP word while it is told PCM, or
 * either change while its stream is open. A DoP stream's markers turn at every frame, over a join or a cut too. And it
 * may never run out while the converter is told DSD: HiBy's driver (soc_aic.ko) clears what has been played to zeros,
 * which are silence as PCM and not as DSD, and those are what it plays until it is stopped. That driver learns
 * where the card is once a period, so what it says is still queued can be up to a period too much, here too. */
#define _GNU_SOURCE
#include <alsa/asoundlib.h>
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "src/system/audio/audio.h"
#include "src/system/core/config.h"
#include "src/system/decode/dsd.h"
#include "src/system/device/sysinfo.h"

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
const sysinfo_model_t *__wrap_sysinfo_model(void) {
    static const sysinfo_model_t rs2 = {.name = "HiBy RS2 II", .darwin = true};
    return &rs2;
}

/* --- The card ------------------------------------------------------------------------------------------------------- */

#define KEPT (16 * 1024 * 1024) /* frames, of all that was written */
static pthread_mutex_t bench = PTHREAD_MUTEX_INITIALIZER;
static snd_pcm_t *open_now;
static snd_pcm_state_t state = SND_PCM_STATE_OPEN;
static snd_pcm_format_t format;
static snd_pcm_uframes_t buffer, period;
static unsigned rate;
static double queued_at; /* the queue as it was at that time */
static double queued; /* truly */
static double run; /* played since the stream started: a period is told of when it is over */
static int32_t *kept; /* the left channel's words, their 24 bits at the bottom */
static size_t frames;
static int opens, closes, starts, ran_dry, in_dsd; /* in_dsd: what the converter was told last */
static int bad_pcm, bad_dop, bad_marks, bad_turns, bad_ends, bad_rewinds, bad_stops; /* what may never be */
static bool no_rewind;
static size_t opened_at[32], closed_at[32]; /* in frames written */
static unsigned rates[32];
static bool dsd_at_open[32];
static int mark; /* the marker the stream's last frame had, 0 at its start */

static void settle(void) { /* under the lock: what has played since */
    double t = now();
    if (state == SND_PCM_STATE_RUNNING || state == SND_PCM_STATE_DRAINING) {
        queued -= (t - queued_at) * rate, run += (t - queued_at) * rate;
        if (queued <= 0) {
            queued = 0;
            bad_ends += in_dsd; /* zeros, which are no silence there */
            if (state == SND_PCM_STATE_RUNNING)
                ran_dry++, state = SND_PCM_STATE_XRUN;
        }
    }
    queued_at = t;
}
static double untold(void) { /* under the lock: played, and not told of yet */
    return state == SND_PCM_STATE_RUNNING && period ? run - (double)((uint64_t)run / period * period) : 0;
}
static void stopping(void) { /* under the lock: a DoP stream stopped as it plays, muted some 20 ms later */
    if (!in_dsd || state != SND_PCM_STATE_RUNNING)
        return;
    size_t i = frames - (size_t)queued, end = i + rate / 40;
    while (i < end && i < frames && (kept[i] & 0xFFFF) == 0x6969)
        i++;
    bad_stops += i < end;
}
static void to(snd_pcm_state_t s, bool drop) {
    pthread_mutex_lock(&bench);
    settle();
    if (drop)
        stopping();
    if (s == SND_PCM_STATE_RUNNING && state != s)
        starts++, run = 0;
    if (drop)
        queued = 0, mark = 0;
    state = s;
    pthread_mutex_unlock(&bench);
}
void __real_set_dac_dop(int on);
void __wrap_set_dac_dop(int on) {
    pthread_mutex_lock(&bench);
    if (!!on != in_dsd && open_now)
        bad_turns++;
    in_dsd = !!on;
    pthread_mutex_unlock(&bench);
    __real_set_dac_dop(on);
}
int __real_snd_pcm_open(snd_pcm_t **p, const char *name, snd_pcm_stream_t s, int mode);
int __wrap_snd_pcm_open(snd_pcm_t **p, const char *name, snd_pcm_stream_t s, int mode) {
    pthread_mutex_lock(&bench);
    int err = open_now ? -EBUSY : __real_snd_pcm_open(p, name, s, mode);
    if (err >= 0) {
        open_now = *p, state = SND_PCM_STATE_OPEN, queued = 0, mark = 0;
        opened_at[opens % 32] = frames, dsd_at_open[opens % 32] = in_dsd, opens++;
    }
    pthread_mutex_unlock(&bench);
    return err;
}
int __real_snd_pcm_hw_params(snd_pcm_t *p, snd_pcm_hw_params_t *h);
int __wrap_snd_pcm_hw_params(snd_pcm_t *p, snd_pcm_hw_params_t *h) {
    int err = __real_snd_pcm_hw_params(p, h);
    pthread_mutex_lock(&bench);
    snd_pcm_hw_params_get_rate(h, &rate, NULL);
    snd_pcm_hw_params_get_format(h, &format);
    snd_pcm_hw_params_get_buffer_size(h, &buffer);
    snd_pcm_hw_params_get_period_size(h, &period, NULL);
    rates[(opens - 1) % 32] = rate;
    state = SND_PCM_STATE_PREPARED, queued = 0;
    pthread_mutex_unlock(&bench);
    return err;
}
int __wrap_snd_pcm_prepare(snd_pcm_t *p) { (void)p; to(SND_PCM_STATE_PREPARED, true); return 0; }
int __wrap_snd_pcm_drop(snd_pcm_t *p) { (void)p; to(SND_PCM_STATE_SETUP, true); return 0; }
int __wrap_snd_pcm_start(snd_pcm_t *p) { (void)p; to(SND_PCM_STATE_RUNNING, false); return 0; }
static double left(void) {
    pthread_mutex_lock(&bench);
    settle();
    double n = queued + untold();
    pthread_mutex_unlock(&bench);
    return n;
}
int __wrap_snd_pcm_drain(snd_pcm_t *p) {
    (void)p;
    to(SND_PCM_STATE_DRAINING, false);
    while (left() > 0)
        usleep(1000);
    to(SND_PCM_STATE_SETUP, true);
    return 0;
}
int __real_snd_pcm_close(snd_pcm_t *p);
int __wrap_snd_pcm_close(snd_pcm_t *p) {
    pthread_mutex_lock(&bench);
    settle();
    stopping();
    int err = __real_snd_pcm_close(p);
    open_now = NULL;
    closed_at[closes++ % 32] = frames;
    pthread_mutex_unlock(&bench);
    return err;
}
snd_pcm_state_t __wrap_snd_pcm_state(snd_pcm_t *p) {
    (void)p;
    left();
    return state;
}
snd_pcm_sframes_t __wrap_snd_pcm_avail_update(snd_pcm_t *p) { (void)p; return (snd_pcm_sframes_t)((double)buffer - left()); }
snd_pcm_sframes_t __wrap_snd_pcm_rewind(snd_pcm_t *p, snd_pcm_uframes_t n) {
    (void)p;
    pthread_mutex_lock(&bench);
    settle();
    snd_pcm_sframes_t got = no_rewind ? -EINVAL : state == SND_PCM_STATE_XRUN ? -EPIPE : 0;
    if (!got && (state == SND_PCM_STATE_RUNNING || state == SND_PCM_STATE_PREPARED)) {
        double most = queued + untold();
        got = (double)n < most ? (snd_pcm_sframes_t)n : (snd_pcm_sframes_t)most;
        bad_rewinds += (double)got > queued; /* what has been heard cannot be taken back */
        queued -= (double)got, frames -= (size_t)got;
        mark = frames ? (int)((uint32_t)kept[frames - 1] >> 16) : 0;
    }
    pthread_mutex_unlock(&bench);
    return got;
}
int __wrap_snd_pcm_delay(snd_pcm_t *p, snd_pcm_sframes_t *d) { (void)p; *d = (snd_pcm_sframes_t)left(); return 0; }
snd_pcm_sframes_t __wrap_snd_pcm_writei(snd_pcm_t *p, const void *data, snd_pcm_uframes_t n) {
    (void)p;
    for (;;) {
        pthread_mutex_lock(&bench);
        settle();
        if (state == SND_PCM_STATE_XRUN) {
            pthread_mutex_unlock(&bench);
            return -EPIPE;
        }
        if (queued + untold() + (double)n <= (double)buffer || state == SND_PCM_STATE_PREPARED)
            break;
        pthread_mutex_unlock(&bench);
        usleep(1000);
    }
    const int32_t *s = data;
    const int16_t *s16 = data;
    int wrong = 0, marks = 0;
    for (snd_pcm_uframes_t i = 0; i < n; i++) {
        uint32_t w = format == SND_PCM_FORMAT_S24_LE ? (uint32_t)s[i * 2] & 0xFFFFFF
                     : format == SND_PCM_FORMAT_S32_LE ? (uint32_t)s[i * 2] >> 8 : (uint32_t)(uint16_t)s16[i * 2] << 8;
        int m = (int)(w >> 16);
        bool is_mark = m == 0x05 || m == 0xFA;
        if (in_dsd) {
            wrong += !is_mark;
            marks += is_mark && m == mark;
            mark = m;
        } else /* the test's music is never near either marker */
            wrong += is_mark;
        if (frames < KEPT)
            kept[frames++] = (int32_t)w;
    }
    if (in_dsd)
        bad_pcm += wrong, bad_marks += marks;
    else
        bad_dop += wrong;
    queued += (double)n;
    if (state == SND_PCM_STATE_PREPARED && queued >= (double)buffer)
        state = SND_PCM_STATE_RUNNING, starts++, run = 0;
    pthread_mutex_unlock(&bench);
    return (snd_pcm_sframes_t)n;
}

/* --- The tracks ----------------------------------------------------------------------------------------------------- */

#define BLOCK 4096
static void little(unsigned char *p, uint64_t v, int n) { for (int i = 0; i < n; i++) p[i] = (unsigned char)(v >> (8 * i)); }
static unsigned char at(int seed, uint64_t i) { /* never the same run of bytes twice, in one track or two */
    uint64_t x = (i ^ (uint64_t)(seed + 1) << 40) * 0x9E3779B97F4A7C15u;
    return (unsigned char)((x ^ x >> 29) * 0xBF58476D1CE4E5B9u >> 56);
}
static const char *folder;
static char names[8][512];
/* A .dff's bits are as DoP has them; a .dsf's are the other way round, which dsd-end-test.c looks at. */
static const char *dsd_file(int n, int multiple, uint64_t dop_frames) {
    char *path = names[n];
    snprintf(path, sizeof(names[n]), "%s/%d.dff", folder, n);
    uint64_t bytes = dop_frames * 2;
    unsigned char h[74] = {0};
#define BIG(p, v, k) for (int b_ = 0; b_ < (k); b_++) (p)[b_] = (unsigned char)((uint64_t)(v) >> (8 * ((k) - 1 - b_)))
    memcpy(h, "FRM8", 4); BIG(h + 4, sizeof h - 12 + bytes * 2, 8); memcpy(h + 12, "DSD ", 4);
    memcpy(h + 16, "PROP", 4); BIG(h + 20, 34, 8); memcpy(h + 28, "SND ", 4);
    memcpy(h + 32, "FS  ", 4); BIG(h + 36, 4, 8); BIG(h + 44, 44100 * multiple, 4);
    memcpy(h + 48, "CHNL", 4); BIG(h + 52, 2, 8); BIG(h + 60, 2, 2);
    memcpy(h + 62, "DSD ", 4); BIG(h + 66, bytes * 2, 8);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    fwrite(h, 1, sizeof h, f);
    for (uint64_t i = 0; i < bytes; i++)
        putc(at(n, i), f), putc(at(n + 100, i), f);
    fclose(f);
    return path;
}
/* 24 bits at 176.4 kHz: the very rate, bits and channels of DSD64 as DoP. */
static const char *wav_file(int n, uint32_t count) {
    char *path = names[n];
    snprintf(path, sizeof(names[n]), "%s/%d.wav", folder, n);
    unsigned char h[44] = {0};
    memcpy(h, "RIFF", 4); little(h + 4, 36 + count * 6, 4); memcpy(h + 8, "WAVEfmt ", 8); little(h + 16, 16, 4);
    little(h + 20, 1, 2); little(h + 22, 2, 2); little(h + 24, 176400, 4); little(h + 28, 176400 * 6, 4); little(h + 32, 6, 2);
    little(h + 34, 24, 2); memcpy(h + 36, "data", 4); little(h + 40, count * 6, 4);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    fwrite(h, 1, sizeof h, f);
    for (uint32_t i = 0; i < count; i++) {
        unsigned char s[6];
        little(s, 0x200000 + i % 1000, 3), little(s + 3, 0x200000 + i % 1000, 3);
        fwrite(s, 1, 6, f);
    }
    fclose(f);
    return path;
}

/* --- What is tried -------------------------------------------------------------------------------------------------- */

static int failed;
static void is(const char *what, bool ok) {
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    fflush(stdout);
    failed += !ok;
}
static const char *queue[8];
static volatile int next_track;
static volatile bool ended;
static int late_ms; /* how long the interface takes to pick the next track */
static bool pcm_from_second; /* DSD output turned to PCM while the first plays */
static void track_ended(void) { /* on the playback thread; Oasis picks the next track on the interface's */
    if (pcm_from_second)
        config_set_bool("audio", "dsd_to_pcm", true);
    ended = true;
}
static void play_all(void) { /* and until the card has been let go again */
    next_track = 1;
    audio_play(queue[0]);
    double t = now();
    usleep(300000);
    while (now() - t < 20 && (queue[next_track] || audio_get_status() == AUDIO_STATUS_PLAYING || open_now)) {
        usleep(5000);
        if (ended && queue[next_track])
            ended = false, usleep((useconds_t)late_ms * 1000), audio_play(queue[next_track++]);
    }
    usleep(100000);
    is("played to the end, and the card let go", !open_now && !queue[next_track]);
    is("the converter told PCM again", !in_dsd);
}
static void never(void) {
    is("never left to run out while told DSD", !bad_ends);
    is("nothing taken back that had been heard", !bad_rewinds);
    is("stopped only over silence, with 25 ms of it to come", !bad_stops);
    is("no music while the converter is told DSD", !bad_pcm);
    is("no DoP while it is told PCM", !bad_dop);
    is("never told either with the stream open", !bad_turns);
    is("the markers turn at every frame", !bad_marks);
}
/* The words of track n are what the card got from `from` on. */
static bool whole(int n, size_t from, uint64_t count) {
    if (from + count > frames)
        return false;
    for (uint64_t i = 0; i < count; i++)
        if ((kept[from + i] & 0xFFFF) != (at(n, i * 2) << 8 | at(n, i * 2 + 1)))
            return false;
    return true;
}

/* A card slow to open a file, and to go on reading it from a new place: the second read there; or at every read. */
static int slow_ms, stall_ms, read_ms, reads;
dsd_file_t *__real_dsd_open(const char *path);
dsd_file_t *__wrap_dsd_open(const char *path) {
    usleep((useconds_t)slow_ms * 1000);
    reads = 0;
    return __real_dsd_open(path);
}
bool __real_dsd_seek(dsd_file_t *d, uint64_t frame);
bool __wrap_dsd_seek(dsd_file_t *d, uint64_t frame) {
    reads = 0;
    return __real_dsd_seek(d, frame);
}
uint64_t __real_dsd_read(dsd_file_t *d, uint64_t n, int32_t *out);
uint64_t __wrap_dsd_read(dsd_file_t *d, uint64_t n, int32_t *out) {
    if (++reads == 2)
        usleep((useconds_t)stall_ms * 1000);
    usleep((useconds_t)read_ms * 1000);
    return __real_dsd_read(d, n, out);
}

/* What the card has truly played, in frames written. */
static size_t heard(void) {
    pthread_mutex_lock(&bench);
    settle();
    size_t n = frames - (size_t)queued;
    pthread_mutex_unlock(&bench);
    return n;
}
#define SILENT(i) ((kept[i] & 0xFFFF) == 0x6969)
/* Only silence from `from` to `to`. */
static bool quiet(size_t from, size_t to) {
    while (from < to && SILENT(from))
        from++;
    return from == to;
}
/* Where track n, begun at `from`, is cut or ends. */
static size_t track_to(int n, size_t from) {
    uint64_t i = 0;
    while (from + i < frames && (kept[from + i] & 0xFFFF) == (at(n, i * 2) << 8 | at(n, i * 2 + 1)))
        i++;
    return from + i;
}
/* Where the first silence of 200 frames from `from` on starts, and where silence from there on ends. */
static size_t silence_from(size_t from) {
    for (size_t i = from, n = 0; i < frames; i++) {
        n = SILENT(i) ? n + 1 : 0;
        if (n == 200)
            return i - 199;
    }
    return frames;
}
static size_t silence_to(size_t from) {
    while (from < frames && SILENT(from))
        from++;
    return from;
}
/* Whether the card got `count` words of track n, from its frame `first` on, at `at_frame`. */
static bool part_of(int n, uint64_t first, size_t at_frame, uint64_t count) {
    if (at_frame + count > frames)
        return false;
    for (uint64_t i = first; i < first + count; i++, at_frame++)
        if ((kept[at_frame] & 0xFFFF) != (at(n, i * 2) << 8 | at(n, i * 2 + 1)))
            return false;
    return true;
}
static void wait_heard(size_t n) { /* until the card has played that many frames */
    for (double t = now(); now() - t < 15 && heard() < n;)
        usleep(1000);
}
static void wait_end(void) { /* until the track has ended and the card is let go */
    for (double t = now(); now() - t < 15 && (audio_get_status() == AUDIO_STATUS_PLAYING || open_now);)
        usleep(2000);
    usleep(100000);
    is("the card let go at the end, and told PCM", !open_now && !in_dsd);
}
/* The most a cut may leave to be heard of what is not wanted any more. */
#define SOON(a_second) ((size_t)(a_second) * 3 / 10)

#define SECOND 176400
static void part_same(int multiple) {
    printf("Three DSD%d tracks, two of them an odd number of frames long: one stream\n", multiple);
    uint64_t n = (uint64_t)SECOND * (uint64_t)multiple / 64;
    uint64_t len[3] = {n + 1, n + 333, n};
    for (int i = 0; i < 3; i++)
        queue[i] = dsd_file(i, multiple, len[i]);
    play_all();
    printf("       opened %d, started %d, ran dry %d\n", opens, starts, ran_dry);
    is("opened once", opens == 1 && closes == 1);
    is("started once", starts == 1);
    is("never ran dry, after the last one either", !ran_dry);
    is("every frame of all three, in order", whole(0, 0, len[0]) && whole(1, len[0], len[1]) && whole(2, len[0] + len[1], len[2]) &&
       quiet(len[0] + len[1] + len[2], frames));
    never();
}
static void part_same_64(void) { late_ms = 200; part_same(64); }
static void part_same_256(void) { late_ms = 100; part_same(256); }
static void part_gapless_off(void) {
    audio_set_gapless(false);
    late_ms = 200;
    printf("With Gapless off, ");
    part_same(128);
}
static void part_late(void) {
    printf("The next DSD256 track 500 ms after the last one's end, more than the card holds: DSD silence between\n");
    uint64_t n = SECOND * 4;
    late_ms = 500, slow_ms = 250;
    queue[0] = dsd_file(0, 256, n), queue[1] = dsd_file(1, 256, n);
    play_all();
    is("one stream, started once", opens == 1 && starts == 1 && !ran_dry);
    size_t hush = silence_from(n - 100), then = silence_to(hush);
    is("the first whole, silence, the second whole", hush == n && whole(0, 0, n) && then > hush && whole(1, then, n));
    never();
}
static void skips(int multiple) {
    uint64_t second = (uint64_t)SECOND * (uint64_t)multiple / 64;
    for (int i = 0; i < 4; i++)
        dsd_file(i, multiple, second * (i == 3 ? 1 : 3) + (uint64_t)i);
    static const double AT[3] = {0.8, 0.5, 0.05}; /* seconds into each track, the last of them hardly begun */
    size_t from = 0;
    bool short_tails = true, right = true;
    audio_play(names[0]);
    for (int i = 0; i < 3; i++) {
        wait_heard(from + (size_t)(AT[i] * (double)second));
        size_t at_skip = heard();
        audio_play(names[i + 1]);
        size_t cut, then;
        double t = now();
        do
            usleep(1000), cut = track_to(i, from), then = silence_to(cut);
        while (now() - t < 3 && !part_of(i + 1, 0, then, 2000));
        printf("       skip %d: %.0f ms more of the old track, %.0f ms of silence\n", i + 1,
               (double)(cut - at_skip) * 1000 / (double)second, (double)(then - cut) * 1000 / (double)second);
        short_tails = short_tails && cut - at_skip < SOON(second);
        right = right && part_of(i + 1, 0, then, 2000);
        from = then;
    }
    wait_end();
    printf("       opened %d, started %d, ran dry %d\n", opens, starts, ran_dry);
    is("one stream, started once", opens == 1 && starts == 1 && !ran_dry);
    is("the old track gone within 0.3 s of each skip", short_tails);
    is("each track from its first frame, only silence between", right);
    is("the last one whole", whole(3, from, second + 3));
    never();
}
static void part_skip_64(void) {
    printf("Three skips through DSD64 tracks, Gapless off, on a card that takes 70 ms for each read\n");
    audio_set_gapless(false);
    read_ms = 70; /* so that a skip is seen at any time between two of the card's periods */
    skips(64);
}
static void part_skip_256(void) {
    printf("Three skips through DSD256 tracks, on a card that takes 200 ms to open each, and 150 to read on\n");
    slow_ms = 200, stall_ms = 150;
    skips(256);
}
static void part_skip_formats(void) {
    printf("Skips from DSD64 to a WAV, and from it to DSD128\n");
    dsd_file(0, 64, SECOND * 3), wav_file(1, SECOND * 3), dsd_file(2, 128, SECOND * 2);
    audio_play(names[0]);
    wait_heard(SECOND * 7 / 10);
    size_t at_skip = heard();
    audio_play(names[1]);
    while (opens < 2 || heard() < opened_at[1] + SECOND / 2)
        usleep(1000);
    audio_play(names[2]);
    while (opens < 3)
        usleep(1000);
    wait_end();
    is("a stream for each, as DSD, PCM, DSD", opens == 3 && dsd_at_open[0] && !dsd_at_open[1] && dsd_at_open[2]);
    size_t hush = silence_from(at_skip);
    is("the DSD one stopped over silence", hush - at_skip < SOON(SECOND) && hush < closed_at[0] && silence_to(hush) == closed_at[0]);
    is("the last one whole", whole(2, opened_at[2], SECOND * 2));
    never();
}
static void part_seek(void) {
    printf("Two seeks in a DSD64 track, on a card that takes 200 ms to read on from each place\n");
    stall_ms = 200;
    dsd_file(0, 64, SECOND * 4);
    audio_play(names[0]);
    static const double TO[2] = {2.5, 1.0};
    size_t from = SECOND * 7 / 10;
    bool right = true;
    for (int i = 0; i < 2; i++) {
        wait_heard(from);
        size_t at_seek = heard();
        audio_seek(TO[i]);
        usleep(500000);
        uint64_t first = (uint64_t)(TO[i] * SECOND);
        size_t j = at_seek;
        while (j < at_seek + SECOND / 2 && !part_of(0, first, j, 2000))
            j++;
        printf("       heard %.0f ms after the seek\n", (double)(j - at_seek) * 1000 / SECOND);
        right = right && j < at_seek + SOON(SECOND) + SECOND / 10;
        from = j + SECOND * 6 / 10;
        if (i == 1)
            wait_end(), right = right && part_of(0, first, j, SECOND * 4 - first) && j + SECOND * 4 - first <= frames;
    }
    is("one stream, started once", opens == 1 && starts == 1 && !ran_dry);
    is("on from each place soon, to the end", right);
    never();
}
static void pause_for(double seconds) { /* with what was heard before and after it nothing lost and nothing twice */
    dsd_file(0, 64, SECOND * 3 + 1);
    audio_play(names[0]);
    wait_heard(SECOND * 8 / 10);
    size_t at_pause = heard();
    audio_pause();
    usleep((useconds_t)(seconds * 1e6));
    audio_resume();
    wait_end();
    size_t hush = silence_from(at_pause), then = silence_to(hush);
    printf("       %.0f ms more after the pause, %.0f ms of silence\n", (double)(hush - at_pause) * 1000 / SECOND,
           (double)(then - hush) * 1000 / SECOND);
    is("paused within 0.3 s", hush - at_pause < SOON(SECOND));
    is("goes on where it stopped, to its end", part_of(0, 0, 0, hush) && part_of(0, hush, then, SECOND * 3 + 1 - hush));
}
static void part_pause(void) {
    printf("A pause of a second in a DSD64 track, on the same slow card\n");
    stall_ms = 200;
    pause_for(1);
    is("one stream, started once", opens == 1 && starts == 1 && !ran_dry);
    never();
}
static void part_long_pause(void) {
    printf("A pause of 6 s: the card let go after 5, over silence, and taken again\n");
    pause_for(6);
    is("two streams, each as DSD", opens == 2 && dsd_at_open[0] && dsd_at_open[1]);
    is("never left to run out while told DSD", !bad_ends);
    is("nothing taken back that had been heard", !bad_rewinds);
    is("the markers turn at every frame", !bad_marks);
}
static void part_pause_phone(void) {
    printf("A phone's music right after a pause in a DSD64 track, then the track again\n");
    dsd_file(0, 64, SECOND * 3);
    audio_play(names[0]);
    wait_heard(SECOND * 8 / 10);
    audio_pause();
    for (double t = now(); now() - t < 2 && audio_get_status() != AUDIO_STATUS_PAUSED;)
        usleep(1000);
    static int32_t music[4410 * 2];
    for (int i = 0; i < 4410 * 2; i++)
        music[i] = 0x20000000 + (i << 8);
    double t = now();
    is("the phone gets the output", audio_external_begin_latency(44100, 2, 32, 500));
    printf("       after %.0f ms\n", (now() - t) * 1000);
    for (int i = 0; i < 5; i++)
        audio_external_write(music, 4410);
    audio_external_end();
    is("opened for it, told PCM", opens == 2 && !dsd_at_open[1]);
    audio_resume();
    wait_end();
    size_t cut = track_to(0, 0);
    is("the track goes on where it stopped, told DSD again", opens == 3 && dsd_at_open[2] && part_of(0, cut, opened_at[2], SECOND * 3 - cut));
    never();
}
static void part_stop(void) {
    printf("A stop in a DSD256 track; then a skip while one is paused\n");
    uint64_t second = SECOND * 4;
    dsd_file(0, 256, second * 2), dsd_file(1, 256, second);
    audio_play(names[0]);
    wait_heard(second * 7 / 10);
    size_t at_stop = heard();
    double t = now();
    audio_stop();
    while (open_now && now() - t < 5)
        usleep(1000);
    printf("       closed after %.0f ms\n", (now() - t) * 1000);
    is("the card let go within 0.5 s", now() - t < 0.5);
    size_t hush = silence_from(at_stop);
    is("over silence", hush - at_stop < SOON(second) && hush < frames && silence_to(hush) == frames);
    usleep(50000);
    is("and told PCM", !in_dsd);
    size_t from = frames;
    audio_play(names[0]);
    wait_heard(from + second * 7 / 10);
    audio_pause();
    usleep(700000);
    audio_play(names[1]);
    wait_end();
    is("the skip in the paused one's stream", opens == 2 && starts == 2 && !ran_dry);
    is("the new track whole", whole(1, frames >= second ? silence_to(silence_from(from + second * 7 / 10)) : 0, second));
    never();
}
static void part_no_rewind(void) {
    printf("A card that takes nothing back: a skip opens it again, as before\n");
    no_rewind = true;
    dsd_file(0, 64, SECOND * 2), dsd_file(1, 64, SECOND);
    audio_play(names[0]);
    wait_heard(SECOND * 7 / 10);
    audio_play(names[1]);
    while (opens < 2)
        usleep(1000);
    wait_end();
    is("opened again, the new track whole", opens == 2 && whole(1, opened_at[1], SECOND));
    is("stopped over music at the skip, and only there", bad_stops == 1);
    bad_stops = 0;
    never();
}
static void part_rates(void) {
    printf("DSD64, then DSD128: another format, another stream\n");
    queue[0] = dsd_file(0, 64, SECOND + 1), queue[1] = dsd_file(1, 128, SECOND * 2);
    play_all();
    is("opened for each, at its own rate", opens == 2 && closes == 2 && rates[0] == 176400 && rates[1] == 352800);
    is("the converter told DSD before each", dsd_at_open[0] && dsd_at_open[1]);
    is("every frame of both", whole(0, 0, SECOND + 1) && quiet(SECOND + 1, opened_at[1]) && whole(1, opened_at[1], SECOND * 2) &&
       quiet(opened_at[1] + SECOND * 2, frames));
    never();
}
static void part_wav(void) {
    printf("DSD64, a WAV of the same rate and bits, DSD64: never on one stream\n");
    queue[0] = dsd_file(0, 64, SECOND), queue[1] = wav_file(1, SECOND), queue[2] = dsd_file(2, 64, SECOND);
    play_all();
    is("opened for each", opens == 3 && closes == 3);
    is("as DSD, PCM, DSD", dsd_at_open[0] && !dsd_at_open[1] && dsd_at_open[2]);
    is("each whole", whole(0, 0, SECOND) && quiet(SECOND, opened_at[1]) && opened_at[2] == opened_at[1] + SECOND &&
       whole(2, opened_at[2], SECOND) && quiet(opened_at[2] + SECOND, frames));
    never();
}
static void part_setting(void) {
    printf("DSD output turned to PCM between two DSD64 tracks\n");
    queue[0] = dsd_file(0, 64, SECOND), queue[1] = dsd_file(1, 64, SECOND);
    pcm_from_second = true;
    play_all();
    is("opened for each, DSD then PCM", opens == 2 && dsd_at_open[0] && !dsd_at_open[1]);
    is("no music while the converter is told DSD", !bad_pcm);
    is("never told either with the stream open", !bad_turns);
}
static void part_phone(void) {
    printf("A phone's music just as a DSD track has ended: the held stream given up first\n");
    queue[0] = dsd_file(0, 64, SECOND);
    next_track = 1;
    audio_play(queue[0]);
    double t = now();
    while (now() - t < 10 && frames < SECOND)
        usleep(1000);
    usleep(50000); /* the track has ended, its last moments still play */
    is("the stream is held", open_now && in_dsd);
    static int32_t music[4410 * 2];
    for (int i = 0; i < 4410 * 2; i++)
        music[i] = 0x20000000 + (i << 8);
    is("the phone gets the output", audio_external_begin_latency(44100, 2, 32, 500));
    for (int i = 0; i < 10; i++)
        audio_external_write(music, 4410);
    audio_external_end();
    is("opened for it, told PCM", opens == 2 && !dsd_at_open[1]);
    is("the track's own end was heard", whole(0, 0, SECOND) && quiet(SECOND, closed_at[0]));
    queue[0] = dsd_file(1, 64, SECOND);
    size_t from = frames;
    play_all();
    is("and a DSD track after it, whole", dsd_at_open[2] && whole(1, from, SECOND));
    never();
}

int main(int c, char **v) {
    static void (*const PARTS[])(void) = {part_same_64, part_same_256, part_rates, part_wav, part_setting, part_phone,
                                         part_gapless_off, part_late, part_skip_64, part_skip_256, part_skip_formats, part_seek,
                                         part_pause, part_long_pause, part_stop, part_no_rewind, part_pause_phone};
    int part = c == 4 ? atoi(v[1]) : 0;
    if (part < 1 || part > 17) return 64;
    folder = v[3];
    kept = malloc(KEPT * sizeof(*kept));
    if (!kept) return 2;
    config_init(v[2]);
    audio_set_gapless(true);
    audio_init();
    audio_set_completion_hook(track_ended);
    PARTS[part - 1]();
    printf("%s part=%d failed=%d\n", failed ? "FAIL" : "OASIS_DSD_STREAM_OK", part, failed);
    fflush(stdout);
    _exit(failed != 0);
}
