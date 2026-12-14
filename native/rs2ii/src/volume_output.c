/* Which way out the volume is for (D389). The engine keeps a level and a limit for the 3.5 mm and the 4.4 mm socket,
 * USB-C and Bluetooth, and uses those of the one it is told is in use. SonixOS tells it once a second from its own
 * interface (btaudio.c, routing_watch_cb), which Oasis does not have: Oasis had said so at its start and for Bluetooth
 * alone (D255), so a plug moved to the other socket kept the level and the limit of the one it came from. */
#include "volume_output.h"
#include <stddef.h>
#include <string.h>
#include "src/system/audio/alsa-controls.h"
#include "src/system/audio/audio.h"
#include "src/system/core/config.h"

/* The engine's output names Bluetooth and USB-C; the two sockets are one output to it, told apart by their switches.
 * With nothing plugged in it is the 3.5 mm one, as in SonixOS. */
static volume_output_t in_use(void) {
    char device[160];
    audio_get_output_device(device, sizeof(device));
    if (!strncmp(device, "bluealsa", 8))
        return VOLUME_OUTPUT_BLUETOOTH;
    if (!strncmp(device, "plughw:", 7))
        return VOLUME_OUTPUT_USB;
    return headphone_jack_state() == JACK_BALANCED ? VOLUME_OUTPUT_BALANCED : VOLUME_OUTPUT_PHONES;
}

int volume_output_start(bool alone) {
    int wired = (int)config_get_int("player", "volume", 30);
    int over_air = (int)config_get_int("wireless", "bt_volume", wired);
    int balanced = (int)config_get_int("player", "volume_balanced", wired);
    int usb = (int)config_get_int("player", "volume_usb", wired);
    /* Volume at start (D168): a set level in place of those kept, for the sockets and USB-C alike, as the first used need
     * not be the one plugged in now. Bluetooth keeps its own. Until D392 it was taken only as a guest, where it is not
     * offered. */
    int set = alone ? (int)config_get_int("player", "start_volume", 0) : 0;
    if (set > 0)
        wired = balanced = usb = set;
    volume_profile_init(wired, over_air); /* D255: Bluetooth's own level */
    volume_profile_set_level(VOLUME_OUTPUT_BALANCED, balanced);
    volume_profile_set_level(VOLUME_OUTPUT_USB, usb);
    if (headphone_jack_state() != JACK_BALANCED)
        return wired;
    /* The engine notes the level it is at, audio_init()'s 40 %, as that of the socket it leaves: 3.5 mm gets its own back. */
    volume_profile_set_output(VOLUME_OUTPUT_BALANCED);
    volume_profile_set_level(VOLUME_OUTPUT_PHONES, wired);
    volume_profile_persist_now();
    return balanced;
}

bool volume_output_follow(void) {
    volume_output_t out = in_use();
    if (out == volume_profile_output())
        return false;
    volume_profile_set_output(out);
    return true;
}
