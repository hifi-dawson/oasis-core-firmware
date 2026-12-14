#include "clock_ask.h"
#include <string.h>

bool clock_ask_due(ClockAsk *a, const ClockAskNow *now, long long uptime) {
    if (!now->automatic || !now->online || (now->time_known && now->zone_known)) {
        memset(a, 0, sizeof(*a));
        return false;
    }
    if (!a->waiting) { /* joined just now: Sonix has asked by itself, so its answer is waited for first */
        a->waiting = true;
        a->next = uptime + CLOCK_ASK_FIRST;
    }
    if (now->running || uptime < a->next || (now->time_known && a->tries >= CLOCK_ASK_ZONE_TRIES))
        return false;
    long long wait = CLOCK_ASK_MOST;
    if (++a->tries < 5)
        wait = (long long)CLOCK_ASK_FIRST << a->tries;
    a->next = uptime + (wait < CLOCK_ASK_MOST ? wait : CLOCK_ASK_MOST);
    return true;
}
