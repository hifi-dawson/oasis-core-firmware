/* The second card's entries in the library (D411). See second_card.h. */
#include "second_card.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "src/system/db/sqlite3.h"

#define CARDS_KEPT "8" /* cards whose entries wait: past that, the one away the longest is let go */

/* Sonix's tables with a row for each path (library.c). */
static const char *const ROWS[] = {"MEDIA_TABLE", "FOLDER_TABLE", "CUE_STATE", "ARTIST_LINK", "ALBUM_ARTIST_LINK", "GENRE_LINK"};
/* And the names filed from them: what of each a card's songs use, and what nothing uses any more (prune_names()). A name
 * is kept with the card even where the other card has it too, as that one may have lost it by the time this is back. */
#define UNDER "m.path >= ?1 AND m.path < ?2"
static const struct {
    const char *table, *used, *unused;
} NAMES[] = {
    {"ARTIST_TABLE",
     "EXISTS(SELECT 1 FROM MEDIA_TABLE m WHERE m.artist = ARTIST_TABLE.artist AND " UNDER ") OR "
     "EXISTS(SELECT 1 FROM ARTIST_LINK m WHERE m.artist = ARTIST_TABLE.artist AND " UNDER ")",
     "NOT EXISTS(SELECT 1 FROM MEDIA_TABLE m WHERE m.artist = ARTIST_TABLE.artist) AND "
     "NOT EXISTS(SELECT 1 FROM ARTIST_LINK m WHERE m.artist = ARTIST_TABLE.artist)"},
    {"ALBUM_ARTIST_TABLE",
     "EXISTS(SELECT 1 FROM MEDIA_TABLE m WHERE m.album_artist = ALBUM_ARTIST_TABLE.album_artist AND " UNDER ") OR "
     "EXISTS(SELECT 1 FROM ALBUM_ARTIST_LINK m WHERE m.album_artist = ALBUM_ARTIST_TABLE.album_artist AND " UNDER ")",
     "NOT EXISTS(SELECT 1 FROM MEDIA_TABLE m WHERE m.album_artist = ALBUM_ARTIST_TABLE.album_artist) AND "
     "NOT EXISTS(SELECT 1 FROM ALBUM_ARTIST_LINK m WHERE m.album_artist = ALBUM_ARTIST_TABLE.album_artist)"},
    {"GENRE_TABLE",
     "genre IN (SELECT m.genre FROM MEDIA_TABLE m WHERE " UNDER ") OR genre IN (SELECT m.genre FROM GENRE_LINK m WHERE " UNDER ")",
     "genre NOT IN (SELECT m.genre FROM MEDIA_TABLE m WHERE m.genre IS NOT NULL) AND "
     "genre NOT IN (SELECT m.genre FROM GENRE_LINK m WHERE m.genre IS NOT NULL)"},
    {"ALBUM_TABLE", "EXISTS(SELECT 1 FROM MEDIA_TABLE m WHERE m.album = ALBUM_TABLE.album AND " UNDER ")",
     "NOT EXISTS(SELECT 1 FROM MEDIA_TABLE m WHERE m.album = ALBUM_TABLE.album)"},
    {"ALBUM_GROUP_TABLE",
     "EXISTS(SELECT 1 FROM MEDIA_TABLE m WHERE m.album = ALBUM_GROUP_TABLE.album AND m.album_key = ALBUM_GROUP_TABLE.album_key AND " UNDER ")",
     "NOT EXISTS(SELECT 1 FROM MEDIA_TABLE m WHERE m.album = ALBUM_GROUP_TABLE.album AND m.album_key = ALBUM_GROUP_TABLE.album_key)"},
};
#define ROW_TABLES (int)(sizeof(ROWS) / sizeof(ROWS[0]))
#define NAME_TABLES (int)(sizeof(NAMES) / sizeof(NAMES[0]))
static const char *table_at(int i) { return i < ROW_TABLES ? ROWS[i] : NAMES[i - ROW_TABLES].table; }

typedef struct {
    sqlite3 *db;
    char under[300], past[300]; /* "/data/mnt/sd_1/", and the first text past everything under it */
} Place;

/* One statement: ?1 and ?2 the place, ?3 a card. The rows it changed in changed, where asked. */
static bool run(const Place *p, const char *card, int *changed, const char *sql) {
    sqlite3_stmt *q = NULL;
    if (sqlite3_prepare_v2(p->db, sql, -1, &q, NULL) != SQLITE_OK) {
        fprintf(stderr, "second card: %s: %s\n", sqlite3_errmsg(p->db), sql);
        return false;
    }
    int binds = sqlite3_bind_parameter_count(q);
    if (binds >= 1)
        sqlite3_bind_text(q, 1, p->under, -1, SQLITE_STATIC);
    if (binds >= 2)
        sqlite3_bind_text(q, 2, p->past, -1, SQLITE_STATIC);
    if (binds >= 3)
        sqlite3_bind_text(q, 3, card ? card : "", -1, SQLITE_TRANSIENT);
    bool ok = sqlite3_step(q) == SQLITE_DONE;
    if (!ok)
        fprintf(stderr, "second card: %s: %s\n", sqlite3_errmsg(p->db), sql);
    if (ok && changed)
        *changed = sqlite3_changes(p->db);
    sqlite3_finalize(q);
    return ok;
}
static bool run_text(const Place *p, const char *card, int *changed, char *sql) { /* sql from sqlite3_mprintf, freed */
    bool ok = sql && run(p, card, changed, sql);
    sqlite3_free(sql);
    return ok;
}
/* The first column of the first row, "" for none. */
static bool text_of(const Place *p, const char *sql, const char *card, char *out, size_t size) {
    sqlite3_stmt *q = NULL;
    out[0] = 0;
    bool found = false;
    if (sqlite3_prepare_v2(p->db, sql, -1, &q, NULL) == SQLITE_OK) {
        if (card)
            sqlite3_bind_text(q, 1, card, -1, SQLITE_STATIC);
        if (sqlite3_step(q) == SQLITE_ROW) {
            const char *text = (const char *)sqlite3_column_text(q, 0);
            snprintf(out, size, "%s", text ? text : "");
            found = true;
        }
    }
    sqlite3_finalize(q);
    return found;
}
static bool has_table(const Place *p, const char *name) {
    char seen[8];
    return text_of(p, "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = ?1", name, seen, sizeof(seen));
}
/* A table's columns as a list for SQL, or NULL. The waiting table is made, and given any of them it has not: one set
 * aside by an earlier version comes back with nothing in a newer column, as Sonix's own does when it gains one. */
static char *columns(const Place *p, const char *table, bool waiting) {
    sqlite3_stmt *q = NULL;
    char *list = NULL, *sql = sqlite3_mprintf("PRAGMA table_info(%s)", table);
    bool ok = sql && sqlite3_prepare_v2(p->db, sql, -1, &q, NULL) == SQLITE_OK;
    sqlite3_free(sql);
    if (ok && waiting)
        ok = run_text(p, NULL, NULL, sqlite3_mprintf("CREATE TABLE IF NOT EXISTS AWAY_%s(card TEXT NOT NULL)", table));
    while (ok && sqlite3_step(q) == SQLITE_ROW) {
        const char *name = (const char *)sqlite3_column_text(q, 1);
        char *more = sqlite3_mprintf("%s%s\"%w\"", list ? list : "", list ? ", " : "", name);
        sqlite3_free(list);
        list = more;
        ok = list != NULL;
        if (ok && waiting) {
            char away[80];
            snprintf(away, sizeof(away), "AWAY_%s", table);
            if (sqlite3_table_column_metadata(p->db, NULL, away, name, NULL, NULL, NULL, NULL, NULL) != SQLITE_OK)
                ok = run_text(p, NULL, NULL, sqlite3_mprintf("ALTER TABLE AWAY_%s ADD COLUMN \"%w\"", table, name));
        }
    }
    sqlite3_finalize(q);
    if (!ok) {
        sqlite3_free(list);
        return NULL;
    }
    return list;
}
static bool waiting_drop(const Place *p, const char *card) {
    for (int i = 0; i < ROW_TABLES + NAME_TABLES; i++) {
        char away[80];
        snprintf(away, sizeof(away), "AWAY_%s", table_at(i));
        if (has_table(p, away) && !run_text(p, card, NULL, sqlite3_mprintf("DELETE FROM %s WHERE card = ?3", away)))
            return false;
    }
    return run(p, card, NULL, "DELETE FROM SECOND_CARDS WHERE card = ?3");
}
/* Nothing of the place in the library, nor a name only it used. */
static bool live_drop(const Place *p) {
    for (int i = 0; i < ROW_TABLES; i++)
        if (has_table(p, ROWS[i]) && !run_text(p, NULL, NULL, sqlite3_mprintf("DELETE FROM %s WHERE path >= ?1 AND path < ?2", ROWS[i])))
            return false;
    for (int i = 0; i < NAME_TABLES; i++)
        if (has_table(p, NAMES[i].table) &&
            !run_text(p, NULL, NULL, sqlite3_mprintf("DELETE FROM %s WHERE %s", NAMES[i].table, NAMES[i].unused)))
            return false;
    return true;
}
/* The playlists' songs on the card, hidden: Sonix shows an entry that is there or that the library has (PLAYLIST_SHOWN),
 * so they are back as soon as the library has them. A playlist is a table with a path and whether it was there. */
static bool playlists_hide(const Place *p) {
    sqlite3_stmt *q = NULL;
    bool ok = sqlite3_prepare_v2(p->db, "SELECT name FROM sqlite_master WHERE type = 'table'", -1, &q, NULL) == SQLITE_OK;
    char *todo = NULL;
    while (ok && sqlite3_step(q) == SQLITE_ROW) {
        const char *name = (const char *)sqlite3_column_text(q, 0);
        if (sqlite3_table_column_metadata(p->db, NULL, name, "present", NULL, NULL, NULL, NULL, NULL) != SQLITE_OK ||
            sqlite3_table_column_metadata(p->db, NULL, name, "path", NULL, NULL, NULL, NULL, NULL) != SQLITE_OK)
            continue;
        char *more = sqlite3_mprintf("%sUPDATE \"%w\" SET present = 0 WHERE path >= %Q AND path < %Q AND present <> 0;",
                                     todo ? todo : "", name, p->under, p->past);
        sqlite3_free(todo);
        todo = more;
        ok = todo != NULL;
    }
    sqlite3_finalize(q);
    ok = ok && (!todo || sqlite3_exec(p->db, todo, NULL, NULL, NULL) == SQLITE_OK);
    sqlite3_free(todo);
    return ok;
}
/* Whether Sonix says by which rule the library's sort keys were written (COUNT_TABLE.keys, D412). A card's songs wait
 * with theirs: while the two are the same, the library still says so once they are back, and nothing is written again. */
static bool keys_said(const Place *p) {
    return sqlite3_table_column_metadata(p->db, NULL, "COUNT_TABLE", "keys", NULL, NULL, NULL, NULL, NULL) == SQLITE_OK &&
           (sqlite3_table_column_metadata(p->db, NULL, "SECOND_CARDS", "keys", NULL, NULL, NULL, NULL, NULL) == SQLITE_OK ||
            run(p, NULL, NULL, "ALTER TABLE SECOND_CARDS ADD COLUMN keys INT"));
}
static bool count_again(const Place *p) {
    char keys[16] = "";
    bool said = keys_said(p);
    if (said)
        text_of(p, "SELECT keys FROM COUNT_TABLE", NULL, keys, sizeof(keys));
    return run(p, NULL, NULL, "DELETE FROM COUNT_TABLE") &&
           run(p, keys, NULL,
               said ? "INSERT INTO COUNT_TABLE(cn, keys) SELECT COUNT(*), nullif(?3, '') FROM MEDIA_TABLE"
                    : "INSERT INTO COUNT_TABLE(cn) SELECT COUNT(*) FROM MEDIA_TABLE");
}
static bool set_aside(const Place *p, const char *card, int *songs) {
    if (!waiting_drop(p, card))
        return false;
    for (int i = NAME_TABLES + ROW_TABLES - 1; i >= 0; i--) { /* the names first, while the rows that say whose they are stand */
        const char *table = table_at(i);
        if (!has_table(p, table))
            continue;
        char *cols = columns(p, table, true);
        if (!cols)
            return false;
        int n = 0;
        bool ok = run_text(p, card, &n,
                           sqlite3_mprintf("INSERT INTO AWAY_%s(card, %s) SELECT ?3, %s FROM %s WHERE %s", table, cols, cols, table,
                                           i < ROW_TABLES ? "path >= ?1 AND path < ?2" : NAMES[i - ROW_TABLES].used));
        sqlite3_free(cols);
        if (!ok)
            return false;
        if (i == 0)
            *songs = n;
    }
    return live_drop(p) && playlists_hide(p) &&
           run(p, card, NULL,
               "INSERT INTO SECOND_CARDS(card, at, rules) VALUES(?3, (SELECT ifnull(max(at), 0) + 1 FROM SECOND_CARDS), "
               "(SELECT rules FROM ORGANIZE_STATE WHERE id = 0))") &&
           (!keys_said(p) || run(p, card, NULL, "UPDATE SECOND_CARDS SET keys = (SELECT keys FROM COUNT_TABLE) WHERE card = ?3"));
}
static bool bring_back(const Place *p, const char *card, SecondCard *out) {
    if (!live_drop(p)) /* nothing should be there: whatever is, is not this card's */
        return false;
    char seen[8];
    out->known = text_of(p, "SELECT 1 FROM SECOND_CARDS WHERE card = ?1", card, seen, sizeof(seen));
    if (!out->known)
        return true;
    for (int i = 0; i < ROW_TABLES + NAME_TABLES; i++) {
        const char *table = table_at(i);
        if (!has_table(p, table))
            continue;
        char *cols = columns(p, table, true);
        int n = 0;
        bool ok = cols && run_text(p, card, &n,
                                   sqlite3_mprintf("INSERT OR IGNORE INTO %s(%s) SELECT %s FROM AWAY_%s WHERE card = ?3", table, cols,
                                                   cols, table));
        sqlite3_free(cols);
        if (!ok)
            return false;
        if (i == 0)
            out->back = n;
    }
    /* Filed by other rules than the library is now (artists split, albums joined): a signature that is nobody's has
     * Sonix file it all again (organized_as_set()), which reads no song. */
    return run(p, card, NULL,
               "INSERT OR REPLACE INTO ORGANIZE_STATE(id, rules) SELECT 0, 'second card' FROM SECOND_CARDS WHERE card = ?3 AND "
               "rules IS NOT (SELECT rules FROM ORGANIZE_STATE WHERE id = 0)") &&
           (!keys_said(p) || run(p, card, NULL,
                                 "UPDATE COUNT_TABLE SET keys = NULL WHERE keys IS NOT (SELECT keys FROM SECOND_CARDS WHERE card = ?3)")) &&
           waiting_drop(p, card);
}
static bool place_open(Place *p, const char *db_path, const char *root, bool make) {
    snprintf(p->under, sizeof(p->under), "%s/", root);
    snprintf(p->past, sizeof(p->past), "%s0", root); /* '0' is the character after '/' */
    if (sqlite3_open_v2(db_path, &p->db, SQLITE_OPEN_READWRITE | (make ? SQLITE_OPEN_CREATE : 0), NULL) != SQLITE_OK)
        return false;
    sqlite3_busy_timeout(p->db, 3000);
    sqlite3_exec(p->db, "PRAGMA cache_size=-1024; PRAGMA temp_store=MEMORY", NULL, NULL, NULL);
    return true;
}

bool second_card_follow(const char *db_path, const char *root, const char *card, SecondCard *out) {
    SecondCard none = {0};
    *out = none;
    if (!card)
        card = "";
    if (!card[0] && access(db_path, F_OK))
        return true;
    Place p = {0};
    bool ok = place_open(&p, db_path, root, card[0]);
    out->used = ok && has_table(&p, "SECOND_CARD");
    if (ok && (card[0] || out->used)) {
        char was[200] = "";
        if (out->used)
            text_of(&p, "SELECT card FROM SECOND_CARD WHERE id = 0", NULL, was, sizeof(was));
        if (strcmp(was, card)) {
            ok = sqlite3_exec(p.db,
                              "BEGIN IMMEDIATE;"
                              "CREATE TABLE IF NOT EXISTS SECOND_CARD(id INT PRIMARY KEY, card TEXT);"
                              "CREATE TABLE IF NOT EXISTS SECOND_CARDS(card TEXT PRIMARY KEY, at INT, rules TEXT);"
                              "CREATE TABLE IF NOT EXISTS ORGANIZE_STATE(id INT PRIMARY KEY, rules TEXT);", /* as Sonix's */
                              NULL, NULL, NULL) == SQLITE_OK;
            ok = ok && (!was[0] || set_aside(&p, was, &out->set_aside));
            ok = ok && (!card[0] || bring_back(&p, card, out));
            ok = ok && run(&p, card, NULL, "INSERT OR REPLACE INTO SECOND_CARD(id, card) VALUES(0, ?3)");
            char old[200];
            while (ok && text_of(&p, "SELECT card FROM SECOND_CARDS ORDER BY at DESC LIMIT 1 OFFSET " CARDS_KEPT, NULL, old, sizeof(old)))
                ok = waiting_drop(&p, old);
            if (ok && has_table(&p, "COUNT_TABLE") && has_table(&p, "MEDIA_TABLE"))
                ok = count_again(&p);
            ok = ok && sqlite3_exec(p.db, "COMMIT", NULL, NULL, NULL) == SQLITE_OK;
            if (ok) {
                out->used = true;
                out->came = card[0] != 0;
            } else {
                fprintf(stderr, "second card: left as it was: %s\n", sqlite3_errmsg(p.db));
                sqlite3_exec(p.db, "ROLLBACK", NULL, NULL, NULL);
                out->set_aside = out->back = 0;
                out->known = false;
            }
        }
    }
    char seen[8];
    out->waiting = out->used && text_of(&p, "SELECT 1 FROM SECOND_CARDS LIMIT 1", NULL, seen, sizeof(seen));
    sqlite3_close(p.db);
    return ok;
}
bool second_card_forget(const char *db_path) {
    Place p = {0};
    if (access(db_path, F_OK))
        return true;
    bool ok = place_open(&p, db_path, "", false);
    if (ok && has_table(&p, "SECOND_CARDS")) {
        ok = sqlite3_exec(p.db, "BEGIN IMMEDIATE", NULL, NULL, NULL) == SQLITE_OK;
        char card[200];
        while (ok && text_of(&p, "SELECT card FROM SECOND_CARDS LIMIT 1", NULL, card, sizeof(card)))
            ok = waiting_drop(&p, card);
        ok = ok && sqlite3_exec(p.db, "COMMIT", NULL, NULL, NULL) == SQLITE_OK; /* else undone as it closes */
    }
    sqlite3_close(p.db);
    return ok;
}
