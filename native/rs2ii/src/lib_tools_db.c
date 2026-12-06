/* Statistics and Duplicates (D291) from Sonix's library database: see lib_tools.h. Read-only, and the database is
 * closed before the card is looked at, so a scan is never kept waiting on the reading. */
#include "lib_tools.h"
#include "src/system/db/sqlite3.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static sqlite3 *open_library(const char *db_file) {
    sqlite3 *db = NULL;
    if (!db_file || !db_file[0] || sqlite3_open_v2(db_file, &db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        sqlite3_close(db);
        return NULL;
    }
    sqlite3_busy_timeout(db, 3000);
    return db;
}
static const char *text(sqlite3_stmt *q, int column) {
    const char *s = (const char *)sqlite3_column_text(q, column);
    return s ? s : "";
}
/* A cue sheet's track is "x.cue?track=3": its file is the sheet. */
static size_t file_part(const char *path) {
    const char *mark = strstr(path, "?track=");
    return mark ? (size_t)(mark - path) : strlen(path);
}
bool tools_db_stats(const char *db_file, ToolsStats *out, void (*progress)(const ToolsStats *now, void *user), void *user,
                    volatile const bool *stop) {
    memset(out, 0, sizeof(*out));
    sqlite3 *db = open_library(db_file);
    if (!db)
        return false;
    sqlite3_stmt *q = NULL;
    char **files = NULL;
    int cap = 0;
    bool ok = sqlite3_prepare_v2(db, "SELECT path, size, sample_rate, bit, format FROM MEDIA_TABLE ORDER BY path", -1, &q,
                                 NULL) == SQLITE_OK;
    while (ok && sqlite3_step(q) == SQLITE_ROW) {
        if (stop && *stop) {
            ok = false;
            break;
        }
        const char *path = text(q, 0);
        size_t n = file_part(path);
        tools_count(out, sqlite3_column_int(q, 4), path, sqlite3_column_int(q, 2), sqlite3_column_int(q, 3));
        if (out->files && strlen(files[out->files - 1]) == n && !strncmp(files[out->files - 1], path, n))
            continue; /* the sheet already counted */
        if (out->files == cap) {
            int more = cap ? cap * 2 : 1024;
            char **f = realloc(files, (size_t)more * sizeof(*f));
            if (!f) {
                ok = false;
                break;
            }
            files = f;
            cap = more;
        }
        char *file = malloc(n + 1);
        if (!file) {
            ok = false;
            break;
        }
        memcpy(file, path, n);
        file[n] = 0;
        files[out->files++] = file;
        out->bytes += sqlite3_column_int64(q, 1);
    }
    sqlite3_finalize(q);
    sqlite3_close(db);
    if (ok)
        tools_sort(out);
    if (ok && progress)
        progress(out, user);
    struct stat st;
    for (int i = 0; ok && i < out->files; i++) {
        if (stop && *stop)
            ok = false;
        else {
            if (stat(files[i], &st))
                out->missing++;
            out->checked++;
            if (progress && (out->checked % 100 == 0 || out->checked == out->files))
                progress(out, user);
        }
    }
    for (int i = 0; i < out->files; i++)
        free(files[i]);
    free(files);
    return ok;
}
int tools_db_copies(const char *db_file, ToolsCopy **out) {
    *out = NULL;
    sqlite3 *db = open_library(db_file);
    if (!db)
        return -1;
    sqlite3_stmt *q = NULL;
    ToolsCopy *c = NULL;
    int n = 0, cap = 0;
    bool ok = sqlite3_prepare_v2(db, "SELECT path, name, artist, size, sample_rate, bit, format FROM MEDIA_TABLE", -1, &q,
                                 NULL) == SQLITE_OK;
    while (ok && sqlite3_step(q) == SQLITE_ROW) {
        if (n == cap) {
            int more = cap ? cap * 2 : 1024;
            ToolsCopy *m = realloc(c, (size_t)more * sizeof(*m));
            if (!m) {
                ok = false;
                break;
            }
            c = m;
            cap = more;
        }
        ToolsCopy *t = &c[n];
        memset(t, 0, sizeof(*t));
        const char *title = text(q, 1), *artist = text(q, 2);
        size_t tl = strlen(title), al = strlen(artist);
        t->path = strdup(text(q, 0));
        t->title = strdup(title);
        t->artist = strdup(artist);
        t->key = malloc(tl * 2 + al * 2 + 2); /* folded, nothing grows past two bytes for one */
        if (!t->path || !t->title || !t->artist || !t->key) {
            free(t->path);
            free(t->title);
            free(t->artist);
            free(t->key);
            ok = false;
            break;
        }
        tools_fold(title, t->key, tl * 2 + 1);
        size_t at = strlen(t->key);
        t->key[at++] = '|';
        tools_fold(artist, t->key + at, al * 2 + 1);
        if (!t->key[0] || (t->key[0] == '|' && !t->key[1]))
            t->key[0] = 0; /* nothing to compare by */
        t->bytes = sqlite3_column_int64(q, 3);
        t->rate = sqlite3_column_int(q, 4);
        t->bits = sqlite3_column_int(q, 5);
        t->code = sqlite3_column_int(q, 6);
        t->seconds = -1;
        t->group = -1;
        n++;
    }
    sqlite3_finalize(q);
    sqlite3_close(db);
    if (!ok) {
        tools_copies_free(c, n);
        return -1;
    }
    *out = c;
    return n;
}
