/* The JSON and the growing buffer: see ws_json.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "ws_json.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- A growing buffer ---- */

bool buf_room(Buf *b, size_t more) {
    if (b->bad)
        return false;
    if (b->n + more <= b->cap)
        return true;
    /* A chunk of a file (up to 4 MiB) takes what it needs and a little: doubling would hold 8 MiB for it, on a player
     * with 58 MB. Many small additions grow by half again past 1 MiB, by twice below. */
    size_t cap = b->cap ? b->cap : 4096;
    if (more >= 256 * 1024)
        cap = b->n + more + 65536;
    while (cap < b->n + more)
        cap = cap >= (1 << 20) ? cap + cap / 2 : cap * 2;
    uint8_t *p = realloc(b->p, cap);
    if (!p) {
        b->bad = true;
        return false;
    }
    b->p = p;
    b->cap = cap;
    return true;
}
void buf_add(Buf *b, const void *p, size_t n) {
    if (n && buf_room(b, n)) {
        memcpy(b->p + b->n, p, n);
        b->n += n;
    }
}
/* Room for cap bytes in all, whatever is in it now. */
bool buf_cap(Buf *b, size_t cap) { return cap <= b->cap || buf_room(b, cap - b->n); }
void buf_free(Buf *b) {
    free(b->p);
    *b = (Buf){0};
}

/* ---- Reading JSON: objects, arrays, strings (every escape), numbers, true, false, null ---- */

static int j_value(Doc *d, int depth);
static int j_new(Doc *d, JType t) {
    if (d->max && d->count >= d->max) {
        d->bad = true;
        return -1;
    }
    if (d->count == d->cap) {
        int cap = d->cap ? d->cap * 2 : 32;
        JNode *n = realloc(d->nodes, (size_t)cap * sizeof(JNode));
        if (!n) {
            d->bad = true;
            return -1;
        }
        d->nodes = n;
        d->cap = cap;
    }
    d->nodes[d->count] = (JNode){.type = t, .first = -1, .next = -1};
    return d->count++;
}
static void j_space(Doc *d) {
    while (d->p < d->end && (*d->p == ' ' || *d->p == '\t' || *d->p == '\n' || *d->p == '\r'))
        d->p++;
}
static int hex4(const char *s) {
    int v = 0;
    for (int i = 0; i < 4; i++) {
        char c = s[i];
        v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1000);
    }
    return v < 0 ? -1 : v;
}
static char *j_string(Doc *d) {
    if (d->p >= d->end || *d->p != '"') {
        d->bad = true;
        return NULL;
    }
    d->p++;
    const char *s = d->p;
    size_t most = 0;
    while (s < d->end && *s != '"') { /* the room it needs: never more than its own length */
        if (*s == '\\')
            s++;
        s++;
        most++;
    }
    char *out = malloc(most * 4 + 1), *o = out;
    if (!out) {
        d->bad = true;
        return NULL;
    }
    while (d->p < d->end && *d->p != '"') {
        unsigned char c = (unsigned char)*d->p++;
        if (c < 0x20)
            goto bad;
        if (c != '\\') {
            *o++ = (char)c;
            continue;
        }
        if (d->p >= d->end)
            goto bad;
        char e = *d->p++;
        unsigned u;
        switch (e) {
        case '"': *o++ = '"'; break;
        case '\\': *o++ = '\\'; break;
        case '/': *o++ = '/'; break;
        case 'b': *o++ = '\b'; break;
        case 'f': *o++ = '\f'; break;
        case 'n': *o++ = '\n'; break;
        case 'r': *o++ = '\r'; break;
        case 't': *o++ = '\t'; break;
        case 'u': {
            if (d->end - d->p < 4 || hex4(d->p) < 0)
                goto bad;
            u = (unsigned)hex4(d->p);
            d->p += 4;
            if (u >= 0xD800 && u < 0xDC00) { /* a surrogate pair */
                if (d->end - d->p < 6 || d->p[0] != '\\' || d->p[1] != 'u' || hex4(d->p + 2) < 0xDC00 || hex4(d->p + 2) > 0xDFFF)
                    goto bad;
                u = 0x10000 + ((u - 0xD800) << 10) + ((unsigned)hex4(d->p + 2) - 0xDC00);
                d->p += 6;
            } else if (u >= 0xDC00 && u < 0xE000)
                goto bad;
            if (u == 0) {
                d->nul = true; /* kept out of the text, and the string marked */
                break;
            }
            if (u < 0x80)
                *o++ = (char)u;
            else if (u < 0x800) {
                *o++ = (char)(0xC0 | u >> 6);
                *o++ = (char)(0x80 | (u & 63));
            } else if (u < 0x10000) {
                *o++ = (char)(0xE0 | u >> 12);
                *o++ = (char)(0x80 | (u >> 6 & 63));
                *o++ = (char)(0x80 | (u & 63));
            } else {
                *o++ = (char)(0xF0 | u >> 18);
                *o++ = (char)(0x80 | (u >> 12 & 63));
                *o++ = (char)(0x80 | (u >> 6 & 63));
                *o++ = (char)(0x80 | (u & 63));
            }
            break;
        }
        default:
            goto bad;
        }
    }
    if (d->p >= d->end)
        goto bad;
    d->p++;
    *o = 0;
    return out;
bad:
    free(out);
    d->bad = true;
    return NULL;
}
static int j_value(Doc *d, int depth) {
    j_space(d);
    if (d->bad || d->p >= d->end || depth > 32) {
        d->bad = true;
        return -1;
    }
    char c = *d->p;
    if (c == '{' || c == '[') {
        int n = j_new(d, c == '{' ? J_OBJ : J_ARR), last = -1;
        if (n < 0)
            return -1;
        d->p++;
        j_space(d);
        if (d->p < d->end && *d->p == (c == '{' ? '}' : ']')) {
            d->p++;
            return n;
        }
        for (;;) {
            char *key = NULL;
            if (c == '{') {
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
            int v = j_value(d, depth + 1);
            if (v < 0) {
                free(key);
                return -1;
            }
            d->nodes[v].key = key;
            if (last < 0)
                d->nodes[n].first = v;
            else
                d->nodes[last].next = v;
            last = v;
            j_space(d);
            if (d->p < d->end && *d->p == ',') {
                d->p++;
                continue;
            }
            if (d->p < d->end && *d->p == (c == '{' ? '}' : ']')) {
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
        d->nul = false;
        char *s = j_string(d);
        if (!s)
            return -1;
        d->nodes[n].str = s;
        d->nodes[n].nul = d->nul;
        return n;
    }
    if (d->end - d->p >= 4 && !strncmp(d->p, "true", 4)) {
        d->p += 4;
        return j_new(d, J_TRUE);
    }
    if (d->end - d->p >= 5 && !strncmp(d->p, "false", 5)) {
        d->p += 5;
        return j_new(d, J_FALSE);
    }
    if (d->end - d->p >= 4 && !strncmp(d->p, "null", 4)) {
        d->p += 4;
        return j_new(d, J_NULL);
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        char text[64];
        size_t n = 0;
        bool whole = true;
        while (d->p < d->end && n + 1 < sizeof(text) && strchr("+-0123456789.eE", *d->p)) {
            if (*d->p == '.' || *d->p == 'e' || *d->p == 'E')
                whole = false;
            text[n++] = *d->p++;
        }
        text[n] = 0;
        char *stop = NULL;
        double v = strtod(text, &stop);
        if (!n || !stop || *stop) {
            d->bad = true;
            return -1;
        }
        int node = j_new(d, J_NUM);
        if (node < 0)
            return -1;
        d->nodes[node].num = v;
        errno = 0;
        long long w = whole ? strtoll(text, NULL, 10) : 0;
        d->nodes[node].is_whole = whole && !errno;
        d->nodes[node].whole = w;
        return node;
    }
    d->bad = true;
    return -1;
}
void j_free(Doc *d) {
    for (int i = 0; i < d->count; i++) {
        free(d->nodes[i].str);
        free(d->nodes[i].key);
    }
    free(d->nodes);
    *d = (Doc){0};
}
/* The document's root, which must be an object, or -1. */
int j_parse(Doc *d, const void *text, size_t n) { return j_parse_max(d, text, n, 0); }
int j_parse_max(Doc *d, const void *text, size_t n, int max) {
    *d = (Doc){.p = text, .end = (const char *)text + n, .max = max};
    int root = j_value(d, 0);
    j_space(d);
    if (d->bad || root < 0 || d->p != d->end || d->nodes[root].type != J_OBJ)
        return -1;
    return root;
}
int j_get(const Doc *d, int obj, const char *key) {
    if (obj < 0 || d->nodes[obj].type != J_OBJ)
        return -1;
    for (int n = d->nodes[obj].first; n >= 0; n = d->nodes[n].next)
        if (d->nodes[n].key && !strcmp(d->nodes[n].key, key))
            return n;
    return -1;
}
const char *j_str(const Doc *d, int obj, const char *key) {
    int n = j_get(d, obj, key);
    return n >= 0 && d->nodes[n].type == J_STR && !d->nodes[n].nul ? d->nodes[n].str : NULL;
}
/* A whole number, or fallback when it isn't one. */
long long j_long(const Doc *d, int obj, const char *key, long long fallback) {
    int n = j_get(d, obj, key);
    if (n < 0 || d->nodes[n].type != J_NUM)
        return fallback;
    if (d->nodes[n].is_whole)
        return d->nodes[n].whole;
    double v = d->nodes[n].num;
    return v > -9e18 && v < 9e18 ? (long long)v : fallback;
}
int j_bool(const Doc *d, int obj, const char *key) { /* 1, 0, -1 when it isn't a boolean */
    int n = j_get(d, obj, key);
    return n < 0 ? -1 : d->nodes[n].type == J_TRUE ? 1 : d->nodes[n].type == J_FALSE ? 0 : -1;
}

/* ---- Writing JSON ---- */

void jw_raw(JW *w, const char *s) { buf_add(w->b, s, strlen(s)); }
static void jw_pre(JW *w) {
    if (w->after_key) {
        w->after_key = false;
        return;
    }
    if (w->depth > 0 && w->more[w->depth])
        jw_raw(w, ",");
    if (w->depth > 0)
        w->more[w->depth] = true;
}
void jw_strn(JW *w, const char *s, size_t n) {
    static const char digits[] = "0123456789abcdef";
    jw_pre(w);
    buf_room(w->b, n + 2);
    buf_add(w->b, "\"", 1);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\') {
            char e[2] = {'\\', (char)c};
            buf_add(w->b, e, 2);
        } else if (c < 0x20) {
            char e[6] = {'\\', 'u', '0', '0', digits[c >> 4], digits[c & 15]};
            buf_add(w->b, e, 6);
        } else
            buf_add(w->b, &c, 1);
    }
    buf_add(w->b, "\"", 1);
}
void jw_str(JW *w, const char *s) { jw_strn(w, s ? s : "", s ? strlen(s) : 0); }
void jw_key(JW *w, const char *k) {
    jw_str(w, k);
    jw_raw(w, ":");
    w->after_key = true;
}
void jw_begin(JW *w, char c) {
    jw_pre(w);
    buf_add(w->b, &c, 1);
    if (w->depth < 15)
        w->more[++w->depth] = false;
}
void jw_end(JW *w, char c) {
    buf_add(w->b, &c, 1);
    if (w->depth > 0)
        w->depth--;
}
void jw_int(JW *w, long long v) {
    char t[32];
    snprintf(t, sizeof(t), "%lld", v);
    jw_pre(w);
    jw_raw(w, t);
}
void jw_bool(JW *w, bool v) {
    jw_pre(w);
    jw_raw(w, v ? "true" : "false");
}
void jw_null(JW *w) {
    jw_pre(w);
    jw_raw(w, "null");
}
