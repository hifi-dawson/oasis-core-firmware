/* A computer's shared library, for picking its music on the player (D327): see shared_library.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "shared_library.h"

#include "shared_find.h"
#include "shared_link.h"

#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define QUEUE 8          /* pages of rows asked for and not yet read: the last looked at first */
#define SEARCH_EACH 30   /* of each kind a search finds */
#define COLLECT_PAGE 200 /* browse's most */
#define PING_MS 45000    /* SHARING.md: at least once a minute */
#define TICK_MS 200
#define STACK (512 * 1024)

typedef struct {
    int type, count, duration;
    char *id, *title, *subtitle; /* one block, id's */
} Row;
typedef struct {
    unsigned token; /* 0: free */
    int kind, total, error;
    char *of;
    char title[200], why[240];
    unsigned used;
} View;
typedef struct {
    unsigned view; /* 0: free */
    int page, n;
    Row *rows;
    unsigned used;
} Page;

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static pthread_once_t cv_once = PTHREAD_ONCE_INIT;
static bool loaded, started, quit;
static pthread_t thread;
static volatile bool stop; /* what the thread is waiting for is not wanted any more */
static char home[PATH_MAX], find_interface[32];
static uint16_t find_port;
static SlMe me;
static SlLibrary libs[SL_LIBRARIES];
static int lib_count;
static SharedState state;

static bool want_find, want_info, want_collect, want_estimate, want_pair;
static char pair_id[64], pair_host[64];
static int pair_port;
static char want_open[64]; /* "" : none */
static unsigned open_seq;  /* moves with every open and leave */

static View views[SHARED_VIEWS];
static Page pages[SHARED_PAGES];
static unsigned next_token = 1, tick;
static struct {
    unsigned view;
    int page;
} queue[QUEUE];
static int queued;

static int collect_kind, collect_max;
static char *collect_of;
static char *collected;
static int collected_count;
static bool collected_ready;
static char collected_why[240];
static unsigned collect_seq;

static char estimate_card[96];
static char *estimate_changes;
static size_t estimate_n;
static unsigned estimate_seq;

static void make_cv(void) {
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&cv, &a);
    pthread_condattr_destroy(&a);
}
static long long now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static void changed(void) { state.serial++; }

/* ---- Views and pages, under mu ---- */

static void page_free(Page *p) {
    for (int i = 0; i < p->n; i++)
        free(p->rows[i].id);
    free(p->rows);
    *p = (Page){0};
}
static View *view_of(unsigned token) {
    for (int i = 0; token && i < SHARED_VIEWS; i++)
        if (views[i].token == token)
            return &views[i];
    return NULL;
}
static void view_free(View *v) {
    for (int i = 0; i < SHARED_PAGES; i++)
        if (pages[i].view == v->token)
            page_free(&pages[i]);
    for (int i = 0; i < queued;)
        if (queue[i].view == v->token)
            memmove(&queue[i], &queue[i + 1], sizeof(queue[0]) * (size_t)(--queued - i));
        else
            i++;
    free(v->of);
    *v = (View){0};
}
static void views_clear(void) {
    for (int i = 0; i < SHARED_VIEWS; i++)
        if (views[i].token)
            view_free(&views[i]);
    state.rows++;
}
/* The library changed: what was read may not be so. How many rows each view had stays until it is read again, so a list on the
 * screen keeps its place. */
static void rows_stale(void) {
    for (int i = 0; i < SHARED_PAGES; i++)
        page_free(&pages[i]);
    for (int i = 0; i < SHARED_VIEWS; i++) {
        views[i].error = 0;
        if (!views[i].total) /* nothing is drawn of it to ask again */
            views[i].total = -1;
    }
    queued = 0;
    state.rows++;
}
static Page *page_of(unsigned view, int page) {
    for (int i = 0; i < SHARED_PAGES; i++)
        if (pages[i].view == view && pages[i].page == page && pages[i].rows)
            return &pages[i];
    return NULL;
}
static void ask_for(unsigned view, int page) {
    for (int i = 0; i < queued; i++)
        if (queue[i].view == view && queue[i].page == page)
            return;
    if (queued == QUEUE)
        memmove(&queue[0], &queue[1], sizeof(queue[0]) * (size_t)(--queued));
    queue[queued].view = view;
    queue[queued++].page = page;
    pthread_cond_signal(&cv);
}

unsigned shared_view(int kind, const char *of) {
    if (!of)
        of = "";
    pthread_mutex_lock(&mu);
    View *v = NULL, *old = &views[0];
    for (int i = 0; i < SHARED_VIEWS && !v; i++) {
        if (views[i].token && views[i].kind == kind && !strcmp(views[i].of, of))
            v = &views[i];
        else if (!views[i].token || (old->token && views[i].used < old->used))
            old = &views[i];
    }
    if (!v) {
        char *copy = strdup(of);
        if (copy) {
            if (old->token)
                view_free(old);
            v = old;
            *v = (View){.token = next_token++, .kind = kind, .total = -1, .of = copy};
            if (!next_token)
                next_token = 1;
        }
    }
    unsigned token = 0;
    if (v) {
        v->used = ++tick;
        token = v->token;
        if (v->total < 0 && !v->error)
            ask_for(token, 0);
    }
    pthread_mutex_unlock(&mu);
    return token;
}
int shared_total(unsigned token, char *title, size_t title_size, char *why, size_t why_size) {
    int total = -1;
    pthread_mutex_lock(&mu);
    View *v = view_of(token);
    if (title && title_size)
        snprintf(title, title_size, "%s", v ? v->title : "");
    if (why && why_size)
        snprintf(why, why_size, "%s", v && v->error ? v->why : "");
    if (v) {
        v->used = ++tick;
        total = v->error ? -2 : v->total;
        if (!v->error && v->total < 0)
            ask_for(token, 0);
    }
    pthread_mutex_unlock(&mu);
    return total;
}
bool shared_row(unsigned token, int index, SharedRow *out) {
    bool got = false;
    pthread_mutex_lock(&mu);
    View *v = view_of(token);
    if (v && index >= 0 && (v->total < 0 || index < v->total) && !v->error) {
        int page = v->kind == SHARED_SEARCH ? 0 : index / SHARED_PAGE, at = v->kind == SHARED_SEARCH ? index : index % SHARED_PAGE;
        Page *p = page_of(token, page);
        v->used = ++tick;
        if (!p)
            ask_for(token, page);
        else if (at < p->n) {
            const Row *r = &p->rows[at];
            p->used = ++tick;
            out->type = r->type;
            out->count = r->count;
            out->duration = r->duration;
            snprintf(out->id, sizeof(out->id), "%s", r->id);
            snprintf(out->title, sizeof(out->title), "%s", r->title);
            snprintf(out->subtitle, sizeof(out->subtitle), "%s", r->subtitle);
            got = true;
        }
    }
    pthread_mutex_unlock(&mu);
    return got;
}
void shared_again(unsigned token) {
    pthread_mutex_lock(&mu);
    View *v = view_of(token);
    if (v && v->error) {
        v->error = 0;
        ask_for(token, 0);
        state.rows++;
    }
    pthread_mutex_unlock(&mu);
}

/* ---- Rows read, on the thread ---- */

static size_t cut_at(const char *s, size_t most) {
    size_t n = s ? strlen(s) : 0;
    if (n > most) {
        n = most;
        while (n && ((unsigned char)s[n] & 0xC0) == 0x80)
            n--;
    }
    return n;
}
static bool row_read(const Doc *d, int item, Row *r) {
    static const struct {
        const char *word;
        int type;
    } TYPES[] = {{"place", ROW_PLACE}, {"album", ROW_ALBUM}, {"artist", ROW_ARTIST}, {"genre", ROW_GENRE},
                 {"playlist", ROW_PLAYLIST}, {"track", ROW_TRACK}, {"book", ROW_BOOK}, {"show", ROW_SHOW}};
    *r = (Row){.count = -1, .duration = -1};
    if (d->nodes[item].type != J_OBJ)
        return false;
    const char *type = j_str(d, item, "type"), *id = j_str(d, item, "id"), *title = j_str(d, item, "title"), *sub = j_str(d, item, "subtitle");
    for (size_t i = 0; type && i < sizeof(TYPES) / sizeof(TYPES[0]); i++)
        if (!strcmp(type, TYPES[i].word))
            r->type = TYPES[i].type;
    size_t in = id && strlen(id) < SHARED_ID ? strlen(id) : 0, tn = cut_at(title, 199), sn = cut_at(sub, 199);
    r->id = malloc(in + tn + sn + 3);
    if (!r->id)
        return false;
    memcpy(r->id, id ? id : "", in);
    r->id[in] = 0;
    r->title = r->id + in + 1;
    memcpy(r->title, title ? title : "", tn);
    r->title[tn] = 0;
    r->subtitle = r->title + tn + 1;
    memcpy(r->subtitle, sub ? sub : "", sn);
    r->subtitle[sn] = 0;
    for (char *p = r->title; p < r->subtitle + sn; p++)
        if ((unsigned char)*p < 0x20 && *p)
            *p = ' ';
    long long v = j_long(d, item, "count", -1);
    r->count = v >= 0 && v < INT_MAX ? (int)v : -1;
    v = j_long(d, item, "duration", -1);
    r->duration = v >= 0 && v < INT_MAX ? (int)v : -1;
    return true;
}
/* The items of a list read into rows, at most most. */
static int rows_read(const Doc *d, int list, Row *rows, int n, int most) {
    for (int i = list >= 0 && d->nodes[list].type == J_ARR ? d->nodes[list].first : -1; i >= 0 && n < most; i = d->nodes[i].next)
        if (row_read(d, i, &rows[n]))
            n++;
    return n;
}
static const char *const VIEW_WORDS[] = {"home", "albums", "artists", "genres", "playlists", "books", "podcasts", "album",
                                         "artist", "genre", "playlist", "book", "show", "search"};

static int ask_rows(SlLink *l, int kind, const char *of, int start, int count, Doc *d, int *root, char *why, size_t size) {
    JW *w = sl_begin(l, kind == SHARED_SEARCH ? "search" : "browse");
    if (kind == SHARED_SEARCH) {
        jw_key(w, "q");
        jw_str(w, of);
        jw_key(w, "count");
        jw_int(w, SEARCH_EACH);
    } else {
        jw_key(w, "view");
        jw_str(w, VIEW_WORDS[kind]);
        if (kind >= SHARED_ALBUM) {
            jw_key(w, "of");
            jw_str(w, of);
        }
        jw_key(w, "start");
        jw_int(w, start);
        jw_key(w, "count");
        jw_int(w, count);
    }
    return sl_ask(l, d, root, NULL, NULL, why, size);
}

/* One page of a view, put where it is kept. Under nothing as it waits. */
static int read_page(SlLink *l, unsigned token, int page) {
    pthread_mutex_lock(&mu);
    View *v = view_of(token);
    int kind = v ? v->kind : 0;
    char *of = v ? strdup(v->of) : NULL;
    pthread_mutex_unlock(&mu);
    if (!of)
        return SL_OK;
    Doc d;
    int root, n = 0, total = 0, most = kind == SHARED_SEARCH ? 4 * SEARCH_EACH : SHARED_PAGE;
    char why[240] = "", title[200] = "";
    int r = ask_rows(l, kind, of, page * SHARED_PAGE, SHARED_PAGE, &d, &root, why, sizeof(why));
    free(of);
    Row *rows = NULL;
    if (!r) {
        rows = calloc((size_t)most, sizeof(Row));
        if (!rows) {
            r = SL_FAILED;
            snprintf(why, sizeof(why), "%s", "There isn't room to show it");
        } else if (kind == SHARED_SEARCH) {
            static const char *const LISTS[] = {"artists", "albums", "playlists", "tracks"};
            for (int i = 0; i < 4; i++)
                n = rows_read(&d, j_get(&d, root, LISTS[i]), rows, n, most);
            total = n;
        } else {
            n = rows_read(&d, j_get(&d, root, "items"), rows, 0, most);
            long long t = j_long(&d, root, "total", n);
            total = t < 0 ? 0 : t > 1000000 ? 1000000 : (int)t;
            if (total < page * SHARED_PAGE + n)
                total = page * SHARED_PAGE + n;
            const char *said = j_str(&d, root, "title");
            size_t k = cut_at(said, sizeof(title) - 1);
            memcpy(title, said ? said : "", k);
            title[k] = 0;
        }
        j_free(&d);
    }
    pthread_mutex_lock(&mu);
    v = view_of(token);
    if (v && !r && rows) {
        Page *at = page_of(token, page);
        if (!at) { /* the one looked at longest ago makes room */
            at = &pages[0];
            for (int i = 0; i < SHARED_PAGES; i++)
                if (!pages[i].rows) {
                    at = &pages[i];
                    break;
                } else if (pages[i].used < at->used)
                    at = &pages[i];
        }
        page_free(at);
        *at = (Page){.view = token, .page = page, .n = n, .rows = rows, .used = ++tick};
        rows = NULL;
        n = 0;
        v->total = total;
        snprintf(v->title, sizeof(v->title), "%s", title);
        state.rows++;
    } else if (v && (r == SL_MISSING || r == SL_REFUSED || r == SL_FAILED)) {
        v->error = r;
        snprintf(v->why, sizeof(v->why), "%s", why);
        state.rows++;
    }
    pthread_mutex_unlock(&mu);
    for (int i = 0; i < n; i++)
        free(rows[i].id);
    free(rows);
    return r;
}
/* Every track's ID of a view. */
static int read_all(SlLink *l, int kind, const char *of, int max, Buf *out, int *count, char *why, size_t size) {
    *count = 0;
    for (int start = 0;;) {
        Doc d;
        int root, r = ask_rows(l, kind, of, start, COLLECT_PAGE, &d, &root, why, size);
        if (r)
            return r;
        int list = j_get(&d, root, "items"), n = 0;
        long long total = j_long(&d, root, "total", 0);
        bool full = false;
        for (int i = list >= 0 && d.nodes[list].type == J_ARR ? d.nodes[list].first : -1; i >= 0; i = d.nodes[i].next) {
            const char *type = j_str(&d, i, "type"), *id = j_str(&d, i, "id");
            n++;
            if (!type || strcmp(type, "track") || !id || !id[0] || strlen(id) >= SHARED_ID)
                continue;
            if (*count >= max) {
                full = true;
                break;
            }
            buf_add(out, id, strlen(id) + 1);
            ++*count;
        }
        j_free(&d);
        if (full || out->bad) {
            snprintf(why, size, "%s", "There are too many to pick at once");
            return SL_FAILED;
        }
        start += n;
        if (!n || start >= total)
            return SL_OK;
    }
}

/* ---- The thread ---- */

static void on_code(void *user, const char *six, const char *library) {
    (void)user;
    pthread_mutex_lock(&mu);
    state.pairing = SHARED_PAIR_CODE;
    snprintf(state.pair_code, sizeof(state.pair_code), "%s", six);
    snprintf(state.pair_name, sizeof(state.pair_name), "%s", library);
    changed();
    pthread_mutex_unlock(&mu);
}
/* ---- A computer's offer of its library (WIFI.md, "The library, offered") ---- */

/* The record this computer has for this library, or NULL. WIFI.md keeps the last offer "for each computer and
 * library", so both name a record: one computer's offer being ended says nothing about another's. */
static SlOffer *offer_for(SlOffer *offers, int count, const char *computer, const char *library) {
    for (int i = 0; i < count; i++)
        if (!strcmp(offers[i].library, library) && !strcmp(offers[i].computer, computer))
            return &offers[i];
    return NULL;
}

/* A library forgotten before any offer for it came is kept with no computer named: whichever offer arrives first
 * is ended as it comes, and takes this record's place. */
static SlOffer *offer_forgotten_first(SlOffer *offers, int count, const char *library) {
    return offer_for(offers, count, "", library);
}

/* Whether another computer's offer is what this library's pairing rests on. */
static bool offer_rests_elsewhere(SlOffer *offers, int count, const char *computer, const char *library) {
    for (int i = 0; i < count; i++)
        if (!strcmp(offers[i].library, library) && offers[i].rests == SL_RESTS_OFFER && strcmp(offers[i].computer, computer))
            return true;
    return false;
}

/* Keeps what this computer's record for this library should now say. False where there is no room: the offer is
 * then refused rather than made, because dropping a live record would leave a pairing that no Forget of its
 * computer could ever reach -- the one thing this must not leave behind. */
static bool offer_keep(SlOffer *offers, int *count, const SlOffer *one) {
    SlOffer *at = offer_for(offers, *count, one->computer, one->library);
    if (!at && *count < SL_OFFERS)
        at = &offers[(*count)++];
    for (int i = 0; i < *count && !at; i++)
        if (offers[i].rests == SL_RESTS_NONE && !offers[i].computer[0])
            at = &offers[i]; /* only a forgotten-first record, which nothing rests on, makes room */
    if (!at)
        return false;
    *at = *one;
    return true;
}

/* A library paired by code rests on no offer and outlives the sync pairing (WIFI.md, "Ending it"), so every record
 * for it says so, and a forgotten-first record for it is dropped. An ended offer stays ended: "Only an ended offer is
 * refused for good", and that rule comes before "already paired at that key is left as it is", so the digits say what
 * the pairing rests on and nothing about the offer. The computer's own user makes a new offer by turning the switch off
 * and on. (OasisKit's LibraryOfferBook.paired(library:) drops only the forgotten-first mark, as this does; the Mac read
 * the two against each other, 2026-12-03.) */
static void offers_by_code(const char *where, const char *library) {
    SlOffer offers[SL_OFFERS];
    int count = sl_load_offers(where, offers, SL_OFFERS);
    bool wrote = false;
    for (int i = 0; i < count; i++) {
        if (strcmp(offers[i].library, library))
            continue;
        if (!offers[i].computer[0]) {
            memmove(&offers[i], &offers[i + 1], sizeof(offers[0]) * (size_t)(--count - i));
            i--;
            wrote = true;
        } else if (offers[i].rests != SL_RESTS_CODE) {
            offers[i].rests = SL_RESTS_CODE; /* what it rests on, and only that: ended is left as it was */
            wrote = true;
        }
    }
    if (wrote)
        sl_save_offers(where, offers, count);
}

static void do_pair(void) { /* under mu, let go as it waits */
    char host[64], id[64], why[240] = "";
    int port = pair_port;
    snprintf(host, sizeof(host), "%s", pair_host);
    snprintf(id, sizeof(id), "%s", pair_id);
    want_pair = false;
    SfLibrary f;
    if (id[0] && sf_by_id(id, &f)) {
        snprintf(host, sizeof(host), "%s", f.host);
        port = f.port;
    }
    pthread_mutex_unlock(&mu);
    SlLibrary one;
    int r = sl_pair(&me, host, port, on_code, NULL, &stop, &one, why, sizeof(why));
    pthread_mutex_lock(&mu);
    if (!r) {
        SlLibrary *at = NULL;
        for (int i = 0; i < lib_count && !at; i++)
            if (!strcmp(libs[i].id, one.id))
                at = &libs[i];
        if (!at && lib_count < SL_LIBRARIES)
            at = &libs[lib_count++];
        if (!at) { /* full: the one paired longest ago makes room */
            at = &libs[0];
            for (int i = 1; i < lib_count; i++)
                if (libs[i].paired < at->paired)
                    at = &libs[i];
        }
        *at = one;
        sl_save_libraries(home, libs, lib_count);
        /* Paired by code: a person compared the six digits, so it rests on no offer and outlives the sync pairing
         * it may have been made by before (WIFI.md, "Ending it"). */
        offers_by_code(home, one.id);
        snprintf(state.pair_name, sizeof(state.pair_name), "%s", one.name);
    }
    state.pairing = SHARED_PAIR_NONE;
    state.pair_code[0] = 0;
    state.pair_result = r;
    snprintf(state.pair_why, sizeof(state.pair_why), "%s", why);
    state.pair_ended++;
    changed();
    printf("OASIS_SHARED pairing: %s\n", sl_word(r));
}

/* The connection to the library wanted, with its info: under mu, let go as it waits. */
static bool connect_to(SlLink *l, const char *id, unsigned seq) {
    SlLibrary lib = {0};
    for (int i = 0; i < lib_count; i++)
        if (!strcmp(libs[i].id, id))
            lib = libs[i];
    SfLibrary f;
    bool found = sf_by_id(id, &f);
    state.phase = SHARED_CONNECTING;
    changed();
    pthread_mutex_unlock(&mu);
    char why[240] = "";
    SlInfo info = {0};
    int r = SL_UNPAIRED;
    if (lib.id[0]) {
        bool elsewhere = found && (strcmp(f.host, lib.host) || f.port != lib.port);
        r = sl_open(l, &me, &lib, found ? f.host : lib.host, found ? f.port : lib.port, &stop, why, sizeof(why));
        if ((r == SL_UNREACHABLE || r == SL_MISMATCH) && elsewhere) /* the advert may be old: where it was last */
            r = sl_open(l, &me, &lib, lib.host, lib.port, &stop, why, sizeof(why));
        else if (!r && elsewhere) {
            snprintf(lib.host, sizeof(lib.host), "%s", f.host);
            lib.port = f.port;
        } else
            elsewhere = false;
        if (!r)
            r = sl_info(l, &me, &info, why, sizeof(why));
        if (!r)
            sl_watch(l, why, sizeof(why)); /* refused by an older one: its list is as it was when read */
        if (l->fd < 0 && !r)
            r = SL_BROKEN;
        if (r)
            sl_close(l);
        pthread_mutex_lock(&mu);
        for (int i = 0; i < lib_count && !r && elsewhere; i++)
            if (!strcmp(libs[i].id, id)) {
                libs[i] = lib;
                sl_save_libraries(home, libs, lib_count);
            }
    } else
        pthread_mutex_lock(&mu);
    if (seq != open_seq) { /* something else was wanted meanwhile */
        sl_close(l);
        return false;
    }
    state.phase = r ? SHARED_LOST : SHARED_OPEN;
    state.error = r;
    snprintf(state.why, sizeof(state.why), "%s", r == SL_UNPAIRED && !why[0] ? "This player isn't paired with it any more" : why);
    if (r) { /* what waited for it is not coming */
        want_collect = want_estimate = want_info = false;
        if (state.collecting) {
            state.collecting = false;
            collected_ready = true;
            collected_count = -1;
            snprintf(collected_why, sizeof(collected_why), "%s", state.why);
        }
        if (state.estimate == SHARED_EST_ASKED) {
            state.estimate = SHARED_EST_FAILED;
            state.estimate_error = r;
            snprintf(state.estimate_why, sizeof(state.estimate_why), "%s", state.why);
        }
    } else {
        state.info = info;
        if (info.name[0])
            snprintf(state.name, sizeof(state.name), "%s", info.name);
    }
    changed();
    printf("OASIS_SHARED connection: %s%s\n", sl_word(r), r ? "" : info.pick ? ", picks" : ", no picks");
    return !r;
}

static void *worker(void *unused) {
    (void)unused;
    SlLink link = {.fd = -1};
    unsigned link_seq = 0;
    long long said_at = 0, made_at = 0;
    int quick = 0; /* connections lost as soon as they were made, one after another */
    unsigned broke_view = 0;
    int broke_page = 0;
    bool finding = false;
    pthread_mutex_lock(&mu);
    while (!quit) {
        stop = false; /* whatever it stopped is seen in what is wanted now */
        if (want_find != finding) {
            finding = want_find;
            bool on = finding;
            pthread_mutex_unlock(&mu);
            if (on)
                sf_start(find_interface[0] ? find_interface : NULL, find_port);
            else
                sf_stop();
            pthread_mutex_lock(&mu);
            state.finding = finding;
            changed();
            continue;
        }
        if (want_pair) {
            do_pair();
            continue;
        }
        if (link_seq != open_seq) {
            bool was = link.fd >= 0;
            if (was) {
                pthread_mutex_unlock(&mu);
                sl_close(&link);
                pthread_mutex_lock(&mu);
                continue;
            }
            unsigned seq = link_seq = open_seq;
            if (want_open[0]) {
                char id[64];
                snprintf(id, sizeof(id), "%s", want_open);
                quick = 0;
                broke_view = 0;
                if (connect_to(&link, id, seq))
                    said_at = made_at = now_ms();
                continue;
            }
        }
        bool have = link.fd >= 0 && want_open[0];
        int r = SL_OK;
        bool asked = false;
        if (have && link.library_changed) {
            link.library_changed = false;
            rows_stale();
        }
        if (have && queued) { /* rows first: they are what is being looked at */
            unsigned view = queue[queued - 1].view;
            int page = queue[queued - 1].page;
            queued--;
            pthread_mutex_unlock(&mu);
            r = read_page(&link, view, page);
            pthread_mutex_lock(&mu);
            asked = true;
            if (r != SL_OK && link.fd < 0 && link_seq == open_seq && view_of(view)) {
                if (broke_view == view && broke_page == page) { /* twice: it is what can't be read */
                    view_of(view)->error = SL_BROKEN;
                    snprintf(view_of(view)->why, sizeof(view_of(view)->why), "%s", "The computer's answer couldn't be read");
                    state.rows++;
                } else { /* after the connection is made again */
                    broke_view = view;
                    broke_page = page;
                    ask_for(view, page);
                }
            }
        } else if (have && want_info) {
            want_info = false;
            char why[240];
            SlInfo info;
            pthread_mutex_unlock(&mu);
            r = sl_info(&link, &me, &info, why, sizeof(why));
            pthread_mutex_lock(&mu);
            asked = true;
            if (!r && link_seq == open_seq) {
                state.info = info;
                changed();
            }
        } else if (have && want_collect) {
            want_collect = false;
            unsigned seq = collect_seq;
            int kind = collect_kind, max = collect_max, count = 0;
            char *of = strdup(collect_of ? collect_of : ""), why[240] = "";
            Buf b = {0};
            pthread_mutex_unlock(&mu);
            r = of ? read_all(&link, kind, of, max, &b, &count, why, sizeof(why)) : SL_FAILED;
            free(of);
            pthread_mutex_lock(&mu);
            asked = true;
            if (seq == collect_seq) {
                free(collected);
                collected = r ? NULL : (char *)b.p;
                collected_count = r ? -1 : count;
                snprintf(collected_why, sizeof(collected_why), "%s", why);
                collected_ready = true;
                state.collecting = false;
                if (!r)
                    b = (Buf){0};
                changed();
            }
            buf_free(&b);
        } else if (have && want_estimate) {
            want_estimate = false;
            unsigned seq = estimate_seq;
            char card[96], why[240] = "", *changes = estimate_changes;
            size_t n = estimate_n;
            snprintf(card, sizeof(card), "%s", estimate_card);
            estimate_changes = NULL;
            SlEstimate e = {0};
            pthread_mutex_unlock(&mu);
            r = sl_estimate(&link, &me, card, changes ? changes : "", n, &e, why, sizeof(why));
            free(changes);
            pthread_mutex_lock(&mu);
            asked = true;
            if (seq == estimate_seq) {
                state.estimate = r ? SHARED_EST_FAILED : SHARED_EST_GOT;
                state.room = e;
                state.estimate_error = r;
                snprintf(state.estimate_why, sizeof(state.estimate_why), "%s", why);
                changed();
            }
        } else if (have && now_ms() - said_at >= PING_MS) {
            char why[64];
            pthread_mutex_unlock(&mu);
            sl_ping(&link, why, sizeof(why));
            pthread_mutex_lock(&mu);
            asked = true;
        }
        if (asked) {
            said_at = now_ms();
            if (r == SL_OK) /* it is of use: an end after this is a new one */
                quick = 0;
        } else if (have) { /* nothing to ask: an event may have come, or the end */
            pthread_mutex_unlock(&mu);
            sl_idle(&link);
            pthread_mutex_lock(&mu);
        }
        if (have && link.fd < 0 && link_seq == open_seq) { /* it ended: once again, and only then said */
            char id[64];
            snprintf(id, sizeof(id), "%s", want_open);
            quick = now_ms() - made_at < 5000 ? quick + 1 : 0;
            if (quick > 4) {
                state.phase = SHARED_LOST;
                state.error = SL_BROKEN;
                snprintf(state.why, sizeof(state.why), "%s", "The connection to the computer ended");
                state.collecting = false;
                changed();
            } else if (connect_to(&link, id, link_seq)) {
                said_at = made_at = now_ms();
                for (int i = 0; i < SHARED_PAGES; i++) /* what was asked for meanwhile stays asked for */
                    page_free(&pages[i]);
                state.rows++;
            } else if (state.phase == SHARED_LOST)
                queued = 0;
            continue;
        }
        if (asked || quit || want_pair || want_find != finding || link_seq != open_seq)
            continue;
        if (have && !queued && !want_info && !want_collect && !want_estimate) {
            struct timespec t;
            clock_gettime(CLOCK_MONOTONIC, &t);
            t.tv_nsec += TICK_MS * 1000000L;
            t.tv_sec += t.tv_nsec / 1000000000L;
            t.tv_nsec %= 1000000000L;
            pthread_cond_timedwait(&cv, &mu, &t);
        } else if (!have)
            pthread_cond_wait(&cv, &mu);
    }
    pthread_mutex_unlock(&mu);
    sl_close(&link);
    if (finding)
        sf_stop();
    return NULL;
}

/* Under mu. */
static bool ensure_thread(void) {
    if (started || !loaded)
        return started;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, STACK);
    quit = false;
    started = !pthread_create(&thread, &a, worker, NULL);
    pthread_attr_destroy(&a);
    return started;
}

/* ---- What the interface calls ---- */

bool shared_setup(const char *where, const char *name, const char *player_id, const char *interface, uint16_t mdns_port) {
    pthread_once(&cv_once, make_cv);
    pthread_mutex_lock(&mu);
    snprintf(find_interface, sizeof(find_interface), "%s", interface ? interface : "");
    find_port = mdns_port;
    bool ok = loaded;
    if (!loaded) {
        snprintf(home, sizeof(home), "%s", where);
        ok = loaded = sl_load(home, &me, libs, &lib_count, state.problem, sizeof(state.problem));
        state.ready = ok;
        if (!ok)
            printf("OASIS_SHARED can't be set up: %s\n", state.problem);
        else
            state.problem[0] = 0;
        changed();
    }
    if (!started) { /* the thread reads them */
        snprintf(me.name, sizeof(me.name), "%s", name ? name : "");
        snprintf(me.player_id, sizeof(me.player_id), "%s", player_id ? player_id : "");
    }
    pthread_mutex_unlock(&mu);
    return ok;
}
void shared_stop(void) {
    pthread_once(&cv_once, make_cv);
    pthread_mutex_lock(&mu);
    bool was = started;
    quit = true;
    stop = true;
    want_find = want_pair = want_info = want_collect = want_estimate = false;
    want_open[0] = 0;
    open_seq++;
    pthread_cond_signal(&cv);
    pthread_mutex_unlock(&mu);
    if (was)
        pthread_join(thread, NULL);
    pthread_mutex_lock(&mu);
    started = false;
    views_clear();
    free(estimate_changes);
    estimate_changes = NULL;
    free(collected);
    collected = NULL;
    collected_ready = false;
    free(collect_of);
    collect_of = NULL;
    ws_key_free(me.key);
    me = (SlMe){0};
    loaded = false;
    unsigned serial = state.serial + 1, rows = state.rows + 1, ended = state.pair_ended;
    state = (SharedState){.serial = serial, .rows = rows, .pair_ended = ended};
    pthread_mutex_unlock(&mu);
}
void shared_state(SharedState *out) {
    pthread_mutex_lock(&mu);
    *out = state;
    pthread_mutex_unlock(&mu);
}
void shared_find(bool on) {
    pthread_mutex_lock(&mu);
    if (want_find != on && (!on || ensure_thread())) {
        want_find = on;
        pthread_cond_signal(&cv);
    }
    pthread_mutex_unlock(&mu);
}
int shared_libraries(SharedLibrary *out, int max) {
    SfLibrary found[SF_LIBRARIES];
    int n = 0, f = sf_list(found, SF_LIBRARIES);
    bool taken[SF_LIBRARIES] = {0};
    pthread_mutex_lock(&mu);
    for (int i = 0; i < lib_count && n < max; i++) {
        SharedLibrary *o = &out[n++];
        *o = (SharedLibrary){.port = libs[i].port, .tracks = -1, .paired = true, .when = libs[i].paired};
        snprintf(o->id, sizeof(o->id), "%s", libs[i].id);
        snprintf(o->name, sizeof(o->name), "%s", libs[i].name);
        snprintf(o->app, sizeof(o->app), "%s", libs[i].app);
        snprintf(o->host, sizeof(o->host), "%s", libs[i].host);
        for (int k = 0; k < f; k++)
            if (!strcmp(found[k].id, libs[i].id)) {
                taken[k] = o->here = true;
                o->tracks = found[k].tracks;
                snprintf(o->name, sizeof(o->name), "%s", found[k].name);
                snprintf(o->edition, sizeof(o->edition), "%s", found[k].edition);
            }
    }
    pthread_mutex_unlock(&mu);
    for (int k = 0; k < f && n < max; k++) {
        if (taken[k])
            continue;
        SharedLibrary *o = &out[n++];
        *o = (SharedLibrary){.port = found[k].port, .tracks = found[k].tracks, .here = true};
        snprintf(o->id, sizeof(o->id), "%s", found[k].id);
        snprintf(o->name, sizeof(o->name), "%s", found[k].name);
        snprintf(o->app, sizeof(o->app), "%s", found[k].app);
        snprintf(o->edition, sizeof(o->edition), "%s", found[k].edition);
        snprintf(o->host, sizeof(o->host), "%s", found[k].host);
    }
    return n;
}
/* Under mu. */
static void pair_start(const char *name) {
    if (!ensure_thread() || state.pairing != SHARED_PAIR_NONE)
        return;
    want_pair = true;
    state.pairing = SHARED_PAIR_ASKING;
    snprintf(state.pair_name, sizeof(state.pair_name), "%s", name);
    state.pair_code[0] = 0;
    changed();
    pthread_cond_signal(&cv);
}
void shared_pair_found(const char *id) {
    SfLibrary f = {0};
    SharedLibrary one = {0};
    bool got = sf_by_id(id, &f);
    if (!got) { /* a paired one not found now: paired again where it was */
        static SharedLibrary list[SHARED_FOUND];
        int n = shared_libraries(list, SHARED_FOUND);
        for (int i = 0; i < n; i++)
            if (!strcmp(list[i].id, id))
                one = list[i];
        if (!one.id[0])
            return;
    }
    pthread_mutex_lock(&mu);
    if (state.pairing == SHARED_PAIR_NONE) {
        snprintf(pair_id, sizeof(pair_id), "%s", id);
        snprintf(pair_host, sizeof(pair_host), "%s", got ? f.host : one.host);
        pair_port = got ? f.port : one.port;
        pair_start(got ? f.name : one.name);
    }
    pthread_mutex_unlock(&mu);
}
bool shared_pair_address(const char *text) {
    char host[64];
    int port;
    if (!sl_parse_address(text, host, sizeof(host), &port))
        return false;
    pthread_mutex_lock(&mu);
    if (state.pairing == SHARED_PAIR_NONE) {
        pair_id[0] = 0;
        snprintf(pair_host, sizeof(pair_host), "%s", host);
        pair_port = port;
        pair_start(host);
    }
    pthread_mutex_unlock(&mu);
    return true;
}
void shared_pair_cancel(void) {
    pthread_mutex_lock(&mu);
    if (want_pair) { /* not begun */
        want_pair = false;
        state.pairing = SHARED_PAIR_NONE;
        state.pair_result = SL_STOPPED;
        state.pair_ended++;
        changed();
    } else if (state.pairing != SHARED_PAIR_NONE)
        stop = true;
    pthread_mutex_unlock(&mu);
}
void shared_forget(const char *id) {
    pthread_mutex_lock(&mu);
    for (int i = 0; i < lib_count; i++)
        if (!strcmp(libs[i].id, id)) {
            memmove(&libs[i], &libs[i + 1], sizeof(libs[0]) * (size_t)(--lib_count - i));
            sl_save_libraries(home, libs, lib_count);
            break;
        }
    /* Forgetting a library ends its offer, here and for good: the same one never pairs it again, and a library
     * forgotten before any offer came is kept so the first that comes is ended as it comes (WIFI.md, "Ending it"). */
    if (loaded) {
        SlOffer offers[SL_OFFERS];
        int offer_count = sl_load_offers(home, offers, SL_OFFERS);
        bool wrote = false, any = false;
        for (int i = 0; i < offer_count; i++)
            if (!strcmp(offers[i].library, id)) {
                any = true;
                if (!offers[i].ended || offers[i].rests != SL_RESTS_NONE) {
                    offers[i].ended = true;       /* that offer, not the library: a new one is a new yes */
                    offers[i].rests = SL_RESTS_NONE; /* and the pairing it rested on is gone */
                    wrote = true;
                }
            }
        if (!any) { /* forgotten before any offer came: the first that comes is ended as it comes */
            SlOffer now = {0};
            snprintf(now.library, sizeof(now.library), "%s", id);
            now.rests = SL_RESTS_NONE;
            now.ended = true;
            wrote = offer_keep(offers, &offer_count, &now);
        }
        if (wrote)
            sl_save_offers(home, offers, offer_count);
    }
    bool open = !strcmp(want_open, id);
    changed();
    pthread_mutex_unlock(&mu);
    if (open)
        shared_leave();
}
bool shared_offer(const SharedOffer *in, SharedOfferAnswer *out) {
    if (!in || !out)
        return false;
    memset(out, 0, sizeof(*out));
    /* Its parts, and a key that is one. Nothing here is believed because the sync connection carried it. */
    if (!in->computer[0] || !in->offer[0] || !in->library[0] || !ws_public_ok(in->key, WS_DER_LEN)) {
        printf("OASIS_SHARED an offer without its parts, or whose key is not one: the six digits stay\n");
        return false;
    }
    pthread_mutex_lock(&mu);
    if (!loaded) {
        pthread_mutex_unlock(&mu);
        printf("OASIS_SHARED an offer came before the listener's own files were read: the six digits stay\n");
        return false;
    }
    SlOffer offers[SL_OFFERS];
    int offer_count = sl_load_offers(home, offers, SL_OFFERS);
    SlOffer *had = offer_for(offers, offer_count, in->computer, in->library);
    SlOffer *first = offer_forgotten_first(offers, offer_count, in->library);
    SlLibrary *paired = NULL;
    for (int i = 0; i < lib_count; i++)
        if (!strcmp(libs[i].id, in->library))
            paired = &libs[i];

    bool taken = false, wrote = false;
    const char *refused = NULL;
    if (had && had->ended && !strcmp(had->offer, in->offer)) {
        /* That offer is ended, for good. Forget ends an offer, not the library: a different one is a new yes, which
         * the computer makes only when its own user turns the switch off and on again (WIFI.md, "Ending it"). */
        refused = "that offer was ended here";
    } else if (first) {
        /* Forgotten before any offer came: whichever arrives first is ended as it comes, and takes that record's
         * place, so the next and different offer is judged on its own. */
        refused = "the library was forgotten before any offer came";
        snprintf(first->computer, sizeof(first->computer), "%s", in->computer);
        snprintf(first->offer, sizeof(first->offer), "%s", in->offer);
        first->rests = SL_RESTS_NONE;
        first->ended = true;
        wrote = true;
    } else if (paired && memcmp(paired->key, in->key, WS_DER_LEN)) {
        refused = "that library is paired here at another key"; /* only a person comparing digits may replace it */
    } else if (offer_rests_elsewhere(offers, offer_count, in->computer, in->library)) {
        refused = "that library was paired by another computer's offer";
    } else if (!paired && lib_count >= SL_LIBRARIES) {
        refused = "the player holds as many libraries as it can";
    } else {
        /* The last offer this computer sent is kept whether or not it pairs anything now, so a Forget later ends
         * the offer that is current rather than one long replaced. What the pairing rests on is not changed by
         * keeping it: a library paired by code stays paired by code. */
        SlOffer now = {0};
        snprintf(now.library, sizeof(now.library), "%s", in->library);
        snprintf(now.computer, sizeof(now.computer), "%s", in->computer);
        snprintf(now.offer, sizeof(now.offer), "%s", in->offer);
        now.rests = had && had->rests == SL_RESTS_CODE ? SL_RESTS_CODE : SL_RESTS_OFFER;
        if (paired && !had)
            now.rests = SL_RESTS_CODE; /* it was paired by code before any offer came, and rests on none */
        now.ended = false;             /* this offer is the live one: whatever was ended was another */
        if (!offer_keep(offers, &offer_count, &now)) {
            refused = "the player remembers as many offers as it can";
        } else {
            wrote = true;
            taken = true;
            if (!paired) {
                SlLibrary one = {0};
                snprintf(one.id, sizeof(one.id), "%s", in->library);
                snprintf(one.name, sizeof(one.name), "%s", in->name);
                snprintf(one.app, sizeof(one.app), "%s", in->app);
                memcpy(one.key, in->key, WS_DER_LEN);
                one.paired = (long long)time(NULL);
                libs[lib_count++] = one; /* where it is found is filled in when it is found (shared_find.c) */
                /* Kept before the answer goes: a lost answer is made good by the same offer at the next connection. */
                sl_save_libraries(home, libs, lib_count);
                printf("OASIS_SHARED \"%s\" paired by its computer's offer: no second code\n", one.name);
            } else {
                /* Taken, and nothing to do: the library is paired at that key already. WIFI.md's answer lost on the
                 * way, made good by the same offer at the next connection -- said here because nothing else says it.
                 * wifi_sync.c's request loop logs the refusals it sends, never the requests it answers. */
                printf("OASIS_SHARED \"%s\" offered a library this player has at that key: taken again, nothing changed\n",
                       paired->name);
            }
        }
    }
    if (wrote)
        sl_save_offers(home, offers, offer_count);
    if (taken) {
        snprintf(out->listener_id, sizeof(out->listener_id), "%s", me.id);
        snprintf(out->listener, sizeof(out->listener), "%s", me.name);
        const uint8_t *pub = ws_key_public(me.key);
        if (pub)
            memcpy(out->key, pub, WS_DER_LEN);
        else {
            /* The offer was good and no rule refused it: this player cannot read its own listener key, so there is
             * nothing to answer with. Said here, because the refusal the computer is told -- and the one the request
             * loop logs -- names a rule, and no rule is what happened. */
            printf("OASIS_SHARED an offer was taken, but this player can't read its own listener key: nothing to answer with\n");
            taken = false;
        }
    }
    if (taken)
        changed();
    pthread_mutex_unlock(&mu);
    if (refused)
        printf("OASIS_SHARED an offer refused, the six digits stay: %s\n", refused);
    return taken;
}

void shared_forget_computer(const char *computer) {
    if (!computer || !computer[0])
        return;
    pthread_mutex_lock(&mu);
    if (!loaded) {
        pthread_mutex_unlock(&mu);
        return;
    }
    SlOffer offers[SL_OFFERS];
    int offer_count = sl_load_offers(home, offers, SL_OFFERS);
    int went = 0;
    bool wrote = false;
    for (int i = 0; i < offer_count; i++) {
        if (strcmp(offers[i].computer, computer))
            continue;
        /* Two things, and WIFI.md asks for both: the libraries this computer's offers made are forgotten, AND the
         * last offer it sent is ended for each of them. One paired by code since rests on nothing and stays -- but
         * its offer ends all the same, so the computer's current offer cannot quietly make it rest on the sync
         * pairing again once the two pair for sync afresh. */
        if (offers[i].rests == SL_RESTS_OFFER) {
            for (int j = 0; j < lib_count; j++)
                if (!strcmp(libs[j].id, offers[i].library)) {
                    memmove(&libs[j], &libs[j + 1], sizeof(libs[0]) * (size_t)(--lib_count - j));
                    went++;
                    break;
                }
            offers[i].rests = SL_RESTS_NONE;
            wrote = true;
        }
        if (!offers[i].ended) {
            offers[i].ended = true;
            wrote = true;
        }
    }
    if (went)
        sl_save_libraries(home, libs, lib_count);
    if (wrote)
        sl_save_offers(home, offers, offer_count);
    if (went) {
        changed();
        printf("OASIS_SHARED %d librar%s forgotten with the computer that offered %s\n", went, went == 1 ? "y" : "ies",
               went == 1 ? "it" : "them");
    }
    pthread_mutex_unlock(&mu);
}

void shared_open(const char *id) {
    pthread_mutex_lock(&mu);
    if (ensure_thread() && (strcmp(want_open, id) || state.phase == SHARED_LOST || state.phase == SHARED_CLOSED)) {
        if (strcmp(state.id, id)) {
            views_clear();
            state.info = (SlInfo){0};
            state.estimate = SHARED_EST_NONE;
            snprintf(state.id, sizeof(state.id), "%s", id);
            state.name[0] = 0;
            for (int i = 0; i < lib_count; i++)
                if (!strcmp(libs[i].id, id))
                    snprintf(state.name, sizeof(state.name), "%s", libs[i].name);
        }
        snprintf(want_open, sizeof(want_open), "%s", id);
        state.phase = SHARED_CONNECTING;
        state.error = 0;
        state.why[0] = 0;
        open_seq++;
        if (state.pairing == SHARED_PAIR_NONE) /* a pairing under way goes on */
            stop = true;
        changed();
        pthread_cond_signal(&cv);
    }
    pthread_mutex_unlock(&mu);
}
void shared_leave(void) {
    pthread_mutex_lock(&mu);
    if (want_open[0]) {
        want_open[0] = 0;
        open_seq++;
        state.phase = SHARED_CLOSED;
        want_info = want_collect = want_estimate = false;
        state.collecting = false;
        collect_seq++;
        estimate_seq++;
        if (state.estimate == SHARED_EST_ASKED)
            state.estimate = SHARED_EST_NONE;
        if (state.pairing == SHARED_PAIR_NONE)
            stop = true;
        changed();
        pthread_cond_signal(&cv);
    }
    pthread_mutex_unlock(&mu);
}
void shared_info_again(void) {
    pthread_mutex_lock(&mu);
    if (want_open[0]) {
        want_info = true;
        pthread_cond_signal(&cv);
    }
    pthread_mutex_unlock(&mu);
}
void shared_collect(int kind, const char *of, int max) {
    pthread_mutex_lock(&mu);
    char *copy = want_open[0] ? strdup(of) : NULL;
    if (copy) {
        free(collect_of);
        collect_of = copy;
        collect_kind = kind;
        collect_max = max;
        collect_seq++;
        want_collect = true;
        collected_ready = false;
        state.collecting = true;
        changed();
        pthread_cond_signal(&cv);
    }
    pthread_mutex_unlock(&mu);
}
bool shared_collected(char **ids, int *count, char *why, size_t size) {
    pthread_mutex_lock(&mu);
    bool got = collected_ready;
    if (got) {
        *ids = collected;
        *count = collected_count;
        snprintf(why, size, "%s", collected_why);
        collected = NULL;
        collected_ready = false;
    }
    pthread_mutex_unlock(&mu);
    return got;
}
void shared_estimate(const char *card, const char *changes, size_t n) {
    pthread_mutex_lock(&mu);
    char *copy = want_open[0] ? malloc(n + 1) : NULL;
    if (copy) {
        memcpy(copy, changes, n);
        copy[n] = 0;
        free(estimate_changes);
        estimate_changes = copy;
        estimate_n = n;
        snprintf(estimate_card, sizeof(estimate_card), "%s", card);
        estimate_seq++;
        want_estimate = true;
        state.estimate = SHARED_EST_ASKED;
        changed();
        pthread_cond_signal(&cv);
    }
    pthread_mutex_unlock(&mu);
}
void shared_estimate_clear(void) {
    pthread_mutex_lock(&mu);
    if (state.estimate != SHARED_EST_NONE || want_estimate) {
        want_estimate = false;
        estimate_seq++;
        state.estimate = SHARED_EST_NONE;
        changed();
    }
    pthread_mutex_unlock(&mu);
}
