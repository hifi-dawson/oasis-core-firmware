/* The card's layout (D321). */
#include "card_layout.h"
#include "backup.h" /* BACKUP_FOLDER */

#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

bool card_layout_find(const char *card, const char *name, char *out, size_t size) {
    snprintf(out, size, "%s", name);
    DIR *d = card && card[0] ? opendir(card) : NULL;
    if (!d)
        return false;
    bool found = false;
    struct dirent *de;
    char path[1200];
    while (!found && (de = readdir(d))) {
        if (strcasecmp(de->d_name, name))
            continue;
        struct stat st;
        snprintf(path, sizeof(path), "%s/%s", card, de->d_name);
        if (de->d_type == DT_DIR || ((de->d_type == DT_UNKNOWN || de->d_type == DT_LNK) && !stat(path, &st) &&
                                     S_ISDIR(st.st_mode))) {
            snprintf(out, size, "%s", de->d_name);
            found = true;
        }
    }
    closedir(d);
    return found;
}

/* A JSON string at s (past its opening quote) into out, as UTF-8; the end past its closing quote, NULL if it has none. */
static const char *json_string(const char *s, const char *end, char *out, size_t size) {
    size_t n = 0;
    while (s < end && *s != '"') {
        unsigned c = (unsigned char)*s++;
        char bytes[4];
        size_t k = 1;
        bytes[0] = (char)c;
        if (c == '\\') {
            if (s >= end)
                return NULL;
            c = (unsigned char)*s++;
            switch (c) {
            case 'n': bytes[0] = '\n'; break;
            case 't': bytes[0] = '\t'; break;
            case 'r': bytes[0] = '\r'; break;
            case 'b': bytes[0] = '\b'; break;
            case 'f': bytes[0] = '\f'; break;
            case 'u': {
                if (end - s < 4)
                    return NULL;
                char hex[5] = {s[0], s[1], s[2], s[3], 0};
                char *stop;
                unsigned long u = strtoul(hex, &stop, 16);
                if (*stop)
                    return NULL;
                s += 4;
                if (u < 0x80)
                    bytes[0] = (char)u;
                else if (u < 0x800) {
                    bytes[0] = (char)(0xC0 | (u >> 6));
                    bytes[1] = (char)(0x80 | (u & 0x3F));
                    k = 2;
                } else { /* a surrogate half comes out as written: no folder name needs one here */
                    bytes[0] = (char)(0xE0 | (u >> 12));
                    bytes[1] = (char)(0x80 | ((u >> 6) & 0x3F));
                    bytes[2] = (char)(0x80 | (u & 0x3F));
                    k = 3;
                }
                break;
            }
            default: bytes[0] = (char)c; /* \" \\ \/ */
            }
        }
        if (n + k < size) {
            memcpy(out + n, bytes, k);
            n += k;
        }
    }
    if (size)
        out[n < size ? n : size - 1] = 0;
    return s < end ? s + 1 : NULL;
}

static const char *const KEPT[] = {BACKUP_FOLDER, ".oasis"};
#define KEPT_COUNT (sizeof(KEPT) / sizeof(KEPT[0]))
/* By name: the path's first part is one of them as a card may take it, in any letter case (U+0131 and U+017F are I and S to
 * some cards) and without the dots and spaces at its end. So it is known while the folder isn't there yet. */
static bool kept_name(const char *p) {
    for (size_t i = 0; i < KEPT_COUNT; i++) {
        const char *s = p, *k = KEPT[i];
        for (; *k; k++) {
            if (tolower((unsigned char)*s) == tolower((unsigned char)*k))
                s++;
            else if ((*k == 'i' && !strncmp(s, "\xC4\xB1", 2)) || (*k == 's' && !strncmp(s, "\xC5\xBF", 2)))
                s += 2;
            else
                break;
        }
        if (!*k && (s += strspn(s, ". "), !*s || *s == '/'))
            return true;
    }
    return false;
}
/* By being the same folder on the card, at any part of the path: a FAT card has a short name for each too ("OASISB~1").
 * Each is held open meanwhile, so that its number stays its own. */
static bool kept_folder(const char *card, const char *p) {
    char path[PATH_MAX];
    bool kept = false;
    for (size_t i = 0; i < KEPT_COUNT && !kept; i++) {
        struct stat own, st;
        int n = snprintf(path, sizeof(path), "%s/%s", card, KEPT[i]);
        int fd = n < (int)sizeof(path) ? open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC) : -1;
        if (fd < 0)
            continue;
        n = snprintf(path, sizeof(path), "%s/%s", card, p);
        kept = n >= (int)sizeof(path) || fstat(fd, &own);
        for (char *s = path + strlen(card) + 1; s && !kept;) {
            char *e = strchr(s, '/');
            if (e)
                *e = 0;
            kept = !stat(path, &st) && st.st_dev == own.st_dev && st.st_ino == own.st_ino;
            if (e)
                *e = '/';
            s = e ? e + 1 : NULL;
        }
        close(fd);
    }
    return kept;
}
bool card_layout_kept(const char *card, const char *path) { return kept_name(path) || kept_folder(card, path); }

/* card.json's own musicFolder, a key of its top object, into out: false when it has none. */
static bool card_json_music(const char *card, char *out, size_t size) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/.oasis-sync/card.json", card);
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    char *text = malloc(256 * 1024);
    size_t len = text ? fread(text, 1, 256 * 1024, f) : 0;
    fclose(f);
    if (!text)
        return false;
    const char *s = text, *end = text + len;
    int depth = 0;
    bool found = false, key = true; /* in the top object, a string where a key goes is a key */
    char word[256];
    while (s < end && !found) {
        char c = *s++;
        if (c == '{' || c == '[') {
            depth++;
            key = c == '{';
        } else if (c == '}' || c == ']')
            depth--;
        else if (c == ',')
            key = true; /* inside an array too, but only the top object's keys are looked at */
        else if (c == '"') {
            bool was_key = key && depth == 1;
            if (!(s = json_string(s, end, word, sizeof(word))))
                break;
            key = false;
            if (!was_key || strcmp(word, "musicFolder"))
                continue;
            while (s < end && (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n'))
                s++;
            if (s >= end || *s++ != ':')
                break;
            while (s < end && (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n'))
                s++;
            if (s < end && *s == '"' && json_string(s + 1, end, out, size))
                found = true;
            break;
        }
    }
    free(text);
    return found;
}

bool card_layout_music(const char *card, char *out, size_t size) {
    char folder[256];
    if (card_json_music(card, folder, sizeof(folder))) {
        const char *p = folder;
        while (*p == '/' || *p == '\\')
            p++;
        size_t n = strcspn(p, "/\\"); /* a folder inside another: the top one is what a scan chooses */
        if (n && p[0] != '.') { /* never ".", ".." or Oasis's own dot folders */
            char top[256];
            snprintf(top, sizeof(top), "%.*s", (int)n, p);
            if (!card_layout_kept(card, top)) /* nor its backups, by any name */
                return card_layout_find(card, top, out, size);
        }
    }
    return card_layout_find(card, CARD_LAYOUT_MUSIC, out, size);
}

bool card_layout_podcasts(const char *card, char *out, size_t size) {
    if (card_layout_find(card, CARD_LAYOUT_PODCASTS, out, size))
        return true;
    if (card_layout_find(card, CARD_LAYOUT_PODCAST, out, size))
        return true;
    snprintf(out, size, "%s", CARD_LAYOUT_PODCASTS);
    return false;
}

/* path is name, or inside it, under card: compared without regard to case, as the card is. */
static bool under_top(const char *card, const char *path, const char *name) {
    size_t c = strlen(card), n = strlen(name);
    if (strncmp(path, card, c) || path[c] != '/')
        return false;
    const char *rest = path + c + 1;
    return !strncasecmp(rest, name, n) && (rest[n] == 0 || rest[n] == '/');
}

int card_layout_in(const char *card, const char *path) {
    char name[256];
    card_layout_music(card, name, sizeof(name));
    if (under_top(card, path, name))
        return CARD_LAYOUT_IN_MUSIC;
    if (under_top(card, path, CARD_LAYOUT_BOOKS))
        return CARD_LAYOUT_IN_BOOKS;
    card_layout_podcasts(card, name, sizeof(name));
    if (under_top(card, path, name))
        return CARD_LAYOUT_IN_PODCASTS;
    return CARD_LAYOUT_IN_NONE;
}
