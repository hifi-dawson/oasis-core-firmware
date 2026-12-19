#include "wifi_rest.h"
#include <string.h>

int wifi_rest_step(WifiRest *r, const WifiRestNow *now) {
    if (!now->receiving) {
        bool back = r->resting;
        memset(r, 0, sizeof(*r));
        return back ? WIFI_REST_UP : WIFI_REST_LEAVE;
    }
    if (r->resting || r->kept || !now->active || !now->on || now->busy || now->held)
        return WIFI_REST_LEAVE;
    r->resting = true;
    return WIFI_REST_DOWN;
}
void wifi_rest_chosen(WifiRest *r, bool receiving) {
    r->resting = false;
    r->kept = receiving;
}
static bool phone_plays(const WifiRestNow *now) { return now->receiving && now->active; }
bool wifi_rest_may_park(const WifiRestNow *now) { return !phone_plays(now); }
bool wifi_rest_unpark(WifiRest *r, const WifiRestNow *now) {
    if (!phone_plays(now) || r->kept)
        return true;
    r->resting = true;
    return false;
}
