/* Equalizer presets in DAP sync (D362) and the Equalizer's own preset files (D363): see oasis_presets.h. Its own file
 * work on the presets' folders, so that it is tried on the host without Sonix; the JSON is ws_json.c's. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "oasis_presets.h"
#include "ws_json.h"

#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

const int OASIS_PRESETS_GRAPHIC_BANDS[OASIS_PRESETS_BANDS] = {31, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};

enum { KIND_PEQ, KIND_EQ, KINDS };
static const char *const KIND_NAME[KINDS] = {"peq", "eq"};
static const char *const KIND_DIR[KINDS] = {".oasis/PEQ", ".oasis/EQ"};
static const char *const KIND_EXT[KINDS] = {".txt", ".txt"};

/* ---- Files ---- */

static bool mkdirs(const char *path) {
    char p[1024];
    snprintf(p, sizeof(p), "%s", path);
    for (char *c = p + 1; *c; c++) {
        if (*c != '/')
            continue;
        *c = 0;
        if (mkdir(p, 0755) && errno != EEXIST)
            return false;
        *c = '/';
    }
    return !mkdir(p, 0755) || errno == EEXIST;
}
/* Written to path".part", then renamed into place, so a card pulled out leaves the last good one. */
static bool write_whole(const char *path, const void *data, size_t n) {
    char part[1200];
    if (snprintf(part, sizeof(part), "%s.part", path) >= (int)sizeof(part))
        return false;
    FILE *f = fopen(part, "wb");
    if (!f)
        return false;
    bool ok = fwrite(data, 1, n, f) == n && !ferror(f) && !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok;
    if (!ok || rename(part, path)) {
        unlink(part);
        return false;
    }
    return true;
}
/* The whole of a regular file no longer than max, NUL-ended; NULL when it can't be read or is longer. */
static char *read_upto(const char *path, size_t max, size_t *len) {
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode) || (unsigned long long)st.st_size > max)
        return NULL;
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    char *buf = malloc((size_t)st.st_size + 1);
    size_t n = buf ? fread(buf, 1, (size_t)st.st_size + 1, f) : 0;
    fclose(f);
    if (!buf || n > (size_t)st.st_size) { /* grown since */
        free(buf);
        return NULL;
    }
    buf[n] = 0;
    if (len)
        *len = n;
    return buf;
}
static void took_in_path(const char *card, const char *id, char *out, size_t size) {
    snprintf(out, size, "%s/.oasis/sync/%s-presets-took-in.txt", card, id);
}
static void read_took_in(const char *card, const char *id, char *out, size_t size) {
    char path[1200];
    took_in_path(card, id, path, sizeof(path));
    out[0] = 0;
    char *t = read_upto(path, 4096, NULL);
    if (t) {
        snprintf(out, size, "%s", t);
        out[strcspn(out, "\r\n")] = 0;
        free(t);
    }
}

/* ---- Names ---- */

/* The next character of UTF-8 text, or -1 when it isn't UTF-8 there (*s then past the byte). */
static long next_char(const unsigned char **s) {
    const unsigned char *p = *s;
    unsigned c = *p++;
    int more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
    if (more < 0) {
        *s = p;
        return -1;
    }
    unsigned v = more ? c & (0x3F >> more) : c;
    for (int i = 0; i < more; i++, p++) {
        if ((*p & 0xC0) != 0x80) {
            *s = p;
            return -1;
        }
        v = v << 6 | (*p & 0x3F);
    }
    *s = p;
    if ((more == 2 && v < 0x800) || (more == 3 && (v < 0x10000 || v > 0x10FFFF)) || (v >= 0xD800 && v < 0xE000))
        return -1;
    return (long)v;
}
static bool is_utf8(const char *text, size_t n) {
    const unsigned char *s = (const unsigned char *)text, *end = s + n;
    while (s < end) {
        if (!*s) /* no NUL in a text */
            return false;
        if (next_char(&s) < 0 || s > end)
            return false;
    }
    return true;
}

bool oasis_presets_name_ok(const char *name) {
    size_t n = name ? strlen(name) : 0;
    if (!n || n > 100 || name[0] == '.' || name[0] == ' ' || name[n - 1] == ' ')
        return false;
    const unsigned char *s = (const unsigned char *)name;
    while (*s) {
        long c = next_char(&s);
        if (c < 0 || c < 0x20 || c == 0x7F || (c >= 0x80 && c < 0xA0) || (c < 0x80 && strchr("/\\:*?\"<>|", (int)c)))
            return false;
    }
    return true;
}

/* Lowercase, for keys: the scripts players' names are mostly in. Full Unicode mapping is the computer's (the spec's
 * lineLinks rule); a name differing from another only past these is matched by the card itself, which is blind to
 * case. */
static long lower(long c) {
    if (c >= 'A' && c <= 'Z')
        return c + 32;
    if (c < 0xC0)
        return c;
    if (c <= 0xDE)
        return c == 0xD7 ? c : c + 32;
    if ((c >= 0x100 && c <= 0x12F) || (c >= 0x132 && c <= 0x137) || (c >= 0x14A && c <= 0x177))
        return c & 1 ? c : c + 1;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E))
        return c & 1 ? c + 1 : c;
    if (c == 0x178)
        return 0xFF;
    if (c == 0x386)
        return 0x3AC;
    if (c >= 0x388 && c <= 0x38A)
        return c + 37;
    if (c == 0x38C)
        return 0x3CC;
    if (c == 0x38E || c == 0x38F)
        return c + 63;
    if (c >= 0x391 && c <= 0x3A9 && c != 0x3A2)
        return c + 32;
    if (c >= 0x400 && c <= 0x40F)
        return c + 80;
    if (c >= 0x410 && c <= 0x42F)
        return c + 32;
    return c;
}
bool oasis_presets_same_key(const char *a, const char *b) {
    const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b;
    while (*x && *y) {
        const unsigned char *x0 = x, *y0 = y;
        long cx = next_char(&x), cy = next_char(&y);
        if (cx < 0 || cy < 0) { /* not UTF-8: the bytes themselves */
            if (*x0 != *y0)
                return false;
            x = x0 + 1;
            y = y0 + 1;
            continue;
        }
        if (lower(cx) != lower(cy))
            return false;
    }
    return !*x && !*y;
}

/* ---- The graphic equalizer's text ---- */

static bool line_starts(const char *s, const char *word) {
    size_t n = strlen(word);
    return !strncasecmp(s, word, n);
}

typedef struct {
    double f, g;
    int at; /* its place in the text */
} Point;
static int point_order(const void *a, const void *b) {
    const Point *x = a, *y = b;
    return x->f < y->f ? -1 : x->f > y->f ? 1 : x->at - y->at;
}
static void note_left_out(OasisGraphicReading *what, double f) {
    if (what->left_n < (int)(sizeof(what->left_out) / sizeof(what->left_out[0])))
        what->left_out[what->left_n] = f;
    what->left_n++;
}

bool oasis_presets_graphic_import(const char *text, const int *bands, int n, double step, double *gains,
                                  OasisGraphicReading *what) {
    OasisGraphicReading none;
    if (!what)
        what = &none;
    *what = (OasisGraphicReading){0};
    for (int b = 0; b < n; b++)
        gains[b] = 0;
    if (!text || n <= 0)
        return false;
    const char *s = text;
    if ((unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
        s += 3;
    /* The first line that begins GraphicEQ:, in any case. */
    const char *line = NULL;
    for (const char *l = s; l && *l; l = strchr(l, '\n'), l = l ? l + 1 : NULL) {
        const char *t = l;
        while (*t == ' ' || *t == '\t')
            t++;
        if (line_starts(t, "GraphicEQ:")) {
            line = t + strlen("GraphicEQ:");
            break;
        }
    }
    if (!line)
        return false;
    size_t len = strcspn(line, "\r\n");
    /* Its points: a frequency and a gain each, split on ";". */
    int cap = 64, count = 0;
    Point *pts = malloc((size_t)cap * sizeof(Point));
    for (size_t at = 0; pts && at < len;) {
        size_t part = strcspn(line + at, ";");
        if (at + part > len)
            part = len - at;
        char point[128];
        if (part < sizeof(point)) {
            memcpy(point, line + at, part);
            point[part] = 0;
            char *end, *end2 = NULL;
            double f = strtod(point, &end), g = end != point ? strtod(end, &end2) : 0;
            bool ok = end != point && end2 != end && f > 0 && isfinite(f) && isfinite(g);
            if (ok) {
                while (*end2 == ' ' || *end2 == '\t')
                    end2++;
                ok = !*end2;
            }
            if (ok && count == cap) {
                cap *= 2;
                Point *more = realloc(pts, (size_t)cap * sizeof(Point));
                if (!more)
                    break;
                pts = more;
            }
            if (ok) {
                pts[count] = (Point){f, g, count};
                count++;
            }
        }
        at += part + 1;
    }
    bool *taken = pts ? calloc((size_t)(count ? count : 1), sizeof(bool)) : NULL;
    if (!pts || !taken) {
        free(pts);
        free(taken);
        return false;
    }
    double low = bands[0], high = bands[0];
    for (int b = 1; b < n; b++) {
        low = bands[b] < low ? bands[b] : low;
        high = bands[b] > high ? bands[b] : high;
    }
    if (count <= n) {
        /* No more points than bands: each band takes the point nearest it by ratio, within 1.12. */
        for (int b = 0; b < n; b++) {
            int best = -1;
            double best_d = 0;
            for (int i = 0; i < count; i++) {
                double r = pts[i].f / bands[b];
                if (r > 1.12 || r < 1 / 1.12)
                    continue;
                double d = fabs(log(r));
                if (best < 0 || d < best_d) {
                    best = i;
                    best_d = d;
                }
            }
            if (best >= 0) {
                taken[best] = true;
                gains[b] = pts[best].g;
            }
        }
        for (int i = 0; i < count; i++)
            if (!taken[i] && pts[i].g != 0)
                note_left_out(what, pts[i].f);
    } else {
        /* A curve: each band takes it where it is, on a log-frequency scale. Past either end, the end point's gain
         * within 1.12 of it, else 0 dB. A non-zero point beyond the bands' own reach is left out. */
        for (int i = 0; i < count; i++)
            if (pts[i].g != 0 && (pts[i].f < low / 1.12 || pts[i].f > high * 1.12))
                note_left_out(what, pts[i].f);
        Point *sorted = malloc((size_t)count * sizeof(Point));
        if (!sorted) {
            free(pts);
            free(taken);
            return false;
        }
        memcpy(sorted, pts, (size_t)count * sizeof(Point));
        qsort(sorted, (size_t)count, sizeof(Point), point_order);
        for (int b = 0; b < n; b++) {
            double f = bands[b];
            const Point *first = &sorted[0], *last = &sorted[count - 1];
            if (f < first->f)
                gains[b] = first->f / f <= 1.12 ? first->g : 0;
            else if (f > last->f)
                gains[b] = f / last->f <= 1.12 ? last->g : 0;
            else {
                int i = 0;
                while (sorted[i].f < f)
                    i++;
                if (sorted[i].f == f)
                    gains[b] = sorted[i].g;
                else {
                    const Point *a = &sorted[i - 1], *c = &sorted[i];
                    double t = log(f / a->f) / log(c->f / a->f);
                    gains[b] = a->g + t * (c->g - a->g);
                }
            }
        }
        free(sorted);
    }
    /* Held to 12 dB, each band held named, then to the step, half away from zero. */
    for (int b = 0; b < n; b++) {
        double g = gains[b];
        if (g > OASIS_PRESETS_GAIN_MAX || g < -OASIS_PRESETS_GAIN_MAX) {
            g = g > 0 ? OASIS_PRESETS_GAIN_MAX : -OASIS_PRESETS_GAIN_MAX;
            if (what->clamped_n < (int)(sizeof(what->clamped) / sizeof(what->clamped[0])))
                what->clamped[what->clamped_n++] = bands[b];
        }
        if (step > 0) {
            double q = g / step;
            q = q < 0 ? -floor(-q + 0.5 + 1e-9) : floor(q + 0.5 + 1e-9);
            if (fabs(q * step - g) > 1e-9)
                what->rounded = true;
            g = q * step;
        }
        gains[b] = g == 0 ? 0 : g;
    }
    free(pts);
    free(taken);
    return true;
}

bool oasis_presets_graphic_read(const char *text, const int *bands, int n, double step, double *gains, double *left_out,
                                int *left_n, int left_max) {
    OasisGraphicReading what;
    bool ok = oasis_presets_graphic_import(text, bands, n, step, gains, &what);
    if (left_n) {
        *left_n = 0;
        int kept = what.left_n < (int)(sizeof(what.left_out) / sizeof(what.left_out[0])) ? what.left_n : (int)(sizeof(what.left_out) / sizeof(what.left_out[0]));
        for (int i = 0; i < kept && *left_n < left_max; i++) {
            if (left_out)
                left_out[*left_n] = what.left_out[i];
            (*left_n)++;
        }
    }
    return ok;
}

/* The shortest decimal that reads back as v, with a "." and no trailing zero; "0" for either zero. */
static void shortest(double v, char *out, size_t size) {
    if (v == 0 || !isfinite(v)) {
        snprintf(out, size, "0");
        return;
    }
    for (int d = 0; d <= 17; d++) {
        snprintf(out, size, "%.*f", d, v);
        if (strtod(out, NULL) == v)
            return;
    }
}
bool oasis_presets_graphic_text(const int *bands, const double *gains, int n, char *out, size_t size) {
    size_t at = (size_t)snprintf(out, size, "GraphicEQ:");
    for (int b = 0; b < n && at < size; b++) {
        char g[48];
        shortest(gains[b], g, sizeof(g));
        at += (size_t)snprintf(out + at, size - at, "%s %d %s", b ? ";" : "", bands[b], g);
    }
    return at < size;
}

/* ---- Parametric presets' filters, counted as Sonix's peq_read_apo counts them ---- */

static char *next_word(char **cursor) {
    char *p = *cursor;
    while (*p == ' ' || *p == '\t')
        p++;
    if (!*p || *p == '\r' || *p == '\n') {
        *cursor = p;
        return NULL;
    }
    char *word = p;
    while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n')
        p++;
    if (*p)
        *p++ = '\0';
    *cursor = p;
    return word;
}
static bool word_number(const char *word) {
    if (!word)
        return false;
    char *end = NULL;
    strtod(word, &end);
    return end != word;
}
static bool apo_type(const char *name) {
    static const char *const TYPES[] = {"PK", "PEQ", "MODAL", "LSC", "LS", "HSC", "HS", "LP", "LPQ", "HP", "HPQ"};
    for (size_t i = 0; i < sizeof(TYPES) / sizeof(TYPES[0]); i++)
        if (!strcasecmp(name, TYPES[i]))
            return true;
    return false;
}
enum { FILTER_OK, FILTER_UNUSABLE, FILTER_EMPTY };
static int apo_filter(char *rest) {
    char *cursor = rest, *word = next_word(&cursor);
    if (!word)
        return FILTER_EMPTY;
    if (!strcasecmp(word, "ON") || !strcasecmp(word, "OFF"))
        word = next_word(&cursor);
    if (!word || !strcasecmp(word, "None"))
        return FILTER_EMPTY;
    if (!apo_type(word))
        return FILTER_UNUSABLE;
    bool have_fc = false;
    while ((word = next_word(&cursor)) != NULL) {
        if (!strcasecmp(word, "Fc") && word_number(next_word(&cursor)))
            have_fc = true;
        else if (!strcasecmp(word, "Gain") && word_number(next_word(&cursor)))
            ;
        else if (!strcasecmp(word, "Q") && word_number(next_word(&cursor)))
            ;
        else if (!strcasecmp(word, "BW")) {
            char *unit = next_word(&cursor);
            if (unit && !strcasecmp(unit, "Oct"))
                next_word(&cursor);
        }
    }
    return have_fc ? FILTER_OK : FILTER_UNUSABLE;
}
bool oasis_presets_peq_filters(const char *path, int *used, int *total) {
    *used = *total = 0;
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    int count = 0, ignored = 0;
    char line[256]; /* as the engine reads it: a longer line is read in parts */
    bool first = true;
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        if (first && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF)
            p += 3;
        first = false;
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == '#' || *p == '\0')
            continue;
        char *colon = strchr(p, ':');
        if (!colon)
            continue;
        *colon = '\0';
        if (!strncasecmp(p, "Channel", 7)) {
            if (count > 0) /* a second curve: the engine plays the first */
                break;
        } else if (!strncasecmp(p, "Filter", 6)) {
            int kind = apo_filter(colon + 1);
            if (kind == FILTER_EMPTY)
                continue;
            if (kind == FILTER_OK && count < OASIS_PRESETS_PEQ_FILTERS)
                count++;
            else
                ignored++;
        }
    }
    fclose(f);
    *used = count;
    *total = count + ignored;
    return true;
}

/* ---- This player's presets ---- */

typedef struct {
    char name[104];
} Name;
static int name_order(const void *a, const void *b) { return strcasecmp(((const Name *)a)->name, ((const Name *)b)->name); }

/* A preset as the sync names it: its file's name less ".txt" and less AutoEq's " ParametricEQ" (the PEQ folder) or
 * " GraphicEQ" (the EQ folder), as the Presets pages show it and every app's import names it. */
static const char *const KIND_SUFFIX[KINDS] = {" ParametricEQ", " GraphicEQ"};
typedef struct {
    char file[120]; /* as it is in the folder, ".txt" and all */
    char name[104]; /* what the sync calls it */
} Listed;
static int listed_order(const void *a, const void *b) {
    const Listed *x = a, *y = b;
    /* The pages' order: by the file's own name less ".txt", without case. */
    size_t nx = strlen(x->file) - 4, ny = strlen(y->file) - 4, n = nx < ny ? nx : ny;
    int c = strncasecmp(x->file, y->file, n);
    return c ? c : nx < ny ? -1 : nx > ny ? 1 : strcmp(x->file, y->file);
}
/* The presets of a kind's folder as the sync lists them, in the pages' order; how many (at most max). Two files whose
 * names share a key once shown ("X.txt" and "X ParametricEQ.txt") are one preset to a computer: the first the page
 * lists is it, and the other is left out of the sync (the page still shows both). A name the sync can't carry (not
 * its own safe name) is left out too. */
static int list_dir(const char *dir, int kind, Listed *out, int max) {
    DIR *d = opendir(dir);
    if (!d)
        return 0;
    int n = 0;
    struct dirent *e;
    while (n < max && (e = readdir(d)) != NULL) {
        size_t len = strlen(e->d_name);
        if (len < 5 || e->d_name[0] == '.' || strcasecmp(e->d_name + len - 4, KIND_EXT[kind]) || len >= sizeof(out[n].file) ||
            len - 4 >= sizeof(out[n].name))
            continue;
        memcpy(out[n].file, e->d_name, len + 1); /* len is shorter than file, checked above */
        snprintf(out[n].name, sizeof(out[n].name), "%.*s", (int)(len - 4), e->d_name);
        size_t base = len - 4, tail = strlen(KIND_SUFFIX[kind]);
        if (base > tail && !strcmp(out[n].name + base - tail, KIND_SUFFIX[kind]))
            out[n].name[base - tail] = 0;
        if (oasis_presets_name_ok(out[n].name))
            n++;
    }
    closedir(d);
    qsort(out, (size_t)n, sizeof(Listed), listed_order);
    int kept = 0;
    for (int i = 0; i < n; i++) {
        bool taken = false;
        for (int k = 0; k < kept && !taken; k++)
            taken = oasis_presets_same_key(out[k].name, out[i].name);
        if (!taken)
            out[kept++] = out[i];
    }
    return kept;
}
static int list_kind(const char *card, int kind, Listed *out, int max) {
    char dir[1100];
    snprintf(dir, sizeof(dir), "%s/%s", card, KIND_DIR[kind]);
    return list_dir(dir, kind, out, max);
}
/* A preset's text as it travels: its file's text as it is. NULL when it can't be read or isn't UTF-8 text. */
static char *preset_text(const char *card, int kind, const char *file) {
    char path[1300];
    snprintf(path, sizeof(path), "%s/%s/%s", card, KIND_DIR[kind], file);
    size_t len = 0;
    char *text = read_upto(path, OASIS_PRESETS_TEXT_MAX, &len);
    if (text && !is_utf8(text, len)) {
        free(text);
        return NULL;
    }
    return text;
}

static void presets_path(const char *card, const char *id, char *out, size_t size) {
    snprintf(out, size, "%s/.oasis/sync/%s-presets.json", card, id);
}
/* Oasis's folder on the card, its graphic presets moved into EQ first if they are not yet. */
static void card_data(const char *card, char *out, size_t size) {
    snprintf(out, size, "%s/.oasis", card);
    oasis_presets_eq_migrate(out);
}

bool oasis_presets_write(const char *card, const char *player_id, const char *model, long long now) {
    if (!card || !player_id || !player_id[0])
        return false;
    char dir[1100], path[1200], when[40], took[128], data[1100];
    card_data(card, data, sizeof(data));
    snprintf(dir, sizeof(dir), "%s/.oasis/sync", card);
    if (!mkdirs(dir))
        return false;
    time_t t = (time_t)now;
    struct tm g;
    gmtime_r(&t, &g);
    strftime(when, sizeof(when), "%Y-%m-%dT%H:%M:%SZ", &g);
    read_took_in(card, player_id, took, sizeof(took));
    Buf b = {0};
    JW w = {.b = &b};
    jw_begin(&w, '{');
    jw_key(&w, "format");
    jw_int(&w, 1);
    jw_key(&w, "playerID");
    jw_str(&w, player_id);
    jw_key(&w, "model");
    jw_str(&w, model ? model : "");
    jw_key(&w, "written");
    jw_str(&w, when);
    if (took[0]) {
        jw_key(&w, "tookIn");
        jw_str(&w, took);
    }
    jw_key(&w, "limits");
    jw_begin(&w, '{');
    jw_key(&w, "peqFilters");
    jw_int(&w, OASIS_PRESETS_PEQ_FILTERS);
    jw_key(&w, "graphicBands");
    jw_begin(&w, '[');
    for (int i = 0; i < OASIS_PRESETS_BANDS; i++)
        jw_int(&w, OASIS_PRESETS_GRAPHIC_BANDS[i]);
    jw_end(&w, ']');
    jw_key(&w, "graphicStep");
    jw_int(&w, OASIS_PRESETS_GRAPHIC_STEP);
    jw_end(&w, '}');
    jw_key(&w, "presets");
    jw_begin(&w, '[');
    Listed *names = malloc(OASIS_PRESETS_COUNT_MAX * sizeof(Listed));
    for (int kind = 0; names && kind < KINDS; kind++) {
        int n = list_kind(card, kind, names, OASIS_PRESETS_COUNT_MAX);
        for (int i = 0; i < n; i++) {
            char *text = preset_text(card, kind, names[i].file);
            if (!text)
                continue;
            jw_raw(&w, w.more[w.depth] ? ",\n" : "\n");
            w.more[w.depth] = false; /* the comma written with the line */
            jw_begin(&w, '{');
            jw_key(&w, "kind");
            jw_str(&w, KIND_NAME[kind]);
            jw_key(&w, "name");
            jw_str(&w, names[i].name);
            jw_key(&w, "text");
            jw_str(&w, text);
            jw_end(&w, '}');
            w.more[w.depth] = true;
            free(text);
        }
    }
    jw_end(&w, ']');
    jw_end(&w, '}');
    jw_raw(&w, "\n");
    bool ok = names && !b.bad;
    free(names);
    presets_path(card, player_id, path, sizeof(path));
    ok = ok && write_whole(path, b.p, b.n);
    buf_free(&b);
    return ok;
}

/* ---- Taking in what the computer sent ---- */

/* The file the sync lists under name's key in dir, taken away, unless it is the file keep: 1 when one went. Only that
 * one: a second file of the same key, left out of the sync, stays as it is. */
static int delete_key_in(const char *dir, int kind, const char *name, const char *keep) {
    Listed *all = malloc(OASIS_PRESETS_COUNT_MAX * sizeof(Listed));
    if (!all)
        return 0;
    int n = list_dir(dir, kind, all, OASIS_PRESETS_COUNT_MAX), gone = 0;
    for (int i = 0; i < n; i++) {
        if (!oasis_presets_same_key(all[i].name, name))
            continue;
        if (!keep || strcmp(all[i].file, keep)) {
            char path[1400];
            snprintf(path, sizeof(path), "%s/%s", dir, all[i].file);
            gone = !unlink(path);
        }
        break;
    }
    free(all);
    return gone;
}
static int delete_key(const char *card, int kind, const char *name, const char *keep) {
    char dir[1100];
    snprintf(dir, sizeof(dir), "%s/%s", card, KIND_DIR[kind]);
    return delete_key_in(dir, kind, name, keep);
}

/* text written as dir/<name>.txt, the file listed under its key taken away first (another case, or AutoEq's
 * " ParametricEQ" / " GraphicEQ" name): on the card another case is one file with it, and a delete after the rename
 * would take the new one. */
static bool write_text_in(const char *dir, int kind, const char *name, const char *text) {
    char path[1300], file[120];
    if (!mkdirs(dir))
        return false;
    snprintf(file, sizeof(file), "%s.txt", name);
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    delete_key_in(dir, kind, name, file);
    return write_whole(path, text, strlen(text));
}
static bool write_preset(const char *card, int kind, const char *name, const char *text) {
    char dir[1100];
    snprintf(dir, sizeof(dir), "%s/%s", card, KIND_DIR[kind]);
    return write_text_in(dir, kind, name, text);
}

static int kind_of(const char *s) {
    for (int k = 0; s && k < KINDS; k++)
        if (!strcmp(s, KIND_NAME[k]))
            return k;
    return -1;
}

int oasis_presets_take_in(const char *card, const char *player_id, const char *model, long long now, int *written,
                          int *removed, int *passed) {
    int n_written = 0, n_removed = 0, n_passed = 0;
    if (written)
        *written = 0;
    if (removed)
        *removed = 0;
    if (passed)
        *passed = 0;
    if (!card || !player_id || !player_id[0])
        return -1;
    char path[1200];
    snprintf(path, sizeof(path), "%s/.oasis-sync/presets.json", card);
    size_t len = 0;
    char *text = read_upto(path, OASIS_PRESETS_FILE_MAX, &len);
    if (!text)
        return -1;
    const char *body = text;
    if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
        body += 3, len -= 3;
    Doc d;
    int root = j_parse(&d, body, len);
    free(text);
    if (root < 0) {
        j_free(&d);
        return -1;
    }
    const char *player = j_str(&d, root, "player"), *when = j_str(&d, root, "written");
    int list = j_get(&d, root, "presets"), gone = j_get(&d, root, "removed");
    int count = 0;
    for (int c = list >= 0 && d.nodes[list].type == J_ARR ? d.nodes[list].first : -1; c >= 0; c = d.nodes[c].next)
        count++;
    if (j_long(&d, root, "format", 0) != 1 || !player || strcmp(player, player_id) || !when || !when[0] || strlen(when) >= 128 ||
        count > OASIS_PRESETS_COUNT_MAX) {
        j_free(&d);
        return -1;
    }
    char took[128];
    read_took_in(card, player_id, took, sizeof(took));
    if (!strcmp(took, when)) { /* taken in before */
        j_free(&d);
        return 0;
    }
    /* The old graphic presets in EQ before anything there is replaced or deleted by name. */
    char data[1100];
    card_data(card, data, sizeof(data));
    /* What goes first, then what comes: one listed in both is the computer's mistake, and it stays. */
    for (int c = gone >= 0 && d.nodes[gone].type == J_ARR ? d.nodes[gone].first : -1; c >= 0; c = d.nodes[c].next) {
        int kind = kind_of(j_str(&d, c, "kind"));
        const char *name = j_str(&d, c, "name");
        if (kind < 0 || !oasis_presets_name_ok(name)) {
            n_passed++;
            continue;
        }
        n_removed += delete_key(card, kind, name, NULL) > 0;
    }
    for (int c = list >= 0 && d.nodes[list].type == J_ARR ? d.nodes[list].first : -1; c >= 0; c = d.nodes[c].next) {
        int kind = kind_of(j_str(&d, c, "kind"));
        const char *name = j_str(&d, c, "name"), *body_text = j_str(&d, c, "text");
        if (kind < 0 || !oasis_presets_name_ok(name) || !body_text || strlen(body_text) > OASIS_PRESETS_TEXT_MAX ||
            !write_preset(card, kind, name, body_text)) {
            n_passed++;
            continue;
        }
        n_written++;
    }
    /* Noted as taken in, under .oasis; then this player's list as it is now, with tookIn. */
    char dir[1100], tp[1200], line[160];
    snprintf(dir, sizeof(dir), "%s/.oasis/sync", card);
    took_in_path(card, player_id, tp, sizeof(tp));
    int l = snprintf(line, sizeof(line), "%s\n", when);
    if (mkdirs(dir))
        write_whole(tp, line, (size_t)l);
    j_free(&d);
    oasis_presets_write(card, player_id, model, now);
    if (written)
        *written = n_written;
    if (removed)
        *removed = n_removed;
    if (passed)
        *passed = n_passed;
    return 1;
}

/* ---- The Equalizer's own presets (D363) ---- */

/* A name the Equalizer's presets take: Sonix's rule for its preset names (1 to 100 bytes, none of / \ : * ? " < > |),
 * and no "." first, as its list leaves those out. */
static bool eq_name_usable(const char *name) {
    size_t n = name ? strlen(name) : 0;
    if (!n || n > 100 || name[0] == '.')
        return false;
    for (const char *c = name; *c; c++)
        if (strchr("/\\:*?\"<>|", *c))
            return false;
    return true;
}
static bool eq_path(const char *data, const char *name, char *out, size_t size) {
    return data && data[0] && eq_name_usable(name) && snprintf(out, size, "%s/EQ/%s.txt", data, name) < (int)size;
}

int oasis_presets_eq_migrate(const char *data) {
    char old[1100], dir[1100];
    if (!data || !data[0])
        return 0;
    snprintf(old, sizeof(old), "%s/.local/eq", data);
    snprintf(dir, sizeof(dir), "%s/EQ", data);
    DIR *d = opendir(old);
    if (!d)
        return 0;
    int moved = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        size_t len = strlen(e->d_name);
        if (len < 5 || len - 4 > 100 || strcasecmp(e->d_name + len - 4, ".ini"))
            continue;
        char from[1400], done[1420], to[1300], name[104];
        snprintf(name, sizeof(name), "%.*s", (int)(len - 4), e->d_name);
        snprintf(from, sizeof(from), "%s/%s", old, e->d_name);
        snprintf(done, sizeof(done), "%s.migrated", from);
        snprintf(to, sizeof(to), "%s/%s.txt", dir, name);
        char *ini = read_upto(from, 4096, NULL);
        if (!ini)
            continue;
        /* As Sonix's eq_preset_load read it: b<i>=<dB>, the bands it doesn't name 0, held to 12 dB. */
        double gains[OASIS_PRESETS_BANDS] = {0};
        for (char *l = ini; l && *l; l = strchr(l, '\n'), l = l ? l + 1 : NULL) {
            int index = 0, value = 0;
            if (sscanf(l, "b%d=%d", &index, &value) == 2 && index >= 0 && index < OASIS_PRESETS_BANDS)
                gains[index] = value > OASIS_PRESETS_GAIN_MAX ? OASIS_PRESETS_GAIN_MAX : value < -OASIS_PRESETS_GAIN_MAX ? -OASIS_PRESETS_GAIN_MAX : value;
        }
        free(ini);
        char text[256];
        if (!oasis_presets_graphic_text(OASIS_PRESETS_GRAPHIC_BANDS, gains, OASIS_PRESETS_BANDS, text, sizeof(text) - 1))
            continue;
        strcat(text, "\n");
        /* One already there under its name is the user's newer one, and stays. */
        if (access(to, F_OK) && (!mkdirs(dir) || !write_whole(to, text, strlen(text))))
            continue;
        if (!rename(from, done))
            moved++;
    }
    closedir(d);
    return moved;
}

int oasis_presets_eq_list(const char *data, char (*names)[OASIS_PRESETS_NAME], int max) {
    if (!data || !data[0] || max <= 0)
        return 0;
    char dir[1100];
    snprintf(dir, sizeof(dir), "%s/EQ", data);
    DIR *d = opendir(dir);
    if (!d)
        return 0;
    Name *all = malloc(OASIS_PRESETS_COUNT_MAX * sizeof(Name));
    int n = 0;
    struct dirent *e;
    while (all && n < OASIS_PRESETS_COUNT_MAX && (e = readdir(d)) != NULL) {
        size_t len = strlen(e->d_name);
        if (len < 5 || e->d_name[0] == '.' || strcasecmp(e->d_name + len - 4, ".txt") || len - 4 > 100)
            continue;
        snprintf(all[n].name, sizeof(all[n].name), "%.*s", (int)(len - 4), e->d_name);
        if (eq_name_usable(all[n].name))
            n++;
    }
    closedir(d);
    if (!all)
        return 0;
    qsort(all, (size_t)n, sizeof(Name), name_order);
    int kept = n < max ? n : max;
    for (int i = 0; i < kept; i++)
        memcpy(names[i], all[i].name, OASIS_PRESETS_NAME);
    free(all);
    return kept;
}

bool oasis_presets_eq_load(const char *data, const char *name, int *gains, OasisGraphicReading *what) {
    char path[1300];
    if (what)
        *what = (OasisGraphicReading){0};
    if (!eq_path(data, name, path, sizeof(path)))
        return false;
    char *text = read_upto(path, OASIS_PRESETS_TEXT_MAX, NULL);
    double g[OASIS_PRESETS_BANDS];
    bool ok = text && oasis_presets_graphic_import(text, OASIS_PRESETS_GRAPHIC_BANDS, OASIS_PRESETS_BANDS,
                                                   OASIS_PRESETS_GRAPHIC_STEP, g, what);
    free(text);
    for (int i = 0; ok && i < OASIS_PRESETS_BANDS; i++)
        gains[i] = (int)lround(g[i]);
    return ok;
}

bool oasis_presets_eq_save(const char *data, const char *name, const int *gains) {
    char path[1300], dir[1100], text[256];
    if (!eq_path(data, name, path, sizeof(path)))
        return false;
    double g[OASIS_PRESETS_BANDS];
    for (int i = 0; i < OASIS_PRESETS_BANDS; i++)
        g[i] = gains[i];
    if (!oasis_presets_graphic_text(OASIS_PRESETS_GRAPHIC_BANDS, g, OASIS_PRESETS_BANDS, text, sizeof(text) - 1))
        return false;
    strcat(text, "\n");
    snprintf(dir, sizeof(dir), "%s/EQ", data);
    return write_text_in(dir, KIND_EQ, name, text);
}

bool oasis_presets_eq_delete(const char *data, const char *name) {
    char path[1300];
    return eq_path(data, name, path, sizeof(path)) && !unlink(path);
}
