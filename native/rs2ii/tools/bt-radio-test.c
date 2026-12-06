/* Bluetooth's radio put down when nothing uses it (bt_radio.c, D296), and put back before Wi-Fi's bring-up where one
 * switch powers both radios (D332), against a made-up rfkill switch and /proc in a directory of the test's. Built and
 * run by tools/asan-check.sh:
 *
 *   gcc -Wall -Wextra -fsanitize=address,undefined -I src tools/bt-radio-test.c src/bt_radio.c -Wl,--wrap=fopen \
 *       -o bt-radio-test
 *   ./bt-radio-test /tmp/bt-radio
 *
 * The wrap makes a switch that will not take a write: its state opened for writing goes to /dev/full. */
#include "bt_radio.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool stuck; /* the switch refuses writes */
FILE *__real_fopen(const char *path, const char *mode);
FILE *__wrap_fopen(const char *path, const char *mode) {
    size_t n = strlen(path);
    if (stuck && mode[0] == 'w' && n >= 6 && !strcmp(path + n - 6, "/state"))
        return __real_fopen("/dev/full", mode);
    return __real_fopen(path, mode);
}

static char root[200], rfkill[240], proc[240];

static void put(const char *dir, const char *name, const char *text) {
    char path[700];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = __real_fopen(path, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}
static void got(const char *dir, const char *name, char *out, size_t size) {
    char path[700];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = __real_fopen(path, "r");
    assert(f);
    out[0] = '\0';
    if (!fgets(out, (int)size, f))
        out[0] = '\0';
    fclose(f);
    out[strcspn(out, "\n")] = '\0';
}
/* A made-up /proc of these programs, each a numbered folder with its comm as the kernel writes it. */
static void processes(const char *const *names, int count) {
    char cmd[1200];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s' && mkdir -p '%s/self'", proc, proc);
    assert(!system(cmd));
    put(proc, "self/comm", "bt-radio-test\n"); /* not a number: never looked at */
    for (int i = 0; i < count; i++) {
        char dir[500], comm[40];
        snprintf(dir, sizeof(dir), "%s/%d", proc, 100 + i);
        assert(!mkdir(dir, 0755));
        snprintf(comm, sizeof(comm), "%.15s\n", names[i]); /* TASK_COMM_LEN: 15 bytes and the end */
        put(dir, "comm", comm);
    }
}
static void a_switch(const char *type, const char *state) {
    char cmd[1200];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s' && mkdir -p '%s'", rfkill, rfkill);
    assert(!system(cmd));
    if (type) {
        char line[40];
        snprintf(line, sizeof(line), "%s\n", type);
        put(rfkill, "type", line);
        snprintf(line, sizeof(line), "%s\n", state);
        put(rfkill, "state", line);
    }
}
static int rest(const char **why) {
    BtRadioPlaces p = {.rfkill = rfkill, .proc = proc};
    return bt_radio_rest(&p, why);
}
static int wake(const char **why) {
    BtRadioPlaces p = {.rfkill = rfkill, .proc = proc};
    return bt_radio_wake(&p, why);
}
static void expect_op(int (*op)(const char **), const char *name, int want, const char *why_want,
                      const char *state_after) {
    const char *why = NULL;
    int r = op(&why);
    char state[16] = "";
    if (state_after)
        got(rfkill, "state", state, sizeof(state));
    if (r != want || !why || strcmp(why, why_want) || (state_after && strcmp(state, state_after))) {
        fprintf(stderr, "bt-radio-test: %s got %d (%s), state %s; wanted %d (%s), state %s\n", name, r,
                why ? why : "-", state, want, why_want, state_after ? state_after : "-");
        exit(1);
    }
}
static void expect(int want, const char *why_want, const char *state_after) {
    expect_op(rest, "rest", want, why_want, state_after);
}
static void expect_wake(int want, const char *why_want, const char *state_after) {
    expect_op(wake, "wake", want, why_want, state_after);
}

int main(int argc, char **argv) {
    snprintf(root, sizeof(root), "%s", argc > 1 ? argv[1] : "/tmp/bt-radio");
    snprintf(rfkill, sizeof(rfkill), "%s/rfkill0", root);
    snprintf(proc, sizeof(proc), "%s/proc", root);
    const char *idle[] = {"init", "sh", "oasis-ui", "adbd", "dbus-daemon", "wpa_supplicant"};
    processes(idle, 6);

    /* No switch at all: the RS2 II, which has no radio. */
    a_switch(NULL, NULL);
    expect(BT_RADIO_LEFT, "no switch", NULL);
    /* rfkill0 is the Wi-Fi's (the M1 Plus): never written. */
    a_switch("wlan", "1");
    expect(BT_RADIO_LEFT, "the switch is not Bluetooth's", "1");
    /* Already off, or hard-blocked. */
    a_switch("bluetooth", "0");
    expect(BT_RADIO_LEFT, "already off", "0");
    a_switch("bluetooth", "2");
    expect(BT_RADIO_LEFT, "already off", "2");

    /* On, and each program that drives the chip keeps it on: by its comm, cut to 15 bytes as the kernel cuts it. */
    const char *users[] = {"brcm_patchram_plus", "rtk_hciattach", "hciattach", "bluetoothd",
                           "bluealsa",           "bt-agent",      "bt_init",   "bt_resume"};
    for (int i = 0; i < 8; i++) {
        const char *with[] = {"sh", users[i], "oasis-ui"};
        processes(with, 3);
        a_switch("bluetooth", "1");
        expect(BT_RADIO_LEFT, users[i], "1");
    }
    /* Names that only begin like one of them are not one of them. */
    const char *alike[] = {"bluetoothd2", "bt_init_ok", "bluealsa-aplay", "bt", "hci"};
    processes(alike, 5);
    a_switch("bluetooth", "1");
    expect(BT_RADIO_OFF, "off", "0");

    /* On with nothing using it: what the R1 and the R3 Pro II were found in, November 21, 2026. */
    processes(idle, 6);
    a_switch("bluetooth", "1");
    expect(BT_RADIO_OFF, "off", "0");
    /* And a second time there is nothing to do. */
    expect(BT_RADIO_LEFT, "already off", "0");

    /* A switch that will not take the write is told, and left as it was. */
    a_switch("bluetooth", "1");
    stuck = true;
    expect(BT_RADIO_FAILED, "the switch did not take it", "1");
    stuck = false;

    /* No /proc to read: whether anything uses the chip is not known, so it is left on. */
    char cmd[1200];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", proc);
    assert(!system(cmd));
    a_switch("bluetooth", "1");
    expect(BT_RADIO_LEFT, "no list of processes", "1");

    /* The switch put back for Wi-Fi (D332). On the R1 and the R3 Pro II one switch powers the combined chip, so
     * while Bluetooth's rest holds it down the driver refuses to power Wi-Fi: every bring-up wakes it first. */
    processes(idle, 6);
    a_switch(NULL, NULL);
    expect_wake(BT_RADIO_LEFT, "no switch", NULL);
    /* Down, whatever put it down: switched on again. */
    a_switch("bluetooth", "0");
    expect_wake(BT_RADIO_ON, "on", "1");
    /* And a second time there is nothing to do. */
    expect_wake(BT_RADIO_LEFT, "already on", "1");
    /* The Wi-Fi's own switch (the M1 Plus) is woken too: unblocking before a bring-up is right there as well,
     * and it is the one thing rest will not touch. */
    a_switch("wlan", "0");
    expect_wake(BT_RADIO_ON, "on", "1");
    /* A hard block is the user's own switch: no write clears it, so it is left as it is. */
    a_switch("bluetooth", "2");
    expect_wake(BT_RADIO_LEFT, "hard blocked", "2");
    a_switch("bluetooth", "3");
    expect_wake(BT_RADIO_LEFT, "hard blocked", "3");
    /* A switch that will not take the write is told, and left as it was. */
    a_switch("bluetooth", "0");
    stuck = true;
    expect_wake(BT_RADIO_FAILED, "the switch did not take it", "0");
    stuck = false;
    /* Rest and wake, round and round: what a night of standby does. */
    a_switch("bluetooth", "1");
    for (int i = 0; i < 3; i++) {
        expect(BT_RADIO_OFF, "off", "0");
        expect_wake(BT_RADIO_ON, "on", "1");
    }

    puts("OASIS_BT_RADIO_OK");
    return 0;
}
