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
//   0x06 output  0 single-ended (3.5 mm), 1 balanced (4.4 mm); re-powers
//   0x0A digital output on/off, 0x1B DSD flag, 0x1C MQA, 0x04 back to PCM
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

// Both channels at the same index, 0..100.
void es9069q_set_volume(int index);

void es9069q_set_mute(bool muted);
void es9069q_set_filter(int filter); // 0..7
void es9069q_set_gain(bool high);
void es9069q_set_balanced(bool balanced);

#endif /* ES9069Q_H */
