/* Host test of what the library keeps by a song's path following a move or delete made with Files (D229,
 * src/paths_follow.c), on SQLite alone, with names that are not ASCII: SQLite counts a text's length in characters,
 * so a folder such as "Café" was missed when bytes were compared. Needs SQLite, which Sonix's checkout carries
 * (tools/asan-check.sh builds it):
 *   cc -c -I $SONIX $SONIX/src/system/db/sqlite3_impl.c -o sqlite3.o
 *   cc -std=c11 -Wall -Wextra -Werror -I src -I $SONIX tools/paths-follow-test.c src/paths_follow.c \
 *      sqlite3.o -lpthread -ldl -lm -o paths-follow-test
 *   ./paths-follow-test */
#include "paths_follow.h"

#include <stdio.h>
#include <string.h>

#include "src/system/db/sqlite3.h"

static int failures;
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", name);
    if (!ok)
        failures++;
}
static sqlite3 *db;
/* A table's name as SQL: in double quotes, a double quote doubled. */
static const char *quote(const char *table) {
    static char out[2][300];
    static int next;
    char *o = out[next++ % 2];
    size_t at = 0;
    o[at++] = '"';
    for (const char *c = table; *c && at + 3 < sizeof(out[0]); c++) {
        if (*c == '"')
            o[at++] = '"';
        o[at++] = *c;
    }
    o[at++] = '"';
    o[at] = 0;
    return o;
}
static void exec(const char *sql) {
    char *err = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &err) != SQLITE_OK) {
        printf("  FAIL %s: %s\n", sql, err ? err : "?");
        failures++;
    }
    sqlite3_free(err);
}
/* The rows of a table whose path is this, counted. */
static int has(const char *table, const char *path) {
    char sql[300];
    snprintf(sql, sizeof(sql), "SELECT COUNT(*) FROM %s WHERE path = ?1", quote(table));
    sqlite3_stmt *q = NULL;
    int n = -1;
    if (sqlite3_prepare_v2(db, sql, -1, &q, NULL) == SQLITE_OK) {
        sqlite3_bind_text(q, 1, path, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(q) == SQLITE_ROW)
            n = sqlite3_column_int(q, 0);
    }
    sqlite3_finalize(q);
    return n;
}
static int count_of(const char *table, const char *path) {
    char sql[300];
    snprintf(sql, sizeof(sql), "SELECT count FROM %s WHERE path = ?1", quote(table));
    sqlite3_stmt *q = NULL;
    int n = -1;
    if (sqlite3_prepare_v2(db, sql, -1, &q, NULL) == SQLITE_OK) {
        sqlite3_bind_text(q, 1, path, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(q) == SQLITE_ROW)
            n = sqlite3_column_int(q, 0);
    }
    sqlite3_finalize(q);
    return n;
}
static void fill(void) {
    exec("DROP TABLE IF EXISTS FAVOURITES; DROP TABLE IF EXISTS PLAY_COUNTS; DROP TABLE IF EXISTS PLAY_HISTORY;"
         " DROP TABLE IF EXISTS \"M3U_Été \"\"live\"\"\";"
         "CREATE TABLE FAVOURITES(path TEXT PRIMARY KEY);"
         "CREATE TABLE PLAY_COUNTS(path TEXT PRIMARY KEY, count INT);"
         "CREATE TABLE PLAY_HISTORY(id INTEGER PRIMARY KEY, path TEXT);"
         "CREATE TABLE \"M3U_Été \"\"live\"\"\"(id INTEGER PRIMARY KEY, path TEXT);");
    /* In the folder, a deeper folder, a folder whose name starts the same, the folder's name as a file, and elsewhere. */
    static const char *const paths[] = {
        "/mnt/sd_0/Music/Café/01 Ça.flac", "/mnt/sd_0/Music/Café/Disc 2/01 Œuvre.flac", "/mnt/sd_0/Music/Cafés/01.flac",
        "/mnt/sd_0/Music/Café.flac", "/mnt/sd_0/Music/Other/01.flac",
    };
    for (int i = 0; i < 5; i++) {
        static const char *const tables[] = {"FAVOURITES", "PLAY_COUNTS", "PLAY_HISTORY", "M3U_Été \"live\""};
        for (int t = 0; t < 4; t++) {
            char sql[300];
            snprintf(sql, sizeof(sql), t == 1 ? "INSERT INTO %s(path, count) VALUES(?1, 5)" : "INSERT INTO %s(path) VALUES(?1)",
                     quote(tables[t]));
            sqlite3_stmt *q = NULL;
            sqlite3_prepare_v2(db, sql, -1, &q, NULL);
            sqlite3_bind_text(q, 1, paths[i], -1, SQLITE_TRANSIENT);
            sqlite3_step(q);
            sqlite3_finalize(q);
        }
    }
}

int main(void) {
    if (sqlite3_open(":memory:", &db) != SQLITE_OK) {
        printf("  FAIL no database\n");
        return 1;
    }
    const char *pl = "M3U_Été \"live\"";

    /* A folder with an accent moved under a name of another length, in bytes and in characters. */
    fill();
    check("folder moved: playlist rows", paths_follow(db, pl, "/mnt/sd_0/Music/Café", "/mnt/sd_0/Music/Ünïcödé Ålbum", false) == 2);
    check("folder moved: favourites", paths_follow(db, "FAVOURITES", "/mnt/sd_0/Music/Café", "/mnt/sd_0/Music/Ünïcödé Ålbum", true) == 2);
    check("folder moved: play counts", paths_follow(db, "PLAY_COUNTS", "/mnt/sd_0/Music/Café", "/mnt/sd_0/Music/Ünïcödé Ålbum", true) == 2);
    check("folder moved: history", paths_follow(db, "PLAY_HISTORY", "/mnt/sd_0/Music/Café", "/mnt/sd_0/Music/Ünïcödé Ålbum", false) == 2);
    static const char *const all[] = {"FAVOURITES", "PLAY_COUNTS", "PLAY_HISTORY", "M3U_Été \"live\""};
    for (int t = 0; t < 4; t++) {
        char name[200];
        snprintf(name, sizeof(name), "%s: the song is at its new path, whole", all[t]);
        check(name, has(all[t], "/mnt/sd_0/Music/Ünïcödé Ålbum/01 Ça.flac") == 1 &&
                        has(all[t], "/mnt/sd_0/Music/Ünïcödé Ålbum/Disc 2/01 Œuvre.flac") == 1 &&
                        has(all[t], "/mnt/sd_0/Music/Café/01 Ça.flac") == 0);
        snprintf(name, sizeof(name), "%s: Cafés, Café.flac and Other are left", all[t]);
        check(name, has(all[t], "/mnt/sd_0/Music/Cafés/01.flac") == 1 && has(all[t], "/mnt/sd_0/Music/Café.flac") == 1 &&
                        has(all[t], "/mnt/sd_0/Music/Other/01.flac") == 1);
    }

    /* Moved back to ASCII from an accented name, the other way round. */
    check("folder moved back to ASCII", paths_follow(db, pl, "/mnt/sd_0/Music/Ünïcödé Ålbum", "/mnt/sd_0/Music/Plain", false) == 2 &&
                                            has(pl, "/mnt/sd_0/Music/Plain/01 Ça.flac") == 1 &&
                                            has(pl, "/mnt/sd_0/Music/Plain/Disc 2/01 Œuvre.flac") == 1);

    /* A single song with an accent: its own path only. */
    check("song moved", paths_follow(db, pl, "/mnt/sd_0/Music/Café.flac", "/mnt/sd_0/Music/Other/Café.flac", false) == 1 &&
                            has(pl, "/mnt/sd_0/Music/Other/Café.flac") == 1 && has(pl, "/mnt/sd_0/Music/Café.flac") == 0);

    /* One row a path: a row already at the new path gives way. */
    fill();
    exec("INSERT INTO PLAY_COUNTS(path, count) VALUES('/mnt/sd_0/Music/Naïve/01 Ça.flac', 1)");
    check("one a path: the moved row replaces the one there",
          paths_follow(db, "PLAY_COUNTS", "/mnt/sd_0/Music/Café", "/mnt/sd_0/Music/Naïve", true) == 2 &&
              has("PLAY_COUNTS", "/mnt/sd_0/Music/Naïve/01 Ça.flac") == 1 &&
              count_of("PLAY_COUNTS", "/mnt/sd_0/Music/Naïve/01 Ça.flac") == 5);

    /* Deleted: the folder's songs go, the rest stay. */
    fill();
    for (int t = 0; t < 4; t++) {
        char name[200];
        snprintf(name, sizeof(name), "%s: folder deleted", all[t]);
        check(name, paths_follow(db, all[t], "/mnt/sd_0/Music/Café", NULL, t < 2) == 2 &&
                        has(all[t], "/mnt/sd_0/Music/Café/01 Ça.flac") == 0 &&
                        has(all[t], "/mnt/sd_0/Music/Café/Disc 2/01 Œuvre.flac") == 0 &&
                        has(all[t], "/mnt/sd_0/Music/Cafés/01.flac") == 1 && has(all[t], "/mnt/sd_0/Music/Café.flac") == 1 &&
                        has(all[t], "/mnt/sd_0/Music/Other/01.flac") == 1);
    }
    check("song deleted", paths_follow(db, "FAVOURITES", "/mnt/sd_0/Music/Café.flac", NULL, true) == 1 &&
                              has("FAVOURITES", "/mnt/sd_0/Music/Café.flac") == 0 && has("FAVOURITES", "/mnt/sd_0/Music/Cafés/01.flac") == 1);

    /* Names a LIKE would read as patterns are plain text here. */
    exec("INSERT INTO FAVOURITES(path) VALUES('/mnt/sd_0/Music/100% _é_/a.flac'), ('/mnt/sd_0/Music/100x Xé_/a.flac')");
    check("% and _ are plain", paths_follow(db, "FAVOURITES", "/mnt/sd_0/Music/100% _é_", NULL, true) == 1 &&
                                   has("FAVOURITES", "/mnt/sd_0/Music/100x Xé_/a.flac") == 1);

    /* What cannot be done says so. */
    check("no such table", paths_follow(db, "M3U_none", "/mnt/sd_0/Music/Café", NULL, false) == -1);
    check("no path", paths_follow(db, "FAVOURITES", "", NULL, true) == -1);

    sqlite3_close(db);
    printf(failures ? "OASIS_PATHS_FOLLOW_FAIL %d\n" : "OASIS_PATHS_FOLLOW_OK\n", failures);
    return failures ? 1 : 0;
}
