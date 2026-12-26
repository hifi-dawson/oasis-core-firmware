#ifndef USBAUDIO_H
#define USBAUDIO_H

#include <stdbool.h>
#include <stddef.h>

// Audio out of the USB-C port: a DAC or a pair of USB-C headphones, driven as
// a USB Audio Class device with this player as the host.
//
// The port comes up as a sink and a device, and in that state it never sees a
// peripheral at all -- no Type-C partner, no role change, nothing on the bus.
// One write changes that:
//
//     echo dual > /sys/class/typec/port0/port_type
//
// With that, the port toggles its CC pull-ups instead of only ever offering
// Rd, sees the headphones, becomes source and host, and the kernel enumerates
// them. Writing "host" to data_role is refused -- a role swap is not something
// userspace declares -- and is not needed: the port swaps by itself once it is
// allowed to be dual.
//
// So the whole feature is: allow dual role at startup, watch for a sound card
// that belongs to the USB bus, and point playback at it while it is there.
//
// The R1 has no Type-C class: its port is a TCS1421, switched between
// "NormalDRP" and "Sink" through /sys/devices/platform/tcs1421/tcs1421_cfg.
// The same rules apply to it, through that attribute (see the .c).

// Allows the port to take a peripheral. Returns whether the write was accepted.
// Safe when the port is already dual, and harmless where the attribute does not
// exist. Charging and the USB DAC mode are unaffected: a charger and a PC both
// present as sources, so the port still settles as sink and device with them.
bool usbaudio_init(void);

// The same write, made again whenever the port is found not to be dual. The
// setting does not stay put on its own -- see the .c -- so the poll re-asserts
// it rather than trusting the one at startup.
bool usbaudio_ensure_dual(void);

// Looks for a USB sound card and points playback at it, or takes playback back
// when it goes. Cheap: one readdir of /sys/class/sound, and it only acts when
// what it finds has changed. Called from the same once-a-second poll that
// watches the headphone jacks.
void usbaudio_poll(void);

// Points playback at the output that comes first of those there are: the DAC on
// the port, then Bluetooth headphones, then the jacks, as the stock player ranks
// them. Asked for by the poll, and by bluetooth.c as headphones come and go. The
// name is picked up at the next PCM open; nothing here interrupts a stream.
#define USBAUDIO_ROUTES_OUTPUT 1
void usbaudio_route_output(void);

// Whether the sound is going out over the port right now.
bool usbaudio_active(void);

// The card's name ("Headset", "USB Audio DAC"...), empty when there is none.
void usbaudio_card_name(char *out, size_t out_size);

// The volume, on the USB device's own control. The CS43198's attenuation is
// not in the path any more once the audio leaves as USB packets, so the
// built-in volume does nothing and this is what has to move instead. No-op
// when nothing is attached, or when the device exposes no volume control --
// some do not, and then the level belongs to whatever is on the far end.
void usbaudio_apply_volume(int percent);

// Whether the device on the port has such a control. False also when the port
// is empty. When it is false and the port is busy, nothing in the chain holds
// the level any more and the software volume takes it over -- see swvolume.c.
bool usbaudio_has_volume_control(void);

// DSD sent as DoP over the port. Its words are bits with a marker, not samples,
// and cannot be scaled, so its level can only be the device's own control's:
// the stock player leaves it to that control too.
//
// usbaudio_dop(true) puts the level there, before a DoP stream is opened, and
// says whether the control holds it: no louder than asked, on a control that
// has a dB scale, moves, and reaches that low. (As far as its driver says:
// Linux's answers a read from what it last wrote, so a control that takes a
// value and does nothing with it is not found out. The stock player does not
// look.) When it says no, nothing has changed and the track has to go as PCM.
// usbaudio_dop(false) gives the level back to the samples, once a stream of
// samples is open: not before, because until then what plays may be a DoP
// stream.
//
// Always yes with nothing on the port: the player's own converter holds it.
#define USBAUDIO_HAS_DOP_LEVEL 1
bool usbaudio_dop(bool on);

// Whether usbaudio_dop(true) would be worth asking: false when it is known
// that it would say no. Changes nothing.
bool usbaudio_takes_dop(void);

// Whether the level of the DoP stream that is open is still held. It stops
// being when the volume is turned down past the end of the control, or when
// the control is found to do nothing.
bool usbaudio_dop_held(void);

#endif /* USBAUDIO_H */
