/* Star ratings (D290): 1 to 5 stars on a track, kept by Oasis in a file of its own, ratings.txt beside favorites.txt, so
 * a library made again never loses them, and carried both ways by DAP sync (D220) as the shared spec's "rating".
 *
 * A line a track: "<stars>\t<path>", stars 0 to 5. 0 is a rating taken away here, kept so the next snapshot says so;
 * a track never rated has no line. Paths are the library's, whole. Thread-safe. */
#ifndef OASIS_RATINGS_H
#define OASIS_RATINGS_H
#include <stdbool.h>

/* Reads the file (its lines replace what was held) and keeps its name for saving. False when there is none yet. */
bool ratings_load(const char *file);
/* 1 to 5; 0 taken away; -1 never rated. */
int ratings_get(const char *path);
/* Sets it (0 to 5) and saves the file, to a ".part" then renamed. False when stars is out of range or it can't be
 * kept in memory; a failed save still keeps it, for the next one. */
bool ratings_set(const char *path, int stars);
/* A sync's take-in (D439): what it says of many tracks, each path from root, stars 0 to 5 and anything else passed over;
 * a 0 for a track never rated here adds no line. All of it is one write of the file, or none where nothing differs, so
 * thousands are as quick as one, and a player that loses power has the file from before or the whole of it. Returns how
 * many tracks changed. */
typedef struct {
    const char *path;
    int stars;
} RatingTaken;
int ratings_take(const char *root, const RatingTaken *given, int n);
/* How many tracks have a line, and each in turn (sorted by path), for the sync's snapshot. */
int ratings_count(void);
bool ratings_at(int i, char *path, unsigned size, int *stars); /* path copied: false past the end */
/* A song or folder moved or deleted with Files (D229): its ratings follow it to `to`, or go with `to` NULL. A rating
 * already at the new path gives way. Saved when anything changed; returns how many did. */
int ratings_follow(const char *from, const char *to);
/* Everything let go, the file's name too (for the tests). */
void ratings_clear(void);

#endif
