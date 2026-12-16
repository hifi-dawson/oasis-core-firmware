/* The checker child as Oasis runs it (Check card), for the PC: `card-check-host --card-check exfat|fat look|repair <node>`,
 * built by asan-check.sh with ASan for a first run and plain and static for tools/card-check-test.c, whose memory limit
 * ASan's own reservations would not fit in. */
#include "card_check.h"
int main(int argc, char **argv) { return card_check_child_main(argc, argv); }
