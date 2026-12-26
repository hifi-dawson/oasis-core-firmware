/* What plays, moved to the way out in use as it changes (D485). The engine picks an output only as it opens one, so a
 * track went on where it had begun: on the USB-C DAC or the jack once headphones were connected, and at their volume,
 * which could be louder. SonixOS opens it again from its own interface (btaudio.c, routing_watch_cb), which Oasis does
 * not have. HiBy's player closes the output in use, sets the volume of the new one and goes on there; the same here, in
 * that order, so that nothing is heard on the old output at the new one's level.
 *
 * A paused track needs nothing: it is always opened afresh when played. A phone's music follows by itself in the engine. */
#include "output_follow.h"
#include <stdio.h>
#include <string.h>
#include "volume_output.h"
#include "src/system/audio/audio.h"
#include "src/system/bluetooth/bluetooth.h"

#define LET_GO_MS 1000 /* the longest the old output is waited for: it takes a few hundredths of a second */

bool output_follow(void) {
    static char known[160];
    static unsigned known_streams;
    char device[sizeof(known)], file[512] = "";
    audio_get_output_device(device, sizeof(device));
    unsigned streams = bluetooth_output_generation(); /* one more when bluealsa was started again under the same name */
    bool moved = known[0] && (strcmp(device, known) || (streams != known_streams && !strncmp(device, "bluealsa", 8)));
    snprintf(known, sizeof(known), "%s", device);
    known_streams = streams;

    bool playing = moved && audio_get_status() == AUDIO_STATUS_PLAYING, closed = false;
    double at = 0;
    if (playing) {
        audio_get_current_file(file, sizeof(file));
        audio_get_progress(&at, NULL);
        audio_pause(); /* the engine keeps the file and the place of a paused track it closes */
        closed = audio_suspend_freeze(LET_GO_MS);
    }
    bool changed = volume_output_follow();
    if (playing) {
        /* to where, without the headphones' own address */
        printf("OASIS_OUTPUT_FOLLOW %.*s at=%.1f%s\n", (int)strcspn(device, ":"), device, at,
               closed ? "" : " (the last one was not let go)");
        if (closed)
            audio_resume();
        else
            audio_play_at(file, at); /* stopped by then, and the file forgotten */
    }
    return changed;
}
