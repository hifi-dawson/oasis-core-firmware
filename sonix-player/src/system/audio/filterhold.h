#ifndef FILTERHOLD_H
#define FILTERHOLD_H

#include <alsa/asoundlib.h>

// Slow roll-off kept on the AP80 Pro Max, whose converter's driver puts it
// back on Fast as every stream starts. See filterhold.c.
//
// Called after every write to a stream, and after one started by hand, with
// the state the stream had before. Where that is what started it, on this
// converter and with Slow chosen, the filter is written again a moment later,
// from a thread of its own. Never waits, whatever the converter is doing.
void filter_hold_wrote(snd_pcm_t *pcm, snd_pcm_state_t before);

// The same, for a filter that has just been chosen: the stream may have started
// so lately that the driver has yet to undo it. Makes the thread the first
// time, so not for the playback thread. set_dac_filter() calls it.
void filter_hold_chosen(void);

#endif
