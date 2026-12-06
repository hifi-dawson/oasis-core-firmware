/* Statistics and Duplicates (D291): names, counts and groups. See lib_tools.h. */
#include "lib_tools.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *extension(const char *path) {
    const char *mark = strstr(path ? path : "", "?track="), *end = mark ? mark : path + strlen(path);
    for (const char *p = end; p > path; p--) {
        if (p[-1] == '/')
            break;
        if (p[-1] == '.')
            return p - 1;
    }
    return end;
}
static bool ends(const char *path, const char *ext) {
    const char *e = extension(path);
    size_t n = strlen(ext);
    return !strncasecmp(e, ext, n) && (!e[n] || e[n] == '?');
}
static bool lossy(int code) { return code == TOOLS_MP3 || code == TOOLS_OGG || code == TOOLS_AAC || code == TOOLS_OPUS; }
const char *tools_format_name(int code, const char *path) {
    switch (code) {
    case TOOLS_MP3:
        return "MP3";
    case TOOLS_FLAC:
        return "FLAC";
    case TOOLS_OGG:
        return "Ogg Vorbis";
    case TOOLS_DSD:
        return ends(path, ".dff") ? "DSD (DFF)" : "DSD (DSF)";
    case TOOLS_AAC:
        return "AAC";
    case TOOLS_OPUS:
        return "Opus";
    case TOOLS_WAVPACK:
        return "WavPack";
    case TOOLS_ALAC:
        return "ALAC";
    case TOOLS_APE:
        return "APE";
    }
    /* Sonix files what it does not name as WAV */
    if (ends(path, ".aif") || ends(path, ".aiff"))
        return "AIFF";
    if (ends(path, ".wma"))
        return "WMA";
    return "WAV";
}
void tools_rate_name(int code, int rate, char *out, size_t size, long long *order) {
    long long o;
    if (rate <= 0) {
        snprintf(out, size, "Not known");
        o = 1LL << 40;
    } else if (code == TOOLS_DSD) {
        snprintf(out, size, "DSD%d", (rate + 22050) / 44100);
        o = (1LL << 32) + rate;
    } else {
        int whole = rate / 1000, tenth = (rate % 1000 + 50) / 100;
        if (tenth == 10) {
            whole++;
            tenth = 0;
        }
        if (tenth)
            snprintf(out, size, "%d.%d kHz", whole, tenth);
        else
            snprintf(out, size, "%d kHz", whole);
        o = rate;
    }
    if (order)
        *order = o;
}
void tools_depth_name(int code, int bits, char *out, size_t size) {
    if (code == TOOLS_DSD)
        snprintf(out, size, "1-bit (DSD)");
    else if (lossy(code))
        snprintf(out, size, "Lossy");
    else if (bits > 0)
        snprintf(out, size, "%d-bit", bits);
    else
        snprintf(out, size, "Not known");
}
void tools_copy_format(int code, const char *path, int rate, int bits, char *out, size_t size) {
    const char *name = tools_format_name(code, path);
    char r[24];
    if (code == TOOLS_DSD) {
        if (rate > 0) {
            tools_rate_name(code, rate, r, sizeof(r), NULL);
            snprintf(out, size, "%s · %s", name, r);
        } else
            snprintf(out, size, "%s", name);
        return;
    }
    if (rate > 0)
        tools_rate_name(code, rate, r, sizeof(r), NULL);
    if (!lossy(code) && bits > 0 && rate > 0)
        snprintf(out, size, "%s · %d-bit · %s", name, bits, r);
    else if (rate > 0)
        snprintf(out, size, "%s · %s", name, r);
    else
        snprintf(out, size, "%s", name);
}
static void tally(ToolsTally *t, int *kinds, const char *name, long long order) {
    for (int i = 0; i < *kinds; i++)
        if (!strcmp(t[i].name, name)) {
            t[i].count++;
            return;
        }
    if (*kinds < TOOLS_TALLIES - 1 || (*kinds == TOOLS_TALLIES - 1 && !strcmp(name, "Other"))) {
        snprintf(t[*kinds].name, sizeof(t[*kinds].name), "%s", name);
        t[*kinds].count = 1;
        t[*kinds].order = order;
        (*kinds)++;
        return;
    }
    tally(t, kinds, "Other", 1LL << 41); /* the last place is kept for the rest */
}
void tools_count(ToolsStats *s, int code, const char *path, int rate, int bits) {
    char name[24];
    long long order;
    s->tracks++;
    tally(s->formats, &s->format_kinds, tools_format_name(code, path), 0);
    tools_rate_name(code, rate, name, sizeof(name), &order);
    tally(s->rates, &s->rate_kinds, name, order);
    tools_depth_name(code, bits, name, sizeof(name));
    tally(s->depths, &s->depth_kinds, name, 0);
}
static int by_count(const void *a, const void *b) {
    const ToolsTally *x = a, *y = b;
    bool xo = !strcmp(x->name, "Other"), yo = !strcmp(y->name, "Other");
    if (xo != yo) /* the rest last, whatever it holds */
        return xo - yo;
    if (x->count != y->count)
        return y->count - x->count;
    return strcmp(x->name, y->name);
}
static int by_order(const void *a, const void *b) {
    const ToolsTally *x = a, *y = b;
    return x->order < y->order ? -1 : x->order > y->order;
}
void tools_sort(ToolsStats *s) {
    qsort(s->formats, (size_t)s->format_kinds, sizeof(ToolsTally), by_count);
    qsort(s->rates, (size_t)s->rate_kinds, sizeof(ToolsTally), by_order);
    qsort(s->depths, (size_t)s->depth_kinds, sizeof(ToolsTally), by_count);
}
/* À to ÿ, U+00C0 on, as plain letters; NULL for × and ÷. */
static const char *const LATIN[64] = {
    "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i", "d", "n", "o", "o", "o", "o",
    "o", NULL, "o", "u", "u", "u", "u", "y", "th", "ss", "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e",
    "i", "i", "i", "i", "d", "n", "o", "o", "o", "o", "o", NULL, "o", "u", "u", "u", "u", "y", "th", "y"};
void tools_fold(const char *text, char *out, size_t size) {
    size_t at = 0;
    if (!size)
        return;
    for (const unsigned char *p = (const unsigned char *)(text ? text : ""); *p && at + 1 < size; p++) {
        if (*p < 0x80) {
            if ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z'))
                out[at++] = (char)*p;
            else if (*p >= 'A' && *p <= 'Z')
                out[at++] = (char)(*p - 'A' + 'a');
        } else if (*p == 0xC3 && p[1] >= 0x80 && p[1] <= 0xBF) {
            const char *plain = LATIN[*++p - 0x80];
            for (; plain && *plain && at + 1 < size; plain++)
                out[at++] = *plain;
        } else if (*p == 0xC2 && p[1]) /* ­, «, ° and the like: marks */
            p++;
        else if (*p == 0xE2 && p[1] == 0x80 && p[2]) /* dashes, quotes, the ellipsis */
            p += 2;
        else
            out[at++] = (char)*p; /* other alphabets, as they are */
    }
    out[at] = 0;
}

static int by_key(const void *a, const void *b) {
    const ToolsCopy *x = a, *y = b;
    int c = strcmp(x->key, y->key);
    return c ? c : strcmp(x->path, y->path);
}
static int by_seconds(const void *a, const void *b) {
    const ToolsCopy *x = a, *y = b;
    return x->seconds != y->seconds ? (x->seconds < y->seconds ? -1 : 1) : strcmp(x->path, y->path);
}
static int by_group(const void *a, const void *b) {
    const ToolsCopy *x = a, *y = b;
    bool xg = x->group >= 0, yg = y->group >= 0;
    if (xg != yg)
        return yg - xg;
    if (!xg)
        return strcmp(x->path, y->path);
    if (x->copies != y->copies)
        return y->copies - x->copies;
    int c = strcmp(x->key, y->key);
    if (c)
        return c;
    if (x->group != y->group) /* one title and artist at two lengths: two groups */
        return x->group - y->group;
    return strcmp(x->path, y->path);
}
/* Within 2 s of each other; a length not known only with another not known. */
static bool near(int a, int b) { return (a < 0 || b < 0) ? a == b : abs(a - b) <= 2; }
int tools_group(ToolsCopy *c, int n, int (*seconds_of)(const char *path, void *user), void *user, volatile const bool *stop) {
    for (int i = 0; i < n; i++) {
        c[i].group = -1;
        c[i].copies = 0;
    }
    qsort(c, (size_t)n, sizeof(*c), by_key);
    int groups = 0;
    for (int i = 0; i < n;) {
        int end = i + 1;
        while (end < n && !strcmp(c[end].key, c[i].key))
            end++;
        if (end - i > 1 && c[i].key[0]) { /* the same title and artist: their lengths, then those near each other */
            for (int k = i; k < end; k++) {
                if (stop && *stop)
                    return -1;
                if (c[k].seconds < 0 && seconds_of)
                    c[k].seconds = seconds_of(c[k].path, user);
            }
            qsort(c + i, (size_t)(end - i), sizeof(*c), by_seconds);
            for (int k = i; k < end;) {
                int run = k + 1;
                while (run < end && near(c[run - 1].seconds, c[run].seconds))
                    run++;
                if (run - k > 1) {
                    for (int m = k; m < run; m++) {
                        c[m].group = groups;
                        c[m].copies = run - k;
                    }
                    groups++;
                }
                k = run;
            }
        }
        i = end;
    }
    qsort(c, (size_t)n, sizeof(*c), by_group);
    for (int i = 0, g = -1, last = -1; i < n && c[i].group >= 0; i++) { /* numbered in the order they now go */
        if (c[i].group != last) {
            last = c[i].group;
            g++;
        }
        c[i].group = g;
    }
    return groups;
}
void tools_copies_free(ToolsCopy *c, int n) {
    for (int i = 0; c && i < n; i++) {
        free(c[i].path);
        free(c[i].title);
        free(c[i].artist);
        free(c[i].key);
    }
    free(c);
}
