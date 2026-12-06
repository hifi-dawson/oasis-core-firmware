/* tagwrite.c on its own (D149), on FLAC and MP3 files it makes: in place, written again whole, and
 * the layouts it must leave alone. Built and run by tools/asan-check.sh. */
#include "../src/tagwrite.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    if (system("rm -rf /tmp/oasis-tagwrite-test && mkdir -p /tmp/oasis-tagwrite-test"))
        return 1;
    return tagwrite_self_test("/tmp/oasis-tagwrite-test") ? 1 : 0;
}
