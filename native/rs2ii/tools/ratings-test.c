/* ratings.c on its own (D290): kept, read back, taken away, junk passed over; and a sync's take-in written once however
 * many it changes (D439). tools/asan-check.sh runs it, linked with --wrap=fsync,--wrap=rename.
 *   ratings-test DIR */
#include "ratings.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int syncs, renames, power_gone;
int __real_fsync(int fd);
int __wrap_fsync(int fd) {
    syncs++;
    return __real_fsync(fd);
}
int __real_rename(const char *from, const char *to);
int __wrap_rename(const char *from, const char *to) {
    renames++;
    if (power_gone) { /* the .part whole, the power gone before it took the file's place */
        errno = EIO;
        return -1;
    }
    return __real_rename(from, to);
}
static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000 + (double)t.tv_nsec / 1e6;
}

/* A first sync's take-in: thousands of ratings, out of order, in one write. */
#define MANY 5000
static void take_in(const char *file) {
    static char names[MANY][64];
    static RatingTaken given[MANY + 4];
    char path[128];
    for (int i = 0; i < MANY; i++) {
        snprintf(names[i], sizeof(names[i]), "Music/Artist %02d/%04d.flac", i * 7919 % 97, i);
        given[i] = (RatingTaken){names[i], 1 + i % 5};
    }
    /* What it was: each saved by itself, as one set by hand is. A tenth of them, as the whole takes minutes. */
    remove(file);
    ratings_load(file);
    syncs = 0;
    double at = now();
    for (int i = 0; i < MANY / 10; i++) {
        snprintf(path, sizeof(path), "/card/%s", names[i]);
        assert(ratings_set(path, given[i].stars));
        assert(syncs == i + 1); /* by hand: saved at once, every time */
    }
    double by_hand = now() - at;

    remove(file);
    ratings_load(file);
    assert(ratings_set("/card/Music/kept.flac", 2) && ratings_set("/card/Music/changed.flac", 2));
    given[MANY] = (RatingTaken){"Music/changed.flac", 5};
    given[MANY + 1] = (RatingTaken){"Music/never rated.flac", 0};  /* adds no line */
    given[MANY + 2] = (RatingTaken){"Music/kept.flac", -1};        /* not said */
    given[MANY + 3] = (RatingTaken){"Music/Artist 00/0000.flac", 4}; /* said twice: the last stands, one line */
    syncs = renames = 0;
    at = now();
    int changed = ratings_take("/card", given, MANY + 4);
    double at_once = now() - at;
    printf("ratings: a take-in of %d written %d time(s) in %.1f ms; %d set one at a time, %d times in %.1f ms\n", MANY, syncs,
           at_once, MANY / 10, MANY / 10, by_hand);
    fflush(stdout);
    assert(syncs == 1 && renames == 1);
    assert(changed == MANY + 1);
    for (int pass = 0; pass < 2; pass++) { /* as held, then as read back from the file */
        assert(ratings_count() == MANY + 2);
        assert(ratings_get("/card/Music/kept.flac") == 2 && ratings_get("/card/Music/changed.flac") == 5);
        assert(ratings_get("/card/Music/never rated.flac") == -1 && ratings_get("/card/Music/Artist 00/0000.flac") == 4);
        for (int i = 1; i < MANY; i++) {
            snprintf(path, sizeof(path), "/card/%s", names[i]);
            assert(ratings_get(path) == given[i].stars);
        }
        ratings_clear();
        ratings_load(file);
    }
    /* Nothing new in it: nothing written */
    syncs = 0;
    assert(ratings_take("/card", given + 1, MANY - 1) == 0 && syncs == 0);
    /* The power gone while it was being written: the file as it was, whole */
    given[0].stars = 1;
    power_gone = 1;
    ratings_take("/card", given, 1);
    power_gone = 0;
    assert(ratings_get("/card/Music/Artist 00/0000.flac") == 1); /* kept in memory, and owed to the file */
    ratings_clear();
    ratings_load(file);
    assert(ratings_count() == MANY + 2 && ratings_get("/card/Music/Artist 00/0000.flac") == 4);
    ratings_clear();
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char file[600];
    snprintf(file, sizeof(file), "%s/ratings.txt", argv[1]);
    remove(file);
    assert(!ratings_load(file) && ratings_count() == 0 && ratings_get("/card/Music/a.flac") == -1);
    /* Set, out of order: kept sorted, and saved at each */
    assert(ratings_set("/card/Music/b.flac", 4));
    assert(ratings_set("/card/Music/a.flac", 5));
    assert(ratings_set("/card/Music/c.flac", 1));
    assert(ratings_set("/card/Music/a.flac", 3)); /* changed, not added */
    assert(!ratings_set("/card/Music/d.flac", 6) && !ratings_set("/card/Music/d.flac", -1) && !ratings_set("", 2) &&
           !ratings_set("/card/x\ny.flac", 2));
    assert(ratings_count() == 3 && ratings_get("/card/Music/a.flac") == 3 && ratings_get("/card/Music/d.flac") == -1);
    char path[600];
    int stars = -1;
    assert(ratings_at(0, path, sizeof(path), &stars) && !strcmp(path, "/card/Music/a.flac") && stars == 3);
    assert(ratings_at(2, path, sizeof(path), &stars) && !strcmp(path, "/card/Music/c.flac") && stars == 1);
    assert(!ratings_at(3, path, sizeof(path), &stars));
    /* Taken away: 0, kept so the snapshot can say so */
    assert(ratings_set("/card/Music/b.flac", 0) && ratings_get("/card/Music/b.flac") == 0 && ratings_count() == 3);
    /* Read back from the file, with junk beside it passed over */
    FILE *f = fopen(file, "a");
    assert(f);
    fputs("7\t/card/Music/bad.flac\nnot a line\n2\t\n\n4\t/card/Music/e flac (live).mp3\r\n", f);
    fclose(f);
    ratings_clear();
    assert(ratings_count() == 0 && ratings_get("/card/Music/a.flac") == -1);
    assert(ratings_load(file));
    assert(ratings_count() == 4 && ratings_get("/card/Music/a.flac") == 3 && ratings_get("/card/Music/b.flac") == 0 &&
           ratings_get("/card/Music/c.flac") == 1 && ratings_get("/card/Music/e flac (live).mp3") == 4 &&
           ratings_get("/card/Music/bad.flac") == -1);
    /* Following Files (D229): a song moved, a folder moved, a song deleted; one already at the new path gives way */
    assert(ratings_follow("/card/Music/c.flac", "/card/Music/z.flac") == 1 && ratings_get("/card/Music/c.flac") == -1 &&
           ratings_get("/card/Music/z.flac") == 1);
    assert(ratings_set("/card/Other/a.flac", 2));
    assert(ratings_follow("/card/Music", "/card/Other") == 4); /* a, b, e and z, not "/card/Music2" or the like */
    assert(ratings_get("/card/Other/a.flac") == 3 && ratings_get("/card/Other/z.flac") == 1 && ratings_get("/card/Music/a.flac") == -1);
    assert(ratings_count() == 4 && ratings_at(0, path, sizeof(path), &stars) && !strcmp(path, "/card/Other/a.flac"));
    assert(ratings_follow("/card/Other/z.flac", NULL) == 1 && ratings_get("/card/Other/z.flac") == -1 && ratings_count() == 3);
    assert(ratings_follow("/card/Nothing", "/card/Else") == 0);
    ratings_clear();
    assert(ratings_load(file) && ratings_count() == 3 && ratings_get("/card/Other/b.flac") == 0);
    /* No .part left behind */
    char part[620];
    snprintf(part, sizeof(part), "%s.part", file);
    assert(!fopen(part, "r"));
    ratings_clear();
    take_in(file);
    printf("ratings: all as they should be\n");
    return 0;
}
