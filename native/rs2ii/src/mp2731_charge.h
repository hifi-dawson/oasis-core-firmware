/* What the R3 Pro II takes from the cable, as HiBy's 1.6 sets it (D467).
 *
 * Its charger is an MP2731, whose driver takes 2 A from any cable and leaves the rest to HiBy's player app. Oasis
 * stands in for that app, so it sets the same one figure, input_current_limited in microamps, by the same steps:
 *
 *   no cable         10,000 (the chip's least is 100 mA)
 *   a computer       500,000, and less where the steps below give less
 *   a wall charger   2,000,000, and while the battery charges, looked at every 3 s, 5 % over a current by its level:
 *                    1.65 A under 50 % (1.67 for the heat's and the cold's parts), 1.35 A to 79 %, 1.0 A from 80 %
 *                    until under 78 %
 *                      from 4.35 V until under 4.20 V: left as it is
 *                      under 10 degrees: less with each degree, down to 0.3 of it
 *                      from 44 degrees until under 42: 0.12 less with each degree over 43, down to 0.3 of it, and half
 *                      of that from 81 %
 *                      from 55 degrees: none
 *
 * All of it is HiBy's, with no margin of Oasis's own. Two things are Oasis's, by the user's choice (2026-12-23): never
 * over 500,000 on a computer, where 1.6's steps by level go to 1.4 A as the battery passes 50 %, and 500,000 until the
 * cable is known (D464). 1.6 also moves a USB-C charger's voltage where the charger offers it (PPS), which Sonix's
 * kernel can't.
 *
 * At every write the driver looks at the cable afresh, about 6 s at 100 mA, so nothing is written that is already so.
 * What goes into the battery ("Charge at 500 mA", D243) and the limit at 80 % (D238) are other settings of the driver's,
 * and are not touched here. */
#ifndef MP2731_CHARGE_H
#define MP2731_CHARGE_H
#include <stdbool.h>

typedef enum { CHARGE_NO_CABLE, CHARGE_CABLE_UNKNOWN, CHARGE_COMPUTER, CHARGE_WALL } ChargeCable;

/* Whether the driver's file is there to set. `restore` as in charger.h: with none, no cable is left at the driver's own
 * 2 A, as 10,000 left behind would have the next charge crawl. */
bool mp2731_charge_setup(const char *root, bool (*restore)(const char *path, const char *value));
/* Every second or so. `hold` is DAC mode's (charger.h, D513): on a cable that is not a wall charger's, HiBy's 10,000
 * for it, and the battery's steps left until it is over. */
void mp2731_charge_poll(ChargeCable cable, bool hold, long long now_ms);
/* Where the guardian puts the driver's 2 A back: 10,000 is never left behind without it. */
bool mp2731_charge_can_hold(void);
bool mp2731_charge_holding(void);
#endif
