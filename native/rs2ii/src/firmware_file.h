#ifndef OASIS_FIRMWARE_FILE_H
#define OASIS_FIRMWARE_FILE_H
#include <stdbool.h>
#include <stddef.h>
/* A firmware image on the card, looked over before it goes near the recovery kernel,
 * which writes what it is handed (D109). */
enum {
    FIRMWARE_NOT_LOOKED, /* no one has asked yet */
    FIRMWARE_CHECKING,
    FIRMWARE_READY,   /* whole, for this player, and not what it runs now */
    FIRMWARE_SAME,    /* whole, and just what it runs now */
    FIRMWARE_DAMAGED, /* cut short, or not what its own list says */
    FIRMWARE_WRONG,   /* not for this player, or holding what this page will not write */
    FIRMWARE_OTHER_KERNEL /* whole as far as read, but its kernel is not the one the player runs: the recovery key's to
                           * install, as HiBy's own firmware on the R1 and the R3 Pro II, which run Sonix's (D345) */
};
/* The file named for this model, in any case, at the top of the card. No other name
 * is accepted: the name is a claim about which player it is for. */
bool firmware_file_find(const char *card_root, const char *stem, char *out, size_t size);
/* All of it, there and then: one of the above. `percent` follows it if not NULL. */
int firmware_file_check(const char *path, volatile int *percent);
/* The same in a thread of its own, once a session: the answer holds until the card
 * changes, and that starts Oasis again. */
void firmware_file_begin(const char *path);
int firmware_file_state(int *percent);
#endif
