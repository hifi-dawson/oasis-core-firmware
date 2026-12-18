/* The second card's entries in the library (D411), on a player with two slots. The library is one file on the first
 * card and keeps every song by its full path; the second card comes and goes, and may be another one each time. While a
 * card is out its songs are in no list: they wait in tables beside the library's own, by which card they are of, and go
 * back when it does, so nothing is read again but what changed. Playlists, favourites, plays and ratings stay where
 * they are. */
#ifndef OASIS_SECOND_CARD_H
#define OASIS_SECOND_CARD_H
#include <stdbool.h>

/* Where HiBy's own player has the second card: the library keeps its songs under this on whatever player the first
 * card is in. */
#define SECOND_CARD_ROOT "/data/mnt/sd_1"

typedef struct {
    bool used; /* this library has had a second card */
    bool came; /* the card that is in was not at the last start */
    bool known; /* and its entries were waiting */
    bool waiting; /* some card's entries wait now */
    int set_aside, back; /* songs */
} SecondCard;

/* Before the library at `db_path` is opened: the entries under `root` made those of `card`, the one that is in ("" for
 * none), whoever's they were. With no card and none before, nothing is written. False when it could not be done: the
 * library is as it was, and the next start tries again. */
bool second_card_follow(const char *db_path, const char *root, const char *card, SecondCard *out);
/* The library cleared: nothing is kept for the cards that are out either. */
bool second_card_forget(const char *db_path);

#endif
