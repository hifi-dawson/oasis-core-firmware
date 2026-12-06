/* The look a card is owed, kept on it: see look_owed.h. The mark holds how many starts have taken it up. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "look_owed.h"

#include <stdio.h>
#include <unistd.h>

static void mark_path(const char *dir, char *out, size_t size) {
    snprintf(out, size, "%s/" LOOK_OWED_NAME, dir);
}
/* Put aside and renamed into place, so a card pulled meanwhile keeps the one before. */
static bool put(const char *dir, int tries) {
    char path[512], part[520];
    mark_path(dir, path, sizeof(path));
    snprintf(part, sizeof(part), "%s.part", path);
    FILE *f = fopen(part, "w");
    if (!f)
        return false;
    bool ok = fprintf(f, "%d\n", tries) > 0 && !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok;
    if (ok && !rename(part, path))
        return true;
    unlink(part);
    return false;
}

bool look_owed_mark(const char *dir) {
    return put(dir, 0);
}
bool look_owed_take(const char *dir) {
    char path[512];
    mark_path(dir, path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    int tries = 0;
    if (fscanf(f, "%d", &tries) != 1 || tries < 0)
        tries = 0; /* cut short: owed all the same */
    fclose(f);
    if (tries >= LOOK_OWED_TRIES) {
        unlink(path);
        return false;
    }
    if (!put(dir, tries + 1))
        unlink(path); /* a try that cannot be counted is the last */
    return true;
}
void look_owed_done(const char *dir) {
    char path[512];
    mark_path(dir, path, sizeof(path));
    unlink(path);
}
