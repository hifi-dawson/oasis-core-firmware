/* See playlist_art.h. All but the picture's own making runs on the interface's thread. */
#include "playlist_art.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef OASIS_SONIX_COVERS
#include "src/gui/nowplaying/cover.h"
bool playlist_art_make(const char *image, const char *out);
bool playlist_art_load(const char *path, int size, cover_image_t *out);
#endif

typedef struct {
    char *name;
    int kind;
    unsigned picture;
} Entry;
static Entry *entries;
static int entry_count, entry_room;
static unsigned next_picture = 1;
static char list_path[600], folder[600];

static Entry *find(const char *name) {
    for (int i = 0; i < entry_count; i++)
        if (!strcmp(entries[i].name, name))
            return &entries[i];
    return NULL;
}
static void picture_gone(unsigned picture) {
    char path[640];
    if (picture && playlist_art_path(picture, path, sizeof(path)))
        unlink(path);
}
static void drop(Entry *e) {
    free(e->name);
    *e = entries[--entry_count];
}
static bool save(void) {
    if (!list_path[0])
        return true;
    char tmp[620];
    snprintf(tmp, sizeof(tmp), "%s.part", list_path);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return false;
    for (int i = 0; i < entry_count; i++)
        fprintf(f, "%d\t%u\t%s\n", entries[i].kind, entries[i].picture, entries[i].name);
    bool ok = !ferror(f) && !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok;
    ok = ok && !rename(tmp, list_path);
    if (!ok)
        unlink(tmp);
    return ok;
}
static Entry *add(const char *name, int kind, unsigned picture) {
    if (entry_count == entry_room) {
        int room = entry_room ? entry_room * 2 : 16;
        Entry *more = realloc(entries, (size_t)room * sizeof(*more));
        if (!more)
            return NULL;
        entries = more;
        entry_room = room;
    }
    char *copy = strdup(name);
    if (!copy)
        return NULL;
    entries[entry_count] = (Entry){copy, kind, picture};
    return &entries[entry_count++];
}
/* What the folder holds, for a number none of it has; and what a stop halfway through writing left. */
static void look_in_folder(void) {
    DIR *d = folder[0] ? opendir(folder) : NULL;
    struct dirent *de;
    while (d && (de = readdir(d))) {
        char *end;
        unsigned long n = strtoul(de->d_name, &end, 10);
        if (end == de->d_name)
            continue;
        if (n >= next_picture && n < 0x10000000ul)
            next_picture = (unsigned)n + 1;
        if (!strcmp(end, ".cover.part")) {
            char path[900];
            snprintf(path, sizeof(path), "%s/%s", folder, de->d_name);
            unlink(path);
        }
    }
    if (d)
        closedir(d);
}
void playlist_art_open(const char *data_dir) {
    for (int i = 0; i < entry_count; i++)
        free(entries[i].name);
    entry_count = 0;
    next_picture = 1;
    list_path[0] = folder[0] = 0;
    if (!data_dir || !data_dir[0])
        return;
    snprintf(list_path, sizeof(list_path), "%s/playlist-covers.txt", data_dir);
    snprintf(folder, sizeof(folder), "%s/playlist-covers", data_dir);
    FILE *f = fopen(list_path, "r");
    char line[400];
    while (f && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        char *a = strchr(line, '\t'), *b = a ? strchr(a + 1, '\t') : NULL;
        if (!b || !b[1])
            continue; /* not a line of this list: it is skipped, and goes at the next save */
        *a = *b = 0;
        int kind = atoi(line);
        unsigned picture = (unsigned)strtoul(a + 1, NULL, 10);
        if (kind < 0 || kind >= PLAYLIST_COVER_KINDS || kind == PLAYLIST_COVER_DEFAULT || find(b + 1) ||
            (kind == PLAYLIST_COVER_IMAGE && !picture))
            continue;
        if (add(b + 1, kind, kind == PLAYLIST_COVER_IMAGE ? picture : 0) && picture >= next_picture)
            next_picture = picture + 1;
    }
    if (f)
        fclose(f);
    look_in_folder();
}
int playlist_art_kind(const char *name) {
    Entry *e = find(name);
    return e ? e->kind : PLAYLIST_COVER_DEFAULT;
}
unsigned playlist_art_picture(const char *name) {
    Entry *e = find(name);
    return e ? e->picture : 0;
}
static bool put(const char *name, int kind, unsigned picture) {
    Entry *e = find(name);
    unsigned old = e ? e->picture : 0;
    if (kind == PLAYLIST_COVER_DEFAULT) {
        if (e)
            drop(e);
    } else if (e) {
        e->kind = kind;
        e->picture = picture;
    } else if (!add(name, kind, picture))
        return false;
    bool ok = save();
    if (old != picture)
        picture_gone(old);
    return ok;
}
bool playlist_art_set(const char *name, int kind) {
    return kind >= 0 && kind < PLAYLIST_COVER_KINDS && kind != PLAYLIST_COVER_IMAGE && put(name, kind, 0);
}
bool playlist_art_set_picture(const char *name, unsigned picture) {
    return picture && put(name, PLAYLIST_COVER_IMAGE, picture);
}
unsigned playlist_art_next(void) { return next_picture++; }
void playlist_art_rename(const char *from, const char *to) {
    Entry *e = find(from);
    if (!e || !strcmp(from, to))
        return;
    char *copy = strdup(to);
    if (!copy)
        return;
    Entry *there = find(to); /* left by a playlist of that name that went without Oasis's being told */
    if (there) {
        picture_gone(there->picture);
        drop(there);
        e = find(from);
    }
    free(e->name);
    e->name = copy;
    save();
}
void playlist_art_forget(const char *name) {
    Entry *e = find(name);
    if (!e)
        return;
    picture_gone(e->picture);
    drop(e);
    save();
}
void playlist_art_clear(void) {
    while (entry_count) {
        picture_gone(entries[0].picture);
        drop(&entries[0]);
    }
    save();
}
bool playlist_art_path(unsigned picture, char *out, size_t size) {
    if (!folder[0] || !picture)
        return false;
    int n = snprintf(out, size, "%s/%u.cover", folder, picture);
    return n > 0 && (size_t)n < size;
}

/* ---- A picture's file ---- */
#define PICTURE_LEAST 2
#define PICTURE_MOST 1024
static const char MAGIC[4] = {'O', 'P', 'C', '1'};
bool playlist_art_write(const char *path, const uint16_t *pixels, int side, int stride) {
    if (!pixels || side < PICTURE_LEAST || side > PICTURE_MOST || stride < side)
        return false;
    char dir[640], tmp[660];
    snprintf(dir, sizeof(dir), "%s", path);
    char *slash = strrchr(dir, '/');
    if (slash) {
        *slash = 0;
        mkdir(dir, 0755); /* there already, from the second on */
    }
    snprintf(tmp, sizeof(tmp), "%s.part", path);
    FILE *f = fopen(tmp, "wb");
    if (!f)
        return false;
    uint16_t head[2] = {(uint16_t)side, 0};
    bool ok = fwrite(MAGIC, 1, 4, f) == 4 && fwrite(head, 2, 2, f) == 2;
    for (int y = 0; ok && y < side; y++)
        ok = fwrite(pixels + (size_t)y * (size_t)stride, 2, (size_t)side, f) == (size_t)side;
    ok = ok && !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok;
    ok = ok && !rename(tmp, path);
    if (!ok)
        unlink(tmp);
    return ok;
}
uint16_t *playlist_art_read(const char *path, int *side) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    char magic[4];
    uint16_t head[2];
    uint16_t *pixels = NULL;
    if (fread(magic, 1, 4, f) == 4 && !memcmp(magic, MAGIC, 4) && fread(head, 2, 2, f) == 2 && head[0] >= PICTURE_LEAST &&
        head[0] <= PICTURE_MOST) {
        size_t count = (size_t)head[0] * head[0];
        pixels = malloc(count * 2);
        if (pixels && fread(pixels, 2, count, f) != count) {
            free(pixels);
            pixels = NULL;
        }
        if (pixels)
            *side = head[0];
    }
    fclose(f);
    return pixels;
}

#ifdef OASIS_SONIX_COVERS
/* What is free now, 0 when it cannot be told. */
static size_t memory_free(void) {
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f)
        return 0;
    char line[128];
    size_t kb = 0;
    while (fgets(line, sizeof(line), f))
        if (sscanf(line, "MemAvailable: %zu kB", &kb) == 1)
            break;
    fclose(f);
    return kb * 1024;
}
bool playlist_art_make(const char *image, const char *out) {
    struct stat st;
    if (stat(image, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0)
        return false;
    size_t room = memory_free();
    if (room && (size_t)st.st_size > room / 3) {
        fprintf(stderr, "oasis: %lld bytes is too much to read for a playlist's cover, with %zu free\n",
                (long long)st.st_size, room);
        return false;
    }
    cover_image_t picture;
    if (!cover_load_image_file(image, PLAYLIST_ART_SIZE, PLAYLIST_ART_SIZE, COVER_FIT_COVER, &picture))
        return false;
    int w = (int)picture.dsc.header.w, h = (int)picture.dsc.header.h, stride = (int)picture.dsc.header.stride / 2;
    bool ok = w == PLAYLIST_ART_SIZE && h == PLAYLIST_ART_SIZE &&
              playlist_art_write(out, (const uint16_t *)picture.pixels, PLAYLIST_ART_SIZE, stride);
    cover_free(&picture);
    return ok;
}
bool playlist_art_load(const char *path, int size, cover_image_t *out) {
    memset(out, 0, sizeof(*out));
    int side = 0;
    uint16_t *pixels = playlist_art_read(path, &side);
    if (!pixels)
        return false;
    cover_image_t whole;
    memset(&whole, 0, sizeof(whole));
    whole.pixels = (uint8_t *)pixels;
    whole.dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    whole.dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    whole.dsc.header.w = (uint32_t)side;
    whole.dsc.header.h = (uint32_t)side;
    whole.dsc.header.stride = (uint32_t)side * 2;
    whole.dsc.data_size = (uint32_t)side * (uint32_t)side * 2;
    whole.dsc.data = whole.pixels;
    if (side == size) {
        *out = whole;
        return true;
    }
    bool ok = cover_scaled_copy(&whole, size, out);
    cover_free(&whole);
    return ok;
}
#endif
