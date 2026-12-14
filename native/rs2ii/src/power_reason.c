/* The power chip's word for the last power-off and power-on (power_reason.h, D386). */
#include "power_reason.h"
#include <stdio.h>

/* The AXP2101's bits, the lowest first. */
static const char *const ON[8] = {
    "the power key",       "its interrupt line", "a cable", "the battery charged enough", "a battery put in",
    "the chip's enable line", NULL,              NULL,
};
static const char *const OFF[8] = {
    "the power key held",     "switched off by software", "the chip's enable line", "the battery too low",
    "a cable's voltage too high", "a supply rail too low", "a supply rail too high", "the chip too hot",
};

static const char *said(char *out, size_t size, int reg, const char *const bits[8]) {
    if (reg < 0) {
        snprintf(out, size, "not read");
        return out;
    }
    size_t at = (size_t)snprintf(out, size, "0x%02x%s", reg, reg ? "" : " no reason kept");
    for (int i = 0, n = 0; i < 8 && at < size; i++)
        if (reg & 1 << i)
            at += (size_t)snprintf(out + at, size - at, "%s%s", n++ ? ", " : " ", bits[i] ? bits[i] : "unknown");
    return out;
}
const char *power_reason_on(char *out, size_t size, int reg) { return said(out, size, reg, ON); }
const char *power_reason_off(char *out, size_t size, int reg) { return said(out, size, reg, OFF); }
