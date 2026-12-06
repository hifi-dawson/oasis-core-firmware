/* A shared library's listener (D327) on the host, with libcrypto as the players have it (dlopen; 1.1 or 3):
 *
 *   cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wno-format-truncation -fsanitize=address,undefined -I src \
 *      tools/shared-library-test.c src/shared_library.c src/shared_link.c src/shared_find.c src/wifi_sync_crypto.c \
 *      src/ws_json.c -ldl -lpthread -o /tmp/shared-library-test
 *   /tmp/shared-library-test /tmp/shared                     the checks, in a folder of their own
 *   /tmp/shared-library-test talk <host:port> <home> [player ID] [card ID]
 *                                                            pair with a library there and ask it everything, by hand
 *   /tmp/shared-library-test find [interface]                what the network says, for ten seconds
 *
 * The checks: SHARING.md's test values; the mDNS question, and answers of every order, cut short, hostile, localhost and
 * goodbye; then a stand-in library of 40,000 tracks written here, on 127.0.0.1, against the listener: pairing (allowed,
 * turned down, refused, a commitment that doesn't match, given up), hello (unpaired, another library's, another key),
 * every request, answers that are wrong in each way, and the service over it (views paged through in bounded memory,
 * the library event, a connection lost and made again, an estimate asked twice, a book's parts collected). */
#include "shared_find.h"
#include "shared_library.h"
#include "shared_link.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int failures;
static void check(const char *what, bool ok) {
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failures++;
}
static WsKey *fixed_key(uint8_t b) {
    uint8_t raw[32];
    memset(raw, b, sizeof(raw));
    return ws_key_from_raw(raw);
}

/* ---- 1. The test values ---- */

static void vectors(void) {
    puts("The test values (SHARING.md):");
    char why[160], hex[100];
    check("libcrypto opened", ws_crypto_ready(why, sizeof(why)));
    WsKey *l = fixed_key(0x11), *s = fixed_key(0x22), *le = fixed_key(0x33), *se = fixed_key(0x44);
    uint8_t nl[16], ns[16], d[32], a[32], b[32], a2[32], b2[32];
    memset(nl, 0xa1, 16);
    memset(ns, 0xb2, 16);
    ws_commitment_as(&WS_LIBRARY_LABELS, ws_key_public(s), ws_key_public(l), ns, d);
    ws_hex(d, 32, hex);
    check("the commitment", !strcmp(hex, "a99ee783c3b59ff69bc00d073c3fe404a799cedc7473fdf73068b35dd6984429"));
    check("the code", ws_pairing_code_as(&WS_LIBRARY_LABELS, ws_key_public(l), ws_key_public(s), nl, ns) == 756588);
    bool made = ws_session_keys_as(&WS_LIBRARY_LABELS, l, ws_key_public(s), le, ws_key_public(se), nl, ns, a, b) &&
                ws_session_keys_as(&WS_LIBRARY_LABELS, s, ws_key_public(l), se, ws_key_public(le), nl, ns, a2, b2);
    ws_hex(a, 32, hex);
    check("listener to library key", made && !strcmp(hex, "38e4e156191f528255e54210a4c9c6374ef94893b4c5b220ed2f73c6eb7d0539"));
    ws_hex(b, 32, hex);
    check("library to listener key", made && !strcmp(hex, "5dd1538f146df78efd611fa37ec79a852db8e987fce5233bacbe34f6bb3be384"));
    check("both ends make the same keys", !memcmp(a, a2, 32) && !memcmp(b, b2, 32));
    uint8_t frame[44] = {0, 0, 0, 40, 0, 0, 0, 20};
    memcpy(frame + 8, "{\"id\":0,\"op\":\"info\"}", 20);
    ws_seal(a, 0, frame, frame + 4, 24, frame + 28);
    ws_hex(frame, 44, hex);
    check("the first sealed frame", !strcmp(hex, "00000028cce2f24a0f36a8e8acce3e2cdb66fe0cba3744e32af40f2fb3080b086255990b4de7840cfd200eea"));
    ws_key_free(l);
    ws_key_free(s);
    ws_key_free(le);
    ws_key_free(se);
    puts("Addresses typed in:");
    char host[64];
    int port = 0;
    check("an address", sl_parse_address(" 192.168.1.20:49152 ", host, sizeof(host), &port) && !strcmp(host, "192.168.1.20") && port == 49152);
    check("a name", sl_parse_address("studio-mac.local:80", host, sizeof(host), &port) && !strcmp(host, "studio-mac.local") && port == 80);
    check("no port, none at all, too large, letters, a space inside, no host",
          !sl_parse_address("192.168.1.20", host, sizeof(host), &port) && !sl_parse_address("a:", host, sizeof(host), &port) &&
              !sl_parse_address("a:65536", host, sizeof(host), &port) && !sl_parse_address("a:8x", host, sizeof(host), &port) &&
              !sl_parse_address("a b:80", host, sizeof(host), &port) && !sl_parse_address(":80", host, sizeof(host), &port) &&
              !sl_parse_address("a:0", host, sizeof(host), &port) && !sl_parse_address("", host, sizeof(host), &port));
}

/* ---- 2. mDNS ---- */

typedef struct {
    uint8_t b[4096];
    int n, records;
} Packet;
static void p16(Packet *p, unsigned v) {
    p->b[p->n++] = (uint8_t)(v >> 8);
    p->b[p->n++] = (uint8_t)v;
}
static void p_name(Packet *p, const char *name) { /* '/' ends the instance's label, which may hold dots */
    const char *slash = strchr(name, '/');
    if (slash) {
        p->b[p->n++] = (uint8_t)(slash - name);
        memcpy(p->b + p->n, name, (size_t)(slash - name));
        p->n += (int)(slash - name);
        name = slash + 1;
    }
    while (*name) {
        size_t n = strcspn(name, ".");
        p->b[p->n++] = (uint8_t)n;
        memcpy(p->b + p->n, name, n);
        p->n += (int)n;
        name += n + (name[n] == '.');
    }
    p->b[p->n++] = 0;
}
static void p_begin(Packet *p) {
    *p = (Packet){.n = 12};
    p->b[2] = 0x84;
}
static int p_record(Packet *p, const char *name, unsigned type, unsigned cls, uint32_t ttl) {
    p_name(p, name);
    p16(p, type);
    p16(p, cls);
    p16(p, ttl >> 16);
    p16(p, ttl & 0xffff);
    p16(p, 0);
    p->b[6] = (uint8_t)(++p->records >> 8);
    p->b[7] = (uint8_t)p->records;
    return p->n;
}
static void p_end(Packet *p, int at) {
    p->b[at - 2] = (uint8_t)((p->n - at) >> 8);
    p->b[at - 1] = (uint8_t)(p->n - at);
}
static void p_ptr(Packet *p, const char *instance, uint32_t ttl) {
    int at = p_record(p, "_oasis-library._tcp.local", 12, 1, ttl);
    p_name(p, instance);
    p_end(p, at);
}
static void p_srv(Packet *p, const char *instance, int port, const char *host) {
    int at = p_record(p, instance, 33, 0x8001, 120);
    p16(p, 0);
    p16(p, 0);
    p16(p, (unsigned)port);
    p_name(p, host);
    p_end(p, at);
}
static void p_txt(Packet *p, const char *instance, const char *const *rows) {
    int at = p_record(p, instance, 16, 0x8001, 4500);
    for (; *rows; rows++) {
        p->b[p->n++] = (uint8_t)strlen(*rows);
        memcpy(p->b + p->n, *rows, strlen(*rows));
        p->n += (int)strlen(*rows);
    }
    p_end(p, at);
}
static void p_a(Packet *p, const char *host, const char *address) {
    int at = p_record(p, host, 1, 0x8001, 120);
    uint32_t a = inet_addr(address);
    memcpy(p->b + p->n, &a, 4);
    p->n += 4;
    p_end(p, at);
}
#define MAC "Studio Mac v2.1/_oasis-library._tcp.local"
#define PC "DESK-PC/_oasis-library._tcp.local"
static const char *const MAC_TXT[] = {"v=1", "id=6f9a-mac", "name=Studio Mac", "app=mac", "edition=stable", "tracks=12170", NULL};
static const char *const PC_TXT[] = {"v=1", "ID=77-pc", "name=Desk \xc2\xb7 PC (Beta)", "app=windows", "edition=beta", "new=1", NULL};

static void mdns(void) {
    puts("Finding (mDNS):");
    uint32_t from = inet_addr("192.168.1.20"), local = inet_addr("192.168.1.7");
    Packet p;
    SfLibrary l[SF_LIBRARIES];
    uint8_t q[1400];
    sf_reset();
    int n = sf_question(q, sizeof(q));
    check("the question", n == 12 + 27 + 4 && q[5] == 1 && !memcmp(q + 12, "\x0e_oasis-library\x04_tcp\x05local", 26) && q[40] == 12);
    /* Everything in one answer, the address first, as no order is promised. */
    p_begin(&p);
    p_a(&p, "studio-mac.local", "10.0.0.5");
    p_a(&p, "studio-mac.local", "192.168.1.20");
    p_txt(&p, MAC, MAC_TXT);
    p_srv(&p, MAC, 50123, "studio-mac.local");
    p_ptr(&p, MAC, 4500);
    sf_packet(p.b, p.n, from, local);
    n = sf_list(l, SF_LIBRARIES);
    check("a library found, its records in any order", n == 1 && !strcmp(l[0].id, "6f9a-mac") && !strcmp(l[0].name, "Studio Mac") && l[0].port == 50123 &&
                                                           l[0].tracks == 12170 && !strcmp(l[0].app, "mac") && !strcmp(l[0].edition, "stable"));
    check("of two addresses, the one that answered", n == 1 && !strcmp(l[0].host, "192.168.1.20"));
    unsigned serial = sf_serial();
    sf_packet(p.b, p.n, from, local);
    check("said again, nothing moves", sf_serial() == serial);
    /* In pieces: what is missing is asked for. */
    p_begin(&p);
    p_ptr(&p, PC, 4500);
    sf_packet(p.b, p.n, inet_addr("192.168.1.30"), local);
    n = sf_question(q, sizeof(q));
    check("a library known by name alone isn't listed, and is asked about", sf_list(l, SF_LIBRARIES) == 1 && q[5] == 3 && n > 43);
    p_begin(&p);
    p_srv(&p, PC, 50200, "desk-pc.local");
    p_txt(&p, PC, PC_TXT);
    sf_packet(p.b, p.n, inet_addr("192.168.1.30"), local);
    n = sf_question(q, sizeof(q));
    check("then its address is asked for", q[5] == 2);
    p_begin(&p);
    p_a(&p, "DESK-PC.local", "192.168.1.30");
    sf_packet(p.b, p.n, inet_addr("192.168.1.30"), local);
    n = sf_list(l, SF_LIBRARIES);
    check("and it is listed, by name, whatever its letters' case", n == 2 && !strcmp(l[0].id, "77-pc") && !strcmp(l[0].edition, "beta") && l[0].tracks == -1 &&
                                             !strcmp(l[0].name, "Desk \xc2\xb7 PC (Beta)"));
    n = sf_question(q, sizeof(q));
    check("nothing lacks then", q[5] == 1);
    /* Two names for one library are one. */
    p_begin(&p);
    p_ptr(&p, "DESK-PC (2)/_oasis-library._tcp.local", 4500);
    p_srv(&p, "DESK-PC (2)/_oasis-library._tcp.local", 50200, "desk-pc.local");
    p_txt(&p, "DESK-PC (2)/_oasis-library._tcp.local", PC_TXT);
    sf_packet(p.b, p.n, inet_addr("192.168.1.30"), local);
    check("one library under two names is listed once", sf_list(l, SF_LIBRARIES) == 2);
    /* An address changed. */
    p_begin(&p);
    p_a(&p, "desk-pc.local", "192.168.1.31");
    sf_packet(p.b, p.n, inet_addr("192.168.1.31"), local);
    SfLibrary one;
    check("a new address takes the old one's place", sf_by_id("77-pc", &one) && !strcmp(one.host, "192.168.1.31"));
    /* localhost from another computer; from this one. */
    static const char *const TEST_TXT[] = {"v=1", "id=test", "name=Self-test", NULL};
    p_begin(&p);
    p_ptr(&p, "Test/_oasis-library._tcp.local", 4500);
    p_srv(&p, "Test/_oasis-library._tcp.local", 1, "LOCALHOST");
    p_txt(&p, "Test/_oasis-library._tcp.local", TEST_TXT);
    p_a(&p, "LOCALHOST", "127.0.0.1");
    sf_packet(p.b, p.n, from, local);
    check("an advert at localhost from another computer is left out", !sf_by_id("test", &one));
    sf_packet(p.b, p.n, inet_addr("127.0.0.1"), local);
    check("the player's own is kept", sf_by_id("test", &one));
    /* Another version, no ID. */
    static const char *const V2_TXT[] = {"v=2", "id=later", NULL}, *const NO_TXT[] = {"v=1", "name=x", NULL};
    p_begin(&p);
    p_ptr(&p, "Later/_oasis-library._tcp.local", 4500);
    p_srv(&p, "Later/_oasis-library._tcp.local", 1, "studio-mac.local");
    p_txt(&p, "Later/_oasis-library._tcp.local", V2_TXT);
    p_ptr(&p, "None/_oasis-library._tcp.local", 4500);
    p_srv(&p, "None/_oasis-library._tcp.local", 1, "studio-mac.local");
    p_txt(&p, "None/_oasis-library._tcp.local", NO_TXT);
    sf_packet(p.b, p.n, from, local);
    check("another version, and one with no ID, aren't listed", !sf_by_id("later", &one) && sf_list(l, SF_LIBRARIES) == 3);
    /* Goodbye, and time. */
    serial = sf_serial();
    p_begin(&p);
    p_ptr(&p, MAC, 0);
    sf_packet(p.b, p.n, from, local);
    check("a goodbye takes it away", !sf_by_id("6f9a-mac", &one) && sf_serial() != serial);
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    sf_expire((long long)t.tv_sec + 5000);
    check("what isn't said again goes", sf_list(l, SF_LIBRARIES) == 0);
    /* Hostile: cut at every byte, then every byte changed, then noise; a name that points at itself; a crowd. */
    sf_reset();
    p_begin(&p);
    p_ptr(&p, MAC, 4500);
    p_srv(&p, MAC, 50123, "studio-mac.local");
    p_txt(&p, MAC, MAC_TXT);
    p_a(&p, "studio-mac.local", "192.168.1.20");
    for (int i = 0; i < p.n; i++) {
        uint8_t *cut = malloc((size_t)i + 1); /* its own block, so a read past it is seen */
        memcpy(cut, p.b, (size_t)i);
        sf_packet(cut, i, from, local);
        free(cut);
    }
    for (int i = 0; i < p.n; i++)
        for (int v = 1; v < 256; v <<= 1) {
            uint8_t *bad = malloc((size_t)p.n);
            memcpy(bad, p.b, (size_t)p.n);
            bad[i] ^= (uint8_t)v;
            sf_packet(bad, p.n, from, local);
            free(bad);
        }
    unsigned seed = 1;
    for (int i = 0; i < 3000; i++) {
        uint8_t noise[300];
        for (size_t k = 0; k < sizeof(noise); k++)
            noise[k] = (uint8_t)(rand_r(&seed) >> 7);
        noise[2] |= 0x80;
        sf_packet(noise, (int)(sizeof(noise)), from, local);
    }
    uint8_t loop[] = {0, 0, 0x84, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0xC0, 12, 0, 12, 0, 1, 0, 0, 0, 9, 0, 2, 0xC0, 12};
    sf_packet(loop, sizeof(loop), from, local);
    sf_reset();
    for (int i = 0; i < 60; i++) {
        char name[80], id[40], host[40];
        snprintf(name, sizeof(name), "Crowd %d/_oasis-library._tcp.local", i);
        snprintf(id, sizeof(id), "id=crowd-%d", i);
        snprintf(host, sizeof(host), "crowd-%d.local", i);
        const char *const rows[] = {"v=1", id, NULL};
        p_begin(&p);
        p_ptr(&p, name, 4500);
        p_srv(&p, name, 1000 + i, host);
        p_txt(&p, name, rows);
        p_a(&p, host, "192.168.1.99");
        sf_packet(p.b, p.n, from, local);
    }
    n = sf_list(l, SF_LIBRARIES);
    check("cut short, changed, noise, a loop and a crowd: no more than are kept", n == SF_LIBRARIES);
    n = sf_question(q, sizeof(q));
    check("and the question still fits", n > 0 && n <= (int)sizeof(q));
    sf_reset();
}

/* ---- 3. The stand-in library ---- */

#define ARTISTS 2000
#define ALBUMS 4000 /* two each, ten tracks in each */
typedef struct {
    int listen_fd, port;
    pthread_t thread;
    volatile bool quit;
    WsKey *key;
    char listener_id[64];
    uint8_t listener_key[WS_DER_LEN];
    bool paired;
    /* How the next pairing goes. */
    bool decline, refuse, bad_commit, silent;
    char shown[8];
    /* How a connection goes. */
    bool other_id, other_key;
    volatile int drop_after;    /* this many requests, then the connection is cut; -1 never */
    volatile bool huge, nodes, wrong_id, garbage, plain_error, send_event, no_total;
    volatile bool can_pick;
    volatile int slow_estimate_ms;
    volatile int requests, connections, estimates, pages, pings, watches;
    volatile int live; /* the fd of the connection now, for an event */
    char asked_player[96], asked_card[96];
    char *asked_changes;
    char seen_first[64];
    pthread_mutex_t mu;
} Stand;

typedef struct {
    int fd;
    uint8_t send[32], receive[32];
    uint64_t sent, received;
} Wire;
static bool all_in(int fd, void *p, size_t n) {
    for (uint8_t *b = p; n;) {
        ssize_t k = recv(fd, b, n, 0);
        if (k <= 0)
            return false;
        b += k;
        n -= (size_t)k;
    }
    return true;
}
static void be(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> (24 - 8 * i));
}
static char *plain_in(int fd) {
    uint8_t h[4];
    if (!all_in(fd, h, 4))
        return NULL;
    uint32_t n = (uint32_t)h[0] << 24 | (uint32_t)h[1] << 16 | (uint32_t)h[2] << 8 | h[3];
    char *t = n < 1 << 20 ? malloc(n + 1) : NULL;
    if (!t || !all_in(fd, t, n)) {
        free(t);
        return NULL;
    }
    t[n] = 0;
    return t;
}
static void plain_out(int fd, const char *json) {
    uint8_t h[4];
    be(h, (uint32_t)strlen(json));
    send(fd, h, 4, MSG_NOSIGNAL);
    send(fd, json, strlen(json), MSG_NOSIGNAL);
}
static void sealed_out(Wire *w, const char *json, size_t jn, const void *data, size_t dn) {
    size_t n = 4 + jn + dn;
    uint8_t *f = malloc(4 + n + 16);
    be(f, (uint32_t)(n + 16));
    be(f + 4, (uint32_t)jn);
    memcpy(f + 8, json, jn);
    if (dn)
        memcpy(f + 8 + jn, data, dn);
    ws_seal(w->send, w->sent++, f, f + 4, n, f + 4 + n);
    for (size_t at = 0; at < 4 + n + 16;) {
        ssize_t k = send(w->fd, f + at, 4 + n + 16 - at, MSG_NOSIGNAL);
        if (k <= 0)
            break;
        at += (size_t)k;
    }
    free(f);
}
static char *sealed_in(Wire *w) {
    uint8_t h[4];
    if (!all_in(w->fd, h, 4))
        return NULL;
    uint32_t n = (uint32_t)h[0] << 24 | (uint32_t)h[1] << 16 | (uint32_t)h[2] << 8 | h[3];
    if (n < 20 || n > 9 << 20)
        return NULL;
    uint8_t *f = malloc(n);
    if (!all_in(w->fd, f, n) || !ws_open(w->receive, w->received++, h, f, n - 16, f + n - 16)) {
        free(f);
        return NULL;
    }
    uint32_t jn = (uint32_t)f[0] << 24 | (uint32_t)f[1] << 16 | (uint32_t)f[2] << 8 | f[3];
    char *t = malloc(jn + 1);
    memcpy(t, f + 4, jn);
    t[jn] = 0;
    free(f);
    return t;
}
static void kv(JW *w, const char *k, const char *v) {
    jw_key(w, k);
    jw_str(w, v);
}
static void kn(JW *w, const char *k, long long v) {
    jw_key(w, k);
    jw_int(w, v);
}
static void item(JW *w, const char *type, const char *id, const char *title, const char *sub, int count) {
    jw_begin(w, '{');
    kv(w, "type", type);
    kv(w, "id", id);
    kv(w, "title", title);
    if (sub)
        kv(w, "subtitle", sub);
    if (count >= 0)
        kn(w, "count", count);
    if (!strcmp(type, "track")) {
        jw_key(w, "duration");
        jw_raw(w, "241.5");
        w->after_key = false;
        jw_key(w, "identity"); /* as a library that lets its listeners copy says */
        jw_null(w);
    }
    jw_end(w, '}');
}
static void track_item(JW *w, int n) {
    char id[64], title[64], sub[96];
    snprintf(id, sizeof(id), "0A5E0000-0000-4000-8000-%012X", n);
    snprintf(title, sizeof(title), "Track %d", n);
    snprintf(sub, sizeof(sub), "Artist %d \xe2\x80\x94 Album %d", n / 20, n / 10);
    item(w, "track", id, title, sub, -1);
}
static void album_item(JW *w, int n) {
    char id[64], title[64], sub[64];
    snprintf(id, sizeof(id), "Artist %d|Album %d", n / 2, n);
    snprintf(title, sizeof(title), "Album %d", n);
    snprintf(sub, sizeof(sub), "Artist %d", n / 2);
    item(w, "album", id, title, sub, 10);
}
/* A request answered into w (its object begun): false for missing. */
static bool answer(Stand *s, const char *op, const Doc *d, int r, JW *w) {
    if (!strcmp(op, "info")) {
        const char *player = j_str(d, r, "playerID");
        pthread_mutex_lock(&s->mu);
        snprintf(s->asked_player, sizeof(s->asked_player), "%s", player ? player : "");
        pthread_mutex_unlock(&s->mu);
        kv(w, "name", "Stand-in library");
        kv(w, "app", "mac");
        kv(w, "edition", "stable");
        kv(w, "version", "0.0.1");
        jw_key(w, "library");
        jw_begin(w, '{');
        kv(w, "id", "test-library");
        kv(w, "name", "Test");
        kn(w, "tracks", ALBUMS * 10);
        kn(w, "version", 7);
        jw_end(w, '}');
        jw_key(w, "can");
        jw_begin(w, '[');
        static const char *const CAN[] = {"browse", "search", "art", "stream", "favorite", "rate", "place", "skipped"};
        for (size_t i = 0; i < sizeof(CAN) / sizeof(CAN[0]); i++)
            jw_str(w, CAN[i]);
        if (player && s->can_pick) {
            jw_str(w, "pick");
            jw_str(w, "estimate");
        }
        jw_end(w, ']');
        if (player && !s->can_pick) {
            jw_key(w, "noPick");
            jw_begin(w, '{');
            kv(w, "reason", "off");
            kv(w, "why", "Let this player choose its music is off on Stand-in library.");
            jw_end(w, '}');
        }
        return true;
    }
    if (!strcmp(op, "ping")) {
        s->pings++;
        return true;
    }
    if (!strcmp(op, "watch")) {
        s->watches++;
        return true;
    }
    if (!strcmp(op, "search")) {
        const char *q = j_str(d, r, "q");
        jw_key(w, "artists");
        jw_begin(w, '[');
        for (int i = 0; q && q[0] && i < 3; i++) {
            char name[32];
            snprintf(name, sizeof(name), "Artist %d", i);
            item(w, "artist", name, name, "2 albums", 2);
        }
        jw_end(w, ']');
        jw_key(w, "albums");
        jw_begin(w, '[');
        if (q && q[0])
            album_item(w, 5);
        jw_end(w, ']');
        jw_key(w, "tracks");
        jw_begin(w, '[');
        for (int i = 0; q && q[0] && i < 40; i++) /* more than were asked for */
            track_item(w, i);
        jw_end(w, ']');
        jw_key(w, "playlists");
        jw_begin(w, '[');
        jw_end(w, ']');
        return true;
    }
    if (!strcmp(op, "estimate")) {
        const char *card = j_str(d, r, "card");
        s->estimates++;
        if (s->slow_estimate_ms)
            usleep((useconds_t)s->slow_estimate_ms * 1000);
        pthread_mutex_lock(&s->mu);
        snprintf(s->asked_card, sizeof(s->asked_card), "%s", card ? card : "");
        pthread_mutex_unlock(&s->mu);
        int add = j_get(d, r, "add"), tracks = j_get(d, add, "tracks"), n = 0;
        for (int i = tracks >= 0 ? d->nodes[tracks].first : -1; i >= 0; i = d->nodes[i].next)
            n++;
        kn(w, "tracks", 100 + n);
        kn(w, "copy", n);
        kn(w, "bytes", 5000000000LL + n);
        kn(w, "remove", 2);
        kn(w, "waiting", 0);
        kn(w, "unknown", 0);
        kn(w, "free", 64000000000LL);
        kn(w, "room", 63000000000LL);
        jw_key(w, "fits");
        jw_bool(w, true);
        kn(w, "short", 0);
        return true;
    }
    if (strcmp(op, "browse"))
        return false;
    const char *view = j_str(d, r, "view"), *of = j_str(d, r, "of");
    int start = (int)j_long(d, r, "start", 0), count = (int)j_long(d, r, "count", 200), total = 0;
    if (!view)
        return false;
    int n = of && strrchr(of, ' ') ? atoi(strrchr(of, ' ')) : 0;
    s->pages++;
    if (!strcmp(view, "home"))
        total = 5;
    else if (!strcmp(view, "artists"))
        total = ARTISTS;
    else if (!strcmp(view, "albums"))
        total = ALBUMS;
    else if (!strcmp(view, "artist"))
        total = 2;
    else if (!strcmp(view, "album"))
        total = of && strncmp(of, "Artist", 6) ? -1 : 10;
    else if (!strcmp(view, "book"))
        total = 450;
    else if (!strcmp(view, "playlists"))
        total = 0;
    else
        return false;
    if (total < 0)
        return false;
    kv(w, "title", of ? of : view);
    if (!s->no_total)
        kn(w, "total", total);
    jw_key(w, "items");
    jw_begin(w, '[');
    for (int i = start; i < total && i < start + count; i++) {
        char name[64];
        static const char *const HOME[] = {"albums", "artists", "genres", "playlists", "books"};
        snprintf(name, sizeof(name), "Artist %d", i);
        if (!strcmp(view, "home"))
            item(w, "place", HOME[i], HOME[i], NULL, -1);
        else if (!strcmp(view, "artists"))
            item(w, "artist", name, name, "2 albums", 2);
        else if (!strcmp(view, "albums"))
            album_item(w, i);
        else if (!strcmp(view, "artist"))
            album_item(w, n * 2 + i);
        else
            track_item(w, (!strcmp(view, "album") ? n * 10 : 0) + i);
    }
    jw_end(w, ']');
    return true;
}
static void b64_key(char *out, const uint8_t *p, size_t n) { ws_base64(p, n, out); }
static bool get_b64(const Doc *d, int r, const char *key, uint8_t *out, int want) {
    uint8_t t[200];
    const char *s = j_str(d, r, key);
    if (!s || ws_unbase64(s, t, sizeof(t)) != want)
        return false;
    memcpy(out, t, (size_t)want);
    return true;
}
static void stand_pair(Stand *s, int fd, const Doc *d, int r) {
    if (s->refuse) {
        plain_out(fd, "{\"ok\":false,\"error\":\"refused\",\"why\":\"Another pairing is on the computer's screen.\"}");
        return;
    }
    uint8_t theirs[WS_DER_LEN], ns[16], nl[16], commit[32];
    const char *id = j_str(d, r, "listenerID"), *kind = j_str(d, r, "kind"), *name = j_str(d, r, "listener");
    if (!get_b64(d, r, "key", theirs, WS_DER_LEN) || !id || !kind || strcmp(kind, "player") || !name || j_long(d, r, "v", 0) != 1)
        return;
    char listener[64], a[200], c[100], text[700];
    snprintf(listener, sizeof(listener), "%s", id);
    ws_random(ns, 16);
    ws_commitment_as(&WS_LIBRARY_LABELS, ws_key_public(s->key), theirs, ns, commit);
    if (s->bad_commit)
        commit[3] ^= 1;
    b64_key(a, ws_key_public(s->key), WS_DER_LEN);
    b64_key(c, commit, 32);
    snprintf(text, sizeof(text), "{\"ok\":true,\"key\":\"%s\",\"libraryID\":\"stand-1\",\"name\":\"Stand-in\\tlibrary\",\"app\":\"mac\",\"commit\":\"%s\"}", a, c);
    plain_out(fd, text);
    char *t = plain_in(fd);
    Doc d2 = {0};
    int r2 = t ? j_parse(&d2, t, strlen(t)) : -1;
    bool ok = r2 >= 0 && get_b64(&d2, r2, "nonce", nl, 16);
    j_free(&d2);
    free(t);
    if (!ok)
        return;
    b64_key(a, ns, 16);
    snprintf(text, sizeof(text), "{\"nonce\":\"%s\"}", a);
    plain_out(fd, text);
    pthread_mutex_lock(&s->mu);
    snprintf(s->shown, sizeof(s->shown), "%06d", ws_pairing_code_as(&WS_LIBRARY_LABELS, theirs, ws_key_public(s->key), nl, ns));
    pthread_mutex_unlock(&s->mu);
    if (s->silent) { /* nobody answers: until the listener goes */
        char b;
        recv(fd, &b, 1, 0);
        return;
    }
    usleep(60000);
    if (s->decline) {
        plain_out(fd, "{\"paired\":false,\"why\":\"Turned down on the computer.\"}");
        return;
    }
    memcpy(s->listener_key, theirs, WS_DER_LEN);
    snprintf(s->listener_id, sizeof(s->listener_id), "%s", listener);
    s->paired = true;
    plain_out(fd, "{\"paired\":true}");
}
static void stand_session(Stand *s, int fd, const Doc *d, int r) {
    const char *id = j_str(d, r, "listenerID");
    uint8_t eph[WS_DER_LEN], nl[16], ns[16];
    if (!s->paired || !id || strcmp(id, s->listener_id)) {
        plain_out(fd, "{\"ok\":false,\"error\":\"unpaired\",\"why\":\"This device isn't paired with this library.\"}");
        return;
    }
    if (!get_b64(d, r, "eph", eph, WS_DER_LEN) || !get_b64(d, r, "nonce", nl, 16))
        return;
    WsKey *mine = ws_key_new(), *other = s->other_key ? ws_key_new() : NULL;
    Wire w = {.fd = fd};
    ws_random(ns, 16);
    ws_session_keys_as(&WS_LIBRARY_LABELS, other ? other : s->key, s->listener_key, mine, eph, nl, ns, w.receive, w.send);
    char a[200], b[60], text[500];
    b64_key(a, ws_key_public(mine), WS_DER_LEN);
    b64_key(b, ns, 16);
    ws_key_free(mine);
    ws_key_free(other);
    snprintf(text, sizeof(text), "{\"ok\":true,\"libraryID\":\"%s\",\"eph\":\"%s\",\"nonce\":\"%s\"}", s->other_id ? "someone-else" : "stand-1", a, b);
    plain_out(fd, text);
    s->connections++;
    s->live = fd;
    for (int served = 0;;) {
        char *t = NULL;
        while (!t) { /* an event between, when the test wants one */
            fd_set f;
            FD_ZERO(&f);
            FD_SET(fd, &f);
            struct timeval tv = {.tv_usec = 20000};
            if (select(fd + 1, &f, NULL, NULL, &tv) > 0) {
                t = sealed_in(&w);
                if (!t)
                    return;
            }
            if (s->send_event) {
                s->send_event = false;
                const char *e = "{\"event\":\"library\",\"tracks\":40001,\"version\":8}";
                sealed_out(&w, e, strlen(e), NULL, 0);
            }
            if (s->quit) {
                free(t);
                return;
            }
        }
        Doc q;
        int root = j_parse(&q, t, strlen(t));
        const char *op = root >= 0 ? j_str(&q, root, "op") : NULL;
        if (!served) {
            pthread_mutex_lock(&s->mu);
            snprintf(s->seen_first, sizeof(s->seen_first), "%s", op ? op : "?");
            pthread_mutex_unlock(&s->mu);
        }
        served++;
        s->requests++;
        if (op && !strcmp(op, "estimate")) {
            pthread_mutex_lock(&s->mu);
            free(s->asked_changes);
            s->asked_changes = strdup(t);
            pthread_mutex_unlock(&s->mu);
        }
        if (s->drop_after == 0) {
            s->drop_after = -1;
            j_free(&q);
            free(t);
            return;
        }
        if (s->drop_after > 0)
            s->drop_after--;
        if (op && !strcmp(op, "browse") && s->send_event) { /* an event before the answer */
            s->send_event = false;
            const char *e = "{\"event\":\"library\",\"tracks\":40001,\"version\":8}";
            sealed_out(&w, e, strlen(e), NULL, 0);
        }
        if (op && s->huge && !strcmp(op, "browse")) {
            uint8_t h[4];
            be(h, 8 << 20);
            send(fd, h, 4, MSG_NOSIGNAL);
            j_free(&q);
            free(t);
            return;
        }
        Buf out = {0};
        JW jw = {.b = &out};
        long long rid = j_long(&q, root, "id", 0);
        if (s->nodes && op && !strcmp(op, "browse")) {
            buf_add(&out, "{\"ok\":true,\"items\":[0", 21);
            for (int i = 0; i < 100000; i++)
                buf_add(&out, ",0", 2);
            buf_add(&out, "]}", 2);
        } else if (s->garbage && op && !strcmp(op, "browse")) {
            buf_add(&out, "{\"ok\":true,", 11);
        } else if (s->plain_error && op && !strcmp(op, "browse")) {
            jw_begin(&jw, '{');
            kn(&jw, "id", rid);
            jw_key(&jw, "ok");
            jw_bool(&jw, false);
            kv(&jw, "error", "failed");
            kv(&jw, "why", "The library is being read");
            jw_end(&jw, '}');
        } else if (op && !strcmp(op, "art")) {
            bool there = j_str(&q, root, "art") && !strcmp(j_str(&q, root, "art"), "cover-1");
            char text2[120];
            uint8_t jpeg[3000];
            memset(jpeg, 0x5a, sizeof(jpeg));
            snprintf(text2, sizeof(text2), there ? "{\"id\":%lld,\"ok\":true}" : "{\"id\":%lld,\"ok\":false,\"error\":\"missing\",\"why\":\"No cover\"}", rid);
            sealed_out(&w, text2, strlen(text2), jpeg, there ? sizeof(jpeg) : 0);
            j_free(&q);
            free(t);
            continue;
        } else {
            jw_begin(&jw, '{');
            size_t mark = out.n;
            bool ok = op && answer(s, op, &q, root, &jw);
            if (!ok) {
                out.n = mark;
                jw.depth = 1;
                jw.more[1] = false;
                jw.after_key = false;
                kv(&jw, "error", "missing");
                kv(&jw, "why", "Nothing to browse there");
            }
            jw_key(&jw, "ok");
            jw_bool(&jw, ok);
            kn(&jw, "id", s->wrong_id && op && !strcmp(op, "browse") ? rid + 5 : rid);
            jw_end(&jw, '}');
        }
        sealed_out(&w, (char *)out.p, out.n, NULL, 0);
        buf_free(&out);
        j_free(&q);
        free(t);
    }
}
typedef struct {
    Stand *s;
    int fd;
} Job;
static void *stand_serve(void *arg) {
    Job j = *(Job *)arg;
    free(arg);
    char *t = plain_in(j.fd);
    Doc d = {0};
    int r = t ? j_parse(&d, t, strlen(t)) : -1;
    const char *op = r >= 0 ? j_str(&d, r, "op") : NULL;
    if (op && !strcmp(op, "pair"))
        stand_pair(j.s, j.fd, &d, r);
    else if (op && !strcmp(op, "hello"))
        stand_session(j.s, j.fd, &d, r);
    j_free(&d);
    free(t);
    close(j.fd);
    return NULL;
}
static void *stand_listen(void *arg) {
    Stand *s = arg;
    while (!s->quit) {
        fd_set f;
        FD_ZERO(&f);
        FD_SET(s->listen_fd, &f);
        struct timeval tv = {.tv_usec = 100000};
        if (select(s->listen_fd + 1, &f, NULL, NULL, &tv) <= 0)
            continue;
        int fd = accept(s->listen_fd, NULL, NULL);
        if (fd < 0)
            continue;
        Job *j = malloc(sizeof(*j));
        *j = (Job){s, fd};
        pthread_t t;
        pthread_create(&t, NULL, stand_serve, j);
        pthread_detach(t);
    }
    return NULL;
}
static void stand_start(Stand *s) {
    *s = (Stand){.drop_after = -1, .can_pick = true, .live = -1};
    pthread_mutex_init(&s->mu, NULL);
    s->key = ws_key_new();
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t n = sizeof(a);
    s->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (bind(s->listen_fd, (struct sockaddr *)&a, n) || listen(s->listen_fd, 8) || getsockname(s->listen_fd, (struct sockaddr *)&a, &n))
        perror("the stand-in");
    s->port = ntohs(a.sin_port);
    pthread_create(&s->thread, NULL, stand_listen, s);
}

/* ---- 4. The wire against it ---- */

static char seen_code[8], seen_name[SL_NAME];
static void on_code(void *user, const char *six, const char *library) {
    (void)user;
    snprintf(seen_code, sizeof(seen_code), "%s", six);
    snprintf(seen_name, sizeof(seen_name), "%s", library);
}
static void *stop_soon(void *p) {
    usleep(400000);
    *(volatile bool *)p = true;
    return NULL;
}
static int free_port(void) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t n = sizeof(a);
    int fd = socket(AF_INET, SOCK_STREAM, 0), port = 1;
    if (!bind(fd, (struct sockaddr *)&a, n) && !getsockname(fd, (struct sockaddr *)&a, &n))
        port = ntohs(a.sin_port);
    close(fd);
    return port;
}
static long long ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void wire(const char *root) {
    char home[300], path[340], why[240] = "";
    SlMe me = {0}, me2 = {0};
    SlLibrary libs[SL_LIBRARIES], lib;
    int count = -1;
    Stand s;
    struct stat st;
    puts("The listener's identity:");
    snprintf(home, sizeof(home), "%s/home/shared-library", root);
    check("made", sl_load(home, &me, libs, &count, why, sizeof(why)) && count == 0 && strlen(me.id) == 36 && me.id[14] == '4');
    snprintf(path, sizeof(path), "%s/key", home);
    check("its key readable by Oasis alone", !stat(path, &st) && (st.st_mode & 0777) == 0600 && st.st_size == 32);
    check("the same again", sl_load(home, &me2, libs, &count, why, sizeof(why)) && !strcmp(me.id, me2.id) &&
                                !memcmp(ws_key_public(me.key), ws_key_public(me2.key), WS_DER_LEN));
    ws_key_free(me2.key);
    snprintf(me.name, sizeof(me.name), "HiBy R1");
    snprintf(me.player_id, sizeof(me.player_id), "R1-0123456789");
    stand_start(&s);
    puts("Pairing:");
    volatile bool stop = false;
    int r = sl_pair(&me, "127.0.0.1", s.port, on_code, NULL, &stop, &lib, why, sizeof(why));
    check("paired", r == SL_OK && !strcmp(lib.id, "stand-1") && !memcmp(lib.key, ws_key_public(s.key), WS_DER_LEN) && lib.port == s.port);
    check("the code is the one the computer shows", strlen(seen_code) == 6 && !strcmp(seen_code, s.shown));
    check("its name as text alone", !strcmp(lib.name, "Stand-in library"));
    s.paired = false;
    s.decline = true;
    r = sl_pair(&me, "127.0.0.1", s.port, on_code, NULL, &stop, &lib, why, sizeof(why));
    check("turned down", r == SL_DECLINED && !strcmp(why, "Turned down on the computer."));
    s.decline = false;
    s.refuse = true;
    r = sl_pair(&me, "127.0.0.1", s.port, on_code, NULL, &stop, &lib, why, sizeof(why));
    check("refused, with why", r == SL_REFUSED && strstr(why, "on the computer's screen"));
    s.refuse = false;
    s.bad_commit = true;
    seen_code[0] = 0;
    r = sl_pair(&me, "127.0.0.1", s.port, on_code, NULL, &stop, &lib, why, sizeof(why));
    check("a commitment that doesn't match: stopped, with no code shown", r == SL_MISMATCH && !seen_code[0]);
    s.bad_commit = false;
    s.silent = true;
    pthread_t t;
    pthread_create(&t, NULL, stop_soon, (void *)&stop);
    long long at = ms();
    r = sl_pair(&me, "127.0.0.1", s.port, on_code, NULL, &stop, &lib, why, sizeof(why));
    pthread_join(t, NULL);
    check("given up here", r == SL_STOPPED && ms() - at < 2000);
    stop = false;
    s.silent = false;
    r = sl_pair(&me, "127.0.0.1", free_port(), on_code, NULL, &stop, &lib, why, sizeof(why));
    check("nobody there", r == SL_UNREACHABLE);
    r = sl_pair(&me, "no-such-host.invalid", 1234, on_code, NULL, &stop, &lib, why, sizeof(why));
    check("no such name", r == SL_UNREACHABLE);
    s.paired = false;
    SlLink l = {.fd = -1};
    r = sl_pair(&me, "127.0.0.1", s.port, on_code, NULL, &stop, &lib, why, sizeof(why));
    s.paired = false;
    puts("Hello:");
    r = sl_open(&l, &me, &lib, "127.0.0.1", s.port, &stop, why, sizeof(why));
    check("unpaired", r == SL_UNPAIRED && l.fd < 0);
    s.paired = true;
    s.other_id = true;
    r = sl_open(&l, &me, &lib, "127.0.0.1", s.port, &stop, why, sizeof(why));
    check("another library at the address", r == SL_MISMATCH && l.fd < 0);
    s.other_id = false;
    s.other_key = true;
    SlInfo info;
    r = sl_open(&l, &me, &lib, "127.0.0.1", s.port, &stop, why, sizeof(why));
    r = r ? r : sl_info(&l, &me, &info, why, sizeof(why));
    check("the right ID and another key: nothing opens", r != SL_OK && l.fd < 0);
    s.other_key = false;
    puts("Requests:");
    r = sl_open(&l, &me, &lib, "127.0.0.1", s.port, &stop, why, sizeof(why));
    check("connected", r == SL_OK);
    r = sl_info(&l, &me, &info, why, sizeof(why));
    check("info", r == SL_OK && !strcmp(info.library_id, "test-library") && info.tracks == 40000 && info.browse && info.search && info.art && info.pick &&
                      info.estimate && !info.no_pick[0]);
    check("the first message is info, with the player's ID", !strcmp(s.seen_first, "info") && !strcmp(s.asked_player, "R1-0123456789"));
    s.can_pick = false;
    r = sl_info(&l, &me, &info, why, sizeof(why));
    check("info again, as the computer's settings are now: noPick and why", r == SL_OK && !info.pick && !info.estimate && !strcmp(info.no_pick, "off") &&
                                                                          strstr(info.no_pick_why, "is off on"));
    s.can_pick = true;
    check("ping", sl_ping(&l, why, sizeof(why)) == SL_OK && s.pings == 1);
    check("watch", sl_watch(&l, why, sizeof(why)) == SL_OK && s.watches == 1);
    Doc d;
    int root_node;
    JW *w = sl_begin(&l, "browse");
    kv(w, "view", "albums");
    kn(w, "start", 3990);
    kn(w, "count", 50);
    r = sl_ask(&l, &d, &root_node, NULL, NULL, why, sizeof(why));
    int items = r ? -1 : j_get(&d, root_node, "items"), n = 0;
    for (int i = items >= 0 ? d.nodes[items].first : -1; i >= 0; i = d.nodes[i].next)
        n++;
    check("browse", r == SL_OK && n == 10 && j_long(&d, root_node, "total", 0) == 4000);
    if (!r)
        j_free(&d);
    w = sl_begin(&l, "browse");
    kv(w, "view", "album");
    kv(w, "of", "no such album");
    r = sl_ask(&l, &d, &root_node, NULL, NULL, why, sizeof(why));
    check("missing, and the connection goes on", r == SL_MISSING && l.fd >= 0 && !strcmp(why, "Nothing to browse there"));
    w = sl_begin(&l, "search");
    kv(w, "q", "a \"quoted\"\nline");
    kn(w, "count", 30);
    r = sl_ask(&l, &d, &root_node, NULL, NULL, why, sizeof(why));
    check("search", r == SL_OK);
    if (!r)
        j_free(&d);
    const uint8_t *jpeg;
    size_t jn = 0;
    r = sl_art(&l, "cover-1", 96, &jpeg, &jn, why, sizeof(why));
    check("art", r == SL_OK && jn == 3000 && jpeg[0] == 0x5a && jpeg[2999] == 0x5a);
    check("no art", sl_art(&l, "none", 96, &jpeg, &jn, why, sizeof(why)) == SL_MISSING && l.fd >= 0);
    SlEstimate e;
    const char *changes = "\"add\":{\"tracks\":[\"A\",\"B\"]},\"remove\":{\"albums\":[\"x|y\"]}";
    r = sl_estimate(&l, &me, "C0DE-1", changes, strlen(changes), &e, why, sizeof(why));
    check("estimate", r == SL_OK && e.tracks == 102 && e.copy == 2 && e.bytes == 5000000002LL && e.remove == 2 && e.free == 64000000000LL &&
                          e.room == 63000000000LL && e.fits && e.short_by == 0 && !strcmp(s.asked_card, "C0DE-1") && strstr(s.asked_changes, changes) &&
                          strstr(s.asked_changes, "\"playerID\":\"R1-0123456789\""));
    s.send_event = true;
    usleep(100000);
    check("an event while nothing is asked", sl_idle(&l) && l.library_changed);
    l.library_changed = false;
    puts("Answers that are wrong:");
    const struct {
        const char *what;
        volatile bool *flag;
    } BAD[] = {{"a frame too large", &s.huge}, {"more values than are taken", &s.nodes}, {"another answer's number", &s.wrong_id}, {"not JSON", &s.garbage}};
    for (size_t i = 0; i < sizeof(BAD) / sizeof(BAD[0]); i++) {
        if (l.fd < 0)
            sl_open(&l, &me, &lib, "127.0.0.1", s.port, &stop, why, sizeof(why));
        *BAD[i].flag = true;
        w = sl_begin(&l, "browse");
        kv(w, "view", "albums");
        r = sl_ask(&l, &d, &root_node, NULL, NULL, why, sizeof(why));
        check(BAD[i].what, r == SL_BROKEN && l.fd < 0);
        *BAD[i].flag = false;
    }
    r = sl_open(&l, &me, &lib, "127.0.0.1", s.port, &stop, why, sizeof(why));
    s.drop_after = 0;
    r = sl_ping(&l, why, sizeof(why));
    check("a connection cut", r == SL_BROKEN && l.fd < 0);
    check("nothing is asked of a closed one", sl_ping(&l, why, sizeof(why)) == SL_BROKEN && !sl_idle(&l));
    sl_close(&l);
    sl_save_libraries(home, &lib, 1);
    check("the library kept, and read back", sl_load(home, &me2, libs, &count, why, sizeof(why)) && count == 1 && !strcmp(libs[0].name, lib.name) &&
                                               libs[0].port == s.port && !memcmp(libs[0].key, lib.key, WS_DER_LEN));
    ws_key_free(me2.key);
    FILE *f = fopen(path, "w");
    fputs("short", f);
    fclose(f);
    me2 = (SlMe){0};
    check("a damaged key is a new one, and nothing is paired", sl_load(home, &me2, libs, &count, why, sizeof(why)) && count == 0 &&
                                                                 memcmp(ws_key_public(me.key), ws_key_public(me2.key), WS_DER_LEN));
    ws_key_free(me2.key);
    ws_key_free(me.key);
    s.quit = true;
    pthread_join(s.thread, NULL);
    close(s.listen_fd);
    usleep(100000);
    ws_key_free(s.key);
    free(s.asked_changes);
}

/* ---- 5. The service over it ---- */

static SharedState now;
static bool until(bool (*done)(void), int wait_ms) {
    long long end = ms() + wait_ms;
    for (;;) {
        shared_state(&now);
        if (done())
            return true;
        if (ms() > end)
            return false;
        usleep(10000);
    }
}
static unsigned ended_was, view_now;
static int row_now;
static SharedRow row;
static bool pair_ended(void) { return now.pair_ended != ended_was; }
static bool has_code(void) { return now.pairing == SHARED_PAIR_CODE; }
static bool is_open(void) { return now.phase == SHARED_OPEN; }
static bool is_lost(void) { return now.phase == SHARED_LOST; }
static bool has_total(void) { return shared_total(view_now, NULL, 0, NULL, 0) >= 0; }
static bool has_error(void) { return shared_total(view_now, NULL, 0, NULL, 0) == -2; }
static bool has_row(void) { return shared_row(view_now, row_now, &row); }
static bool got_estimate(void) { return now.estimate == SHARED_EST_GOT; }
static bool no_collect(void) { return !now.collecting; }
static bool not_picking(void) { return !now.info.pick; }
static bool done_finding(void) { return !now.finding; }

static void service(const char *root) {
    char home[300], why[240];
    Stand s;
    puts("The service:");
    stand_start(&s);
    snprintf(home, sizeof(home), "%s/home2", root);
    check("set up", shared_setup(home, "HiBy R1", "R1-0123456789", "lo", 15353));
    char address[64];
    snprintf(address, sizeof(address), "127.0.0.1:%d", s.port);
    check("an address that isn't one", !shared_pair_address("studio mac"));
    s.silent = true;
    shared_pair_address(address);
    check("the code on the screen", until(has_code, 3000) && !strcmp(now.pair_code, s.shown) && !strcmp(now.pair_name, "Stand-in library"));
    ended_was = now.pair_ended;
    shared_pair_cancel();
    check("given up", until(pair_ended, 2000) && now.pair_result == SL_STOPPED && now.pairing == SHARED_PAIR_NONE);
    s.silent = false;
    shared_state(&now);
    ended_was = now.pair_ended;
    shared_pair_address(address);
    check("paired", until(pair_ended, 5000) && now.pair_result == SL_OK);
    SharedLibrary list[SHARED_FOUND];
    int n = shared_libraries(list, SHARED_FOUND);
    check("listed as paired", n == 1 && list[0].paired && !list[0].here && !strcmp(list[0].id, "stand-1"));
    shared_open("stand-1");
    check("open", until(is_open, 5000) && now.info.pick && !strcmp(now.name, "Stand-in library") && s.watches == 1);
    s.can_pick = false;
    shared_info_again();
    check("its info again", until(not_picking, 2000) && !strcmp(now.info.no_pick, "off"));
    s.can_pick = true;
    view_now = shared_view(SHARED_ALBUMS, "");
    check("a view's rows counted", until(has_total, 3000) && shared_total(view_now, NULL, 0, NULL, 0) == 4000);
    check("the same view again", shared_view(SHARED_ALBUMS, NULL) == view_now);
    bool right = true;
    for (int i = 0; i < 4000 && right; i += 37) { /* all the way down, with more pages than are kept */
        row_now = i;
        char want[40];
        snprintf(want, sizeof(want), "Album %d", i);
        right = until(has_row, 3000) && row.type == ROW_ALBUM && !strcmp(row.title, want);
    }
    check("read all the way down, each row its own", right && s.pages >= 80);
    int pages = s.pages;
    row_now = 3999;
    check("what is kept isn't asked for again", until(has_row, 100) && s.pages == pages);
    row_now = 0;
    check("what was let go is", until(has_row, 2000) && s.pages == pages + 1);
    check("past its end there is nothing", !shared_row(view_now, 4000, &row) && !shared_row(view_now, -1, &row));
    /* Views: no more than are kept. */
    unsigned first = view_now;
    for (int i = 0; i < SHARED_VIEWS; i++) {
        char of[40];
        snprintf(of, sizeof(of), "Artist %d", i);
        view_now = shared_view(SHARED_ARTIST, of);
        row_now = 1;
        right = right && until(has_row, 2000);
    }
    check("views looked at longest ago are let go", right && shared_total(first, NULL, 0, NULL, 0) == -1 && shared_view(SHARED_ALBUMS, "") != first);
    char title[64];
    view_now = shared_view(SHARED_ALBUM, "Artist 3|Album 7");
    row_now = 2;
    check("an album's tracks", until(has_row, 2000) && row.type == ROW_TRACK && !strcmp(row.id, "0A5E0000-0000-4000-8000-000000000048") && row.duration == 241 &&
                                 shared_total(view_now, title, sizeof(title), NULL, 0) == 10 && !strcmp(title, "Artist 3|Album 7"));
    view_now = shared_view(SHARED_ALBUM, "gone");
    check("one that isn't there, with why", until(has_error, 2000) && shared_total(view_now, NULL, 0, why, sizeof(why)) == -2 && !strcmp(why, "Nothing to browse there"));
    view_now = shared_view(SHARED_PLAYLISTS, "");
    check("an empty one", until(has_total, 2000) && !shared_row(view_now, 0, &row));
    view_now = shared_view(SHARED_SEARCH, "blue");
    row_now = 33;
    check("a search: artists, albums, playlists and tracks one after another", until(has_row, 2000) && row.type == ROW_TRACK &&
                                                                                  shared_row(view_now, 3, &row) && row.type == ROW_ALBUM);
    check("no more of each than room is kept for", shared_total(view_now, NULL, 0, NULL, 0) <= 120);
    /* The library changed. */
    view_now = shared_view(SHARED_ARTISTS, "");
    row_now = 5;
    until(has_row, 2000);
    unsigned rows = now.rows;
    pages = s.pages;
    s.send_event = true;
    long long end = ms() + 3000;
    do {
        usleep(20000);
        shared_state(&now);
    } while (now.rows == rows && ms() < end);
    check("the library event: read again, the list keeping its length", now.rows != rows && shared_total(view_now, NULL, 0, NULL, 0) == ARTISTS &&
                                                                          until(has_row, 2000) && s.pages > pages);
    /* A connection lost. */
    int connections = s.connections;
    s.drop_after = 0;
    row_now = 900;
    check("a connection lost while reading is made again, and the rows come", until(has_row, 4000) && s.connections == connections + 1 && is_open());
    s.drop_after = 0;
    shared_info_again();
    usleep(600000);
    check("and lost while idle", until(is_open, 3000) && s.connections >= connections + 2);
    /* Answers that can't be read. */
    s.garbage = true;
    view_now = shared_view(SHARED_ARTIST, "Artist 77");
    check("an answer that can't be read, twice, is said and not asked for ever", until(has_error, 8000) && s.connections < connections + 8);
    s.garbage = false;
    until(is_open, 3000);
    shared_again(view_now);
    check("then tried again", until(has_total, 4000));
    s.plain_error = true;
    view_now = shared_view(SHARED_ARTIST, "Artist 78");
    check("a failure, with the computer's why", until(has_error, 3000) && shared_total(view_now, NULL, 0, why, sizeof(why)) == -2 && !strcmp(why, "The library is being read"));
    s.plain_error = false;
    /* Estimates. */
    const char *one = "\"add\":{\"tracks\":[\"A\"]}", *two = "\"add\":{\"tracks\":[\"A\",\"B\",\"C\"]}";
    s.slow_estimate_ms = 300;
    shared_estimate("CARD", one, strlen(one));
    usleep(100000);
    shared_estimate("CARD", two, strlen(two));
    check("an estimate asked again while one is made: the last one's answer", until(got_estimate, 3000) && now.room.copy == 3);
    s.slow_estimate_ms = 0;
    shared_estimate_clear();
    shared_state(&now);
    check("and cleared", now.estimate == SHARED_EST_NONE);
    /* A book's parts. */
    shared_collect(SHARED_BOOK, "A book 1", 10000);
    char *ids = NULL;
    int count = 0;
    check("a book's parts, more than a page of them", until(no_collect, 3000) && shared_collected(&ids, &count, why, sizeof(why)) && count == 450 &&
                                                        !strcmp(ids, "0A5E0000-0000-4000-8000-000000000000") && !strcmp(ids + 37 * 449, "0A5E0000-0000-4000-8000-0000000001C1"));
    free(ids);
    shared_collect(SHARED_BOOK, "A book 1", 100);
    ids = NULL;
    check("too many for what may be picked", until(no_collect, 3000) && shared_collected(&ids, &count, why, sizeof(why)) && count == -1 && !ids);
    /* Forgotten there. */
    s.paired = false;
    s.drop_after = 0;
    shared_info_again();
    check("forgotten on the computer", until(is_lost, 3000) && now.error == SL_UNPAIRED);
    ended_was = now.pair_ended;
    shared_pair_found("stand-1");
    check("paired again where it was", until(pair_ended, 5000) && now.pair_result == SL_OK && shared_libraries(list, SHARED_FOUND) == 1);
    shared_open("stand-1");
    check("and open again", until(is_open, 3000));
    shared_leave();
    usleep(300000);
    shared_state(&now);
    check("left", now.phase == SHARED_CLOSED);
    /* Found by mDNS on lo: what is said to the group there is heard. */
    shared_find(true);
    usleep(200000);
    shared_find(false);
    check("finding begun and ended", until(done_finding, 2000));
    shared_stop();
    check("stopped, and set up again with what was paired", shared_setup(home, "HiBy R1", "R1-0123456789", "lo", 15353) &&
                                                              shared_libraries(list, SHARED_FOUND) == 1);
    shared_forget("stand-1");
    check("forgotten here", shared_libraries(list, SHARED_FOUND) == 0);
    shared_stop();
    s.quit = true;
    pthread_join(s.thread, NULL);
    close(s.listen_fd);
    usleep(100000);
    ws_key_free(s.key);
    free(s.asked_changes);
}

/* ---- By hand ---- */

static void say_code(void *u, const char *six, const char *library) {
    (void)u;
    printf("TALK code %.3s %.3s for %s: allow it there\n", six, six + 3, library);
    fflush(stdout);
}
static int talk(const char *address, const char *home, const char *player, const char *card) {
    SlMe me = {0};
    SlLibrary libs[SL_LIBRARIES], lib = {0};
    int count, port;
    char host[64], why[240] = "";
    if (!sl_parse_address(address, host, sizeof(host), &port) || !sl_load(home, &me, libs, &count, why, sizeof(why))) {
        printf("TALK failed: %s\n", why);
        return 1;
    }
    snprintf(me.name, sizeof(me.name), "Firmware test tool");
    snprintf(me.player_id, sizeof(me.player_id), "%s", player);
    for (int i = 0; i < count; i++)
        if (!strcmp(libs[i].host, host) && libs[i].port == port)
            lib = libs[i];
    int r;
    if (!lib.id[0]) {
        r = sl_pair(&me, host, port, say_code, NULL, NULL, &lib, why, sizeof(why));
        printf("TALK pair %s %s\n", sl_word(r), r ? why : lib.name);
        if (r)
            return 1;
        libs[count < SL_LIBRARIES ? count++ : 0] = lib;
        sl_save_libraries(home, libs, count);
    }
    SlLink l;
    r = sl_open(&l, &me, &lib, host, port, NULL, why, sizeof(why));
    printf("TALK hello %s %s\n", sl_word(r), r ? why : "");
    if (r)
        return 1;
    SlInfo info;
    r = sl_info(&l, &me, &info, why, sizeof(why));
    printf("TALK info %s name=%s app=%s edition=%s version=%s library=%s tracks=%d browse=%d search=%d art=%d pick=%d estimate=%d noPick=%s (%s)\n",
           sl_word(r), info.name, info.app, info.edition, info.version, info.library_id, info.tracks, info.browse, info.search, info.art,
           info.pick, info.estimate, info.no_pick, info.no_pick_why);
    static const char *const VIEWS[] = {"home", "artists", "albums", "genres", "playlists", "books", "podcasts"};
    char album[SHARED_ID] = "", art[200] = "", track[SHARED_ID] = "";
    for (int i = 0; i < 8; i++) {
        Doc d;
        int root;
        JW *w = sl_begin(&l, "browse");
        kv(w, "view", i < 7 ? VIEWS[i] : "album");
        if (i == 7)
            kv(w, "of", album);
        kn(w, "start", 0);
        kn(w, "count", 50);
        r = sl_ask(&l, &d, &root, NULL, NULL, why, sizeof(why));
        printf("TALK browse %s %s %s", i < 7 ? VIEWS[i] : "album", sl_word(r), r ? why : "");
        if (!r) {
            int list = j_get(&d, root, "items"), first = list >= 0 ? d.nodes[list].first : -1;
            printf("title=%s total=%lld", j_str(&d, root, "title"), j_long(&d, root, "total", -1));
            if (first >= 0) {
                const char *id = j_str(&d, first, "id"), *a = j_str(&d, first, "art");
                printf(" first=%s id=%s", j_str(&d, first, "title"), id);
                if (i == 2) {
                    snprintf(album, sizeof(album), "%s", id ? id : "");
                    snprintf(art, sizeof(art), "%s", a ? a : "");
                }
                if (i == 7)
                    snprintf(track, sizeof(track), "%s", id ? id : "");
            }
            j_free(&d);
        }
        printf("\n");
        if (l.fd < 0)
            return 1;
    }
    Doc d;
    int root;
    JW *w = sl_begin(&l, "search");
    kv(w, "q", "a");
    kn(w, "count", 30);
    r = sl_ask(&l, &d, &root, NULL, NULL, why, sizeof(why));
    printf("TALK search %s\n", sl_word(r));
    if (!r)
        j_free(&d);
    const uint8_t *jpeg;
    size_t n = 0;
    r = sl_art(&l, art[0] ? art : "none", 96, &jpeg, &n, why, sizeof(why));
    printf("TALK art %s %zu bytes%s\n", sl_word(r), n, !r && n > 2 && jpeg[0] == 0xff && jpeg[1] == 0xd8 ? ", a JPEG" : "");
    printf("TALK watch %s\n", sl_word(sl_watch(&l, why, sizeof(why))));
    if (card) {
        SlEstimate e = {0};
        char changes[1200];
        snprintf(changes, sizeof(changes), "\"add\":{\"tracks\":[\"%s\"]},\"remove\":{}", track);
        r = sl_estimate(&l, &me, card, changes, strlen(changes), &e, why, sizeof(why));
        printf("TALK estimate %s %s tracks=%d copy=%d bytes=%lld remove=%d waiting=%d unknown=%d free=%lld room=%lld fits=%d short=%lld\n", sl_word(r),
               r ? why : "", e.tracks, e.copy, e.bytes, e.remove, e.waiting, e.unknown, e.free, e.room, e.fits, e.short_by);
    }
    sl_close(&l);
    ws_key_free(me.key);
    return 0;
}
static int find_mode(const char *interface) {
    sf_start(interface, 0);
    for (int i = 0; i < 20; i++) {
        SfLibrary l[SF_LIBRARIES];
        usleep(500000);
        int n = sf_list(l, SF_LIBRARIES);
        for (int k = 0; k < n && i % 6 == 5; k++)
            printf("FOUND %s (%s, %s) %s:%d, %d songs\n", l[k].name, l[k].app, l[k].edition, l[k].host, l[k].port, l[k].tracks);
    }
    sf_stop();
    return 0;
}

/* ---- The offers kept beside the libraries (WIFI.md, "The library, offered") ---- */

static void put_offers(const char *home, const char *text) {
    char path[512];
    snprintf(path, sizeof(path), "%s/offers.txt", home);
    FILE *f = fopen(path, "w");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

static void offers(const char *root) {
    char home[512];
    snprintf(home, sizeof(home), "%s/offers-home", root);
    char cmd[1100];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s' && mkdir -p '%s'", home, home);
    if (system(cmd)) {
        check("the offers folder was made", false);
        return;
    }
    SlOffer in[SL_OFFERS], out[SL_OFFERS];
    int n;

    puts("Offers");
    /* No file at all: an older player's folder, where everything was paired by code. */
    check("no file reads as no offers", sl_load_offers(home, out, SL_OFFERS) == 0);

    /* A round trip of each kind, what a pairing rests on and whether the offer is ended apart. */
    memset(in, 0, sizeof(in));
    snprintf(in[0].library, sizeof(in[0].library), "lib-made");
    snprintf(in[0].computer, sizeof(in[0].computer), "pc-1");
    snprintf(in[0].offer, sizeof(in[0].offer), "7f1b2c3d-0000-4000-8000-000000000001");
    in[0].rests = SL_RESTS_OFFER;
    snprintf(in[1].library, sizeof(in[1].library), "lib-ended");
    snprintf(in[1].computer, sizeof(in[1].computer), "pc-2");
    snprintf(in[1].offer, sizeof(in[1].offer), "7f1b2c3d-0000-4000-8000-000000000002");
    in[1].rests = SL_RESTS_NONE;
    in[1].ended = true;
    snprintf(in[2].library, sizeof(in[2].library), "lib-code");
    snprintf(in[2].computer, sizeof(in[2].computer), "pc-3");
    in[2].rests = SL_RESTS_CODE;
    /* Paired by code, and that computer's offer ended all the same: the two disagree, which is the whole point of
     * keeping them apart (WIFI.md, "Ending it"). */
    snprintf(in[3].library, sizeof(in[3].library), "lib-code-ended");
    snprintf(in[3].computer, sizeof(in[3].computer), "pc-4");
    snprintf(in[3].offer, sizeof(in[3].offer), "7f1b2c3d-0000-4000-8000-000000000004");
    in[3].rests = SL_RESTS_CODE;
    in[3].ended = true;
    /* Forgotten before any offer came: no computer, no offer, resting on nothing, ended. */
    snprintf(in[4].library, sizeof(in[4].library), "lib-forgotten-first");
    in[4].rests = SL_RESTS_NONE;
    in[4].ended = true;
    check("five kept", sl_save_offers(home, in, 5));
    n = sl_load_offers(home, out, SL_OFFERS);
    check("five read back", n == 5);
    bool same = n == 5;
    for (int i = 0; same && i < 5; i++)
        same = !strcmp(out[i].library, in[i].library) && !strcmp(out[i].computer, in[i].computer) &&
               !strcmp(out[i].offer, in[i].offer) && out[i].rests == in[i].rests && out[i].ended == in[i].ended;
    check("every field came back as it went", same);

    /* The format that shipped (PR 131) is on a real player: its three words still read as they did, which is what
     * the fifth field's absence means. */
    put_offers(home, "lib-made\tpc-1\t7f1b\tmade\nlib-code\tpc-2\t7f1c\tcode\nlib-gone\tpc-3\t7f1d\tended\n");
    n = sl_load_offers(home, out, SL_OFFERS);
    check("an older file's three lines read back", n == 3);
    check("made: resting on the offer, not ended", n == 3 && out[0].rests == SL_RESTS_OFFER && !out[0].ended);
    check("code: resting on the digits, not ended", n == 3 && out[1].rests == SL_RESTS_CODE && !out[1].ended);
    check("ended: resting on nothing, ended", n == 3 && out[2].rests == SL_RESTS_NONE && out[2].ended);

    /* The fifth field says ended-ness on its own, and is what tells the new state from the old word's. */
    put_offers(home, "lib-code\tpc-1\t7f1b\tcode\tended\nlib-made\tpc-2\t7f1c\tmade\tlive\n");
    n = sl_load_offers(home, out, SL_OFFERS);
    check("paired by code with its offer ended reads back", n == 2 && out[0].rests == SL_RESTS_CODE && out[0].ended);
    check("and a live offer beside it", n == 2 && out[1].rests == SL_RESTS_OFFER && !out[1].ended);
    put_offers(home, "lib-x\tpc-1\t7f1b\tcode\tsomething-else\n");
    n = sl_load_offers(home, out, SL_OFFERS);
    check("a fifth field that cannot be read is ended, resting on nothing",
          n == 1 && out[0].rests == SL_RESTS_NONE && out[0].ended);

    /* A line that cannot be read must not become a pairing: an offer remembered as ended has to survive damage,
     * so anything unreadable after the library is read as ended, never as made. */
    put_offers(home, "lib-made\tpc-1\t7f1b\tmade\nlib-half\n");
    n = sl_load_offers(home, out, SL_OFFERS);
    check("a line with only a library is kept", n == 2);
    check("and is read as ended, not made",
          n == 2 && !strcmp(out[1].library, "lib-half") && out[1].rests == SL_RESTS_NONE && out[1].ended);

    put_offers(home, "lib-odd\tpc-1\t7f1b\tsomething-else\n");
    n = sl_load_offers(home, out, SL_OFFERS);
    check("an unknown word is read as ended", n == 1 && out[0].rests == SL_RESTS_NONE && out[0].ended);

    put_offers(home, "\tpc-1\t7f1b\tmade\n");
    check("a line with no library is left out", sl_load_offers(home, out, SL_OFFERS) == 0);

    /* A library ID longer than the record is left out rather than cut short, which could otherwise end or make an
     * offer for a different library whose ID begins the same way. */
    {
        char line[400];
        memset(line, 'x', 200);
        line[200] = 0;
        char text[500];
        snprintf(text, sizeof(text), "%s\tpc-1\t7f1b\tmade\n", line);
        put_offers(home, text);
        check("an over-long library ID is left out", sl_load_offers(home, out, SL_OFFERS) == 0);
    }

    /* An over-long computer or offer leaves the record, and the record stays ended rather than made. */
    {
        char big[200];
        memset(big, 'y', sizeof(big) - 1);
        big[sizeof(big) - 1] = 0;
        char text[600];
        snprintf(text, sizeof(text), "lib-big\t%s\t7f1b\tmade\n", big);
        put_offers(home, text);
        n = sl_load_offers(home, out, SL_OFFERS);
        check("an over-long computer keeps the library", n == 1 && !strcmp(out[0].library, "lib-big"));
        check("with no computer, resting on nothing", n == 1 && !out[0].computer[0] && out[0].rests != SL_RESTS_OFFER);
    }

    /* Nothing kept is an empty file, not a missing one, so a cleared list stays cleared. */
    check("none kept", sl_save_offers(home, in, 0));
    check("and reads back as none", sl_load_offers(home, out, SL_OFFERS) == 0);
}

/* ---- Taking, refusing and forgetting an offer ---- */

static void an_offer(SharedOffer *o, const char *computer, const char *offer, const char *library, uint8_t keyb) {
    memset(o, 0, sizeof(*o));
    snprintf(o->computer, sizeof(o->computer), "%s", computer);
    snprintf(o->offer, sizeof(o->offer), "%s", offer);
    snprintf(o->library, sizeof(o->library), "%s", library);
    snprintf(o->name, sizeof(o->name), "A library");
    snprintf(o->app, sizeof(o->app), "windows");
    WsKey *k = fixed_key(keyb);
    const uint8_t *pub = k ? ws_key_public(k) : NULL;
    if (pub)
        memcpy(o->key, pub, WS_DER_LEN);
    ws_key_free(k);
}

static bool library_here(const char *home, const char *id) {
    SlLibrary libs[SL_LIBRARIES];
    SlMe m = {0};
    int n = 0;
    char why[160];
    if (!sl_load(home, &m, libs, &n, why, sizeof(why)))
        return false;
    bool found = false;
    for (int i = 0; i < n; i++)
        if (!strcmp(libs[i].id, id))
            found = true;
    ws_key_free(m.key);
    return found;
}

static void offer_rules(const char *root) {
    char home[512], cmd[1100];
    snprintf(home, sizeof(home), "%s/offer-rules", root);
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", home);
    if (system(cmd)) {
        check("the folder was cleared", false);
        return;
    }
    puts("An offer taken, refused and forgotten");
    if (!shared_setup(home, "A player", "r3proii-0001", NULL, 0)) {
        check("the listener was set up", false);
        return;
    }
    SharedOffer o;
    SharedOfferAnswer back;

    /* Taken: kept before the answer, and the answer carries the listener's own part. */
    an_offer(&o, "pc-1", "offer-1", "lib-1", 0x11);
    check("an offer is taken", shared_offer(&o, &back));
    check("the library is kept", library_here(home, "lib-1"));
    check("the answer names the listener", back.listener_id[0] && back.listener[0]);

    /* The same offer again changes nothing and is still ok: a lost answer is made good at the next connection. */
    check("the same offer again is ok", shared_offer(&o, &back));

    /* The same library at another key is never replaced by an offer: only six digits do that. */
    an_offer(&o, "pc-1", "offer-1", "lib-1", 0x22);
    check("the same library at another key is refused", !shared_offer(&o, &back));
    check("and the first key is still what is kept", library_here(home, "lib-1"));

    /* Another computer may not take over a library this one's offer paired. */
    an_offer(&o, "pc-2", "offer-2", "lib-1", 0x11);
    check("another computer's offer for it is refused", !shared_offer(&o, &back));

    /* Its parts, and a key that is one. */
    an_offer(&o, "pc-1", "offer-3", "lib-3", 0x33);
    memset(o.key, 0, sizeof(o.key));
    check("an offer whose key is not one is refused", !shared_offer(&o, &back));
    an_offer(&o, "", "offer-3", "lib-3", 0x33);
    check("an offer with no computer is refused", !shared_offer(&o, &back));
    an_offer(&o, "pc-1", "", "lib-3", 0x33);
    check("an offer with no offer is refused", !shared_offer(&o, &back));

    /* Forgetting the library ends that offer for good, however often it comes again. */
    shared_forget("lib-1");
    check("forgetting takes the library away", !library_here(home, "lib-1"));
    an_offer(&o, "pc-1", "offer-1", "lib-1", 0x11);
    check("the ended offer is refused", !shared_offer(&o, &back));
    /* A new offer is a new yes: the computer makes one only when its own user turns the switch off and on again,
     * so Forget must not shut the library out for good (WIFI.md, "Ending it"). This checked the opposite until
     * the Mac read it against the spec. */
    an_offer(&o, "pc-1", "offer-9", "lib-1", 0x11);
    check("a new offer after an ended one is taken", shared_offer(&o, &back));
    check("and the library is paired again", library_here(home, "lib-1"));
    /* Only the last offer is remembered, and whether that one is ended: WIFI.md keeps one, not a history. So the
     * superseded UUID is no longer known to be ended, and sending it again changes nothing, because the library is
     * paired at that key already. The computer only ever sends its current offer. */
    an_offer(&o, "pc-1", "offer-1", "lib-1", 0x11);
    check("a superseded offer changes nothing", shared_offer(&o, &back) && library_here(home, "lib-1"));

    /* One computer's ended offer says nothing about another's: records are kept for each computer and library. */
    shared_forget("lib-1");
    an_offer(&o, "pc-9", "offer-x", "lib-1", 0x11);
    check("another computer's offer after a Forget is taken", shared_offer(&o, &back));
    shared_forget("lib-1");

    /* A library forgotten before any offer came: the first that comes is ended as it comes, and the next is not. */
    shared_forget("lib-never");
    an_offer(&o, "pc-1", "offer-n", "lib-never", 0x44);
    check("an offer for a library forgotten first is refused", !shared_offer(&o, &back));
    an_offer(&o, "pc-1", "offer-n2", "lib-never", 0x44);
    check("but the next offer for it is taken", shared_offer(&o, &back));
    shared_forget("lib-never");

    /* Forgetting the computer takes the libraries its offers paired, and only those. */
    an_offer(&o, "pc-a", "offer-a", "lib-a", 0x55);
    check("a second computer's offer is taken", shared_offer(&o, &back));
    an_offer(&o, "pc-b", "offer-b", "lib-b", 0x66);
    check("a third computer's offer is taken", shared_offer(&o, &back));
    shared_forget_computer("pc-a");
    check("the computer's own library went", !library_here(home, "lib-a"));
    check("the other computer's library stayed", library_here(home, "lib-b"));
    an_offer(&o, "pc-a", "offer-a", "lib-a", 0x55);
    check("and its offer cannot pair it again", !shared_offer(&o, &back));
    /* The conformance case the single word could not hold. An offer is taken, its answer is lost on the way, the
     * library is paired by code before the computer tries again, and then the player forgets that computer: the
     * pairing rests on the six digits and stays, while the offer it was sent is ended. The computer, pairing for
     * sync again at the same keys, sends that same offer -- and WIFI.md answers refused. */
    {
        Stand s;
        stand_start(&s);
        char address[64];
        snprintf(address, sizeof(address), "127.0.0.1:%d", s.port);
        SharedOffer so;
        memset(&so, 0, sizeof(so));
        snprintf(so.computer, sizeof(so.computer), "pc-c");
        snprintf(so.offer, sizeof(so.offer), "offer-c");
        snprintf(so.library, sizeof(so.library), "stand-1");
        snprintf(so.name, sizeof(so.name), "Stand-in library");
        snprintf(so.app, sizeof(so.app), "mac");
        memcpy(so.key, ws_key_public(s.key), WS_DER_LEN);
        check("the stand-in library's own offer is taken", shared_offer(&so, &back) && library_here(home, "stand-1"));
        shared_state(&now);
        ended_was = now.pair_ended;
        shared_pair_address(address);
        check("and the same library paired by the six digits since", until(pair_ended, 8000) && now.pair_result == SL_OK);
        shared_forget_computer("pc-c");
        check("forgetting the computer leaves it paired, as the digits made it", library_here(home, "stand-1"));
        check("while that offer is ended: the same one again is refused", !shared_offer(&so, &back));
        /* A new offer is a new yes, as ever. It pairs nothing new -- the library is there at that key already. */
        snprintf(so.offer, sizeof(so.offer), "offer-c2");
        check("a new offer from it is taken", shared_offer(&so, &back) && library_here(home, "stand-1"));
        /* The six digits say what a pairing rests on, and nothing about whether an offer is ended: forgetting the
         * library ends offer-c2, pairing by code again leaves it ended, and the same one is still refused. "Only an
         * ended offer is refused for good" comes before "already paired at that key is left as it is", and
         * LibraryOfferBook.paired(library:) un-ends nothing either (the Mac, reading the two against each other,
         * 2026-12-03). The computer's own user makes a new offer by turning the switch off and on. */
        shared_forget("stand-1");
        shared_state(&now);
        ended_was = now.pair_ended;
        shared_pair_address(address);
        check("paired by the six digits once more",
              until(pair_ended, 8000) && now.pair_result == SL_OK && library_here(home, "stand-1"));
        check("which leaves that offer ended: the same one is still refused", !shared_offer(&so, &back));
        snprintf(so.offer, sizeof(so.offer), "offer-c3");
        check("while the next offer it makes is taken", shared_offer(&so, &back) && library_here(home, "stand-1"));
        s.quit = true;
        pthread_join(s.thread, NULL);
        close(s.listen_fd);
        ws_key_free(s.key);
        free(s.asked_changes);
    }

    /* An older build's file (PR 131's three words) read as it was written: "made" still binds that library to that
     * computer's offer, so another computer's offer for it is refused and its own is still live. */
    shared_stop();
    put_offers(home, "lib-old\tpc-old\toffer-old\tmade\n");
    check("set up again on an older file", shared_setup(home, "A player", "r3proii-0001", NULL, 0));
    an_offer(&o, "pc-new", "offer-new", "lib-old", 0x77);
    check("an older record still binds its library to the computer that offered it", !shared_offer(&o, &back));
    an_offer(&o, "pc-old", "offer-old", "lib-old", 0x77);
    check("and that computer's own offer is still live", shared_offer(&o, &back) && library_here(home, "lib-old"));

    shared_stop();
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc >= 4 && !strcmp(argv[1], "talk"))
        return talk(argv[2], argv[3], argc > 4 ? argv[4] : "", argc > 5 ? argv[5] : NULL);
    if (argc >= 2 && !strcmp(argv[1], "find"))
        return find_mode(argc > 2 ? argv[2] : NULL);
    if (argc < 2) {
        fprintf(stderr, "usage: %s <scratch folder> | talk <host:port> <home> [player ID] [card ID] | find [interface]\n", argv[0]);
        return 2;
    }
    vectors();
    mdns();
    wire(argv[1]);
    service(argv[1]);
    offers(argv[1]);
    offer_rules(argv[1]);
    printf(failures ? "shared-library: %d FAILED\n" : "shared-library: all good\n", failures);
    return failures ? 1 : 0;
}
