/* wifi_rest.c on its own (D420): when Wi-Fi goes down for a phone's sound, and when it comes back. */
#include "wifi_rest.h"
#include <stdio.h>
static int failed;
#define CHECK(x) ((x) ? (void)0 : (void)(failed++, printf("line %d: %s\n", __LINE__, #x)))
int main(void) {
    const WifiRestNow waiting = {.receiving = true, .on = true}, plays = {.receiving = true, .active = true, .on = true},
                      rests = {.receiving = true, .active = true}, closed = {.on = false};
    { /* not for the page alone; once for the phone; back once as the page closes */
        WifiRest r = {0};
        CHECK(wifi_rest_step(&r, &waiting) == WIFI_REST_LEAVE && !r.resting);
        CHECK(wifi_rest_step(&r, &plays) == WIFI_REST_DOWN && r.resting);
        CHECK(wifi_rest_step(&r, &rests) == WIFI_REST_LEAVE && r.resting);
        CHECK(wifi_rest_step(&r, &closed) == WIFI_REST_UP && !r.resting);
        CHECK(wifi_rest_step(&r, &closed) == WIFI_REST_LEAVE);
        CHECK(wifi_rest_step(&r, &plays) == WIFI_REST_DOWN); /* and again at the next visit */
    }
    { /* the phone gone and back with the page open: down all along */
        WifiRest r = {0};
        WifiRestNow gone = rests;
        gone.active = false;
        wifi_rest_step(&r, &plays);
        CHECK(wifi_rest_step(&r, &gone) == WIFI_REST_LEAVE && r.resting);
        CHECK(wifi_rest_step(&r, &rests) == WIFI_REST_LEAVE && r.resting);
    }
    { /* off already: nothing to take down, and not switched on at the end */
        WifiRest r = {0};
        CHECK(wifi_rest_step(&r, &rests) == WIFI_REST_LEAVE && !r.resting);
        CHECK(wifi_rest_step(&r, &closed) == WIFI_REST_LEAVE);
    }
    { /* coming up, or a computer syncing: waited for, then down */
        WifiRest r = {0};
        WifiRestNow busy = plays, held = plays;
        busy.busy = held.held = true;
        CHECK(wifi_rest_step(&r, &busy) == WIFI_REST_LEAVE && !r.resting);
        CHECK(wifi_rest_step(&r, &held) == WIFI_REST_LEAVE && !r.resting);
        CHECK(wifi_rest_step(&r, &plays) == WIFI_REST_DOWN);
    }
    { /* switched on by hand meanwhile: it stays on, and the close leaves it alone; the next visit rests it again */
        WifiRest r = {0};
        wifi_rest_step(&r, &plays);
        wifi_rest_chosen(&r, true);
        CHECK(!r.resting && wifi_rest_step(&r, &plays) == WIFI_REST_LEAVE);
        CHECK(wifi_rest_step(&r, &closed) == WIFI_REST_LEAVE && !r.kept);
        CHECK(wifi_rest_step(&r, &plays) == WIFI_REST_DOWN);
    }
    { /* on and off again by hand: off is what was chosen, so it is not switched on at the close */
        WifiRest r = {0};
        wifi_rest_step(&r, &plays);
        wifi_rest_chosen(&r, true);
        wifi_rest_chosen(&r, true);
        CHECK(wifi_rest_step(&r, &closed) == WIFI_REST_LEAVE);
    }
    { /* the switch used with the receiver closed means nothing to the next visit */
        WifiRest r = {0};
        wifi_rest_chosen(&r, false);
        CHECK(wifi_rest_step(&r, &plays) == WIFI_REST_DOWN);
    }
    { /* standby: Wi-Fi left as it is while a phone plays here, and free to go otherwise */
        WifiRestNow quiet = {.on = true};
        CHECK(!wifi_rest_may_park(&plays) && wifi_rest_may_park(&waiting) && wifi_rest_may_park(&quiet));
    }
    { /* parked before the phone began: not brought back under its sound, but as the receiver closes */
        WifiRest r = {0};
        CHECK(!wifi_rest_unpark(&r, &rests) && r.resting);
        CHECK(wifi_rest_step(&r, &rests) == WIFI_REST_LEAVE);
        CHECK(wifi_rest_step(&r, &closed) == WIFI_REST_UP);
    }
    { /* back at once with no phone, with the receiver closed, and where the user switched it on */
        WifiRest r = {0}, theirs = {.kept = true};
        WifiRestNow open = waiting;
        open.on = false;
        CHECK(wifi_rest_unpark(&r, &closed) && wifi_rest_unpark(&r, &open) && !r.resting);
        CHECK(wifi_rest_unpark(&theirs, &rests) && !theirs.resting);
    }
    if (!failed)
        puts("OASIS_WIFI_REST_TEST_OK");
    return failed != 0;
}
