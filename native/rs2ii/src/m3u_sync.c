/* Playlists kept in step with .m3u files (D154). See m3u_sync.h.
 *
 * The record, a line a playlist:  name <tab> file <tab> size <tab> mtime
 * Times are matched to within 2 s, the most FAT and exFAT keep (D152). */
#include "m3u_sync.h"
#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define ITEMS_MAX 500

typedef struct {
    char name[M3U_NAME], file[M3U_NAME + 8];
    long long size, mtime;
} Kept;
typedef struct {
    Kept *k;
    int n;
} Record;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static bool is_list(const char *file) {
    const char *dot = strrchr(file, '.');
    return file[0] != '.' && dot && (!strcasecmp(dot, ".m3u") || !strcasecmp(dot, ".m3u8"));
}
static void stem_of(const char *file, char *out, size_t size) {
    snprintf(out, size, "%s", file);
    char *dot = strrchr(out, '.');
    if (dot)
        *dot = 0;
}
static bool stamp(const M3uSync *s, const char *file, long long *size, long long *mtime) {
    char path[1024];
    struct stat st;
    snprintf(path, sizeof(path), "%s/%s", s->folder, file);
    if (stat(path, &st) || !S_ISREG(st.st_mode))
        return false;
    *size = st.st_size;
    *mtime = st.st_mtime;
    return true;
}
static bool same(const Kept *k, long long size, long long mtime) {
    long long apart = k->mtime - mtime;
    return k->size == size && apart >= -2 && apart <= 2;
}

/* ---- The record ---- */

static Record load(const M3uSync *s) {
    Record r = {calloc(ITEMS_MAX, sizeof(Kept)), 0};
    FILE *f = r.k ? fopen(s->record, "r") : NULL;
    char line[600];
    while (f && r.n < ITEMS_MAX && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *a = strchr(line, '\t'), *b = a ? strchr(a + 1, '\t') : NULL, *c = b ? strchr(b + 1, '\t') : NULL;
        if (!c)
            continue;
        *a++ = *b++ = *c++ = 0;
        Kept *k = &r.k[r.n++];
        snprintf(k->name, sizeof(k->name), "%s", line);
        snprintf(k->file, sizeof(k->file), "%s", a);
        k->size = atoll(b);
        k->mtime = atoll(c);
    }
    if (f)
        fclose(f);
    return r;
}
static void save(const M3uSync *s, const Record *r) {
    char part[1100];
    snprintf(part, sizeof(part), "%s.part", s->record);
    FILE *f = fopen(part, "w");
    if (!f)
        return;
    for (int i = 0; i < r->n; i++)
        fprintf(f, "%s\t%s\t%lld\t%lld\n", r->k[i].name, r->k[i].file, r->k[i].size, r->k[i].mtime);
    bool ok = !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok;
    if (!ok || rename(part, s->record))
        unlink(part);
}
static Kept *by_name(Record *r, const char *name) {
    for (int i = 0; i < r->n; i++)
        if (!strcmp(r->k[i].name, name))
            return &r->k[i];
    return NULL;
}
static Kept *by_file(Record *r, const char *file) {
    for (int i = 0; i < r->n; i++)
        if (!strcmp(r->k[i].file, file))
            return &r->k[i];
    return NULL;
}
static void drop(Record *r, Kept *k) { *k = r->k[--r->n]; }
static void keep(const M3uSync *s, Record *r, const char *name, const char *file) {
    long long size, mtime;
    Kept *k = by_name(r, name);
    if (!stamp(s, file, &size, &mtime)) {
        if (k)
            drop(r, k);
        return;
    }
    if (!k && r->n < ITEMS_MAX)
        k = &r->k[r->n++];
    if (!k)
        return;
    snprintf(k->name, sizeof(k->name), "%s", name);
    snprintf(k->file, sizeof(k->file), "%s", file);
    k->size = size;
    k->mtime = mtime;
}
static void remove_file(const M3uSync *s, const char *file) {
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s", s->folder, file);
    unlink(path);
}

/* ---- Oasis's side ---- */

/* Written as <name>.m3u: one that was read from another file of its (a .m3u8) gives that file up. */
static bool write_one(const M3uSync *s, Record *r, const char *name) {
    char file[M3U_NAME + 8];
    snprintf(file, sizeof(file), "%s.m3u", name);
    mkdir(s->folder, 0755);
    if (!s->write(name, s->user))
        return false;
    Kept *was = by_name(r, name);
    if (was && strcmp(was->file, file))
        remove_file(s, was->file);
    keep(s, r, name, file);
    return true;
}
int m3u_write_all(const M3uSync *s) {
    static char names[ITEMS_MAX][M3U_NAME];
    pthread_mutex_lock(&lock);
    Record r = load(s);
    int n = s->names(names, ITEMS_MAX, s->user), written = 0;
    for (int i = 0; i < n; i++)
        written += write_one(s, &r, names[i]);
    if (r.k)
        save(s, &r);
    free(r.k);
    pthread_mutex_unlock(&lock);
    return written;
}
bool m3u_changed(const M3uSync *s, const char *name) {
    pthread_mutex_lock(&lock);
    Record r = load(s);
    bool ok = r.k && write_one(s, &r, name);
    if (r.k)
        save(s, &r);
    free(r.k);
    pthread_mutex_unlock(&lock);
    return ok;
}
static void forget(const M3uSync *s, const char *name) {
    pthread_mutex_lock(&lock);
    Record r = load(s);
    Kept *k = r.k ? by_name(&r, name) : NULL;
    char file[M3U_NAME + 8];
    snprintf(file, sizeof(file), "%s.m3u", name);
    remove_file(s, k ? k->file : file);
    if (k) {
        drop(&r, k);
        save(s, &r);
    }
    free(r.k);
    pthread_mutex_unlock(&lock);
}
void m3u_renamed(const M3uSync *s, const char *from) { forget(s, from); }
void m3u_deleted(const M3uSync *s, const char *name) { forget(s, name); }
int m3u_clear(const M3uSync *s) {
    static char names[ITEMS_MAX][M3U_NAME];
    pthread_mutex_lock(&lock);
    int n = s->names(names, ITEMS_MAX, s->user), removed = 0;
    for (int i = 0; i < n; i++)
        removed += s->remove(names[i], s->user);
    DIR *d = opendir(s->folder);
    for (struct dirent *e; d && (e = readdir(d));)
        if (is_list(e->d_name))
            remove_file(s, e->d_name);
    if (d)
        closedir(d);
    unlink(s->record);
    pthread_mutex_unlock(&lock);
    return removed;
}

/* ---- The folder's side ---- */

static bool has(char (*names)[M3U_NAME], int n, const char *name) {
    for (int i = 0; i < n; i++)
        if (!strcmp(names[i], name))
            return true;
    return false;
}
/* The source folder, read from only (D351). Its record is kept by file, as two files there may give one
 * name (a .m3u and a .m3u8): one changed is read in, the other left as read. The first look at a card
 * whose folder has files takes a file named for a playlist that is already there as read: the playlist
 * may be that file's, imported and changed in Oasis since, and is not to go back to the file. */
static void note_read(const M3uSync *src, Record *seen, const char *name, const char *file) {
    long long size, mtime;
    Kept *k = by_file(seen, file);
    if (!stamp(src, file, &size, &mtime)) {
        if (k)
            drop(seen, k);
        return;
    }
    if (!k && seen->n < ITEMS_MAX)
        k = &seen->k[seen->n++];
    if (!k)
        return;
    snprintf(k->name, sizeof(k->name), "%s", name);
    snprintf(k->file, sizeof(k->file), "%s", file);
    k->size = size;
    k->mtime = mtime;
}
static void look_source(const M3uSync *s, Record *r, M3uLook *done) {
    static char names[ITEMS_MAX][M3U_NAME];
    static char files[ITEMS_MAX][M3U_NAME + 8];
    M3uSync src = *s;
    src.folder = s->source;
    src.record = s->source_record;
    bool first = access(src.record, F_OK) != 0;
    Record seen = load(&src);
    if (!seen.k)
        return;
    int n = s->names(names, ITEMS_MAX, s->user), nf = 0;
    DIR *d = opendir(src.folder);
    for (struct dirent *e; d && nf < ITEMS_MAX && (e = readdir(d));)
        if (is_list(e->d_name) && strlen(e->d_name) < sizeof(files[0]))
            snprintf(files[nf++], sizeof(files[0]), "%s", e->d_name);
    if (d)
        closedir(d);
    /* Gone from the folder: forgotten, its playlist kept. */
    for (int i = seen.n - 1; i >= 0; i--) {
        long long size, mtime;
        if (!stamp(&src, seen.k[i].file, &size, &mtime))
            drop(&seen, &seen.k[i]);
    }
    for (int i = 0; i < nf; i++) {
        long long size, mtime;
        if (!stamp(&src, files[i], &size, &mtime))
            continue;
        Kept *k = by_file(&seen, files[i]);
        if (k && same(k, size, mtime))
            continue;
        char stem[M3U_NAME], path[1024], name[M3U_NAME];
        stem_of(files[i], stem, sizeof(stem));
        if (first && has(names, n, stem)) {
            note_read(&src, &seen, stem, files[i]);
            continue;
        }
        snprintf(path, sizeof(path), "%s/%s", src.folder, files[i]);
        if (s->import(path, name, sizeof(name), s->user)) {
            note_read(&src, &seen, name, files[i]);
            done->imported++;
            done->written += write_one(s, r, name); /* its file in the kept folder follows */
        }
    }
    save(&src, &seen);
    free(seen.k);
}
M3uLook m3u_look(const M3uSync *s) {
    static char names[ITEMS_MAX][M3U_NAME];
    static char files[ITEMS_MAX][M3U_NAME + 8];
    M3uLook done = {0, 0, 0};
    pthread_mutex_lock(&lock);
    Record r = load(s);
    if (!r.k) {
        pthread_mutex_unlock(&lock);
        return done;
    }
    int n = s->names(names, ITEMS_MAX, s->user), nf = 0;
    DIR *d = opendir(s->folder);
    for (struct dirent *e; d && nf < ITEMS_MAX && (e = readdir(d));)
        if (is_list(e->d_name) && strlen(e->d_name) < sizeof(files[0]))
            snprintf(files[nf++], sizeof(files[0]), "%s", e->d_name);
    if (d)
        closedir(d);
    /* Gone from the folder: its playlist goes too. */
    for (int i = r.n - 1; i >= 0; i--) {
        long long size, mtime;
        if (stamp(s, r.k[i].file, &size, &mtime))
            continue;
        if (has(names, n, r.k[i].name) && s->remove(r.k[i].name, s->user))
            done.removed++;
        drop(&r, &r.k[i]);
    }
    /* Changed there, new there, or one whose playlist went without the file: read in. */
    for (int i = 0; i < nf; i++) {
        long long size, mtime;
        if (!stamp(s, files[i], &size, &mtime))
            continue;
        Kept *k = by_file(&r, files[i]);
        char stem[M3U_NAME], path[1024], name[M3U_NAME];
        stem_of(files[i], stem, sizeof(stem));
        snprintf(path, sizeof(path), "%s/%s", s->folder, files[i]);
        if (k && same(k, size, mtime) && has(names, n, k->name))
            continue;
        if (!k && has(names, n, stem)) { /* a file for a playlist it was never kept for: the playlist's is the one */
            done.written += write_one(s, &r, stem);
            continue;
        }
        if (s->import(path, name, sizeof(name), s->user)) {
            if (k && strcmp(k->name, name))
                drop(&r, k);
            keep(s, &r, name, files[i]);
            done.imported++;
        }
    }
    /* Then the source: after the kept folder, so where both changed one playlist the source's wins. */
    if (s->source && s->source_record)
        look_source(s, &r, &done);
    /* Playlists with no file yet: written out. */
    n = s->names(names, ITEMS_MAX, s->user);
    for (int i = 0; i < n; i++)
        if (!by_name(&r, names[i]))
            done.written += write_one(s, &r, names[i]);
    save(s, &r);
    free(r.k);
    pthread_mutex_unlock(&lock);
    return done;
}

/* ---- Several files read in together (D368) ---- */

/* A path's playlist name: its file's, without the ending. Its length, as it is not a string of its own. */
static const char *path_stem(const char *path, size_t *length) {
    const char *slash = strrchr(path, '/'), *name = slash ? slash + 1 : path, *dot = strrchr(name, '.');
    *length = dot ? (size_t)(dot - name) : strlen(name);
    return name;
}
static long long path_time(const char *path) {
    struct stat st;
    return stat(path, &st) ? -1 : (long long)st.st_mtime;
}
int m3u_newest(const char *const *paths, int n, bool *keep) {
    int kept = 0;
    for (int i = 0; i < n; i++) {
        size_t length, other;
        const char *name = path_stem(paths[i], &length);
        keep[i] = true;
        for (int j = 0; j < i && keep[i]; j++) {
            if (!keep[j])
                continue;
            const char *before = path_stem(paths[j], &other);
            if (length != other || strncasecmp(name, before, length))
                continue;
            if (path_time(paths[i]) > path_time(paths[j])) {
                keep[j] = false;
                kept--;
            } else
                keep[i] = false;
        }
        kept += keep[i];
    }
    return kept;
}

/* ---- What a restart left of an import (D370) ---- */

const char *m3u_left_base(const char *name, char *base, size_t size) {
    static const char OLD[] = " (import)"; /* what these copies were called before */
    size_t n = strlen(name), mark = strlen(M3U_IMPORTING), old = strlen(OLD);
    if (!strncmp(name, M3U_IMPORTING, mark) && n > mark)
        snprintf(base, size, "%s", name + mark);
    else if (n > old && !strcmp(name + n - old, OLD))
        snprintf(base, size, "%.*s", (int)(n - old), name);
    else
        return NULL;
    return base;
}
M3uLeft m3u_left(const char *name, bool there, bool rows) {
    char base[M3U_NAME];
    if (!m3u_left_base(name, base, sizeof(base)))
        return M3U_LEFT_NONE;
    if (!m3u_importing(name))
        return there && !rows ? M3U_LEFT_CLEAR : M3U_LEFT_NONE;
    /* Its tracks go in all at once, and only then does the old playlist go: with that one gone, this one is whole. */
    return !there && rows ? M3U_LEFT_TAKE_PLACE : M3U_LEFT_CLEAR;
}
