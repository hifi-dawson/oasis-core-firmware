/* A name holding what is typed, as Oasis's own searches ask: playlists' names on a player (lib_sonix.c) and the demo's
 * library (lib_demo.c). Case aside for the letters A to Z, as before, and katakana as the hiragana it sounds like, as the
 * engine's search of artists, albums and tracks has it (D515): the two blocks run in step, 0x60 apart, and so do the two
 * repeat marks; the long mark and the middle dot have no hiragana and stay. */
#ifndef OASIS_NAME_HOLDS_H
#define OASIS_NAME_HOLDS_H
#include <stdbool.h>
#include <stdint.h>
/* The character at *s as it is compared, *s moved past it: a byte that begins nothing is itself. */
static inline uint32_t name_holds_next(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = p[0];
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (more) {
        c &= 0x3Fu >> more;
        for (int i = 1; i <= more; i++) {
            if ((p[i] & 0xC0) != 0x80) { /* cut short: the first byte alone */
                *s += 1;
                return p[0];
            }
            c = c << 6 | (p[i] & 0x3Fu);
        }
    }
    *s += 1 + more;
    if (c >= 'A' && c <= 'Z')
        return c + 32;
    if ((c >= 0x30A1 && c <= 0x30F6) || c == 0x30FD || c == 0x30FE)
        return c - 0x60;
    return c;
}
static inline bool name_holds(const char *name, const char *typed) {
    if (!typed[0])
        return false;
    for (const char *from = name; *from;) {
        const char *a = from, *b = typed;
        bool same = true;
        while (*b && same)
            same = *a && name_holds_next(&a) == name_holds_next(&b);
        if (same)
            return true;
        name_holds_next(&from);
    }
    return false;
}
#endif
