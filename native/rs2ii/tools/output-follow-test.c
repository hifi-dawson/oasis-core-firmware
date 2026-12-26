/* What plays following the way out in use (D485): Oasis's output_follow.c alone, with a made-up engine that writes down
 * what it is told and in which order. The whole engine is tools/usb-volume-e2e.sh's. */
#include "output_follow.h"
#include <stdio.h>
#include <string.h>
#include "volume_output.h"
#include "src/system/audio/audio.h"
#include "src/system/bluetooth/bluetooth.h"

#define AIR "bluealsa:DEV=00:00:00:00:00:00,PROFILE=a2dp"
static const char *device = "default";
static unsigned streams;
static audio_status_t status = AUDIO_STATUS_STOPPED;
static bool sticks, level_moves;
static char told[200];
static int wrong;

static void tell(const char *what) { strcat(strcat(told, told[0] ? " " : ""), what); }
void audio_get_output_device(char *out, size_t size) { snprintf(out, size, "%s", device); }
unsigned bluetooth_output_generation(void) { return streams; }
audio_status_t audio_get_status(void) { return status; }
void audio_get_current_file(char *out, size_t size) { snprintf(out, size, "/a song.flac"); }
void audio_get_progress(double *at, double *length) { *at = 12.5; if (length) *length = 200; }
void audio_pause(void) { tell("pause"), status = AUDIO_STATUS_PAUSED; }
bool audio_suspend_freeze(int ms) {
    tell(ms > 0 && ms <= 1000 ? "close" : "close-too-long");
    if (sticks)
        status = AUDIO_STATUS_STOPPED;
    return !sticks;
}
void audio_resume(void) { tell("resume"), status = AUDIO_STATUS_PLAYING; }
int audio_play_at(const char *file, double at) {
    char what[80];
    snprintf(what, sizeof(what), "play:%s@%.1f", file, at);
    return tell(what), status = AUDIO_STATUS_PLAYING, 0;
}
bool volume_output_follow(void) { return tell("level"), level_moves; }

static void looks(const char *what, const char *expected, audio_status_t then) {
    told[0] = 0;
    bool changed = output_follow(), ok = !strcmp(told, expected) && status == then && changed == level_moves;
    printf("%s %s: %s\n", ok ? "ok  " : "FAIL", what, told);
    wrong += !ok;
}

int main(void) {
    const audio_status_t PLAYING = AUDIO_STATUS_PLAYING, PAUSED = AUDIO_STATUS_PAUSED, STOPPED = AUDIO_STATUS_STOPPED;
    status = PLAYING, device = "plughw:1,0", streams = 3;
    looks("the first look, with a track already on its output", "level", PLAYING);
    looks("nothing changed", "level", PLAYING);
    level_moves = true;
    device = AIR;
    looks("headphones connected: the old output closed before the level moves", "pause close level resume", PLAYING);
    level_moves = false;
    looks("once only", "level", PLAYING);
    streams++;
    looks("bluealsa started again under them", "pause close level resume", PLAYING);
    device = "plughw:1,0", sticks = true;
    looks("an output that does not let go", "pause close level play:/a song.flac@12.5", PLAYING);
    sticks = false, streams++;
    looks("bluealsa started again, the music elsewhere", "level", PLAYING);
    device = "default", status = PAUSED;
    looks("paused, it stays as it is", "level", PAUSED);
    status = PLAYING;
    looks("and played after, it is where it should be", "level", PLAYING);
    device = AIR, status = STOPPED;
    looks("nothing playing", "level", STOPPED);
    printf("%s wrong=%d\n", wrong ? "FAIL" : "OASIS_OUTPUT_FOLLOW_OK", wrong);
    return wrong != 0;
}
