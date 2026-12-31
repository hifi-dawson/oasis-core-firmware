#pragma once
/* Names A to Z with the numbers in them as numbers (D412): "Now 9" before "Now 10", whatever the case. What a list of
 * names that Oasis sorts itself goes by: Files, presets, podcasts' shows, pictures. The library's own lists are Sonix's
 * (library_collate_listorder); library_name_order there is this same order, for a folder's queue. A run of digits is
 * compared by its length, leading zeros left out, then digit by digit, so one of any length is compared. */
#include <stdint.h>
#include <string.h>

/* How a character is read, where Chinese names go by their pinyin (D498; pinyin.h); NULL where they do not. One for the
 * program, whichever files include this. */
#define NAME_READING_MAX 8
typedef int (*NameReading)(uint32_t code, char *out);
__attribute__((weak)) NameReading name_order_reading;

static inline int name_order_digit(char c) { return c >= '0' && c <= '9'; }
/* A name one byte after another, ASCII in small letters; a character with a reading as that, and then its own bytes. */
typedef struct {
    const char *s;
    size_t n, at, own; /* the bytes before `own` are of a character read out already */
    char spelled[NAME_READING_MAX];
    int count, said;
} NameWalk;
static inline int name_walk_more(const NameWalk *w) { return w->said < w->count || w->at < w->n; }
static inline int name_walk_number(const NameWalk *w) { return w->said >= w->count && w->at < w->n && name_order_digit(w->s[w->at]); }
static inline int name_walk_next(NameWalk *w) {
    if (w->said < w->count)
        return (unsigned char)w->spelled[w->said++];
    unsigned char c = (unsigned char)w->s[w->at];
    /* Chinese is three bytes a character: those of the basic plane with a reading all are. */
    if (name_order_reading && w->at >= w->own && c >= 0xE3 && c <= 0xEF && w->at + 2 < w->n) {
        unsigned char d = (unsigned char)w->s[w->at + 1], e = (unsigned char)w->s[w->at + 2];
        if ((d & 0xC0) == 0x80 && (e & 0xC0) == 0x80) {
            w->own = w->at + 3;
            w->said = 0;
            w->count = name_order_reading((uint32_t)(c & 0x0F) << 12 | (uint32_t)(d & 0x3F) << 6 | (e & 0x3F), w->spelled);
            if (w->count > 0)
                return (unsigned char)w->spelled[w->said++];
        }
    }
    w->at++;
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}
/* The names' first `na` and `nb` bytes. Names that differ in case or leading zeros alone go by their bytes, so the order
 * is the same each time. */
static inline int name_order_n(const char *a, size_t na, const char *b, size_t nb) {
    NameWalk p = {.s = a, .n = na}, q = {.s = b, .n = nb};
    while (name_walk_more(&p) && name_walk_more(&q)) {
        if (name_walk_number(&p) && name_walk_number(&q)) {
            size_t i = p.at, j = q.at;
            while (i < na && a[i] == '0')
                i++;
            while (j < nb && b[j] == '0')
                j++;
            size_t x = i, y = j;
            while (i < na && name_order_digit(a[i]))
                i++;
            while (j < nb && name_order_digit(b[j]))
                j++;
            if (i - x != j - y)
                return i - x < j - y ? -1 : 1;
            int d = memcmp(a + x, b + y, i - x);
            if (d)
                return d < 0 ? -1 : 1;
            p.at = i;
            q.at = j;
            continue;
        }
        int x = name_walk_next(&p), y = name_walk_next(&q);
        if (x != y)
            return x < y ? -1 : 1;
    }
    if (name_walk_more(&p) || name_walk_more(&q))
        return name_walk_more(&p) ? 1 : -1;
    size_t least = na < nb ? na : nb;
    int d = memcmp(a, b, least);
    return d ? (d < 0 ? -1 : 1) : na < nb ? -1 : na > nb ? 1 : 0;
}
static inline int name_order(const char *a, const char *b) { return name_order_n(a, strlen(a), b, strlen(b)); }
