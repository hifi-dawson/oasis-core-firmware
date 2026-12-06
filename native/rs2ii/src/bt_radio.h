/* The Bluetooth radio's own power (D296). The kernel's rfkill switch for Bluetooth powers the chip as its
 * driver loads (bcm_wlbt_power on the R1 and the R3 Pro II), whatever Bluetooth's switch says. With nothing
 * started on it the chip has no firmware, so no low-power mode either: it stays powered and awake. This puts
 * it down when nothing could be using it. Whether Bluetooth is switched on is the caller's to know.
 *
 * On these two players that one switch is the whole chip's: Wi-Fi rides the same rail, so putting it down for
 * Bluetooth takes Wi-Fi with it, and bt_radio_wake() puts it back before Wi-Fi's bring-up (D332). */
#ifndef OASIS_BT_RADIO_H
#define OASIS_BT_RADIO_H

/* Where to look: the kernel's on the player, a made-up tree in the test. */
typedef struct {
    const char *rfkill; /* the switch's folder, with type and state in it */
    const char *proc;   /* the processes, by number, each with its comm */
} BtRadioPlaces;
extern const BtRadioPlaces bt_radio_places; /* /sys/class/rfkill/rfkill0 and /proc */

enum { BT_RADIO_LEFT, BT_RADIO_OFF, BT_RADIO_FAILED, BT_RADIO_ON };

/* Powers the radio down when the switch is Bluetooth's, is on, and none of the programs that drive the chip
 * is running (its transport, bluetoothd, bluealsa, bt-agent, the stock bring-up scripts). BT_RADIO_OFF when
 * it switched it off; BT_RADIO_LEFT when there was nothing to do or it must not, with why saying which;
 * BT_RADIO_FAILED when the write did not take. */
int bt_radio_rest(const BtRadioPlaces *p, const char **why);

/* Powers the radio again where it was put down, so the chip can be used. On the R1 and the R3 Pro II one switch
 * powers a combined Wi-Fi and Bluetooth chip, the AP6212A on bcm_wlbt_power, whose wifi_power sits beside the
 * switch on the same device: while it is blocked the driver refuses to power Wi-Fi at all (-EPERM), so every
 * Wi-Fi bring-up comes through here first (D332). A hard block is the user's own switch and is left alone.
 * BT_RADIO_ON when it switched it on; BT_RADIO_LEFT when there was nothing to do, with why saying which;
 * BT_RADIO_FAILED when the write did not take. */
int bt_radio_wake(const BtRadioPlaces *p, const char **why);

#endif
