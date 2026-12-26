/* The volume over USB-C (D483) and what plays following the output (D485 to D487), the whole engine: Sonix's real audio.c,
 * usbaudio.c, swvolume.c and alsa-controls.c, built for x86, and Oasis's own output_follow.c and volume_output.c play to
 * made-up USB DACs (usb-dac-fake.h) and headphones with an ear on them. tools/usb-volume-e2e.sh builds and runs it.
 *
 *   usb-volume-e2e <part, 1 to 7> <settings file> <DSD64 .dsf, 60 s> <WAV at full level>
 *
 * The ear hears what the DAC is playing at each moment, its own control included: the samples' peak for PCM, and full
 * level for DSD sent as DoP, whose bits carry no level but the DAC's. Nothing may ever be louder than the level asked
 * for, not even for the moment between two tracks. Sound goes by at SPEED times real time. */
#define _GNU_SOURCE
#include "usb-dac-fake.h"
#include <errno.h>
#include <pthread.h>
#include <time.h>
#include "output_follow.h"
#include "volume_output.h"
#include "src/system/audio/alsa-controls.h"
#include "src/system/audio/audio.h"
#include "src/system/audio/swvolume.h"
#include "src/system/audio/usbaudio.h"
#include "src/system/core/config.h"
#include "src/system/decode/decode.h"
#include "src/system/device/sysinfo.h"

#define SPEED 4
#define SLACK 0.05 /* dB */
#ifdef SONIX_BLUEZ4
#define AIR_ON_SAMPLES true /* the F28: nothing carries a level to the headphones */
#else
#define AIR_ON_SAMPLES false /* they turn it down themselves */
#endif

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
static double to_db(double level) { return level > 0 ? 20 * log10(level) : -999; }

const sysinfo_model_t *__wrap_sysinfo_model(void) {
    static const sysinfo_model_t r3 = {.name = "HiBy R3 Pro II"};
    return &r3;
}
static volatile bool no_filter; /* the converter to PCM cannot be set up: no memory */
bool __real_decoder_dsd_to_pcm(decoder_t *d);
bool __wrap_decoder_dsd_to_pcm(decoder_t *d) { return no_filter ? false : __real_decoder_dsd_to_pcm(d); }

static volatile bool no_dop_board; /* the F28's, whose own converter has no DoP: DSD is PCM there, whatever it goes to */
bool __real_alsa_board_is_es9018k2m(void) __attribute__((weak));
bool __wrap_alsa_board_is_es9018k2m(void) { return no_dop_board; }
static volatile double sent_to; /* where in the track, in seconds, the last seek went */
int __real_decoder_seek_to_frame(decoder_t *d, uint64_t frame);
int __wrap_decoder_seek_to_frame(decoder_t *d, uint64_t frame) {
    sent_to = (double)frame / decoder_sample_rate(d);
    return __real_decoder_seek_to_frame(d, frame);
}

static volatile bool headphones;             /* connected over Bluetooth, and ... */
static volatile unsigned headphones_streams; /* ... how often bluealsa has been started again under them */
bool __wrap_bluetooth_audio_active(void) { return headphones; }
unsigned __wrap_bluetooth_output_generation(void) { return headphones_streams; }
#define HEADPHONES "bluealsa:DEV=00:00:00:00:00:00,PROFILE=a2dp"
void __wrap_bluetooth_output_pcm(char *out, int size) { snprintf(out, (size_t)size, "%s", headphones ? HEADPHONES : ""); }
static volatile int told = -1; /* the level last sent to the headphones, percent */
void __wrap_bluetooth_notify_volume(int percent) { told = percent; }

/* --- The two cards: 0 the player's own, or headphones over Bluetooth, 1 the DAC ------------------------------------------------------------------- */

typedef enum { NOTHING, PCM, DOP } Kind;
typedef struct { double frames, level; Kind kind; } Piece;
typedef struct {
    snd_pcm_t *open;
    bool air; /* open to headphones over Bluetooth */
    unsigned rate, channels;
    snd_pcm_format_t format;
    snd_pcm_uframes_t buffer;
    snd_pcm_state_t state;
    Piece queue[4096];
    int head, count;
    double queued;
    int32_t last; /* the last sample written, as it was */
} Card;
static Card card[2];
static volatile int opens[2];  /* how often each has been opened */
static volatile bool dac_held; /* by another program */
static pthread_mutex_t bench = PTHREAD_MUTEX_INITIALIZER;
static Card *card_of(snd_pcm_t *p) { return &card[!strncmp(snd_pcm_name(p), "plughw:1", 8)]; }
static void empty(Card *c) { c->head = c->count = 0, c->queued = 0; }

int __real_snd_pcm_open(snd_pcm_t **p, const char *name, snd_pcm_stream_t s, int mode);
int __wrap_snd_pcm_open(snd_pcm_t **p, const char *name, snd_pcm_stream_t s, int mode) { /* one stream each, as hardware */
    int usb = !strncmp(name, "plughw:1", 8);
    if (usb && !fake_dac)
        return -ENODEV;
    pthread_mutex_lock(&bench);
    int err = card[usb].open || (usb && dac_held) ? -EBUSY : __real_snd_pcm_open(p, name, s, mode);
    if (err >= 0)
        opens[usb]++, card[usb] = (Card){.open = *p, .air = !strncmp(name, "bluealsa", 8), .state = SND_PCM_STATE_OPEN};
    pthread_mutex_unlock(&bench);
    return err;
}
/* The F28 opens its headphones by a definition of the engine's own, for BlueZ 4's plugin, which is not on a PC. */
int __wrap_snd_pcm_open_lconf(snd_pcm_t **p, const char *name, snd_pcm_stream_t s, int mode, snd_config_t *conf) {
    (void)conf;
    return __wrap_snd_pcm_open(p, name, s, mode);
}
int __real_snd_pcm_hw_params(snd_pcm_t *p, snd_pcm_hw_params_t *h);
int __wrap_snd_pcm_hw_params(snd_pcm_t *p, snd_pcm_hw_params_t *h) {
    int err = __real_snd_pcm_hw_params(p, h);
    pthread_mutex_lock(&bench);
    Card *c = card_of(p);
    snd_pcm_hw_params_get_rate(h, &c->rate, NULL);
    snd_pcm_hw_params_get_channels(h, &c->channels);
    snd_pcm_hw_params_get_format(h, &c->format);
    snd_pcm_hw_params_get_buffer_size(h, &c->buffer);
    empty(c);
    c->state = SND_PCM_STATE_PREPARED;
    pthread_mutex_unlock(&bench);
    return err;
}
static int turn(snd_pcm_t *p, snd_pcm_state_t to, bool drop) {
    pthread_mutex_lock(&bench);
    Card *c = card_of(p);
    if (drop)
        empty(c);
    c->state = to;
    pthread_mutex_unlock(&bench);
    return 0;
}
int __wrap_snd_pcm_prepare(snd_pcm_t *p) { return turn(p, SND_PCM_STATE_PREPARED, true); }
int __wrap_snd_pcm_drop(snd_pcm_t *p) { return turn(p, SND_PCM_STATE_SETUP, true); }
int __wrap_snd_pcm_start(snd_pcm_t *p) { return turn(p, SND_PCM_STATE_RUNNING, false); }
static double left(snd_pcm_t *p) {
    pthread_mutex_lock(&bench);
    double n = card_of(p)->queued;
    pthread_mutex_unlock(&bench);
    return n;
}
int __wrap_snd_pcm_drain(snd_pcm_t *p) {
    while (left(p) > 0 && fake_dac)
        usleep(1000);
    return turn(p, SND_PCM_STATE_SETUP, true);
}
int __real_snd_pcm_close(snd_pcm_t *p);
int __wrap_snd_pcm_close(snd_pcm_t *p) {
    pthread_mutex_lock(&bench);
    Card *c = card_of(p);
    empty(c);
    c->open = NULL;
    int err = __real_snd_pcm_close(p);
    pthread_mutex_unlock(&bench);
    return err;
}
snd_pcm_state_t __wrap_snd_pcm_state(snd_pcm_t *p) { return card_of(p)->state; }
snd_pcm_sframes_t __wrap_snd_pcm_avail_update(snd_pcm_t *p) { return (snd_pcm_sframes_t)((double)card_of(p)->buffer - left(p)); }
int __wrap_snd_pcm_delay(snd_pcm_t *p, snd_pcm_sframes_t *d) { *d = (snd_pcm_sframes_t)left(p); return 0; }

static Piece piece_of(Card *c, const void *data, snd_pcm_uframes_t n) {
    size_t samples = n * c->channels;
    const unsigned char *b = data;
    double most = 0;
    if (c->format == SND_PCM_FORMAT_S32_LE || c->format == SND_PCM_FORMAT_S24_LE) {
        const int32_t *s = data;
        int up = c->format == SND_PCM_FORMAT_S24_LE ? 8 : 0; /* the player's own card has its 24 bits at the bottom */
        bool dop = n > 1, idle = true;
        for (size_t i = 0; i < samples; i++) {
            uint32_t w = (uint32_t)s[i] << up;
            unsigned mark = w >> 24;
            if ((mark != 0x05 && mark != 0xFA) || (i >= c->channels && mark == ((uint32_t)s[i - c->channels] << up) >> 24))
                dop = false;
            idle = idle && ((w >> 8) & 0xFFFF) == 0x6969;
            most = fmax(most, fabs((double)(int32_t)w) / 2147483648.0);
        }
        c->last = s[samples - 1];
        if (dop)
            return (Piece){(double)n, idle ? 0 : 1, DOP};
    } else if (c->format == SND_PCM_FORMAT_S16_LE) {
        for (size_t i = 0; i < samples; i++)
            most = fmax(most, fabs((double)((const int16_t *)data)[i]) / 32768.0);
        c->last = ((const int16_t *)data)[samples - 1];
    } else if (c->format == SND_PCM_FORMAT_S24_3LE) {
        for (size_t i = 0; i < samples; i++) {
            int32_t w = (int32_t)((uint32_t)b[i * 3] << 8 | (uint32_t)b[i * 3 + 1] << 16 | (uint32_t)b[i * 3 + 2] << 24);
            most = fmax(most, fabs((double)w) / 2147483648.0);
            c->last = w >> 8;
        }
    } else {
        printf("  FAIL a format this ear does not know: %s\n", snd_pcm_format_name(c->format));
        _exit(1);
    }
    return (Piece){(double)n, most, PCM};
}
static volatile bool jack_fails, headphones_stall; /* a write to it, or to them, fails; they take nothing more */
snd_pcm_sframes_t __wrap_snd_pcm_writei(snd_pcm_t *p, const void *data, snd_pcm_uframes_t n) {
    Card *c = card_of(p);
    if (c == &card[0] && jack_fails)
        return jack_fails = false, -EIO;
    if (c == &card[0] && c->air && headphones_stall)
        return -EAGAIN;
    for (;;) {
        pthread_mutex_lock(&bench);
        if (c == &card[1] && !fake_dac) {
            pthread_mutex_unlock(&bench);
            return -ENODEV;
        }
        if (c->queued + (double)n <= (double)c->buffer && c->count < 4096)
            break;
        c->state = SND_PCM_STATE_RUNNING;
        pthread_mutex_unlock(&bench);
        usleep(1000);
    }
    c->queue[(c->head + c->count++) % 4096] = piece_of(c, data, n);
    c->queued += (double)n;
    pthread_mutex_unlock(&bench);
    return (snd_pcm_sframes_t)n;
}

/* --- The ear -------------------------------------------------------------------------------------------------------- */

static double asked[2], asked_before[2], asked_at; /* the level the listener set for each, dB; -999 is silence */
static double worst;                         /* the most anything has been louder than that, dB, since the last check */
static double heard[2];                      /* the loudest since ear_reset(), dB */
static Kind kind[2];
static double played[2];                     /* seconds of music that came out of each, since it was last set to 0 */

static void *ear(void *unused) {
    double last = now();
    for (;;) {
        usleep(500);
        double t = now(), dt = t - last;
        last = t;
        pthread_mutex_lock(&bench);
        for (int i = 0; i < 2; i++) {
            Card *c = &card[i];
            if (!c->open || c->state != SND_PCM_STATE_RUNNING || !c->count || (i && !fake_dac))
                continue;
            double due = dt * c->rate * SPEED;
            while (due > 0 && c->count) {
                Piece *q = &c->queue[c->head];
                double take = fmin(due, q->frames);
                double db = q->level > 0 ? to_db(q->level) + (i ? fake_dac_db() : 0) : -999;
                heard[i] = fmax(heard[i], db);
                kind[i] = q->kind;
                played[i] += take / c->rate;
                if (i || (AIR_ON_SAMPLES && c->air)) { /* what was already in the DAC's buffer keeps the level before for a moment */
                    double allowed = t - asked_at < 0.5 ? fmax(asked[i], asked_before[i]) : asked[i];
                    if (db > -200)
                        worst = fmax(worst, db - allowed);
                }
                q->frames -= take, due -= take, c->queued -= take;
                if (q->frames < 0.5) {
                    c->queued -= q->frames;
                    c->head = (c->head + 1) % 4096, c->count--;
                }
            }
        }
        pthread_mutex_unlock(&bench);
    }
    return unused;
}

/* --- What is tried -------------------------------------------------------------------------------------------------- */

static int wrong;
static const char *const KINDS[] = {"nothing", "PCM", "DoP"};

static void asks(int of, int percent) {
    pthread_mutex_lock(&bench);
    asked_before[of] = asked[of];
    /* the DAC by the jacks' law, headphones by HiBy's software curve */
    asked[of] = !percent ? -999 : of ? (double)alsa_volume_gain_db100(percent) / 100 : (double)swvolume_millibel(percent) / 10;
    asked_at = now();
    pthread_mutex_unlock(&bench);
}
static void volume(int percent) {
    asks(0, percent), asks(1, percent);
    set_volume_percent(percent);
}
/* What comes out of a card now is `k`, and no louder than asked nor more than `under` dB below it. */
static void comes(const char *what, int from, Kind k, double under) {
    usleep(700000);
    pthread_mutex_lock(&bench);
    heard[from] = -999, kind[from] = NOTHING;
    pthread_mutex_unlock(&bench);
    usleep(250000);
    pthread_mutex_lock(&bench);
    double db = heard[from], over = worst, want = from || (AIR_ON_SAMPLES && card[0].air) ? asked[from] : 0;
    Kind got = kind[from];
    worst = 0;
    pthread_mutex_unlock(&bench);
    bool ok = got == k && over <= SLACK && (want < -200 ? db < -200 : db <= want + SLACK && db >= want - under);
    if (want < -200)
        printf("  %s %s: %s, silence asked, %s\n", ok ? "ok  " : "FAIL", what, KINDS[got], db < -200 ? "silence" : "HEARD");
    else
        printf("  %s %s: %s at %.1f dB, %.1f asked%s\n", ok ? "ok  " : "FAIL", what, KINDS[got], db, want, from ? "" : " of the samples");
    if (over > SLACK)
        printf("       for a moment up to %.1f dB louder than asked\n", over);
    fflush(stdout);
    wrong += !ok;
}
static void is(const char *what, bool ok) {
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    fflush(stdout);
    wrong += !ok;
}
static double place(void) {
    double at = 0;
    audio_get_progress(&at, NULL);
    return at;
}
static void say(const char *s) { printf("%s\n", s); fflush(stdout); }
static void plug(const FakeDac *d) { fake_dac_plug(d); usbaudio_poll(); }
static void pull(void) { fake_dac_pull(); usbaudio_poll(); }
static void stop(void) { audio_stop(); usleep(400000); }

static volatile bool phone; /* a phone's or computer's music, over AirPlay or the Bluetooth receiver, at full level */
static int phone_bits;
static void *phone_plays(void *unused) {
    static int32_t loud32[441 * 2];
    static int16_t loud16[441 * 2];
    static unsigned char loud24[441 * 2 * 3];
    for (int i = 0; i < 441 * 2; i++) {
        loud32[i] = i % 4 < 2 ? 0x7FFF0000 : -0x7FFF0000;
        loud16[i] = i % 4 < 2 ? 0x7FFF : -0x7FFF;
        loud24[i * 3] = 0, loud24[i * 3 + 1] = i % 4 < 2 ? 0xFF : 0x01, loud24[i * 3 + 2] = i % 4 < 2 ? 0x7F : 0x80;
    }
    while (phone && !audio_external_begin_latency(44100, 2, phone_bits, 500)) /* a track just paused has it a moment more */
        usleep(100000);
    while (phone)
        audio_external_write(phone_bits == 32 ? (void *)loud32 : phone_bits == 16 ? (void *)loud16 : (void *)loud24, 441);
    audio_external_end();
    return unused;
}
static pthread_t phone_thread;
static void phone_on(int bits) { phone = true, phone_bits = bits; pthread_create(&phone_thread, NULL, phone_plays, NULL); }
static void phone_off(void) { phone = false; pthread_join(phone_thread, NULL); }
static void let_go(void) { while (audio_device_is_open()) usleep(20000); } /* a paused track keeps the output some seconds */

static const FakeDac GOOD = {"a DAC with a volume control", true, true, false, 254, -12700, 0};
static const FakeDac PCM_ONLY[] = {{.name = "A DAC with no volume control", .top = 1},
                                   {"A control that gives no dB scale", true, false, false, 100, -5000, 0},
                                   {"A control that does nothing", true, true, true, 100, -10000, 0}};
static const FakeDac SHALLOW = {"a control that stops at -30 dB", true, true, false, 30, -3000, 0};
static const char *dsd, *wav;

static void part_dsd(void) {
    say("The jacks, as they were: DSD as DoP, and a phone's music untouched");
    audio_play(dsd);
    comes("DSD", 0, DOP, 0.01);
    stop();
    phone_on(32);
    comes("a phone", 0, PCM, 0.01);
    is("to the last bit", card[0].last == 0x7FFF0000 >> 8);
    phone_off();
    say("A DAC with a volume control: DSD as DoP, turned down by it, as HiBy's player does");
    plug(&GOOD);
    audio_play(dsd);
    comes("DSD at 40", 1, DOP, 0.5);
    volume(15); comes("at 15", 1, DOP, 0.5);
    volume(70); comes("at 70", 1, DOP, 0.5);
    volume(0); comes("at 0", 1, DOP, 0);
    volume(40); comes("at 40 again", 1, DOP, 0.5);
    audio_pause(); usleep(400000); audio_resume();
    comes("after a pause", 1, DOP, 0.5);
    audio_play(wav);
    comes("a WAV after it", 1, PCM, 0.1);
    is("its control back at 0 dB", fake_dac_db() == 0);
    audio_play(dsd);
    comes("DSD after the WAV", 1, DOP, 0.5);
    fake_dac_most = 0;
    audio_play(dsd);
    comes("and after DSD", 1, DOP, 0.5);
    is("its control no higher between the two", fake_dac_most <= fake_dac_at);
}
static void part_phone(void) {
    say("A phone's music on a DAC with a volume control, over a DSD track that is paused");
    plug(&GOOD);
    audio_play(dsd); usleep(800000); audio_pause(); let_go();
    phone_on(32);
    comes("a phone, 32-bit", 1, PCM, 0.6);
    volume(15); comes("at 15", 1, PCM, 0.6);
    volume(0); comes("at 0", 1, PCM, 0);
    volume(40);
    audio_stop();
    comes("once the DSD track is stopped", 1, PCM, 0.6);
    phone_off();
    phone_on(16);
    comes("16-bit", 1, PCM, 0.6);
    phone_off();
    phone_on(24);
    comes("24-bit", 1, PCM, 0.6);
    audio_play(dsd); /* the phone's side is asked for the output and gives it back in its own time */
    usleep(100000);
    phone_off();
    comes("a DSD track started over the phone", 1, DOP, 0.5);
    audio_pause(); let_go();
    phone_on(32);
    audio_play(wav);
    usleep(100000);
    phone_off();
    comes("and a WAV", 1, PCM, 0.1);
}
static void part_pcm(void) {
    char text[128];
    for (int i = 0; i < 3; i++) {
        snprintf(text, sizeof(text), "%s: DSD as PCM, turned down as other music is", PCM_ONLY[i].name);
        say(text);
        plug(&PCM_ONLY[i]);
        audio_play(dsd);
        comes("DSD at 40", 1, PCM, 12);
        volume(15); comes("at 15", 1, PCM, 12);
        volume(0); comes("at 0", 1, PCM, 0);
        volume(40);
        stop();
        if (!i) {
            phone_on(32);
            comes("a phone", 1, PCM, 0.6);
            phone_off();
            no_filter = true;
            audio_play(dsd);
            comes("DSD that cannot be made PCM, not played at full level", 1, NOTHING, 999);
            no_filter = false;
            stop();
        }
        pull();
    }
}
static void part_moves(void) {
    say("A control that stops at -30 dB: DoP while it reaches, PCM from the same place below that");
    plug(&SHALLOW);
    volume(90);
    played[1] = 0;
    audio_play(dsd);
    comes("DSD at 90", 1, DOP, 1.0);
    sent_to = -1;
    volume(15);
    double at = played[1]; /* what the listener has heard, not what waits in the DAC's buffer */
    comes("at 15", 1, PCM, 12);
    printf("       heard to %.2f s, goes on from %.2f s\n", at, sent_to);
    is("from the same place", fabs(sent_to - at) < 0.15);
    volume(40);
    stop();
    pull();
    say("A DAC put in while a DSD track is paused on the jack, and pulled out again");
    audio_play(dsd);
    comes("on the jack", 0, DOP, 0.01);
    audio_pause(); usleep(300000);
    at = place();
    plug(&PCM_ONLY[0]);
    audio_resume();
    comes("on a DAC with no volume control", 1, PCM, 12);
    is("from the same place", place() >= at - 1 && place() < at + 8);
    stop();
    pull();
    audio_play(dsd); usleep(500000);
    audio_pause(); usleep(300000);
    plug(&GOOD);
    audio_resume();
    comes("on one with", 1, DOP, 0.5);
    pull();
    comes("pulled out, on the jack", 0, DOP, 0.01);
    stop();
}
/* As Sonix's bluetooth.c does it, by the engine's own choice among the outputs there are. A Sonix from before D487 took the
 * headphones, and the jack once they had gone, whatever was plugged in. */
void usbaudio_route_output(void) __attribute__((weak));
static void connect_headphones(bool on) {
    headphones = on;
    if (usbaudio_route_output)
        usbaudio_route_output();
    else
        audio_set_output_device(on ? HEADPHONES : NULL);
}
static void look(void) { usbaudio_poll(); output_follow(); } /* as Oasis does once a second (session.c, outputs_poll) */
/* The track goes on from what was heard of it, but for what still waited in the output's buffer, as on HiBy's player. */
static void goes_on(double heard_to) {
    double at = place();
    printf("       heard to %.2f s, goes on from %.2f s\n", heard_to, at);
    is("from the same place", at > heard_to - 0.15 && at < heard_to + 1);
}
static void levels(void) { /* the DAC at 40, the headphones at 80 */
    volume_profile_set_level(VOLUME_OUTPUT_USB, 40);
    volume_profile_set_level(VOLUME_OUTPUT_BLUETOOTH, 80);
    asks(0, 80), asks(1, 40);
}
static void turn_dac(int percent) { asks(1, percent), set_volume_percent(percent); }
static void part_dac_first(void) {
    levels();
    say("Bluetooth headphones that connect and go while a track plays on the DAC: it stays there, as on HiBy's player");
    plug(&GOOD);
    look();
    for (int i = 0; i < 2; i++) {
        Kind k = i ? DOP : PCM;
        double under = i ? 0.5 : 0.1;
        audio_play(i ? dsd : wav);
        comes(i ? "DSD on the DAC at 40" : "a WAV on the DAC at 40", 1, k, under);
        int others = opens[0], dac = opens[1];
        connect_headphones(true);
        look(), look();
        comes("headphones connected, still on the DAC at 40", 1, k, under);
        told = -1;
        turn_dac(30);
        comes("the DAC turned to 30", 1, k, under);
        is("which the headphones are not told", told == -1);
        turn_dac(40);
        connect_headphones(false);
        look(), look();
        comes("the headphones gone, still on the DAC at 40", 1, k, under);
        is("never opened again, there or elsewhere", opens[0] == others && opens[1] == dac);
        stop();
    }
    say("A DAC put in while a track plays on the headphones: it goes on on the DAC; pulled out, on the headphones");
    pull();
    connect_headphones(true);
    look();
    for (int i = 0; i < 2; i++) {
        audio_play(i ? dsd : wav);
        played[0] = 0;
        comes(i ? "DSD on the headphones at 80" : "a WAV on the headphones at 80", 0, PCM, i ? 12 : 0.1);
        is("on them, and not on the jack in their place", card[0].air);
        int others = opens[0];
        double at = played[0];
        if (i) { /* out of reach as well: they take nothing more, in the middle of a write */
            headphones_stall = true;
            usleep(300000);
            at = place();
        }
        fake_dac_plug(&GOOD);
        double began = now();
        look();
        printf("       the interface waited %.0f ms\n", (now() - began) * 1000);
        is("moved at once", now() - began < 0.5);
        headphones_stall = false;
        if (i)
            is("from the same place", fabs(place() - at) < 1);
        else
            goes_on(at);
        comes("on the DAC at 40", 1, i ? DOP : PCM, i ? 0.5 : 0.1);
        is("nothing left open on the headphones, and not by way of the jack", !card[0].open && opens[0] == others);
        told = -1;
        played[0] = 0;
        fake_dac_pull();
        usbaudio_poll();
        audio_pause(); /* as Oasis does when a DAC goes (D55) */
        output_follow();
        usleep(500000);
        is("the DAC pulled out: paused, nothing heard on them", audio_get_status() == AUDIO_STATUS_PAUSED && played[0] == 0);
        is("the headphones at their own level again", told == 80);
        audio_resume();
        comes("played, on the headphones at 80", 0, PCM, i ? 12 : 0.1);
        is("on them", card[0].air);
        stop();
    }
    say("A phone's music on the headphones, and a DAC put in: on the DAC, whatever the headphones do");
    phone_on(32);
    comes("a phone on the headphones at 80", 0, PCM, 0.6);
    headphones_stall = true; /* in the middle of a write, the rest of which was made for them */
    usleep(300000);
    fake_dac_plug(&GOOD);
    look();
    usleep(3000000);
    comes("on the DAC at 40", 1, PCM, 0.6);
    headphones_stall = false;
    connect_headphones(false), look(), connect_headphones(true), look();
    comes("the headphones gone and back, still on the DAC", 1, PCM, 0.6);
    phone_off();
    say("The headphones' stream breaks as a DAC is put in, and is opened again on it with a piece made for them");
    pull();
    look();
    audio_play(wav);
    comes("a WAV on them at 80", 0, PCM, 0.1);
    jack_fails = true;
    while (jack_fails)
        usleep(1000);
    fake_dac_plug(&GOOD); /* the engine waits 150 ms before it opens an output again */
    usbaudio_poll();
    volume_output_follow();
    comes("on the DAC at 40", 1, PCM, 0.1);
    stop();
}
static void part_headphones(void) {
    levels();
    look();
    say("Headphones with no DAC there: a track on the jack goes on on them as they connect, and on the jack once they have gone");
    for (int i = 0; i < 2; i++) {
        audio_play(i ? dsd : wav);
        played[0] = 0;
        comes(i ? "DSD on the jack" : "a WAV on the jack", 0, i ? DOP : PCM, 0.01);
        connect_headphones(true);
        double at = played[0], began = now();
        look();
        printf("       the interface waited %.0f ms\n", (now() - began) * 1000);
        is("moved at once", now() - began < 0.5);
        goes_on(at);
        comes("on the headphones at 80", 0, PCM, i ? 12 : 0.1);
        is("on them", card[0].air);
        headphones_stall = true; /* out of reach: they take nothing more, in the middle of a write */
        usleep(300000);
        connect_headphones(false);
        at = place();
        began = now();
        look();
        printf("       the interface waited %.0f ms\n", (now() - began) * 1000);
        is("let go of at once", now() - began < 0.5);
        headphones_stall = false;
        is("back from the same place", fabs(place() - at) < 1);
        comes("the headphones gone, on the jack", 0, i ? DOP : PCM, 0.01);
        is("on it", !card[0].air);
        stop();
    }
    say("The Bluetooth sound service started again under the headphones: the track opened again on it");
    connect_headphones(true);
    look();
    audio_play(wav);
    comes("a WAV on them", 0, PCM, 0.1);
    is("on them, and not on the jack in their place", card[0].air);
    int opened = opens[0];
    look();
    usleep(300000);
    is("left alone while nothing has changed", opens[0] == opened);
    headphones_streams++;
    look();
    comes("on the new bluealsa", 0, PCM, 0.1);
    is("opened again, once", opens[0] == opened + 1);
    stop();
    connect_headphones(false);
    look();
    say("Connected while the track is paused: it stays paused, and goes on on them");
    audio_play(wav);
    comes("a WAV on the jack", 0, PCM, 0.01);
    audio_pause(); usleep(300000);
    opened = opens[0];
    connect_headphones(true);
    look();
    usleep(500000);
    is("still paused, nothing opened", audio_get_status() == AUDIO_STATUS_PAUSED && opens[0] == opened);
    audio_resume();
    comes("then played, on the headphones", 0, PCM, 0.1);
    is("on them", card[0].air);
    stop();
    connect_headphones(false);
    look();
    say("A DAC put in while a track plays on the jack");
    asks(1, 40);
    audio_play(wav);
    played[0] = 0;
    comes("a WAV", 0, PCM, 0.01);
    plug(&PCM_ONLY[0]);
    double at = played[0];
    look();
    goes_on(at);
    comes("on the DAC", 1, PCM, 0.1);
    stop();
    pull();
    look();
    say("The jack's stream breaks just as a DAC is put in, before Oasis has looked");
    volume(40);
    audio_play(wav);
    comes("a WAV", 0, PCM, 0.01);
    plug(&PCM_ONLY[0]);
    jack_fails = true;
    comes("on the DAC", 1, PCM, 0.1);
}
static void part_refused(void) {
    say("A phone's music while a paused track still has the DAC, which it keeps five seconds: it is given up");
    plug(&GOOD);
    audio_play(wav); usleep(800000); audio_pause(); usleep(100000);
    phone_on(32);
    comes("a phone", 1, PCM, 0.6);
    phone_off();
    audio_resume();
    comes("the track again, on the DAC", 1, PCM, 0.1);
    audio_pause(); /* and the output asked for at once, as Sonix's airplay.c does when a phone starts over a track */
    phone_on(32);
    comes("a phone started over it", 1, PCM, 0.6);
    phone_off();
    stop();
    say("A phone's music while something else has the DAC: turned down once, by the jack it goes to");
    dac_held = true;
    phone_on(32);
    usleep(2500000);
    comes("a phone", 0, PCM, 0.01);
    phone_off();
    dac_held = false;
    pull();
    if (!__real_alsa_board_is_es9018k2m) /* only the F28's branch knows of it */
        return;
    say("The F28's own board, which has no DoP");
    no_dop_board = true;
    audio_play(dsd);
    comes("DSD", 0, PCM, 12);
    stop();
    no_filter = true;
    audio_play(dsd);
    comes("DSD that cannot be made PCM, not played as noise", 0, NOTHING, 999);
}

int main(int c, char **v) {
    static void (*const PARTS[])(void) = {part_dsd, part_phone, part_pcm, part_moves, part_headphones, part_refused, part_dac_first};
    int part = c == 5 ? atoi(v[1]) : 0;
    if (part < 1 || part > 7) return 64;
    dsd = v[3], wav = v[4];
    fake_dac_world();
    pthread_t t;
    pthread_create(&t, NULL, ear, NULL);
    config_init(v[2]);
    audio_init();
    audio_set_gapless(true);
    volume(40);
    PARTS[part - 1]();
    printf("%s part=%d wrong=%d\n", wrong ? "FAIL" : "OASIS_USB_VOLUME_ENGINE_OK", part, wrong);
    fflush(stdout);
    _exit(wrong != 0);
}
