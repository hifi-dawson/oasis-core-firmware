/* The charger's figures (src/charger.c, D464; src/mp2731_charge.c, D467) with Sonix's own axpcharge.c, against a made-up PMIC and a made-up
 * axp2101.ko that does with its two settings what HiBy's does, as read from the driver: what is taken from the cable
 * goes to REG16h, 100 switches charging off and anything else switches it on; the battery's current goes to REG62h.
 * Built and run by tools/asan-check.sh. The folder given stands in for /sys. Each case runs in a child of its own,
 * since both files keep what they found first. */
#include "charger.h"
#include "src/system/device/axpcharge.h"
#include "src/system/device/sysinfo.h"
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define CHECK(ok) \
    do { \
        if (!(ok)) { \
            printf("charger-test: line %d: %s (input %d, current %d, charging %d)\n", __LINE__, #ok, input(), current(), \
                   charging()); \
            _exit(1); \
        } \
    } while (0)

static char root[200];
static uint8_t regs[256];
static int bus_fd = -1;
static long long clock_ms = 100000;
static int driver_writes;
static bool refuse;
static long saved_current = -1;
static int cable_writes; /* to the MP2731's limit: at each its driver looks at the cable afresh, 6 s at 100 mA */

/* --- The driver's settings, and what they do ------------------------------------------------------------------- */
#define USB "/sys/class/power_supply/usb/"
#define INPUT USB "charge_control_limit_max"
#define CURRENT USB "constant_charge_current_max"
#define UDC "/sys/class/udc/13500000.otg_new/"
#define GADGET "/sys/kernel/config/usb_gadget/adb_demo/UDC"
#define TEMP "/sys/class/power_supply/axp_battery/temp"
/* The R3 Pro II's: its MP2731's cable limit in microamps, its temperature in whole degrees, and the gauge's two. */
#define CABLE "/sys/class/power_supply/mp2731-charger/input_current_limited"
#define STATUS "/sys/class/power_supply/mp2731-charger/status"
#define CELL_TEMP "/sys/class/power_supply/mp2731-charger/temp"
#define LEVEL "/sys/class/power_supply/battery/capacity"
#define VOLTAGE "/sys/class/power_supply/battery/voltage_now"

int __real_open(const char *path, int flags, ...);
int __real_ioctl(int fd, unsigned long request, ...);
int __real_close(int fd);
FILE *__real_fopen(const char *path, const char *mode);
int __real_fclose(FILE *f);

static void at(char *out, size_t size, const char *path) { snprintf(out, size, "%s%s", root, path); }
static void put(const char *path, const char *text) {
    char p[500];
    at(p, sizeof(p), path);
    for (char *s = p + strlen(root) + 1; (s = strchr(s, '/')); s++) {
        *s = 0;
        mkdir(p, 0755);
        *s = '/';
    }
    FILE *f = __real_fopen(p, "w");
    if (!f || fputs(text, f) < 0 || __real_fclose(f))
        abort();
}
static void put_number(const char *path, int v) {
    char text[32];
    snprintf(text, sizeof(text), "%d\n", v);
    put(path, text);
}
static void gone(const char *path) {
    char p[500];
    at(p, sizeof(p), path);
    unlink(p);
}
static int get(const char *path) {
    char p[500];
    int v = -1;
    at(p, sizeof(p), path);
    FILE *f = __real_fopen(p, "r");
    if (f) {
        if (fscanf(f, "%d", &v) != 1)
            v = -1;
        __real_fclose(f);
    }
    return v;
}
static int input(void) { return get(INPUT); }
static int current(void) { return get(CURRENT); }
static bool charging(void) { return regs[0x18] & 2; }
/* REG62h's code as mA. */
static int cell_ma(void) {
    int n = regs[0x62] & 0x1f;
    return n <= 8 ? n * 25 : 200 + (n - 8) * 100;
}
static void driver_input(int ma) {
    static const int steps[] = {100, 500, 900, 1000, 1500, 2000};
    uint8_t code = 0;
    if (!ma)
        ma = 2000;
    while (code < 5 && steps[code] < ma)
        code++;
    regs[0x16] = code;
    regs[0x18] = ma == 100 ? regs[0x18] & ~2 : regs[0x18] | 2;
}
static void driver_current(int ma) {
    if (ma > 2000)
        ma = 2000;
    regs[0x62] = (uint8_t)(ma <= 200 ? ma / 25 : 8 + (ma - 200) / 100);
}
/* A setting opened for writing: what was written reaches the PMIC at the close, as sysfs has it. */
static FILE *setting;
static bool setting_is_input;
FILE *__wrap_fopen(const char *path, const char *mode) {
    char p[500];
    if (!strncmp(path, "/sys/", 5)) { /* axpcharge.c's own readings; charger.c's have the root already */
        at(p, sizeof(p), path);
        path = p;
    }
    size_t n = strlen(root);
    bool is_input = !strncmp(path, root, n) && !strcmp(path + n, INPUT);
    bool is_current = !strncmp(path, root, n) && !strcmp(path + n, CURRENT);
    if (*mode == 'w' && !strncmp(path, root, n) && !strcmp(path + n, CABLE)) {
        if (refuse)
            return NULL;
        cable_writes++;
    }
    if (*mode == 'w' && (is_input || is_current)) {
        if (refuse)
            return NULL;
        setting_is_input = is_input;
        return setting = __real_fopen(path, mode);
    }
    return __real_fopen(path, mode);
}
int __wrap_fclose(FILE *f) {
    bool wrote = f == setting;
    int answer = __real_fclose(f);
    if (wrote) {
        setting = NULL;
        driver_writes++;
        if (setting_is_input)
            driver_input(input());
        else
            driver_current(current());
    }
    return answer;
}

/* --- The PMIC's bus ---------------------------------------------------------------------------------------------- */
int __wrap_open(const char *path, int flags, ...) {
    mode_t mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = (mode_t)va_arg(ap, int);
        va_end(ap);
    }
    if (!strcmp(path, "/dev/i2c-0"))
        return bus_fd = __real_open("/dev/null", O_RDWR);
    return __real_open(path, flags, mode);
}
int __wrap_close(int fd) {
    if (fd == bus_fd)
        bus_fd = -1;
    return __real_close(fd);
}
int __wrap_ioctl(int fd, unsigned long request, ...) {
    va_list ap;
    va_start(ap, request);
    void *arg = va_arg(ap, void *);
    va_end(ap);
    if (fd != bus_fd || fd < 0)
        return __real_ioctl(fd, request, arg);
    if (request == I2C_SMBUS) {
        struct i2c_smbus_ioctl_data *args = arg;
        if (args->read_write == I2C_SMBUS_READ)
            args->data->byte = regs[args->command];
        else
            regs[args->command] = args->data->byte;
    }
    return 0;
}
/* axpcharge.c's own clock, moved with the test's. */
int __wrap_clock_gettime(clockid_t id, struct timespec *t) {
    (void)id;
    t->tv_sec = clock_ms / 1000;
    t->tv_nsec = clock_ms % 1000 * 1000000;
    return 0;
}

/* --- What axpcharge.c needs of the rest of Sonix ------------------------------------------------------------------- */
static sysinfo_model_t model = {.name = "HiBy RS2 II", .pmic_charger = true};
const sysinfo_model_t *sysinfo_model(void) { return &model; }
long config_get_int(const char *section, const char *key, long fallback) {
    (void)section;
    return !strcmp(key, "axp_charge_current") && saved_current >= 0 ? saved_current : fallback;
}
bool config_get_bool(const char *section, const char *key, bool fallback) {
    (void)section, (void)key;
    return fallback;
}
void config_set_int(const char *section, const char *key, long value) {
    (void)section;
    if (!strcmp(key, "axp_charge_current"))
        saved_current = value;
}
bool config_save(void) { return true; }

/* --- The cases ----------------------------------------------------------------------------------------------------- */
static bool cable;
/* Seconds going by, a poll in each. */
static void run(int seconds) {
    while (seconds-- > 0) {
        clock_ms += 1000;
        charger_poll(cable, clock_ms);
    }
}
static void port(const char *state, const char *speed) {
    char text[64];
    snprintf(text, sizeof(text), "%s\n", state);
    put(UDC "state", text);
    snprintf(text, sizeof(text), "%s\n", speed);
    put(UDC "current_speed", text);
}
static void plug_charger(void) {
    cable = true;
    port("powered", "UNKNOWN");
}
static void plug_computer(void) {
    cable = true;
    port("configured", "high-speed");
}
static void unplug(void) {
    cable = false;
    port("not attached", "UNKNOWN");
}
/* As both players were read on 2026-12-23: 780 and 500, 700 mA in the PMIC, ADB's gadget bound; no cable yet. */
static void fresh(void) {
    regs[0x00] = 0x39;
    regs[0x01] = 0x32;
    regs[0x16] = 0x01;
    regs[0x18] = 0x0a;
    regs[0x62] = 0x0d;
    regs[0x64] = 0x05;
    put_number(CURRENT, 780);
    put_number(INPUT, 500);
    put(GADGET, "13500000.otg_new\n");
    put_number(TEMP, 285);
    put_number("/sys/class/power_supply/battery/voltage_now", 3900000);
    unplug();
}
static void rs2ii(void) {
    fresh();
    charger_setup(root, 2000, true, false, NULL);
    charger_switches(false, false);
}
static void r1(void) {
    fresh();
    charger_setup(root, 1000, false, false, NULL);
    charger_switches(false, false);
}
static void ap80(void) {
    fresh();
    charger_setup(root, 1000, false, false, NULL);
    charger_switches(false, false);
}

static void wall_charger_rs2ii(void) {
    rs2ii();
    plug_charger();
    run(20);
    CHECK(input() == 2000 && current() == 2000 && charging());
}
static void wall_charger_r1(void) {
    r1();
    plug_charger();
    run(20);
    CHECK(input() == 2000 && current() == 1000 && charging());
}
static void not_raised_at_once(void) {
    rs2ii();
    plug_charger();
    run(5); /* the first of them sees the cable */
    CHECK(input() == 500 && current() == 500);
    run(1);
    CHECK(input() == 2000 && current() == 2000);
}
static void computer_stays_at_500(void) {
    rs2ii();
    plug_computer();
    run(60);
    CHECK(input() == 500 && current() == 500 && cell_ma() == 500 && charging());
}
static void computer_slow_to_show(void) {
    rs2ii();
    plug_charger();
    run(20);
    CHECK(input() == 2000);
    port("addressed", "high-speed");
    run(1);
    CHECK(input() == 500 && current() == 500 && cell_ma() == 500);
}
static void computer_remembered_until_unplugged(void) {
    rs2ii();
    plug_computer();
    run(3);
    port("powered", "UNKNOWN"); /* asleep, or the gadget taken off and put back for DAC mode */
    run(60);
    CHECK(input() == 500 && current() == 500);
    unplug();
    run(2);
    plug_charger();
    run(20);
    CHECK(input() == 2000 && current() == 2000);
}
static void suspended_computer(void) {
    rs2ii();
    cable = true;
    port("suspended", "high-speed");
    run(20);
    CHECK(input() == 500);
}
static void nothing_to_ask_the_port_with(void) {
    rs2ii();
    put(GADGET, "\n");
    plug_charger();
    run(60);
    CHECK(input() == 500 && current() == 500);
    /* Bound late, as ADB is while the charging screen is up: counted from then. */
    put(GADGET, "13500000.otg_new\n");
    run(5);
    CHECK(input() == 500);
    run(10);
    CHECK(input() == 2000);
}
static void unplugged_goes_back(void) {
    rs2ii();
    plug_charger();
    run(20);
    unplug();
    run(1);
    CHECK(input() == 500 && current() == 500);
}
static void warm_battery(void) {
    rs2ii();
    plug_charger();
    put_number(TEMP, 399);
    run(20);
    CHECK(input() == 2000 && current() == 2000);
    put_number(TEMP, 400);
    run(1);
    CHECK(input() == 1000 && current() == 1000 && charging());
    put_number(TEMP, 399); /* back at once, as HiBy's app has no margin */
    run(1);
    CHECK(input() == 2000 && current() == 2000);
    put_number(TEMP, 409);
    run(1);
    CHECK(input() == 1000 && current() == 1000);
    put_number(TEMP, 380);
    run(1);
    CHECK(input() == 2000 && current() == 2000);
}
/* HiBy's app lowers only what is over 1000 there: the 500 mA switch's battery current stays, and the cable's figure. */
static void warm_with_the_500_switch(void) {
    rs2ii();
    charger_switches(false, true);
    plug_charger();
    put_number(TEMP, 420);
    run(20);
    CHECK(input() == 2000 && current() == 500 && charging());
}
static void warm_on_a_computer(void) {
    rs2ii();
    plug_computer();
    put_number(TEMP, 450);
    run(20);
    CHECK(input() == 500 && current() == 500 && charging());
}
static void hot_battery(void) {
    rs2ii();
    plug_charger();
    run(20);
    put_number(TEMP, 500);
    run(1);
    CHECK(input() == 100 && current() == 0 && cell_ma() == 0 && !charging());
    run(30); /* Sonix's tick switches charging on every 5 s with its limit off */
    CHECK(!charging() && current() == 0);
    put_number(TEMP, 499);
    run(1);
    CHECK(input() == 1000 && current() == 1000 && charging());
    put_number(TEMP, 500);
    run(1);
    CHECK(!charging());
    put_number(TEMP, 399);
    run(1);
    CHECK(input() == 2000 && current() == 2000 && charging());
}
static void hot_on_a_computer(void) {
    rs2ii();
    plug_computer();
    put_number(TEMP, 510);
    run(10);
    CHECK(!charging());
    put_number(TEMP, 450);
    run(1);
    CHECK(charging() && input() == 500 && current() == 500);
}
/* As HiBy's app: the last one read, and 25 degrees where none has been. -20 to 65 is what it takes for a reading. */
static void temperature_unread(void) {
    rs2ii();
    gone(TEMP);
    plug_charger();
    run(20);
    CHECK(input() == 2000 && current() == 2000 && charging());
    put_number(TEMP, 420);
    run(1);
    CHECK(input() == 1000);
    put_number(TEMP, 651);
    run(10);
    CHECK(input() == 1000 && charging());
    gone(TEMP);
    run(10);
    CHECK(input() == 1000 && charging());
    put_number(TEMP, 300);
    run(1);
    put_number(TEMP, -201);
    run(10);
    CHECK(input() == 2000);
}
static void temperature_not_asked(void) {
    ap80();
    put_number(TEMP, 600);
    plug_charger();
    run(20);
    CHECK(input() == 2000 && current() == 1000 && charging());
}
static void temperature_not_asked_r1(void) {
    r1();
    put_number(TEMP, 600);
    plug_charger();
    run(20);
    CHECK(input() == 2000 && current() == 1000 && charging());
}
static void slow_switch(void) {
    rs2ii();
    charger_switches(false, true);
    plug_charger();
    run(20);
    CHECK(input() == 2000 && current() == 500 && cell_ma() == 500);
    charger_switches(false, false);
    run(1);
    CHECK(current() == 2000 && cell_ma() == 2000);
    charger_switches(false, true);
    run(1);
    CHECK(current() == 500 && cell_ma() == 500);
}
static void old_saved_current(void) {
    saved_current = 13; /* 700 mA, kept by an earlier version's 500 mA switch */
    rs2ii();
    plug_computer();
    run(30);
    CHECK(current() == 500 && cell_ma() == 500);
}
static void limit_kept(void) {
    rs2ii();
    put_number("/sys/class/power_supply/battery/voltage_now", 4336000);
    charger_switches(true, false);
    CHECK(!charging());
    plug_charger();
    for (int i = 0; i < 20; i++) {
        run(1);
        CHECK(!charging());
    }
    CHECK(input() == 2000);
}
static void driver_forgets(void) {
    rs2ii();
    plug_charger();
    run(20);
    put_number(CURRENT, 780);
    driver_current(780);
    run(5);
    CHECK(current() == 2000 && cell_ma() == 2000);
}
static void written_only_when_different(void) {
    rs2ii();
    plug_charger();
    run(20);
    int before = driver_writes;
    run(120);
    CHECK(driver_writes == before);
}
static void refused_is_tried_again(void) {
    rs2ii();
    refuse = true;
    plug_charger();
    run(20);
    CHECK(input() == 500);
    refuse = false;
    run(5);
    CHECK(input() == 2000 && current() == 2000);
}
static void other_players_left_alone(void) {
    fresh();
    charger_setup(root, 0, false, false, NULL);
    charger_switches(true, true);
    plug_charger();
    run(30);
    CHECK(driver_writes == 0 && input() == 500 && current() == 780);
    CHECK((regs[0x64] & 7) == 3 && cell_ma() == 500); /* Sonix's two switches as before */
}
static int restores;
static bool restore(const char *path, const char *value) {
    size_t n = strlen(root);
    if ((!strcmp(path + n, INPUT) && !strcmp(value, "500\n")) || (!strcmp(path + n, CURRENT) && !strcmp(value, "780\n")))
        restores++;
    return true;
}
static void given_back_at_the_end(void) {
    fresh();
    charger_setup(root, 2000, true, false, restore);
    charger_switches(false, false);
    CHECK(restores == 2);
}

/* --- Charging held while the player is a USB DAC (D513) ------------------------------------------------------------ */
/* As HiBy's app with its "USB current limited" on: 100 from the cable, which the driver takes as no charging, and 0
 * into the battery. */
static void dac_hold_on_a_computer(void) {
    rs2ii();
    plug_computer();
    run(10);
    CHECK(charger_can_hold() && !charger_holding() && charging());
    charger_dac_hold(true);
    run(1);
    CHECK(input() == 100 && current() == 0 && cell_ma() == 0 && !charging() && charger_holding());
    run(30); /* Sonix's tick switches charging on every 5 s with its limit off */
    CHECK(input() == 100 && current() == 0 && !charging() && charger_holding());
    charger_dac_hold(false);
    run(1);
    CHECK(input() == 500 && current() == 500 && charging() && !charger_holding());
}
static void dac_hold_r1(void) {
    r1();
    plug_computer();
    run(10);
    charger_dac_hold(true);
    run(1);
    CHECK(input() == 100 && current() == 0 && !charging() && charger_holding());
    charger_dac_hold(false);
    run(1);
    CHECK(input() == 500 && current() == 500 && charging() && !charger_holding());
}
/* A cable is a phone's or a computer's until it has shown itself a wall charger's. */
static void dac_hold_cable_not_known(void) {
    rs2ii();
    charger_dac_hold(true);
    plug_charger();
    run(1);
    CHECK(input() == 100 && current() == 0 && !charging() && charger_holding());
    run(20);
    CHECK(input() == 2000 && current() == 2000 && charging() && !charger_holding());
}
static void dac_hold_wall_charger(void) {
    rs2ii();
    plug_charger();
    run(20);
    int before = driver_writes;
    charger_dac_hold(true);
    run(20);
    CHECK(input() == 2000 && current() == 2000 && charging() && !charger_holding() && driver_writes == before);
}
static void dac_hold_unplugged(void) {
    rs2ii();
    plug_computer();
    charger_dac_hold(true);
    run(5);
    CHECK(!charging() && charger_holding());
    unplug();
    run(1);
    CHECK(input() == 500 && current() == 500 && charging() && !charger_holding());
    plug_computer();
    run(1);
    CHECK(input() == 100 && current() == 0 && !charging() && charger_holding());
}
/* The 80 % limit's own stop is there again once DAC mode's has gone, the driver having switched charging on. */
static void dac_hold_keeps_the_limit(void) {
    rs2ii();
    put_number("/sys/class/power_supply/battery/voltage_now", 4336000);
    charger_switches(true, false);
    plug_computer();
    run(5);
    CHECK(!charging());
    charger_dac_hold(true);
    run(2);
    CHECK(input() == 100 && current() == 0 && !charging());
    charger_dac_hold(false);
    for (int i = 0; i < 10; i++) {
        run(1);
        CHECK(!charging());
    }
    CHECK(input() == 500 && current() == 500);
}
/* Under the limit's voltage charging comes back, the limit still on. */
static void dac_hold_under_the_limit(void) {
    rs2ii();
    charger_switches(true, false);
    plug_computer();
    run(5);
    CHECK(charging());
    charger_dac_hold(true);
    run(12);
    CHECK(!charging());
    charger_dac_hold(false);
    run(1);
    CHECK(charging() && input() == 500 && current() == 500);
}
/* Two reasons to hold: the end of one leaves the other's. */
static void dac_hold_and_heat(void) {
    rs2ii();
    plug_computer();
    put_number(TEMP, 510);
    charger_dac_hold(true);
    run(3);
    CHECK(!charging() && charger_holding());
    charger_dac_hold(false);
    run(3);
    CHECK(!charging() && charger_holding() && input() == 100);
    charger_dac_hold(true);
    put_number(TEMP, 450);
    run(3);
    CHECK(!charging() && charger_holding() && input() == 100);
    charger_dac_hold(false);
    run(1);
    CHECK(charging() && !charger_holding() && input() == 500 && current() == 500);
}
/* On its own battery while the charge is held, with the cable in: the low battery is told, and an empty one ends it. */
static void held_is_on_battery(void) {
    rs2ii();
    CHECK(charger_on_battery(false, false) && !charger_on_battery(true, false) && !charger_on_battery(false, true));
    plug_computer();
    run(3);
    CHECK(charging() && !charger_on_battery(true, true));
    charger_dac_hold(true);
    run(1);
    CHECK(!charging() && charger_holding() && charger_on_battery(true, true));
    charger_dac_hold(false);
    run(1);
    CHECK(charging() && !charger_on_battery(true, true));
    put_number(TEMP, 510); /* and at the stop for heat, where nothing goes in either */
    run(3);
    CHECK(!charging() && charger_holding() && charger_on_battery(true, true));
    unplug();
    run(1);
    CHECK(!charger_holding() && charger_on_battery(false, false));
}
static void dac_hold_with_the_500_switch(void) {
    rs2ii();
    charger_switches(false, true);
    plug_computer();
    charger_dac_hold(true);
    run(5);
    CHECK(!charging() && current() == 0);
    charger_switches(false, false); /* a switch of the Power page's moved while it holds */
    run(2);
    CHECK(!charging() && input() == 100 && current() == 0);
    charger_dac_hold(false);
    run(1);
    CHECK(charging() && input() == 500 && current() == 500);
}
static void dac_hold_unmanaged(void) {
    fresh();
    charger_setup(root, 0, false, false, NULL);
    charger_switches(false, false);
    CHECK(!charger_can_hold());
    plug_computer();
    charger_dac_hold(true);
    run(10);
    CHECK(driver_writes == 0 && input() == 500 && current() == 780 && !charger_holding());
}
/* The heat's stop is a hold too: a cable in, and nothing going in. */
static void heat_stop_holds(void) {
    rs2ii();
    plug_charger();
    run(20);
    CHECK(!charger_holding());
    put_number(TEMP, 500);
    run(1);
    CHECK(charger_holding());
    unplug();
    run(1);
    CHECK(!charger_holding());
}

/* --- The R3 Pro II, as HiBy's 1.6 charges it (D467) ---------------------------------------------------------------- */
#define CHECK_CABLE(ok) \
    do { \
        if (!(ok)) { \
            printf("charger-test: line %d: %s (from the cable %d, writes %d)\n", __LINE__, #ok, from_cable(), cable_writes); \
            _exit(1); \
        } \
    } while (0)
static int from_cable(void) { return get(CABLE); }
/* The app works in single precision: a few microamps either way are the same figure. */
static bool about(int want) { return abs(from_cable() - want) <= 5; }
static bool kept;
static bool keep_for_the_end(const char *path, const char *value) {
    kept = !strcmp(path + strlen(root), CABLE) && !strcmp(value, "2000000\n");
    return true;
}
static void battery(int percent, int degrees) {
    put_number(LEVEL, percent);
    put_number(CELL_TEMP, degrees);
}
static void r3p2_with(bool (*restorer)(const char *path, const char *value)) {
    fresh();
    model.name = "HiBy R3 Pro II";
    model.pmic_charger = false;
    put_number(CABLE, 2000000); /* mp2731.sh's */
    put(STATUS, "Discharging\n");
    battery(30, 300); /* the driver's answer for the temperature when not charging */
    put_number(VOLTAGE, 3800000);
    charger_setup(root, 0, false, true, restorer);
}
static void r3p2(void) { r3p2_with(keep_for_the_end); }
/* On a wall charger or a computer long enough to be known, at this level and temperature. */
static void r3p2_charging(bool wall, int percent, int degrees) {
    r3p2();
    if (wall)
        plug_charger();
    else
        plug_computer();
    put(STATUS, "Charging\n");
    battery(percent, degrees);
    run(12);
}
static void level_low(void) {
    r3p2_charging(true, 49, 25);
    CHECK_CABLE(from_cable() == 1732500);
}
static void level_middle(void) {
    r3p2_charging(true, 50, 25);
    CHECK_CABLE(from_cable() == 1417500);
    battery(79, 25);
    run(4);
    CHECK_CABLE(from_cable() == 1417500);
}
static void level_high(void) {
    r3p2_charging(true, 80, 25);
    CHECK_CABLE(from_cable() == 1050000);
    battery(78, 25); /* HiBy's own margin: left under 78 */
    run(10);
    CHECK_CABLE(from_cable() == 1050000);
    battery(77, 25);
    run(4);
    CHECK_CABLE(from_cable() == 1417500);
    battery(79, 25);
    run(10);
    CHECK_CABLE(from_cable() == 1417500);
}
static void level_unplugged(void) {
    r3p2();
    run(3);
    CHECK_CABLE(from_cable() == 10000);
    plug_charger();
    put(STATUS, "Charging\n");
    battery(30, 25);
    run(12);
    CHECK_CABLE(from_cable() == 1732500);
    unplug();
    put(STATUS, "Discharging\n");
    battery(30, 300);
    run(1);
    CHECK_CABLE(from_cable() == 10000);
}
/* 10 mA with no cable is written only where the guardian will put 2 A back: left there, the next charge would crawl. */
static void level_with_no_guardian(void) {
    r3p2_with(NULL);
    run(10);
    CHECK_CABLE(from_cable() == 2000000 && cable_writes == 0);
    plug_charger();
    put(STATUS, "Charging\n");
    battery(30, 25);
    run(12);
    CHECK_CABLE(from_cable() == 1732500);
    unplug();
    run(5);
    CHECK_CABLE(from_cable() == 2000000);
}
static void level_put_back_at_the_end(void) {
    r3p2();
    CHECK_CABLE(kept);
}
/* 500 until the cable is known, and three writes in all: none, 500, the figure. */
static void level_cable_not_yet_known(void) {
    r3p2();
    run(2);
    plug_charger();
    put(STATUS, "Charging\n");
    battery(30, 25);
    run(1);
    CHECK_CABLE(from_cable() == 500000);
    run(4);
    CHECK_CABLE(from_cable() == 500000);
    run(7);
    CHECK_CABLE(from_cable() == 1732500 && cable_writes == 3);
}
/* Never over 500 on a computer, where 1.6 itself goes to 1.4 A or 1.05 as the level passes 50 and 80 %. */
static void level_on_a_computer(void) {
    r3p2_charging(false, 40, 25);
    for (int percent = 40; percent < 95; percent++) {
        battery(percent, 25);
        run(4);
        CHECK_CABLE(from_cable() == 500000);
    }
}
static void level_computer_slow_to_show(void) {
    r3p2_charging(true, 30, 25);
    CHECK_CABLE(from_cable() == 1732500);
    port("addressed", "high-speed");
    run(1);
    CHECK_CABLE(from_cable() == 500000);
}
static void level_hot_on_a_computer(void) {
    r3p2_charging(false, 85, 50); /* 1.0 A, 0.3 of it for the heat, half of that from 81 %, and 5 % over */
    CHECK_CABLE(about(157500));
    battery(85, 55);
    run(4);
    CHECK_CABLE(from_cable() == 0);
}
static void level_heat(void) {
    static const struct {
        int degrees, want;
    } steps[] = {
        {43, 1732500}, {44, 1543080}, {43, 1543080}, {42, 1543080}, {41, 1732500}, {45, 1332660}, {46, 1122240},
        {47, 911820},  {48, 701400},  {49, 526050},  {54, 526050},  {55, 0},       {54, 526050},  {44, 1543080},
    };
    r3p2_charging(true, 30, 25);
    for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); i++) {
        battery(30, steps[i].degrees);
        run(4);
        if (!about(steps[i].want))
            printf("charger-test: %d degrees, step %d, not %d\n", steps[i].degrees, (int)i, steps[i].want);
        CHECK_CABLE(about(steps[i].want));
    }
}
static void level_heat_halved_when_high(void) {
    r3p2_charging(true, 80, 44);
    CHECK_CABLE(about(924000));
    battery(81, 44);
    run(4);
    CHECK_CABLE(about(462000));
}
static void level_cold(void) {
    r3p2_charging(true, 30, 10);
    CHECK_CABLE(from_cable() == 1732500);
    battery(30, 9);
    run(4);
    CHECK_CABLE(about(1017030));
    battery(30, -5);
    run(4);
    CHECK_CABLE(about(526050));
    battery(30, -20);
    run(4);
    CHECK_CABLE(about(526050));
}
static void level_cold_and_high(void) {
    r3p2_charging(true, 90, -10);
    CHECK_CABLE(about(315000));
}
/* From 4.35 V to under 4.20 V the limit is left as it is, at a wall charger's 2 A where nothing was set yet. */
static void level_near_the_top_voltage(void) {
    r3p2_charging(true, 85, 25);
    put_number(VOLTAGE, 4350000);
    battery(60, 25);
    run(10);
    CHECK_CABLE(from_cable() == 1050000);
    put_number(VOLTAGE, 4200000);
    run(10);
    CHECK_CABLE(from_cable() == 1050000);
    put_number(VOLTAGE, 4199000);
    run(4);
    CHECK_CABLE(from_cable() == 1417500);
}
static void level_plugged_in_near_the_top(void) {
    r3p2();
    put_number(VOLTAGE, 4360000);
    plug_charger();
    put(STATUS, "Charging\n");
    battery(95, 25);
    run(12);
    CHECK_CABLE(from_cable() == 2000000);
    battery(95, 55); /* the heat is looked at first */
    run(4);
    CHECK_CABLE(from_cable() == 0);
}
/* Under 100 mA of change is not written. */
static void level_small_changes(void) {
    r3p2_charging(true, 85, 9);
    CHECK_CABLE(about(609000));
    int before = cable_writes;
    battery(85, 5); /* 525,000 */
    run(10);
    CHECK_CABLE(about(609000) && cable_writes == before);
    battery(85, 4); /* 504,000 */
    run(4);
    CHECK_CABLE(about(504000) && cable_writes == before + 1);
}
static void level_every_three_seconds(void) {
    r3p2_charging(true, 30, 25);
    int before = cable_writes, waited = 0;
    run(120);
    CHECK_CABLE(cable_writes == before);
    for (battery(60, 25); from_cable() != 1417500 && waited < 9; waited++)
        run(1);
    CHECK_CABLE(waited <= 3);
}
/* When the driver no longer says Charging, the last figure stays and the heat is not read. The next charge starts
 * afresh, with nothing remembered of the 80 % step. (Held at the 80 % limit the chip goes on saying Charging.) */
static void level_not_charging(void) {
    r3p2_charging(true, 80, 25);
    int before = cable_writes;
    put(STATUS, "Not charging\n");
    battery(80, 300);
    run(60);
    CHECK_CABLE(from_cable() == 1050000 && cable_writes == before);
    put(STATUS, "Charging\n");
    battery(78, 25);
    run(4);
    CHECK_CABLE(from_cable() == 1417500);
}
/* A wall charger and a battery that takes nothing from the start: the charger's own 2 A. */
static void level_never_charging(void) {
    r3p2();
    plug_charger();
    put(STATUS, "Not charging\n");
    battery(80, 300);
    run(12);
    CHECK_CABLE(from_cable() == 2000000);
}
/* At 100 % 1.6 no longer looks, whatever the driver says. */
static void level_full(void) {
    r3p2_charging(true, 99, 25);
    CHECK_CABLE(from_cable() == 1050000);
    int before = cable_writes;
    battery(100, 56);
    run(20);
    CHECK_CABLE(from_cable() == 1050000 && cable_writes == before);
}
static void level_unreadable(void) {
    r3p2_charging(true, 30, 25);
    gone(VOLTAGE);
    run(4);
    CHECK_CABLE(from_cable() == 0);
    put_number(VOLTAGE, 3800000);
    run(4);
    CHECK_CABLE(from_cable() == 1732500);
}
static void level_temperature_unread(void) {
    r3p2_charging(true, 30, 44);
    CHECK_CABLE(about(1543080));
    gone(CELL_TEMP);
    run(10);
    CHECK_CABLE(about(1543080));
}
static void level_driver_starts_again(void) {
    r3p2_charging(true, 30, 25);
    put_number(CABLE, 2000000);
    run(4);
    CHECK_CABLE(from_cable() == 1732500);
}
static void level_refused(void) {
    r3p2();
    refuse = true;
    plug_charger();
    put(STATUS, "Charging\n");
    battery(30, 25);
    run(12);
    CHECK_CABLE(from_cable() == 2000000);
    refuse = false;
    run(6);
    CHECK_CABLE(from_cable() == 1732500);
    refuse = true;
    battery(60, 25);
    run(6);
    CHECK_CABLE(from_cable() == 1732500);
    refuse = false;
    run(4);
    CHECK_CABLE(from_cable() == 1417500);
}
static void level_only_where_asked(void) {
    r3p2();
    charger_setup(root, 0, false, false, NULL);
    cable_writes = 0;
    plug_charger();
    put(STATUS, "Charging\n");
    battery(30, 25);
    run(20);
    CHECK_CABLE(cable_writes == 0);
}
static void level_no_such_file(void) {
    fresh();
    gone(CABLE);
    charger_setup(root, 0, false, true, keep_for_the_end);
    plug_charger();
    run(20);
    CHECK_CABLE(from_cable() == -1 && !kept);
}
/* DAC mode's hold (D513): HiBy's own 10,000 for it, the battery's steps left until it is over. */
static void level_dac_hold(void) {
    r3p2_charging(false, 30, 25);
    CHECK_CABLE(from_cable() == 500000 && charger_can_hold() && !charger_holding());
    charger_dac_hold(true);
    run(1);
    CHECK_CABLE(from_cable() == 10000 && charger_holding());
    int writes = cable_writes;
    for (int percent = 30; percent < 90; percent += 10) {
        battery(percent, 25);
        run(6);
    }
    CHECK_CABLE(from_cable() == 10000 && cable_writes == writes && charger_holding());
    battery(30, 25);
    charger_dac_hold(false);
    run(1);
    CHECK_CABLE(from_cable() == 500000 && !charger_holding() && cable_writes == writes + 1);
}
static void level_dac_hold_cable_not_known(void) {
    r3p2();
    charger_dac_hold(true);
    plug_charger();
    put(STATUS, "Charging\n");
    battery(30, 25);
    run(1);
    CHECK_CABLE(from_cable() == 10000 && charger_holding());
    run(11);
    CHECK_CABLE(from_cable() == 1732500 && !charger_holding());
}
static void level_dac_hold_wall_charger(void) {
    r3p2_charging(true, 30, 25);
    int writes = cable_writes;
    charger_dac_hold(true);
    run(10);
    CHECK_CABLE(from_cable() == 1732500 && !charger_holding() && cable_writes == writes);
}
static void level_dac_hold_unplugged(void) {
    r3p2_charging(false, 30, 25);
    charger_dac_hold(true);
    run(2);
    unplug();
    put(STATUS, "Discharging\n");
    run(1);
    CHECK_CABLE(from_cable() == 10000 && !charger_holding());
}
static void level_held_is_on_battery(void) {
    r3p2_charging(false, 30, 25);
    CHECK_CABLE(!charger_on_battery(true, true));
    charger_dac_hold(true);
    run(1);
    CHECK_CABLE(charger_holding() && charger_on_battery(true, true));
    charger_dac_hold(false);
    run(1);
    CHECK_CABLE(!charger_holding() && !charger_on_battery(true, true) && charger_on_battery(false, false));
}
/* With no guardian to put the driver's 2 A back, 10,000 is never left there: no hold, and no switch for it. */
static void level_dac_hold_no_guardian(void) {
    r3p2_with(NULL);
    CHECK_CABLE(!charger_can_hold());
    plug_computer();
    charger_dac_hold(true);
    run(10);
    CHECK_CABLE(from_cable() == 500000 && !charger_holding());
}

int main(int argc, char **argv) {
    static const struct {
        const char *name;
        void (*run)(void);
    } cases[] = {
        {"a wall charger, RS2 II", wall_charger_rs2ii},
        {"a wall charger, R1", wall_charger_r1},
        {"not raised at once", not_raised_at_once},
        {"a computer stays at 500", computer_stays_at_500},
        {"a computer slow to show", computer_slow_to_show},
        {"a computer remembered until unplugged", computer_remembered_until_unplugged},
        {"a suspended computer", suspended_computer},
        {"no gadget to ask the port with", nothing_to_ask_the_port_with},
        {"unplugged goes back", unplugged_goes_back},
        {"a warm battery", warm_battery},
        {"warm with the 500 mA switch", warm_with_the_500_switch},
        {"warm on a computer", warm_on_a_computer},
        {"a hot battery", hot_battery},
        {"hot on a computer", hot_on_a_computer},
        {"the temperature unread", temperature_unread},
        {"the temperature not asked", temperature_not_asked},
        {"the temperature not asked, R1", temperature_not_asked_r1},
        {"the 500 mA switch", slow_switch},
        {"an old saved current", old_saved_current},
        {"the limit kept", limit_kept},
        {"the driver forgets", driver_forgets},
        {"written only when different", written_only_when_different},
        {"a refused write tried again", refused_is_tried_again},
        {"other players left alone", other_players_left_alone},
        {"given back at the end", given_back_at_the_end},
        {"DAC mode's hold, a computer", dac_hold_on_a_computer},
        {"DAC mode's hold, R1", dac_hold_r1},
        {"DAC mode's hold, a cable not yet known", dac_hold_cable_not_known},
        {"DAC mode's hold, a wall charger", dac_hold_wall_charger},
        {"DAC mode's hold, unplugged", dac_hold_unplugged},
        {"DAC mode's hold keeps the limit", dac_hold_keeps_the_limit},
        {"DAC mode's hold under the limit", dac_hold_under_the_limit},
        {"DAC mode's hold and the heat", dac_hold_and_heat},
        {"held is on its own battery", held_is_on_battery},
        {"DAC mode's hold with the 500 mA switch", dac_hold_with_the_500_switch},
        {"DAC mode's hold, other players", dac_hold_unmanaged},
        {"the heat's stop holds", heat_stop_holds},
        {"R3 Pro II: under 50 %", level_low},
        {"R3 Pro II: 50 to 79 %", level_middle},
        {"R3 Pro II: from 80 %", level_high},
        {"R3 Pro II: no cable", level_unplugged},
        {"R3 Pro II: no guardian", level_with_no_guardian},
        {"R3 Pro II: put back at the end", level_put_back_at_the_end},
        {"R3 Pro II: a cable not yet known", level_cable_not_yet_known},
        {"R3 Pro II: a computer", level_on_a_computer},
        {"R3 Pro II: a computer slow to show", level_computer_slow_to_show},
        {"R3 Pro II: hot on a computer", level_hot_on_a_computer},
        {"R3 Pro II: the heat's steps", level_heat},
        {"R3 Pro II: heat from 81 %", level_heat_halved_when_high},
        {"R3 Pro II: cold", level_cold},
        {"R3 Pro II: cold and high", level_cold_and_high},
        {"R3 Pro II: near the top voltage", level_near_the_top_voltage},
        {"R3 Pro II: plugged in near the top", level_plugged_in_near_the_top},
        {"R3 Pro II: small changes", level_small_changes},
        {"R3 Pro II: every three seconds", level_every_three_seconds},
        {"R3 Pro II: not charging", level_not_charging},
        {"R3 Pro II: never charging", level_never_charging},
        {"R3 Pro II: full", level_full},
        {"R3 Pro II: unreadable", level_unreadable},
        {"R3 Pro II: the temperature unread", level_temperature_unread},
        {"R3 Pro II: the driver starts again", level_driver_starts_again},
        {"R3 Pro II: a refused write", level_refused},
        {"R3 Pro II: only where asked", level_only_where_asked},
        {"R3 Pro II: no such file", level_no_such_file},
        {"R3 Pro II: DAC mode's hold", level_dac_hold},
        {"R3 Pro II: held is on its own battery", level_held_is_on_battery},
        {"R3 Pro II: DAC mode, a cable not yet known", level_dac_hold_cable_not_known},
        {"R3 Pro II: DAC mode, a wall charger", level_dac_hold_wall_charger},
        {"R3 Pro II: DAC mode, unplugged", level_dac_hold_unplugged},
        {"R3 Pro II: DAC mode, no guardian", level_dac_hold_no_guardian},
    };
    if (argc != 2)
        return 2;
    snprintf(root, sizeof(root), "%s", argv[1]);
    mkdir(root, 0755);
    setvbuf(stdout, NULL, _IONBF, 0);
    int n = (int)(sizeof(cases) / sizeof(cases[0])), failed = 0;
    for (int i = 0; i < n; i++) {
        pid_t child = fork();
        if (!child) {
            cases[i].run();
            _exit(0);
        }
        int status;
        if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status)) {
            printf("charger-test: %s FAILED\n", cases[i].name);
            failed++;
        }
    }
    if (failed)
        printf("charger-test: %d of %d failed\n", failed, n);
    else
        printf("OASIS_CHARGER_TEST_OK %d cases\n", n);
    return failed != 0;
}
