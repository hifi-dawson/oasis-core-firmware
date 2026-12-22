/* Oasis's own index of the card's Podcast folder (D68), as SQLite keeps it: its table, and what a delete or a move of
 * a file or folder on the card does to it (D280). lib_sonix.c reads and writes it as episodes play; these are the parts
 * a host test can try on a made-up card (tools/podcast-index-test.c). */
#ifndef OASIS_PODCAST_INDEX_H
#define OASIS_PODCAST_INDEX_H

#include <stdbool.h>

typedef struct sqlite3 sqlite3;

/* The table, made when it is not there, with what a newer Oasis keeps added to an older one (D334: `video`, whether
 * the file has a picture; `art`, whether it has a cover of its own; D427: `track` and `disc`, its number and season). */
bool podcast_index_schema(sqlite3 *db);
/* An episode's place in its show as its tags give it (D427): its season (the disc; 0 for none said, which is the first)
 * and its track number, 0 for none, -1 for not read yet; and its file's name. */
typedef struct {
    int disc, track;
    const char *name;
} PodcastNumber;
/* Whether a pass may leave the file as the index has it: the same time and size, and its number read. An index from
 * before the numbers has them at -1, so each of its files is read once more. */
bool podcast_index_known(sqlite3 *db, const char *path, long long mtime, long long size);
/* A show is told in order, first to last, when every episode has a number, as on the Mac, Windows and the iPhone. */
bool podcast_index_in_order(const PodcastNumber *episodes, int count);
/* By season, then number, then file name with the numbers in it as numbers (D412). */
int podcast_index_number_order(const PodcastNumber *a, const PodcastNumber *b);
/* What a computer's sync says of an episode taken in (D436): its place in seconds, -1 for none said, and finished, 1, 0
 * or -1 for not said. Finished with a place past 0 is the place alone, as an older computer keeps "finished stays finished"
 * and every Oasis app saves a finished episode at 0; otherwise finished is taken as it comes, both ways. How many rows
 * changed (0 or 1); -1 when the index could not be changed. */
int podcast_index_take(sqlite3 *db, const char *path, int position, int finished);
/* A video file's name (D334): .mp4, .m4v or .mov, which in the Podcast folder is an episode whose sound plays. Taken
 * beside Sonix's playable names; outside the folder nothing changes. */
bool podcast_index_video_name(const char *name);
/* Whether a folder's queue takes the file `name` in it as well as Sonix's playable names: a video file, in the Podcast
 * folder (`root`) or a folder under it (D334). */
bool podcast_index_folder_video(const char *root, const char *folder, const char *name);
/* Deleted: the row of the file, or the rows of everything in the folder, gone with their places, so a file put back
 * under the same name starts as new. How many went; -1 when the index could not be changed. */
int podcast_index_forget(sqlite3 *db, const char *from);
/* Moved: the rows follow to the new path with their places, their times cleared so the next pass reads their tags and
 * their show again. A row already at the new path gives way. How many moved; -1 when the index could not be changed. */
int podcast_index_moved(sqlite3 *db, const char *from, const char *to);

#endif
