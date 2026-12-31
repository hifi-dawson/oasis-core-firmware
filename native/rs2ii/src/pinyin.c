/* Chinese names in pinyin order (D498). */
#include "pinyin.h"

#include <stddef.h>
#include <string.h>

#include "name_order.h"
#include "pinyin_table.inc"

int pinyin_reading(uint32_t code, char *out) {
    for (size_t i = 0; i < sizeof(PINYIN_RANGES) / sizeof(PINYIN_RANGES[0]); i++) {
        if (code < PINYIN_RANGES[i].from || code > PINYIN_RANGES[i].to)
            continue;
        unsigned v = PINYIN_RANGES[i].at[code - PINYIN_RANGES[i].from];
        if (!v)
            return 0;
        const char *syllable = PINYIN_SYLLABLES[v / 16];
        int n = (int)strnlen(syllable, sizeof(PINYIN_SYLLABLES[0]));
        memcpy(out, syllable, (size_t)n);
        out[n] = (char)('A' + v % 16 - 1);
        return n + 1;
    }
    return 0;
}
void pinyin_names(bool on) { name_order_reading = on ? pinyin_reading : NULL; }
