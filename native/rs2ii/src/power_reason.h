/* Why the player last went off and what last started it, from the power chip itself, for the log (D386): the AXP2101
 * keeps both through a power-off, when every log of the player's own has stopped. Seen on December 14, 2026 on an
 * M1 Plus slow to turn on: switched off from the menu, it said its key had been held since, and a cable had started it. */
#ifndef OASIS_POWER_REASON_H
#define OASIS_POWER_REASON_H
#include <stddef.h>

#define POWER_REASON_ON_REG 0x20  /* the AXP2101's power-on source */
#define POWER_REASON_OFF_REG 0x21 /* its power-off source */

/* The register's value and what it says, in words, into `out`; `reg` below 0 when the chip did not answer. They are
 * of the last time the power was cut, which a restart does not do. Returns `out`. */
const char *power_reason_on(char *out, size_t size, int reg);
const char *power_reason_off(char *out, size_t size, int reg);

#endif
