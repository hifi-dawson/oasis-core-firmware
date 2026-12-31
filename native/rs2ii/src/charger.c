/* The charger's own figures on the players HiBy's axp2101.ko charges. See charger.h. */
#include "charger.h"
#include "mp2731_charge.h"
#include "src/system/device/axpcharge.h"
#include "usb_release.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define SUPPLY "/sys/class/power_supply/"
#define EVERY_MS 1000    /* how often the cable and the temperature are looked at */
#define RECHECK_MS 5000  /* how often the driver's settings are read again, and a refused one tried again */
#define USB_MA 500       /* a computer's port, and until the cable shows what it is */
#define WALL_INPUT_MA 2000
#define WARM_MA 1000
#define STOP_INPUT_MA 100 /* what the driver takes as "no charging" (it clears REG18h bit 1) */
/* Tenths of a degree: HiBy's own steps, with no margin, and what its app takes for a reading. */
#define WARM_FROM 400
#define HOT_FROM 500
#define HEAT_MIN (-200)
#define HEAT_MAX 650
#define HEAT_UNREAD 250
#define HEAT_SAID_MS 60000 /* the log's lines for a battery going back and forth over a step */
#define AXP_REG_CHARGE 0x18
#define AXP_CHARGE_ON 0x02u

static char input_path[300], current_path[300], temp_path[300], udc_dir[300], gadget_dir[300];
static bool managed, by_level, by_heat, limit, slow;
static int wall_ma;

static bool computer;          /* one was seen since the cable went in */
static long long bound_since;  /* since when a gadget has been bound with the cable in, 0 for not */
static int last_heat = HEAT_UNREAD; /* the last temperature read */
static enum { COOL, WARM, HOT } heat;
static int want_input = USB_MA, want_current = USB_MA;
static bool stopped;                    /* charging switched off, for the heat or for DAC mode (D513) */
static bool dac_hold;                   /* DAC mode is on, and is not to charge */
static bool was_wall;
static int set_limit = -1, set_cap = -1; /* what axpcharge.c was last given */
static long long polled_at, checked_at, said_at;
static bool refusal_said;

static bool read_line(const char *path, char *out, size_t size) {
    FILE *f = fopen(path, "r");
    out[0] = 0;
    if (!f)
        return false;
    bool ok = fgets(out, (int)size, f) != NULL;
    fclose(f);
    out[strcspn(out, "\r\n")] = 0;
    return ok;
}
static bool read_int(const char *path, int *out) {
    char text[32];
    return read_line(path, text, sizeof(text)) && sscanf(text, "%d", out) == 1;
}
static bool write_int(const char *path, int v) {
    FILE *f = fopen(path, "w");
    if (!f)
        return false;
    bool ok = fprintf(f, "%d\n", v) > 0;
    return !fclose(f) && ok; /* a sysfs write's answer comes at the close */
}

/* A gadget on the controller: without one no computer can be told from a charger. */
static bool gadget_bound(void) {
    DIR *d = opendir(gadget_dir);
    struct dirent *e;
    bool bound = false;
    while (d && !bound && (e = readdir(d))) {
        char path[600], udc[64];
        if (e->d_name[0] == '.')
            continue;
        snprintf(path, sizeof(path), "%s/%s/UDC", gadget_dir, e->d_name);
        bound = read_line(path, udc, sizeof(udc)) && udc[0];
    }
    if (d)
        closedir(d);
    return bound;
}
static bool computer_seen(void) {
    DIR *d = opendir(udc_dir);
    struct dirent *e;
    bool seen = false;
    while (d && !seen && (e = readdir(d))) {
        char path[600], state[32], speed[32];
        if (e->d_name[0] == '.')
            continue;
        snprintf(path, sizeof(path), "%s/%s/state", udc_dir, e->d_name);
        if (!read_line(path, state, sizeof(state)))
            continue;
        snprintf(path, sizeof(path), "%s/%s/current_speed", udc_dir, e->d_name);
        seen = usb_state_is_computer(state, read_line(path, speed, sizeof(speed)) ? speed : NULL);
    }
    if (d)
        closedir(d);
    return seen;
}
/* The battery's step. A temperature that can't be read is the last one that could, and 25 degrees before any, as in
 * HiBy's app. */
static void read_heat(void) {
    int t;
    if (!by_heat)
        return;
    if (read_int(temp_path, &t) && t >= HEAT_MIN && t <= HEAT_MAX)
        last_heat = t;
    heat = last_heat >= HOT_FROM ? HOT : last_heat >= WARM_FROM ? WARM : COOL;
}

/* One of the driver's settings, written only when it holds something else. */
static bool keep(const char *path, int want) {
    int have = -1;
    if (read_int(path, &have) && have == want)
        return true;
    if (write_int(path, want))
        return true;
    if (!refusal_said)
        printf("OASIS_CHARGER %s refused %d, holding %d\n", strrchr(path, '/') + 1, want, have);
    refusal_said = true;
    return false;
}
/* What is taken from the cable. The driver switches charging on with it: a hold of the 80 % limit's is put back. */
static void keep_input(int want, bool leaving_stop) {
    uint8_t before, after;
    bool held = !leaving_stop && axpcharge_reg_read(AXP_REG_CHARGE, &before) && !(before & AXP_CHARGE_ON);
    keep(input_path, want);
    if (held && axpcharge_reg_read(AXP_REG_CHARGE, &after) && (after & AXP_CHARGE_ON))
        axpcharge_reg_write(AXP_REG_CHARGE, (uint8_t)(after & ~AXP_CHARGE_ON));
}
/* Sonix's part: the 80 % limit, and its cap on the current while 500 is what is wanted. Without the cap it would put
 * back a higher current it once saved whenever it finds 500. */
static void give_switches(bool again) {
    int cap = want_current <= USB_MA;
    if (!again && set_limit == limit && set_cap == cap)
        return;
    set_limit = limit;
    set_cap = cap;
    axpcharge_set(limit, cap);
}
static void apply(bool leaving_stop) {
    /* Lowered before Sonix's cap goes on, which would otherwise save the higher current; raised after it is off. */
    if (want_current <= USB_MA)
        keep(current_path, want_current);
    give_switches(leaving_stop);
    keep(current_path, want_current);
    keep_input(stopped ? STOP_INPUT_MA : want_input, leaving_stop);
    if (leaving_stop)
        give_switches(true); /* the driver switched charging on: the limit's own say again */
}
static void hold_stop(void) {
    uint8_t v;
    if (stopped && axpcharge_reg_read(AXP_REG_CHARGE, &v) && (v & AXP_CHARGE_ON))
        axpcharge_reg_write(AXP_REG_CHARGE, (uint8_t)(v & ~AXP_CHARGE_ON));
}

void charger_setup(const char *root, int row_wall_ma, bool row_by_heat, bool row_by_level,
                   bool (*restore)(const char *path, const char *value)) {
    int input = USB_MA, current = USB_MA;
    snprintf(input_path, sizeof(input_path), "%s" SUPPLY "usb/charge_control_limit_max", root);
    snprintf(current_path, sizeof(current_path), "%s" SUPPLY "usb/constant_charge_current_max", root);
    snprintf(temp_path, sizeof(temp_path), "%s" SUPPLY "axp_battery/temp", root);
    snprintf(udc_dir, sizeof(udc_dir), "%s/sys/class/udc", root);
    snprintf(gadget_dir, sizeof(gadget_dir), "%s/sys/kernel/config/usb_gadget", root);
    wall_ma = row_wall_ma;
    by_heat = row_by_heat;
    by_level = row_by_level && mp2731_charge_setup(root, restore);
    managed = wall_ma > 0 && axpcharge_applies() && !access(input_path, W_OK) && !access(current_path, W_OK) &&
              read_int(input_path, &input) && read_int(current_path, &current);
    if (!managed)
        return;
    bool queued = false;
    if (restore) { /* as the driver starts, never a wall charger's figures an earlier run left */
        char value[16];
        snprintf(value, sizeof(value), "%d\n", current > 780 ? 780 : current);
        queued = restore(input_path, "500\n") && restore(current_path, value);
    }
    printf("OASIS_CHARGER found input %d mA, current %d mA; a wall charger's current %d mA, restore=%d\n", input, current,
           wall_ma, queued);
}
void charger_switches(bool new_limit, bool new_slow) {
    limit = new_limit;
    slow = new_slow;
    if (!managed) {
        axpcharge_set(limit, slow);
        return;
    }
    if (slow && want_current > USB_MA)
        want_current = USB_MA;
    polled_at = 0; /* the next poll raises it again where the switch went off */
    apply(false);
}
/* What is on the cable: a computer once seen is remembered until the cable is out. */
static ChargeCable cable_kind(bool cable, long long now) {
    if (!cable) {
        computer = false;
        bound_since = 0;
        return CHARGE_NO_CABLE;
    }
    computer = computer || computer_seen();
    if (!gadget_bound())
        bound_since = 0;
    else if (!bound_since)
        bound_since = now;
    if (computer)
        return CHARGE_COMPUTER;
    return bound_since && now - bound_since >= CHARGER_SETTLE_MS ? CHARGE_WALL : CHARGE_CABLE_UNKNOWN;
}
void charger_poll(bool cable, long long now) {
    axpcharge_tick();
    if ((!managed && !by_level) || (polled_at && now - polled_at < EVERY_MS))
        return;
    polled_at = now;
    ChargeCable kind = cable_kind(cable, now);
    if (by_level) {
        mp2731_charge_poll(kind, dac_hold, now);
        return;
    }
    read_heat();
    bool wall = kind == CHARGE_WALL;
    /* DAC mode's hold is HiBy's "USB current limited": on a phone's or a computer's cable, and on one not yet known. */
    bool dac = dac_hold && cable && !wall;
    bool stop = (cable && heat == HOT) || dac;
    int input = wall ? WALL_INPUT_MA : USB_MA;
    int current = !wall || slow ? USB_MA : wall_ma;
    if (heat == WARM && current > WARM_MA) /* HiBy's app leaves 1000 and less as they are, the cable's figure too */
        input = current = WARM_MA;
    if (stop)
        current = 0;
    bool changed = input != want_input || current != want_current || stop != stopped;
    bool heat_only = wall && was_wall && !stop && !stopped;
    bool leaving_stop = stopped && !stop;
    was_wall = wall;
    want_input = input;
    want_current = current;
    stopped = stop;
    if (changed)
        refusal_said = false;
    if (changed && (!heat_only || !said_at || now - said_at >= HEAT_SAID_MS)) {
        said_at = now;
        printf("OASIS_CHARGER %s%s: input %d mA, current %d mA%s\n",
               !cable ? "no cable" : computer ? "a computer" : wall ? "a wall charger" : "a cable, not yet known",
               heat == HOT ? ", the battery hot" : heat == WARM ? ", the battery warm" : "", input, current,
               dac ? ", charging off for DAC mode" : stop ? ", charging off" : "");
    }
    if (changed || now - checked_at >= RECHECK_MS) {
        checked_at = now;
        apply(leaving_stop);
    }
    hold_stop();
}
void charger_dac_hold(bool hold) {
    if (hold == dac_hold)
        return;
    dac_hold = hold;
    polled_at = 0; /* the next poll acts on it, not the one a second on */
}
bool charger_holding(void) { return by_level ? mp2731_charge_holding() : managed && stopped; }
bool charger_on_battery(bool supplied, bool vbus) { return charger_holding() || (!supplied && !vbus); }
bool charger_can_hold(void) { return by_level ? mp2731_charge_can_hold() : managed; }
