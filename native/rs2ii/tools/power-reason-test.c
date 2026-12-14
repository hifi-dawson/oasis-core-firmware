/* What the power chip says of the last power-off and power-on, in words (power_reason.c, D386). Built and run by
 * tools/asan-check.sh:
 *
 *   gcc -Wall -Wextra -fsanitize=address,undefined -I src tools/power-reason-test.c src/power_reason.c -o power-reason-test
 *   ./power-reason-test
 */
#include "power_reason.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *off(int reg) {
    static char text[160];
    return power_reason_off(text, sizeof(text), reg);
}
static const char *on(int reg) {
    static char text[160];
    return power_reason_on(text, sizeof(text), reg);
}

int main(void) {
    /* Seen on the players: a menu's Power off, the key held, the R1 cut off as its cable came out. */
    assert(!strcmp(off(0x02), "0x02 switched off by software"));
    assert(!strcmp(off(0x01), "0x01 the power key held"));
    assert(!strcmp(off(0x20), "0x20 a supply rail too low"));
    /* Started by the key, and by a cable. */
    assert(!strcmp(on(0x01), "0x01 the power key"));
    assert(!strcmp(on(0x04), "0x04 a cable"));

    /* The rest of the two registers' bits, each with words of its own. */
    for (int bit = 0; bit < 8; bit++) {
        assert(strlen(off(1 << bit)) > 5 && !strstr(off(1 << bit), "unknown"));
        assert((strstr(on(1 << bit), "unknown") != NULL) == (bit > 5)); /* bits 6 and 7 are reserved */
    }
    /* Two at once, both said. */
    assert(!strcmp(on(0x05), "0x05 the power key, a cable"));
    /* No reason held, and a chip that did not answer: not taken for a reason. */
    assert(!strcmp(off(0x00), "0x00 no reason kept"));
    assert(!strcmp(off(-1), "not read") && !strcmp(on(-1), "not read"));

    /* Too small a buffer is cut short, never run over. */
    char small[12];
    memset(small, 'x', sizeof(small));
    power_reason_off(small, 8, 0xff);
    assert(strlen(small) == 7 && small[8] == 'x');

    puts("OASIS_POWER_REASON_OK");
    return 0;
}
