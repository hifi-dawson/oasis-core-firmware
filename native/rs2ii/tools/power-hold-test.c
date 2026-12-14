/* The power menu's hold (src/power_hold.h, D76, D385), a pass every 10 ms as the session makes them.
 *   cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -I src tools/power-hold-test.c -o power-hold-test && ./power-hold-test */
#undef NDEBUG
#include "power_hold.h"
#include <assert.h>
#include <stdio.h>

static PowerHold hold;
static uint32_t now, pressed;
static bool down, up, sliding;
static int opened, closed;
static void run(uint32_t ms) {
    for (uint32_t end = now + ms; now != end; now += 10)
        switch (power_hold_step(&hold, now, down, pressed, up)) {
        case POWER_HOLD_OPEN:
            if (sliding)
                break;
            up = true;
            opened++;
            power_hold_opened(&hold, now, pressed);
            break;
        case POWER_HOLD_CLOSE:
            closed += up;
            up = false;
            break;
        case POWER_HOLD_NOTHING:
            break;
        }
}
static void press(uint32_t ms) {
    down = true;
    pressed = now;
    run(ms);
    down = false;
    run(100);
}
static void from(uint32_t start) {
    hold = (PowerHold){0};
    now = start;
    down = up = sliding = false;
    opened = closed = 0;
}

int main(void) {
    /* From a start, and with the clock about to come round to 0. */
    static const uint32_t STARTS[] = {10000, UINT32_MAX - UINT32_MAX % 10 - 3000};
    for (int i = 0; i < 2; i++) {
        from(STARTS[i]);
        press(300); /* taps open nothing */
        press(980);
        assert(!opened);
        press(1200);
        assert(opened == 1 && up);
        /* Closed by hand, then a few taps and a hold at once: it comes up again. It did not for 15 s after the last time,
         * four holds of a second and more in the AP80 Pro Max's log. */
        up = false;
        press(100);
        press(100);
        press(100);
        press(1200);
        assert(opened == 2 && up);
        up = false;
        press(1200);
        assert(opened == 3 && up);
        /* Left up, it closes by itself, 15 s after it came up or was last asked for. */
        run(10000);
        press(1200);
        assert(up && !closed);
        run(10000);
        assert(up && !closed);
        run(5000);
        assert(!up && closed == 1);
        /* Closed while the key is still held, it stays closed, and so it does after it closed by itself. */
        from(STARTS[i]);
        down = true;
        pressed = now;
        run(1200);
        assert(opened == 1 && up);
        up = false;
        run(40000);
        assert(opened == 1 && !up);
        from(STARTS[i]);
        press(60000);
        assert(opened == 1 && closed == 1 && !up);
        press(1200);
        assert(opened == 2 && up);
        /* Opened another way after it was closed by hand, the old time does not close it. */
        from(STARTS[i]);
        press(1200);
        up = false;
        run(5000);
        up = true;
        run(20000);
        assert(up && !closed);
        /* The page sliding as it is asked for: asked again until it can come up. */
        from(STARTS[i]);
        sliding = true;
        down = true;
        pressed = now;
        run(1500);
        assert(!opened);
        sliding = false;
        run(100);
        assert(opened == 1 && up);
    }
    puts("OASIS_POWER_HOLD_TEST_OK");
    return 0;
}
