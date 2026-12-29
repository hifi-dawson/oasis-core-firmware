#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* d_type and lstat, and the host test's strict C11 */
#endif
#include "files.h"
#include "name_order.h"
#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define FILES_MAX 5000

static const char *const AUDIO[] = {"flac", "wav", "aif", "aiff", "ape", "alac", "m4a", "mp4", "aac", "mp2", "mp3", "ogg", "oga", "wma",
                                    "opus", "dsd", "dsf", "dff",  "dts", "wv",   "mpc", "tak", "tta", "iso", NULL};
static const char *const IMAGE[] = {"jpg", "jpeg", "png", "gif", NULL};
static const char *const TEXT[] = {"txt", "lrc", "nfo", "ini", "log", "md", "cue", "m3u", "m3u8", NULL};
static bool ext_in(const char *ext, const char *const *list) {
    for (; *list; list++)
        if (!strcasecmp(ext, *list))
            return true;
    return false;
}
int files_kind(const char *name) {
    const char *dot = strrchr(name, '.');
    if (!dot)
        return FILE_OTHER;
    return ext_in(dot + 1, AUDIO) ? FILE_AUDIO : ext_in(dot + 1, IMAGE) ? FILE_IMAGE : ext_in(dot + 1, TEXT) ? FILE_TEXT : FILE_OTHER;
}
static bool left_by_a_desktop(const char *name) {
    static const char *const JUNK[] = {"System Volume Information", "$RECYCLE.BIN", ".Trashes",   ".Spotlight-V100",
                                       ".fseventsd",                ".TemporaryItems", ".DS_Store", "desktop.ini",
                                       "Thumbs.db",                 NULL};
    for (const char *const *j = JUNK; *j; j++)
        if (!strcasecmp(name, *j))
            return true;
    return !strncmp(name, "._", 2);
}
static int entry_order(const void *a, const void *b) {
    const FileEntry *x = a, *y = b;
    if (x->dir != y->dir)
        return x->dir ? -1 : 1;
    return name_order(x->name, y->name); /* "Disc 2" before "Disc 10" (D412) */
}
bool files_read(const char *folder, FileList *out) {
    memset(out, 0, sizeof(*out));
    DIR *d = opendir(folder);
    if (!d)
        return false;
    int room = 0;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..") || left_by_a_desktop(de->d_name))
            continue;
        if (out->count >= FILES_MAX) {
            out->skipped++;
            continue;
        }
        if (out->count == room) {
            int more = room ? room * 2 : 64;
            FileEntry *grown = realloc(out->entries, (size_t)more * sizeof(*grown));
            if (!grown)
                break;
            out->entries = grown;
            room = more;
        }
        /* exFAT fills in no type, so a name that says what it is saves asking the card. */
        bool dir = de->d_type == DT_DIR;
        if (de->d_type == DT_UNKNOWN && files_kind(de->d_name) == FILE_OTHER) {
            char path[1280];
            struct stat st;
            snprintf(path, sizeof(path), "%s/%s", folder, de->d_name);
            dir = !stat(path, &st) && S_ISDIR(st.st_mode);
        }
        char *name = strdup(de->d_name);
        if (!name)
            break;
        out->entries[out->count++] = (FileEntry){name, dir};
    }
    closedir(d);
    if (out->count)
        qsort(out->entries, (size_t)out->count, sizeof(*out->entries), entry_order);
    return true;
}
void files_free(FileList *list) {
    for (int i = 0; i < list->count; i++)
        free(list->entries[i].name);
    free(list->entries);
    memset(list, 0, sizeof(*list));
}
long long files_size(const char *path) {
    struct stat st;
    return stat(path, &st) ? -1 : (long long)st.st_size;
}
void files_size_words(long long bytes, char *out, size_t size) {
    if (bytes < 1024)
        snprintf(out, size, "%lld B", bytes);
    else if (bytes < 1024 * 1024)
        snprintf(out, size, "%lld KB", (bytes + 512) / 1024);
    else if (bytes < 1024LL * 1024 * 1024) {
        long long tenths = (bytes * 10 + 512 * 1024) / (1024 * 1024);
        snprintf(out, size, "%lld.%lld MB", tenths / 10, tenths % 10);
    } else {
        long long tenths = (bytes * 10 + 512 * 1024 * 1024) / (1024LL * 1024 * 1024);
        snprintf(out, size, "%lld.%lld GB", tenths / 10, tenths % 10);
    }
}
static size_t put_utf8(char *out, uint32_t c) {
    if (c < 0x80) {
        out[0] = (char)c;
        return 1;
    }
    if (c < 0x800) {
        out[0] = (char)(0xC0 | c >> 6);
        out[1] = (char)(0x80 | (c & 0x3F));
        return 2;
    }
    if (c < 0x10000) {
        out[0] = (char)(0xE0 | c >> 12);
        out[1] = (char)(0x80 | (c >> 6 & 0x3F));
        out[2] = (char)(0x80 | (c & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | c >> 18);
    out[1] = (char)(0x80 | (c >> 12 & 0x3F));
    out[2] = (char)(0x80 | (c >> 6 & 0x3F));
    out[3] = (char)(0x80 | (c & 0x3F));
    return 4;
}
/* How long the UTF-8 sequence at p is, 0 when it is not one; n is what is left. */
static size_t utf8_length(const unsigned char *p, size_t n) {
    size_t length = p[0] < 0x80 ? 1 : (p[0] & 0xE0) == 0xC0 ? 2 : (p[0] & 0xF0) == 0xE0 ? 3 : (p[0] & 0xF8) == 0xF0 ? 4 : 0;
    if (!length || length > n)
        return 0;
    for (size_t i = 1; i < length; i++)
        if ((p[i] & 0xC0) != 0x80)
            return 0;
    return length;
}
/* Windows-1252 from 0x80 to 0x9F; from 0xA0 up it is the same numbers as Unicode. */
static const uint16_t CP1252[32] = {0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                    0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD, 0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                    0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178};
char *files_text(const char *path, bool *cut) {
    *cut = false;
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    unsigned char *raw = malloc(FILES_TEXT_MAX + 1);
    if (!raw) {
        fclose(f);
        return NULL;
    }
    size_t n = fread(raw, 1, FILES_TEXT_MAX + 1, f);
    bool failed = ferror(f);
    fclose(f);
    if (failed) {
        free(raw);
        return NULL;
    }
    if (n > FILES_TEXT_MAX) {
        *cut = true;
        n = FILES_TEXT_MAX;
    }
    /* At most three bytes of UTF-8 for any two bytes or one of what was read. */
    char *out = malloc(n * 3 + 1);
    if (!out) {
        free(raw);
        return NULL;
    }
    size_t at = 0, i = 0;
    bool wide_little = n >= 2 && raw[0] == 0xFF && raw[1] == 0xFE, wide_big = n >= 2 && raw[0] == 0xFE && raw[1] == 0xFF;
    if (wide_little || wide_big) {
        for (i = 2; i + 1 < n; i += 2) {
            uint32_t c = wide_little ? (uint32_t)raw[i] | (uint32_t)raw[i + 1] << 8 : (uint32_t)raw[i] << 8 | raw[i + 1];
            if (c >= 0xD800 && c < 0xDC00 && i + 3 < n) { /* a pair: four bytes in, four out */
                uint32_t low = wide_little ? (uint32_t)raw[i + 2] | (uint32_t)raw[i + 3] << 8 : (uint32_t)raw[i + 2] << 8 | raw[i + 3];
                if (low >= 0xDC00 && low < 0xE000) {
                    c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                    i += 2;
                }
            }
            if (c != '\r' && c)
                at += put_utf8(out + at, c);
        }
    } else {
        if (n >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF)
            i = 3;
        /* All UTF-8, but for what the cut left at the very end, or else Windows-1252. */
        bool utf8 = true;
        for (size_t p = i; p < n && utf8;) {
            size_t length = utf8_length(raw + p, n - p);
            if (!length && (!*cut || n - p >= 4))
                utf8 = false;
            else if (!length)
                n = p;
            else
                p += length;
        }
        for (; i < n; i++) {
            unsigned char c = raw[i];
            if (c == '\r' || !c)
                continue;
            if (c < 0x80 || utf8)
                out[at++] = (char)c;
            else
                at += put_utf8(out + at, c < 0xA0 ? CP1252[c - 0x80] : c);
        }
    }
    out[at] = 0;
    free(raw);
    return out;
}

/* ---- Changes (D229) ---- */

/* What the card says a path is; never a link followed (the card's exFAT has none, a computer's folder might). */
static int path_kind(const char *path) { /* 1 folder, 0 something else, -1 nothing there */
    struct stat st;
    if (lstat(path, &st))
        return -1;
    return S_ISDIR(st.st_mode) ? 1 : 0;
}
static int count_in(const char *path, int limit, int depth) {
    int kind = path_kind(path);
    if (kind <= 0)
        return kind < 0 ? -1 : 1;
    if (depth > 64)
        return -1;
    DIR *d = opendir(path);
    if (!d)
        return -1;
    int n = 0;
    struct dirent *de;
    char sub[1600];
    while ((de = readdir(d)) && n < limit) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..") || left_by_a_desktop(de->d_name))
            continue;
        snprintf(sub, sizeof(sub), "%s/%s", path, de->d_name);
        int more = count_in(sub, limit - n, depth + 1);
        if (more < 0) {
            closedir(d);
            return -1;
        }
        n += more;
    }
    closedir(d);
    return n < limit ? n : limit;
}
int files_count(const char *path, int limit) {
    return count_in(path, limit > 0 ? limit : 1, 0);
}
static int songs_in(const char *folder, char **out, int max, int depth) {
    FileList list;
    if (depth > 64 || !files_read(folder, &list))
        return 0;
    int n = 0;
    char sub[1600];
    for (int i = 0; i < list.count && n < max; i++) {
        const FileEntry *e = &list.entries[i];
        if ((!e->dir && files_kind(e->name) != FILE_AUDIO) || snprintf(sub, sizeof(sub), "%s/%s", folder, e->name) >= (int)sizeof(sub))
            continue;
        if (e->dir)
            n += songs_in(sub, out + n, max - n, depth + 1);
        else if ((out[n] = strdup(sub)))
            n++;
    }
    files_free(&list);
    return n;
}
int files_songs(const char *path, char **out, int max) {
    int kind = path_kind(path);
    if (kind == 1)
        return songs_in(path, out, max, 0);
    const char *slash = strrchr(path, '/');
    if (kind || max < 1 || files_kind(slash ? slash + 1 : path) != FILE_AUDIO || !(out[0] = strdup(path)))
        return 0;
    return 1;
}
bool files_has_folders(const char *folder) {
    DIR *d = opendir(folder);
    if (!d)
        return false;
    bool found = false;
    struct dirent *de;
    char sub[1600];
    while (!found && (de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
            continue;
        if (de->d_type == DT_DIR)
            found = true;
        else if (de->d_type == DT_UNKNOWN) { /* exFAT says nothing: asked */
            snprintf(sub, sizeof(sub), "%s/%s", folder, de->d_name);
            found = path_kind(sub) == 1;
        }
    }
    closedir(d);
    return found;
}
static bool delete_in(const char *path, int depth) {
    int kind = path_kind(path);
    if (kind < 0)
        return false;
    if (!kind)
        return !unlink(path);
    if (depth > 64)
        return false;
    DIR *d = opendir(path);
    if (!d)
        return false;
    bool all = true;
    struct dirent *de;
    char sub[1600];
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
            continue;
        if (snprintf(sub, sizeof(sub), "%s/%s", path, de->d_name) >= (int)sizeof(sub)) {
            all = false;
            continue;
        }
        all = delete_in(sub, depth + 1) && all;
    }
    closedir(d);
    return !rmdir(path) && all;
}
bool files_delete(const char *path) {
    return path && path[0] && delete_in(path, 0);
}
int files_move(const char *path, const char *folder, char *moved_to, size_t size) {
    if (size)
        moved_to[0] = 0;
    const char *slash = strrchr(path, '/');
    if (!slash || !slash[1] || path_kind(path) < 0 || path_kind(folder) != 1)
        return FILES_NOT_MOVED;
    size_t parent = (size_t)(slash - path), len = strlen(path);
    /* The card is blind to case, so these are too. */
    if (strlen(folder) == parent && !strncasecmp(folder, path, parent))
        return FILES_ALREADY_THERE;
    if (!strncasecmp(folder, path, len) && (folder[len] == 0 || folder[len] == '/'))
        return FILES_INTO_ITSELF;
    char to[1600];
    if (snprintf(to, sizeof(to), "%s/%s", folder, slash + 1) >= (int)sizeof(to))
        return FILES_NOT_MOVED;
    if (path_kind(to) >= 0)
        return FILES_NAME_TAKEN;
    if (rename(path, to))
        return errno == EXDEV ? FILES_OTHER_CARD : FILES_NOT_MOVED;
    snprintf(moved_to, size, "%s", to);
    return FILES_MOVED;
}
bool files_under(const char *path, const char *from) {
    if (!path || !from || !from[0])
        return false;
    size_t n = strlen(from);
    return !strncmp(path, from, n) && (path[n] == 0 || path[n] == '/');
}
int files_gone_from(const char *const *paths, int count, const char *from, int *gone) {
    int n = 0;
    for (int i = 0; i < count; i++)
        if (files_under(paths[i], from))
            gone[n++] = i;
    return n;
}
