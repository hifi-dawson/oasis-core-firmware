/* DAP sync's files on the player's side (D220): see oasis_sync.h. A small JSON reader and writer of its own, as the
 * firmware has none, enough for these files: objects, arrays, strings (every escape, \u included), numbers, true,
 * false and null. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "oasis_sync.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* ---- Reading JSON ---- */

typedef enum { J_NULL, J_FALSE, J_TRUE, J_NUM, J_STR, J_ARR, J_OBJ } JType;
typedef struct {
    JType type;
    double num;
    char *str;  /* a string's text */
    char *key;  /* the member's name, in an object */
    int first;  /* an array's or object's first child, -1 for none */
    int next;   /* the next in its parent, -1 for the last */
} JNode;
typedef struct {
    const char *p, *end;
    JNode *nodes;
    int count, cap;
    bool bad;
} JDoc;

static int j_value(JDoc *d, int depth);

static int j_new(JDoc *d, JType type) {
    if (d->count == d->cap) {
        int cap = d->cap ? d->cap * 2 : 64;
        JNode *n = realloc(d->nodes, (size_t)cap * sizeof(JNode));
        if (!n) {
            d->bad = true;
            return -1;
        }
        d->nodes = n;
        d->cap = cap;
    }
    d->nodes[d->count] = (JNode){.type = type, .first = -1, .next = -1};
    return d->count++;
}
static void j_space(JDoc *d) {
    while (d->p < d->end && (*d->p == ' ' || *d->p == '\t' || *d->p == '\n' || *d->p == '\r'))
        d->p++;
}
static void put_utf8(char **o, unsigned c) {
    if (c < 0x80) {
        *(*o)++ = (char)c;
    } else if (c < 0x800) {
        *(*o)++ = (char)(0xC0 | (c >> 6));
        *(*o)++ = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        *(*o)++ = (char)(0xE0 | (c >> 12));
        *(*o)++ = (char)(0x80 | ((c >> 6) & 0x3F));
        *(*o)++ = (char)(0x80 | (c & 0x3F));
    } else {
        *(*o)++ = (char)(0xF0 | (c >> 18));
        *(*o)++ = (char)(0x80 | ((c >> 12) & 0x3F));
        *(*o)++ = (char)(0x80 | ((c >> 6) & 0x3F));
        *(*o)++ = (char)(0x80 | (c & 0x3F));
    }
}
static int hex4(const char *s) {
    int v = 0;
    for (int i = 0; i < 4; i++) {
        int c = s[i], h = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (h < 0)
            return -1;
        v = v * 16 + h;
    }
    return v;
}
/* A string at d->p (its opening quote), as a new allocation; NULL when it is not one. */
static char *j_string(JDoc *d) {
    if (d->p >= d->end || *d->p != '"')
        return NULL;
    d->p++;
    const char *s = d->p;
    while (d->p < d->end && *d->p != '"') {
        if (*d->p == '\\')
            d->p++;
        d->p++;
    }
    if (d->p >= d->end)
        return NULL;
    /* Unescaped, the text is never longer than it was. */
    char *out = malloc((size_t)(d->p - s) + 1), *o = out;
    if (!out)
        return NULL;
    for (const char *c = s; c < d->p; c++) {
        if (*c != '\\') {
            *o++ = *c;
            continue;
        }
        c++;
        switch (*c) {
        case 'n': *o++ = '\n'; break;
        case 't': *o++ = '\t'; break;
        case 'r': *o++ = '\r'; break;
        case 'b': *o++ = '\b'; break;
        case 'f': *o++ = '\f'; break;
        case 'u': {
            if (d->p - c < 5) {
                free(out);
                return NULL;
            }
            int u = hex4(c + 1);
            c += 4;
            if (u < 0) {
                free(out);
                return NULL;
            }
            /* A surrogate pair: one character. */
            if (u >= 0xD800 && u < 0xDC00 && d->p - c >= 7 && c[1] == '\\' && c[2] == 'u') {
                int lo = hex4(c + 3);
                if (lo >= 0xDC00 && lo < 0xE000) {
                    u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                    c += 6;
                }
            }
            put_utf8(&o, (unsigned)u);
            break;
        }
        default: *o++ = *c; break; /* \" \\ \/ */
        }
    }
    *o = 0;
    d->p++; /* the closing quote */
    return out;
}
static int j_value(JDoc *d, int depth) {
    j_space(d);
    if (d->p >= d->end || depth > 32) {
        d->bad = true;
        return -1;
    }
    char c = *d->p;
    if (c == '{' || c == '[') {
        bool obj = c == '{';
        int n = j_new(d, obj ? J_OBJ : J_ARR);
        if (n < 0)
            return -1;
        d->p++;
        int last = -1;
        j_space(d);
        if (d->p < d->end && *d->p == (obj ? '}' : ']')) {
            d->p++;
            return n;
        }
        for (;;) {
            char *key = NULL;
            if (obj) {
                j_space(d);
                key = j_string(d);
                j_space(d);
                if (!key || d->p >= d->end || *d->p != ':') {
                    free(key);
                    d->bad = true;
                    return -1;
                }
                d->p++;
            }
            int child = j_value(d, depth + 1);
            if (child < 0) {
                free(key);
                return -1;
            }
            d->nodes[child].key = key;
            if (last < 0)
                d->nodes[n].first = child;
            else
                d->nodes[last].next = child;
            last = child;
            j_space(d);
            if (d->p < d->end && *d->p == ',') {
                d->p++;
                continue;
            }
            if (d->p < d->end && *d->p == (obj ? '}' : ']')) {
                d->p++;
                return n;
            }
            d->bad = true;
            return -1;
        }
    }
    if (c == '"') {
        int n = j_new(d, J_STR);
        if (n < 0)
            return -1;
        d->nodes[n].str = j_string(d);
        if (!d->nodes[n].str) {
            d->bad = true;
            return -1;
        }
        return n;
    }
    if (!strncmp(d->p, "true", 4) && d->end - d->p >= 4) {
        d->p += 4;
        return j_new(d, J_TRUE);
    }
    if (!strncmp(d->p, "false", 5) && d->end - d->p >= 5) {
        d->p += 5;
        return j_new(d, J_FALSE);
    }
    if (!strncmp(d->p, "null", 4) && d->end - d->p >= 4) {
        d->p += 4;
        return j_new(d, J_NULL);
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        char *stop;
        double v = strtod(d->p, &stop);
        if (stop == d->p) {
            d->bad = true;
            return -1;
        }
        d->p = stop;
        int n = j_new(d, J_NUM);
        if (n >= 0)
            d->nodes[n].num = v;
        return n;
    }
    d->bad = true;
    return -1;
}
static void j_free(JDoc *d) {
    for (int i = 0; i < d->count; i++) {
        free(d->nodes[i].str);
        free(d->nodes[i].key);
    }
    free(d->nodes);
    d->nodes = NULL;
    d->count = d->cap = 0;
}
/* The whole of a file, NUL-ended; NULL when it can't be read (or is over 64 MB). */
static char *read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    char *buf = NULL;
    size_t n = 0, cap = 0;
    for (;;) {
        if (n + 65536 + 1 > cap) {
            cap = cap ? cap * 2 : 131072;
            if (cap > 64u * 1024 * 1024) {
                free(buf);
                fclose(f);
                return NULL;
            }
            char *b = realloc(buf, cap);
            if (!b) {
                free(buf);
                fclose(f);
                return NULL;
            }
            buf = b;
        }
        size_t got = fread(buf + n, 1, 65536, f);
        n += got;
        if (got < 65536)
            break;
    }
    fclose(f);
    buf[n] = 0;
    if (len)
        *len = n;
    return buf;
}
/* Parses a file; the root, or -1. */
static int j_load(JDoc *d, const char *path) {
    size_t len = 0;
    char *text = read_file(path, &len);
    if (!text)
        return -1;
    *d = (JDoc){.p = text, .end = text + len};
    /* A byte-order mark is no part of it. */
    if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
        d->p += 3;
    int root = j_value(d, 0);
    free(text);
    d->p = d->end = NULL;
    if (d->bad || root < 0) {
        j_free(d);
        return -1;
    }
    return root;
}
static int j_get(const JDoc *d, int obj, const char *key) {
    if (obj < 0 || d->nodes[obj].type != J_OBJ)
        return -1;
    for (int c = d->nodes[obj].first; c >= 0; c = d->nodes[c].next)
        if (d->nodes[c].key && !strcmp(d->nodes[c].key, key))
            return c;
    return -1;
}
static const char *j_str(const JDoc *d, int n) { return n >= 0 && d->nodes[n].type == J_STR ? d->nodes[n].str : NULL; }
static bool j_num(const JDoc *d, int n, double *out) {
    if (n < 0 || d->nodes[n].type != J_NUM)
        return false;
    *out = d->nodes[n].num;
    return true;
}
static int j_bool(const JDoc *d, int n) { /* 1, 0, or -1 when not a boolean */
    return n < 0 ? -1 : d->nodes[n].type == J_TRUE ? 1 : d->nodes[n].type == J_FALSE ? 0 : -1;
}

/* ---- Times ---- */

/* Days from 1970-01-01 to a date of the proleptic Gregorian calendar (Howard Hinnant's days_from_civil), so no
 * timegm is needed (it is not in every C library's default declarations). */
static long long days_from_civil(long long y, unsigned m, unsigned d) {
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}

long long oasis_sync_parse_time(const char *s) {
    if (!s)
        return -1;
    int y, mo, da, h, mi;
    double sec;
    int used = 0;
    if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%lf%n", &y, &mo, &da, &h, &mi, &sec, &used) != 6)
        return -1;
    if (mo < 1 || mo > 12 || da < 1 || da > 31 || h > 23 || mi > 59 || sec < 0 || sec >= 61)
        return -1;
    long long v = days_from_civil(y, (unsigned)mo, (unsigned)da) * 86400 + h * 3600LL + mi * 60LL + (long long)sec;
    const char *z = s + used;
    if (*z == '+' || *z == '-') {
        int oh = 0, om = 0;
        if (sscanf(z + 1, "%2d:%2d", &oh, &om) < 1)
            return -1;
        long long off = (oh * 3600LL + om * 60LL);
        v += *z == '+' ? -off : off;
    }
    return v;
}
void oasis_sync_format_time(long long t, char *out, size_t size) {
    time_t tt = (time_t)t;
    struct tm g;
    gmtime_r(&tt, &g);
    strftime(out, size, "%Y-%m-%dT%H:%M:%SZ", &g);
}

/* ---- Writing JSON ---- */

static void put_string(FILE *f, const char *s) {
    fputc('"', f);
    for (const unsigned char *c = (const unsigned char *)(s ? s : ""); *c; c++) {
        switch (*c) {
        case '"': fputs("\\\"", f); break;
        case '\\': fputs("\\\\", f); break;
        case '\n': fputs("\\n", f); break;
        case '\r': fputs("\\r", f); break;
        case '\t': fputs("\\t", f); break;
        default:
            if (*c < 0x20)
                fprintf(f, "\\u%04x", *c);
            else
                fputc(*c, f);
        }
    }
    fputc('"', f);
}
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
/* Closes f, written to path".part", and renames it into place. */
static bool finish(FILE *f, const char *path) {
    char part[1100];
    snprintf(part, sizeof(part), "%s.part", path);
    bool ok = !ferror(f) && !fflush(f) && !fsync(fileno(f));
    ok = !fclose(f) && ok;
    if (!ok || rename(part, path)) {
        unlink(part);
        return false;
    }
    return true;
}
static FILE *start(const char *path) {
    char part[1100];
    snprintf(part, sizeof(part), "%s.part", path);
    return fopen(part, "w");
}

void oasis_sync_player_id(const char *product, const char *serial, char *out, size_t size) {
    if (!size)
        return;
    out[0] = 0;
    if (!serial || !serial[0])
        return;
    size_t n = 0;
    for (const char *s = product ? product : ""; *s && n + 1 < size; s++)
        if (isalnum((unsigned char)*s) || *s == '-')
            out[n++] = *s;
        else if (*s == ' ' && n && out[n - 1] != '-')
            out[n++] = '-';
    if (n && n + 1 < size)
        out[n++] = '-';
    for (const char *s = serial; *s && n + 1 < size; s++)
        if (isalnum((unsigned char)*s) || *s == '-')
            out[n++] = *s;
    out[n] = 0;
}

static void took_in_path(const char *card, const char *id, char *out, size_t size) {
    snprintf(out, size, "%s/.oasis/sync/%s-took-in.txt", card, id);
}

/* Which Oasis the player runs and which program it is, after its firmware (D330). */
static void put_oasis(FILE *f, const OasisSyncPlayer *who) {
    if (who->version && who->version[0]) {
        fputs(",\"version\":", f);
        put_string(f, who->version);
    }
    if (who->program && who->program[0]) {
        fputs(",\"program\":", f);
        put_string(f, who->program);
    }
}

bool oasis_sync_write(const char *card, const OasisSyncPlayer *who, const OasisSyncTrack *tracks, int count,
                      const OasisSyncPlayed *history, int history_count, long long now) {
    if (!who || !who->player_id || !who->player_id[0])
        return false;
    char dir[1024], path[1100], when[40], took[128] = "";
    snprintf(dir, sizeof(dir), "%s/.oasis/sync", card);
    if (!mkdirs(dir))
        return false;
    oasis_sync_format_time(now, when, sizeof(when));
    /* Who this player is (the computer recognises it by this, never by its name). */
    snprintf(path, sizeof(path), "%s/.oasis/device.json", card);
    FILE *f = start(path);
    if (!f)
        return false;
    fputs("{\"model\":", f);
    put_string(f, who->model);
    fputs(",\"playerID\":", f);
    put_string(f, who->player_id);
    fputs(",\"firmware\":", f);
    put_string(f, who->firmware);
    put_oasis(f, who);
    fputs("}\n", f);
    if (!finish(f, path))
        return false;
    /* The to-player.json taken in last, so the computer counts from its plays. */
    took_in_path(card, who->player_id, path, sizeof(path));
    char *t = read_file(path, NULL);
    if (t) {
        snprintf(took, sizeof(took), "%s", t);
        took[strcspn(took, "\r\n")] = 0;
        free(t);
    }
    snprintf(path, sizeof(path), "%s/%s-listening.json", dir, who->player_id);
    f = start(path);
    if (!f)
        return false;
    fputs("{\"format\":1,\"playerID\":", f);
    put_string(f, who->player_id);
    fputs(",\"model\":", f);
    put_string(f, who->model);
    fputs(",\"firmware\":", f);
    put_string(f, who->firmware);
    put_oasis(f, who);
    fputs(",\"written\":", f);
    put_string(f, when);
    if (took[0]) {
        fputs(",\"tookIn\":", f);
        put_string(f, took);
    }
    fputs(",\"tracks\":[", f);
    for (int i = 0; i < count; i++) {
        const OasisSyncTrack *e = &tracks[i];
        fputs(i ? ",\n{\"path\":" : "\n{\"path\":", f);
        put_string(f, e->path);
        if (e->plays >= 0)
            fprintf(f, ",\"plays\":%d", e->plays);
        if (e->last_played > 0) {
            oasis_sync_format_time(e->last_played, when, sizeof(when));
            fputs(",\"lastPlayed\":", f);
            put_string(f, when);
        }
        if (e->favorite >= 0)
            fprintf(f, ",\"favorite\":%s", e->favorite ? "true" : "false");
        if (e->rating >= 0)
            fprintf(f, ",\"rating\":%d", e->rating);
        if (e->position >= 0)
            fprintf(f, ",\"position\":%.3f", e->position);
        if (e->finished >= 0)
            fprintf(f, ",\"finished\":%s", e->finished ? "true" : "false");
        fputc('}', f);
    }
    fputs("],\n\"history\":[", f);
    for (int i = 0; i < history_count; i++) {
        oasis_sync_format_time(history[i].when, when, sizeof(when));
        fputs(i ? ",\n{\"path\":" : "\n{\"path\":", f);
        put_string(f, history[i].path);
        fputs(",\"date\":", f);
        put_string(f, when);
        fputc('}', f);
    }
    fputs("]}\n", f);
    return finish(f, path);
}

int oasis_sync_take_in(const char *card, const char *player_id, oasis_sync_take_cb take, void (*all)(void *user), void *user) {
    char path[1100];
    snprintf(path, sizeof(path), "%s/.oasis-sync/to-player.json", card);
    JDoc d;
    int root = j_load(&d, path);
    if (root < 0)
        return -1;
    const char *written = j_str(&d, j_get(&d, root, "written"));
    if (!written || !written[0]) {
        j_free(&d);
        return -1;
    }
    char tp[1100], took[128] = "";
    took_in_path(card, player_id, tp, sizeof(tp));
    char *t = read_file(tp, NULL);
    if (t) {
        snprintf(took, sizeof(took), "%s", t);
        took[strcspn(took, "\r\n")] = 0;
        free(t);
    }
    if (!strcmp(took, written)) { /* taken in before */
        j_free(&d);
        return 0;
    }
    int given = 0, list = j_get(&d, root, "tracks");
    for (int c = list >= 0 && d.nodes[list].type == J_ARR ? d.nodes[list].first : -1; c >= 0; c = d.nodes[c].next) {
        const char *p = j_str(&d, j_get(&d, c, "path"));
        if (!p || !p[0])
            continue;
        OasisSyncTrack e = {.path = p, .plays = -1, .favorite = -1, .rating = -1, .position = -1, .finished = -1};
        double v;
        if (j_num(&d, j_get(&d, c, "plays"), &v))
            e.plays = (int)v;
        long long lp = oasis_sync_parse_time(j_str(&d, j_get(&d, c, "lastPlayed")));
        e.last_played = lp > 0 ? lp : 0;
        e.favorite = j_bool(&d, j_get(&d, c, "favorite"));
        if (j_num(&d, j_get(&d, c, "rating"), &v))
            e.rating = (int)v;
        if (j_num(&d, j_get(&d, c, "position"), &v))
            e.position = v;
        e.finished = j_bool(&d, j_get(&d, c, "finished"));
        if (take)
            take(&e, user);
        given++;
    }
    if (all)
        all(user);
    /* Noted as taken in, under .oasis. */
    char dir[1024];
    snprintf(dir, sizeof(dir), "%s/.oasis/sync", card);
    FILE *f = mkdirs(dir) ? start(tp) : NULL;
    if (f) {
        fprintf(f, "%s\n", written);
        finish(f, tp);
    }
    j_free(&d);
    return given;
}

/* sync.json's "changed": the first max in out; how many there are in all. */
static int changed_list(const JDoc *d, int root, char (*out)[256], int max) {
    int n = 0, list = j_get(d, root, "changed");
    for (int c = list >= 0 && d->nodes[list].type == J_ARR ? d->nodes[list].first : -1; c >= 0; c = d->nodes[c].next) {
        const char *p = j_str(d, c);
        if (!p || !p[0] || strlen(p) >= 256)
            continue;
        if (n < max)
            snprintf(out[n], 256, "%s", p);
        n++;
    }
    return n;
}
static int sync_record(const char *card, JDoc *d) {
    char path[1100];
    snprintf(path, sizeof(path), "%s/.oasis-sync/sync.json", card);
    return j_load(d, path);
}

int oasis_sync_changed(const char *card, long long *synced, char (*out)[256], int max) {
    JDoc d;
    int root = sync_record(card, &d);
    if (root < 0)
        return -1;
    long long s = oasis_sync_parse_time(j_str(&d, j_get(&d, root, "synced")));
    if (synced)
        *synced = s > 0 ? s : 0;
    int n = changed_list(&d, root, out, max);
    j_free(&d);
    return n < max ? n : max;
}

/* ---- Sync with Oasis (D224) ---- */

static void request_path(const char *card, char *out, size_t size) {
    snprintf(out, size, "%s/.oasis/sync/sync-request.json", card);
}

bool oasis_sync_request(const char *card, const char *player_id, long long now_ms, char *written, size_t size) {
    if (size)
        written[0] = 0;
    if (!player_id || !player_id[0] || now_ms < 0)
        return false;
    char dir[1024], path[1100], when[48];
    snprintf(dir, sizeof(dir), "%s/.oasis/sync", card);
    if (!mkdirs(dir))
        return false;
    /* Milliseconds, so that no two requests are ever the same, even on a player whose clock was never set. */
    time_t t = (time_t)(now_ms / 1000);
    struct tm g;
    gmtime_r(&t, &g);
    size_t n = strftime(when, sizeof(when), "%Y-%m-%dT%H:%M:%S", &g);
    snprintf(when + n, sizeof(when) - n, ".%03dZ", (int)(now_ms % 1000));
    request_path(card, path, sizeof(path));
    FILE *f = start(path);
    if (!f)
        return false;
    fputs("{\"format\":1,\"playerID\":", f);
    put_string(f, player_id);
    fputs(",\"written\":", f);
    put_string(f, when);
    fputs("}\n", f);
    if (!finish(f, path))
        return false;
    snprintf(written, size, "%s", when);
    return true;
}

void oasis_sync_request_clear(const char *card) {
    char path[1100];
    request_path(card, path, sizeof(path));
    unlink(path);
}

static int count_of(const JDoc *d, int obj, const char *key) {
    double v;
    return j_num(d, j_get(d, obj, key), &v) && v >= 0 && v < 1e9 ? (int)v : -1;
}

int oasis_sync_answer(const char *card, OasisSyncAnswer *a, char (*changed)[256], int max) {
    *a = (OasisSyncAnswer){.copied = -1, .replaced = -1, .removed = -1, .playlists = -1, .plays_in = -1, .favorites_in = -1};
    JDoc d;
    int root = sync_record(card, &d);
    if (root < 0)
        return -1;
    const char *s = j_str(&d, j_get(&d, root, "answered"));
    snprintf(a->answered, sizeof(a->answered), "%s", s && strlen(s) < sizeof(a->answered) ? s : "");
    int last = j_get(&d, root, "last");
    a->copied = count_of(&d, last, "copied");
    a->replaced = count_of(&d, last, "replaced");
    a->removed = count_of(&d, last, "removed");
    a->playlists = count_of(&d, last, "playlists");
    a->plays_in = count_of(&d, last, "playsIn");
    a->favorites_in = count_of(&d, last, "favoritesIn");
    int library = j_get(&d, root, "library");
    s = j_str(&d, j_get(&d, library, "computer"));
    snprintf(a->computer, sizeof(a->computer), "%s", s ? s : "");
    s = j_str(&d, j_get(&d, library, "name"));
    snprintf(a->library, sizeof(a->library), "%s", s ? s : "");
    int n = changed_list(&d, root, changed, max);
    j_free(&d);
    return n;
}

/* The first part of a cleaned path is name (any case). */
static bool first_part_is(const char *path, const char *name) {
    size_t n = strlen(name);
    return !strncasecmp(path, name, n) && (path[n] == 0 || path[n] == '/');
}
/* Folder a, or one inside it, is b (any case, as the card is). */
static bool under(const char *b, const char *a) {
    size_t n = strlen(a);
    return !strncasecmp(b, a, n) && (b[n] == 0 || b[n] == '/');
}

int oasis_sync_rescan_plan(char (*changed)[256], int n, bool *books) {
    if (books)
        *books = false;
    int kept = 0;
    for (int i = 0; i < n; i++) {
        /* Cleaned: the parts between "/", without empty ones or ".", and never a "..". */
        char clean[256] = "";
        size_t len = 0;
        for (const char *p = changed[i]; *p;) {
            while (*p == '/')
                p++;
            size_t part = strcspn(p, "/");
            if (!part)
                break;
            if (part == 2 && p[0] == '.' && p[1] == '.')
                return -1;
            if (!(part == 1 && p[0] == '.')) {
                if (len + (len > 0) + part >= sizeof(clean))
                    return -1;
                if (len)
                    clean[len++] = '/';
                memcpy(clean + len, p, part);
                len += part;
                clean[len] = 0;
            }
            p += part;
        }
        if (!len)
            return -1; /* the card's root: every file on it */
        if (first_part_is(clean, "Audiobooks")) {
            if (books)
                *books = true;
            continue;
        }
        if (first_part_is(clean, "Podcasts") || first_part_is(clean, "Podcast") || first_part_is(clean, ".oasis") ||
            first_part_is(clean, ".oasis-sync"))
            continue;
        /* Inside a folder already kept: read with it. One kept inside this: this one takes its place. */
        bool inside = false;
        for (int k = 0; k < kept && !inside; k++)
            inside = under(clean, changed[k]);
        if (inside)
            continue;
        int k = 0;
        for (int j = 0; j < kept; j++)
            if (!under(changed[j], clean))
                memmove(changed[k++], changed[j], 256);
        kept = k;
        memcpy(changed[kept++], clean, len + 1);
    }
    return kept;
}
