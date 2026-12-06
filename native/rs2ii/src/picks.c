/* Music picked on the player (D327), the files on the card: see picks.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "picks.h"

#include "ws_json.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define CHOICES_MOST 60000   /* names kept of choices: past it the card is not one to pick for here */
#define TRACKS_MOST 200000   /* tracks of choices, and of the record */
#define CLOCK_SET 1704067200000LL /* 2024: before it, the clock was never set */

static const char *const LIST_NAMES[PICK_LISTS] = {"artists", "albums", "genres", "playlists", "tracks"};
/* Playlists and tracks are UUIDs, whose letters' case doesn't count; the rest are names and keys, exactly as they are. */
static bool uuid_list(int list) { return list == PICK_PLAYLISTS || list == PICK_TRACKS; }

/* ---- A JSON file read a piece at a time ---- */

typedef struct {
    FILE *f;
    int c;       /* the character not yet taken, -1 at the end */
    bool bad;
} S;
static void s_take(S *s) { s->c = s->bad ? -1 : getc_unlocked(s->f); }
static bool s_fail(S *s) {
    s->bad = true;
    s->c = -1;
    return false;
}
static void s_space(S *s) {
    while (s->c == ' ' || s->c == '\t' || s->c == '\n' || s->c == '\r')
        s_take(s);
}
static bool s_begin(S *s, FILE *f) {
    *s = (S){.f = f};
    s_take(s);
    s_space(s);
    return s->c >= 0;
}
static bool s_is(S *s, int c) {
    s_space(s);
    if (s->c != c)
        return false;
    s_take(s);
    return true;
}
static int s_hex(S *s) {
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
static bool s_string(S *s, char *out, size_t size, bool *whole) {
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
static bool s_skip(S *s) {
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
static bool s_key(S *s, bool *first, char *key, size_t size) {
    if (s->bad || s_is(s, '}'))
        return false;
    if (!*first && !s_is(s, ','))
        return s_fail(s);
    *first = false;
    return s_string(s, key, size, NULL) && (s_is(s, ':') || s_fail(s));
}
/* And the next value of an array begun. */
static bool s_value(S *s, bool *first) {
    if (s->bad || s_is(s, ']'))
        return false;
    if (!*first && !s_is(s, ','))
        return s_fail(s);
    *first = false;
    s_space(s);
    return s->c >= 0;
}
/* true, false, or anything else as fallback. */
static bool s_bool(S *s, bool fallback) {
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
static void s_text(S *s, char *out, size_t size) {
    out[0] = 0;
    s_space(s);
    if (s->c == '"')
        s_string(s, out, size, NULL);
    else
        s_skip(s);
}
static bool s_end(S *s) {
    s_space(s);
    return !s->bad && s->c < 0 && !ferror(s->f);
}

/* ---- Sets ---- */

typedef struct {
    char **v;
    int n, cap;
} Texts; /* sorted */
typedef struct {
    uint8_t (*v)[16];
    int n, cap;
    bool sorted;
} Uuids;

static int text_compare(int list, const char *a, const char *b) { return uuid_list(list) ? strcasecmp(a, b) : strcmp(a, b); }
static int texts_at(const Texts *t, int list, const char *id, bool *have) {
    int lo = 0, hi = t->n;
    *have = false;
    while (lo < hi) {
        int mid = (lo + hi) / 2, c = text_compare(list, t->v[mid], id);
        if (!c) {
            *have = true;
            return mid;
        }
        if (c < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}
static bool texts_have(const Texts *t, int list, const char *id) {
    bool have;
    texts_at(t, list, id, &have);
    return have;
}
static bool texts_put(Texts *t, int at, const char *id) {
    if (t->n == t->cap) {
        int cap = t->cap ? t->cap * 2 : 16;
        char **v = realloc(t->v, (size_t)cap * sizeof(char *));
        if (!v)
            return false;
        t->v = v;
        t->cap = cap;
    }
    char *copy = strdup(id);
    if (!copy)
        return false;
    memmove(&t->v[at + 1], &t->v[at], (size_t)(t->n - at) * sizeof(char *));
    t->v[at] = copy;
    t->n++;
    return true;
}
static bool texts_add(Texts *t, int list, const char *id) {
    bool have;
    int at = texts_at(t, list, id, &have);
    return have || texts_put(t, at, id);
}
static int texts_compare(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static void texts_drop(Texts *t, int list, const char *id) {
    bool have;
    int at = texts_at(t, list, id, &have);
    if (!have)
        return;
    free(t->v[at]);
    memmove(&t->v[at], &t->v[at + 1], (size_t)(--t->n - at) * sizeof(char *));
}
static void texts_free(Texts *t) {
    for (int i = 0; i < t->n; i++)
        free(t->v[i]);
    free(t->v);
    *t = (Texts){0};
}
static bool uuid_of(const char *s, uint8_t out[16]) {
    int n = 0;
    for (int i = 0; i < 36; i++) {
        char c = s[i];
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (c != '-')
                return false;
            continue;
        }
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0)
            return false;
        out[n / 2] = (uint8_t)(n % 2 ? out[n / 2] | d : d << 4);
        n++;
    }
    return !s[36];
}
static bool uuids_add(Uuids *u, const uint8_t id[16]) {
    if (u->n >= TRACKS_MOST)
        return false;
    if (u->n == u->cap) {
        int cap = u->cap ? u->cap * 2 : 256;
        void *v = realloc(u->v, (size_t)cap * 16);
        if (!v)
            return false;
        u->v = v;
        u->cap = cap;
    }
    memcpy(u->v[u->n++], id, 16);
    u->sorted = false;
    return true;
}
static int uuid_compare(const void *a, const void *b) { return memcmp(a, b, 16); }
static void uuids_sort(Uuids *u) {
    if (u->n)
        qsort(u->v, (size_t)u->n, 16, uuid_compare);
    u->sorted = true;
}
static bool uuids_have(const Uuids *u, const char *id) {
    uint8_t b[16];
    return u->n && u->sorted && uuid_of(id, b) && bsearch(b, u->v, (size_t)u->n, 16, uuid_compare);
}
static void uuids_free(Uuids *u) {
    free(u->v);
    *u = (Uuids){0};
}

/* ---- What is read of the card ---- */

struct Picks {
    char card[PATH_MAX], player[96], library[96];
    int may;
    char card_id[96];
    Texts names[PICK_LISTS]; /* choices' artists, albums and genres */
    Uuids ids[PICK_LISTS];   /* and its playlists and tracks */
    Uuids on_card;
    Texts add[PICK_LISTS], remove[PICK_LISTS];         /* the changes */
    Texts sent_add[PICK_LISTS], sent_remove[PICK_LISTS]; /* as the file on the card has them */
    bool file;                                          /* there is one, of this library, not taken in */
    char written[72];                                   /* the last this player wrote, or the last taken in */
};

static FILE *card_file(const char *card, const char *name) {
    char path[PATH_MAX];
    if (snprintf(path, sizeof(path), "%s/%s", card, name) >= (int)sizeof(path))
        return NULL;
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    struct stat st;
    if (fd < 0)
        return NULL;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode)) {
        close(fd);
        errno = EINVAL;
        return NULL;
    }
    FILE *f = fdopen(fd, "r");
    if (!f)
        close(fd);
    return f;
}
static bool there(const char *card, const char *name) {
    char path[PATH_MAX];
    struct stat st;
    snprintf(path, sizeof(path), "%s/%s", card, name);
    return !lstat(path, &st);
}
/* A name for a file: as a computer takes it (README.md, "Not trusted"). */
static bool good_id(const char *id) {
    size_t n = strlen(id);
    return n && n <= 64 && id[0] != '.' &&
           strspn(id, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.") == n;
}

typedef struct {
    bool read, picks, everything, copy_music, too_many;
    char card_id[96], taken[72];
} Card;
/* The lists of IDs of an object ({"artists":[...],...}): each text given to one, which says whether to go on. */
typedef bool (*id_cb)(void *user, int list, const char *id);
static bool read_list(S *s, int list, id_cb one, void *user) {
    char id[PICKS_ID + 2];
    bool first = true;
    s_space(s);
    if (s->c != '[')
        return s_skip(s);
    s_take(s);
    while (s_value(s, &first)) {
        bool whole = false;
        if (s->c != '"') {
            if (!s_skip(s))
                return false;
        } else if (!s_string(s, id, sizeof(id), &whole))
            return false;
        else if (whole && id[0] && strlen(id) <= PICKS_ID && !one(user, list, id))
            return false;
    }
    return !s->bad;
}
static int list_of(const char *key) {
    for (int i = 0; i < PICK_LISTS; i++)
        if (!strcmp(key, LIST_NAMES[i]))
            return i;
    return -1;
}
static bool choice(void *user, int list, const char *id) {
    Picks *p = user;
    uint8_t u[16];
    if (uuid_list(list))
        return !uuid_of(id, u) || uuids_add(&p->ids[list], u);
    return p->names[list].n < CHOICES_MOST && texts_put(&p->names[list], p->names[list].n, id); /* put in order after */
}
/* card.json, its choices into p (NULL: only who took what in). */
static Card read_card(const char *card, const char *player, Picks *p) {
    Card c = {.copy_music = true};
    FILE *f = card_file(card, ".oasis-sync/card.json");
    S s;
    char key[96];
    bool first = true;
    if (!f)
        return c;
    if (s_begin(&s, f) && s_is(&s, '{')) {
        while (s_key(&s, &first, key, sizeof(key))) {
            bool in = true;
            s_space(&s);
            if (!strcmp(key, "cardID"))
                s_text(&s, c.card_id, sizeof(c.card_id));
            else if (!strcmp(key, "choices") && s.c == '{' && p) {
                s_take(&s);
                while (s_key(&s, &in, key, sizeof(key))) {
                    int list = list_of(key);
                    if (!strcmp(key, "everything"))
                        c.everything = s_bool(&s, false);
                    else if (!strcmp(key, "copyMusic"))
                        c.copy_music = s_bool(&s, true);
                    else if (list < 0)
                        s_skip(&s);
                    else if (!read_list(&s, list, choice, p)) {
                        c.too_many = !s.bad;
                        s_fail(&s);
                    }
                }
            } else if (!strcmp(key, "options") && s.c == '{') {
                s_take(&s);
                while (s_key(&s, &in, key, sizeof(key)))
                    if (!strcmp(key, "playerPicks"))
                        c.picks = s_bool(&s, false);
                    else
                        s_skip(&s);
            } else if (!strcmp(key, "picksTaken") && s.c == '{') {
                s_take(&s);
                while (s_key(&s, &in, key, sizeof(key)))
                    if (!strcmp(key, player))
                        s_text(&s, c.taken, sizeof(c.taken));
                    else
                        s_skip(&s);
            } else
                s_skip(&s);
        }
        c.read = s_end(&s);
    }
    fclose(f);
    if (!c.read)
        c.taken[0] = 0;
    return c;
}
/* A record: its library's ID and the tracks in it. */
static bool read_record(const char *card, const char *name, char *library, size_t size, Uuids *tracks) {
    FILE *f = card_file(card, name);
    S s;
    char key[64], id[64];
    bool first = true, read = false;
    uint8_t u[16];
    library[0] = 0;
    if (!f)
        return false;
    if (s_begin(&s, f) && s_is(&s, '{')) {
        while (s_key(&s, &first, key, sizeof(key))) {
            bool in = true, of = true;
            s_space(&s);
            if (!strcmp(key, "library") && s.c == '{') {
                s_take(&s);
                while (s_key(&s, &in, key, sizeof(key)))
                    if (!strcmp(key, "id"))
                        s_text(&s, library, size);
                    else
                        s_skip(&s);
            } else if (!strcmp(key, "files") && s.c == '[') {
                s_take(&s);
                while (s_value(&s, &in)) {
                    if (s.c != '{') {
                        s_skip(&s);
                        continue;
                    }
                    s_take(&s);
                    of = true;
                    while (s_key(&s, &of, key, sizeof(key)))
                        if (!strcmp(key, "track")) {
                            s_text(&s, id, sizeof(id));
                            if (uuid_of(id, u) && tracks->n < TRACKS_MOST)
                                uuids_add(tracks, u);
                        } else
                            s_skip(&s);
                }
            } else
                s_skip(&s);
        }
        read = s_end(&s);
    }
    fclose(f);
    if (!read)
        uuids_free(tracks);
    return read;
}

/* The player's own file: its library and written, its changes into two sets of lists (NULL: not wanted). */
typedef struct {
    Texts *lists;
    int total;
} Into;
static bool change(void *user, int list, const char *id) {
    Into *t = user;
    return ++t->total <= PICKS_MOST && (!t->lists || texts_add(&t->lists[list], list, id));
}
static void file_name(char *out, size_t size, const char *player) { snprintf(out, size, ".oasis/sync/%s-picks.json", player); }
static bool read_file(const char *card, const char *player, char *library, size_t library_size, char *written, size_t written_size,
                      Texts *add, Texts *remove) {
    char name[160], key[64], id[96] = "";
    file_name(name, sizeof(name), player);
    FILE *f = card_file(card, name);
    S s;
    bool first = true, read = false;
    struct stat st;
    Into into = {0};
    library[0] = written[0] = 0;
    if (!f)
        return false;
    if (!fstat(fileno(f), &st) && st.st_size <= PICKS_FILE && s_begin(&s, f) && s_is(&s, '{')) {
        while (s_key(&s, &first, key, sizeof(key))) {
            bool in = true;
            s_space(&s);
            if (!strcmp(key, "library"))
                s_text(&s, library, library_size);
            else if (!strcmp(key, "written"))
                s_text(&s, written, written_size);
            else if (!strcmp(key, "playerID"))
                s_text(&s, id, sizeof(id));
            else if ((!strcmp(key, "add") || !strcmp(key, "remove")) && s.c == '{') {
                into.lists = !strcmp(key, "add") ? add : remove;
                s_take(&s);
                while (s_key(&s, &in, key, sizeof(key))) {
                    int list = list_of(key);
                    if (list < 0)
                        s_skip(&s);
                    else if (!read_list(&s, list, change, &into))
                        s_fail(&s);
                }
            } else
                s_skip(&s);
        }
        read = s_end(&s) && !strcmp(id, player) && written[0];
    }
    fclose(f);
    if (!read) {
        for (int i = 0; i < PICK_LISTS; i++) {
            if (add)
                texts_free(&add[i]);
            if (remove)
                texts_free(&remove[i]);
        }
        library[0] = written[0] = 0;
    }
    return read;
}
static void delete_file(const char *card, const char *player) {
    char name[160], path[PATH_MAX];
    file_name(name, sizeof(name), player);
    if (snprintf(path, sizeof(path), "%s/%s", card, name) < (int)sizeof(path))
        unlink(path);
}

/* ---- The changes ---- */

static bool chosen(const Picks *p, int list, const char *id) {
    return uuid_list(list) ? uuids_have(&p->ids[list], id) : texts_have(&p->names[list], list, id);
}
static void read_all(Picks *p) {
    char library[96];
    for (int i = 0; i < PICK_LISTS; i++) {
        texts_free(&p->names[i]);
        uuids_free(&p->ids[i]);
    }
    uuids_free(&p->on_card);
    Card c = read_card(p->card, p->player, p);
    for (int i = 0; i < PICK_LISTS; i++) {
        uuids_sort(&p->ids[i]);
        if (p->names[i].n)
            qsort(p->names[i].v, (size_t)p->names[i].n, sizeof(char *), texts_compare);
    }
    snprintf(p->card_id, sizeof(p->card_id), "%s", c.card_id);
    bool record = read_record(p->card, ".oasis-sync/sync.json", library, sizeof(library), &p->on_card);
    if (!record)
        record = read_record(p->card, ".oasis-sync/sync-previous.json", library, sizeof(library), &p->on_card);
    uuids_sort(&p->on_card);
    bool other = record ? library[0] && strcmp(library, p->library)
                        : there(p->card, ".oasis-sync/sync.json") || there(p->card, ".oasis-sync/sync-previous.json");
    p->may = !good_id(p->player)                         ? PICKS_BAD
             : !there(p->card, ".oasis-sync/card.json") ? PICKS_NO_CARD
             : !c.read                                  ? PICKS_BAD
             : !c.picks                                 ? PICKS_OFF
             : other || !p->library[0]                  ? PICKS_OTHER
             : c.everything                             ? PICKS_EVERYTHING
             : !c.copy_music                            ? PICKS_NO_MUSIC
                                                        : PICKS_MAY;
    /* The player's own file, unless it was taken in: then it goes. */
    for (int i = 0; i < PICK_LISTS; i++) {
        texts_free(&p->sent_add[i]);
        texts_free(&p->sent_remove[i]);
    }
    char of[96], written[72];
    p->file = good_id(p->player) && read_file(p->card, p->player, of, sizeof(of), written, sizeof(written), p->sent_add, p->sent_remove);
    if (p->file && c.read && !strcmp(written, c.taken)) {
        delete_file(p->card, p->player);
        p->file = false;
    }
    if (p->file)
        snprintf(p->written, sizeof(p->written), "%s", written);
    else if (c.taken[0])
        snprintf(p->written, sizeof(p->written), "%s", c.taken);
    if (p->file && strcmp(of, p->library)) /* another library's: not this one's changes */
        p->file = false;
    if (!p->file)
        for (int i = 0; i < PICK_LISTS; i++) {
            texts_free(&p->sent_add[i]);
            texts_free(&p->sent_remove[i]);
        }
}
/* What is no change: adding what is chosen, taking off what isn't. */
static void settle(Picks *p) {
    for (int list = 0; list < PICK_LISTS; list++) {
        for (int i = p->add[list].n - 1; i >= 0; i--)
            if (chosen(p, list, p->add[list].v[i]))
                texts_drop(&p->add[list], list, p->add[list].v[i]);
        for (int i = p->remove[list].n - 1; i >= 0; i--)
            if (!chosen(p, list, p->remove[list].v[i]))
                texts_drop(&p->remove[list], list, p->remove[list].v[i]);
    }
}
Picks *picks_open(const char *card, const char *player, const char *library) {
    Picks *p = calloc(1, sizeof(*p));
    if (!p)
        return NULL;
    snprintf(p->card, sizeof(p->card), "%s", card);
    snprintf(p->player, sizeof(p->player), "%s", player);
    snprintf(p->library, sizeof(p->library), "%s", library);
    read_all(p);
    for (int list = 0; list < PICK_LISTS; list++) {
        for (int i = 0; i < p->sent_add[list].n; i++)
            texts_add(&p->add[list], list, p->sent_add[list].v[i]);
        for (int i = 0; i < p->sent_remove[list].n; i++)
            texts_add(&p->remove[list], list, p->sent_remove[list].v[i]);
    }
    settle(p);
    return p;
}
void picks_free(Picks *p) {
    if (!p)
        return;
    for (int i = 0; i < PICK_LISTS; i++) {
        texts_free(&p->names[i]);
        uuids_free(&p->ids[i]);
        texts_free(&p->add[i]);
        texts_free(&p->remove[i]);
        texts_free(&p->sent_add[i]);
        texts_free(&p->sent_remove[i]);
    }
    uuids_free(&p->on_card);
    free(p);
}
void picks_reload(Picks *p) {
    /* What the file said, before what is on the card now is read. */
    Texts was_add[PICK_LISTS], was_remove[PICK_LISTS];
    memcpy(was_add, p->sent_add, sizeof(was_add));
    memcpy(was_remove, p->sent_remove, sizeof(was_remove));
    memset(p->sent_add, 0, sizeof(p->sent_add));
    memset(p->sent_remove, 0, sizeof(p->sent_remove));
    read_all(p);
    for (int list = 0; list < PICK_LISTS; list++) {
        for (int i = 0; i < was_add[list].n; i++) { /* sent, unticked here since, and taken in meanwhile */
            const char *id = was_add[list].v[i];
            if (!texts_have(&p->add[list], list, id) && chosen(p, list, id))
                texts_add(&p->remove[list], list, id);
        }
        for (int i = 0; i < was_remove[list].n; i++) {
            const char *id = was_remove[list].v[i];
            if (!texts_have(&p->remove[list], list, id) && !chosen(p, list, id))
                texts_add(&p->add[list], list, id);
        }
        texts_free(&was_add[list]);
        texts_free(&was_remove[list]);
    }
    settle(p);
}

int picks_may(const Picks *p) { return p->may; }
const char *picks_card_id(const Picks *p) { return p->card_id; }
int picks_mark(const Picks *p, int list, const char *id) {
    if (texts_have(&p->add[list], list, id))
        return PICK_ADDED;
    if (texts_have(&p->remove[list], list, id))
        return PICK_REMOVED;
    return chosen(p, list, id) ? PICK_CHOSEN : PICK_NO;
}
bool picks_ticked(const Picks *p, int list, const char *id) {
    int m = picks_mark(p, list, id);
    return m == PICK_CHOSEN || m == PICK_ADDED;
}
bool picks_on_card(const Picks *p, const char *track) { return uuids_have(&p->on_card, track); }
int picks_changes(const Picks *p, int *added, int *removed) {
    int a = 0, r = 0;
    for (int i = 0; i < PICK_LISTS; i++) {
        a += p->add[i].n;
        r += p->remove[i].n;
    }
    if (added)
        *added = a;
    if (removed)
        *removed = r;
    return a + r;
}
/* What an ID takes in the file, at most: every byte of it escaped is six. */
static size_t weight(const char *id) {
    size_t n = 3;
    for (; *id; id++)
        n += (unsigned char)*id < 0x20 ? 6 : *id == '"' || *id == '\\' ? 2 : 1;
    return n;
}
int picks_set(Picks *p, int list, const char *id, bool on) {
    uint8_t u[16];
    if (!id[0] || strlen(id) > PICKS_ID || (uuid_list(list) && !uuid_of(id, u)))
        return PICKS_UNFIT;
    if (picks_ticked(p, list, id) == on)
        return PICKS_DONE;
    bool was = chosen(p, list, id);
    if (was == on) { /* as it was: no change any more */
        texts_drop(&p->add[list], list, id);
        texts_drop(&p->remove[list], list, id);
        return PICKS_DONE;
    }
    size_t bytes = weight(id) + 1024;
    for (int i = 0; i < PICK_LISTS; i++)
        for (int side = 0; side < 2; side++) {
            const Texts *t = side ? &p->remove[i] : &p->add[i];
            for (int k = 0; k < t->n; k++)
                bytes += uuid_list(i) ? 39 : weight(t->v[k]);
        }
    if (picks_changes(p, NULL, NULL) >= PICKS_MOST || bytes > PICKS_FILE)
        return PICKS_FULL;
    return texts_add(on ? &p->add[list] : &p->remove[list], list, id) ? PICKS_DONE : PICKS_FULL;
}
void picks_undo(Picks *p) {
    for (int i = 0; i < PICK_LISTS; i++) {
        texts_free(&p->add[i]);
        texts_free(&p->remove[i]);
    }
}
static bool same(const Texts *a, const Texts *b, int list) {
    if (a->n != b->n)
        return false;
    for (int i = 0; i < a->n; i++)
        if (text_compare(list, a->v[i], b->v[i]))
            return false;
    return true;
}
bool picks_unsent(const Picks *p) {
    for (int i = 0; i < PICK_LISTS; i++)
        if (!same(&p->add[i], &p->sent_add[i], i) || !same(&p->remove[i], &p->sent_remove[i], i)) {
            /* The file may say what is no change any more: only what is changed here and not in it counts, or the other way about. */
            for (int k = 0; k < p->add[i].n; k++)
                if (!texts_have(&p->sent_add[i], i, p->add[i].v[k]))
                    return true;
            for (int k = 0; k < p->remove[i].n; k++)
                if (!texts_have(&p->sent_remove[i], i, p->remove[i].v[k]))
                    return true;
            for (int k = 0; k < p->sent_add[i].n; k++)
                if (!texts_have(&p->add[i], i, p->sent_add[i].v[k]) && !chosen(p, i, p->sent_add[i].v[k]))
                    return true;
            for (int k = 0; k < p->sent_remove[i].n; k++)
                if (!texts_have(&p->remove[i], i, p->sent_remove[i].v[k]) && chosen(p, i, p->sent_remove[i].v[k]))
                    return true;
        }
    return false;
}
bool picks_waiting(const Picks *p) { return p->file; }

static void put_lists(JW *w, const char *name, const Texts *lists) {
    jw_key(w, name);
    jw_begin(w, '{');
    for (int i = 0; i < PICK_LISTS; i++) {
        jw_key(w, LIST_NAMES[i]);
        jw_begin(w, '[');
        for (int k = 0; k < lists[i].n; k++)
            jw_str(w, lists[i].v[k]);
        jw_end(w, ']');
    }
    jw_end(w, '}');
}
static bool fields(const Picks *p, Buf *out) {
    JW w = {.b = out};
    put_lists(&w, "add", p->add);
    buf_add(out, ",", 1);
    put_lists(&w, "remove", p->remove);
    return !out->bad;
}
char *picks_fields(const Picks *p, size_t *n) {
    Buf b = {0};
    if (!fields(p, &b))
        buf_free(&b);
    *n = b.n;
    return (char *)b.p;
}
static bool make_folders(const char *card) {
    static const char *const FOLDERS[] = {".oasis", ".oasis/sync"};
    char path[PATH_MAX];
    for (int i = 0; i < 2; i++) {
        snprintf(path, sizeof(path), "%s/%s", card, FOLDERS[i]);
        if (mkdir(path, 0755) && errno != EEXIST)
            return false;
    }
    return true;
}
/* Copies of the changes, as the file now has them. */
static void sent(Picks *p) {
    for (int list = 0; list < PICK_LISTS; list++) {
        texts_free(&p->sent_add[list]);
        texts_free(&p->sent_remove[list]);
        for (int i = 0; i < p->add[list].n; i++)
            texts_add(&p->sent_add[list], list, p->add[list].v[i]);
        for (int i = 0; i < p->remove[list].n; i++)
            texts_add(&p->sent_remove[list], list, p->remove[list].v[i]);
    }
}
bool picks_write(Picks *p, long long now_ms) {
    char name[160], path[PATH_MAX], part[PATH_MAX], when[72];
    if (p->may != PICKS_MAY || !good_id(p->player))
        return false;
    file_name(name, sizeof(name), p->player);
    if (snprintf(path, sizeof(path), "%s/%s", p->card, name) >= (int)sizeof(path) ||
        snprintf(part, sizeof(part), "%s.part", path) >= (int)sizeof(part))
        return false;
    if (!picks_changes(p, NULL, NULL)) { /* nothing to say: nothing left to be taken in */
        if (p->file && unlink(path) && errno != ENOENT)
            return false;
        p->file = false;
        sent(p);
        return true;
    }
    /* Milliseconds, and never the one before: written is the file's identity. A clock never set says the same times at
     * every start, so there it is told apart by chance. */
    for (int tries = 0;; tries++) {
        time_t t = (time_t)(now_ms / 1000);
        struct tm g;
        gmtime_r(&t, &g);
        size_t n = strftime(when, sizeof(when), "%Y-%m-%dT%H:%M:%S", &g);
        n += (size_t)snprintf(when + n, sizeof(when) - n, ".%03dZ", (int)(now_ms % 1000));
        if (now_ms < CLOCK_SET) {
            unsigned chance = 0;
            int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
            if (fd >= 0) {
                if (read(fd, &chance, sizeof(chance)) != (ssize_t)sizeof(chance))
                    chance = (unsigned)getpid();
                close(fd);
            }
            snprintf(when + n, sizeof(when) - n, "-%08x", chance);
        }
        if (strcmp(when, p->written) || tries > 8)
            break;
        now_ms++;
    }
    Buf b = {0};
    JW w = {.b = &b};
    jw_begin(&w, '{');
    jw_key(&w, "format");
    jw_int(&w, 1);
    jw_key(&w, "playerID");
    jw_str(&w, p->player);
    jw_key(&w, "library");
    jw_str(&w, p->library);
    jw_key(&w, "written");
    jw_str(&w, when);
    buf_add(&b, ",", 1);
    fields(p, &b);
    buf_add(&b, "}\n", 2);
    bool ok = !b.bad && b.n <= PICKS_FILE && make_folders(p->card);
    int fd = ok ? open(part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644) : -1;
    ok = fd >= 0;
    for (size_t at = 0; ok && at < b.n;) {
        ssize_t k = write(fd, b.p + at, b.n - at);
        if (k < 0 && errno == EINTR)
            continue;
        ok = k > 0;
        at += k > 0 ? (size_t)k : 0;
    }
    ok = ok && !fsync(fd);
    if (fd >= 0)
        ok = !close(fd) && ok;
    ok = ok && !rename(part, path);
    if (!ok && fd >= 0)
        unlink(part);
    buf_free(&b);
    if (ok) {
        snprintf(p->written, sizeof(p->written), "%s", when);
        p->file = true;
        sent(p);
    }
    return ok;
}

int picks_after_sync(const char *card, const char *player) {
    char library[96], written[72];
    if (!good_id(player) || !read_file(card, player, library, sizeof(library), written, sizeof(written), NULL, NULL))
        return PICKS_NONE;
    Card c = read_card(card, player, NULL);
    if (!c.read || strcmp(c.taken, written))
        return PICKS_LEFT;
    delete_file(card, player);
    return PICKS_TAKEN;
}
