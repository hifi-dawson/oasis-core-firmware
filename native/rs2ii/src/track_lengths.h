#ifndef OASIS_TRACK_LENGTHS_H
#define OASIS_TRACK_LENGTHS_H
/* How long each track is, for the lists (D429). Sonix's library does not keep it, so each file's header is read once,
 * the tracks on screen first, and kept in a file of Oasis's own beside the library. */
#include <stdbool.h>
#include <stdint.h>

#define LENGTH_UNKNOWN (-1) /* not read yet: it is asked for */
#define LENGTH_NONE 0       /* read, and the file does not say */

typedef struct {
    /* A file's length in seconds; LENGTH_NONE where it has none to give, LENGTH_UNKNOWN where it could not be read now.
     * May be slow. */
    int (*read)(const char *path);
    bool (*may_run)(bool asked);   /* the card is free, no scan runs, the screen is lit: looked at before each file, and
                                    * whether it is one a row is waiting for */
    int (*scans)(void);            /* how many library scans have ended: one more, and the library is gone through again */
    const char *root;              /* where the card is on this player: a path on it is kept without, so that a card
                                    * moved to a player that has it elsewhere keeps what was read */
} LengthsFrom;

/* The file read in, and the pass that fills it begun in a thread of its own at the lowest priority. */
bool lengths_start(const char *data_dir, const char *library_file, const LengthsFrom *from);
/* A track's length by its path, at once. LENGTH_UNKNOWN puts it ahead of the rest. */
int lengths_of(const char *path);
/* Whether any has come since this was last asked. */
bool lengths_came(void);
/* A file is being read or the store written: standby waits, as the card loses power in it (D63). */
bool lengths_busy(void);
/* For the tests: what the pass does, a step at a time, with no thread. True while there is more to do. */
bool lengths_open(const char *data_dir, const char *library_file, const LengthsFrom *from);
bool lengths_step(void);
void lengths_close(void);
int lengths_kept(void);
extern int lengths_spare; /* how many more than the library's it keeps before those gone are let go */

/* A WAV's, from its own header: Sonix plays one by a path of its own, so no decoder answers for it. */
int wav_seconds(const char *path);
#endif
