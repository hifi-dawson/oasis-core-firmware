/* Slow roll-off kept on the AP80 Pro Max (D387): Sonix's own filterhold.c and alsa-controls.c against a made-up
 * ES9219C that does with register 7 what codec_es9219_v2.ko does. "Digital Filter" writes the filter (6, Slow, in the
 * top three bits) at once, the same value or not; the driver's unmute, 100 ms after a stream starts, writes the
 * register as 0, which is Fast. Built and run by tools/asan-check.sh:
 *
 *   gcc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I $SONIX tools/filter-hold-test.c \
 *       $SONIX/src/system/audio/filterhold.c $SONIX/src/system/audio/alsa-controls.c -lasound -lpthread \
 *       -Wl,--wrap=snd_ctl_open,--wrap=snd_ctl_close,--wrap=snd_ctl_elem_write,--wrap=snd_pcm_state,--wrap=snd_pcm_name \
 *       -o filter-hold-test && ./filter-hold-test
 *
 * The whole engine, with every way a stream starts, is tools/filter-hold-e2e.sh. */
#include <alsa/asoundlib.h>
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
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

static long now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}
static void wait_ms(int ms) { usleep((useconds_t)ms * 1000); }

/* --- The player, and what alsa-controls.c asks of the rest of it, none of it on this path ------------------------- */

static sysinfo_model_t player = {.name = "Hidizs AP80 Pro Max", .es9219 = true};
const sysinfo_model_t *sysinfo_model(void) { return &player; }
audio_status_t audio_get_status(void) { return AUDIO_STATUS_PLAYING; }
void bluetooth_notify_volume(int percent) { (void)percent; }
long config_get_int(const char *section, const char *key, long fallback) { (void)section, (void)key; return fallback; }
void config_set_int(const char *section, const char *key, long value) { (void)section, (void)key, (void)value; }
bool config_save(void) { return true; }
bool file_matches(const char *path, const char *what) { (void)path, (void)what; return false; }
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
int darwin_volume_limit_least(void) { return 0; }
void swvolume_set_index(int percent) { (void)percent; }
void usbaudio_apply_volume(int percent) { (void)percent; }

/* --- The converter ------------------------------------------------------------------------------------------------- */

static atomic_int reg7, writes, slow_bus_ms;

int __wrap_snd_ctl_open(snd_ctl_t **c, const char *name, int mode) { (void)mode; assert(!strcmp(name, "hw:0")); *c = (snd_ctl_t *)&reg7; return 0; }
int __wrap_snd_ctl_close(snd_ctl_t *c) { (void)c; return 0; }
int __wrap_snd_ctl_elem_write(snd_ctl_t *c, snd_ctl_elem_value_t *v) {
    (void)c;
    assert(!strcmp(snd_ctl_elem_value_get_name(v), "Digital Filter"));
    wait_ms(slow_bus_ms);
    reg7 = (snd_ctl_elem_value_get_integer(v, 0) == 6 ? 6 : 0) << 5;
    writes++;
    return 0;
}
#define SLOW (6 << 5)

/* --- The stream ------------------------------------------------------------------------------------------------------- */

static struct { const char *name; snd_pcm_state_t state; } stream = {"default", SND_PCM_STATE_RUNNING};
#define PCM ((snd_pcm_t *)&stream)
snd_pcm_state_t __wrap_snd_pcm_state(snd_pcm_t *p) { assert(p == PCM); return stream.state; }
const char *__wrap_snd_pcm_name(snd_pcm_t *p) { assert(p == PCM); return stream.name; }

/* A start, as the write that filled the buffer sees it, and the driver's unmute `late` ms after it was due. */
static void start(int late) {
    filter_hold_wrote(PCM, SND_PCM_STATE_PREPARED);
    wait_ms(100 + late);
    reg7 = 0;
}

int main(int c, char **v) {
    (void)v;
    if (c > 1) { /* another player: nothing is written, whatever its filter is */
        player = (sysinfo_model_t){.name = "HiBy R3 Pro II"};
        set_dac_filter(2);
        int chosen = writes;
        filter_hold_wrote(PCM, SND_PCM_STATE_PREPARED);
        wait_ms(1300);
        assert(chosen == 1 && writes == 1);
        printf("another player: nothing written again\n");
        return 0;
    }

    /* Fast chosen: the driver's unmute leaves the converter where it should be. */
    set_dac_filter(0);
    writes = 0;
    start(0);
    wait_ms(1200);
    assert(writes == 0 && reg7 == 0);

    /* Slow, at each start: back soon after the driver's unmute, and written twice, not for ever. */
    set_dac_filter(6);
    assert(reg7 == SLOW && get_dac_filter() == 6);
    wait_ms(1300);
    for (int i = 0; i < 2; i++) {
        writes = 0;
        start(0);
        assert(reg7 == 0);
        wait_ms(120);
        assert(reg7 == SLOW && writes == 1);
        wait_ms(1200);
        assert(reg7 == SLOW && writes == 2);
    }

    /* The unmute late, behind a busy core: the second write has it. */
    start(300);
    assert(reg7 == 0);
    wait_ms(900);
    assert(reg7 == SLOW);

    /* Starts one after another, as a run of skips has them: two writes after the last, not two for each. */
    wait_ms(100);
    writes = 0;
    for (int i = 0; i < 20; i++) {
        filter_hold_wrote(PCM, SND_PCM_STATE_PREPARED);
        wait_ms(20);
    }
    reg7 = 0;
    wait_ms(1300);
    assert(reg7 == SLOW && writes == 2);

    /* Only a start: not a write to a stream that runs already, as gapless joins are, nor to one still filling. */
    writes = 0;
    filter_hold_wrote(PCM, SND_PCM_STATE_RUNNING);
    stream.state = SND_PCM_STATE_PREPARED;
    filter_hold_wrote(PCM, SND_PCM_STATE_PREPARED);
    filter_hold_wrote(NULL, SND_PCM_STATE_PREPARED);
    stream.state = SND_PCM_STATE_RUNNING;
    /* Nor another output's: its start is not this converter's. */
    static const char *const OTHERS[] = {"bluealsa:DEV=00:00:00:00:00:00,PROFILE=a2dp", "plughw:1,0"};
    for (size_t i = 0; i < sizeof OTHERS / sizeof *OTHERS; i++) {
        stream.name = OTHERS[i];
        filter_hold_wrote(PCM, SND_PCM_STATE_PREPARED);
    }
    stream.name = "default";
    wait_ms(1300);
    assert(writes == 0);

    /* Chosen in the moment between a start and its unmute, which would undo it. */
    set_dac_filter(0);
    filter_hold_wrote(PCM, SND_PCM_STATE_PREPARED);
    wait_ms(50);
    set_dac_filter(6);
    wait_ms(50);
    reg7 = 0;
    wait_ms(1200);
    assert(reg7 == SLOW);

    /* The thread that plays is never held up, however long the converter's bus takes; and Fast, chosen while Slow is
     * being written again, is what the converter is left on. */
    slow_bus_ms = 300;
    long at = now_ms();
    filter_hold_wrote(PCM, SND_PCM_STATE_PREPARED);
    wait_ms(250); /* the first write is on its way */
    for (int i = 0; i < 100; i++) filter_hold_wrote(PCM, SND_PCM_STATE_PREPARED);
    assert(now_ms() - at < 290);
    set_dac_filter(0);
    wait_ms(1800);
    assert(reg7 == 0 && get_dac_filter() == 0);

    printf("OASIS_FILTER_HOLD_OK\n");
    return 0;
}
