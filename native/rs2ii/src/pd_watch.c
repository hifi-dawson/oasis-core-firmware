/* The port's PD driver, off while a computer resets the port (pd_watch.h, D272). */
#include "pd_watch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "device.h"

/* The host test points these at a folder of its own. */
#ifndef PD_SYSFS
#define PD_SYSFS "/sys/bus/i2c/drivers"
#endif
#ifndef PD_PORT_TYPE
#define PD_PORT_TYPE "/sys/class/typec/port0/port_type"
#endif

/* The driver's bind, unbind or (NULL) its device's entry, there while the driver has it. */
static bool pd_file(char *path, size_t size, const char *file) {
    const char *d = oasis_device()->pd_driver, *slash = d ? strchr(d, '/') : NULL;
    if (!slash || !slash[1])
        return false;
    if (file)
        snprintf(path, size, PD_SYSFS "/%.*s/%s", (int)(slash - d), d, file);
    else
        snprintf(path, size, PD_SYSFS "/%s", d);
    return true;
}
static bool pd_write(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (!f)
        return false;
    bool ok = fputs(text, f) >= 0;
    return !fclose(f) && ok; /* a sysfs write's answer comes at the close */
}
static bool pd_set(bool on) {
    char path[200];
    return pd_file(path, sizeof(path), on ? "bind" : "unbind") &&
           pd_write(path, strchr(oasis_device()->pd_driver, '/') + 1);
}
static bool pd_port_is_sink(void) {
    char line[64] = "";
    FILE *f = fopen(PD_PORT_TYPE, "r");
    if (!f)
        return false;
    bool read = fgets(line, sizeof(line), f) != NULL;
    fclose(f);
    return read && strstr(line, "[sink]");
}
uint32_t pd_settle_left(uint32_t now) {
    const char *off = getenv(PD_OFF_ENV);
    uint32_t since = off ? now - (uint32_t)strtoul(off, NULL, 10) : PD_SETTLE_MS;
    return since < PD_SETTLE_MS ? PD_SETTLE_MS - since : 0;
}
void pd_watch(uint32_t now, bool power, bool computer, uint32_t gone_ms) {
    static uint32_t drops[PD_DROPS], out_since;
    static uint32_t hold_since; /* the loop seen, and the port held as sink since then, the driver still on */
    static bool between[PD_DROPS]; /* a computer seen between each loss and the one before it */
    static bool seen;              /* one seen since the last loss */
    static int power_was = -1;
    static bool refused;
    char path[200];
    if (!pd_file(path, sizeof(path), "bind") || access(path, F_OK))
        return; /* no driver named in the row, or none such in this kernel */
    seen = seen || computer;
    pd_file(path, sizeof(path), NULL);
    if (access(path, F_OK)) { /* off: back once neither power nor a computer has been seen for gone_ms */
        if (power || computer)
            out_since = 0;
        else if (!out_since)
            out_since = now | 1;
        else if (now - out_since >= gone_ms) {
            bool ok = pd_set(true);
            unsetenv(PD_OFF_ENV);
            printf("OASIS_USB_PORT the cable is out: the PD driver %s\n", ok ? "back" : "NOT BACK");
            out_since = 0;
        }
        power_was = power;
        return;
    }
    if (hold_since) { /* the port has to stay a sink for PD_SINK_HOLD_MS before the driver comes off */
        power_was = power;
        if (power || computer)
            out_since = 0;
        else if (!out_since)
            out_since = now | 1;
        else if (now - out_since >= gone_ms) {
            puts("OASIS_USB_PORT the cable is out: the PD driver stays");
            hold_since = out_since = 0;
            return;
        }
        if (!pd_port_is_sink()) { /* taken off from dual role, it restarted the player: never that */
            puts("OASIS_USB_PORT the port left sink: the PD driver stays");
            hold_since = 0;
            refused = true;
            return;
        }
        if (now - hold_since < PD_SINK_HOLD_MS)
            return;
        bool ok = pd_set(false);
        printf("OASIS_USB_PORT the port held as sink for %u ms: the PD driver %s\n", (unsigned)(now - hold_since),
               ok ? "taken off" : "NOT taken off");
        if (ok) {
            char at[16];
            snprintf(at, sizeof(at), "%u", (unsigned)now);
            setenv(PD_OFF_ENV, at, 1);
        }
        refused = !ok; /* tried once a start: a kernel that will not let it go is not asked every few seconds */
        hold_since = out_since = 0;
        return;
    }
    out_since = 0;
    if (power_was == 1 && !power) {
        memmove(drops, drops + 1, sizeof(drops) - sizeof(drops[0]));
        memmove(between, between + 1, sizeof(between) - sizeof(between[0]));
        drops[PD_DROPS - 1] = now | 1;
        between[PD_DROPS - 1] = seen;
        seen = computer;
    }
    power_was = power;
    /* The losses in PD_DROPS_MS, and the computer back between each two: a charger's losses with a computer before
     * or after them are not the loop. */
    bool loop = !refused && drops[0] && now - drops[0] < PD_DROPS_MS;
    for (int i = 1; i < PD_DROPS; i++)
        loop = loop && between[i];
    if (!loop)
        return;
    uint32_t took = now - drops[0];
    memset(drops, 0, sizeof(drops));
    memset(between, 0, sizeof(between));
    if (!pd_port_is_sink() && !pd_write(PD_PORT_TYPE, "sink")) {
        printf("OASIS_USB_PORT the computer keeps resetting the port (%d losses of power in %u ms), and sink is refused: "
               "the PD driver stays\n", PD_DROPS, (unsigned)took);
        refused = true;
        return;
    }
    printf("OASIS_USB_PORT the computer keeps resetting the port (%d losses of power in %u ms): the port to sink, "
           "the PD driver off if it stays there\n", PD_DROPS, (unsigned)took);
    hold_since = now | 1;
}
