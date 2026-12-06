/* The Bluetooth radio's own power (bt_radio.h, D296). */
#include "bt_radio.h"
#include <dirent.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

const BtRadioPlaces bt_radio_places = {.rfkill = "/sys/class/rfkill/rfkill0", .proc = "/proc"};

/* What drives the chip when Bluetooth is in use: Sonix's (bluetooth.c) and the stock firmware's (bt_init,
 * bt_resume) alike. A script's comm is its own name. */
static const char *const USERS[] = {"brcm_patchram_plus", "rtk_hciattach", "hciattach", "bluetoothd",
                                    "bluealsa",           "bt-agent",      "bt_init",   "bt_resume"};
#define USER_COUNT (sizeof(USERS) / sizeof(USERS[0]))
#define COMM_MAX 15 /* the kernel keeps the first 15 bytes of a name */

/* A file's first line, without its line end; false when it cannot be read. */
static bool first_line(const char *dir, const char *name, char *out, size_t size) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    bool got = fgets(out, (int)size, f) != NULL;
    fclose(f);
    if (got)
        out[strcspn(out, "\r\n")] = '\0';
    return got;
}

/* The first program of USERS running, or NULL; with no list of processes to read, the answer is not known, and
 * that is not "none". */
static const char *user_running(const char *proc) {
    DIR *d = opendir(proc);
    if (!d)
        return "no list of processes";
    const char *found = NULL;
    for (struct dirent *e; !found && (e = readdir(d));) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9')
            continue;
        char dir[512], comm[32];
        snprintf(dir, sizeof(dir), "%s/%s", proc, e->d_name);
        if (!first_line(dir, "comm", comm, sizeof(comm)))
            continue;
        for (size_t i = 0; i < USER_COUNT && !found; i++) {
            size_t n = strlen(USERS[i]) < COMM_MAX ? strlen(USERS[i]) : COMM_MAX;
            if (strlen(comm) == n && !strncmp(comm, USERS[i], n))
                found = USERS[i];
        }
    }
    closedir(d);
    return found;
}

/* Writes the switch and reads it back: true only where it took the value asked for. */
static bool write_state(const BtRadioPlaces *p, const char *want) {
    char path[512], state[8];
    snprintf(path, sizeof(path), "%s/state", p->rfkill);
    FILE *f = fopen(path, "w");
    bool written = f && fputs(want, f) >= 0;
    if (f && fclose(f))
        written = false;
    return written && first_line(p->rfkill, "state", state, sizeof(state)) && !strcmp(state, want);
}

int bt_radio_rest(const BtRadioPlaces *p, const char **why) {
    const char *dummy;
    if (!why)
        why = &dummy;
    char type[32], state[8];
    if (!first_line(p->rfkill, "type", type, sizeof(type))) {
        *why = "no switch";
        return BT_RADIO_LEFT;
    }
    if (strcmp(type, "bluetooth")) { /* the M1 Plus's rfkill0 is its Wi-Fi's */
        *why = "the switch is not Bluetooth's";
        return BT_RADIO_LEFT;
    }
    if (!first_line(p->rfkill, "state", state, sizeof(state)) || strcmp(state, "1")) {
        *why = "already off";
        return BT_RADIO_LEFT;
    }
    const char *user = user_running(p->proc);
    if (user) {
        *why = user;
        return BT_RADIO_LEFT;
    }
    if (!write_state(p, "0")) {
        *why = "the switch did not take it";
        return BT_RADIO_FAILED;
    }
    *why = "off";
    return BT_RADIO_OFF;
}

int bt_radio_wake(const BtRadioPlaces *p, const char **why) {
    const char *dummy;
    if (!why)
        why = &dummy;
    char state[8];
    if (!first_line(p->rfkill, "state", state, sizeof(state))) {
        *why = "no switch";
        return BT_RADIO_LEFT;
    }
    if (!strcmp(state, "1")) {
        *why = "already on";
        return BT_RADIO_LEFT;
    }
    if (strcmp(state, "0")) { /* 2 and 3 are a hard block: the user's own switch, and no write clears it */
        *why = "hard blocked";
        return BT_RADIO_LEFT;
    }
    if (!write_state(p, "1")) {
        *why = "the switch did not take it";
        return BT_RADIO_FAILED;
    }
    *why = "on";
    return BT_RADIO_ON;
}
