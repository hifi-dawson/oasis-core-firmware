/* The status light on the host (D279): status_light.c, and Sonix's own led.c as the session drives it, against a
 * made-up /sys/class/leds (and the M1 Plus's /sys/class/led_ktd2026, D305) in a directory of the test's, one player's LEDs at a time. Each player runs in a child of
 * its own, since led.c keeps what it last wrote. Built and run by tools/asan-check.sh:
 *
 *   gcc -Wall -Wextra -fsanitize=address,undefined -I src -I $SONIX tools/status-light-test.c src/status_light.c \
 *       src/device.c $SONIX/src/system/device/led.c -Wl,--wrap=fopen -Wl,--wrap=access -o status-light-test
 *   ./status-light-test /tmp/status-light
 *
 * The wraps send led.c's and status_light.c's /sys/class/... to the test's directory. A stand-in is plain files:
 * a written trigger reads back as the name alone, where the kernel lists them all with the chosen one bracketed. */
#include "device.h"
#include "model.h"
#include "status_light.h"
#include "src/system/device/led.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static char root[200];
#define LEDS "/sys/class/" /* the HiBys' leds/, the M1 Plus's led_ktd2026/ */

/* Under the test's directory, a path in /sys/class/leds. */
static const char *moved(const char *path, char *out, size_t size) {
    if (strncmp(path, LEDS, strlen(LEDS)))
        return path;
    snprintf(out, size, "%s%s", root, path);
    return out;
}
FILE *__real_fopen(const char *path, const char *mode);
int __real_access(const char *path, int how);
FILE *__wrap_fopen(const char *path, const char *mode) {
    char at[400];
    return __real_fopen(moved(path, at, sizeof(at)), mode);
}
int __wrap_access(const char *path, int how) {
    char at[400];
    return __real_access(moved(path, at, sizeof(at)), how);
}

static void put(const char *node, const char *value) {
    char path[400], dir[400];
    snprintf(path, sizeof(path), "%s%s", root, node);
    snprintf(dir, sizeof(dir), "%s", path);
    for (char *p = dir + strlen(root) + 1; (p = strchr(p, '/')); p++) {
        *p = 0;
        mkdir(dir, 0755);
        *p = '/';
    }
    FILE *f = __real_fopen(path, "w");
    assert(f);
    fputs(value, f);
    fclose(f);
}
/* What a node holds, its newline gone. */
static const char *got(const char *node) {
    static char text[128];
    char path[400];
    snprintf(path, sizeof(path), "%s%s", root, node);
    FILE *f = __real_fopen(path, "r");
    assert(f);
    if (!fgets(text, sizeof(text), f))
        text[0] = 0;
    fclose(f);
    text[strcspn(text, "\n")] = 0;
    return text;
}
static void clear(void) {
    char command[300];
    snprintf(command, sizeof(command), "rm -rf '%s%s'", root, "/sys");
    assert(!system(command));
}
/* The guardian's part at the end: each step written back in order. */
static void hand_back(const StatusLightStep *steps, int count) {
    for (int i = 0; i < count; i++)
        put(steps[i].path, steps[i].value);
}
/* A player's light run in a child, so led.c starts afresh. */
static void in_child(void (*run)(void)) {
    fflush(stdout);
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        run();
        exit(0);
    }
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && !WEXITSTATUS(status));
}

/* The session's light_apply and battery_poll, as session.c calls led.c. */
static void light(int mode, bool screen_off) { led_set_enabled(status_light_lit(mode, screen_off)); }
static void battery(int charge) { /* 0 no cable, 1 full or held, 2 charging */
    led_set_charging(charge == 2);
    led_set_on_charger(charge != 0);
}

#define RED_TRIGGER(want) assert(!strcmp(got(STATUS_LIGHT_RED_TRIGGER), want))
#define BLUE(want) assert(!strcmp(got(STATUS_LIGHT_BLUE_BRIGHTNESS), want))

/* The R1 as SonixOS leaves it on a guest session's start: its red released, its blue at 50. */
static void r1_guest(void) {
    clear();
    put(STATUS_LIGHT_RED_TRIGGER, "[none] breathing timer heartbeat mmc0 mmc1\n");
    put(STATUS_LIGHT_RED_BRIGHTNESS, "0\n");
    put(STATUS_LIGHT_BLUE_BRIGHTNESS, "50\n");
    oasis_device_choose("HiBy R1");
    int kind = oasis_device()->status_light;
    assert(kind == STATUS_LIGHT_RED_BLUE);
    assert(status_light_drivable(kind) && !status_light_drivable(STATUS_LIGHT_PATTERN));
    StatusLightStep steps[STATUS_LIGHT_STEPS];
    int count = status_light_saved(kind, steps);
    assert(count == 2);
    assert(!strcmp(steps[0].path, STATUS_LIGHT_RED_TRIGGER) && !strcmp(steps[0].value, "none\n") && !strcmp(steps[0].name, "red"));
    assert(!strcmp(steps[1].path, STATUS_LIGHT_BLUE_BRIGHTNESS) && !strcmp(steps[1].value, "50\n") && !strcmp(steps[1].name, "blue"));

    led_init(); /* the session's, once the steps are queued: red released, blue lit */
    RED_TRIGGER("none");
    BLUE("50");
    battery(0);
    light(LED_ON, false);
    BLUE("50");
    light(LED_OFF, false); /* Off */
    BLUE("0");
    RED_TRIGGER("none");
    light(LED_OFF_DARK, false); /* Off when dark, the screen on */
    BLUE("50");
    light(LED_OFF_DARK, true); /* ...and dark */
    BLUE("0");
    battery(2); /* a charge going in: the red breathes, whatever the setting */
    RED_TRIGGER("breathing");
    BLUE("0");
    light(LED_ON, false);
    RED_TRIGGER("breathing");
    BLUE("0");
    led_update_playback(true, 96000, false, false); /* the charge's red over what plays, as on the RS2 II */
    BLUE("0");
    battery(1); /* full on the cable: the red stops, the light as the setting has it */
    RED_TRIGGER("none");
    BLUE("50");
    light(LED_OFF, false);
    BLUE("0");
    battery(2);
    RED_TRIGGER("breathing");
    battery(0); /* unplugged, Off */
    RED_TRIGGER("none");
    BLUE("0");
    light(LED_ON, false);
    led_update_playback(true, 44100, false, false); /* every colour of the RGB light is the blue */
    BLUE("50");
    led_update_playback(true, 0, false, true);
    BLUE("50");
    light(LED_OFF, false);
    BLUE("0");

    hand_back(steps, count); /* the end: as SonixOS left them */
    RED_TRIGGER("none");
    BLUE("50");
    puts("status-light: R1 guest session, on, off, off when dark, charging, on the cable, handed back");
}

/* The R1 at power-on with Oasis alone: the module's own breathing red, the blue dark; and a red lit by hand. */
static void r1_alone(void) {
    clear();
    put(STATUS_LIGHT_RED_TRIGGER, "none [breathing] timer\n");
    put(STATUS_LIGHT_RED_BRIGHTNESS, "37\n"); /* mid-breath: not put back, the trigger sets it */
    put(STATUS_LIGHT_BLUE_BRIGHTNESS, "0\n");
    oasis_device_choose("R1");
    StatusLightStep steps[STATUS_LIGHT_STEPS];
    int count = status_light_saved(oasis_device()->status_light, steps);
    assert(count == 2 && !strcmp(steps[0].value, "breathing\n") && !strcmp(steps[1].value, "0\n"));
    led_init();
    battery(0);
    light(LED_ON, false);
    RED_TRIGGER("none");
    BLUE("50");
    hand_back(steps, count);
    RED_TRIGGER("breathing");
    BLUE("0");

    put(STATUS_LIGHT_RED_TRIGGER, "[none] breathing\n");
    put(STATUS_LIGHT_RED_BRIGHTNESS, "100\n"); /* lit with no trigger: its brightness is put back after it */
    count = status_light_saved(STATUS_LIGHT_RED_BLUE, steps);
    assert(count == 3 && !strcmp(steps[0].value, "none\n") && !strcmp(steps[1].path, STATUS_LIGHT_RED_BRIGHTNESS) &&
           !strcmp(steps[1].value, "100\n") && !strcmp(steps[2].path, STATUS_LIGHT_BLUE_BRIGHTNESS));
    puts("status-light: R1 alone at power-on, its breathing red handed back; a red lit by hand too");
}

/* The RS2 II's SGM31324 as before D279: the pattern node alone, one step, led.c's numbers. */
static void rs2ii(void) {
    clear();
    put(STATUS_LIGHT_PATTERN_NODE, "3\n");
    oasis_device_choose("HiBy RS2 II");
    int kind = oasis_device()->status_light;
    assert(kind == STATUS_LIGHT_PATTERN && status_light_drivable(kind) && !status_light_drivable(STATUS_LIGHT_RED_BLUE));
    StatusLightStep steps[STATUS_LIGHT_STEPS];
    int count = status_light_saved(kind, steps);
    assert(count == 1 && !strcmp(steps[0].path, "/sys/class/leds/sgm31324-leds/led_pattern") &&
           !strcmp(steps[0].value, "3\n") && !strcmp(steps[0].name, "pattern"));
    led_init();
    assert(!strcmp(got(STATUS_LIGHT_PATTERN_NODE), "1"));
    battery(0);
    light(LED_OFF, false);
    assert(!strcmp(got(STATUS_LIGHT_PATTERN_NODE), "5"));
    battery(2);
    assert(!strcmp(got(STATUS_LIGHT_PATTERN_NODE), "6"));
    battery(0);
    light(LED_OFF_DARK, false);
    assert(!strcmp(got(STATUS_LIGHT_PATTERN_NODE), "1"));
    hand_back(steps, count);
    assert(!strcmp(got(STATUS_LIGHT_PATTERN_NODE), "3"));
    puts("status-light: RS2 II pattern, as before");
}

/* The M1 Plus's KTD2026 (D305): one colour Oasis writes itself, as session.c's light_apply does, the module's way of
 * showing it read back for the guardian. */
static void m1plus(void) {
    clear();
    put(STATUS_LIGHT_RGB_NODE, "red[0]green[13]blue[0]\n"); /* as Shanling's player left it, its green */
    oasis_device_choose("Shanling M1 Plus");
    int kind = oasis_device()->status_light;
    assert(kind == STATUS_LIGHT_RGB && status_light_drivable(kind) && !status_light_drivable(STATUS_LIGHT_PATTERN));
    StatusLightStep steps[STATUS_LIGHT_STEPS];
    int count = status_light_saved(kind, steps);
    assert(count == 1 && !strcmp(steps[0].path, "/sys/class/led_ktd2026/led_config_rgb") && !strcmp(steps[0].value, "3328\n") &&
           !strcmp(steps[0].name, "rgb"));
    /* The colour from the setting, the screen and the charge. */
    assert(status_light_rgb(LED_ON, false, 0) == 13 && status_light_rgb(LED_ON, true, 1) == 13);
    assert(status_light_rgb(LED_OFF, false, 0) == 0 && status_light_rgb(LED_OFF_DARK, true, 0) == 0);
    assert(status_light_rgb(LED_OFF_DARK, false, -1) == 13); /* the charge not known yet: as no cable */
    assert(status_light_rgb(LED_OFF, true, 2) == 17 << 16 && status_light_rgb(LED_ON, false, 2) == 0x110000);
    put(STATUS_LIGHT_RGB_NODE, "1114112\n"); /* a number, as written, is taken as it is */
    assert(status_light_saved(kind, steps) == 1 && !strcmp(steps[0].value, "1114112\n"));
    put(STATUS_LIGHT_RGB_NODE, "red[300]green[0]blue[0]\n"); /* out of range: nothing taken from it */
    assert(!status_light_saved(kind, steps));
    put(STATUS_LIGHT_RGB_NODE, "led_value=7\n");
    assert(!status_light_saved(kind, steps));
    put(STATUS_LIGHT_RGB_NODE, "13\n");
    hand_back((StatusLightStep[]){{STATUS_LIGHT_RGB_NODE, "rgb", "3328\n"}}, 1); /* the end: Shanling's green back */
    assert(!strcmp(got(STATUS_LIGHT_RGB_NODE), "3328"));
    puts("status-light: M1 Plus colour, on, off, off when dark, charging, handed back");
}

/* No light Oasis can drive: no row, nothing to put back. A row's kind whose nodes are missing is the same. */
static void none(void) {
    clear();
    for (const char *const *name = (const char *const[]){"HiBy RS2 II", "HiBy R1", "Shanling M1 Plus", NULL}; *name; name++) {
        oasis_device_choose(*name);
        StatusLightStep steps[STATUS_LIGHT_STEPS];
        assert(!status_light_drivable(oasis_device()->status_light));
        assert(!status_light_saved(oasis_device()->status_light, steps));
    }
    put(STATUS_LIGHT_RED_TRIGGER, "[none] breathing\n"); /* a red with no blue */
    assert(!status_light_drivable(STATUS_LIGHT_RED_BLUE));
    StatusLightStep steps[STATUS_LIGHT_STEPS];
    assert(!status_light_saved(STATUS_LIGHT_RED_BLUE, steps));
    put(STATUS_LIGHT_BLUE_BRIGHTNESS, "0\n");
    put(STATUS_LIGHT_RED_TRIGGER, "none [breathing\n"); /* cut short: nothing taken from it */
    assert(!status_light_saved(STATUS_LIGHT_RED_BLUE, steps));
    put(STATUS_LIGHT_RED_TRIGGER, "none breathing\n"); /* no choice marked: nor from this */
    assert(!status_light_saved(STATUS_LIGHT_RED_BLUE, steps));
    puts("status-light: no light, no row, nothing handed back");
}

int main(int argc, char **argv) {
    snprintf(root, sizeof(root), "%s", argc > 1 ? argv[1] : "/tmp/status-light");
    mkdir(root, 0755);
    /* Each player's row says its kind; the R1's, the F28's and the M1 Plus's are not the pattern. */
    const char *const names[] = {"HiBy RS2 II", "HiBy R3 Pro II", "Hidizs AP80 Pro Max", "TempoTec Variations V1"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        oasis_device_choose(names[i]);
        assert(!strcmp(oasis_device()->device_name, names[i]) && oasis_device()->status_light == STATUS_LIGHT_PATTERN);
    }
    /* The setting (D54), as light_apply had it before. */
    for (int mode = 0; mode < LED_MODES; mode++)
        for (int dark = 0; dark < 2; dark++)
            assert(status_light_lit(mode, dark) == (mode == LED_ON || (mode == LED_OFF_DARK && !dark)));
    in_child(r1_guest);
    in_child(r1_alone);
    in_child(rs2ii);
    in_child(m1plus);
    in_child(none);
    clear();
    puts("status-light: all as they should be");
    return 0;
}
