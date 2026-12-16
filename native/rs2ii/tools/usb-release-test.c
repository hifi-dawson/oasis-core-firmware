/* ADB's gadget off the controller while the port is quiet, for USB audio out (usb_release.c, D317), against a
 * made-up configfs and /sys/class/udc in a folder of the test's. Built and run by tools/asan-check.sh:
 *
 *   gcc -Wall -Wextra -fsanitize=address,undefined -I src tools/usb-release-test.c src/usb_release.c -o usb-release-test
 *   ./usb-release-test /tmp/usb-release
 */
#include "usb_release.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define UDC "13500000.otg_new"
static char dir[200];
static char restored_path[600], restored_value[80];
static int restores;

static void path_of(char *out, size_t size, const char *name) { snprintf(out, size, "%s/%s", dir, name); }
static void put(const char *name, const char *text) {
    char path[700];
    path_of(path, sizeof(path), name);
    FILE *f = fopen(path, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}
static const char *got(const char *name) {
    static char text[200];
    char path[700];
    path_of(path, sizeof(path), name);
    FILE *f = fopen(path, "r");
    text[0] = '\0';
    if (f) {
        size_t n = fread(text, 1, sizeof(text) - 1, f);
        text[n] = '\0';
        fclose(f);
    }
    return text;
}
static void sh(const char *line) {
    char cmd[1200];
    snprintf(cmd, sizeof(cmd), "cd '%s' && %s", dir, line);
    assert(!system(cmd));
}
static bool restore(const char *path, const char *value) {
    snprintf(restored_path, sizeof(restored_path), "%s", path);
    snprintf(restored_value, sizeof(restored_value), "%s", value);
    restores++;
    return true;
}

#define ADB_UDC "sys/kernel/config/usb_gadget/adb_demo/UDC"
#define READER_UDC "sys/kernel/config/usb_gadget/android0/UDC"
#define STATE "sys/class/udc/" UDC "/state"
#define ID "sys/class/udc/" UDC "/device/id_status"
static bool adb_bound(void) { return !strcmp(got(ADB_UDC), UDC "\n"); }
static bool adb_off(void) { return !strcmp(got(ADB_UDC), "\n"); }

int main(int argc, char **argv) {
    snprintf(dir, sizeof(dir), "%s", argc > 1 ? argv[1] : "/tmp/usb-release");
    char cmd[600];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s' && mkdir -p '%s'", dir, dir);
    assert(!system(cmd));
    /* The AP80 Pro Max under Oasis, as read on the user's unit: adbd's gadget "adb_demo" with ffs.adb in c.1, bound to
     * the controller; HiBy's "android0" made by Oasis for sharing the card and DAC mode, unbound. */
    sh("mkdir -p sys/kernel/config/usb_gadget/adb_demo/configs/c.1/strings sys/kernel/config/usb_gadget/adb_demo/functions/ffs.adb");
    sh("ln -s ../../functions/ffs.adb sys/kernel/config/usb_gadget/adb_demo/configs/c.1/ffs.adb && touch sys/kernel/config/usb_gadget/adb_demo/configs/c.1/MaxPower sys/kernel/config/usb_gadget/adb_demo/configs/c.1/bmAttributes");
    sh("mkdir -p sys/kernel/config/usb_gadget/android0/configs/c.1 sys/kernel/config/usb_gadget/android0/functions/mass_storage.0 sys/class/udc/" UDC "/device");
    /* The host side's root hub, there from boot, its interface a hub's (class 09). */
    sh("mkdir -p sys/bus/usb/devices/usb1 sys/bus/usb/devices/1-0:1.0");
    put("sys/bus/usb/devices/1-0:1.0/bInterfaceClass", "09\n");
    put(ADB_UDC, UDC "\n");
    put(READER_UDC, "\n");
    put(STATE, "configured\n");
    put(ID, "device\n");

    /* Not set up (every player but the AP80 Pro Max): nothing is ever touched, whatever the port does. */
    put(STATE, "not attached\n");
    for (time_t t = 100; t < 120; t++)
        assert(!usb_release_poll(false, false, t));
    assert(adb_bound() && !usb_release_released());
    sh("mkdir -p sys/bus/usb/devices/1-1:1.0");
    put("sys/bus/usb/devices/1-1:1.0/bInterfaceClass", "01\n");
    assert(!usb_release_audio_on_bus()); /* and Sonix's poll is as it was */
    sh("rm -r sys/bus/usb/devices/1-1:1.0");

    usb_release_setup(dir, restore);

    /* USB Audio on the bus: the root hub alone (1-0:1.0, class 09 on the unit) is not; a USB stick (class 08) is not;
     * the Kiwi Ears is, with its sound card on 1-1:1.0 and its buttons (HID, 03) on 1-1:1.3, as the unit's log had them. */
    assert(!usb_release_audio_on_bus());
    sh("mkdir -p sys/bus/usb/devices/1-1 sys/bus/usb/devices/1-1:1.0");
    put("sys/bus/usb/devices/1-1:1.0/bInterfaceClass", "08\n");
    assert(!usb_release_audio_on_bus());
    put("sys/bus/usb/devices/1-1:1.0/bInterfaceClass", "01\n");
    sh("mkdir -p sys/bus/usb/devices/1-1:1.3");
    put("sys/bus/usb/devices/1-1:1.3/bInterfaceClass", "03\n");
    assert(usb_release_audio_on_bus() && usb_release_audio_on_bus());
    sh("rm -r sys/bus/usb/devices/1-1 sys/bus/usb/devices/1-1:1.0 sys/bus/usb/devices/1-1:1.3");
    assert(!usb_release_audio_on_bus());

    /* A computer on the cable: power and an enumerated gadget. ADB stays where it is. */
    put(STATE, "configured\n");
    for (time_t t = 200; t < 220; t++)
        assert(!usb_release_poll(true, false, t));
    assert(adb_bound() && !restores);

    /* The cable out: off after three quiet seconds, and the guardian told to put it back first. */
    put(STATE, "not attached\n");
    assert(!usb_release_poll(false, false, 300) && adb_bound());
    assert(!usb_release_poll(false, false, 301) && adb_bound());
    assert(!usb_release_poll(false, false, 302) && adb_bound());
    assert(!usb_release_poll(false, false, 303) && adb_off() && usb_release_released());
    assert(restores == 1 && strstr(restored_path, "/adb_demo/UDC") && !strcmp(restored_value, UDC "\n"));

    /* A DAC: the controller reads host and the bus has it. Nothing to do, and ADB stays off while it plays. */
    put(ID, "host\n");
    for (time_t t = 304; t < 340; t++)
        assert(!usb_release_poll(false, true, t));
    assert(adb_off());
    /* The DAC out: still off, ready for the next one. */
    put(ID, "device\n");
    for (time_t t = 340; t < 360; t++)
        assert(!usb_release_poll(false, false, t));
    assert(adb_off() && usb_release_released());

    /* The computer again: its power brings ADB back at the next poll, and it is not queued twice. */
    assert(!usb_release_poll(true, false, 360) && adb_bound() && !usb_release_released());
    put(STATE, "configured\n");
    for (time_t t = 361; t < 380; t++)
        assert(!usb_release_poll(true, false, t));
    assert(adb_bound() && restores == 1);

    /* A charger: power, never enumerated. ADB bound, as with a computer. */
    put(STATE, "powered\n");
    for (time_t t = 380; t < 400; t++)
        assert(!usb_release_poll(true, false, t));
    assert(adb_bound());

    /* A dual-role computer or phone that left this player the host end with nothing on the bus: after four seconds
     * ADB's gadget is back and the caller is told to give the other end the host role. */
    put(STATE, "not attached\n");
    for (time_t t = 400; t <= 403; t++)
        usb_release_poll(false, false, t);
    assert(adb_off());
    put(ID, "host\n");
    for (time_t t = 404; t < 408; t++)
        assert(!usb_release_poll(false, false, t) && adb_off());
    assert(usb_release_poll(false, false, 408) && adb_bound() && !usb_release_released());
    /* Bound and still reading host: left bound. */
    for (time_t t = 409; t < 420; t++)
        assert(!usb_release_poll(false, false, t) && adb_bound());
    put(ID, "device\n");

    /* DAC mode or sharing the card asks for it back first: bound at once. */
    for (time_t t = 420; t <= 423; t++)
        usb_release_poll(false, false, t);
    assert(adb_off());
    usb_release_take_back("DAC mode");
    assert(adb_bound() && !usb_release_released());
    usb_release_take_back("again"); /* nothing of this module's off: nothing done */
    assert(adb_bound());

    /* The card lent in ADB's place (D217): mass storage in ADB's own gadget, which is then left alone. */
    sh("ln -s ../../functions/ffs.adb sys/kernel/config/usb_gadget/adb_demo/configs/c.1/mass_storage.0");
    for (time_t t = 430; t < 450; t++)
        assert(!usb_release_poll(false, false, t));
    assert(adb_bound());
    sh("rm sys/kernel/config/usb_gadget/adb_demo/configs/c.1/mass_storage.0");

    /* Another gadget on the controller (DAC mode's or the reader's in android0): nothing of it is touched. */
    put(ADB_UDC, "\n");
    put(READER_UDC, UDC "\n");
    for (time_t t = 450; t < 470; t++)
        assert(!usb_release_poll(false, false, t));
    assert(!strcmp(got(READER_UDC), UDC "\n") && adb_off() && !usb_release_released());
    /* Its moment over, ADB's put back by its own code (session.c, card.c); then quiet again: off as before. */
    put(READER_UDC, "\n");
    put(ADB_UDC, UDC "\n");
    for (time_t t = 470; t <= 473; t++)
        usb_release_poll(false, false, t);
    assert(adb_off() && usb_release_released());
    /* Someone else's gadget bound while ADB's is off: this module's release forgotten, so power does not touch ADB's. */
    put(READER_UDC, UDC "\n");
    assert(!usb_release_poll(false, false, 474) && !usb_release_released());
    assert(!usb_release_poll(true, false, 475) && adb_off());
    put(READER_UDC, "\n");
    assert(!usb_release_poll(true, false, 476) && adb_off()); /* nothing bound, not by this module: left as it is */
    put(ADB_UDC, UDC "\n");

    /* A rebind the kernel refuses: kept, and tried again until it takes. */
    for (time_t t = 480; t <= 483; t++)
        usb_release_poll(false, false, t);
    assert(adb_off());
    sh("rm " ADB_UDC " && mkdir " ADB_UDC "");
    assert(!usb_release_poll(true, false, 484) && usb_release_released());
    assert(!usb_release_poll(true, false, 485) && usb_release_released());
    sh("rmdir " ADB_UDC "");
    put(ADB_UDC, "\n");
    assert(!usb_release_poll(true, false, 486) && adb_bound() && !usb_release_released());

    /* A computer is a host that has reset the bus and spoken to the gadget, configured or not (D401, issue 15). As
     * read on the R1 with Windows 11, December 16, 2026: with no driver for ADB's gadget, "addressed high-speed" for
     * about 10 s, then "suspended high-speed"; a charger "powered UNKNOWN"; the cable out "not attached", its speed
     * still "high-speed" for a few seconds. So suspended counts only with a speed, which only a host's reset gives.
     * android_usb's own state has no speed beside it and says it in its words: CONNECTED, CONFIGURED. */
    assert(usb_state_is_computer("configured", "high-speed") && usb_state_is_computer("addressed", "high-speed") &&
           usb_state_is_computer("default", "high-speed") && usb_state_is_computer("suspended", "high-speed") &&
           usb_state_is_computer("suspended", "full-speed") && usb_state_is_computer("configured", NULL));
    assert(usb_state_is_computer("CONFIGURED", NULL) && usb_state_is_computer("CONNECTED", NULL));
    assert(!usb_state_is_computer("suspended", "UNKNOWN") && !usb_state_is_computer("suspended", "") &&
           !usb_state_is_computer("suspended", NULL));
    assert(!usb_state_is_computer("not attached", "high-speed") && !usb_state_is_computer("not attached", "UNKNOWN") &&
           !usb_state_is_computer("attached", "UNKNOWN") && !usb_state_is_computer("powered", "UNKNOWN") &&
           !usb_state_is_computer("DISCONNECTED", NULL) && !usb_state_is_computer("", "high-speed") &&
           !usb_state_is_computer(NULL, NULL));
    /* Such a computer, its power not read (D223): ADB's gadget is left on, as for one that configured it, and once it
     * has suspended the port too. Suspended with no speed is not one. */
#define SPEED "sys/class/udc/" UDC "/current_speed"
    put(STATE, "addressed\n");
    put(SPEED, "high-speed\n");
    for (time_t t = 500; t < 520; t++)
        assert(!usb_release_poll(false, false, t));
    assert(adb_bound() && !usb_release_released());
    put(STATE, "suspended\n");
    for (time_t t = 520; t < 540; t++)
        assert(!usb_release_poll(false, false, t));
    assert(adb_bound() && !usb_release_released());
    put(SPEED, "UNKNOWN\n");
    for (time_t t = 540; t <= 543; t++)
        usb_release_poll(false, false, t);
    assert(adb_off() && usb_release_released());
    assert(!usb_release_poll(true, false, 544) && adb_bound());

    printf("usb-release-test: OK\n");
    return 0;
}
