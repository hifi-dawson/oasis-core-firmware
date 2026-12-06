/* ratings.c on its own (D290): kept, read back, taken away, junk passed over. tools/asan-check.sh runs it.
 *   ratings-test DIR */
#include "ratings.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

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
    printf("ratings: all as they should be\n");
    return 0;
}
