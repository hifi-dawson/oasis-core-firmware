/* The level over USB-C (D483): Sonix's own usbaudio.c and swvolume.c on made-up DACs (usb-dac-fake.h). Where the level
 * is, on the DAC's control or on the samples, for music and for DSD sent as DoP; when a DAC may have DoP at all; and
 * which of the two moves first. And which output is chosen, of a DAC, Bluetooth headphones and the jacks (D487). Built
 * and run by tools/asan-check.sh; needs root, for a /sys/class of its own. */
#define _GNU_SOURCE
#include "usb-dac-fake.h"
#include <assert.h>
#include <pthread.h>
#include "src/system/audio/alsa-controls.h"
#include "src/system/audio/audio.h"
#include "src/system/audio/swvolume.h"
#include "src/system/audio/usbaudio.h"
#include "src/system/bluetooth/bluetooth.h"
#include "src/system/core/config.h"
#include "src/system/device/usb.h"

/* --- What the two ask of the rest ---------------------------------------------------------------------------------- */

static int percent = 40;
static bool hardware; /* [usb] hardware_volume, which Oasis leaves off */
int get_volume_percent(void) { return percent; }
long alsa_volume_gain_db100(int p) { return p <= 0 ? -15000 : (p - 100) * 70; } /* 0 dB at 100, -69.3 at 1 */
bool audio_output_is_bluetooth(void) { return false; }
static char output[64] = "default";
static int moved; /* how often the output has become another */
void audio_set_output_device(const char *pcm) {
    moved += strcmp(output, pcm ? pcm : "default") != 0;
    snprintf(output, sizeof(output), "%s", pcm ? pcm : "default");
}
void audio_get_output_device(char *out, size_t size) { snprintf(out, size, "%s", output); }
static bool headphones;
bool bluetooth_audio_active(void) { return headphones; }
#define HEADPHONES "bluealsa:DEV=00:00:00:00:00:00,PROFILE=a2dp"
static volatile bool dawdles; /* between what it reads of the headphones and what is done with it */
void bluetooth_output_pcm(char *out, int size) {
    snprintf(out, (size_t)size, "%s", headphones ? HEADPHONES : "");
    if (dawdles)
        dawdles = false, usleep(50000);
}
void usbaudio_route_output(void) __attribute__((weak)); /* not in a Sonix from before D487 */
bool usb_vbus_present(void) { return false; }
long config_get_int(const char *section, const char *key, long fallback) {
    return !strcmp(section, "usb") && !strcmp(key, "hardware_volume") ? hardware : fallback;
}

/* --- Tried ---------------------------------------------------------------------------------------------------------- */

static double samples_db(void) { /* what is done to the samples; -999 is silence */
    int32_t s = 0x40000000;
    swvolume_apply_s32(&s, 1);
    return s ? 20 * log10((double)s / 0x40000000) : -999;
}
static void level(const char *what, double control, double samples, double slack) {
    double c = fake_dac_db(), s = samples_db();
    if (fabs(c - control) > slack || fabs(s - samples) > slack) {
        printf("usb-volume-test: %s, %s at %d: the control at %.2f dB and the samples at %.2f, not %.2f and %.2f\n",
               fake_dac ? fake_dac->name : "no DAC", what, percent, c, s, control, samples);
        exit(1);
    }
}
static bool never_let_go = true;
static double held_as_written(void) { never_let_go = never_let_go && usbaudio_dop_held(); return samples_db(); }
static void at(int p) { percent = p; usbaudio_apply_volume(p); }
static void plug(const FakeDac *d) { fake_dac_plug(d); usbaudio_poll(); }
static void pull(void) { fake_dac_pull(); usbaudio_poll(); }
static void connect_headphones(bool on) { /* as bluetooth.c does it */
    headphones = on;
    if (usbaudio_route_output)
        usbaudio_route_output();
    else
        audio_set_output_device(on ? HEADPHONES : NULL);
}

static void *looks(void *unused) { usbaudio_route_output(); return unused; }

int main(void) {
    static const FakeDac GOOD = {"a DAC with a volume control", true, true, false, 254, -12700, 0};
    static const FakeDac OVER = {"one whose control goes above 0 dB", true, true, false, 140, -6400, 600};
    static const FakeDac COARSE = {"one with 5 dB steps", true, true, false, 20, -10000, 0};
    static const FakeDac SHALLOW = {"one that stops at -30 dB", true, true, false, 30, -3000, 0};
    static const FakeDac NONE = {.name = "one with no volume control", .top = 1};
    static const FakeDac NO_SCALE = {"one that gives no dB scale", true, false, false, 100, -5000, 0};
    static const FakeDac STUCK = {"one whose control does nothing", true, true, true, 100, -10000, 0};
    fake_dac_world();
    swvolume_set_index(percent);

    /* Nothing on the port: the player's own converter has the level, and DoP is its business. */
    usbaudio_poll();
    assert(usbaudio_takes_dop() && usbaudio_dop(true) && usbaudio_dop_held());
    level("DoP on the jack", 0, 0, 0);
    usbaudio_dop(false);

    /* Music, as it was: the control at 0 dB and the samples turned down; or, by the setting, the other way round. */
    plug(&GOOD);
    level("music", 0, -42, 0.01);
    at(0);
    level("music", -127, -999, 0.01);
    at(100);
    level("music", 0, 0, 0);
    hardware = true, at(40);
    level("music on the control", -42, 0, 0.01);
    hardware = false, at(40);

    /* DoP: all of it on the control, and back. */
    assert(usbaudio_takes_dop() && usbaudio_dop(true) && usbaudio_dop_held());
    level("DoP", -42, 0, 0.01);
    for (int p = 1; p <= 100; p++) {
        at(p);
        if (!usbaudio_dop_held() || fake_dac_db() * 100 > (double)alsa_volume_gain_db100(p) + 0.01) {
            printf("usb-volume-test: DoP at %d: %.2f dB, %s, of %ld asked\n", p, fake_dac_db(), usbaudio_dop_held() ? "held" : "not held", alsa_volume_gain_db100(p));
            return 1;
        }
    }
    /* The playback thread asks this at any moment: not "no" for the time it takes to write a level that is held. */
    fake_dac_samples_at_write = held_as_written;
    at(41), at(40);
    fake_dac_samples_at_write = NULL;
    if (!never_let_go) {
        printf("usb-volume-test: DoP said not to be held while its level was being written\n");
        return 1;
    }
    /* A plug that lost contact for less than the port is looked at: the same card, its control back at its top. */
    fake_dac_again();
    assert(usbaudio_dop(true));
    level("DoP on a DAC that was gone for a moment", -42, 0, 0.01);
    int32_t words[4] = {0x05123400, (int32_t)0x05FFFF00, (int32_t)0xFA567800, (int32_t)0xFA000000}, same[4];
    memcpy(same, words, sizeof(words));
    swvolume_apply_dop(words, 4);
    assert(!memcmp(words, same, sizeof(words))); /* its words are never scaled */
    at(0);
    swvolume_apply_dop(words, 4); /* DSD's silence, still marked as DoP */
    assert(words[0] == 0x05696900 && words[1] == 0x05696900 && words[2] == (int32_t)0xFA696900 && words[3] == (int32_t)0xFA696900);
    assert(usbaudio_dop_held());
    at(40);
    usbaudio_dop(false);
    level("music after DoP", 0, -42, 0.01);
    pull();

    plug(&OVER);
    level("music", 0, -42, 0.01);
    assert(usbaudio_dop(true));
    level("DoP", -42, 0, 0.01);
    usbaudio_dop(false);
    pull();

    /* A step at or below what is asked, never above it. */
    plug(&COARSE);
    percent = 39; /* -42.7 */
    assert(usbaudio_dop(true));
    level("DoP", -45, 0, 0.01);
    usbaudio_dop(false);
    pull();
    percent = 40;

    /* While it reaches; turned down past its end the DoP is not held, and it says so without being asked to play. */
    plug(&SHALLOW);
    assert(!usbaudio_takes_dop() && !usbaudio_dop(true));
    level("DoP it could not hold, so music", 0, -42, 0.01);
    at(80);
    assert(usbaudio_takes_dop() && usbaudio_dop(true));
    level("DoP", -14, 0, 0.01);
    at(40);
    assert(!usbaudio_dop_held());
    at(0);
    assert(usbaudio_dop_held()); /* silence is in the words */
    usbaudio_dop(false);
    at(40);
    level("music again", 0, -42, 0.01);
    pull();

    /* No level of its own that can be set, or known: no DoP, and the samples have all of it. */
    static const FakeDac *const NOT[] = {&NONE, &NO_SCALE, &STUCK};
    for (int i = 0; i < 3; i++) {
        plug(NOT[i]);
        assert(!usbaudio_dop(true));
        level("DoP refused", 0, -42, 0.01);
        at(20);
        level("music", 0, -56, 0.01);
        percent = 40;
        assert(!usbaudio_takes_dop());
        pull();
    }

    /* Put in while a DSD track is loaded: at its level before the sound can go there. */
    assert(usbaudio_dop(true));
    plug(&GOOD);
    assert(usbaudio_dop_held());
    level("DoP, put in", -42, 0, 0.01);
    pull();
    plug(&NONE);
    assert(!usbaudio_dop_held());
    level("DoP, put in", 0, -42, 0.01);
    pull();
    usbaudio_dop(false);

    /* As the level goes from one to the other, one of them is always holding it. */
    plug(&GOOD);
    for (int i = 0; i < 6; i++) {
        fake_dac_samples_at_write = samples_db;
        usbaudio_dop(i % 2 == 0);
        fake_dac_samples_at_write = NULL;
        assert(fabs(fake_dac_samples_were + 42) < 0.01); /* the samples still, or already, turned down */
    }
    usbaudio_dop(false);

    /* The DAC first, as HiBy's player ranks them, then the headphones, then the jacks. */
    assert(!strcmp(output, "plughw:1,0"));
    moved = 0;
    connect_headphones(true);
    usbaudio_poll(), usbaudio_poll();
    assert(!moved); /* headphones that connect leave it on the DAC, and so do those that go */
    connect_headphones(false);
    usbaudio_poll(), usbaudio_poll();
    assert(!moved);
    level("music, the headphones come and gone", 0, -42, 0.01);
    /* Another DAC in its place while headphones are connected, under the same number: read afresh. */
    connect_headphones(true);
    pull();
    assert(!strcmp(output, HEADPHONES) && !usbaudio_active());
    plug(&NONE);
    assert(!strcmp(output, "plughw:1,0") && !usbaudio_has_volume_control());
    level("music, on another DAC", 0, -42, 0.01);
    pull();
    assert(!strcmp(output, HEADPHONES));
    connect_headphones(false);
    assert(!strcmp(output, "default"));
    moved = 0;
    usbaudio_poll();
    assert(!moved && !usbaudio_active());
    /* Headphones that connect just as another thread is choosing, on what it read before: theirs is the last word. */
    pthread_t other;
    dawdles = true;
    assert(!pthread_create(&other, NULL, looks, NULL));
    while (dawdles)
        usleep(100);
    connect_headphones(true);
    pthread_join(other, NULL);
    assert(!strcmp(output, HEADPHONES));
    connect_headphones(false);
    puts("the level over USB-C: on the samples, or for DoP on the DAC's own control; and the DAC before Bluetooth headphones");
    return 0;
}
