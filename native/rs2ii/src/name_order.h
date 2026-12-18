#pragma once
/* Names A to Z with the numbers in them as numbers (D412): "Now 9" before "Now 10", whatever the case. What a list of
 * names that Oasis sorts itself goes by: Files, presets, podcasts' shows, pictures. The library's own lists are Sonix's
 * (library_collate_listorder); library_name_order there is this same order, for a folder's queue. A run of digits is
 * compared by its length, leading zeros left out, then digit by digit, so one of any length is compared. */
#include <string.h>

static inline int name_order_digit(char c) { return c >= '0' && c <= '9'; }
/* The names' first `na` and `nb` bytes. Names that differ in case or leading zeros alone go by their bytes, so the order
 * is the same each time. */
static inline int name_order_n(const char *a, size_t na, const char *b, size_t nb) {
    size_t i = 0, j = 0;
    while (i < na && j < nb) {
        if (name_order_digit(a[i]) && name_order_digit(b[j])) {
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
            continue;
        }
        unsigned char p = (unsigned char)a[i++], q = (unsigned char)b[j++];
        p = p >= 'A' && p <= 'Z' ? (unsigned char)(p + 32) : p;
        q = q >= 'A' && q <= 'Z' ? (unsigned char)(q + 32) : q;
        if (p != q)
            return p < q ? -1 : 1;
    }
    if (i < na || j < nb)
        return i < na ? 1 : -1;
    size_t least = na < nb ? na : nb;
    int d = memcmp(a, b, least);
    return d ? (d < 0 ? -1 : 1) : na < nb ? -1 : na > nb ? 1 : 0;
}
static inline int name_order(const char *a, const char *b) { return name_order_n(a, strlen(a), b, strlen(b)); }
