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
