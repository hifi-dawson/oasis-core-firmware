/* Gapless playback on unless it was turned off (D425): Oasis's gapless_default.c with Sonix's own config.c, on settings
 * files as players have them. Built and run by tools/asan-check.sh, with a folder to write in. */
#include <assert.h>
#include <stdio.h>
#include "src/system/core/config.h"
#include "gapless_default.h"

static char path[300];
static bool start(const char *settings) {
    FILE *f = fopen(path, "w");
    assert(f && fputs(settings, f) >= 0 && !fclose(f));
    assert(config_init(path));
    return gapless_saved();
}

int main(int c, char **v) {
    assert(c == 2);
    snprintf(path, sizeof(path), "%s/config.ini", v[1]);
    assert(start(""));                                                   /* a new setup, or after Reset all settings */
    assert(start("[audio]\nfade = 0\n[player]\nvolume = 40\n"));         /* never chosen, beside others */
    assert(config_save() && config_init(path));
    assert(!config_get("audio", "gapless", NULL) && gapless_saved());    /* and still told apart after a save */
    assert(!start("[audio]\ngapless = 0\n"));                            /* turned off, here or in SonixOS: stays off */
    assert(start("[audio]\ngapless = 1\n"));
    config_set_int("audio", "gapless", 0);                               /* off by the switch, then a restart */
    assert(config_save() && config_init(path) && !gapless_saved());
    puts("GAPLESS_DEFAULT_TEST_OK");
    return 0;
}
