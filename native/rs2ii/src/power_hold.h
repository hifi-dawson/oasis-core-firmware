/* The power menu and the key that brings it up (D76): when a hold opens it, and when it closes by itself. On its own for
 * tools/power-hold-test.c; session.c asks it at each pass. */
#ifndef OASIS_POWER_HOLD_H
#define OASIS_POWER_HOLD_H
#include <stdbool.h>
#include <stdint.h>

#define POWER_TAP_MS 1000          /* let go sooner, a tap: the screen off or on */
#define POWER_MENU_CLOSES_MS 15000 /* a pocket can hold a key */

typedef struct {
    uint32_t menu_at; /* it came up, or was last asked for while it is up: 0 when it is not up */
    uint32_t done;    /* the press it last came up for: one hold opens it once */
    bool any;         /* it has come up at all, so `done` is a press */
} PowerHold;
typedef enum { POWER_HOLD_NOTHING, POWER_HOLD_OPEN, POWER_HOLD_CLOSE } PowerHoldStep;

/* What to do now: the key down since `pressed`, and whether the menu is up. A menu closed by hand is closed here too: its
 * time, kept, had every hold do nothing for the rest of its 15 s (D385). */
static inline PowerHoldStep power_hold_step(PowerHold *h, uint32_t now, bool down, uint32_t pressed, bool up) {
    if (!up)
        h->menu_at = 0;
    if (h->menu_at && now - h->menu_at >= POWER_MENU_CLOSES_MS) {
        h->menu_at = 0;
        return POWER_HOLD_CLOSE;
    }
    return down && !(h->any && h->done == pressed) && now - pressed >= POWER_TAP_MS ? POWER_HOLD_OPEN : POWER_HOLD_NOTHING;
}
/* It came up for that hold. Not told, as when the page was still sliding, the next look asks for it again. */
static inline void power_hold_opened(PowerHold *h, uint32_t now, uint32_t pressed) {
    h->menu_at = now ? now : 1;
    h->done = pressed;
    h->any = true;
}
#endif
