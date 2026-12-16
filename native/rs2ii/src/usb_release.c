/* USB audio out on a controller that stays a device while a gadget is bound to it (D317). See usb_release.h. */
#include "usb_release.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static bool enabled;
static char root[200];
static bool (*restore_file)(const char *path, const char *value);
static bool restore_queued;
static char released_gadget[600]; /* the gadget's folder this module took off the controller, "" when none */
static char released_udc[64];      /* the controller it was bound to */
static time_t quiet_since, host_since;
static bool refusal_said, audio_said;

void usb_release_setup(const char *at, bool (*restore)(const char *path, const char *value)) {
    snprintf(root, sizeof(root), "%s", at ? at : "");
    restore_file = restore;
    restore_queued = false;
    released_gadget[0] = released_udc[0] = '\0';
    quiet_since = host_since = 0;
    refusal_said = audio_said = false;
    enabled = true;
    printf("OASIS_USB_GADGET release on: ADB's gadget comes off the controller while the port is quiet\n");
}

bool usb_release_released(void) { return enabled && released_gadget[0]; }

static bool read_first(const char *path, char *out, size_t size) {
    out[0] = '\0';
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    bool ok = fgets(out, (int)size, f) != NULL;
    fclose(f);
    out[strcspn(out, "\r\n")] = '\0';
    return ok;
}

static bool write_text(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (!f)
        return false;
    bool ok = fputs(text, f) >= 0;
    if (fclose(f) != 0)
        ok = false;
    return ok;
}

/* The gadget bound to a controller: its folder and the controller's name. False when none is. */
static bool bound_gadget(char *dir, size_t dir_size, char *udc, size_t udc_size) {
    char base[300];
    snprintf(base, sizeof(base), "%s/sys/kernel/config/usb_gadget", root);
    DIR *d = opendir(base);
    if (!d)
        return false;
    bool found = false;
    struct dirent *e;
    while (!found && (e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.')
            continue;
        char path[600], value[64];
        snprintf(path, sizeof(path), "%s/%s/UDC", base, e->d_name);
        if (read_first(path, value, sizeof(value)) && value[0]) {
            snprintf(dir, dir_size, "%s/%s", base, e->d_name);
            snprintf(udc, udc_size, "%s", value);
            found = true;
        }
    }
    closedir(d);
    return found;
}

/* Whether every function in the gadget's configurations is ADB's (FunctionFS, "ffs.adb"): nothing of DAC mode's
 * audio, and no card lent in ADB's place (D217), which adds mass storage to this same gadget. */
static bool adb_only(const char *gadget) {
    char configs[700];
    snprintf(configs, sizeof(configs), "%s/configs", gadget);
    DIR *d = opendir(configs);
    if (!d)
        return false;
    bool adb = false, other = false;
    struct dirent *c;
    while ((c = readdir(d)) != NULL) {
        if (c->d_name[0] == '.')
            continue;
        char config[1000];
        snprintf(config, sizeof(config), "%s/%s", configs, c->d_name);
        DIR *cd = opendir(config);
        if (!cd)
            continue;
        struct dirent *f;
        while ((f = readdir(cd)) != NULL) {
            const char *n = f->d_name;
            if (n[0] == '.' || !strcmp(n, "MaxPower") || !strcmp(n, "bmAttributes") || !strcmp(n, "strings"))
                continue;
            if (!strncmp(n, "ffs.", 4))
                adb = true;
            else
                other = true;
        }
        closedir(cd);
    }
    closedir(d);
    return adb && !other;
}

static bool udc_reads(const char *udc, const char *name, const char *want) {
    char path[400], value[32];
    snprintf(path, sizeof(path), "%s/sys/class/udc/%s/%s", root, udc, name);
    return read_first(path, value, sizeof(value)) && !strcmp(value, want);
}
bool usb_state_is_computer(const char *state, const char *speed) {
    static const char *const computer[] = {"configured", "addressed", "default", "connected"};
    if (!state)
        return false;
    for (size_t i = 0; i < sizeof(computer) / sizeof(computer[0]); i++)
        if (!strcasecmp(state, computer[i]))
            return true;
    return !strcasecmp(state, "suspended") && speed && speed[0] && strcasecmp(speed, "UNKNOWN");
}
/* A computer on the cable, configured or not (usb_state_is_computer). */
static bool computer_on(const char *udc) {
    char path[400], state[32], speed[32];
    snprintf(path, sizeof(path), "%s/sys/class/udc/%s/state", root, udc);
    if (!read_first(path, state, sizeof(state)))
        return false;
    snprintf(path, sizeof(path), "%s/sys/class/udc/%s/current_speed", root, udc);
    return usb_state_is_computer(state, read_first(path, speed, sizeof(speed)) ? speed : NULL);
}
/* The controller's own reading of the cable: this player the host end. */
static bool host_end(const char *udc) { return udc_reads(udc, "device/id_status", "host"); }

static const char *gadget_name(const char *dir) {
    const char *slash = strrchr(dir, '/');
    return slash ? slash + 1 : dir;
}

bool usb_release_audio_on_bus(void) {
    if (!enabled)
        return false;
    char base[300];
    snprintf(base, sizeof(base), "%s/sys/bus/usb/devices", root);
    DIR *d = opendir(base);
    if (!d)
        return false;
    bool audio = false;
    struct dirent *e;
    while (!audio && (e = readdir(d)) != NULL) {
        /* Interfaces only, "1-1:1.0"; the root hub's own ("1-0:1.0") is a hub, class 09. */
        if (e->d_name[0] < '0' || e->d_name[0] > '9' || !strchr(e->d_name, ':'))
            continue;
        char path[600], value[16];
        snprintf(path, sizeof(path), "%s/%s/bInterfaceClass", base, e->d_name);
        audio = read_first(path, value, sizeof(value)) && !strcmp(value, "01");
    }
    closedir(d);
    if (audio && !audio_said)
        printf("OASIS_USB_GADGET a USB Audio device on the bus: kept as the host end while its card comes up\n");
    audio_said = audio;
    return audio;
}

static bool rebind(const char *why) {
    char path[700], value[80];
    snprintf(path, sizeof(path), "%s/UDC", released_gadget);
    snprintf(value, sizeof(value), "%s\n", released_udc);
    bool ok = write_text(path, value);
    if (ok || !refusal_said)
        printf("OASIS_USB_GADGET %s on %s again (%s)%s\n", gadget_name(released_gadget), released_udc, why,
               ok ? "" : ": REFUSED, tried again at the next poll");
    if (ok) {
        released_gadget[0] = '\0';
        refusal_said = false;
    } else {
        refusal_said = true;
    }
    host_since = quiet_since = 0;
    return ok;
}

void usb_release_take_back(const char *why) {
    if (usb_release_released())
        rebind(why);
}

bool usb_release_poll(bool vbus, bool host_device, time_t now) {
    if (!enabled)
        return false;

    char gadget[600], udc[64];
    if (bound_gadget(gadget, sizeof(gadget), udc, sizeof(udc))) {
        /* Bound, by this module or by anyone else (DAC mode, sharing, a resume): nothing of this module's is off. */
        released_gadget[0] = '\0';
        host_since = 0;
        if (vbus || host_device || computer_on(udc) || host_end(udc) || !adb_only(gadget)) {
            quiet_since = 0;
            return false;
        }
        if (!quiet_since)
            quiet_since = now;
        if (now - quiet_since < USB_RELEASE_QUIET_SECS)
            return false;

        char path[700], value[80];
        snprintf(path, sizeof(path), "%s/UDC", gadget);
        snprintf(value, sizeof(value), "%s\n", udc);
        /* The guardian's copy before the change, as display_lease.h asks: ADB back however Oasis ends. */
        if (restore_file && !restore_queued)
            restore_queued = restore_file(path, value);
        quiet_since = 0;
        if (!write_text(path, "\n")) {
            if (!refusal_said)
                printf("OASIS_USB_GADGET %s could not come off %s\n", gadget_name(gadget), udc);
            refusal_said = true;
            return false;
        }
        refusal_said = false;
        snprintf(released_gadget, sizeof(released_gadget), "%s", gadget);
        snprintf(released_udc, sizeof(released_udc), "%s", udc);
        printf("OASIS_USB_GADGET %s off %s: the port free for a USB DAC\n", gadget_name(gadget), udc);
        return false;
    }

    quiet_since = 0;
    if (!released_gadget[0])
        return false; /* nothing bound, and not by this module's doing: someone else's moment */
    if (vbus) {
        rebind("power on the cable");
        return false;
    }
    if (host_device || !host_end(released_udc)) {
        host_since = 0;
        return false;
    }
    if (!host_since)
        host_since = now;
    if (now - host_since < USB_RELEASE_HOST_EMPTY_SECS)
        return false;
    /* The host end of something that shows nothing: a dual-role computer or phone, as this port is. It gets the host
     * role, and the cable's power then brings ADB's gadget back as for any computer. */
    rebind("host end with nothing on the bus");
    return true;
}
