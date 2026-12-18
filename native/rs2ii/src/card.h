#ifndef OASIS_CARD_H
#define OASIS_CARD_H
#include <stdbool.h>
#include <stddef.h>
/* The card, when no SonixOS is there to look after it (D72). */
/* Whether the slot the player reads has a card in it. */
bool card_in_slot(void);
/* Whether the mount answers: a card pulled leaves one behind that does not. */
bool card_readable(const char *root);
/* The card mounted on root and readable, doing what that takes. False with the
 * slot empty, or with a card that will not mount. */
bool card_bring_up(const char *root);
/* Off root for the power to go, leaving the filesystem clean: read-only if
 * something still holds it (D76). */
void card_release(const char *root);
/* USB transfer (D73). A computer has enumerated the port: a charger never does. */
bool card_computer_attached(void);
/* The card off root and handed to the computer, in place of ADB on the one USB
 * controller. False with nothing changed: it could not be let go of. Nothing
 * may hold a file on the card. */
bool card_lend(const char *root);
/* The controller ADB had, "" for none: for it to go back however a session ends. */
const char *card_adb_controller(void);
/* The computer has ejected it. */
bool card_lent_ejected(void);
/* Another program with a file open on the card, its name in who: it cannot then be let go of to lend it. Oasis's
 * own helpers are not counted. On the M1 Plus the launcher holds its run's log there for as long as Oasis runs
 * from the card (D209). */
bool card_held_elsewhere(const char *root, char *who, size_t size);
/* Off root and nowhere else for Format card (D292): unmounted cleanly, tried for a few seconds, never detached
 * lazily nor left read-only. False if something still holds it. */
bool card_unmount(const char *root);
/* Whether anything is mounted there. */
bool card_mounted(const char *root);
/* From the computer, and ADB back on the controller; for card_bring_up to mount. */
void card_take_back(void);
/* The second slot (D411), on a player that has one: its card is mounted at SECOND_CARD_ROOT (second_card.h), and these
 * are the functions above for it. */
bool card_second_in_slot(void);
bool card_second_bring_up(void);
bool card_second_readable(void);
void card_second_release(void);
bool card_second_lend(void);
bool card_second_held_elsewhere(char *who, size_t size);
/* Which card it is: the card's own number (its CID) and its file system's, so one formatted again is another. */
bool card_second_id(char *out, size_t size);
/* Check card: the slot's disk's own ro (/sys/block/<disk>/ro), 1 when the card itself refuses writes (its lock, or the
 * controller given up on it), 0 when it takes them, -1 with no card or none to read. */
int card_disk_ro(void);
#endif
