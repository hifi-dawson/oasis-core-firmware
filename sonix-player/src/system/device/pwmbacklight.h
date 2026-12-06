#ifndef PWMBACKLIGHT_H
#define PWMBACKLIGHT_H

#include <stdbool.h>

// The backlight of a player whose kernel has no backlight class: a PWM
// channel driven through Ingenic's /dev/jz_pwm misc device (soc_pwm.ko), the
// way the stock M1 Plus app does with libhardware2's pwm_request(),
// pwm_config() and pwm_set_level(). Read from the stock app and the module
// (M1PLUS.md, "Backlight"): initToolsModule requests the pin named in the
// model row ("PC00" on the M1 Plus), configures it at 10 kHz with 101 levels,
// and toolSetBackLight writes a level 0..100.
//
// The ioctls (type 'P'): request 0x8001500B with the pin name in a 12-byte
// buffer, returning the channel id; config 0x80185021 with a 24-byte struct
// {shutdown_mode, idle_level, accuracy_priority, freq, levels, id}; set level
// 0xC004502C with {id, level}; release 0x80045016 with the id.

// Whether this is such a player (the model row names a pin).
bool pwmbacklight_applies(void);

// The number of levels minus one, the brightest: 100.
long pwmbacklight_max(void);

// Level 0..max. Opens and configures the channel on first use; a failure is
// logged once and later calls are no-ops.
void pwmbacklight_set(long level);

#endif /* PWMBACKLIGHT_H */
