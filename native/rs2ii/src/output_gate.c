/* The output kept closed where the player's row says so (D276, device.h's output_closed): the Surfans F28's first
 * sessions are silent. Sonix has no row for the F28, and with none it takes the R3 Pro II's path, whose ALSA controls
 * ("Output Port Switch", "Left Playback Volume") share their names with the F28's ES9018K2M's but not their meaning.
 * Rather than stop every way in one by one (a track, the queue, a resume, the volume, line out, the DAC page), the
 * three calls all of them come down to are wrapped at the link (Makefile.sonix's GLIBC=2.16, the F28's build): opening
 * a PCM, a PCM with its own configuration (Bluetooth's), and a card's controls. Closed, they answer -ENODEV, which
 * Sonix takes as a device that is not there: a track does not start, a level is not written. Elsewhere they are
 * ALSA's own. */
#ifdef OASIS_OUTPUT_GATE
#include "device.h"
#include <alsa/asoundlib.h>
#include <errno.h>
#include <stdio.h>

int __real_snd_pcm_open(snd_pcm_t **pcm, const char *name, snd_pcm_stream_t stream, int mode);
int __real_snd_pcm_open_lconf(snd_pcm_t **pcm, const char *name, snd_pcm_stream_t stream, int mode,
                              snd_config_t *lconf);
int __real_snd_ctl_open(snd_ctl_t **ctl, const char *name, int mode);

/* Closed, and said in the log the first times it is asked. */
static int closed(const char *what, const char *name) {
    static int told;
    if (!oasis_device()->output_closed)
        return 0;
    if (__sync_fetch_and_add(&told, 1) < 20)
        fprintf(stderr, "OASIS_OUTPUT_CLOSED %s %s\n", what, name ? name : "");
    return 1;
}

int __wrap_snd_pcm_open(snd_pcm_t **pcm, const char *name, snd_pcm_stream_t stream, int mode) {
    if (closed("pcm", name)) {
        if (pcm)
            *pcm = NULL;
        return -ENODEV;
    }
    return __real_snd_pcm_open(pcm, name, stream, mode);
}

int __wrap_snd_pcm_open_lconf(snd_pcm_t **pcm, const char *name, snd_pcm_stream_t stream, int mode,
                              snd_config_t *lconf) {
    if (closed("pcm", name)) {
        if (pcm)
            *pcm = NULL;
        return -ENODEV;
    }
    return __real_snd_pcm_open_lconf(pcm, name, stream, mode, lconf);
}

int __wrap_snd_ctl_open(snd_ctl_t **ctl, const char *name, int mode) {
    if (closed("controls", name)) {
        if (ctl)
            *ctl = NULL;
        return -ENODEV;
    }
    return __real_snd_ctl_open(ctl, name, mode);
}
#endif
