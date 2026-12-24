/* Same song check (D461) from Sonix's library database: see same_song.h. Read-only. */
#include "same_song.h"
#include "src/system/db/sqlite3.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct {
    const char *path;
    uint64_t song;
    int at;
} Going;
/* Paths as Sonix compares them, whose columns are NOCASE: the letters of ASCII alone. */
static int by_path(const void *a, const void *b) {
    const Going *x = a, *y = b;
    int c = strcasecmp(x->path, y->path);
    return c ? c : x->at - y->at;
}
static int by_song(const void *a, const void *b) {
    const Going *x = a, *y = b;
    return x->song != y->song ? (x->song < y->song ? -1 : 1) : x->at - y->at;
}
static const char *text(sqlite3_stmt *q, int column) {
    const char *s = (const char *)sqlite3_column_text(q, column);
    return s ? s : "";
}
static uint64_t song_of(sqlite3_stmt *q, bool by_album_artist) { /* its columns: 0 title, 1 artist, 2 album artist */
    return same_song_key(text(q, 0), text(q, 1), text(q, 2), by_album_artist);
}
/* The first of those with this path, or this song, that isn't past `n`. */
static int first_path(const Going *g, int n, const char *path) {
    int low = 0, high = n;
    while (low < high) {
        int mid = (low + high) / 2;
        if (strcasecmp(g[mid].path, path) < 0)
            low = mid + 1;
        else
            high = mid;
    }
    return low < n && !strcasecmp(g[low].path, path) ? low : -1;
}
static int first_song(const Going *g, int n, uint64_t song) {
    int low = 0, high = n;
    while (low < high) {
        int mid = (low + high) / 2;
        if (g[mid].song < song)
            low = mid + 1;
        else
            high = mid;
    }
    return low < n && g[low].song == song ? low : -1;
}

bool same_songs_in(const char *db_file, const char *playlist, char *const *paths, int count, bool by_album_artist,
                   uint8_t *what, SongsFound *found) {
    memset(found, 0, sizeof(*found));
    sqlite3 *db = NULL;
    sqlite3_stmt *q = NULL;
    /* A playlist is a table of its own, M3U_ and its name (Sonix's library.h). */
    char *sql = sqlite3_mprintf("SELECT p.path FROM \"M3U_%w\" p", playlist);
    char *names = sqlite3_mprintf("SELECT m.name, m.artist, m.album_artist, m.album FROM \"M3U_%w\" p "
                                  "JOIN MEDIA_TABLE m ON m.path = p.path ORDER BY p.idx", playlist);
    Going *g = calloc((size_t)(count > 0 ? count : 1), sizeof(*g));
    bool ok = sql && names && g && db_file && db_file[0] && sqlite3_open_v2(db_file, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK;
    if (ok) {
        sqlite3_busy_timeout(db, 3000);
        ok = sqlite3_prepare_v2(db, sql, -1, &q, NULL) == SQLITE_OK;
    }
    for (int i = 0; ok && i < count; i++) {
        g[i] = (Going){paths[i], 0, i};
        what[i] = SONG_NEW;
    }
    if (ok) {
        qsort(g, (size_t)count, sizeof(*g), by_path);
        for (int i = 1; i < count; i++)
            if (!strcasecmp(g[i].path, g[i - 1].path)) /* given twice */
                what[g[i].at] = SONG_THERE;
        int got;
        while ((got = sqlite3_step(q)) == SQLITE_ROW) {
            int at = first_path(g, count, text(q, 0));
            if (at >= 0)
                what[g[at].at] = SONG_THERE;
        }
        ok = got == SQLITE_DONE;
    }
    sqlite3_finalize(q);
    q = NULL;
    /* The songs of those going in. One the library doesn't have, as a podcast's episode, has none. */
    ok = ok && sqlite3_prepare_v2(db, "SELECT name, artist, album_artist FROM MEDIA_TABLE WHERE path = ? LIMIT 1", -1, &q, NULL) == SQLITE_OK;
    int songs = 0, title_at = count;
    for (int i = 0; ok && i < count; i++) {
        int at = g[i].at;
        if (what[at] == SONG_THERE)
            continue;
        found->fresh++;
        sqlite3_bind_text(q, 1, paths[at], -1, SQLITE_STATIC);
        if (sqlite3_step(q) == SQLITE_ROW) {
            uint64_t song = song_of(q, by_album_artist);
            if (at < title_at) {
                title_at = at;
                snprintf(found->title, sizeof(found->title), "%s", text(q, 0));
            }
            if (song)
                g[songs++] = (Going){paths[at], song, at}; /* never past i */
        }
        sqlite3_reset(q);
    }
    sqlite3_finalize(q);
    q = NULL;
    if (ok && songs) {
        qsort(g, (size_t)songs, sizeof(*g), by_song);
        ok = sqlite3_prepare_v2(db, names, -1, &q, NULL) == SQLITE_OK;
        int album_at = count, got = SQLITE_DONE;
        while (ok && (got = sqlite3_step(q)) == SQLITE_ROW) {
            uint64_t song = song_of(q, by_album_artist);
            int at = song ? first_song(g, songs, song) : -1;
            if (at < 0 || what[g[at].at] == SONG_SAME) /* not going in, or found already, by the first there */
                continue;
            if (g[at].at < album_at) {
                album_at = g[at].at;
                snprintf(found->album, sizeof(found->album), "%s", text(q, 3));
            }
            for (; at < songs && g[at].song == song; at++) {
                what[g[at].at] = SONG_SAME;
                found->same++;
            }
        }
        ok = ok && got == SQLITE_DONE;
        sqlite3_finalize(q);
    }
    sqlite3_close(db);
    sqlite3_free(sql);
    sqlite3_free(names);
    free(g);
    return ok;
}
