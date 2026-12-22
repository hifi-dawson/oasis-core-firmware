/* Gapless playback as it is at first (D425): on, as on every Oasis Core product. The settings have it only once its
 * switch was turned, here or in SonixOS, whose settings Oasis's began as a copy of: none there, and nobody has chosen.
 * It is not written down here, so it stays told apart. */
#include "gapless_default.h"
#include "src/system/core/config.h"

bool gapless_saved(void) { return config_get_int("audio", "gapless", 1) != 0; }
