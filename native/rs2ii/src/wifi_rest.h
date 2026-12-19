/* Wi-Fi resting while a phone plays here (D420). On the AP80 Pro Max Wi-Fi and Bluetooth are one 2.4 GHz chip with one
 * aerial: a phone's stream ran dry 2 or 3 times a minute with Wi-Fi only joined, 28 times a minute while it scanned,
 * and once in 6 minutes with it off. Nothing here touches a radio: wifi_rest_step() only says. */
#ifndef OASIS_WIFI_REST_H
#define OASIS_WIFI_REST_H
#include <stdbool.h>

typedef struct {
    bool resting; /* Wi-Fi was taken down here, and is to come back */
    bool kept;    /* its switch was used since the receiver opened: left as the user has it */
} WifiRest;
typedef struct {
    bool receiving; /* the receiver's page is open */
    bool active;    /* and a phone or computer sends its sound here */
    bool on, busy;  /* Wi-Fi's switch, and the radio coming up or going down */
    bool held;      /* something over Wi-Fi that must not be cut off: a computer syncing the card */
} WifiRestNow;
enum { WIFI_REST_LEAVE, WIFI_REST_DOWN, WIFI_REST_UP };

/* What to do with Wi-Fi now: down once a phone plays, up again once, as the receiver closes. Between the two it stays
 * down through pauses and a phone that goes and comes back, as joining again is what breaks the sound up most. */
int wifi_rest_step(WifiRest *r, const WifiRestNow *now);
/* The user used Wi-Fi's own switch: theirs from here on, until the receiver is opened again. */
void wifi_rest_chosen(WifiRest *r, bool receiving);
/* Standby's own saving, which takes Wi-Fi down a while after the screen goes dark and brings it back as it lights: each
 * time Wi-Fi joins again under a phone's sound, that breaks up. May it take Wi-Fi down now? Not while a phone plays here:
 * it is on then by the user's choice. */
bool wifi_rest_may_park(const WifiRestNow *now);
/* And is Wi-Fi it took down to come back now? Not under a phone that began meanwhile: it rests instead, and is back as
 * the receiver closes. */
bool wifi_rest_unpark(WifiRest *r, const WifiRestNow *now);

#endif
