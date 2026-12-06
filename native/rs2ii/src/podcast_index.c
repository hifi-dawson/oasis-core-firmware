/* Oasis's own index of the Podcast folder (podcast_index.h). */
#include "podcast_index.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "src/system/db/sqlite3.h"

/* Whether the table has a column, for an index made before it (D334). */
static bool has_column(sqlite3 *db, const char *name) {
    sqlite3_stmt *q = NULL;
    bool found = false;
    if (sqlite3_prepare_v2(db, "PRAGMA table_info(EPISODES)", -1, &q, NULL) == SQLITE_OK)
        while (!found && sqlite3_step(q) == SQLITE_ROW) {
            const char *column = (const char *)sqlite3_column_text(q, 1);
            found = column && !strcmp(column, name);
        }
    sqlite3_finalize(q);
    return found;
}

bool podcast_index_schema(sqlite3 *db) {
    sqlite3_busy_timeout(db, 2000);
    if (sqlite3_exec(db,
                     "CREATE TABLE IF NOT EXISTS EPISODES(path TEXT PRIMARY KEY, show TEXT, title TEXT, mtime INT,"
                     " size INT, length INT DEFAULT 0, left_at INT DEFAULT 0, played INT DEFAULT 0,"
                     " touched INT DEFAULT 0, present INT DEFAULT 1, video INT DEFAULT 0, art INT DEFAULT 0)",
                     NULL, NULL, NULL) != SQLITE_OK)
        return false;
    /* An index from before D334 gains the two, at 0: none of its files was a video file, which no pass read then. */
    static const char *const added[][2] = {{"video", "ALTER TABLE EPISODES ADD COLUMN video INT DEFAULT 0"},
                                           {"art", "ALTER TABLE EPISODES ADD COLUMN art INT DEFAULT 0"}};
    for (size_t i = 0; i < sizeof(added) / sizeof(added[0]); i++)
        if (!has_column(db, added[i][0]) && sqlite3_exec(db, added[i][1], NULL, NULL, NULL) != SQLITE_OK &&
            !has_column(db, added[i][0])) /* another connection may have added it meanwhile */
            return false;
    return true;
}

bool podcast_index_video_name(const char *name) {
    const char *dot = name ? strrchr(name, '.') : NULL;
    if (!dot || dot == name || (name[0] == '.' && name[1] == '_')) /* no ending, all ending, or macOS's AppleDouble */
        return false;
    return !strcasecmp(dot, ".mp4") || !strcasecmp(dot, ".m4v") || !strcasecmp(dot, ".mov");
}

bool podcast_index_folder_video(const char *root, const char *folder, const char *name) {
    size_t n = root ? strlen(root) : 0;
    if (!n || !folder || strncmp(folder, root, n) || (folder[n] && folder[n] != '/'))
        return false;
    return podcast_index_video_name(name);
}

/* The file itself, or anything in the folder: compared as text, never LIKE, as a name may hold % or _. SQLite counts a
 * text's length in characters, not bytes, so the lengths are its own (a show's name may be "Café"). */
#define UNDER "(path = ?1 OR substr(path, 1, length(?2)) = ?2)"

static int change(sqlite3 *db, const char *sql, const char *from, const char *to) {
    if (!db || !from || !from[0])
        return -1;
    char under[1100];
    if (snprintf(under, sizeof(under), "%s/", from) >= (int)sizeof(under))
        return -1;
    sqlite3_stmt *q = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &q, NULL) != SQLITE_OK) {
        sqlite3_finalize(q);
        return -1;
    }
    sqlite3_bind_text(q, 1, from, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(q, 2, under, -1, SQLITE_TRANSIENT);
    if (to)
        sqlite3_bind_text(q, 3, to, -1, SQLITE_TRANSIENT);
    int changed = sqlite3_step(q) == SQLITE_DONE ? sqlite3_changes(db) : -1;
    sqlite3_finalize(q);
    return changed;
}

int podcast_index_forget(sqlite3 *db, const char *from) {
    return change(db, "DELETE FROM EPISODES WHERE " UNDER, from, NULL);
}

int podcast_index_moved(sqlite3 *db, const char *from, const char *to) {
    if (!to || !to[0])
        return -1;
    return change(db, "UPDATE OR REPLACE EPISODES SET path = ?3 || substr(path, length(?1) + 1), mtime = 0 WHERE " UNDER,
                  from, to);
}
