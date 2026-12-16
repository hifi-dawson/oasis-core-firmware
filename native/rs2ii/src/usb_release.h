/* USB audio out on a controller that stays a device while a gadget is bound to it (D317).
 *
 * The AP80 Pro Max's USB controller (dwc2 "13500000.otg_new") becomes the host end of the cable only while no USB
 * gadget is bound to it. Under Oasis, ADB's gadget is bound from the start, so a USB DAC or USB-C headphones on the
 * port were never seen: nothing reached the kernel's log at all. Tried on the user's unit, November 27, 2026: with
 * ADB's gadget unbound the controller turned host within a second and the Kiwi Ears came up as a sound card.
 *
 * So while nothing is on the cable, ADB's gadget is taken off the controller, and put back as soon as the cable
 * brings power (a computer or a charger), before DAC mode or sharing the card read its binding, and when the port has
 * made this player the host end of something that shows nothing on the bus (a dual-role computer or phone, which then
 * gets the host role). Only ADB's own gadget is ever taken off; DAC mode's and the card reader's are left alone. */
#ifndef USB_RELEASE_H
#define USB_RELEASE_H

#include <stdbool.h>
#include <time.h>

/* How long the port must be quiet (no power, nothing on the bus, no computer) before ADB's gadget comes off. */
#define USB_RELEASE_QUIET_SECS 3
/* How long the controller may read host with nothing enumerated before the other end is given the host role. */
#define USB_RELEASE_HOST_EMPTY_SECS 4

/* Turns the release on: "" for the player's own /sys, a test's folder in a test. `restore` queues a value for the
 * guardian to write back however Oasis ends (rs2ii_lease_restore_file), so ADB is never left off; NULL for none. */
void usb_release_setup(const char *root, bool (*restore)(const char *path, const char *value));

/* Once a second, after Sonix's USB audio poll has looked at the port. `vbus` is power on the cable from the other end;
 * `host_device` anything enumerated on the host side. True when the other end should be given the host role (the
 * caller writes Sink): this player has been the host end of the cable for a while with nothing on its bus. */
bool usb_release_poll(bool vbus, bool host_device, time_t now);

/* ADB's gadget bound again now, if this module took it off: before DAC mode or sharing the card read its binding. */
void usb_release_take_back(const char *why);

/* Whether a USB controller's state and speed (/sys/class/udc/<name>/state and current_speed) or android_usb's state
 * (its "state", speed NULL) say a computer is on the cable: a host has reset the bus, whether or not it went on to
 * configure the gadget (D401). Windows with no driver for ADB's gadget addresses it and, about 10 s later, suspends it
 * (issue 15; read on the R1). Suspended counts only with a known speed, which only a host's reset gives: a charger
 * reads "powered" and "UNKNOWN". */
bool usb_state_is_computer(const char *state, const char *speed);

/* Whether ADB's gadget is off the controller by this module's doing. */
bool usb_release_released(void);

/* Whether something on the host side has a USB Audio interface (class 01), sound card or not yet: Sonix's poll counts
 * it as a DAC, so the port is not handed to the other end while its card comes up. The Kiwi Ears took over 3 s the
 * first time on the user's AP80 (November 27, 2026), and Sonix's three seconds of grace then cut its power before its
 * card was there. False on a player that does not ask for the release. */
bool usb_release_audio_on_bus(void);

#endif
