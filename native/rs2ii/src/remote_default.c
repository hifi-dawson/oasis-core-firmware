/* The headphone remote as it is at first (D390). The engine has it off unless its settings say otherwise, and writes the
 * setting only as its switch is turned: none there, and nobody has said. */
#include "remote_default.h"
#include <stddef.h>
#include "src/system/core/config.h"

void remote_default(void) {
    if (!config_get("system", "headset_controls", NULL))
        config_set_bool("system", "headset_controls", true);
}
