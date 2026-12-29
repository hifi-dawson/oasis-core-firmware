#ifndef ES9069Q_H
#define ES9069Q_H

#include <stdbool.h>

// The Shanling M1 Plus's audio board: an ESS ES9069Q behind a Gowin GW1N-1
// FPGA, a 3.5 mm and a 4.4 mm socket (M1PLUS.md, "Sound").
//
// The sound card has two ALSA controls the stock app never touches; the
// board is driven through the stock codec module's misc device,
// /dev/shanling_dac, with ioctls 0xC0044D00 + n taking an int (read from the
// module's disassembly, see dacctl.c in sonix-packer/m1plus):
//
//   0x1A power   1 = supply GPIOs and FPGA power, 2 = DAC registers, rate,
//                filter, gain, volume, unmute; 0 off; 100 re-init
//   0x00 volume  left << 8 | right, each an index 0..100 into the module's
//                own table (0 is mute, 100 no attenuation, 0.5 dB steps)
//   0x1F mute    1 mutes the output GPIO at once, 0 unmutes after 5 ms
//   0x19 filter  0..7
//   0x0D gain    0 low, 1 high
//   0x1C headset 0 single-ended (3.5 mm), 1 balanced (4.4 mm): only noted,
//                and read by the next power 2 or 100
//   0x06 digital output: 1 powers the DAC down and has the FPGA send the
//                sound out of the 3.5 mm socket as S/PDIF, 0 powers the DAC up
//                again; both sockets' own sound is off with it on
//   0x0A MQA flag, 0x1B DSD flag, 0x04 back to PCM
//
// Between power 1 and power 2 the FPGA wants its bitstream, the Gowin .fs
// text at /usr/data/shanlingmcu (a bitstream despite the name), written to
// /dev/shanling_fpga and programmed with ioctl 1. The FPGA is volatile and
// carries the I2S clock: without it the DAC never answers and the card's
// writes fail with EIO. That is the stock app's mclSetDacPwr, and it is
// what es9069q_power_up() does, once, before the first use.
//
// The sample rate is the codec driver's own business (its hw_params). The
// jack-status ioctl (0x40044D0A) cannot work on this unit: the I2C
// controller refuses the repeated-start read the DAC needs, so every
// register read fails; the output is chosen, not detected, for now.

// Whether this is the board (the model row's es9069q flag).
bool es9069q_applies(void);

// The stock bring-up: power 1, bitstream, power 2. Idempotent; the first
// caller pays for it (about two seconds, most of it the FPGA). Returns false
// when the device nodes are not there.
bool es9069q_power_up(void);

// The board off (power 0), for a sleep: the next setter powers it up again
// with the values asked for before. Nothing if it is not up.
void es9069q_power_down(void);

// Whether the ES9069Q and the FPGA both acknowledge their addresses on the board's bus: 1 yes, 0 no, -1 cannot
// tell (no bus found, no /dev/i2c-N). A bare one-byte read of each; nothing is written. The FPGA alone while the
// digital output is on, the ES9069Q having no supply then.
int es9069q_board_answers(void);

// Oasis Core's D361: the board up as far as this file knows, yet silent on its bus (as after some sleeps kept
// powered, D350), is powered down and brought up again with what was asked for before. Nothing when it is not up,
// answers, or cannot be asked. Returns true when it was powered up again. About two seconds when it acts.
bool es9069q_revive_if_silent(void);

// Both channels at the same index, 0..100.
void es9069q_set_volume(int index);

void es9069q_set_mute(bool muted);
void es9069q_set_filter(int filter); // 0..7
void es9069q_set_gain(bool high);
void es9069q_set_balanced(bool balanced);

// The digital output, as the stock player's "Digital Output" switch (its mclSetLineOut): the sound out of the 3.5 mm
// socket as coaxial S/PDIF, at full level whatever the volume, with no sound of either socket's own. The socket, the
// volume, the filter, the gain and the mute may change while it is on and are there when it goes off. Said before the
// board is powered it is only noted, as the stock player says it at its start, and the board comes up with it; on a
// powered board the call takes about half a second. Oasis Core's D494.
#define ES9069Q_HAS_DIGITAL_OUT 1
void es9069q_set_digital(bool on);

#endif /* ES9069Q_H */
