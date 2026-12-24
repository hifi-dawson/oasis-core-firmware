/* What a press of one of the player's own buttons does (D117): its own action, or what a second press soon after does.
 * On its own for the offscreen test; session.c asks it at each press and at each pass. */
#ifndef OASIS_BUTTON_PRESS_H
#define OASIS_BUTTON_PRESS_H
#include "model.h"
#include <stdbool.h>
#include <stdint.h>

#define DOUBLE_CLICK_MS 350 /* as SonixOS */

typedef struct {
    bool first, down; /* a first press of the double-click button, waiting; still down */
    uint32_t at;
} DoubleClick;

/* With Key lock on, Key lock alone: the button that has it unlocks them again (D474). */
static inline int button_does(int what, bool locked) { return locked && what != FN_LOCK_KEYS ? FN_NONE : what; }
static inline bool button_doubles(const Model *m, int button) { return button == m->double_button && m->double_action != FN_NONE; }
/* A press: what to do now, FN_NONE for nothing or not yet. `twice`, when wanted, says it was the second. */
static inline int button_pressed(DoubleClick *d, const Model *m, int button, uint32_t now, bool locked, bool *twice) {
    bool second = button_doubles(m, button) && d->first && now - d->at < DOUBLE_CLICK_MS;
    if (twice)
        *twice = second;
    if (second) {
        d->first = d->down = false;
        return button_does(m->double_action, locked);
    }
    if (button_doubles(m, button)) { /* its own action waits to see if a second comes */
        d->first = d->down = true;
        d->at = now;
        return FN_NONE;
    }
    return button_does(m->button_action[button], locked);
}
static inline void button_released(DoubleClick *d, const Model *m, int button) {
    if (button_doubles(m, button))
        d->down = false;
}
/* No second press came: true once, with the button and its own action, late. */
static inline bool button_waited(DoubleClick *d, const Model *m, uint32_t now, bool locked, int *button, int *what) {
    if (!d->first || now - d->at < DOUBLE_CLICK_MS)
        return false;
    d->first = false;
    *button = m->double_button < BTN_COUNT && m->double_button != BTN_NONE ? m->double_button : BTN_PLAY;
    *what = button_does(m->button_action[*button], locked);
    return true;
}
#endif
