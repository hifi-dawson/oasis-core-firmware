/* The last sync, however it was done (D462): see last_sync.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "last_sync.h"

#include "json_pieces.h"
#include "ws_json.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define RECORD ".oasis-sync/sync.json"
#define PREVIOUS ".oasis-sync/sync-previous.json"
#define CARD_ID 200
#define KEPT_MOST 65536    /* bytes of the player's own file */
#define NEAR (10 * 60)     /* two clocks, and what the player does after the computer has written its time */
#define QUARTER (15 * 60)  /* what time zones differ by */
#define ZONES (14 * 3600)
#define HOW_FIRST LAST_SYNC_WIFI /* owed: the first this card ever had, made while it was lent, so by cable for sure */

/* A record's file, known again without being read. */
typedef struct {
    long long size, modified;
    bool before; /* sync-previous.json, with no sync.json */
} Sign;
typedef struct {
    char card[CARD_ID + 1], computer[LAST_SYNC_NAME];
    Sign sign;
    int how;
    long long at; /* when it was marked, by this player's clock */
} Mark;
typedef struct {
    bool there;
    char card[CARD_ID + 1];
    LastSyncOther is;
    long long over;  /* when the Wi-Fi sync it is newer than ended, 0 with none */
    long long order; /* what it is compared with others by: its end, else its file's date */
} Other;
typedef struct {
    Mark marks[LAST_SYNC_CARDS];
    int n;
    Other other;
    bool owed; /* a record not read yet, and how it came */
    Sign owed_sign;
    int owed_how;
    bool none; /* the card in the player had no record at the last look */
    char began[LAST_SYNC_NAME];
    long long began_at;
} Known;

LastSyncAsk oasis_last_sync;

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static char path_kept[PATH_MAX];
static Known known;
static bool unread;

/* ---- What is kept ---- */

static void int_put(JW *w, const char *key, long long v) {
    jw_key(w, key);
    jw_int(w, v);
}
static void text_put(JW *w, const char *key, const char *v) {
    jw_key(w, key);
    jw_str(w, v);
}
static void sign_put(JW *w, const Sign *s) {
    int_put(w, "size", s->size);
    int_put(w, "modified", s->modified);
    jw_key(w, "before");
    jw_bool(w, s->before);
}
static void save_locked(void) {
    Buf b = {0};
    JW w = {.b = &b};
    jw_begin(&w, '{');
    jw_key(&w, "marks");
    jw_begin(&w, '[');
    for (int i = 0; i < known.n; i++) {
        const Mark *m = &known.marks[i];
        jw_begin(&w, '{');
        text_put(&w, "card", m->card);
        text_put(&w, "computer", m->computer);
        sign_put(&w, &m->sign);
        int_put(&w, "how", m->how);
        int_put(&w, "at", m->at);
        jw_end(&w, '}');
    }
    jw_end(&w, ']');
    if (known.other.there) {
        const Other *o = &known.other;
        jw_key(&w, "other");
        jw_begin(&w, '{');
        text_put(&w, "card", o->card);
        text_put(&w, "computer", o->is.computer);
        int_put(&w, "state", o->is.state);
        int_put(&w, "how", o->is.how);
        int_put(&w, "ended", o->is.ended);
        int_put(&w, "over", o->over);
        int_put(&w, "order", o->order);
        jw_end(&w, '}');
    }
    if (known.owed) {
        jw_key(&w, "owed");
        jw_begin(&w, '{');
        sign_put(&w, &known.owed_sign);
        int_put(&w, "how", known.owed_how);
        jw_end(&w, '}');
    }
    jw_key(&w, "none");
    jw_bool(&w, known.none);
    if (known.began[0]) {
        text_put(&w, "began", known.began);
        int_put(&w, "beganAt", known.began_at);
    }
    jw_end(&w, '}');
    /* Written beside it, flushed, then renamed: a power cut leaves the old one or the new. */
    char part[PATH_MAX + 8];
    snprintf(part, sizeof(part), "%s.part", path_kept);
    int fd = b.bad || !path_kept[0] ? -1 : open(part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    bool ok = fd >= 0 && write(fd, b.p, b.n) == (ssize_t)b.n && !fsync(fd);
    if (fd >= 0)
        ok = !close(fd) && ok;
    if (!ok || rename(part, path_kept)) {
        printf("OASIS_LAST_SYNC not kept: %s\n", strerror(errno));
        unlink(part);
    }
    buf_free(&b);
}
static bool in(long long v, int most) { return v >= 0 && v <= most; }
static Sign sign_get(const Doc *d, int o) {
    return (Sign){j_long(d, o, "size", -1), j_long(d, o, "modified", 0), j_bool(d, o, "before") == 1};
}
static bool text_get(const Doc *d, int o, const char *key, char *out, size_t size) {
    const char *s = j_str(d, o, key);
    snprintf(out, size, "%s", s ? s : "");
    return s && s[0] && strlen(s) < size;
}
static void load_locked(void) {
    known = (Known){0};
    unread = false;
    FILE *f = fopen(path_kept, "re");
    char *text = f ? malloc(KEPT_MOST) : NULL;
    size_t n = text ? fread(text, 1, KEPT_MOST, f) : 0;
    if (f)
        fclose(f);
    Doc d = {0};
    int r = n && n < KEPT_MOST ? j_parse(&d, text, n) : -1;
    if (r >= 0) {
        int list = j_get(&d, r, "marks");
        for (int p = list >= 0 && d.nodes[list].type == J_ARR ? d.nodes[list].first : -1; p >= 0 && known.n < LAST_SYNC_CARDS; p = d.nodes[p].next) {
            Mark m = {0};
            if (d.nodes[p].type != J_OBJ || !text_get(&d, p, "card", m.card, sizeof(m.card)))
                continue;
            text_get(&d, p, "computer", m.computer, sizeof(m.computer));
            m.sign = sign_get(&d, p);
            m.how = (int)j_long(&d, p, "how", 0);
            m.at = j_long(&d, p, "at", 0);
            if (in(m.how, LAST_SYNC_READER))
                known.marks[known.n++] = m;
        }
        int o = j_get(&d, r, "other");
        if (o >= 0 && d.nodes[o].type == J_OBJ) {
            Other t = {.there = text_get(&d, o, "card", t.card, sizeof(t.card))};
            text_get(&d, o, "card", t.card, sizeof(t.card));
            text_get(&d, o, "computer", t.is.computer, sizeof(t.is.computer));
            long long state = j_long(&d, o, "state", -1), how = j_long(&d, o, "how", -1);
            t.is.ended = j_long(&d, o, "ended", 0);
            t.over = j_long(&d, o, "over", 0);
            t.order = j_long(&d, o, "order", 0);
            t.is.state = (int)state;
            t.is.how = (int)how;
            if (t.there && in(state, LAST_SYNC_UNFINISHED) && in(how, LAST_SYNC_READER))
                known.other = t;
        }
        o = j_get(&d, r, "owed");
        if (o >= 0 && d.nodes[o].type == J_OBJ) {
            long long how = j_long(&d, o, "how", -1);
            known.owed_sign = sign_get(&d, o);
            known.owed_how = (int)how;
            known.owed = in(how, LAST_SYNC_READER);
        }
        known.none = j_bool(&d, r, "none") == 1;
        text_get(&d, r, "began", known.began, sizeof(known.began));
        known.began_at = j_long(&d, r, "beganAt", 0);
    }
    j_free(&d);
    free(text);
}
void last_sync_open(const char *file) {
    pthread_mutex_lock(&mu);
    snprintf(path_kept, sizeof(path_kept), "%s", file);
    load_locked();
    pthread_mutex_unlock(&mu);
}

/* ---- The card's record ---- */

static FILE *record_open(const char *card, const char *name, Sign *sign) {
    char path[PATH_MAX];
    struct stat st;
    if (snprintf(path, sizeof(path), "%s/%s", card, name) >= (int)sizeof(path))
        return NULL;
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        return NULL;
    FILE *f = !fstat(fd, &st) && S_ISREG(st.st_mode) ? fdopen(fd, "r") : NULL;
    if (!f) {
        close(fd);
        return NULL;
    }
    setvbuf(f, NULL, _IOFBF, 65536);
    *sign = (Sign){st.st_size, st.st_mtime, !strcmp(name, PREVIOUS)};
    return f;
}
/* Its file, or the one before's where it has none; false with neither. */
static bool record_sign(const char *card, Sign *out) {
    const char *const NAMES[] = {RECORD, PREVIOUS};
    for (int i = 0; i < 2; i++) {
        char path[PATH_MAX];
        struct stat st;
        if (snprintf(path, sizeof(path), "%s/%s", card, NAMES[i]) < (int)sizeof(path) && !lstat(path, &st)) {
            *out = (Sign){st.st_size, st.st_mtime, i == 1};
            return true;
        }
    }
    return false;
}
/* A FAT card's dates are the clock's on the wall: with the player's time zone changed, every one moves by it. */
static bool same_file(const Sign *a, const Sign *b) {
    long long by = llabs(a->modified - b->modified);
    return a->size == b->size && a->before == b->before && by <= ZONES && by % QUARTER == 0;
}
typedef struct {
    char card[CARD_ID + 1], computer[LAST_SYNC_NAME];
    long long synced;
    int state;
    bool blank; /* as a computer sets one up after a format: nothing synced yet */
} Record;

static long long time_of(const char *s) {
    int y, mo, d, h, mi, se, n = 0, oh = 0, om = 0;
    if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d%n", &y, &mo, &d, &h, &mi, &se, &n) != 6 || y < 1970 || y > 9999)
        return 0;
    s += n;
    if (*s == '.')
        for (s++; *s >= '0' && *s <= '9'; s++)
            ;
    int sign = *s == '-' ? -1 : *s == '+' ? 1 : 0;
    if (sign ? sscanf(s + 1, "%2d:%2d", &oh, &om) != 2 : strcmp(s, "Z") != 0)
        return 0;
    struct tm tm = {.tm_year = y - 1900, .tm_mon = mo - 1, .tm_mday = d, .tm_hour = h, .tm_min = mi, .tm_sec = se};
    time_t t = timegm(&tm);
    return t > 0 ? (long long)t - sign * (oh * 3600 + om * 60) : 0;
}
/* A computer's name as it may be shown: no control characters, and cut between letters. */
static void name_of(char *out, size_t size, const char *from) {
    size_t n = 0;
    for (; *from && n + 1 < size; from++)
        if ((unsigned char)*from >= 0x20 && *from != 0x7f)
            out[n++] = *from;
    if (*from)
        while (n && ((unsigned char)*from & 0xC0) == 0x80)
            from = &out[--n];
    out[n] = 0;
}
/* Reads f to its end, or as far as its cardID. */
static bool record_read(FILE *f, Record *r, bool card_only) {
    S s;
    char key[64], name[1024], synced[72] = "";
    bool first = true, going = false, changed = false;
    int copying = -1, files = 0;
    *r = (Record){0};
    if (!s_begin(&s, f) || !s_is(&s, '{'))
        return false;
    while (s_key(&s, &first, key, sizeof(key))) {
        bool each = true;
        s_space(&s);
        if (!strcmp(key, "cardID")) {
            s_text(&s, r->card, sizeof(r->card));
            if (card_only)
                return r->card[0] != 0;
        } else if (!strcmp(key, "synced"))
            s_text(&s, synced, sizeof(synced));
        else if (!strcmp(key, "inProgress"))
            going = s_bool(&s, false);
        else if (!strcmp(key, "library") && s.c == '{') {
            s_take(&s);
            while (s_key(&s, &each, key, sizeof(key)))
                if (!strcmp(key, "computer")) {
                    s_text(&s, name, sizeof(name));
                    name_of(r->computer, sizeof(r->computer), name);
                } else
                    s_skip(&s);
        } else if ((!strcmp(key, "files") || !strcmp(key, "copying")) && s.c == '[') {
            int n = 0;
            bool is_files = key[0] == 'f';
            s_take(&s);
            while (s_value(&s, &each) && s_skip(&s))
                n++;
            *(is_files ? &files : &copying) = n;
        } else {
            changed |= !strcmp(key, "changed") && s.c == '[';
            s_skip(&s);
        }
    }
    if (!s_end(&s) || !r->card[0])
        return false;
    r->synced = time_of(synced);
    r->state = !going ? LAST_SYNC_FINISHED : copying == 0 ? LAST_SYNC_STOPPED : LAST_SYNC_UNFINISHED;
    r->blank = !going && !changed && !files;
    return true;
}

/* ---- Whose it was ---- */

static Mark *mark_of(Known *k, const char *card) {
    for (int i = 0; i < k->n; i++)
        if (!strcmp(k->marks[i].card, card))
            return &k->marks[i];
    return NULL;
}
static void mark_locked(const Mark *m) {
    Mark *at = mark_of(&known, m->card);
    if (!at && known.n < LAST_SYNC_CARDS)
        at = &known.marks[known.n++];
    if (!at) { /* the oldest goes */
        at = known.marks;
        for (int i = 1; i < known.n; i++)
            if (known.marks[i].at < at->at)
                at = &known.marks[i];
    }
    *at = *m;
}
static bool newer_locked(const LastSyncWifi *w) { return known.other.there && known.other.over == (w ? w->ended : 0); }

bool last_sync_look(const char *card, bool returned) {
    Sign now;
    bool there = record_sign(card, &now), had_none, owed = false;
    pthread_mutex_lock(&mu);
    unread = false;
    had_none = known.none;
    known.none = !there;
    if (there) {
        bool is_known = false;
        for (int i = 0; i < known.n && !is_known; i++)
            if (same_file(&known.marks[i].sign, &now)) {
                known.marks[i].sign = now;
                is_known = true;
            }
        if (!is_known && !(known.owed && same_file(&known.owed_sign, &now))) /* else how it came was seen at an earlier start */
            known.owed_how = !returned ? LAST_SYNC_READER : had_none ? HOW_FIRST : LAST_SYNC_CABLE;
        known.owed_sign = now;
        known.owed = owed = !is_known;
    } else
        known.owed = false;
    save_locked();
    pthread_mutex_unlock(&mu);
    return owed;
}
void last_sync_read(const char *card, const LastSyncWifi *w, long long now) {
    Sign sign = {0}, prior_sign;
    Record r = {0}, prior;
    pthread_mutex_lock(&mu);
    Sign owed = known.owed_sign;
    int how_came = known.owed_how;
    Known *as_was = known.owed ? malloc(sizeof(*as_was)) : NULL; /* a Wi-Fi sync may mark the card while this reads */
    if (as_was)
        *as_was = known;
    pthread_mutex_unlock(&mu);
    if (!as_was)
        return;
    FILE *f = record_open(card, RECORD, &sign);
    bool ok = f && record_read(f, &r, false), had = f != NULL;
    if (f)
        fclose(f);
    if (!ok && (had || owed.before) && (f = record_open(card, PREVIOUS, &prior_sign))) {
        /* The card went away as its record was written: the one before is there still (README.md, "A card that goes away"). */
        if (record_read(f, &prior, false)) {
            r = prior;
            r.state = LAST_SYNC_UNFINISHED;
            r.blank = false;
            ok = true;
        }
        fclose(f);
        if (!had)
            sign = prior_sign;
    }
    pthread_mutex_lock(&mu);
    if (ok && !same_file(&sign, &owed))
        goto out; /* another by now: a Wi-Fi sync's, which marks its own */
    bool still = known.owed && same_file(&known.owed_sign, &owed);
    if (!ok) {
        unread = still;
        printf("OASIS_LAST_SYNC the card's record doesn't read\n");
        goto out;
    }
    const Mark *m = mark_of(as_was, r.card);
    long long ended = r.state == LAST_SYNC_UNFINISHED ? 0 : r.synced, order = ended ? ended : sign.modified;
    bool first_for_sure = how_came == HOW_FIRST, surely_newer = false, undone = false;
    int how = first_for_sure ? LAST_SYNC_CABLE : how_came;
    if (!m) {
        if (w && (r.state == LAST_SYNC_UNFINISHED ? !w->finished : r.synced >= w->started - NEAR && r.synced <= w->ended + NEAR))
            how = LAST_SYNC_WIFI; /* that sync's, from before anything was marked */
        else if (!first_for_sure)
            how = LAST_SYNC_UNKNOWN;
    } else {
        /* An Undo on the computer puts the record from before that Wi-Fi sync back. */
        undone = m->how == LAST_SYNC_WIFI && ended && ended < m->at - NEAR && !strcmp(m->computer, r.computer);
        surely_newer = w && m->at >= w->started;
        if (undone)
            how = LAST_SYNC_WIFI;
    }
    if (still) {
        Mark is = {.sign = sign, .how = how, .at = undone ? m->at : now};
        snprintf(is.card, sizeof(is.card), "%s", r.card);
        snprintf(is.computer, sizeof(is.computer), "%s", r.computer);
        mark_locked(&is);
        known.owed = false;
    }
    if (how != LAST_SYNC_WIFI && !r.blank && (!w || surely_newer || order > w->ended)) {
        bool kept = newer_locked(w);
        if (!kept || !strcmp(known.other.card, r.card) || order >= known.other.order) {
            known.other = (Other){.there = true, .is = {.state = r.state, .how = how, .ended = ended}, .over = w ? w->ended : 0, .order = order};
            snprintf(known.other.card, sizeof(known.other.card), "%s", r.card);
            snprintf(known.other.is.computer, sizeof(known.other.is.computer), "%s", r.computer);
        }
    }
    printf("OASIS_LAST_SYNC the card's record read: state %d, how %d%s\n", r.state, how, r.blank ? ", none yet" : "");
    save_locked();
out:
    pthread_mutex_unlock(&mu);
    free(as_was);
}
bool last_sync_other(const LastSyncWifi *w, LastSyncOther *out) {
    pthread_mutex_lock(&mu);
    bool is = newer_locked(w);
    if (is)
        *out = known.other.is;
    pthread_mutex_unlock(&mu);
    return is;
}
bool last_sync_unread(void) {
    pthread_mutex_lock(&mu);
    bool is = unread;
    pthread_mutex_unlock(&mu);
    return is;
}

/* ---- Over Wi-Fi ---- */

void last_sync_wifi_began(const char *computer, long long now) {
    pthread_mutex_lock(&mu);
    name_of(known.began, sizeof(known.began), computer && computer[0] ? computer : "?");
    known.began_at = now;
    save_locked();
    pthread_mutex_unlock(&mu);
}
void last_sync_wifi_over(void) {
    pthread_mutex_lock(&mu);
    if (known.began[0]) {
        known.began[0] = 0;
        save_locked();
    }
    pthread_mutex_unlock(&mu);
}
void last_sync_wifi_left(const char *card, const char *computer, long long now) {
    Record r = {0};
    Mark m = {.how = LAST_SYNC_WIFI, .at = now};
    FILE *f = record_open(card, RECORD, &m.sign);
    bool ok = f && record_read(f, &r, true); /* no more of it than its cardID */
    if (f)
        fclose(f);
    pthread_mutex_lock(&mu);
    if (ok) {
        snprintf(m.card, sizeof(m.card), "%s", r.card);
        name_of(m.computer, sizeof(m.computer), computer);
        mark_locked(&m);
    } else
        known.n = 0; /* taken out during the sync: no mark from before may speak for what it left */
    known.owed = known.none = unread = false;
    save_locked();
    pthread_mutex_unlock(&mu);
}
bool last_sync_cut_off(char *computer, size_t size, long long *at) {
    pthread_mutex_lock(&mu);
    bool was = known.began[0] != 0;
    if (was) {
        snprintf(computer, size, "%s", known.began);
        *at = known.began_at;
        known.began[0] = 0;
        known.n = 0; /* it left no mark */
        save_locked();
    }
    pthread_mutex_unlock(&mu);
    return was;
}
