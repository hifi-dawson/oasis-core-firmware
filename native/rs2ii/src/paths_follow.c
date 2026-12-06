/* One table of the library following a move or delete made with Files (paths_follow.h, D229). */
#include "paths_follow.h"

#include <stdio.h>
#include <string.h>

#include "src/system/db/sqlite3.h"

int paths_follow(sqlite3 *db, const char *table, const char *from, const char *to, bool one_a_path) {
    if (!db || !table || !table[0] || !from || !from[0])
        return -1;
    /* The song itself, or anything in the folder: compared as text, never LIKE, as a name may hold % or _. SQLite counts
     * a text's length in characters, not bytes, so the lengths are its own (a folder may be "Café"), as D280's are. */
    char under[1100];
    if (snprintf(under, sizeof(under), "%s/", from) >= (int)sizeof(under))
        return -1;
    char quoted[900], sql[1100];
    size_t at = 0;
    quoted[at++] = '"';
    for (const char *c = table; *c; c++) {
        if (at + 3 >= sizeof(quoted))
            return -1;
        if (*c == '"')
            quoted[at++] = '"';
        quoted[at++] = *c;
    }
    quoted[at++] = '"';
    quoted[at] = 0;
    if (to)
        snprintf(sql, sizeof(sql),
                 "UPDATE %s%s SET path = ?3 || substr(path, length(?1) + 1) WHERE path = ?1 OR substr(path, 1, length(?2)) = ?2",
                 one_a_path ? "OR REPLACE " : "", quoted);
    else
        snprintf(sql, sizeof(sql), "DELETE FROM %s WHERE path = ?1 OR substr(path, 1, length(?2)) = ?2", quoted);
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
