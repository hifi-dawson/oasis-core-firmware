/* A computer that resets the USB-C port by PD (D272). A Mac asks the RS2 II's kernel for its extended source
 * capabilities (Get_Source_Cap_Extended), the kernel's answer never goes, and the Mac sends a hard reset: its power
 * off for 0.8 s and the player off the bus, every 1.2 to 1.9 s, as ADB or with the card lent alike. Seen as the
 * cable's power lost again and again with a computer there, the port is set to sink and, once it has stayed there, the
 * Type-C controller's driver (the row's pd_driver) comes off: taken off from dual role by hand it restarted the player
 * once, from sink it was clean each time. With nothing to answer PD the computer tries three times more, 5 s apart,
 * then keeps its 5 V, and ADB, charging and a share hold. The driver goes back once the cable has been out a while, for
 * the charger or DAC that comes next. Nothing on a player whose row names no driver. */
#ifndef OASIS_PD_WATCH_H
#define OASIS_PD_WATCH_H
#include <stdbool.h>
#include <stdint.h>

#define PD_DROPS 3         /* losses of the cable's power ... */
#define PD_DROPS_MS 10000  /* ... within this, with a computer there */
#define PD_SINK_HOLD_MS 20000 /* the port a sink this long, looked at each time, before the driver comes off */
#define PD_SETTLE_MS 20000 /* after the driver comes off: the computer's last tries */
#define PD_OFF_ENV "OASIS_PD_DRIVER_OFF" /* when it came off (now, in ms), across a start again */

/* Once a look: the cable's power and whether a computer has the controller. At the PD_DROPS-th loss of power in
 * PD_DROPS_MS, with the computer back between each two of them, the port is set to sink. The driver comes off once it
 * has stayed there for PD_SINK_HOLD_MS. If it leaves sink, or sink is refused, the driver stays for this start. The
 * cable out for gone_ms ends the wait; with the driver off, it puts the driver back. */
void pd_watch(uint32_t now, bool power, bool computer, uint32_t gone_ms);
/* What is left of the computer's last tries since the driver came off, 0 when none: while there is, no share is
 * offered, and a share asked for waits before the reader goes on the controller. */
uint32_t pd_settle_left(uint32_t now);

#endif
