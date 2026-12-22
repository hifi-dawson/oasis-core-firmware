/* Backups of Oasis's settings, and the library if asked (D153). See backup.h. A backup is a folder:
 *
 *   Oasis Backups/2026-11-06 1630 manual/
 *       backup.txt                 when, what kind, with the library or not, the player, the Oasis
 *       player/prefs.txt ...       what lives in Oasis's folder on the player, and SonixOS's settings
 *       card/.oasis/library.db ... what lives on the card, by its path from the card's root
 *
 * Made under a ".making" name and renamed when whole, so a folder without a dot is a whole backup.
 * Every file goes back through a copy beside it, renamed over it, so a restore cut short leaves each
 * file as it was or as it was backed up. */
#include "backup.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef OASIS_SONIX
#include "src/system/db/sqlite3.h"
#endif

enum { AT_PLAYER, AT_SONIXOS, AT_CARD };
typedef struct {
    int at;
    const char *path;
    bool library; /* only with "Include the library" */
    bool folder;  /* the files in it, one level */
    bool db;      /* SQLite: copied whole even while open, its journal left behind on a restore */
} Item;
static const Item ITEMS[] = {
    /* Settings, always */
    {AT_PLAYER, "prefs.txt", false, false, false},
    {AT_PLAYER, "config.ini", false, false, false},
    {AT_PLAYER, "scan_folders.txt", false, false, false},
    {AT_PLAYER, "artist_exceptions.txt", false, false, false},
    {AT_SONIXOS, "device_config.ini", false, false, false},
    {AT_CARD, ".oasis/.local/eq", false, true, false},
    {AT_CARD, ".oasis/.local/MSEB", false, true, false},
    {AT_CARD, ".oasis/PEQ", false, true, false},
    {AT_CARD, ".oasis/EQ", false, true, false}, /* the Equalizer's presets as files (D363) */
    /* The library */
    {AT_CARD, ".oasis/library.db", true, false, true},
    {AT_CARD, ".oasis/audiobooks.db", true, false, true},
    {AT_CARD, ".oasis/podcasts.db", true, false, true},
    {AT_CARD, ".oasis/replaygain.txt", true, false, false},
    {AT_CARD, ".oasis/favorites.txt", true, false, false},
    {AT_CARD, ".oasis/ratings.txt", true, false, false}, /* the stars (D290), which no scan makes again (D428) */
    {AT_CARD, ".oasis/playlists.txt", true, false, false},
    {AT_CARD, ".oasis/playlist-info.txt", true, false, false},
    {AT_CARD, ".oasis/playlist-covers.txt", true, false, false}, /* what each shows, and the pictures chosen (D267) */
    {AT_CARD, ".oasis/playlist-covers", true, true, false},
    {AT_CARD, ".oasis/queue.txt", true, false, false},
    {AT_CARD, ".oasis/pins.txt", true, false, false},
    {AT_CARD, "playlist_data", true, true, false},
};
#define ITEM_COUNT (sizeof(ITEMS) / sizeof(ITEMS[0]))
static const char *const KIND_WORDS[BACKUP_KINDS] = {"manual", "daily", "before update", "before firmware"};
#define NOTE "backup.txt"
#define STAGED "restore.txt"

/* ---- Files ---- */

static void path_of(char *out, size_t size, const char *a, const char *b) { snprintf(out, size, "%s/%s", a, b); }
static bool is_dir(const char *path) {
    struct stat st;
    return !stat(path, &st) && S_ISDIR(st.st_mode);
}
static bool is_file(const char *path) {
    struct stat st;
    return !stat(path, &st) && S_ISREG(st.st_mode);
}
static void make_parents(const char *path) {
    char at[1024];
    snprintf(at, sizeof(at), "%s", path);
    for (char *s = strchr(at + 1, '/'); s; s = strchr(s + 1, '/')) {
        *s = 0;
        mkdir(at, 0755);
        *s = '/';
    }
}
/* Copied beside, then renamed over: the bytes, or -1. */
static long long copy_plain(const char *from, const char *to) {
    char part[1200];
    snprintf(part, sizeof(part), "%s.part", to);
    int in = open(from, O_RDONLY);
    if (in < 0)
        return -1;
    make_parents(to);
    int out = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0) {
        close(in);
        return -1;
    }
    static char buf[65536];
    long long total = 0;
    bool ok = true;
    for (ssize_t n; ok && (n = read(in, buf, sizeof(buf))) != 0;) {
        if (n < 0) {
            ok = errno == EINTR;
            continue;
        }
        for (ssize_t done = 0; ok && done < n;) {
            ssize_t w = write(out, buf + done, (size_t)(n - done));
            if (w < 0 && errno == EINTR)
                continue;
            ok = w > 0;
            done += w > 0 ? w : 0;
        }
        total += n;
    }
    close(in);
    ok = !fsync(out) && ok;
    ok = !close(out) && ok;
    if (!ok || rename(part, to)) {
        unlink(part);
        return -1;
    }
    return total;
}
/* A database whole, as SQLite reads it, while the library may have it open. */
static long long copy_db(const char *from, const char *to) {
#ifdef OASIS_SONIX
    char part[1200];
    snprintf(part, sizeof(part), "%s.part", to);
    make_parents(to);
    unlink(part);
    sqlite3 *src = NULL, *dst = NULL;
    bool ok = sqlite3_open_v2(from, &src, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK &&
              sqlite3_open_v2(part, &dst, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL) == SQLITE_OK;
    if (ok) {
        sqlite3_busy_timeout(src, 3000);
        sqlite3_backup *b = sqlite3_backup_init(dst, "main", src, "main");
        ok = b && sqlite3_backup_step(b, -1) == SQLITE_DONE;
        ok = b && sqlite3_backup_finish(b) == SQLITE_OK && ok;
    }
    sqlite3_close(src);
    ok = sqlite3_close(dst) == SQLITE_OK && ok;
    struct stat st;
    if (!ok || stat(part, &st) || rename(part, to)) {
        unlink(part);
        return -1;
    }
    return st.st_size;
#else
    return copy_plain(from, to);
#endif
}
/* A folder's files, one level, those starting with a dot left out. -1 if any could not be. */
static long long copy_folder(const char *from, const char *to) {
    DIR *d = opendir(from);
    if (!d)
        return 0;
    long long total = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        char a[1024], b[1024];
        if (e->d_name[0] == '.')
            continue;
        path_of(a, sizeof(a), from, e->d_name);
        path_of(b, sizeof(b), to, e->d_name);
        if (!is_file(a))
            continue;
        long long n = copy_plain(a, b);
        if (n < 0) {
            total = -1;
            break;
        }
        total += n;
    }
    closedir(d);
    return total;
}
static void remove_tree(const char *path) {
    DIR *d = opendir(path);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
                continue;
            char child[1024];
            path_of(child, sizeof(child), path, e->d_name);
            if (is_dir(child))
                remove_tree(child);
            else
                unlink(child);
        }
        closedir(d);
    }
    rmdir(path);
}

/* ---- Where each thing is ---- */

static void live_of(const BackupPlaces *p, const Item *it, char *out, size_t size) {
    if (it->at == AT_PLAYER)
        path_of(out, size, p->player, it->path);
    else if (it->at == AT_SONIXOS)
        snprintf(out, size, "%s", p->device_config);
    else
        path_of(out, size, p->card, it->path);
}
static void kept_of(const char *backup, const Item *it, char *out, size_t size) {
    snprintf(out, size, "%s/%s/%s", backup, it->at == AT_CARD ? "card" : "player", it->path);
}
static void root_of(const BackupPlaces *p, char *out, size_t size) { path_of(out, size, p->card, BACKUP_FOLDER); }
/* A backup's folder name as given: one level under the root, and never a dot or a slash in it. */
static bool usable_name(const char *name) {
    return name && name[0] && name[0] != '.' && !strchr(name, '/') && strlen(name) < sizeof(((OasisBackup *)0)->name);
}

/* ---- The note ---- */

static bool read_note(const char *folder, OasisBackup *b) {
    char path[1024], line[200];
    path_of(path, sizeof(path), folder, NOTE);
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    b->kind = -1;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *eq = strchr(line, '=');
        if (line[0] == '#' || !eq)
            continue;
        *eq = 0;
        const char *v = eq + 1;
        if (!strcmp(line, "made"))
            snprintf(b->made, sizeof(b->made), "%s", v);
        else if (!strcmp(line, "kind"))
            for (int k = 0; k < BACKUP_KINDS; k++)
                if (!strcmp(v, KIND_WORDS[k]))
                    b->kind = k;
        if (!strcmp(line, "library"))
            b->library = atoi(v) != 0;
        else if (!strcmp(line, "device"))
            snprintf(b->device, sizeof(b->device), "%s", v);
        else if (!strcmp(line, "build"))
            snprintf(b->build, sizeof(b->build), "%s", v);
        else if (!strcmp(line, "bytes"))
            b->bytes = atoll(v);
    }
    fclose(f);
    return b->made[0] && b->kind >= 0;
}

/* ---- Making ---- */

bool backup_make(const BackupPlaces *p, int kind, bool library, time_t now, char *name, size_t name_size) {
    char root[600], folder[1024], making[1024];
    if (kind < 0 || kind >= BACKUP_KINDS)
        return false;
    root_of(p, root, sizeof(root));
    mkdir(root, 0755);
    DIR *d = opendir(root);
    if (!d)
        return false;
    for (struct dirent *e; (e = readdir(d));) /* what a backup cut short left */
        if (!strncmp(e->d_name, ".making ", 8)) {
            char stale[1024];
            path_of(stale, sizeof(stale), root, e->d_name);
            remove_tree(stale);
        }
    closedir(d);
    struct tm t;
    localtime_r(&now, &t);
    char stamp[40], made[24], nm[80];
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H%M", &t);
    strftime(made, sizeof(made), "%Y-%m-%d %H:%M", &t);
    snprintf(nm, sizeof(nm), "%s %s", stamp, KIND_WORDS[kind]);
    path_of(folder, sizeof(folder), root, nm);
    for (int n = 2; is_dir(folder) && n < 100; n++) {
        snprintf(nm, sizeof(nm), "%s %s %d", stamp, KIND_WORDS[kind], n);
        path_of(folder, sizeof(folder), root, nm);
    }
    snprintf(making, sizeof(making), "%s/.making %s", root, nm);
    if (mkdir(making, 0755))
        return false;
    long long bytes = 0;
    bool ok = true;
    for (size_t i = 0; ok && i < ITEM_COUNT; i++) {
        const Item *it = &ITEMS[i];
        char live[1024], kept[1100];
        if (it->library && !library)
            continue;
        live_of(p, it, live, sizeof(live));
        kept_of(making, it, kept, sizeof(kept));
        if (it->folder ? !is_dir(live) : !is_file(live))
            continue; /* not there on this player, or not yet */
        long long n = it->folder ? copy_folder(live, kept) : it->db ? copy_db(live, kept) : copy_plain(live, kept);
        if (n < 0) {
            printf("OASIS_BACKUP could not copy %s\n", live);
            ok = false;
        }
        bytes += n > 0 ? n : 0;
    }
    char note[1100];
    path_of(note, sizeof(note), making, NOTE);
    FILE *f = ok ? fopen(note, "w") : NULL;
    if (f) {
        fprintf(f, "# Oasis Core backup (D153). Keep this folder anywhere; in \"%s\" on a card, Oasis can restore it.\n",
                BACKUP_FOLDER);
        fprintf(f, "made=%s\nkind=%s\nlibrary=%d\ndevice=%s\nbuild=%s\nbytes=%lld\n", made, KIND_WORDS[kind], library ? 1 : 0,
                p->device ? p->device : "", p->build ? p->build : "", bytes);
        ok = !fflush(f) && !fsync(fileno(f));
        ok = !fclose(f) && ok;
    } else {
        ok = false;
    }
    if (!ok || rename(making, folder)) {
        remove_tree(making);
        return false;
    }
    if (name)
        snprintf(name, name_size, "%s", nm);
    printf("OASIS_BACKUP made \"%s\" library=%d bytes=%lld\n", nm, library, bytes);
    return true;
}

/* ---- Looking ---- */

static int newest_first(const void *a, const void *b) {
    const OasisBackup *x = a, *y = b;
    int c = strcmp(y->made, x->made);
    return c ? c : strcmp(y->name, x->name);
}
#define LIST_MAX 200
/* The newest max of them: every one read and sorted first, as a card lists its folders in no order of time (D156). */
int backup_list(const BackupPlaces *p, OasisBackup *out, int max) {
    char root[600];
    root_of(p, root, sizeof(root));
    if (max <= 0)
        return 0;
    OasisBackup *all = malloc(LIST_MAX * sizeof(OasisBackup));
    DIR *d = all ? opendir(root) : NULL;
    if (!d) {
        free(all);
        return 0;
    }
    int n = 0;
    for (struct dirent *e; n < LIST_MAX && (e = readdir(d));) {
        char folder[1024];
        if (!usable_name(e->d_name))
            continue;
        path_of(folder, sizeof(folder), root, e->d_name);
        OasisBackup b = {0};
        snprintf(b.name, sizeof(b.name), "%.79s", e->d_name); /* usable_name: shorter than that */
        if (is_dir(folder) && read_note(folder, &b))
            all[n++] = b;
    }
    closedir(d);
    qsort(all, (size_t)n, sizeof(OasisBackup), newest_first);
    if (n > max)
        n = max;
    memcpy(out, all, (size_t)n * sizeof(OasisBackup));
    free(all);
    return n;
}
void backup_prune(const BackupPlaces *p, int kind, int keep) {
    OasisBackup *all = malloc(LIST_MAX * sizeof(OasisBackup));
    if (!all)
        return;
    int n = backup_list(p, all, LIST_MAX), seen = 0;
    for (int i = 0; i < n; i++)
        if (all[i].kind == kind && ++seen > keep)
            backup_delete(p, all[i].name);
    free(all);
}
bool backup_delete(const BackupPlaces *p, const char *name) {
    char root[600], folder[1024], note[1100];
    if (!usable_name(name))
        return false;
    root_of(p, root, sizeof(root));
    path_of(folder, sizeof(folder), root, name);
    path_of(note, sizeof(note), folder, NOTE);
    if (!is_file(note)) /* only what is a backup */
        return false;
    remove_tree(folder);
    printf("OASIS_BACKUP deleted \"%s\"\n", name);
    return !is_dir(folder);
}
int backup_newest_here(const BackupPlaces *p, OasisBackup *out) {
    OasisBackup *all = malloc(LIST_MAX * sizeof(OasisBackup));
    if (!all)
        return 0;
    int n = backup_list(p, all, LIST_MAX), found = 0;
    for (int i = 0; i < n && !found; i++)
        if (p->device && !strcmp(all[i].device, p->device)) {
            *out = all[i];
            found = 1;
        }
    free(all);
    return found;
}
bool backup_made_today(const BackupPlaces *p, time_t now) {
    OasisBackup *all = malloc(LIST_MAX * sizeof(OasisBackup));
    if (!all)
        return false;
    struct tm t;
    char day[16];
    localtime_r(&now, &t);
    strftime(day, sizeof(day), "%Y-%m-%d", &t);
    int n = backup_list(p, all, LIST_MAX);
    bool made = false;
    for (int i = 0; i < n && !made; i++)
        made = all[i].kind == BACKUP_DAILY && !strncmp(all[i].made, day, strlen(day));
    free(all);
    return made;
}

/* ---- Restoring ---- */

bool backup_stage(const BackupPlaces *p, const char *name, bool library) {
    char root[600], folder[1024], staged[1024], part[1100];
    OasisBackup b = {0};
    if (!usable_name(name))
        return false;
    root_of(p, root, sizeof(root));
    path_of(folder, sizeof(folder), root, name);
    if (!read_note(folder, &b))
        return false;
    path_of(staged, sizeof(staged), p->player, STAGED);
    snprintf(part, sizeof(part), "%s.part", staged);
    FILE *f = fopen(part, "w");
    if (!f)
        return false;
    fprintf(f, "name=%s\nlibrary=%d\n", name, library && b.library ? 1 : 0);
    bool ok = !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok;
    if (!ok || rename(part, staged)) {
        unlink(part);
        return false;
    }
    printf("OASIS_BACKUP restore staged \"%s\" library=%d\n", name, library && b.library);
    return true;
}
bool backup_apply_staged(const BackupPlaces *p, char *made, size_t made_size) {
    char staged[1024], line[200], name[100] = "";
    bool library = false;
    path_of(staged, sizeof(staged), p->player, STAGED);
    FILE *f = fopen(staged, "r");
    if (!f)
        return false;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "name=", 5))
            snprintf(name, sizeof(name), "%.99s", line + 5); /* a longer one fails usable_name below */
        else if (!strncmp(line, "library=", 8))
            library = atoi(line + 8) != 0;
    }
    fclose(f);
    unlink(staged); /* once: a restore that fails partway is not tried again at every start */
    char root[600], folder[1024];
    OasisBackup b = {0};
    root_of(p, root, sizeof(root));
    path_of(folder, sizeof(folder), root, name);
    if (!usable_name(name) || !read_note(folder, &b)) {
        printf("OASIS_BACKUP restore: \"%s\" is not there\n", name);
        return false;
    }
    library = library && b.library;
    /* Made on another player: Oasis's settings and the library, never that player's SonixOS settings (D172). */
    bool other = p->device && p->device[0] && strcmp(b.device, p->device);
    if (other)
        printf("OASIS_BACKUP made on the %s: SonixOS's settings here left as they are\n", b.device[0] ? b.device : "?");
    int put = 0, failed = 0;
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        const Item *it = &ITEMS[i];
        char live[1024], kept[1100];
        if ((it->library && !library) || (it->at == AT_SONIXOS && other))
            continue;
        live_of(p, it, live, sizeof(live));
        kept_of(folder, it, kept, sizeof(kept));
        if (it->folder ? !is_dir(kept) : !is_file(kept))
            continue;
        if (it->folder) /* added to what is there: presets and playlists made since stay */
            mkdir(live, 0755);
        long long n = it->folder ? copy_folder(kept, live) : copy_plain(kept, live);
        if (n < 0) {
            failed++;
            printf("OASIS_BACKUP could not put back %s\n", live);
            continue;
        }
        put++;
        if (it->db) { /* the old database's journal is not this one's */
            static const char *const AFTER[] = {"-journal", "-wal", "-shm"};
            for (int k = 0; k < 3; k++) {
                char extra[1100];
                snprintf(extra, sizeof(extra), "%s%s", live, AFTER[k]);
                unlink(extra);
            }
        }
    }
    if (made)
        snprintf(made, made_size, "%s", b.made);
    printf("OASIS_BACKUP restored \"%s\" library=%d put=%d failed=%d\n", name, library, put, failed);
    return put > 0;
}
