/* clock_ask.c on its own (D393): when the network is asked for the time again. */
#include "clock_ask.h"
#include <assert.h>
#include <stdio.h>
static int asked(ClockAsk *a, ClockAskNow now, long long from, long long to, long long *at, int most) {
    int n = 0;
    for (long long t = from; t <= to; t += 5)
        if (clock_ask_due(a, &now, t)) {
            if (n < most)
                at[n] = t;
            n++;
        }
    return n;
}
int main(void) {
    long long at[64];
    ClockAskNow failed = {.automatic = true, .online = true};
    { /* no answer: a minute after the join, then twice as long each time, to half an hour */
        ClockAsk a = {0};
        int n = asked(&a, failed, 100, 100 + 3 * 3600, at, 64);
        assert(n >= 8 && at[0] == 160 && at[1] == 280 && at[2] == 520 && at[3] == 1000 && at[4] == 1960);
        for (int i = 6; i < n; i++)
            assert(at[i] - at[i - 1] == CLOCK_ASK_MOST);
    }
    { /* the time and the zone known: never */
        ClockAsk a = {0};
        ClockAskNow good = failed;
        good.time_known = good.zone_known = true;
        assert(!asked(&a, good, 0, 86400, at, 64));
    }
    { /* set by hand, or on no network: never */
        ClockAsk a = {0};
        ClockAskNow off = failed, away = failed;
        off.automatic = false;
        away.online = false;
        assert(!asked(&a, off, 0, 86400, at, 64) && !asked(&a, away, 0, 86400, at, 64));
    }
    { /* the time without its zone: a few times, then left */
        ClockAsk a = {0};
        ClockAskNow zoneless = failed;
        zoneless.time_known = true;
        assert(asked(&a, zoneless, 0, 86400, at, 64) == CLOCK_ASK_ZONE_TRIES);
    }
    { /* not while one is under way, and as soon as it has ended without an answer */
        ClockAsk a = {0};
        ClockAskNow busy = failed;
        busy.running = true;
        assert(!asked(&a, busy, 0, 600, at, 64));
        assert(clock_ask_due(&a, &failed, 605) && !clock_ask_due(&a, &failed, 610));
    }
    { /* off the network and on again: from the beginning */
        ClockAsk a = {0};
        ClockAskNow away = failed;
        away.online = false;
        asked(&a, failed, 0, 2000, at, 64);
        assert(!clock_ask_due(&a, &away, 2005));
        assert(asked(&a, failed, 2010, 2075, at, 64) == 1 && at[0] == 2070);
    }
    puts("OASIS_CLOCK_ASK_TEST_OK");
    return 0;
}
