/* The status light's kind, and how it stood (status_light.h, D279). */
#include "status_light.h"
#include "device.h"
#include "model.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* A node's first line, its newline gone; false when it cannot be read or is empty. */
static bool read_line(const char *path, char *out, int size) {
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    if (!fgets(out, size, f))
        out[0] = 0;
    fclose(f);
    out[strcspn(out, "\r\n")] = 0;
    return out[0] != 0;
}

bool status_light_drivable(int kind) {
    if (kind == STATUS_LIGHT_RED_BLUE)
        return !access(STATUS_LIGHT_RED_TRIGGER, W_OK) && !access(STATUS_LIGHT_BLUE_BRIGHTNESS, W_OK);
    if (kind == STATUS_LIGHT_PLAIN)
        return !access(STATUS_LIGHT_PLAIN_NODE, W_OK);
    if (kind == STATUS_LIGHT_RGB)
        return !access(STATUS_LIGHT_RGB_NODE, W_OK);
    return !access(STATUS_LIGHT_PATTERN_NODE, W_OK);
}

static void step(StatusLightStep *s, const char *path, const char *name, const char *value) {
    s->path = path;
    s->name = name;
    snprintf(s->value, sizeof(s->value), "%s\n", value);
}

int status_light_saved(int kind, StatusLightStep steps[STATUS_LIGHT_STEPS]) {
    char line[16];
    if (kind == STATUS_LIGHT_PLAIN) { /* its brightness, which the session writes 1 or 0 */
        if (!read_line(STATUS_LIGHT_PLAIN_NODE, line, sizeof(line)))
            return 0;
        step(&steps[0], STATUS_LIGHT_PLAIN_NODE, "brightness", line);
        return 1;
    }
    if (kind == STATUS_LIGHT_RGB) { /* its colour as the module shows it, or a number as it is written */
        char rgb[64], number[16];
        int r, g, b, n = 0;
        if (!read_line(STATUS_LIGHT_RGB_NODE, rgb, sizeof(rgb)))
            return 0;
        if (sscanf(rgb, "red[%d]green[%d]blue[%d]", &r, &g, &b) == 3 && r >= 0 && r < 256 && g >= 0 && g < 256 &&
            b >= 0 && b < 256)
            snprintf(number, sizeof(number), "%d", r << 16 | g << 8 | b);
        else if (sscanf(rgb, "%d%n", &r, &n) == 1 && !rgb[n] && r >= 0 && r < 1 << 24)
            snprintf(number, sizeof(number), "%d", r);
        else
            return 0;
        step(&steps[0], STATUS_LIGHT_RGB_NODE, "rgb", number);
        return 1;
    }
    if (kind != STATUS_LIGHT_RED_BLUE) { /* the pattern Sonix last wrote: its LED code writes only on a change (D53) */
        if (!read_line(STATUS_LIGHT_PATTERN_NODE, line, sizeof(line)))
            return 0;
        step(&steps[0], STATUS_LIGHT_PATTERN_NODE, "pattern", line);
        return 1;
    }
    /* The kernel lists every trigger, up to a page of them, and brackets the one chosen: "none [breathing] timer". A
     * name alone is taken as it is (the host test's stand-in). The red's own brightness only with none, as a trigger
     * sets it; Sonix never writes it, so it is 0 there unless something else lit it. */
    char triggers[4096], trigger[sizeof(steps[0].value) - 1], red[16], blue[16];
    if (!read_line(STATUS_LIGHT_RED_TRIGGER, triggers, sizeof(triggers)) ||
        !read_line(STATUS_LIGHT_BLUE_BRIGHTNESS, blue, sizeof(blue)))
        return 0;
    const char *mark = strchr(triggers, '['), *from = mark ? mark + 1 : triggers;
    size_t length = mark ? strcspn(from, "]") : strcspn(from, " \t");
    if (!length || length >= sizeof(trigger) || (mark ? !from[length] : from[length] != 0))
        return 0;
    memcpy(trigger, from, length);
    trigger[length] = 0;
    int count = 0;
    step(&steps[count++], STATUS_LIGHT_RED_TRIGGER, "red", trigger);
    if (!strcmp(trigger, "none") && read_line(STATUS_LIGHT_RED_BRIGHTNESS, red, sizeof(red)) && strcmp(red, "0"))
        step(&steps[count++], STATUS_LIGHT_RED_BRIGHTNESS, "red_brightness", red);
    step(&steps[count++], STATUS_LIGHT_BLUE_BRIGHTNESS, "blue", blue);
    return count;
}

bool status_light_lit(int mode, bool screen_off) { return mode == LED_ON || (mode == LED_OFF_DARK && !screen_off); }

int status_light_rgb(int mode, bool screen_off, int charge) {
    if (charge == 2)
        return STATUS_LIGHT_RGB_CHARGING;
    return status_light_lit(mode, screen_off) ? STATUS_LIGHT_RGB_LIT : 0;
}
