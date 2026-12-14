/* The volume and its limit are the socket's in use (D389, GitHub issue 11): Oasis's volume_output.c on Sonix's own
 * alsa-controls.c, which keeps a level and a limit for each way out, with a made-up RS2 II around them: its two
 * sockets' switches, the engine's output and a config file. Built and run by tools/asan-check.sh. */
#include <alsa/asoundlib.h>
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/system/audio/alsa-controls.h"
#include "src/system/audio/audio.h"
#include "src/system/audio/darwinvol.h"
#include "src/system/audio/es9069q.h"
#include "src/system/audio/filterhold.h"
#include "src/system/audio/jackpins.h"
#include "src/system/audio/swvolume.h"
#include "src/system/audio/usbaudio.h"
#include "src/system/bluetooth/bluetooth.h"
#include "src/system/core/config.h"
#include "src/system/core/utils.h"
#include "src/system/device/sysinfo.h"
#include "volume_output.h"

/* --- The player ---------------------------------------------------------------------------------------------------- */

static bool phones_in, balanced_in;
static const char *output = "default";
static sysinfo_model_t player = {.name = "HiBy RS2 II", .darwin = true};
const sysinfo_model_t *sysinfo_model(void) { return &player; }
bool file_matches(const char *path, const char *what) {
    assert(!strcmp(what, "1"));
    return strstr(path, "/balance/") ? balanced_in : strstr(path, "/headset/") ? phones_in : false;
}
void audio_get_output_device(char *out, size_t size) { snprintf(out, size, "%s", output); }
audio_status_t audio_get_status(void) { return AUDIO_STATUS_PLAYING; }
int __wrap_snd_ctl_open(snd_ctl_t **c, const char *name, int mode) { (void)c, (void)name, (void)mode; return -1; }

/* --- Its settings -------------------------------------------------------------------------------------------------- */

static struct { char key[64]; long value; } kept[32];
static int kept_count;
static long *kept_at(const char *section, const char *key, bool make) {
    char name[64];
    snprintf(name, sizeof(name), "%s/%s", section, key);
    for (int i = 0; i < kept_count; i++)
        if (!strcmp(kept[i].key, name))
            return &kept[i].value;
    if (!make)
        return NULL;
    assert(kept_count < 32);
    snprintf(kept[kept_count].key, sizeof(kept[0].key), "%s", name);
    return &kept[kept_count++].value;
}
long config_get_int(const char *section, const char *key, long fallback) {
    long *v = kept_at(section, key, false);
    return v ? *v : fallback;
}
void config_set_int(const char *section, const char *key, long value) { *kept_at(section, key, true) = value; }
bool config_save(void) { return true; }

/* --- What alsa-controls.c asks of the rest, none of it what is tried here ---------------------------------------------- */

void filter_hold_chosen(void) {}
void bluetooth_notify_volume(int percent) { (void)percent; }
bool jackpins_applies(void) { return false; }
int jackpins_state(void) { return 0; }
bool es9069q_applies(void) { return false; }
void es9069q_set_volume(int index) { (void)index; }
void es9069q_set_mute(bool muted) { (void)muted; }
void es9069q_set_filter(int filter) { (void)filter; }
void es9069q_set_gain(bool high) { (void)high; }
void es9069q_set_balanced(bool balanced) { (void)balanced; }
void darwin_trim_set_db10(int db10) { (void)db10; }
void darwin_volume_set_top(long top) { (void)top; }
bool darwin_volume_fine(void) { return false; }
long darwin_volume_chip(int percent) { return percent; }
int darwin_volume_trim_db10(int percent) { (void)percent; return 0; }
int darwin_volume_db10(int scale, int percent) { (void)scale, (void)percent; return 0; }
int darwin_volume_shown(int percent, bool untrimmed) { (void)untrimmed; return percent; }
int darwin_volume_limit_least(void) { return 5; }
void swvolume_set_index(int percent) { (void)percent; }
void usbaudio_apply_volume(int percent) { (void)percent; }

/* --- Tried --------------------------------------------------------------------------------------------------------- */

static void plug(bool phones, bool balanced) { phones_in = phones, balanced_in = balanced; }
static void at(const char *what, volume_output_t out, int percent) {
    if (volume_profile_output() != out || get_volume_percent() != percent) {
        printf("volume-output-test: %s: output %d at %d, not output %d at %d\n", what, volume_profile_output(),
               get_volume_percent(), out, percent);
        exit(1);
    }
}

int main(int c, char **v) {
    if (c > 1 && !strcmp(v[1], "fixed")) { /* Volume at start (D392): a set level, whichever way out is used first */
        config_set_int("player", "volume", 60);
        config_set_int("player", "volume_balanced", 58);
        config_set_int("player", "volume_usb", 70);
        config_set_int("player", "start_volume", 20);
        plug(true, false);
        set_volume_percent(40);
        set_volume_percent(volume_output_start(true));
        at("started at a set volume", VOLUME_OUTPUT_PHONES, 20);
        plug(false, true);
        volume_output_follow();
        at("4.4 mm, first used since", VOLUME_OUTPUT_BALANCED, 20);
        output = "plughw:1,0";
        volume_output_follow();
        at("USB-C, first used since", VOLUME_OUTPUT_USB, 20);
        set_volume_percent(35);
        output = "default";
        volume_output_follow();
        output = "plughw:1,0";
        volume_output_follow();
        at("USB-C as it was left", VOLUME_OUTPUT_USB, 35);
        output = "default";
        plug(false, true);
        set_volume_percent(volume_output_start(true));
        at("started on 4.4 mm at a set volume", VOLUME_OUTPUT_BALANCED, 20);
        config_set_int("player", "volume_balanced", 58); /* a guest over another player keeps that player's levels */
        set_volume_percent(volume_output_start(false));
        at("a guest", VOLUME_OUTPUT_BALANCED, 58);
        puts("a start at a set volume");
        return 0;
    }
    if (c > 1) { /* a start on 4.4 mm: the engine is at its own 40 % by then, which is not 3.5 mm's level */
        config_set_int("player", "volume", 12);
        config_set_int("player", "volume_balanced", 30);
        plug(false, true);
        set_volume_percent(40);
        set_volume_percent(volume_output_start(true));
        at("a start on 4.4 mm", VOLUME_OUTPUT_BALANCED, 30);
        assert(config_get_int("player", "volume", 0) == 12); /* kept as it was, were the player to stop here */
        plug(true, false);
        volume_output_follow();
        at("3.5 mm after a start on 4.4 mm", VOLUME_OUTPUT_PHONES, 12);
        puts("a start on 4.4 mm leaves 3.5 mm its level");
        return 0;
    }
    config_set_int("player", "volume", 40);
    config_set_int("player", "volume_balanced", 30);
    config_set_int("player", "volume_usb", 70);
    config_set_int("audio", "volume_limit", 1);
    config_set_int("audio", "volume_limit_phones", 50);
    config_set_int("audio", "volume_limit_balanced", 35);
    config_set_int("audio", "volume_limit_usb", 80);

    /* Started with the 3.5 mm plug in: its own level. */
    plug(true, false);
    set_volume_percent(volume_output_start(true));
    at("started on 3.5 mm", VOLUME_OUTPUT_PHONES, 40);
    assert(!volume_output_follow()); /* nothing changed, nothing done */

    /* The 4.4 mm plug in its place, with Oasis running: that socket's level, and that socket's limit. */
    plug(false, false);
    volume_output_follow();
    plug(false, true);
    assert(volume_output_follow());
    at("moved to 4.4 mm", VOLUME_OUTPUT_BALANCED, 30);
    set_volume_percent(100);
    at("4.4 mm turned right up", VOLUME_OUTPUT_BALANCED, 35);

    /* And back: 3.5 mm as it was left, held by its own limit. */
    plug(true, false);
    assert(volume_output_follow());
    at("back on 3.5 mm", VOLUME_OUTPUT_PHONES, 40);
    set_volume_percent(100);
    at("3.5 mm turned right up", VOLUME_OUTPUT_PHONES, 50);

    /* A limit brought down on the page for the socket not in use touches nothing now, and holds it later. */
    volume_limit_set(VOLUME_OUTPUT_BALANCED, 20);
    at("the other socket's limit", VOLUME_OUTPUT_PHONES, 50);
    plug(false, true);
    volume_output_follow();
    at("4.4 mm under its new limit", VOLUME_OUTPUT_BALANCED, 20);

    /* USB-C has its own too, whatever is in the sockets. */
    output = "plughw:1,0";
    assert(volume_output_follow());
    at("USB-C", VOLUME_OUTPUT_USB, 70);
    set_volume_percent(100);
    at("USB-C turned right up", VOLUME_OUTPUT_USB, 80);

    /* Bluetooth as before (D255): its own level, and back to the socket in use. */
    output = "bluealsa:DEV=00:00:00:00:00:01,PROFILE=a2dp";
    assert(volume_output_follow());
    assert(volume_profile_is_bluetooth());
    output = "default";
    assert(volume_output_follow());
    at("back from Bluetooth", VOLUME_OUTPUT_BALANCED, 20);

    /* Started on 4.4 mm, then 3.5 mm: 4.4 mm's higher limit must not let 3.5 mm past its own. */
    volume_limit_set(VOLUME_OUTPUT_BALANCED, 100);
    volume_limit_set(VOLUME_OUTPUT_PHONES, 25);
    set_volume_percent(volume_output_start(true));
    set_volume_percent(90);
    at("started on 4.4 mm", VOLUME_OUTPUT_BALANCED, 90);
    plug(true, false);
    volume_output_follow();
    at("3.5 mm after a loud 4.4 mm", VOLUME_OUTPUT_PHONES, 25);

    /* Line out is the fixed level of the socket it was switched on for: the other socket ends it. */
    lineout_set(true);
    assert(lineout_is_active() && get_volume_percent() == 100);
    plug(false, true);
    volume_output_follow();
    assert(!lineout_is_active());
    at("4.4 mm after line out on 3.5 mm", VOLUME_OUTPUT_BALANCED, 90);

    /* Each is kept for the next start. */
    volume_profile_persist_now();
    assert(config_get_int("player", "volume", 0) == 25 && config_get_int("player", "volume_balanced", 0) == 90 &&
           config_get_int("player", "volume_usb", 0) == 80);
    puts("OASIS_VOLUME_OUTPUT_TEST_OK");
    return 0;
}
