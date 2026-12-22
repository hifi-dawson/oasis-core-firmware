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
typedef struct { /* one a take-in brings: its place in what was given, for one said twice */
    char *path;
    int stars, at;
} Taken;
static Rated *rated;
static int rated_n, rated_cap;
static char file_name[600];
static bool unsaved; /* the last save failed: the next change's, or a take-in's, writes it */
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
    unsaved = true;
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
    else
        unsaved = false;
}
bool ratings_load(const char *file) {
    pthread_mutex_lock(&lock);
    snprintf(file_name, sizeof(file_name), "%s", file);
    forget();
    unsaved = false;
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
static int by_place(const void *a, const void *b) {
    const Taken *x = a, *y = b;
    int c = strcmp(x->path, y->path);
    return c ? c : x->at - y->at;
}
int ratings_take(const char *root, const RatingTaken *given, int n) {
    if (!root || !given || n <= 0)
        return 0;
    pthread_mutex_lock(&lock);
    int changed = 0, fresh_n = 0;
    Taken *fresh = NULL; /* those with no line yet, put in together: one by one, each would move all after it */
    for (int i = 0; i < n; i++) {
        const char *path = given[i].path;
        int stars = given[i].stars;
        if (!path || !path[0] || strchr(path, '\n') || stars < 0 || stars > 5)
            continue;
        size_t len = strlen(root) + strlen(path) + 2;
        char *full = malloc(len);
        if (!full)
            continue;
        snprintf(full, len, "%s/%s", root, path);
        int at = find(full);
        if (at >= 0 || !stars) {
            if (at >= 0 && rated[at].stars != stars) {
                rated[at].stars = stars;
                changed++;
            }
            free(full);
            continue;
        }
        if (!fresh && !(fresh = malloc((size_t)(n - i) * sizeof(*fresh)))) {
            free(full);
            break;
        }
        fresh[fresh_n] = (Taken){full, stars, fresh_n};
        fresh_n++;
    }
    if (fresh_n)
        qsort(fresh, (size_t)fresh_n, sizeof(*fresh), by_place);
    int kept = 0;
    for (int i = 0; i < fresh_n; i++) /* one said twice: the last stands */
        if (i + 1 < fresh_n && !strcmp(fresh[i].path, fresh[i + 1].path))
            free(fresh[i].path);
        else
            fresh[kept++] = fresh[i];
    if (kept && rated_n + kept > rated_cap) {
        Rated *r = realloc(rated, (size_t)(rated_n + kept) * sizeof(*r));
        if (r) {
            rated = r;
            rated_cap = rated_n + kept;
        } else {
            while (kept)
                free(fresh[--kept].path);
        }
    }
    changed += kept;
    /* Both are in order: the two run together from their ends. */
    int old = rated_n - 1, to = rated_n + kept - 1;
    rated_n += kept;
    for (int in = kept - 1; in >= 0; to--)
        if (old >= 0 && strcmp(rated[old].path, fresh[in].path) > 0)
            rated[to] = rated[old--];
        else {
            rated[to] = (Rated){fresh[in].path, fresh[in].stars};
            in--;
        }
    free(fresh);
    if (changed || unsaved)
        save();
    pthread_mutex_unlock(&lock);
    return changed;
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
