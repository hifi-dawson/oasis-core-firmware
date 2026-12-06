/* pd_watch.c on its own (D272), against a folder standing in for the kernel's files: writing the device's name to unbind
 * takes its entry away, to bind puts it back and the port in dual role, and writing sink to the port's type sets it, as
 * on the RS2 II. Built with PD_SYSFS and PD_PORT_TYPE pointing there:
 *   gcc '-DPD_SYSFS="/tmp/oasis-pd-test"' '-DPD_PORT_TYPE="/tmp/oasis-pd-test/port_type"' -I src \
 *     tools/pd-watch-test.c src/pd_watch.c src/device.c
 * Each case that ends a start's trying runs in a child, as the watch's state lasts as long as the program. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "pd_watch.h"
#include "device.h"

#define DRIVER PD_SYSFS "/typec_fusb302"
#define ENTRY DRIVER "/0-0022"
#define DUAL "[dual] source sink\n"
#define SINK "dual source [sink]\n"
static int binds, unbinds, sink_writes;
static uint32_t t = 100000;
static int phase;

static void put(const char *file, const char *text) {
    FILE *f = fopen(file, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}
static void get(const char *file, char *text, size_t size) {
    text[0] = 0;
    FILE *f = fopen(file, "r");
    if (!f)
        return;
    if (!fgets(text, (int)size, f))
        text[0] = 0;
    fclose(f);
}
/* What was written to a control file since the last look, then emptied. */
static bool written(const char *file) {
    char text[32];
    get(file, text, sizeof(text));
    if (!text[0])
        return false;
    assert(!strcmp(text, "0-0022"));
    put(file, "");
    return true;
}
static bool bound(void) { return !access(ENTRY, F_OK); }
static bool port_sink(void) {
    char text[32];
    get(PD_PORT_TYPE, text, sizeof(text));
    return strstr(text, "[sink]") != NULL;
}
/* The kernel's part after each look. */
static void kernel(void) {
    char text[32];
    get(PD_PORT_TYPE, text, sizeof(text));
    if (!strcmp(text, "sink")) {
        put(PD_PORT_TYPE, SINK);
        sink_writes++;
    }
    if (written(DRIVER "/unbind")) {
        assert(bound() && port_sink()); /* the point of it all: never from dual role */
        rmdir(ENTRY);
        unbinds++;
    }
    if (written(DRIVER "/bind")) {
        assert(!bound());
        mkdir(ENTRY, 0755);
        put(PD_PORT_TYPE, DUAL);
        binds++;
    }
}
static void look(bool power, bool computer) {
    pd_watch(t, power, computer, 4000);
    kernel();
    t += 1000;
}
/* The Mac's loop, a look a second: the power on, then off, the computer there when it is on. */
static void loop_look(void) {
    bool on = phase++ % 2 == 0;
    look(on, on);
}
static void setup(void) {
    if (system("rm -rf " PD_SYSFS))
        abort();
    assert(!mkdir(PD_SYSFS, 0755) && !mkdir(DRIVER, 0755) && !mkdir(ENTRY, 0755));
    put(DRIVER "/bind", "");
    put(DRIVER "/unbind", "");
    put(PD_PORT_TYPE, DUAL);
    unsetenv(PD_OFF_ENV);
    binds = unbinds = sink_writes = phase = 0;
}
/* Loop looks until the port is a sink, the driver still on. */
static void loop_to_sink(void) {
    for (int i = 0; i < 12 && !port_sink(); i++)
        loop_look();
    assert(port_sink() && bound() && !unbinds);
}
static void in_child(void (*test)(void)) {
    setup();
    fflush(stdout);
    pid_t child = fork();
    assert(child >= 0);
    if (!child) {
        test();
        fflush(stdout);
        _exit(0);
    }
    int status = 0;
    assert(waitpid(child, &status, 0) == child);
    assert(WIFEXITED(status) && !WEXITSTATUS(status));
}
/* Already a sink when the loop is seen: nothing to write, the same wait. */
static void already_sink(void) {
    put(PD_PORT_TYPE, SINK);
    int looks = 0;
    while (bound() && looks < 40) {
        loop_look();
        looks++;
    }
    assert(unbinds == 1 && !sink_writes && looks >= 25 && looks <= 28);
}
/* The port leaves sink during the wait (Sonix's USB audio code trades it): the driver stays, for this start. */
static void leaves_sink(void) {
    loop_to_sink();
    for (int i = 0; i < 5; i++)
        loop_look();
    put(PD_PORT_TYPE, DUAL);
    for (int i = 0; i < 60; i++)
        loop_look();
    assert(!unbinds && bound() && sink_writes == 1 && !getenv(PD_OFF_ENV));
}
/* Sink refused, or no such file: the driver stays, and it is not tried again. */
static void refused(void) {
    assert(!unlink(PD_PORT_TYPE) && !mkdir(PD_PORT_TYPE, 0755));
    for (int i = 0; i < 60; i++) {
        pd_watch(t, phase % 2 == 0, phase % 2 == 0, 4000);
        phase++;
        t += 1000;
        assert(!written(DRIVER "/unbind"));
    }
    assert(bound());
}
/* The cable out during the wait: no driver taken off, and a loop on the next cable starts afresh. */
static void cable_out_waiting(void) {
    loop_to_sink();
    for (int i = 0; i < 6; i++)
        look(false, false);
    for (int i = 0; i < 30; i++)
        look(false, false);
    assert(!unbinds && bound());
    for (int i = 0; i < 40 && bound(); i++)
        loop_look();
    assert(unbinds == 1);
}
int main(void) {
    in_child(already_sink);
    in_child(leaves_sink);
    in_child(refused);
    in_child(cable_out_waiting);

    setup();
    /* A steady computer for a minute, and one unplug and replug: left alone, the port too. */
    for (int i = 0; i < 60; i++)
        look(true, true);
    look(false, false);
    for (int i = 0; i < 20; i++)
        look(true, true);
    assert(!unbinds && bound() && !pd_settle_left(t) && !sink_writes);

    /* A charger that drops its power three times, no computer, then a computer steady: left alone. */
    for (int i = 0; i < 10; i++)
        look(i % 2 == 0, false);
    for (int i = 0; i < 20; i++)
        look(true, true);
    assert(!unbinds && !sink_writes);

    /* The Mac's loop: the port to sink at the third loss, the driver off only 20 s after, the loop going on meanwhile. */
    int looks = 0;
    while (!port_sink() && looks < 12) {
        loop_look();
        looks++;
    }
    assert(sink_writes == 1 && bound() && looks >= 5 && looks <= 7);
    int waited = 0;
    while (bound() && waited < 30) {
        if (waited < 19)
            assert(!unbinds);
        loop_look();
        waited++;
    }
    assert(unbinds == 1 && !bound() && getenv(PD_OFF_ENV) && waited >= 20 && waited <= 21);
    printf("sink at look %d, the driver off %d looks later; settle left %u ms\n", looks, waited, pd_settle_left(t));
    assert(pd_settle_left(t) > 0 && pd_settle_left(t) <= PD_SETTLE_MS);

    /* Its last tries, short losses with the computer back each time, then steady: not put back. */
    for (int i = 0; i < 20; i++)
        look(i % 5 != 4, i % 5 != 4);
    for (int i = 0; i < 60; i++)
        look(true, true);
    assert(!binds && !bound() && !pd_settle_left(t));

    /* The cable out: back once the power and the computer have been gone 4 s, not before, the port in dual role. */
    int out = 0;
    while (!bound() && out < 10) {
        look(false, false);
        out++;
        if (out <= 4)
            assert(!bound());
    }
    assert(binds == 1 && bound() && !getenv(PD_OFF_ENV) && !port_sink());
    printf("put back at look %d without the cable\n", out);

    /* Another loop takes it off again, through sink again. */
    for (int i = 0; i < 40 && bound(); i++)
        loop_look();
    assert(unbinds == 2 && sink_writes == 2);
    for (int i = 0; i < 6; i++)
        look(false, false);
    assert(binds == 2 && bound());

    /* A player whose row names no driver: nothing touched. */
    oasis_device_choose("HiBy R1");
    assert(!oasis_device()->pd_driver);
    for (int i = 0; i < 40; i++)
        loop_look();
    assert(unbinds == 2 && sink_writes == 2 && bound() && !port_sink());

    if (system("rm -rf " PD_SYSFS))
        abort();
    puts("OASIS_PD_WATCH_TEST_OK");
    return 0;
}
