/* A card from a player that mounts it somewhere else (D329). See card_paths.h. */
#include "card_paths.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "src/system/db/sqlite3.h"

/* Where the players Oasis runs on have the card (device.c's rows), and HiBy's other two names for the same place. */
static const char *const ROOTS[] = {"/mnt/sd_0", "/mnt/mmc", "/usr/data/mnt/sd_0", "/data/mnt/sd_0"};
#define ROOT_COUNT (sizeof(ROOTS) / sizeof(ROOTS[0]))

/* The columns that hold a path, in the library's tables, the playlists', the books' and the podcasts'. */
static const char *const COLUMNS[] = {"path", "audio", "book", "file", "resume_file"};
#define COLUMN_COUNT (sizeof(COLUMNS) / sizeof(COLUMNS[0]))

/* Lists Oasis keeps as text on the card: one path to a line, at the start of a field. */
static const char *const LISTS[] = {"queue.txt",     "replaygain.txt", "favorites.txt",
                                    "ratings.txt",   "playlists.txt",  "pins.txt"};

#define TABLES_MAX 512
typedef struct {
    char *name; /* quoted, as SQL wants it */
    bool has[COLUMN_COUNT];
} Table;

/* A statement that may not apply here (a library from before a table or a column): whether it ran. `from` and `to` are
 * bound as ?1 ("/mnt/mmc/"), ?2 (the first text past everything under it, "/mnt/mmc0") and ?3 ("/mnt/sd_0/"). */
static bool run(sqlite3 *db, const char *from, const char *to, int *changed, const char *sql) {
    char under[64], past[64], here[600];
    snprintf(under, sizeof(under), "%s/", from);
    snprintf(past, sizeof(past), "%s0", from); /* '0' is the character after '/' */
    snprintf(here, sizeof(here), "%s/", to);
    sqlite3_stmt *q = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &q, NULL) != SQLITE_OK) {
        sqlite3_finalize(q);
        return false;
    }
    sqlite3_bind_text(q, 1, under, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(q, 2, past, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(q, 3, here, -1, SQLITE_TRANSIENT);
    bool ok = sqlite3_step(q) == SQLITE_DONE;
    if (ok && changed)
        *changed += sqlite3_changes(db);
    sqlite3_finalize(q);
    return ok;
}
static bool run_on(sqlite3 *db, const char *from, const char *to, int *changed, const char *format, const char *table,
                   const char *column) {
    char sql[1400];
    if (snprintf(sql, sizeof(sql), format, table, column, column, column, column) >= (int)sizeof(sql))
        return false;
    return run(db, from, to, changed, sql);
}
/* Whether a statement finds a row. */
static bool any(sqlite3 *db, const char *from, const char *format, const char *table, const char *column) {
    char sql[1200], under[64], past[64];
    snprintf(under, sizeof(under), "%s/", from);
    snprintf(past, sizeof(past), "%s0", from);
    sqlite3_stmt *q = NULL;
    bool found = false;
    if (snprintf(sql, sizeof(sql), format, table, column, column) < (int)sizeof(sql) &&
        sqlite3_prepare_v2(db, sql, -1, &q, NULL) == SQLITE_OK) {
        sqlite3_bind_text(q, 1, under, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(q, 2, past, -1, SQLITE_TRANSIENT);
        found = sqlite3_step(q) == SQLITE_ROW;
    }
    sqlite3_finalize(q);
    return found;
}

static char *quoted(const char *name) {
    char *out = malloc(strlen(name) * 2 + 3);
    if (!out)
        return NULL;
    size_t at = 0;
    out[at++] = '"';
    for (const char *c = name; *c; c++) {
        if (*c == '"')
            out[at++] = '"';
        out[at++] = *c;
    }
    out[at++] = '"';
    out[at] = 0;
    return out;
}
/* The database's tables that hold a path, and in which columns; the number of them, or -1. */
static int tables_of(sqlite3 *db, Table *tables) {
    int count = 0;
    sqlite3_stmt *q = NULL;
    if (sqlite3_prepare_v2(db, "SELECT name FROM sqlite_master WHERE type = 'table' AND substr(name, 1, 7) <> 'sqlite_'", -1, &q,
                           NULL) != SQLITE_OK) {
        sqlite3_finalize(q);
        return -1;
    }
    int step;
    while ((step = sqlite3_step(q)) == SQLITE_ROW && count < TABLES_MAX) {
        const char *name = (const char *)sqlite3_column_text(q, 0);
        Table t = {.name = name ? quoted(name) : NULL};
        if (!t.name)
            continue;
        char sql[1100];
        sqlite3_stmt *c = NULL;
        bool any_column = false;
        if (snprintf(sql, sizeof(sql), "PRAGMA table_info(%s)", t.name) < (int)sizeof(sql) &&
            sqlite3_prepare_v2(db, sql, -1, &c, NULL) == SQLITE_OK)
            while (sqlite3_step(c) == SQLITE_ROW) {
                const char *column = (const char *)sqlite3_column_text(c, 1);
                for (size_t i = 0; column && i < COLUMN_COUNT; i++)
                    if (!strcmp(column, COLUMNS[i]))
                        any_column = t.has[i] = true;
            }
        sqlite3_finalize(c);
        if (any_column)
            tables[count++] = t;
        else
            free(t.name);
    }
    sqlite3_finalize(q);
    return step == SQLITE_ROW || step == SQLITE_DONE ? count : -1;
}
static void tables_free(Table *tables, int count) {
    for (int i = 0; i < count; i++)
        free(tables[i].name);
}
static bool has_table(const Table *tables, int count, const char *name) {
    char want[64];
    snprintf(want, sizeof(want), "\"%s\"", name);
    for (int i = 0; i < count; i++)
        if (!strcmp(tables[i].name, want))
            return true;
    return false;
}

/* Sonix's key for an album whose tracks name no artist is its folder's (library.c, album_key): a hash of the folder's
 * path, ASCII case dropped, after a "d". */
static void folder_key(sqlite3_context *ctx, int argc, sqlite3_value **argv) {
    const char *path = argc > 0 ? (const char *)sqlite3_value_text(argv[0]) : NULL;
    const char *end = path ? strrchr(path, '/') : NULL;
    unsigned h = 2166136261u;
    for (const char *p = path ? path : ""; *p && p != end; p++)
        h = (h ^ (unsigned char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p)) * 16777619u;
    char key[16];
    snprintf(key, sizeof(key), "d%08x", h);
    sqlite3_result_text(ctx, key, -1, SQLITE_TRANSIENT);
}

/* One database's rows under `from` made `to`'s. Within a transaction of the caller's; false leaves it to be undone. */
static bool follow_rows(sqlite3 *db, const Table *tables, int count, const char *from, const char *to, int *changed) {
    bool media = has_table(tables, count, "MEDIA_TABLE");
    bool keys = media && run(db, from, to, NULL,
                             "INSERT OR IGNORE INTO temp.card_keys SELECT DISTINCT folder_key(path), folder_key(?3 || substr(path, "
                             "length(?1) + 1)) FROM MEDIA_TABLE WHERE path >= ?1 AND path < ?2 AND album_key LIKE 'd%'");
    /* Where both players have one: the plays on both, the newer place in a book or an episode, else this player's own. */
    static const char *const MERGE[][2] = {
        {"PLAY_COUNTS",
         "UPDATE PLAY_COUNTS SET (plays, last_played) = (SELECT PLAY_COUNTS.plays + o.plays, "
         "max(ifnull(PLAY_COUNTS.last_played, 0), ifnull(o.last_played, 0)) FROM PLAY_COUNTS o "
         "WHERE o.path = ?1 || substr(PLAY_COUNTS.path, length(?3) + 1)) WHERE substr(path, 1, length(?3)) = ?3 AND "
         "EXISTS(SELECT 1 FROM PLAY_COUNTS o WHERE o.path = ?1 || substr(PLAY_COUNTS.path, length(?3) + 1) AND o.path < ?2)"},
        {"AUDIOBOOK_TABLE",
         "DELETE FROM AUDIOBOOK_TABLE WHERE substr(path, 1, length(?3)) = ?3 AND EXISTS(SELECT 1 FROM AUDIOBOOK_TABLE o WHERE "
         "o.path = ?1 || substr(AUDIOBOOK_TABLE.path, length(?3) + 1) AND o.path < ?2 AND "
         "ifnull(o.last_played, 0) > ifnull(AUDIOBOOK_TABLE.last_played, 0))"},
        {"EPISODES",
         "DELETE FROM EPISODES WHERE substr(path, 1, length(?3)) = ?3 AND EXISTS(SELECT 1 FROM EPISODES o WHERE "
         "o.path = ?1 || substr(EPISODES.path, length(?3) + 1) AND o.path < ?2 AND ifnull(o.touched, 0) > ifnull(EPISODES.touched, 0))"},
        /* Not one row a path in these, so a second would be taken: the other player's go where this one's are there. */
        {"MEDIA_TABLE",
         "DELETE FROM MEDIA_TABLE WHERE path >= ?1 AND path < ?2 AND EXISTS(SELECT 1 FROM MEDIA_TABLE o WHERE "
         "o.path = ?3 || substr(MEDIA_TABLE.path, length(?1) + 1))"},
        {"ARTIST_LINK",
         "DELETE FROM ARTIST_LINK WHERE path >= ?1 AND path < ?2 AND EXISTS(SELECT 1 FROM ARTIST_LINK o WHERE "
         "o.path = ?3 || substr(ARTIST_LINK.path, length(?1) + 1))"},
        {"ALBUM_ARTIST_LINK",
         "DELETE FROM ALBUM_ARTIST_LINK WHERE path >= ?1 AND path < ?2 AND EXISTS(SELECT 1 FROM ALBUM_ARTIST_LINK o WHERE "
         "o.path = ?3 || substr(ALBUM_ARTIST_LINK.path, length(?1) + 1))"},
        {"GENRE_LINK",
         "DELETE FROM GENRE_LINK WHERE path >= ?1 AND path < ?2 AND EXISTS(SELECT 1 FROM GENRE_LINK o WHERE "
         "o.path = ?3 || substr(GENRE_LINK.path, length(?1) + 1))"},
    };
    for (size_t i = 0; i < sizeof(MERGE) / sizeof(MERGE[0]); i++)
        if (has_table(tables, count, MERGE[i][0]) && !run(db, from, to, changed, MERGE[i][1]))
            return false;
    for (int t = 0; t < count; t++)
        for (size_t c = 0; c < COLUMN_COUNT; c++) {
            if (!tables[t].has[c])
                continue;
            /* A table with one row a path keeps its own, and the other's goes after. */
            if (!run_on(db, from, to, changed,
                        "UPDATE OR IGNORE %s SET %s = ?3 || substr(%s, length(?1) + 1) WHERE %s >= ?1 AND %s < ?2", tables[t].name,
                        COLUMNS[c]) ||
                !run_on(db, from, to, changed, "DELETE FROM %s WHERE %s >= ?1 AND %s < ?2", tables[t].name, COLUMNS[c]))
                return false;
        }
    if (keys && (!run(db, from, to, NULL,
                      "UPDATE MEDIA_TABLE SET album_key = (SELECT k.now FROM temp.card_keys k WHERE k.was = album_key) "
                      "WHERE album_key IN (SELECT was FROM temp.card_keys)") ||
                 (sqlite3_table_column_metadata(db, NULL, "ALBUM_GROUP_TABLE", "album_key", NULL, NULL, NULL, NULL, NULL) == SQLITE_OK &&
                  (!run(db, from, to, NULL,
                        "UPDATE OR IGNORE ALBUM_GROUP_TABLE SET album_key = (SELECT k.now FROM temp.card_keys k WHERE k.was = album_key) "
                        "WHERE album_key IN (SELECT was FROM temp.card_keys)") ||
                   !run(db, from, to, NULL,
                        "DELETE FROM ALBUM_GROUP_TABLE WHERE album_key IN (SELECT was FROM temp.card_keys)")))))
        return false;
    if (keys && !run(db, from, to, NULL, "DELETE FROM temp.card_keys"))
        return false;
    if (media && sqlite3_table_column_metadata(db, NULL, "COUNT_TABLE", "cn", NULL, NULL, NULL, NULL, NULL) == SQLITE_OK &&
        (!run(db, from, to, NULL, "DELETE FROM COUNT_TABLE") ||
         !run(db, from, to, NULL, "INSERT INTO COUNT_TABLE(cn) SELECT COUNT(*) FROM MEDIA_TABLE")))
        return false;
    return true;
}

typedef struct {
    sqlite3 *db;
    Table *tables;
    int count;
    bool foreign[ROOT_COUNT]; /* holds rows under that player's path */
    bool any;
} Book; /* one of the card's databases */

static void book_close(Book *b) {
    if (b->tables)
        tables_free(b->tables, b->count);
    free(b->tables);
    sqlite3_close(b->db); /* a transaction still open is undone */
    memset(b, 0, sizeof(*b));
}
/* Open, where it is there at all, and looked at for rows of another player's: false when it cannot be read. */
static bool book_open(Book *b, const char *data_dir, const char *name, const char *root) {
    char path[700];
    memset(b, 0, sizeof(*b));
    snprintf(path, sizeof(path), "%s/%s", data_dir, name);
    if (access(path, F_OK))
        return true;
    b->tables = calloc(TABLES_MAX, sizeof(Table));
    if (!b->tables || sqlite3_open_v2(path, &b->db, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK)
        return false;
    sqlite3_busy_timeout(b->db, 1000);
    sqlite3_exec(b->db, "PRAGMA cache_size=-1024; PRAGMA temp_store=MEMORY", NULL, NULL, NULL);
    b->count = tables_of(b->db, b->tables);
    if (b->count < 0) {
        b->count = 0;
        return false;
    }
    for (size_t r = 0; r < ROOT_COUNT; r++) {
        if (!strcmp(ROOTS[r], root))
            continue;
        for (int t = 0; t < b->count && !b->foreign[r]; t++)
            for (size_t c = 0; c < COLUMN_COUNT && !b->foreign[r]; c++)
                b->foreign[r] = b->tables[t].has[c] && any(b->db, ROOTS[r], "SELECT 1 FROM %s WHERE %s >= ?1 AND %s < ?2 LIMIT 1",
                                                           b->tables[t].name, COLUMNS[c]);
        b->any |= b->foreign[r];
    }
    return true;
}
static bool book_begin(Book *b) {
    return !b->any ||
           (sqlite3_exec(b->db, "BEGIN IMMEDIATE", NULL, NULL, NULL) == SQLITE_OK &&
            sqlite3_create_function(b->db, "folder_key", 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC, NULL, folder_key, NULL, NULL) == SQLITE_OK &&
            sqlite3_exec(b->db, "CREATE TEMP TABLE card_keys(was TEXT PRIMARY KEY, now TEXT)", NULL, NULL, NULL) == SQLITE_OK);
}
static bool book_follow(Book *b, const char *root, int *changed) {
    for (size_t r = 0; b->any && r < ROOT_COUNT; r++)
        if (b->foreign[r] && !follow_rows(b->db, b->tables, b->count, ROOTS[r], root, changed))
            return false;
    return true;
}
static bool book_commit(Book *b) { return !b->any || sqlite3_exec(b->db, "COMMIT", NULL, NULL, NULL) == SQLITE_OK; }

/* The place in a line where another player's path begins: at the start of it or of a field. */
static const char *path_in(const char *line, const char *root, const char **which) {
    for (size_t r = 0; r < ROOT_COUNT; r++) {
        if (!strcmp(ROOTS[r], root))
            continue;
        size_t n = strlen(ROOTS[r]);
        for (const char *at = line; (at = strstr(at, ROOTS[r])); at++)
            if (at[n] == '/' && (at == line || strchr("\t =:", at[-1]))) {
                *which = ROOTS[r];
                return at;
            }
    }
    return NULL;
}
/* One of the lists, written again beside itself and put in its place, only where a line of it changes. */
static bool list_follow(const char *data_dir, const char *name, const char *root) {
    char path[700], part[720];
    snprintf(path, sizeof(path), "%s/%s", data_dir, name);
    snprintf(part, sizeof(part), "%s.part", path);
    FILE *in = fopen(path, "r");
    if (!in)
        return true;
    FILE *out = NULL;
    char *line = NULL;
    size_t size = 0;
    bool ok = true, changed = false;
    if (!(out = fopen(part, "w")))
        ok = false;
    while (ok && getline(&line, &size, in) >= 0) {
        const char *which = NULL, *at = path_in(line, root, &which);
        if (at) {
            changed = true;
            ok = fprintf(out, "%.*s%s%s", (int)(at - line), line, root, at + strlen(which)) >= 0;
        } else
            ok = fputs(line, out) >= 0;
    }
    free(line);
    ok = ok && !ferror(in);
    fclose(in);
    if (out) {
        ok = ok && !fflush(out) && !fsync(fileno(out));
        ok = !fclose(out) && ok;
    }
    if (ok && changed)
        ok = !rename(part, path);
    if (!ok || !changed)
        unlink(part);
    return ok;
}

int card_paths_follow(const char *root, const char *data_dir) {
    if (!root || !root[0] || !data_dir || !data_dir[0])
        return 0;
    static const char *const NAMES[] = {"audiobooks.db", "podcasts.db", "library.db"}; /* the library last */
    Book books[3];
    bool ok = true, there = false;
    for (int i = 0; i < 3; i++) {
        ok = book_open(&books[i], data_dir, NAMES[i], root) && ok;
        there |= books[i].any;
    }
    int changed = 0;
    if (ok && there) {
        /* All of them held before any is written, then the lists, and the library last: while it has another player's
         * rows, as after power lost in the middle, the next start does the rest. */
        for (int i = 0; i < 3 && ok; i++)
            ok = book_begin(&books[i]);
        for (int i = 0; i < 3 && ok; i++)
            ok = book_follow(&books[i], root, &changed);
        for (size_t i = 0; i < sizeof(LISTS) / sizeof(LISTS[0]) && ok; i++)
            ok = list_follow(data_dir, LISTS[i], root);
        for (int i = 0; i < 3 && ok; i++)
            ok = book_commit(&books[i]);
    }
    for (int i = 0; i < 3; i++)
        book_close(&books[i]);
    return ok ? changed : -1;
}
