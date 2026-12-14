/* When to ask the network for the time again (D393). Sonix asks once, as Wi-Fi joins, often before the network's
 * names can be looked up, and then not until it joins anew. This says when an answer that did not come, or a time
 * that came without its zone, is asked for once more. Nothing here asks: clock_ask_due() only says. */
#ifndef OASIS_CLOCK_ASK_H
#define OASIS_CLOCK_ASK_H
#include <stdbool.h>
#define CLOCK_ASK_FIRST 60        /* seconds after the join, doubled after each */
#define CLOCK_ASK_MOST 1800       /* and at most this */
#define CLOCK_ASK_ZONE_TRIES 5    /* for the zone alone, once the time is known: its name may be one nobody knows */
typedef struct {
    bool waiting; /* on a network, an answer owed */
    int tries;
    long long next;
} ClockAsk;
typedef struct {
    bool automatic, online; /* set automatically; on a network with an address */
    bool running;           /* an attempt is under way */
    bool time_known;        /* the last attempt had the time */
    bool zone_known;
} ClockAskNow;
bool clock_ask_due(ClockAsk *a, const ClockAskNow *now, long long uptime);
#endif
