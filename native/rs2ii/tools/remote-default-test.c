/* The headphone remote on unless it was turned off (D390): Oasis's remote_default.c with Sonix's own headset.c and
 * config.c, on settings files as players have them. Built and run by tools/asan-check.sh, with a folder to write in. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "src/system/audio/headset.h"
#include "src/system/core/config.h"
#include "remote_default.h"

static char path[300];
/* A start on these settings: what the remote is, and what the file then says once anything saves it. */
static bool start(const char *settings) {
    FILE *f = fopen(path, "w");
    assert(f && fputs(settings, f) >= 0 && !fclose(f));
    assert(config_init(path));
    remote_default();
    bool on = headset_controls_enabled();
    assert(config_save() && config_init(path) && headset_controls_enabled() == on);
    return on;
}

int main(int c, char **v) {
    assert(c == 2);
    snprintf(path, sizeof(path), "%s/config.ini", v[1]);
    assert(start("[player]\nvolume = 40\n"));                                        /* never asked: on */
    assert(start("[system]\nlanguage = English\n"));                                 /* nor here, beside others */
    assert(!start("[system]\nheadset_controls = 0\n"));                              /* turned off: stays off */
    assert(start("[system]\nheadset_controls = 1\n"));
    headset_set_controls_enabled(false);                                             /* off by the switch, then a restart */
    assert(config_init(path));
    remote_default();
    assert(!headset_controls_enabled());
    puts("REMOTE_DEFAULT_TEST_OK");
    return 0;
}
