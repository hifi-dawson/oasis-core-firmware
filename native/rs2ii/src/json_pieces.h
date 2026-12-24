/* A JSON file read a piece at a time, nothing of it held but what is asked for: sync.json is several megabytes on a full
 * card. picks.c's own (D327) until last_sync.c (D462) read the same file. */
#ifndef OASIS_JSON_PIECES_H
#define OASIS_JSON_PIECES_H
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    FILE *f;
    int c;       /* the character not yet taken, -1 at the end */
    bool bad;
} S;
static inline void s_take(S *s) { s->c = s->bad ? -1 : getc_unlocked(s->f); }
static inline bool s_fail(S *s) {
    s->bad = true;
    s->c = -1;
    return false;
}
static inline void s_space(S *s) {
    while (s->c == ' ' || s->c == '\t' || s->c == '\n' || s->c == '\r')
        s_take(s);
}
static inline bool s_begin(S *s, FILE *f) {
    *s = (S){.f = f};
    s_take(s);
    s_space(s);
    return s->c >= 0;
}
static inline bool s_is(S *s, int c) {
    s_space(s);
    if (s->c != c)
        return false;
    s_take(s);
    return true;
}
static inline int s_hex(S *s) {
    int v = 0;
    for (int i = 0; i < 4; i++) {
        int c = s->c;
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) {
            s_fail(s);
            return -1;
        }
        v = v * 16 + d;
        s_take(s);
    }
    return v;
}
/* A string into out, *whole false when it was longer or had a NUL in it (out is then ""). */
static inline bool s_string(S *s, char *out, size_t size, bool *whole) {
    size_t n = 0;
    bool fits = true;
    s_space(s);
    if (s->c != '"')
        return s_fail(s);
    s_take(s);
    while (s->c != '"') {
        unsigned u;
        char t[4];
        int k = 0;
        if (s->c < 0x20)
            return s_fail(s);
        if (s->c != '\\') {
            t[k++] = (char)s->c;
            s_take(s);
        } else {
            s_take(s);
            int e = s->c;
            s_take(s);
            if (e == 'u') {
                int h = s_hex(s);
                if (h < 0)
                    return false;
                u = (unsigned)h;
                if (u >= 0xD800 && u < 0xDC00) {
                    if (s->c != '\\')
                        return s_fail(s);
                    s_take(s);
                    if (s->c != 'u')
                        return s_fail(s);
                    s_take(s);
                    h = s_hex(s);
                    if (h < 0xDC00 || h > 0xDFFF)
                        return s_fail(s);
                    u = 0x10000 + ((u - 0xD800) << 10) + ((unsigned)h - 0xDC00);
                } else if (u >= 0xDC00 && u < 0xE000)
                    return s_fail(s);
                if (!u)
                    fits = false;
                else if (u < 0x80)
                    t[k++] = (char)u;
                else if (u < 0x800) {
                    t[k++] = (char)(0xC0 | u >> 6);
                    t[k++] = (char)(0x80 | (u & 63));
                } else if (u < 0x10000) {
                    t[k++] = (char)(0xE0 | u >> 12);
                    t[k++] = (char)(0x80 | (u >> 6 & 63));
                    t[k++] = (char)(0x80 | (u & 63));
                } else {
                    t[k++] = (char)(0xF0 | u >> 18);
                    t[k++] = (char)(0x80 | (u >> 12 & 63));
                    t[k++] = (char)(0x80 | (u >> 6 & 63));
                    t[k++] = (char)(0x80 | (u & 63));
                }
            } else {
                const char *from = "\"\\/bfnrt", *to = "\"\\/\b\f\n\r\t", *at = e > 0 ? strchr(from, e) : NULL;
                if (!at)
                    return s_fail(s);
                t[k++] = to[at - from];
            }
        }
        if (n + (size_t)k + 1 > size)
            fits = false;
        else if (fits) {
            memcpy(out + n, t, (size_t)k);
            n += (size_t)k;
        }
    }
    s_take(s);
    if (!fits)
        n = 0;
    if (size)
        out[n] = 0;
    if (whole)
        *whole = fits;
    return true;
}
/* Any value passed over, at any depth, without recursion. */
static inline bool s_skip(S *s) {
    int depth = 0;
    char open[64];
    do {
        s_space(s);
        if (s->c == '"') {
            char t[1];
            if (!s_string(s, t, 0, NULL))
                return false;
        } else if (s->c == '{' || s->c == '[') {
            if (depth == (int)sizeof(open))
                return s_fail(s);
            open[depth++] = (char)s->c;
            s_take(s);
            continue;
        } else if ((s->c == '}' || s->c == ']') && depth && open[depth - 1] == (s->c == '}' ? '{' : '[')) {
            depth--;
            s_take(s);
        } else if ((s->c == ',' || s->c == ':') && depth)
            s_take(s);
        else if (s->c >= 0 && (strchr("-+.0123456789", s->c) || (s->c >= 'a' && s->c <= 'z') || s->c == 'E')) {
            while (s->c > 0 && (strchr("-+.0123456789", s->c) || (s->c >= 'a' && s->c <= 'z') || s->c == 'E'))
                s_take(s);
        } else
            return s_fail(s);
    } while (depth);
    return true;
}
/* The next key of an object begun: *first set before. False at its end, or when it doesn't read (s->bad). */
static inline bool s_key(S *s, bool *first, char *key, size_t size) {
    if (s->bad || s_is(s, '}'))
        return false;
    if (!*first && !s_is(s, ','))
        return s_fail(s);
    *first = false;
    return s_string(s, key, size, NULL) && (s_is(s, ':') || s_fail(s));
}
/* And the next value of an array begun. */
static inline bool s_value(S *s, bool *first) {
    if (s->bad || s_is(s, ']'))
        return false;
    if (!*first && !s_is(s, ','))
        return s_fail(s);
    *first = false;
    s_space(s);
    return s->c >= 0;
}
/* true, false, or anything else as fallback. */
static inline bool s_bool(S *s, bool fallback) {
    s_space(s);
    if (s->c != 't' && s->c != 'f') {
        s_skip(s);
        return fallback;
    }
    bool v = s->c == 't';
    for (const char *p = v ? "true" : "false"; *p; p++) {
        if (s->c != *p)
            return s_fail(s), fallback;
        s_take(s);
    }
    return v;
}
/* A string, or "" when the value is something else. */
static inline void s_text(S *s, char *out, size_t size) {
    out[0] = 0;
    s_space(s);
    if (s->c == '"')
        s_string(s, out, size, NULL);
    else
        s_skip(s);
}
static inline bool s_end(S *s) {
    s_space(s);
    return !s->bad && s->c < 0 && !ferror(s->f);
}
#endif
