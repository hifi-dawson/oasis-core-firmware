/* A song or a folder moved or deleted with Files (D229): one table of the library's database, kept by a song's path,
 * made to follow. Apart from lib_sonix.c so a host test can try it on SQLite alone (tools/paths-follow-test.c). */
#ifndef OASIS_PATHS_FOLLOW_H
#define OASIS_PATHS_FOLLOW_H

#include <stdbool.h>

typedef struct sqlite3 sqlite3;

/* The rows of `table` (any name: it is quoted here) whose path is `from` or lies in the folder `from`: moved to `to`,
 * or deleted with `to` NULL. `one_a_path`: the table has one row a path, so a row already at the new path gives way.
 * Returns the rows changed, or -1 if the statement could not be made or run. */
int paths_follow(sqlite3 *db, const char *table, const char *from, const char *to, bool one_a_path);

#endif
