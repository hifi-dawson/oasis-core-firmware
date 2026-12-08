#ifndef OASIS_UPDATE_STATE_H
#define OASIS_UPDATE_STATE_H
#include <stdbool.h>
/* Oasis updated from a file on the card (D107), alone only: what the card has, and what is running. A file is offered
 * only when it is signed by a key this build trusts, for this program, and not older than this version (D315). */
enum {
    UPDATE_NONE,          /* no file */
    UPDATE_READY,         /* offered */
    UPDATE_SAME,          /* the build running */
    UPDATE_DAMAGED,       /* not whole, or not an update file */
    UPDATE_UNSIGNED,      /* no signature: made before D315, or not by Oasis */
    UPDATE_BAD_SIGNATURE, /* signed, but not by a key this build trusts, or changed since */
    UPDATE_OTHER_PROGRAM, /* another player's program */
    UPDATE_OLDER,         /* older than this version: Go back is the way to an earlier one */
};
typedef struct {
    int state;           /* of the file on the card */
    char build[12];      /* its build */
    char running[12];    /* this one's */
    char previous[12];   /* the one it could go back to, "" for none */
    char version[68];    /* the file's version, "" where it says none */
    char this_version[68]; /* this one's: OASIS_VERSION */
    bool delivered;        /* the file is the one a computer's sync brought (D330), not the one at the card's top */
    int where;             /* UPDATE_FROM_*: which of the three it is (D336) */
} OasisUpdateState;
/* Where the file offered is: at the card's top, brought by a computer's sync (D330), or downloaded by the player (D336). */
enum { UPDATE_FROM_TOP, UPDATE_FROM_SYNC, UPDATE_FROM_DOWNLOAD, UPDATE_PLACES };
#endif
