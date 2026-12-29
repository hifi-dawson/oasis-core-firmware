/* Backups of Oasis's settings, and the library if asked (D153). See backup.h. A backup is a folder:
 *
 *   Oasis Backups/2026-11-06 1630 manual/
 *       backup.txt                 when, what kind, with the library or not, the player, the Oasis, and
 *                                  the name it was given, in one an app made (D458)
 *       player/prefs.txt ...       what lives in Oasis's folder on the player, and SonixOS's settings
 *       card/.oasis/library.db ... what lives on the card, by its path from the card's root
 *
 * Made under a ".making" name and renamed when whole, so a folder without a dot is a whole backup.
 * Every file goes back through a copy beside it, renamed over it, so a restore cut short leaves each
 * file as it was or as it was backed up. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* syncfs */
#endif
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
/* A folder and the names in it written out of the cache, or all that waits to be on the card it is on. Where that can't be
 * done the log says so, no more: they are there all the same, and some drivers don't do it for a folder. */
static void flush_folder(const char *path, bool whole_card) {
    int fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0 || (whole_card ? syncfs(fd) : fsync(fd)))
        printf("OASIS_BACKUP could not flush %s: %s\n", path, strerror(errno));
    if (fd >= 0)
        close(fd);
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
/* Another model's config.ini goes back without how loud that player was and how its converter was set (D477): a level, a
 * limit or a gain is another loudness here, and a filter's number another filter. Those stay as they are on this player.
 * A name ending in "*" is every key that begins so. */
static const struct {
    const char *section, *key;
} STAYS[] = {{"player", "volume"}, {"player", "volume_balanced"}, {"player", "volume_usb"}, {"player", "start_volume"},
             {"wireless", "bt_volume"}, {"audio", "volume_scale"}, {"audio", "volume_limit*"}, {"audio", "high_gain"},
             {"audio", "dsd_gain*"}, {"audio", "dac_filter"}, {"audio", "dac_nos"}, {"audio", "dac_dre"}, {"audio", "dre"},
             {"audio", "digital_out"}, {"darwin", "*"}};
#define STAY_COUNT (sizeof(STAYS) / sizeof(STAYS[0]))
static const char *const STAY_SECTIONS[] = {"player", "wireless", "audio", "darwin"};
enum { STAY_SECTION_COUNT = sizeof(STAY_SECTIONS) / sizeof(STAY_SECTIONS[0]) };
static char *trimmed(char *s) {
    s += strspn(s, " \t\r\n");
    for (size_t n = strlen(s); n && strchr(" \t\r\n", s[n - 1]);)
        s[--n] = 0;
    return s;
}
/* A line as Sonix's config reads one: true with a new `section`, and `stays` for a key above. */
static bool config_line(const char *line, char *section, size_t size, bool *stays) {
    char copy[256];
    snprintf(copy, sizeof(copy), "%s", line);
    char *text = trimmed(copy), *end = strchr(text, *text == '[' ? ']' : '=');
    *stays = false;
    if (!end || *text == '#' || *text == ';')
        return false;
    *end = 0;
    if (*text == '[') {
        snprintf(section, size, "%s", trimmed(text + 1));
        return true;
    }
    text = trimmed(text);
    for (size_t i = 0; i < STAY_COUNT; i++) {
        size_t n = strcspn(STAYS[i].key, "*");
        if (!strcmp(section, STAYS[i].section) && !strncmp(text, STAYS[i].key, n) && (STAYS[i].key[n] || !text[n]))
            *stays = true;
    }
    return false;
}
/* This player's own of those in a section, under its heading where that is not written yet. */
static void put_own(FILE *out, FILE *own, const char *section, bool heading) {
    char line[256], in[32] = "", copy[256];
    bool stays;
    if (!own)
        return;
    rewind(own);
    while (fgets(line, sizeof(line), own)) {
        config_line(line, in, sizeof(in), &stays);
        if (!stays || strcmp(in, section))
            continue;
        if (heading)
            fprintf(out, "\n[%s]\n", section);
        heading = false;
        snprintf(copy, sizeof(copy), "%s", line);
        fprintf(out, "%s\n", trimmed(copy));
    }
}
/* As copy_plain, without the other model's, and with this player's own in their place. */
static long long copy_config(const char *from, const char *to) {
    char part[1200], line[256], section[32] = "";
    bool stays, put[STAY_SECTION_COUNT] = {false}, ended = true;
    FILE *in = fopen(from, "r"), *own = fopen(to, "r");
    if (!in || (!own && errno != ENOENT)) { /* its own not to be read: left as it is, or it would be lost */
        if (in)
            fclose(in);
        if (own)
            fclose(own);
        return -1;
    }
    snprintf(part, sizeof(part), "%s.part", to);
    make_parents(to);
    FILE *out = fopen(part, "w");
    while (out && fgets(line, sizeof(line), in)) {
        bool heading = config_line(line, section, sizeof(section), &stays);
        if (stays)
            continue;
        fputs(line, out);
        size_t n = strlen(line);
        ended = n ? line[n - 1] == '\n' : ended; /* a zero byte in a spoiled file ends a line early */
        for (int i = 0; heading && i < STAY_SECTION_COUNT; i++)
            if (!put[i] && !strcmp(section, STAY_SECTIONS[i])) {
                if (!ended)
                    fputc('\n', out);
                ended = put[i] = true;
                put_own(out, own, section, false);
            }
    }
    if (out && !ended)
        fputc('\n', out);
    for (int i = 0; out && i < STAY_SECTION_COUNT; i++)
        if (!put[i])
            put_own(out, own, STAY_SECTIONS[i], true);
    bool ok = out && !ferror(in) && !(own && ferror(own)) && !fflush(out) && !ferror(out) && !fsync(fileno(out));
    long long total = ok ? ftell(out) : -1;
    fclose(in);
    if (own)
        fclose(own);
    if (out)
        ok = !fclose(out) && ok;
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

/* The next line of f, its end (CRs and all, however many) taken off, or false after the last; *length its bytes, as there
 * may be a NUL among them. One that line has no space for is passed over to its end, and *whole is false: its tail is
 * never a line of its own (D458). */
static bool next_line(FILE *f, char *line, size_t size, size_t *length, bool *whole) {
    size_t n = 0, crs = 0; /* CRs are put in only once something follows them */
    int c;
    *whole = true;
    while ((c = getc(f)) != EOF && c != '\n') {
        if (c == '\r') {
            crs++;
            continue;
        }
        for (; crs; crs--)
            if (n + 1 < size)
                line[n++] = '\r';
            else
                *whole = false;
        if (n + 1 < size)
            line[n++] = (char)c;
        else
            *whole = false;
    }
    line[n] = 0;
    *length = n;
    return n || !*whole || c == '\n';
}
/* How many bytes the UTF-8 character at s has, or 0 where there is none: a stray byte, one cut short, one written longer
 * than it needs, half of a pair, one past U+10FFFF. */
static int letter_bytes(const unsigned char *s) {
    int n = s[0] < 0x80 ? 1 : s[0] >= 0xC2 && s[0] < 0xE0 ? 2 : (s[0] & 0xF0) == 0xE0 ? 3 : s[0] >= 0xF0 && s[0] < 0xF5 ? 4 : 0;
    for (int i = 1; i < n; i++)
        if ((s[i] & 0xC0) != 0x80)
            return 0;
    if ((s[0] == 0xE0 && s[1] < 0xA0) || (s[0] == 0xED && s[1] > 0x9F) || (s[0] == 0xF0 && s[1] < 0x90) || (s[0] == 0xF4 && s[1] > 0x8F))
        return 0;
    return n;
}
/* A backup's name as its note has it (D458), into out: control characters (U+0000 to U+001F, U+007F to U+009F) a space
 * each, cut at a whole character to LABEL_BYTES. "" where it isn't UTF-8 or there is nothing in it but spaces. */
#define LABEL_BYTES 150
static void read_label(const char *v, char *out) {
    const unsigned char *s = (const unsigned char *)v;
    size_t at = 0;
    bool seen = false, full = false;
    for (int n; *s; s += n) {
        if (!(n = letter_bytes(s))) {
            out[0] = 0;
            return;
        }
        bool control = *s < 0x20 || *s == 0x7F || (*s == 0xC2 && s[1] < 0xA0);
        size_t takes = control ? 1 : (size_t)n;
        full = full || at + takes > LABEL_BYTES; /* the rest is still read, to know that it is UTF-8 */
        if (full)
            continue;
        if (control)
            out[at] = ' ';
        else
            memcpy(out + at, s, takes);
        seen = seen || (!control && *s != ' ');
        at += takes;
    }
    out[seen ? at : 0] = 0;
}
static bool read_note(const char *folder, OasisBackup *b) {
    char path[1024], line[200];
    path_of(path, sizeof(path), folder, NOTE);
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    b->kind = -1;
    size_t length;
    bool whole, all_whole = true;
    while (next_line(f, line, sizeof(line), &length, &whole)) {
        all_whole = all_whole && whole;
        if (!whole)
            continue;
        if (!strncmp(line, "name=", 5)) { /* all of it, a NUL or a CR in it a control character like any other */
            for (size_t i = 5; i < length; i++)
                if (!line[i])
                    line[i] = ' ';
            read_label(line + 5, b->label);
            continue;
        }
        line[strcspn(line, "\r")] = 0; /* every other line ends at its first CR or NUL */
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
    if (!all_whole) /* no app writes a line that long: what it calls itself isn't trusted */
        b->label[0] = 0;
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
/* As newest_first, those with a name all before those without where named is so. */
static int wanted_first(const OasisBackup *x, const OasisBackup *y, bool named) {
    if (named && !x->label[0] != !y->label[0])
        return x->label[0] ? -1 : 1;
    return newest_first(x, y);
}
#define LIST_MAX 200
/* The max most wanted of them, newest first. Every one is read, as a card lists its folders in no order of time (D156), and
 * out holds the best so far. */
static int list(const BackupPlaces *p, OasisBackup *out, int max, bool named) {
    char root[600];
    root_of(p, root, sizeof(root));
    DIR *d = max > 0 ? opendir(root) : NULL;
    if (!d)
        return 0;
    int n = 0;
    for (struct dirent *e; (e = readdir(d));) {
        char folder[1024];
        if (!usable_name(e->d_name))
            continue;
        path_of(folder, sizeof(folder), root, e->d_name);
        OasisBackup b = {0};
        snprintf(b.name, sizeof(b.name), "%.79s", e->d_name); /* usable_name: shorter than that */
        if (!is_dir(folder) || !read_note(folder, &b))
            continue;
        int at = n;
        if (n < max)
            n++;
        else { /* full: in place of the least wanted, or not at all */
            at = 0;
            for (int i = 1; i < n; i++)
                if (wanted_first(&out[i], &out[at], named) > 0)
                    at = i;
            if (wanted_first(&b, &out[at], named) >= 0)
                continue;
        }
        out[at] = b;
    }
    closedir(d);
    qsort(out, (size_t)n, sizeof(OasisBackup), newest_first);
    return n;
}
int backup_list(const BackupPlaces *p, OasisBackup *out, int max) { return list(p, out, max, false); }
int backup_list_named(const BackupPlaces *p, OasisBackup *out, int max) { return list(p, out, max, true); }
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

/* ---- Taking one in (D460) ---- */

/* A folder itself, not a link to one. */
static bool is_own_dir(const char *path) {
    struct stat st;
    return !lstat(path, &st) && S_ISDIR(st.st_mode);
}
/* rel is a path in a backup, from its folder and with the slash ("/player/prefs.txt"): a folder on the way to a setting,
 * or one of the preset folders. */
static bool settings_folder(const char *rel) {
    size_t n = strlen(rel);
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        char kept[100];
        kept_of("", &ITEMS[i], kept, sizeof(kept));
        if (!ITEMS[i].library && !strncmp(kept, rel, n) && (kept[n] == '/' || (!kept[n] && ITEMS[i].folder)))
            return true;
    }
    return false;
}
/* And a file: the note, a setting, or one in a preset folder. None whose name starts with a dot: a write cut short is one. */
static bool settings_file(const char *rel) {
    const char *slash = strrchr(rel, '/');
    if (slash[1] == '.')
        return false;
    if (!strcmp(rel, "/" NOTE))
        return true;
    for (size_t i = 0; i < ITEM_COUNT; i++) {
        char kept[100];
        kept_of("", &ITEMS[i], kept, sizeof(kept));
        size_t n = ITEMS[i].folder ? (size_t)(slash - rel) : strlen(rel);
        if (!ITEMS[i].library && strlen(kept) == n && !strncmp(kept, rel, n))
            return true;
    }
    return false;
}
/* Whether everything under folder's rel ("" for all of it) is a settings backup's, no link followed. No deeper than the
 * folders settings_folder knows. What each name is comes with the listing, and the card is asked only where it doesn't say:
 * a preset folder may have any number of files. */
static bool settings_only(const char *folder, const char *rel) {
    char path[1400], child[600];
    if (snprintf(path, sizeof(path), "%s%s", folder, rel) >= (int)sizeof(path))
        return false;
    DIR *d = opendir(path);
    if (!d)
        return false;
    bool ok = true;
    while (ok) {
        struct stat st;
        errno = 0;
        struct dirent *e = readdir(d);
        if (!e) {
            ok = !errno;
            break;
        }
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        ok = snprintf(child, sizeof(child), "%s/%s", rel, e->d_name) < (int)sizeof(child) &&
             snprintf(path, sizeof(path), "%s%s", folder, child) < (int)sizeof(path);
        bool is_folder = e->d_type == DT_DIR, is_file = e->d_type == DT_REG;
        if (ok && e->d_type == DT_UNKNOWN) {
            ok = !lstat(path, &st);
            is_folder = ok && S_ISDIR(st.st_mode);
            is_file = ok && S_ISREG(st.st_mode);
        }
        ok = ok && (is_folder ? settings_folder(child) && settings_only(folder, child) : is_file && settings_file(child));
    }
    closedir(d);
    return ok;
}
/* Whether root has anything of that name, whatever the case of its ASCII letters, or the card finds something under it (FAT
 * and exFAT take other letters' cases as one too): 1, 0, or -1 where the card can't tell. */
static int name_there(const char *root, const char *name) {
    char target[1024];
    struct stat st;
    path_of(target, sizeof(target), root, name);
    if (!lstat(target, &st))
        return 1;
    if (errno != ENOENT)
        return -1;
    DIR *d = opendir(root);
    if (!d)
        return errno == ENOENT ? 0 : -1;
    int there = 0;
    while (!there) {
        errno = 0;
        struct dirent *e = readdir(d);
        if (!e) {
            there = errno ? -1 : 0;
            break;
        }
        there = !strcasecmp(e->d_name, name);
    }
    closedir(d);
    return there;
}
/* A note is read to its end, so one longer than any the apps write (4 KB) isn't opened. */
static bool short_note(const char *folder) {
    char path[1100];
    struct stat st;
    path_of(path, sizeof(path), folder, NOTE);
    return !lstat(path, &st) && S_ISREG(st.st_mode) && st.st_size <= 4096;
}
static bool not_taken(char *why, size_t size, const char *words) {
    snprintf(why, size, "%s", words);
    return false;
}
bool backup_take_in(const BackupPlaces *p, const char *name, char *why, size_t why_size) {
    char sync[600], staging[700], staged[1024], player[1100], root[600], target[1024];
    OasisBackup b = {0};
    if (!usable_name(name))
        return not_taken(why, why_size, BACKUP_NOT_A_NAME);
    path_of(sync, sizeof(sync), p->card, ".oasis-sync");
    path_of(staging, sizeof(staging), sync, "backups");
    path_of(staged, sizeof(staged), staging, name);
    path_of(player, sizeof(player), staged, "player");
    if (!is_own_dir(sync) || !is_own_dir(staging) || !is_own_dir(staged) || !is_own_dir(player) || !short_note(staged) ||
        !settings_only(staged, "") || !read_note(staged, &b) || b.kind != BACKUP_MANUAL || b.library)
        return not_taken(why, why_size, BACKUP_NOT_READ);
    root_of(p, root, sizeof(root));
    int there = name_there(root, name);
    if (there)
        return not_taken(why, why_size, there > 0 ? BACKUP_IS_THERE : BACKUP_NOT_NOW);
    path_of(target, sizeof(target), root, name);
    /* Its files first. Each was flushed as it was written, but was given its name after that, and on FAT its entry says
     * nothing of what is in it until the file is flushed again. All at once, as there may be any number. */
    flush_folder(staged, true);
    bool made = !mkdir(root, 0755), place = is_own_dir(root);
    if (!place || rename(staged, target)) {
        /* A FAT32 card finds a name in other letters' case ("Été" for "été") only now, by its short name. */
        there = place && (errno == EEXIST || errno == ENOTEMPTY);
        if (made)
            rmdir(root);
        return not_taken(why, why_size, there ? BACKUP_IS_THERE : BACKUP_NOT_NOW);
    }
    /* And the move, before the answer: itself, whose entry is as its files' were, and where it is now; then the rest, where
     * it was in it, which on FAT a flush of that folder alone can miss. So a power cut leaves it in both folders sooner than
     * in neither. It has moved whatever a flush says, so one that fails is no refusal. */
    flush_folder(target, false);
    flush_folder(root, false);
    if (made)
        flush_folder(p->card, false);
    flush_folder(staging, true);
    printf("OASIS_BACKUP took in \"%s\"\n", name);
    return true;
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
    /* Made on another player: Oasis's settings and the library, never that player's SonixOS settings (D172), nor its
     * volume, gain and filter (D477). */
    bool other = p->device && p->device[0] && strcmp(b.device, p->device);
    if (other)
        printf("OASIS_BACKUP made on the %s: SonixOS's settings, the volume, gain and filter here left as they are\n", b.device[0] ? b.device : "?");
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
        long long n = it->folder                                      ? copy_folder(kept, live)
                      : other && !strcmp(it->path, "config.ini") ? copy_config(kept, live)
                                                                 : copy_plain(kept, live);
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
