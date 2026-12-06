/* Star ratings, kept by Oasis (D290). See ratings.h. */
#include "ratings.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    char *path;
    int stars;
} Rated;
static Rated *rated;
static int rated_n, rated_cap;
static char file_name[600];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

/* Where path is, or where it would go (as -1 - place). */
static int find(const char *path) {
    int lo = 0, hi = rated_n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2, c = strcmp(rated[mid].path, path);
        if (!c)
            return mid;
        if (c < 0)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return -1 - lo;
}
static bool put(const char *path, int stars) {
    int at = find(path);
    if (at >= 0) {
        rated[at].stars = stars;
        return true;
    }
    at = -1 - at;
    if (rated_n == rated_cap) {
        int cap = rated_cap ? rated_cap * 2 : 64;
        Rated *r = realloc(rated, (size_t)cap * sizeof(*r));
        if (!r)
            return false;
        rated = r;
        rated_cap = cap;
    }
    char *copy = strdup(path);
    if (!copy)
        return false;
    memmove(rated + at + 1, rated + at, (size_t)(rated_n - at) * sizeof(*rated));
    rated[at] = (Rated){copy, stars};
    rated_n++;
    return true;
}
static void forget(void) {
    for (int i = 0; i < rated_n; i++)
        free(rated[i].path);
    free(rated);
    rated = NULL;
    rated_n = rated_cap = 0;
}
static void save(void) {
    if (!file_name[0])
        return;
    char tmp[620];
    snprintf(tmp, sizeof(tmp), "%s.part", file_name);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    for (int i = 0; i < rated_n; i++)
        fprintf(f, "%d\t%s\n", rated[i].stars, rated[i].path);
    bool ok = !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok;
    if (!ok || rename(tmp, file_name))
        unlink(tmp);
}
bool ratings_load(const char *file) {
    pthread_mutex_lock(&lock);
    snprintf(file_name, sizeof(file_name), "%s", file);
    forget();
    FILE *f = fopen(file, "r");
    if (f) {
        char line[700];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = 0;
            /* "<0..5>\t<path>": anything else is passed over */
            if (line[0] >= '0' && line[0] <= '5' && line[1] == '\t' && line[2])
                put(line + 2, line[0] - '0');
        }
        fclose(f);
    }
    pthread_mutex_unlock(&lock);
    return f != NULL;
}
int ratings_get(const char *path) {
    if (!path)
        return -1;
    pthread_mutex_lock(&lock);
    int at = find(path), stars = at >= 0 ? rated[at].stars : -1;
    pthread_mutex_unlock(&lock);
    return stars;
}
bool ratings_set(const char *path, int stars) {
    if (!path || !path[0] || strchr(path, '\n') || stars < 0 || stars > 5)
        return false;
    pthread_mutex_lock(&lock);
    bool ok = put(path, stars);
    if (ok)
        save();
    pthread_mutex_unlock(&lock);
    return ok;
}
int ratings_count(void) {
    pthread_mutex_lock(&lock);
    int n = rated_n;
    pthread_mutex_unlock(&lock);
    return n;
}
bool ratings_at(int i, char *path, unsigned size, int *stars) {
    pthread_mutex_lock(&lock);
    bool there = i >= 0 && i < rated_n;
    if (there) {
        snprintf(path, size, "%s", rated[i].path);
        if (stars)
            *stars = rated[i].stars;
    }
    pthread_mutex_unlock(&lock);
    return there;
}
static int by_path(const void *a, const void *b) { return strcmp(((const Rated *)a)->path, ((const Rated *)b)->path); }
int ratings_follow(const char *from, const char *to) {
    if (!from || !from[0])
        return 0;
    size_t n = strlen(from);
    pthread_mutex_lock(&lock);
    int changed = 0;
    for (int i = 0; i < rated_n; i++) {
        const char *p = rated[i].path;
        if (!p || strncmp(p, from, n) || (p[n] && p[n] != '/')) /* !p: given way to one moved before it */
            continue;
        char *moved = NULL;
        if (to) {
            size_t len = strlen(to) + strlen(p + n) + 1;
            moved = malloc(len);
            if (!moved)
                continue;
            snprintf(moved, len, "%s%s", to, p + n);
            for (int j = 0; j < rated_n; j++) /* one already there gives way */
                if (j != i && rated[j].path && !strcmp(rated[j].path, moved)) {
                    free(rated[j].path);
                    rated[j].path = NULL;
                }
        }
        free(rated[i].path);
        rated[i].path = moved;
        changed++;
    }
    if (changed) { /* the gone dropped, the moved put back in their places */
        int kept = 0;
        for (int i = 0; i < rated_n; i++)
            if (rated[i].path)
                rated[kept++] = rated[i];
        rated_n = kept;
        qsort(rated, (size_t)rated_n, sizeof(*rated), by_path);
        save();
    }
    pthread_mutex_unlock(&lock);
    return changed;
}
void ratings_clear(void) {
    pthread_mutex_lock(&lock);
    forget();
    file_name[0] = 0;
    pthread_mutex_unlock(&lock);
}
