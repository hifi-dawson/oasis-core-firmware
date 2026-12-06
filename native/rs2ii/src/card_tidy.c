/* What a put-back cut short leaves on the card (D293). See card_tidy.h. */
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE /* d_type */
#endif
#include "card_tidy.h"
#include <dirent.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PARTIAL ".oasis-partial"
#define MOST_ENTRIES 20000 /* a folder of Oasis's never has this many: past it, the rest is left */
#define TIDIED "tidied-backups.txt" /* in .oasis: the backups already looked through (D311) */

/* A few names: the backups on the card. */
typedef struct {
    char **name;
    int count, room;
} Names;
static void names_add(Names *n, const char *name) {
    if (n->count == n->room) {
        int room = n->room ? n->room * 2 : 16;
        char **more = realloc(n->name, (size_t)room * sizeof(*more));
        if (!more)
            return;
        n->name = more;
        n->room = room;
    }
    if ((n->name[n->count] = strdup(name)))
        n->count++;
}
static bool names_has(const Names *n, const char *name) {
    for (int i = 0; i < n->count; i++)
        if (!strcmp(n->name[i], name))
            return true;
    return false;
}
static bool names_same(const Names *a, const Names *b) {
    if (a->count != b->count)
        return false;
    for (int i = 0; i < b->count; i++)
        if (!names_has(a, b->name[i]))
            return false;
    return true;
}
static void names_free(Names *n) {
    for (int i = 0; i < n->count; i++)
        free(n->name[i]);
    free(n->name);
    memset(n, 0, sizeof(*n));
}

static bool ends_with(const char *s, const char *tail) {
    size_t n = strlen(s), t = strlen(tail);
    return n > t && !strcmp(s + n - t, tail);
}
/* A put-back's file: ".<name>.oasis-partial", with a name between. */
static bool partial(const char *name) { return name[0] == '.' && strlen(name) > 1 + strlen(PARTIAL) && ends_with(name, PARTIAL); }

static void remove_tree(const char *path, int depth) {
    DIR *d = depth < 12 ? opendir(path) : NULL;
    if (d) {
        for (struct dirent *e; (e = readdir(d));) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
                continue;
            char child[1024];
            struct stat st;
            snprintf(child, sizeof(child), "%s/%s", path, e->d_name);
            if (lstat(child, &st))
                continue;
            if (S_ISDIR(st.st_mode))
                remove_tree(child, depth + 1);
            else
                unlink(child);
        }
        closedir(d);
    }
    rmdir(path);
}
/* depth: how far down to look, 0 for this folder's own files only. `parts`: Oasis's own ".part" files too. */
static int tidy(const char *folder, int depth, bool parts) {
    DIR *d = opendir(folder);
    if (!d)
        return 0;
    int gone = 0, seen = 0;
    for (struct dirent *e; seen++ < MOST_ENTRIES && (e = readdir(d));) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        /* The type from the folder itself where the file system gives it (FAT and exFAT do): a start never looks at
         * each file of a large folder in turn. */
        bool wanted = partial(e->d_name) || (parts && ends_with(e->d_name, ".part"));
        if (!wanted && (depth == 0 || (e->d_type != DT_DIR && e->d_type != DT_UNKNOWN)))
            continue;
        char path[1024];
        struct stat st;
        snprintf(path, sizeof(path), "%s/%s", folder, e->d_name);
        if (lstat(path, &st))
            continue;
        if (S_ISREG(st.st_mode) && wanted) {
            if (!unlink(path)) {
                printf("OASIS_CARD_TIDY took away %s\n", path);
                gone++;
            }
        } else if (S_ISDIR(st.st_mode) && depth > 0)
            gone += tidy(path, depth - 1, parts);
    }
    closedir(d);
    return gone;
}
int card_tidy(const char *card_root) {
    char path[600];
    int gone = tidy(card_root, 0, false); /* the top: firmware files, oasis-update.bin */
    snprintf(path, sizeof(path), "%s/.oasis", card_root);
    gone += tidy(path, 0, false); /* device.json */
    /* Oasis's own settings copy (settings_copy.c) writes "<file>.part" and renames it: one left was never renamed. */
    DIR *d = opendir(path);
    for (struct dirent *e; d && (e = readdir(d));) {
        char folder[900];
        if (strncmp(e->d_name, "settings", 8))
            continue;
        snprintf(folder, sizeof(folder), "%s/%s", path, e->d_name);
        struct stat st;
        if (!lstat(folder, &st) && S_ISDIR(st.st_mode))
            gone += tidy(folder, 0, true); /* each player's settings copy, with Oasis's own ".part" files */
    }
    if (d)
        closedir(d);
    snprintf(path, sizeof(path), "%s/Oasis Backups", card_root);
    gone += tidy(path, 0, false); /* its own files */
    /* Each whole backup is looked through once (D311): a put-back writes a backup only under ".making <name>" and names
     * it once whole, and leaves one already on the card alone, so a backup looked through at an earlier start has
     * nothing of a put-back in it. Walking every backup six folders deep at every start cost about 200 ms on a card
     * with five, and more as they gather. The names looked through are noted on the card; a note cut short or lost
     * only means looking again. */
    char note[700], line[300];
    snprintf(note, sizeof(note), "%s/.oasis/" TIDIED, card_root);
    Names walked = {0}, now = {0};
    FILE *f = fopen(note, "r");
    while (f && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        if (line[0])
            names_add(&walked, line);
    }
    if (f)
        fclose(f);
    if ((d = opendir(path))) {
        for (struct dirent *e; (e = readdir(d));) {
            char folder[900];
            struct stat st;
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || (e->d_type != DT_DIR && e->d_type != DT_UNKNOWN))
                continue;
            snprintf(folder, sizeof(folder), "%s/%s", path, e->d_name);
            if (lstat(folder, &st) || !S_ISDIR(st.st_mode))
                continue;
            /* A backup being made, by Oasis (backup.c) or put back by a computer: none is, at a start. */
            if (!strncmp(e->d_name, ".making ", 8)) {
                remove_tree(folder, 0);
                printf("OASIS_CARD_TIDY took away the unfinished backup %s\n", folder);
                gone++;
                continue;
            }
            if (!names_has(&walked, e->d_name))
                gone += tidy(folder, 5, false); /* as deep as before: six below Oasis Backups */
            names_add(&now, e->d_name);
        }
        closedir(d);
    }
    if (!names_same(&walked, &now) && (now.count || walked.count) && (f = fopen(note, "w"))) {
        for (int i = 0; i < now.count; i++)
            fprintf(f, "%s\n", now.name[i]);
        fclose(f);
    }
    names_free(&walked);
    names_free(&now);
    snprintf(path, sizeof(path), "%s/oasis", card_root); /* the M1 Plus's Oasis, put back by a computer */
    gone += tidy(path, 3, false);
    return gone;
}
