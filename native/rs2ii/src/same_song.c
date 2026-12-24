/* The same song on another album (D461): see same_song.h. */
#include "same_song.h"
#include <stdlib.h>
#include <string.h>
#include "fold_table.inc"

typedef struct {
    uint32_t *c;
    int n;
} Name;

static int next_char(const unsigned char **p) {
    const unsigned char *s = *p;
    int more = s[0] >= 0xF0 && s[0] < 0xF8 ? 3 : s[0] >= 0xE0 && s[0] < 0xF0 ? 2 : s[0] >= 0xC2 && s[0] < 0xE0 ? 1 : 0;
    int c = more == 3 ? s[0] & 7 : more == 2 ? s[0] & 15 : more ? s[0] & 31 : s[0];
    for (int i = 1; i <= more; i++) {
        if ((s[i] & 0xC0) != 0x80) { /* not UTF-8: a byte as it is */
            *p = s + 1;
            return s[0];
        }
        c = c << 6 | (s[i] & 63);
    }
    *p = s + 1 + more;
    return c;
}
static bool space(uint32_t c) {
    return c == ' ' || (c >= 9 && c <= 13) || c == 0x85 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) ||
           c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}
static bool opens(uint32_t c) { return c == '(' || c == '['; }
static bool closes(uint32_t c) { return c == ')' || c == ']'; }
static bool dash(const Name *s, int at) {
    return at + 2 < s->n && space(s->c[at]) && (s->c[at + 1] == '-' || s->c[at + 1] == 0x2013 || s->c[at + 1] == 0x2014) &&
           space(s->c[at + 2]);
}
static int credit_word(const Name *s, int at) {
    static const char *const WORDS[] = {"featuring", "feat", "ft"};
    for (int w = 0; w < 3; w++) {
        int k = 0;
        while (WORDS[w][k] && at + k < s->n && (s->c[at + k] | 32) == (uint32_t)WORDS[w][k])
            k++;
        if (!WORDS[w][k])
            return k;
    }
    return 0;
}
/* A title or an artist less its guests: "Umbrella (feat. Jay-Z) [Live]" is "Umbrella [Live]". In brackets, they go with
 * the bracket; without, up to the next bracket, " - " or the end. There must be a name after the word and something
 * before it, so Little Feat keeps its name. */
static void without_credits(Name *s) {
    for (int at = 1; at < s->n; at++) {
        if (!space(s->c[at - 1]) && !opens(s->c[at - 1]))
            continue;
        int word = credit_word(s, at);
        if (!word)
            continue;
        int name = at + word;
        bool dot = name < s->n && s->c[name] == '.';
        name += dot;
        if (name >= s->n || (!dot && !space(s->c[name])))
            continue;
        while (name < s->n && space(s->c[name]))
            name++;
        if (name >= s->n || closes(s->c[name]))
            continue;
        int before = at - 1;
        while (before >= 0 && space(s->c[before]))
            before--;
        if (before < 0)
            continue;
        int from = before, to = name;
        if (opens(s->c[before]))
            for (int depth = 1; to < s->n && depth > 0; to++)
                depth += opens(s->c[to]) ? 1 : closes(s->c[to]) ? -1 : 0;
        else {
            from = before + 1;
            while (to < s->n && !opens(s->c[to]) && !closes(s->c[to]) && !dash(s, to))
                to++;
        }
        /* A space stays in its place: there was one, or a bracket, so it is never longer. */
        s->c[from] = ' ';
        memmove(s->c + from + 1, s->c + to, (size_t)(s->n - to) * sizeof(*s->c));
        s->n -= to - from - 1;
        at = from;
    }
}

/* FNV-1a, 64 bits: among the largest library's tracks, two songs of one number are not to be expected. */
#define START 14695981039346656037ull
static uint64_t mix(uint64_t h, uint32_t c) {
    for (int i = 0; i < 3; i++, c >>= 8)
        h = (h ^ (c & 255)) * 1099511628211ull;
    return h;
}
static uint64_t folded_char(uint64_t h, uint32_t c, int *kept) {
    if (c < 0x80) {
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            ++*kept;
            return mix(h, c >= 'A' && c <= 'Z' ? c + 32 : c);
        }
        return h;
    }
    if (c >= 0xAC00 && c <= 0xD7A3) { /* a Hangul syllable as its letters, as a Mac may have written them */
        uint32_t s = c - 0xAC00;
        ++*kept;
        h = mix(mix(h, 0x1100 + s / 588), 0x1161 + s % 588 / 28);
        return s % 28 ? mix(h, 0x11A7 + s % 28) : h;
    }
    if (c > 0xFFFF) { /* emoji and music's signs are marks; the rest there, Chinese for the most part, are letters */
        if ((c >= 0x1F000 && c <= 0x1FBFF) || (c >= 0x1D000 && c <= 0x1D3FF) || c >= 0xE0000)
            return h;
        ++*kept;
        return mix(h, c);
    }
    int low = 0, high = (int)(sizeof(FOLD_OUT) / sizeof(FOLD_OUT[0])) - 1;
    while (low <= high) {
        int mid = (low + high) / 2;
        if (c > FOLD_OUT[mid][1])
            low = mid + 1;
        else if (c < FOLD_OUT[mid][0])
            high = mid - 1;
        else
            return h;
    }
    ++*kept;
    low = 0, high = (int)(sizeof(FOLD_TO) / sizeof(FOLD_TO[0])) - 1;
    while (low <= high) {
        int mid = (low + high) / 2;
        if (c > FOLD_TO[mid].from)
            low = mid + 1;
        else if (c < FOLD_TO[mid].from)
            high = mid - 1;
        else {
            for (int i = 0; i < FOLD_TO[mid].count; i++)
                h = mix(h, FOLD_POOL[FOLD_TO[mid].at + i]);
            return h;
        }
    }
    return mix(h, c);
}
/* Letters and digits only, in lower case and without the accents of Latin, Greek and Cyrillic; the marks of other
 * scripts stay, as in kana they make another letter. A name of signs alone ("+") is taken as it is written. 0: none. */
static uint64_t folded(const char *text) {
    size_t bytes = text ? strlen(text) : 0;
    uint32_t few[256];
    Name s = {bytes <= 256 ? few : malloc(bytes * sizeof(uint32_t)), 0};
    if (!bytes || !s.c)
        return 0;
    for (const unsigned char *p = (const unsigned char *)text; *p;)
        s.c[s.n++] = (uint32_t)next_char(&p);
    without_credits(&s);
    uint64_t h = START;
    int kept = 0;
    for (int i = 0; i < s.n; i++)
        h = folded_char(h, s.c[i], &kept);
    if (!kept) { /* the signs, one space between them and none at the ends; "…" and "..." alike, as a wide "＋" and "+" */
        bool gap = false;
        for (int i = 0; i < s.n; i++) {
            uint32_t c = s.c[i];
            if (space(c)) {
                gap = kept > 0;
                continue;
            }
            if (gap)
                h = mix(h, ' ');
            gap = false;
            kept++;
            c = c >= 0xFF01 && c <= 0xFF5E ? c - 0xFEE0 : c;
            h = c == 0x2026 ? mix(mix(mix(h, '.'), '.'), '.') : mix(h, c);
        }
    }
    if (s.c != few)
        free(s.c);
    return kept ? h : 0;
}
static bool nobody(uint64_t name) {
    static uint64_t none[5];
    static volatile bool made;
    if (!name)
        return true;
    if (!made) { /* two threads at once would write the same */
        static const char *const NAMES[5] = {"Various Artists", "Various", "VA", "Unknown Artist", "Unknown"};
        for (int i = 0; i < 5; i++)
            none[i] = folded(NAMES[i]);
        made = true;
    }
    for (int i = 0; i < 5; i++)
        if (name == none[i])
            return true;
    return false;
}
uint64_t same_song_key(const char *title, const char *artist, const char *album_artist, bool by_album_artist) {
    uint64_t name = folded(by_album_artist ? album_artist : artist);
    if (nobody(name))
        name = folded(by_album_artist ? artist : album_artist);
    if (nobody(name))
        return 0;
    uint64_t song = folded(title);
    if (!song)
        return 0;
    for (int i = 0; i < 8; i++)
        song = (song ^ (name >> (i * 8) & 255)) * 1099511628211ull;
    return song ? song : 1;
}
