/* Wi-Fi sync's player end (D297) on the host, with libcrypto as the players have it (dlopen; 1.1 or 3):
 *
 *   cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -fsanitize=address,undefined -I src tools/wifi-sync-test.c \
 *      src/wifi_sync.c src/wifi_sync_crypto.c src/wifi_sync_mdns.c src/ws_json.c src/backup.c src/card_layout.c -ldl -lpthread \
 *      -Wl,--wrap=lstat,--wrap=fsync -o /tmp/wifi-sync-test
 *   /tmp/wifi-sync-test /tmp/wifi-sync tools/fixtures/named-backup-r1    the checks, in a folder of their own
 *   /tmp/wifi-sync-test serve <card> <home> [port]   a stand-in: the card served, every pairing taken, no mDNS
 *
 * The checks: sync-spec/WIFI.md's test values (keys, commitment, code, session keys, the first sealed frame), HKDF
 * against RFC 5869's first case, base64, the volume ID; the mDNS answers parsed back; then a computer written here in
 * C against the real service on 127.0.0.1: pairing (confirmed, turned down, unanswered, refused), hello (unpaired,
 * another key, a changed frame), every request of WIFI.md's table with its refusals, a sync's plan and done handed to
 * the "interface thread", a backup taken in (D460), bye, Disconnect and Reconnect here, Forget. */
#include "backup.h"
#include "wifi_sync.h"
#include "wifi_sync_crypto.h"
#include "wifi_sync_mdns.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static int failures;
static void check(const char *what, bool ok) {
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failures++;
}

static void hex_of(const uint8_t *p, size_t n, char *out) { ws_hex(p, n, out); }
static WsKey *fixed_key(uint8_t b) {
    uint8_t raw[32];
    memset(raw, b, sizeof(raw));
    return ws_key_from_raw(raw);
}

/* ---- 1. The protocol's own values ---- */

static void vectors(void) {
    puts("The test values (WIFI.md):");
    char why[160];
    check("libcrypto opened", ws_crypto_ready(why, sizeof(why)));
    WsKey *c = fixed_key(0x11), *p = fixed_key(0x22), *ce = fixed_key(0x33), *pe = fixed_key(0x44);
    char b64[200], hex[200];
    ws_base64(ws_key_public(c), WS_DER_LEN, b64);
    check("the computer's key", !strcmp(b64, "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEAhfmF/C2RDkoJ4+WmZ5pojpPLBUr321s32bluAKC1O0ZSn3ry5dxLS3aPKhaqHZaVvRfx1hZllLyiXxlMG5XlA=="));
    ws_base64(ws_key_public(p), WS_DER_LEN, b64);
    check("the player's key", !strcmp(b64, "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAE1lqTl3yqPRsIGFL/V6eeRl8WYFdzBLrq1QXdOkhYnPNQGF6JU3LfYiHqOhN1V+Rz/dtnVfBb1QfDxTP86ckShQ=="));
    uint8_t nc[16], np[16], d[32], ck[32], pk[32], ck2[32], pk2[32], raw[32];
    memset(nc, 0xa1, 16);
    memset(np, 0xb2, 16);
    ws_commitment(ws_key_public(p), ws_key_public(c), np, d);
    hex_of(d, 32, hex);
    check("the commitment", !strcmp(hex, "74e5b579542735ef41a69677bfd2450dde8f81332b4eacb43a8f66283d348526"));
    check("the code", ws_pairing_code(ws_key_public(c), ws_key_public(p), nc, np) == 582939);
    bool made = ws_session_keys(c, ws_key_public(p), ce, ws_key_public(pe), nc, np, ck, pk) &&
                ws_session_keys(p, ws_key_public(c), pe, ws_key_public(ce), nc, np, ck2, pk2);
    hex_of(ck, 32, hex);
    check("computer to player key", made && !strcmp(hex, "ef0021d0b9e13f0cba2c4613441208deaefa4d652ffb6753da0bdb840a0b173f"));
    hex_of(pk, 32, hex);
    check("player to computer key", made && !strcmp(hex, "cc959d69334f9bf0c40f517c65550687a3a296db1094836e18d1670274713592"));
    check("both ends make the same keys", !memcmp(ck, ck2, 32) && !memcmp(pk, pk2, 32));
    uint8_t frame[44] = {0, 0, 0, 40, 0, 0, 0, 20};
    memcpy(frame + 8, "{\"id\":0,\"op\":\"info\"}", 20);
    ws_seal(ck, 0, frame, frame + 4, 24, frame + 28);
    char fh[100];
    hex_of(frame, 44, fh);
    check("the first sealed frame", !strcmp(fh, "00000028f3af2e78ac63cd092a93bef650e456073bc3dadc1e6edeeb6818e601c57f29720f2325e69556fec0"));
    uint8_t copy[44];
    memcpy(copy, frame, 44);
    check("it opens", ws_open(ck, 0, copy, copy + 4, 24, copy + 28) && !memcmp(copy + 8, "{\"id\":0,\"op\":\"info\"}", 20));
    memcpy(copy, frame, 44);
    check("not with the next counter", !ws_open(ck, 1, copy, copy + 4, 24, copy + 28));
    memcpy(copy, frame, 44);
    copy[3] ^= 1; /* the length is the additional data */
    check("not with its length changed", !ws_open(ck, 0, copy, copy + 4, 24, copy + 28));
    memcpy(copy, frame, 44);
    copy[20] ^= 0x80;
    check("not with a bit changed", !ws_open(ck, 0, copy, copy + 4, 24, copy + 28));
    check("not with the other direction's key", (memcpy(copy, frame, 44), !ws_open(pk, 0, copy, copy + 4, 24, copy + 28)));
    check("a key's raw bytes come back", ws_key_raw(p, raw) && raw[0] == 0x22 && raw[31] == 0x22);
    /* RFC 5869, A.1 */
    uint8_t ikm[22], salt[13], info[10], okm[42];
    memset(ikm, 0x0b, sizeof(ikm));
    for (int i = 0; i < 13; i++)
        salt[i] = (uint8_t)i;
    for (int i = 0; i < 10; i++)
        info[i] = (uint8_t)(0xf0 + i);
    ws_hkdf_sha256(ikm, sizeof(ikm), salt, sizeof(salt), info, sizeof(info), okm, sizeof(okm));
    hex_of(okm, sizeof(okm), hex);
    check("HKDF-SHA256, RFC 5869 A.1", !strcmp(hex, "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865"));
    /* Keys that aren't */
    uint8_t bad[WS_DER_LEN];
    memcpy(bad, ws_key_public(p), WS_DER_LEN);
    bad[WS_DER_LEN - 1] ^= 1; /* off the curve */
    check("a point off the curve refused", !ws_public_ok(bad, WS_DER_LEN) && ws_public_ok(ws_key_public(p), WS_DER_LEN));
    check("a key of the wrong length refused", !ws_public_ok(ws_key_public(p), WS_DER_LEN - 1));
    uint8_t zero[32] = {0}, n_order[32];
    check("a private key of zero refused", ws_key_from_raw(zero) == NULL);
    memset(n_order, 0xff, sizeof(n_order)); /* above the order */
    check("a private key over the order refused", ws_key_from_raw(n_order) == NULL);
    WsKey *fresh = ws_key_new(), *fresh2 = ws_key_new();
    check("new keys, each its own", fresh && fresh2 && memcmp(ws_key_public(fresh), ws_key_public(fresh2), WS_DER_LEN));
    /* Base64 */
    uint8_t back[8];
    char t[16];
    ws_base64((const uint8_t *)"ab", 2, t);
    check("base64 with padding", !strcmp(t, "YWI=") && ws_unbase64("YWI=", back, sizeof(back)) == 2 && !memcmp(back, "ab", 2));
    check("base64 refused", ws_unbase64("YW=I", back, sizeof(back)) < 0 && ws_unbase64("YWI", back, sizeof(back)) < 0 &&
                                ws_unbase64("Y*I=", back, sizeof(back)) < 0 && ws_unbase64("YWJjZGVmZ2hp", back, 4) < 0);
    ws_key_free(c);
    ws_key_free(p);
    ws_key_free(ce);
    ws_key_free(pe);
    ws_key_free(fresh);
    ws_key_free(fresh2);
    /* The volume ID */
    uint8_t sector[512] = {0};
    char id[16], fs[8];
    memcpy(sector + 3, "EXFAT   ", 8);
    sector[100] = 0xd3, sector[101] = 0x91, sector[102] = 0xe2, sector[103] = 0x9c;
    check("an exFAT card's volume ID", wifi_sync_volume(sector, id, sizeof(id), fs, sizeof(fs)) && !strcmp(id, "9CE2-91D3") && !strcmp(fs, "exfat"));
    memset(sector, 0, sizeof(sector));
    memcpy(sector + 82, "FAT32   ", 8);
    sector[67] = 0x78, sector[68] = 0x56, sector[69] = 0x34, sector[70] = 0x12;
    check("a FAT32 card's", wifi_sync_volume(sector, id, sizeof(id), fs, sizeof(fs)) && !strcmp(id, "1234-5678") && !strcmp(fs, "vfat"));
    memset(sector, 0, sizeof(sector));
    check("neither", !wifi_sync_volume(sector, id, sizeof(id), fs, sizeof(fs)));
}

/* ---- 2. mDNS ---- */

static int q_name(uint8_t *b, int at, const char *const *labels, int n) {
    for (int i = 0; i < n; i++) {
        size_t l = strlen(labels[i]);
        b[at++] = (uint8_t)l;
        memcpy(b + at, labels[i], l);
        at += (int)l;
    }
    b[at++] = 0;
    return at;
}
/* A response read back: each record's type and TTL, the PTR's target's first label, SRV's port, TXT, A. */
typedef struct {
    int answers, additional, questions;
    int types[16];
    unsigned ttls[16];
    unsigned id;
    char ptr_first[64], txt[512];
    unsigned srv_port;
    uint32_t a;
} Parsed;
static int skip_name(const uint8_t *b, int len, int at, char *first, size_t first_size) {
    bool firsts = true;
    while (at < len) {
        uint8_t n = b[at];
        if (!n)
            return at + 1;
        if ((n & 0xc0) == 0xc0)
            return at + 2;
        if (firsts && first) {
            snprintf(first, first_size, "%.*s", n, (const char *)b + at + 1);
            firsts = false;
        }
        at += 1 + n;
    }
    return -1;
}
static bool parse(const uint8_t *b, int len, Parsed *p) {
    memset(p, 0, sizeof(*p));
    if (len < 12)
        return false;
    p->id = (unsigned)b[0] << 8 | b[1];
    p->questions = b[4] << 8 | b[5];
    p->answers = b[6] << 8 | b[7];
    p->additional = b[10] << 8 | b[11];
    int at = 12;
    for (int i = 0; i < p->questions; i++) {
        at = skip_name(b, len, at, NULL, 0);
        if (at < 0)
            return false;
        at += 4;
    }
    for (int i = 0; i < p->answers + p->additional && i < 16; i++) {
        at = skip_name(b, len, at, NULL, 0);
        if (at < 0 || at + 10 > len)
            return false;
        int type = b[at] << 8 | b[at + 1];
        unsigned ttl = (unsigned)b[at + 4] << 24 | (unsigned)b[at + 5] << 16 | (unsigned)b[at + 6] << 8 | b[at + 7];
        int rl = b[at + 8] << 8 | b[at + 9];
        at += 10;
        p->types[i] = type;
        p->ttls[i] = ttl;
        if (type == 12)
            skip_name(b, len, at, p->ptr_first, sizeof(p->ptr_first));
        if (type == 33)
            p->srv_port = (unsigned)b[at + 4] << 8 | b[at + 5];
        if (type == 16) {
            size_t o = 0;
            for (int k = at; k < at + rl;) {
                int sl = b[k];
                o += (size_t)snprintf(p->txt + o, sizeof(p->txt) - o, "%.*s;", sl, (const char *)b + k + 1);
                k += 1 + sl;
            }
        }
        if (type == 1)
            memcpy(&p->a, b + at, 4);
        at += rl;
    }
    return at == len;
}
static bool has_type(const Parsed *p, int type) {
    for (int i = 0; i < p->answers + p->additional && i < 16; i++)
        if (p->types[i] == type)
            return true;
    return false;
}

static void mdns(void) {
    puts("Found on the network (mDNS):");
    const char *txt[] = {"v=1", "id=HiBy-R1-ABC123", "model=HiBy R1", "name=HiBy R1", "storage=9CE2-91D3"};
    WsMdnsSetup s = {.instance = "HiBy-R1-ABC123", .host = "oasis-HiBy-R1-ABC123", .port = 40123};
    ws_mdns_test_names(&s, txt, 5);
    uint32_t addr = inet_addr("192.168.1.20");
    uint8_t q[512], out[1500];
    const char *service[] = {"_oasis-sync", "_tcp", "local"};
    int n = q_name(q + 12, 0, service, 3) + 12;
    memset(q, 0, 12);
    q[5] = 1; /* one question */
    q[n++] = 0, q[n++] = 12, q[n++] = 0, q[n++] = 1; /* PTR, IN */
    bool unicast;
    Parsed p;
    int len = ws_mdns_answer(q, n, true, addr, out, sizeof(out), &unicast);
    check("PTR asked: PTR, SRV, TXT and A, to the group", len > 0 && parse(out, len, &p) && !unicast && p.answers == 1 &&
                                                               p.additional == 3 && has_type(&p, 12) && has_type(&p, 33) &&
                                                               has_type(&p, 16) && has_type(&p, 1));
    check("the instance, the port, the address", !strcmp(p.ptr_first, "HiBy-R1-ABC123") && p.srv_port == 40123 && p.a == addr);
    check("the TXT record", !strcmp(p.txt, "v=1;id=HiBy-R1-ABC123;model=HiBy R1;name=HiBy R1;storage=9CE2-91D3;"));
    q[n - 2] |= 0x80; /* QU */
    len = ws_mdns_answer(q, n, true, addr, out, sizeof(out), &unicast);
    check("asked to answer it alone: unicast", len > 0 && unicast);
    q[n - 2] &= 0x7f;
    q[0] = 0x12, q[1] = 0x34;
    len = ws_mdns_answer(q, n, false, addr, out, sizeof(out), &unicast);
    check("a one-shot querier: its ID and question back, unicast, 10 s", len > 0 && parse(out, len, &p) && unicast && p.id == 0x1234 &&
                                                                         p.questions == 1 && p.ttls[0] == 10);
    const char *other[] = {"_raop", "_tcp", "local"};
    n = q_name(q + 12, 0, other, 3) + 12;
    q[n++] = 0, q[n++] = 12, q[n++] = 0, q[n++] = 1;
    check("another service: nothing said", ws_mdns_answer(q, n, true, addr, out, sizeof(out), &unicast) == 0);
    const char *host[] = {"OASIS-hiby-r1-abc123", "local"}; /* any case */
    n = q_name(q + 12, 0, host, 2) + 12;
    q[n++] = 0, q[n++] = 1, q[n++] = 0, q[n++] = 1;
    len = ws_mdns_answer(q, n, true, addr, out, sizeof(out), &unicast);
    check("the host's A, in any case", len > 0 && parse(out, len, &p) && p.answers == 1 && p.types[0] == 1 && p.a == addr);
    const char *inst[] = {"HiBy-R1-ABC123", "_oasis-sync", "_tcp", "local"};
    n = q_name(q + 12, 0, inst, 4) + 12;
    q[n++] = 0, q[n++] = 16, q[n++] = 0, q[n++] = 1;
    len = ws_mdns_answer(q, n, true, addr, out, sizeof(out), &unicast);
    check("the instance's TXT", len > 0 && parse(out, len, &p) && p.types[0] == 16 && strstr(p.txt, "id=HiBy-R1-ABC123"));
    const char *meta[] = {"_services", "_dns-sd", "_udp", "local"};
    n = q_name(q + 12, 0, meta, 4) + 12;
    q[n++] = 0, q[n++] = 12, q[n++] = 0, q[n++] = 1;
    len = ws_mdns_answer(q, n, true, addr, out, sizeof(out), &unicast);
    check("the list of services", len > 0 && parse(out, len, &p) && p.types[0] == 12 && !strcmp(p.ptr_first, "_oasis-sync"));
    /* A question with a pointer in it: answered, and its name followed. */
    n = 12 + q_name(q + 12, 0, service, 3);
    int first_end = n;
    q[n++] = 0, q[n++] = 33, q[n++] = 0, q[n++] = 1; /* SRV of the service itself: nothing */
    q[n++] = 0xc0, q[n++] = 12;                       /* a pointer to the first name */
    q[n++] = 0, q[n++] = 12, q[n++] = 0, q[n++] = 1;
    q[5] = 2;
    len = ws_mdns_answer(q, n, false, addr, out, sizeof(out), &unicast);
    check("a compressed question: answered, its name written out again", len > 0 && parse(out, len, &p) && p.questions == 1 &&
                                                                          has_type(&p, 12) && first_end > 12);
    q[5] = 1;
    q[2] = 0x84; /* a response, not a question */
    check("a response is never answered", ws_mdns_answer(q, n, true, addr, out, sizeof(out), &unicast) == 0);
    q[2] = 0;
    check("nothing said with no address", ws_mdns_answer(q, n, true, 0, out, sizeof(out), &unicast) == 0);
    len = ws_mdns_announcement(addr, true, out, sizeof(out));
    bool zero = len > 0 && parse(out, len, &p) && p.answers == 4;
    for (int i = 0; zero && i < 4; i++)
        zero = p.ttls[i] == 0;
    check("goodbye: every record with a TTL of 0", zero);
    len = ws_mdns_announcement(addr, false, out, sizeof(out));
    check("said unasked: every record", len > 0 && parse(out, len, &p) && p.answers == 4 && p.ttls[1] == 120);
    /* Truncated and looping packets */
    uint8_t loop[40] = {0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0xc0, 12, 0, 12, 0, 1};
    check("a pointer that loops: nothing, no hang", ws_mdns_answer(loop, 18, true, addr, out, sizeof(out), &unicast) == 0);
    check("a packet cut short: nothing", ws_mdns_answer(q, 14, true, addr, out, sizeof(out), &unicast) == 0);
}

/* ---- 3. A computer, written here ---- */

typedef struct {
    int fd;
    uint8_t send[32], receive[32];
    uint64_t sent, received;
} Link;

static int dial(int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    struct timeval t = {.tv_sec = 20};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof(t));
    if (connect(fd, (struct sockaddr *)&a, sizeof(a))) {
        close(fd);
        return -1;
    }
    return fd;
}
static bool all_in(int fd, void *p, size_t n) {
    uint8_t *b = p;
    while (n) {
        ssize_t r = recv(fd, b, n, 0);
        if (r <= 0)
            return false;
        b += r;
        n -= (size_t)r;
    }
    return true;
}
static void be(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v;
}
static uint32_t rbe(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static bool plain_out(int fd, const char *json) {
    uint8_t l[4];
    be(l, (uint32_t)strlen(json));
    return send(fd, l, 4, MSG_NOSIGNAL) == 4 && send(fd, json, strlen(json), MSG_NOSIGNAL) == (ssize_t)strlen(json);
}
static char *plain_in(int fd) {
    uint8_t l[4];
    if (!all_in(fd, l, 4))
        return NULL;
    uint32_t n = rbe(l);
    char *s = n < (1 << 20) ? malloc(n + 1) : NULL;
    if (!s || !all_in(fd, s, n)) {
        free(s);
        return NULL;
    }
    s[n] = 0;
    return s;
}
/* A JSON string's value, the first after "key": (good enough for the answers here, which escape nothing). */
static bool field(const char *json, const char *key, char *out, size_t size) {
    char k[64];
    snprintf(k, sizeof(k), "\"%s\":", key);
    const char *at = json ? strstr(json, k) : NULL;
    if (!at)
        return false;
    at += strlen(k);
    if (*at == '"') {
        const char *e = strchr(at + 1, '"');
        snprintf(out, size, "%.*s", e ? (int)(e - at - 1) : 0, at + 1);
    } else {
        size_t n = strcspn(at, ",}]");
        snprintf(out, size, "%.*s", (int)n, at);
    }
    return true;
}
static long long num(const char *json, const char *key) {
    char v[64];
    return field(json, key, v, sizeof(v)) ? atoll(v) : -999;
}
static bool is(const char *json, const char *key, const char *value) {
    char v[600];
    return field(json, key, v, sizeof(v)) && !strcmp(v, value);
}

static bool sealed_out(Link *l, const char *json, const void *data, size_t dn) {
    size_t jn = strlen(json), pn = 4 + jn + dn;
    uint8_t *f = malloc(4 + pn + 16);
    be(f, (uint32_t)(pn + 16));
    be(f + 4, (uint32_t)jn);
    memcpy(f + 8, json, jn);
    if (dn)
        memcpy(f + 8 + jn, data, dn);
    bool ok = ws_seal(l->send, l->sent++, f, f + 4, pn, f + 4 + pn) && send(l->fd, f, 4 + pn + 16, MSG_NOSIGNAL) == (ssize_t)(4 + pn + 16);
    free(f);
    return ok;
}
/* The answer: its JSON (malloc'd), its bytes in *data (malloc'd, *dn of them). NULL when it didn't come or open. */
static char *sealed_in(Link *l, uint8_t **data, size_t *dn) {
    uint8_t len[4];
    if (data)
        *data = NULL;
    if (!all_in(l->fd, len, 4))
        return NULL;
    uint32_t n = rbe(len);
    if (n < 20 || n > (9 << 20))
        return NULL;
    uint8_t *b = malloc(n);
    if (!all_in(l->fd, b, n) || !ws_open(l->receive, l->received++, len, b, n - 16, b + n - 16)) {
        free(b);
        return NULL;
    }
    uint32_t jn = rbe(b);
    char *json = malloc(jn + 1);
    memcpy(json, b + 4, jn);
    json[jn] = 0;
    if (data) {
        *dn = n - 16 - 4 - jn;
        *data = malloc(*dn + 1);
        memcpy(*data, b + 4 + jn, *dn);
    }
    free(b);
    return json;
}
static char *ask(Link *l, const char *fmt, ...) {
    char json[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(json, sizeof(json), fmt, ap);
    va_end(ap);
    if (!sealed_out(l, json, NULL, 0))
        return NULL;
    return sealed_in(l, NULL, NULL);
}
static bool ask_ok(Link *l, const char *fmt, ...) {
    char json[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(json, sizeof(json), fmt, ap);
    va_end(ap);
    char *a = sealed_out(l, json, NULL, 0) ? sealed_in(l, NULL, NULL) : NULL;
    bool ok = a && strstr(a, "\"ok\":true");
    free(a);
    return ok;
}
/* The error an answer gives, "" for none. */
static const char *error_of(Link *l, const char *fmt, ...) {
    static char e[64];
    char json[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(json, sizeof(json), fmt, ap);
    va_end(ap);
    char *a = sealed_out(l, json, NULL, 0) ? sealed_in(l, NULL, NULL) : NULL;
    e[0] = 0;
    if (!a)
        snprintf(e, sizeof(e), "closed");
    else if (!field(a, "error", e, sizeof(e)))
        e[0] = 0;
    free(a);
    return e;
}

typedef struct {
    WsKey *key;
    const char *id, *name;
    uint8_t player_key[WS_DER_LEN];
} Computer;

/* Pairing, as Oasis Core on a computer does it (LauncherCard.cs Pair). Returns the code shown, or -1 with *why. */
static int pair(int port, Computer *c, char *why, size_t size) {
    int fd = dial(port);
    char b64[200], json[600], v[200];
    ws_base64(ws_key_public(c->key), WS_DER_LEN, b64);
    snprintf(json, sizeof(json), "{\"op\":\"pair\",\"v\":1,\"computer\":\"%s\",\"computerID\":\"%s\",\"key\":\"%s\"}", c->name, c->id, b64);
    char *r1 = fd >= 0 && plain_out(fd, json) ? plain_in(fd) : NULL;
    int code = -1;
    uint8_t pkey[100], commit[40], np[20], nc[16], want[32];
    if (!r1 || !strstr(r1, "\"ok\":true")) {
        snprintf(why, size, "%s", r1 && field(r1, "why", v, sizeof(v)) ? v : "no answer");
        goto out;
    }
    if (!field(r1, "key", v, sizeof(v)) || ws_unbase64(v, pkey, sizeof(pkey)) != WS_DER_LEN || !field(r1, "commit", v, sizeof(v)) ||
        ws_unbase64(v, commit, sizeof(commit)) != 32) {
        snprintf(why, size, "an answer without its parts");
        goto out;
    }
    ws_random(nc, sizeof(nc));
    ws_base64(nc, 16, b64);
    snprintf(json, sizeof(json), "{\"nonce\":\"%s\"}", b64);
    free(r1);
    r1 = plain_out(fd, json) ? plain_in(fd) : NULL;
    if (!r1 || !field(r1, "nonce", v, sizeof(v)) || ws_unbase64(v, np, sizeof(np)) != 16) {
        snprintf(why, size, "no nonce");
        goto out;
    }
    ws_commitment(pkey, ws_key_public(c->key), np, want);
    if (memcmp(want, commit, 32)) {
        snprintf(why, size, "the commitment doesn't match");
        goto out;
    }
    code = ws_pairing_code(ws_key_public(c->key), pkey, nc, np);
    free(r1);
    r1 = plain_in(fd);
    if (!r1 || !strstr(r1, "\"paired\":true")) {
        snprintf(why, size, "%s", r1 && field(r1, "why", v, sizeof(v)) ? v : "no answer");
        code = -1;
        goto out;
    }
    memcpy(c->player_key, pkey, WS_DER_LEN);
out:
    free(r1);
    if (fd >= 0)
        close(fd);
    return code;
}

/* hello, as LauncherClient.Hello does it, then info. Link fd -1 with why when refused. */
static Link hello(int port, Computer *c, char *why, size_t size) {
    Link l = {.fd = dial(port)};
    WsKey *eph = ws_key_new();
    uint8_t nc[16], np[20], theirs[100];
    char b64[200], b64n[40], json[600], v[200];
    ws_random(nc, 16);
    ws_base64(ws_key_public(eph), WS_DER_LEN, b64);
    ws_base64(nc, 16, b64n);
    snprintf(json, sizeof(json), "{\"op\":\"hello\",\"v\":1,\"computerID\":\"%s\",\"eph\":\"%s\",\"nonce\":\"%s\"}", c->id, b64, b64n);
    char *r = l.fd >= 0 && plain_out(l.fd, json) ? plain_in(l.fd) : NULL;
    if (!r || !strstr(r, "\"ok\":true") || !field(r, "eph", v, sizeof(v)) || ws_unbase64(v, theirs, sizeof(theirs)) != WS_DER_LEN ||
        !field(r, "nonce", v, sizeof(v)) || ws_unbase64(v, np, sizeof(np)) != 16 ||
        !ws_session_keys(c->key, c->player_key, eph, theirs, nc, np, l.send, l.receive)) {
        snprintf(why, size, "%s", r && field(r, "error", v, sizeof(v)) ? v : "no answer");
        if (l.fd >= 0)
            close(l.fd);
        l.fd = -1;
    }
    free(r);
    ws_key_free(eph);
    return l;
}

/* ---- The "interface thread" ---- */

static volatile bool main_running = true;
static int snapshots, dones, done_n;
static char done_first[256], done_computer[96];
static WifiSyncProgress done_what;
static void main_snapshot(void *u) {
    (void)u;
    snapshots++;
}
static WifiSyncState at_step[WIFI_SYNC_STEPS]; /* what the screen would have said as each step ran */
static bool main_done(void *u, const char *computer, char (*changed)[256], int n, const WifiSyncProgress *what, int step, WifiSyncTook *took) {
    (void)u;
    wifi_sync_state(&at_step[step]);
    if (step == 0) {
        *took = (WifiSyncTook){7, 2, 1};
        return true;
    }
    dones++;
    done_n = n;
    snprintf(done_first, sizeof(done_first), "%s", n > 0 ? changed[0] : "");
    snprintf(done_computer, sizeof(done_computer), "%s", computer);
    done_what = *what;
    return false;
}
/* Standing in for the listener: pairing again for sync at another key counts as forgetting that computer, and only
 * a pairing that completes does (WIFI.md, "Ending it"). */
static int rekeyed;
static char rekeyed_id[64];
static void main_unpaired(const char *computer) {
    rekeyed++;
    snprintf(rekeyed_id, sizeof(rekeyed_id), "%s", computer);
}
static void *main_thread(void *u) {
    (void)u;
    WifiSyncMain m = {.snapshot = main_snapshot, .done = main_done};
    while (main_running) {
        wifi_sync_main(&m);
        usleep(5000);
    }
    return NULL;
}
/* Taking a backup in (D460), on the card served, as session.c does it; or what the player says before it looks. */
static const char *take_card, *take_says;
static bool main_take(const char *name, char *why, size_t why_size) {
    BackupPlaces p = {.card = take_card};
    if (take_says)
        snprintf(why, why_size, "%s", take_says);
    return !take_says && backup_take_in(&p, name, why, why_size);
}
/* The listener on the player: answers the next pairing shown. */
static int answer_with = -1;
static void *answerer(void *u) {
    (void)u;
    for (int i = 0; i < 400; i++) {
        WifiSyncState s;
        wifi_sync_state(&s);
        if (s.pairing) {
            if (answer_with >= 0)
                wifi_sync_pair_answer(answer_with == 1);
            return NULL;
        }
        usleep(10000);
    }
    return NULL;
}

static void put(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    fputs(text, f);
    fclose(f);
}
static bool exists(const char *path) {
    struct stat st;
    return !stat(path, &st);
}
static long long size_of(const char *path) {
    struct stat st;
    return stat(path, &st) ? -1 : st.st_size;
}

/* A write in chunks, as SendChunks does: the last says size and SHA-256. */
static char *write_file(Link *l, const char *path, const uint8_t *b, size_t n, size_t chunk, const char *hash_override) {
    WsSha256 h;
    uint8_t d[32];
    char hex[65], json[1024];
    ws_sha256_begin(&h);
    ws_sha256_add(&h, b, n);
    ws_sha256_end(&h, d);
    ws_hex(d, 32, hex);
    size_t off = 0;
    char *a = NULL;
    do {
        size_t take = n - off < chunk ? n - off : chunk;
        bool last = off + take == n;
        if (last)
            snprintf(json, sizeof(json), "{\"op\":\"write\",\"id\":7,\"path\":\"%s\",\"offset\":%zu,\"end\":true,\"size\":%zu,\"sha256\":\"%s\"}", path, off, n,
                     hash_override ? hash_override : hex);
        else
            snprintf(json, sizeof(json), "{\"op\":\"write\",\"id\":7,\"path\":\"%s\",\"offset\":%zu,\"end\":false}", path, off);
        free(a);
        a = sealed_out(l, json, b + off, take) ? sealed_in(l, NULL, NULL) : NULL;
        if (!a || !strstr(a, "\"ok\":true"))
            return a;
        off += take;
    } while (off < n);
    return a;
}

/* Whether an answer is a refusal in just these words. */
static bool refuses(char *a, const char *why) {
    bool so = a && is(a, "error", "refused") && is(a, "why", why);
    if (!so)
        printf("       %s\n", a ? a : "no answer");
    free(a);
    return so;
}
/* The shared spec's worked example, written into the computer's own folder as an app writes it. */
static bool stage_backup(Link *l, const char *fixture) {
    static const char *const FILES[] = {"backup.txt", "player/prefs.txt", "player/config.ini", "player/scan_folders.txt",
                                        "player/artist_exceptions.txt", "player/device_config.ini", "card/.oasis/PEQ/one.txt",
                                        "card/.oasis/EQ/two.json", "card/.oasis/.local/eq/three.txt"};
    bool ok = true;
    for (size_t i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++) {
        char path[900], to[300];
        uint8_t b[2048];
        snprintf(path, sizeof(path), "%s/backup/Before the trip/%s", fixture, FILES[i]);
        snprintf(to, sizeof(to), ".oasis-sync/backups/Before the trip/%s", FILES[i]);
        FILE *f = fopen(path, "rb");
        size_t n = f ? fread(b, 1, sizeof(b), f) : 0;
        if (f)
            fclose(f);
        char *a = n ? write_file(l, to, b, n, n, NULL) : NULL;
        ok = ok && a && strstr(a, "\"ok\":true");
        free(a);
    }
    return ok;
}
static void taking_in(Link *l, const char *card, const char *fixture) {
    static const char TAKE[] = "{\"op\":\"takeBackup\",\"id\":40,\"name\":\"Before the trip\"}";
    char path[700], cmd[2000];
    char *a = ask(l, "{\"op\":\"info\",\"id\":40}");
    check("a player that takes a backup in says so in info", a && is(a, "takesBackup", "true") && !strstr(a, "\"backups\""));
    free(a);
    check("nothing staged: refused", refuses(ask(l, TAKE), "Not a backup this player can read"));
    check("a backup staged with write", stage_backup(l, fixture));
    /* What the computer may change is as ever, with one staged to be moved */
#define NOT_HIS "Oasis may only change its own folder and the music, playlist, audiobook and podcast folders"
    a = write_file(l, "Oasis Backups/x/backup.txt", (const uint8_t *)"made=x", 6, 6, NULL);
    check("a write into Oasis Backups refused", refuses(a, NOT_HIS));
    check("a mkdir there", refuses(ask(l, "{\"op\":\"mkdir\",\"id\":41,\"path\":\"Oasis Backups/x\"}"), NOT_HIS));
    check("a move there from .oasis-sync/backups",
          refuses(ask(l, "{\"op\":\"move\",\"id\":41,\"from\":\".oasis-sync/backups/Before the trip\",\"to\":\"Oasis Backups/x\"}"), NOT_HIS));
    check("a copy there",
          refuses(ask(l, "{\"op\":\"copy\",\"id\":41,\"from\":\".oasis-sync/backups/Before the trip\",\"to\":\"Oasis Backups/x\"}"), NOT_HIS));
    snprintf(path, sizeof(path), "%s/Oasis Backups", card);
    check("and none of them made it", !exists(path));
    /* A name first, whatever else is so; then what the player says; then its words as they are */
    take_says = "The player is making a backup";
    check("no name: refused", refuses(ask(l, "{\"op\":\"takeBackup\",\"id\":42}"), "Not a backup's name"));
    check("a name that is no text", refuses(ask(l, "{\"op\":\"takeBackup\",\"id\":42,\"name\":7}"), "Not a backup's name"));
    check("a name with a NUL in it", refuses(ask(l, "{\"op\":\"takeBackup\",\"id\":42,\"name\":\"Before\\u0000\"}"), "Not a backup's name"));
    check("the player making one", refuses(ask(l, TAKE), "The player is making a backup"));
    take_says = NULL;
    check("a name out of the folder", refuses(ask(l, "{\"op\":\"takeBackup\",\"id\":42,\"name\":\"../../Music\"}"), "Not a backup's name"));
    check("an empty name", refuses(ask(l, "{\"op\":\"takeBackup\",\"id\":42,\"name\":\"\"}"), "Not a backup's name"));
    a = ask(l, TAKE);
    check("taken in", a && strstr(a, "\"ok\":true") && num(a, "id") == 40);
    free(a);
    snprintf(cmd, sizeof(cmd), "diff -r '%s/backup/Before the trip' '%s/Oasis Backups/Before the trip'", fixture, card);
    check("whole, in Oasis Backups", system(cmd) == 0);
    snprintf(path, sizeof(path), "%s/.oasis-sync/backups/Before the trip", card);
    check("and staged no more", !exists(path));
    check("asked again: nothing is staged", refuses(ask(l, TAKE), "Not a backup this player can read"));
    check("staged again", stage_backup(l, fixture));
    check("one of that name is there", refuses(ask(l, TAKE), "A backup of that name is there"));
    check("a delete in Oasis Backups refused",
          refuses(ask(l, "{\"op\":\"delete\",\"id\":43,\"path\":\"Oasis Backups/Before the trip\"}"), NOT_HIS));
    check("a move out of it",
          refuses(ask(l, "{\"op\":\"move\",\"id\":43,\"from\":\"Oasis Backups/Before the trip\",\"to\":\".oasis-sync/x\"}"), NOT_HIS));
    check("still there, whole", system(cmd) == 0);
    check("the staged one deleted by the computer", ask_ok(l, "{\"op\":\"delete\",\"id\":44,\"path\":\".oasis-sync/backups/Before the trip\"}"));
#undef NOT_HIS
}

/* One chunk of a write, not its last. */
static char *chunk(Link *l, const char *path, size_t offset, const char *text) {
    char json[600];
    snprintf(json, sizeof(json), "{\"op\":\"write\",\"id\":50,\"path\":\"%s\",\"offset\":%zu,\"end\":false}", path, offset);
    uint8_t *data = NULL;
    size_t n;
    char *a = sealed_out(l, json, (const uint8_t *)text, strlen(text)) ? sealed_in(l, &data, &n) : NULL;
    free(data);
    return a;
}
static bool well(char *a) {
    bool ok = a && strstr(a, "\"ok\":true");
    free(a);
    return ok;
}
/* A card that has stopped answering, from the look after this many at a write's temporary file; or as one is flushed, when
 * it is also no more where it was. */
static volatile int looks_left = -1; /* -1: it answers */
static char flush_fails[700];        /* the temporary file's path; "": it is flushed */
int __real_lstat(const char *path, struct stat *st);
int __wrap_lstat(const char *path, struct stat *st);
int __wrap_lstat(const char *path, struct stat *st) {
    if (looks_left < 0 || !strstr(path, ".oasis-tmp") || looks_left-- > 0)
        return __real_lstat(path, st);
    looks_left = 0;
    errno = EIO;
    return -1;
}
int __real_fsync(int fd);
int __wrap_fsync(int fd);
int __wrap_fsync(int fd) {
    if (!flush_fails[0])
        return __real_fsync(fd);
    unlink(flush_fails);
    errno = EIO;
    return -1;
}
static bool fails(char *a, const char *why) {
    bool so = a && is(a, "error", "failed") && is(a, "why", why);
    if (!so)
        printf("       %s\n", a ? a : "no answer");
    free(a);
    return so;
}
#define MOVED "The file being written was moved"
/* A write goes on only while its temporary file is where it was made: moved from there, it could be a backup's by now. */
static void moved_writes(Link *l, const char *card, const char *fixture) {
#define NOTE_TO ".oasis-sync/backups/Before the trip/backup.txt"
#define NOTE_TEMP ".oasis-sync/backups/Before the trip/.backup.txt.oasis-tmp"
    static const char FIRST[] = "made=2026-12-22 14:02\nkind=manual\nlibrary=0\n", MORE[] = "made=2099-01-01 00:00\nkind=daily\nlibrary=1\n";
    char path[700], cmd[2000], note[200] = "";
    snprintf(cmd, sizeof(cmd), "rm -rf '%s/Oasis Backups'", card);
    check("a backup staged, its note half written", system(cmd) == 0 && stage_backup(l, fixture) && well(chunk(l, NOTE_TO, 0, FIRST)));
    check("the note's temporary file moved into its place", ask_ok(l, "{\"op\":\"move\",\"id\":51,\"from\":\"" NOTE_TEMP "\",\"to\":\"" NOTE_TO "\"}"));
    check("the backup taken in", ask_ok(l, "{\"op\":\"takeBackup\",\"id\":52,\"name\":\"Before the trip\"}"));
    check("the write goes on no more", refuses(chunk(l, NOTE_TO, sizeof(FIRST) - 1, MORE), MOVED));
    snprintf(path, sizeof(path), "%s/Oasis Backups/Before the trip/backup.txt", card);
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(note, 1, sizeof(note) - 1, f) : 0;
    if (f)
        fclose(f);
    check("and the backup's note is as it was taken", n == sizeof(FIRST) - 1 && !strcmp(note, FIRST));
    check("away again", system(cmd) == 0);
    /* Another file at its old place is no more its own */
    check("a write begun", well(chunk(l, "Music/w.txt", 0, "one")));
    check("its temporary file moved", ask_ok(l, "{\"op\":\"move\",\"id\":51,\"from\":\"Music/.w.txt.oasis-tmp\",\"to\":\"Music/w2.txt\"}"));
    snprintf(path, sizeof(path), "%s/Music/.w.txt.oasis-tmp", card);
    put(path, "another");
    check("another put in its place: refused", refuses(chunk(l, "Music/w.txt", 3, "two"), MOVED));
    check("that one left as it is", size_of(path) == 7);
    /* And so for a write that is given up, not gone on with */
    check("another begun and moved", unlink(path) == 0 && well(chunk(l, "Music/w.txt", 0, "one")) &&
                                         ask_ok(l, "{\"op\":\"move\",\"id\":51,\"from\":\"Music/.w.txt.oasis-tmp\",\"to\":\"Music/w2.txt\"}"));
    put(path, "another");
    check("and given up for another file's: the one in its place left too", well(chunk(l, "Music/v.txt", 0, "v")) && size_of(path) == 7);
    snprintf(cmd, sizeof(cmd), "rm '%s/Music/.w.txt.oasis-tmp'", card);
    snprintf(path, sizeof(path), "%s/Music/w.txt", card);
    check("nothing put in the file's place", system(cmd) == 0 && !exists(path));
    snprintf(path, sizeof(path), "%s/Music/w2.txt", card);
    check("nothing more written to the one moved", size_of(path) == 3);
    check("and it can be written afresh", well(write_file(l, "Music/w.txt", (const uint8_t *)"whole", 5, 2, NULL)));
    snprintf(path, sizeof(path), "%s/Music/.v.txt.oasis-tmp", card);
    check("a write given up in its own place goes, as ever", !exists(path));
    /* A card that doesn't answer is no file moved: what it says is passed on, as for any write that fails */
    snprintf(path, sizeof(path), "%s/Music/.w.txt.oasis-tmp", card);
    check("a write begun", well(chunk(l, "Music/w.txt", 0, "one")));
    looks_left = 0;
    char *a = chunk(l, "Music/w.txt", 3, "two");
    looks_left = -1;
    check("the card not answering as it goes on: failed, not moved", fails(a, strerror(EIO)) && unlink(path) == 0);
    looks_left = 1;
    a = write_file(l, "Music/w.txt", (const uint8_t *)"other", 5, 5, NULL);
    looks_left = -1;
    check("nor at its end", fails(a, strerror(EIO)) && unlink(path) == 0);
    snprintf(flush_fails, sizeof(flush_fails), "%s", path);
    a = write_file(l, "Music/w.txt", (const uint8_t *)"other", 5, 5, NULL);
    flush_fails[0] = 0;
    check("what couldn't be flushed is told as that first", fails(a, strerror(EIO)));
    check("both deleted", ask_ok(l, "{\"op\":\"delete\",\"id\":51,\"path\":\"Music/w.txt\"}") &&
                              ask_ok(l, "{\"op\":\"delete\",\"id\":51,\"path\":\"Music/w2.txt\"}"));
#undef NOTE_TO
#undef NOTE_TEMP
}
/* card.json, which the computer writes, names the music and playlist folders: never the player's own. */
static bool card_json(Link *l, const char *music, const char *playlist) {
    char json[600];
    int n = snprintf(json, sizeof(json), "{\"musicFolder\":\"%s\",\"playlistStyle\":{\"folder\":\"%s\"}}", music, playlist);
    return well(write_file(l, ".oasis-sync/card.json", (const uint8_t *)json, (size_t)n, (size_t)n, NULL));
}
static bool folders_are(Link *l, const char *music, const char *playlist) {
    char *a = ask(l, "{\"op\":\"info\",\"id\":60}");
    bool so = a && is(a, "musicFolder", music) && is(a, "playlistFolder", playlist);
    if (!so)
        printf("       %s\n", a ? a : "no answer");
    free(a);
    return so;
}
/* An op on a path (or, for a move and a copy, DCIM to it), refused. */
static bool kept_from(Link *l, const char *op, const char *path) {
    char json[700];
    bool two = !strcmp(op, "move") || !strcmp(op, "copy");
    snprintf(json, sizeof(json), "{\"op\":\"%s\",\"id\":61,%s\"%s\":\"%s\"}", op, two ? "\"from\":\"DCIM\"," : "", two ? "to" : "path", path);
    return !strcmp(error_of(l, json), "refused");
}
static void card_folders(Link *l, const char *card, const char *fixture) {
    /* By name, whether it is there or not (a card drops dots at a name's end, and some take these letters as I and S);
     * then by being the same folder, as a FAT card's short name ("OASISB~1") is: links stand in for one here. */
    static const char *const NEVER[] = {"Oasis Backups", "OASIS BACKUPS", "Oasis Backups/x", "oasis backups/Before the trip/", "Oasis Backups.",
                                        "Oasis Backups. ./x", "Oas\xC4\xB1s Backups", "Oa\xC5\xBFis Backups", ".oasis", ".OASIS", ".oasis/sync",
                                        "Link", "Link/Before the trip", "Own"};
    enum { BY_NAME = 11 };
    char cmd[3000], none[700], what[200], path[700];
    snprintf(none, sizeof(none), "%s/Oasis Backups", card);
    for (size_t i = 0; i < BY_NAME; i++) {
        snprintf(what, sizeof(what), "card.json naming %s, no backup there: not taken", NEVER[i]);
        snprintf(path, sizeof(path), "%s/y", NEVER[i]);
        check(what, card_json(l, NEVER[i], NEVER[i]) && folders_are(l, "Music", "Playlist") && kept_from(l, "mkdir", path) && !exists(none));
    }
    snprintf(cmd, sizeof(cmd), "mkdir -p '%s/Oasis Backups' && cp -r '%s/backup/Before the trip' '%s/Oasis Backups/' && "
             "ln -s 'Oasis Backups' '%s/Link' && ln -s .oasis '%s/Own'", card, fixture, card, card, card);
    check("a backup on the card, and other ways to its folder", system(cmd) == 0);
    snprintf(cmd, sizeof(cmd), "diff -r '%s/backup/Before the trip' '%s/Oasis Backups/Before the trip' && [ \"$(ls '%s/Oasis Backups')\" = 'Before the trip' ]",
             fixture, card, card);
    for (size_t i = 0; i < sizeof(NEVER) / sizeof(NEVER[0]); i++) {
        snprintf(what, sizeof(what), "card.json naming %s: not taken", NEVER[i]);
        snprintf(path, sizeof(path), "%s/y", NEVER[i]);
        check(what, card_json(l, NEVER[i], NEVER[i]) && folders_are(l, "Music", "Playlist") && kept_from(l, "mkdir", path) &&
                        kept_from(l, "delete", "Oasis Backups/Before the trip") && system(cmd) == 0);
    }
    /* The card's root, where a playlist folder may be: as ever, nothing to change by it */
    check("the root for either", card_json(l, "", "") && folders_are(l, "Music", ""));
    check("gives nothing to change", kept_from(l, "mkdir", "x") && kept_from(l, "delete", "DCIM") && kept_from(l, "delete", "Oasis Backups/Before the trip") &&
                                         kept_from(l, "delete", "Oasis Backups") && kept_from(l, "delete", ".oasis") && system(cmd) == 0);
    check("an ordinary folder is taken", card_json(l, "My Music/FLAC", "Lists/Mine") && folders_are(l, "My Music/FLAC", "Lists/Mine"));
    check("and written in", well(write_file(l, "My Music/FLAC/a.txt", (const uint8_t *)"a", 1, 1, NULL)) &&
                                well(write_file(l, "Lists/Mine/b.txt", (const uint8_t *)"b", 1, 1, NULL)));
    check("one whose name only begins so, too", card_json(l, "Oasis Backups of mine", "Oasis") && folders_are(l, "Oasis Backups of mine", "Oasis") &&
                                                    ask_ok(l, "{\"op\":\"mkdir\",\"id\":62,\"path\":\"Oasis Backups of mine/x\"}"));
    /* Taken while there was no such folder, and the player's own by the time something is changed */
    check("a folder not there yet", card_json(l, "Later", "Playlist") && folders_are(l, "Later", "Playlist"));
    snprintf(path, sizeof(path), "%s/Later", card);
    check("then another way to the player's backups", symlink("Oasis Backups", path) == 0);
    check("nothing is changed through it", kept_from(l, "delete", "Later/Before the trip") && kept_from(l, "move", "Later/DCIM") &&
                                               kept_from(l, "copy", "Later/DCIM") && kept_from(l, "mkdir", "Later/y"));
    char *a = write_file(l, "Later/x.txt", (const uint8_t *)"x", 1, 1, NULL);
    check("nor written", a && is(a, "error", "refused") && system(cmd) == 0);
    free(a);
    check("card.json with neither again", well(write_file(l, ".oasis-sync/card.json", (const uint8_t *)"{}", 2, 2, NULL)) && folders_are(l, "Music", "Playlist"));
    snprintf(cmd, sizeof(cmd), "cd '%s' && rm -rf Link Own Later 'Oasis Backups' 'Oasis Backups of mine' 'My Music' Lists .oasis-sync/card.json", card);
    check("the card as it was", system(cmd) == 0);
}

/* Started with Wi-Fi sync off, which opens the last sync alone: the computers paired before are there all the same, and
 * can be forgotten (the M1 Plus's page said "No computers yet" with one paired). Before anything sets the service up. */
static void switched_off(const char *root) {
    puts("Wi-Fi sync off since the start:");
    char home[512], path[700], line[400], key[125], cmd[1100];
    snprintf(home, sizeof(home), "%s/off", root);
    snprintf(cmd, sizeof(cmd), "rm -rf '%s' && mkdir -p '%s'", home, home);
    check("a home of its own", system(cmd) == 0);
    memset(key, 'A', sizeof(key)); /* 91 zero bytes in Base64: a key's size, and nothing here opens it */
    memcpy(key + 122, "==", 3);
    snprintf(line, sizeof(line), "off-pc\t%s\t1796651744\t0\tDS9\nother-pc\t%s\t1796651745\t2\tThe other\n", key, key);
    snprintf(path, sizeof(path), "%s/computers.txt", home);
    put(path, line);
    wifi_sync_open(home);
    WifiSyncComputer list[4];
    check("the paired computers are listed", wifi_sync_computers(list, 4) == 2 && !strcmp(list[0].id, "off-pc") && !strcmp(list[0].name, "DS9") &&
          list[0].paired == 1796651744 && !list[0].connected && list[1].away == WIFI_SYNC_AWAY_PLAYER);
    wifi_sync_forget("off-pc");
    wifi_sync_reconnect("other-pc");
    wifi_sync_open(home);
    check("one forgotten and one reconnected, kept for the next start", wifi_sync_computers(list, 4) == 1 && !strcmp(list[0].id, "other-pc") &&
          list[0].away == WIFI_SYNC_HERE);
}

static void service(const char *root, const char *fixture) {
    puts("The service, with a computer written here:");
    char card[512], home[512], path[700];
    snprintf(card, sizeof(card), "%s/card", root);
    snprintf(home, sizeof(home), "%s/home", root);
    char cmd[1200];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s' '%s' && mkdir -p '%s/Music/Artist/Album' '%s/Playlist' '%s/.oasis/sync' '%s/DCIM' '%s/.hidden' '%s/Android/data'", card, home, card, card,
             card, card, card, card);
    check("a made-up card", system(cmd) == 0);
    snprintf(path, sizeof(path), "%s/Music/Artist/Album/01 One.flac", card);
    put(path, "one");
    snprintf(path, sizeof(path), "%s/Music/Artist/Album/._01 One.flac", card);
    put(path, "apple");
    snprintf(path, sizeof(path), "%s/.hidden/x", card);
    put(path, "x");
    snprintf(path, sizeof(path), "%s/Android/data/y", card);
    put(path, "y");
    snprintf(path, sizeof(path), "%s/.oasis/settings.txt", card);
    put(path, "mine");
    char why[200] = "";
    check("set up: the key made and kept", wifi_sync_init(home, why, sizeof(why)));
    snprintf(path, sizeof(path), "%s/key", home);
    struct stat st;
    check("the key: 32 bytes, Oasis's alone", !stat(path, &st) && st.st_size == 32 && (st.st_mode & 077) == 0);
    WifiSyncSetup s = {.card = card, .home = home, .player_id = "HiBy-R1-TEST1", .model = "HiBy R1", .name = "Test R1",
                       .firmware = "Oasis Core on SonixOS 1.3.0", .version = "0.9.0-beta.2", .program = "hiby", .storage = "9CE2-91D3", .format = "exfat", .no_mdns = true,
                       .computer_unpaired = main_unpaired, .take_backup = main_take};
    take_card = card;
    check("started", wifi_sync_start(&s));
    WifiSyncState state;
    wifi_sync_state(&state);
    int port = state.port;
    check("listening on a port", state.running && port > 0);
    pthread_t mt;
    pthread_create(&mt, NULL, main_thread, NULL);

    Computer pc = {.key = ws_key_new(), .id = "6f1c-pc", .name = "Test PC"};
    Computer other = {.key = ws_key_new(), .id = "77aa-other", .name = "Someone"};
    pthread_t at;
    answer_with = 0;
    pthread_create(&at, NULL, answerer, NULL);
    int code = pair(port, &other, why, sizeof(why));
    pthread_join(at, NULL);
    check("pairing turned down on the player", code < 0 && strstr(why, "turned down"));
    answer_with = 1;
    pthread_create(&at, NULL, answerer, NULL);
    code = pair(port, &pc, why, sizeof(why));
    pthread_join(at, NULL);
    wifi_sync_state(&state);
    check("paired: the code the computer shows", code >= 0);
    WifiSyncComputer list[4];
    int listed = wifi_sync_computers(list, 4);
    check("the player keeps the computer", listed == 1 && !strcmp(list[0].id, "6f1c-pc") && !strcmp(list[0].name, "Test PC"));
    check("and the computer the player's key", !memcmp(pc.player_key, pc.player_key, 1) && ws_public_ok(pc.player_key, WS_DER_LEN));
    check("a first pairing forgets nothing", rekeyed == 0);
    /* Pairing again at another key counts as forgetting that computer, so what the first key's connection made
     * doesn't rest on the new one (WIFI.md, "Ending it"). The player keeps the new key, and says so once. */
    ws_key_free(pc.key);
    pc.key = ws_key_new();
    answer_with = 1;
    pthread_create(&at, NULL, answerer, NULL);
    code = pair(port, &pc, why, sizeof(why));
    pthread_join(at, NULL);
    check("paired again at another key", code >= 0);
    check("which counts as forgetting that computer, once", rekeyed == 1 && !strcmp(rekeyed_id, "6f1c-pc"));
    listed = wifi_sync_computers(list, 4);
    check("and it is the same computer, not a second", listed == 1 && !strcmp(list[0].id, "6f1c-pc"));

    Link l = hello(port, &other, why, sizeof(why));
    check("a computer that isn't paired: unpaired", l.fd < 0 && !strcmp(why, "unpaired"));
    Computer impostor = {.key = ws_key_new(), .id = "6f1c-pc", .name = "Impostor"};
    memcpy(impostor.player_key, pc.player_key, WS_DER_LEN);
    l = hello(port, &impostor, why, sizeof(why));
    char *a = l.fd >= 0 ? ask(&l, "{\"op\":\"info\",\"id\":0}") : NULL;
    check("the right ID and another key: nothing opens", !a);
    free(a);
    if (l.fd >= 0)
        close(l.fd);
    ws_key_free(impostor.key);

    snapshots = 0;
    l = hello(port, &pc, why, sizeof(why));
    check("hello: the snapshot written first", l.fd >= 0 && snapshots == 1);
    uint8_t *data;
    size_t dn;
    a = sealed_out(&l, "{\"id\":0,\"op\":\"info\"}", NULL, 0) ? sealed_in(&l, &data, &dn) : NULL;
    check("info", a && is(a, "musicFolder", "Music") && is(a, "playlistFolder", "Playlist") && is(a, "playerID", "HiBy-R1-TEST1") &&
                      is(a, "storage", "9CE2-91D3") && is(a, "format", "exfat") && is(a, "writable", "true") && num(a, "id") == 0 &&
                      num(a, "total") > 0 && is(a, "firmware", "Oasis Core on SonixOS 1.3.0") && is(a, "version", "0.9.0-beta.2") &&
                      is(a, "program", "hiby") && !strstr(a, "\"backups\"") && is(a, "bookFolder", "Audiobooks") && is(a, "podcastFolder", "Podcasts"));
    free(a);
    free(data);
    a = ask(&l, "{\"op\":\"stat\",\"id\":1,\"path\":\"Music/Artist/Album/01 One.flac\"}");
    check("stat: a file", a && is(a, "type", "file") && num(a, "size") == 3 && num(a, "modified") > 1000000000 && num(a, "id") == 1);
    free(a);
    a = ask(&l, "{\"op\":\"stat\",\"id\":2,\"path\":\"\"}");
    check("stat: the root, a folder", a && is(a, "type", "folder"));
    free(a);
    check("stat: missing", !strcmp(error_of(&l, "{\"op\":\"stat\",\"id\":3,\"path\":\"Music/none\"}"), "missing"));
    a = ask(&l, "{\"op\":\"names\",\"id\":4,\"path\":\"Music/Artist/Album\"}");
    check("names: hidden ones too", a && strstr(a, "\"01 One.flac\"") && strstr(a, "\"._01 One.flac\""));
    free(a);
    a = ask(&l, "{\"op\":\"list\",\"id\":5,\"path\":\"\",\"hidden\":false}");
    check("list: every file, none hidden, no Android, no ._", a && strstr(a, "[\"Music/Artist/Album/01 One.flac\",3,") && strstr(a, "DCIM") == NULL &&
                                                                    !strstr(a, ".hidden") && !strstr(a, "Android") && !strstr(a, "._01") &&
                                                                    !strstr(a, ".oasis"));
    free(a);
    a = ask(&l, "{\"op\":\"list\",\"id\":6,\"path\":\"\",\"hidden\":true}");
    check("list with hidden: .oasis too, still no ._ or Android", a && strstr(a, ".oasis/settings.txt") && strstr(a, ".hidden/x") &&
                                                                       !strstr(a, "._01") && !strstr(a, "Android"));
    free(a);

    /* Paths out of the card, and changes outside Oasis's folders */
    check("a path with ..", !strcmp(error_of(&l, "{\"op\":\"read\",\"id\":8,\"path\":\"Music/../../etc/passwd\",\"offset\":0,\"count\":10}"), "refused"));
    check("a path from /", !strcmp(error_of(&l, "{\"op\":\"read\",\"id\":8,\"path\":\"/etc/passwd\",\"offset\":0,\"count\":10}"), "refused"));
    check("a path with \\", !strcmp(error_of(&l, "{\"op\":\"stat\",\"id\":8,\"path\":\"Music\\\\x\"}"), "refused"));
    a = ask(&l, "{\"op\":\"stat\",\"id\":8,\"path\":\"Music\\u0000x\"}");
    check("a path with a NUL: not a path, answered as itself", a && is(a, "error", "refused") && num(a, "id") == 8);
    free(a);
    check("an empty part", !strcmp(error_of(&l, "{\"op\":\"stat\",\"id\":8,\"path\":\"Music//x\"}"), "refused"));
    check("a write outside: DCIM", !strcmp(error_of(&l, "{\"op\":\"write\",\"id\":9,\"path\":\"DCIM/x.txt\",\"offset\":0,\"end\":true,\"size\":0,\"sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}"), "refused"));
    check("a write into .oasis", !strcmp(error_of(&l, "{\"op\":\"write\",\"id\":9,\"path\":\".oasis/settings.txt\",\"offset\":0,\"end\":true,\"size\":0,\"sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}"), "refused"));
    check("a delete outside", !strcmp(error_of(&l, "{\"op\":\"delete\",\"id\":9,\"path\":\".oasis\"}"), "refused"));
    check("a move out of Oasis's folders", !strcmp(error_of(&l, "{\"op\":\"move\",\"id\":9,\"from\":\"Music/Artist\",\"to\":\"DCIM/Artist\"}"), "refused"));
    check("a mkdir of a folder named like one", !strcmp(error_of(&l, "{\"op\":\"mkdir\",\"id\":9,\"path\":\"Musicx\"}"), "refused"));
    check("the root itself", !strcmp(error_of(&l, "{\"op\":\"delete\",\"id\":9,\"path\":\"\"}"), "refused"));
    /* Books and podcasts at the card's top, where Oasis reads them (D328) */
    check("a write into a folder named like the books'", !strcmp(error_of(&l, "{\"op\":\"write\",\"id\":9,\"path\":\"Audiobooksx/x.mp3\",\"offset\":0,\"end\":true,\"size\":0,\"sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}"), "refused"));
    check("into Podcast, which Oasis on a computer puts nothing in", !strcmp(error_of(&l, "{\"op\":\"write\",\"id\":9,\"path\":\"Podcast/Show/x.mp3\",\"offset\":0,\"end\":true,\"size\":0,\"sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}"), "refused"));
    a = ask(&l, "{\"op\":\"write\",\"id\":9,\"path\":\"Audiobooks/Herbert/Dune/01.mp3\",\"offset\":0,\"end\":true,\"size\":0,\"sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}");
    snprintf(path, sizeof(path), "%s/Audiobooks/Herbert/Dune/01.mp3", card);
    check("a book's part written at the card's top, its folders made", a && strstr(a, "\"ok\":true") && exists(path));
    free(a);
    a = ask(&l, "{\"op\":\"write\",\"id\":9,\"path\":\"podcasts/Show/1.mp3\",\"offset\":0,\"end\":true,\"size\":0,\"sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}");
    check("an episode, in any case", a && strstr(a, "\"ok\":true"));
    free(a);
    wifi_sync_state(&state);
    check("both counted as copied", state.progress.written == 2 && state.progress.removed == 0);
    a = ask(&l, "{\"op\":\"write\",\"id\":9,\"path\":\"Music/Audiobooks/Dune/02.mp3\",\"offset\":0,\"end\":true,\"size\":0,\"sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}");
    free(a);
    a = ask(&l, "{\"op\":\"move\",\"id\":9,\"from\":\"Music/Audiobooks/Dune/02.mp3\",\"to\":\"Audiobooks/Dune/02.mp3\"}");
    wifi_sync_state(&state);
    check("a part moved out of Music to the books: nothing taken away", a && strstr(a, "\"ok\":true") && state.progress.removed == 0 && state.progress.written == 3);
    free(a);
    /* Video episodes (D334): an .m4v and a .mov in the podcasts' folder are episodes, counted; a .mov in Music is not a track */
    free(ask(&l, "{\"op\":\"write\",\"id\":9,\"path\":\"Podcasts/Show/2.m4v\",\"offset\":0,\"end\":true,\"size\":0,\"sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}"));
    free(ask(&l, "{\"op\":\"write\",\"id\":9,\"path\":\"podcasts/Show/3.MOV\",\"offset\":0,\"end\":true,\"size\":0,\"sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}"));
    free(ask(&l, "{\"op\":\"write\",\"id\":9,\"path\":\"Music/Clip.mov\",\"offset\":0,\"end\":true,\"size\":0,\"sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}"));
    wifi_sync_state(&state);
    check("video episodes counted as copied, a film in Music not", state.progress.written == 5 && state.progress.removed == 0);
    free(ask(&l, "{\"op\":\"delete\",\"id\":9,\"path\":\"Music/Clip.mov\"}"));
    check("a move from the books out of Oasis's folders", !strcmp(error_of(&l, "{\"op\":\"move\",\"id\":9,\"from\":\"Audiobooks/Dune\",\"to\":\"DCIM/Dune\"}"), "refused"));
    a = ask(&l, "{\"op\":\"move\",\"id\":9,\"from\":\"Audiobooks/Dune/02.mp3\",\"to\":\".oasis-sync/removed/1/Audiobooks/Dune/02.mp3\"}");
    wifi_sync_state(&state);
    check("a part set aside for Undo: taken away", a && strstr(a, "\"ok\":true") && state.progress.removed == 1);
    free(a);
    a = ask(&l, "{\"op\":\"delete\",\"id\":9,\"path\":\"Audiobooks/Herbert\"}");
    wifi_sync_state(&state);
    check("a book deleted: its part counted", a && strstr(a, "\"ok\":true") && state.progress.removed == 2 && !exists(path));
    free(a);
    a = ask(&l, "{\"op\":\"delete\",\"id\":9,\"path\":\"podcasts/Show\"}");
    free(a);
    free(ask(&l, "{\"op\":\"delete\",\"id\":9,\"path\":\".oasis-sync/removed\"}"));
    a = ask(&l, "{\"op\":\"done\",\"id\":9,\"changed\":[\"Audiobooks/Dune\",\"Podcasts/Show\"]}");
    check("and done", a && strstr(a, "\"ok\":true"));
    free(a);
    dones = 0;
    snprintf(path, sizeof(path), "%s/.oasis/settings.txt", card);
    check("and nothing outside changed", size_of(path) == 4 && !exists(card) == 0);

    /* A file over one chunk, written, moved into place, read back */
    size_t big_n = (4u << 20) + 3;
    uint8_t *big = malloc(big_n);
    for (size_t i = 0; i < big_n; i++)
        big[i] = (uint8_t)(i * 7 + i / 4093);
    check("a file looked at", ask_ok(&l, "{\"op\":\"stat\",\"id\":9,\"path\":\"Music/Artist/Album/01 One.flac\"}"));
    a = ask(&l, "{\"op\":\"plan\",\"id\":10,\"files\":2,\"bytes\":%zu,\"removing\":1}", big_n);
    wifi_sync_state(&state);
    check("plan: answered, and a sync shows", a && strstr(a, "\"ok\":true") && state.syncing && state.progress.plan_files == 2 &&
                                                  !strcmp(state.computer, "Test PC"));
    free(a);
    check("a sync holds standby off", wifi_sync_holds());
    WifiSyncLast was;
    check("the sync's start, and the files looked at before it", state.progress.started > 1700000000 && state.progress.checked > 0 &&
                                                                     state.progress.stage == WIFI_SYNC_COPYING);
    a = write_file(&l, "Music/.big.bin.oasis-partial", big, big_n, 4u << 20, NULL);
    check("a write in two chunks", a && strstr(a, "\"ok\":true"));
    free(a);
    wifi_sync_state(&state);
    check("music's bytes, counted as it is written beside its place", state.progress.music_bytes == 0 && state.progress.bytes == (long long)big_n);
    check("moved into place", ask_ok(&l, "{\"op\":\"move\",\"id\":11,\"from\":\"Music/.big.bin.oasis-partial\",\"to\":\"Music/Artist/Album/02 Two.flac\"}"));
    snprintf(path, sizeof(path), "%s/Music/Artist/Album/02 Two.flac", card);
    check("it is there, whole", size_of(path) == (long long)big_n);
    a = sealed_out(&l, "{\"op\":\"read\",\"id\":12,\"path\":\"Music/Artist/Album/02 Two.flac\",\"offset\":4194300,\"count\":4194304}", NULL, 0)
            ? sealed_in(&l, &data, &dn)
            : NULL;
    check("read: the last bytes, fewer at the end", a && strstr(a, "\"ok\":true") && dn == 7 && !memcmp(data, big + 4194300, 7));
    free(a);
    free(data);
    a = sealed_out(&l, "{\"op\":\"read\",\"id\":13,\"path\":\"Music/Artist/Album/02 Two.flac\",\"offset\":0,\"count\":99999999}", NULL, 0)
            ? sealed_in(&l, &data, &dn)
            : NULL;
    check("read: at most 4 MiB", a && dn == (4u << 20) && !memcmp(data, big, dn));
    free(a);
    free(data);
    a = sealed_out(&l, "{\"op\":\"heads\",\"id\":14,\"paths\":[\"Music/Artist/Album/02 Two.flac\",\"Music/none\",\"../x\",\"Music/Artist/Album/01 One.flac\"],\"count\":42}", NULL, 0)
            ? sealed_in(&l, &data, &dn)
            : NULL;
    check("heads: sizes and bytes, -1 for what isn't", a && strstr(a, "\"sizes\":[42,-1,-1,3]") && dn == 45 && !memcmp(data, big, 42) &&
                                                          !memcmp(data + 42, "one", 3));
    free(a);
    free(data);
    /* A write that doesn't check out, and one out of order */
    a = write_file(&l, "Music/Artist/Album/03 Three.flac", big, 1000, 400, "00");
    check("a hash that differs: mismatch, nothing there", a && is(a, "error", "mismatch"));
    free(a);
    snprintf(path, sizeof(path), "%s/Music/Artist/Album/03 Three.flac", card);
    char temp[800];
    snprintf(temp, sizeof(temp), "%s/Music/Artist/Album/.03 Three.flac.oasis-tmp", card);
    check("and no temporary file left", !exists(path) && !exists(temp));
    check("a chunk out of order", !strcmp(error_of(&l, "{\"op\":\"write\",\"id\":15,\"path\":\"Music/x.flac\",\"offset\":100,\"end\":false}"), "refused"));
    a = write_file(&l, "Music/Artist/Album/01 One.flac", (const uint8_t *)"ONE!", 4, 4, NULL);
    snprintf(path, sizeof(path), "%s/Music/Artist/Album/01 One.flac", card);
    check("a write over a file there", a && strstr(a, "\"ok\":true") && size_of(path) == 4);
    free(a);
    wifi_sync_state(&state);
    check("copying, and music's bytes apart from the rest", state.progress.stage == WIFI_SYNC_COPYING && state.progress.music_bytes >= 4 &&
                                                                state.progress.music_bytes < state.progress.bytes);
    a = write_file(&l, "Playlist/Road.m3u", (const uint8_t *)"#EXTM3U\r\n", 9, 9, NULL);
    check("a playlist written", a && strstr(a, "\"ok\":true"));
    wifi_sync_state(&state);
    check("and said to be", state.progress.stage == WIFI_SYNC_PLAYLISTS);
    free(a);
    check("a write over a folder refused", !strcmp(error_of(&l, "{\"op\":\"write\",\"id\":16,\"path\":\"Music/Artist\",\"offset\":0,\"end\":true,\"size\":0,\"sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}"), "refused"));
    check("mkdir, its folders made", ask_ok(&l, "{\"op\":\"mkdir\",\"id\":17,\"path\":\"Music/New/Deeper\"}"));
    snprintf(path, sizeof(path), "%s/Music/New/Deeper", card);
    check("there", exists(path));
    check("copy: from anywhere, to Oasis's folders", ask_ok(&l, "{\"op\":\"copy\",\"id\":18,\"from\":\"DCIM\",\"to\":\".oasis-sync/history/x/DCIM\"}"));
    snprintf(path, sizeof(path), "%s/DCIM", card);
    check("the source left", exists(path));
    check("a move another case of the same name (a card blind to case keeps the file)",
          ask_ok(&l, "{\"op\":\"move\",\"id\":19,\"from\":\"Music/New\",\"to\":\"Music/new\"}"));
    snprintf(path, sizeof(path), "%s/Music/new/Deeper", card);
    char path2[700];
    snprintf(path2, sizeof(path2), "%s/Music/New/Deeper", card);
    check("still there", exists(path) || exists(path2));
    check("move over a file there", ask_ok(&l, "{\"op\":\"move\",\"id\":20,\"from\":\"Music/Artist/Album/02 Two.flac\",\"to\":\".oasis-sync/removed/s/Music/Artist/Album/02 Two.flac\"}"));
    check("delete: a folder and all in it", ask_ok(&l, "{\"op\":\"delete\",\"id\":21,\"path\":\"Music/new\"}") && !exists(path) && !exists(path2));
    check("delete: missing", !strcmp(error_of(&l, "{\"op\":\"delete\",\"id\":22,\"path\":\"Music/new\"}"), "missing"));
    check("an unknown request", !strcmp(error_of(&l, "{\"op\":\"format\",\"id\":23}"), "refused"));
    static const char *const LAUNCHERS[] = {"backups", "readBackup", "putBackup"};
    for (int i = 0; i < 3; i++) {
        a = ask(&l, "{\"op\":\"%s\",\"id\":24,\"name\":\"Before the trip\",\"offset\":0,\"count\":10}", LAUNCHERS[i]);
        check("the Launcher's backups: not here", refuses(a, "This player doesn't share its backups: they are in Oasis Backups on its card"));
    }
    taking_in(&l, card, fixture);
    moved_writes(&l, card, fixture);
    card_folders(&l, card, fixture);
    /* The offer of a library, refused with a reason the computer is told and the player's log keeps. These strings
     * are the only way either end can say which gate it was -- an older build, an offer missing its parts, or a rule
     * saying no -- so they are pinned here. This stand-in wires no listener, which is the first gate. */
    a = ask(&l, "{\"op\":\"library\",\"id\":25,\"offer\":\"o\",\"libraryID\":\"l\",\"key\":\"AAAA\"}");
    check("an offer with nothing to pick from: refused, and it says which gate",
          a && is(a, "error", "refused") && is(a, "why", "This player has nothing to pick music from"));
    free(a);
    a = ask(&l, "{\"op\":\"nonesuch\",\"id\":26}");
    check("and a request it has never heard of names itself", a && is(a, "why", "Unknown request nonesuch"));
    free(a);
    /* Music playing from the card: no changes, said in info and space */
    wifi_sync_set_busy("Music is playing from the card");
    a = ask(&l, "{\"op\":\"space\",\"id\":25}");
    check("space: not writable, and why", a && is(a, "writable", "false") && is(a, "why", "Music is playing from the card"));
    free(a);
    check("a write refused while it plays", !strcmp(error_of(&l, "{\"op\":\"mkdir\",\"id\":26,\"path\":\"Music/Later\"}"), "refused"));
    check("reading still answered", ask_ok(&l, "{\"op\":\"stat\",\"id\":27,\"path\":\"Music\"}"));
    wifi_sync_set_busy(NULL);
    wifi_sync_state(&state);
    check("what the sync did, counted", state.progress.replaced == 1 && state.progress.written == 1 && state.progress.removed == 1 &&
                                             state.progress.playlists == 1 && state.progress.bytes >= (long long)big_n);
    /* done: handed to the interface thread, which is waited for */
    a = ask(&l, "{\"op\":\"done\",\"id\":28,\"changed\":[\"Music/Artist/Album\",\"Playlist\"]}");
    wifi_sync_state(&state);
    check("done: taken in on the interface thread first", a && strstr(a, "\"ok\":true") && dones == 1 && done_n == 2 &&
                                                              !strcmp(done_first, "Music/Artist/Album") && !strcmp(done_computer, "Test PC") &&
                                                              done_what.written == 1);
    check("and the sync over", !state.syncing);
    check("its steps said while each ran", at_step[0].syncing && at_step[0].progress.stage == WIFI_SYNC_FINISHING && at_step[0].progress.step == 0 &&
                                               at_step[1].syncing && at_step[1].progress.step == 1 && at_step[1].serial != at_step[0].serial);
    check("the last sync kept", wifi_sync_last(&was) && !strcmp(was.computer, "Test PC") && was.outcome == WIFI_SYNC_DONE && was.tracks == 2 &&
                                    was.removed == 1 && was.bytes >= (long long)big_n && was.took.plays == 7 && was.took.favorites == 2 &&
                                    was.took.places == 1 && was.ended > 1700000000);
    free(a);
    /* A changed frame: the connection closes, unanswered */
    uint8_t tampered[60] = {0, 0, 0, 40};
    ws_random(tampered + 4, 40);
    send(l.fd, tampered, 44, MSG_NOSIGNAL);
    a = sealed_in(&l, NULL, NULL);
    check("a frame changed on its way closes the connection", !a);
    close(l.fd);

    /* A new connection from the same computer takes the place of the old one */
    Link l1 = hello(port, &pc, why, sizeof(why));
    Link l2 = hello(port, &pc, why, sizeof(why));
    usleep(100000);
    a = l1.fd >= 0 ? ask(&l1, "{\"op\":\"space\",\"id\":1}") : NULL;
    char *b2 = l2.fd >= 0 ? ask(&l2, "{\"op\":\"space\",\"id\":1}") : NULL;
    check("one connection per computer: the new one answers, the old is closed", !a && b2 && strstr(b2, "\"ok\":true"));
    free(a);
    free(b2);
    /* bye: disconnected by choice, and in again when it comes back */
    a = ask(&l2, "{\"op\":\"bye\",\"id\":2}");
    check("bye answered", a && strstr(a, "\"ok\":true"));
    check("a goodbye with no sync leaves the last one", wifi_sync_last(&was) && was.outcome == WIFI_SYNC_DONE && was.tracks == 2);
    free(a);
    close(l1.fd);
    close(l2.fd);
    usleep(100000);
    wifi_sync_computers(list, 4);
    check("bye: away by the computer's choice", list[0].away == WIFI_SYNC_AWAY_COMPUTER);
    l = hello(port, &pc, why, sizeof(why));
    check("its Connect: in again", l.fd >= 0);
    a = ask(&l, "{\"op\":\"plan\",\"id\":1,\"files\":5,\"bytes\":100,\"removing\":0}");
    free(a);
    if (l.fd >= 0)
        close(l.fd);
    usleep(100000);
    check("a connection gone part-way: the last sync says so", wifi_sync_last(&was) && was.outcome == WIFI_SYNC_STOPPED && !was.tracks);
    wifi_sync_state(&state);
    check("and none is under way", !state.syncing && state.progress.plan_files == -1 && !state.progress.started);
    check("kept for the next start", wifi_sync_init(home, why, sizeof(why)) && wifi_sync_last(&was) && was.outcome == WIFI_SYNC_STOPPED &&
                                         !strcmp(was.computer, "Test PC"));
    wifi_sync_computers(list, 4);
    check("and not away", list[0].away == WIFI_SYNC_HERE);
    /* Disconnect here: refused with paused until Reconnect */
    wifi_sync_disconnect("6f1c-pc");
    l = hello(port, &pc, why, sizeof(why));
    check("disconnected here: paused", l.fd < 0 && !strcmp(why, "paused"));
    wifi_sync_reconnect("6f1c-pc");
    l = hello(port, &pc, why, sizeof(why));
    check("Reconnect: in again", l.fd >= 0);
    if (l.fd >= 0)
        close(l.fd);
    /* A computer that asks to pair and goes before it's answered: the screen clears. It asks under the ID of the
     * computer the player knows, at another key, so this is also the pairing that is given up: only one that
     * completes counts as forgetting, and the key the player holds is untouched (WIFI.md, "Ending it"). */
    answer_with = -1;
    int fd = dial(port);
    char b64[200], json[600];
    ws_base64(ws_key_public(other.key), WS_DER_LEN, b64);
    snprintf(json, sizeof(json), "{\"op\":\"pair\",\"v\":1,\"computer\":\"Gone\",\"computerID\":\"6f1c-pc\",\"key\":\"%s\"}", b64);
    char *r1 = plain_out(fd, json) ? plain_in(fd) : NULL;
    uint8_t nc[16];
    ws_random(nc, 16);
    ws_base64(nc, 16, b64);
    snprintf(json, sizeof(json), "{\"nonce\":\"%s\"}", b64);
    free(r1);
    r1 = plain_out(fd, json) ? plain_in(fd) : NULL;
    usleep(100000);
    wifi_sync_state(&state);
    bool shown = state.pairing && !strcmp(state.pair_computer, "Gone") && strlen(state.pair_code) == 6;
    close(fd);
    usleep(600000);
    wifi_sync_state(&state);
    check("a pairing shown, then gone with its computer", shown && !state.pairing);
    check("a pairing given up at another key forgets nothing", rekeyed == 1);
    l = hello(port, &pc, why, sizeof(why));
    check("and the key the player knows it by is untouched", l.fd >= 0);
    if (l.fd >= 0)
        close(l.fd);
    free(r1);
    /* Forget: gone from the list, and unpaired */
    wifi_sync_forget("6f1c-pc");
    l = hello(port, &pc, why, sizeof(why));
    check("forgotten: unpaired", wifi_sync_computers(list, 4) == 0 && l.fd < 0 && !strcmp(why, "unpaired"));
    /* Kept across a restart: the key and the computers */
    answer_with = 1;
    pthread_create(&at, NULL, answerer, NULL);
    code = pair(port, &pc, why, sizeof(why));
    pthread_join(at, NULL);
    check("pairing a computer it had forgotten isn't a pairing again at another key", rekeyed == 1);
    uint8_t player_before[WS_DER_LEN];
    memcpy(player_before, pc.player_key, WS_DER_LEN);
    wifi_sync_stop();
    wifi_sync_state(&state);
    check("stopped", !state.running);
    s.take_backup = NULL; /* a player that can't take a backup in */
    check("started again", wifi_sync_start(&s));
    wifi_sync_state(&state);
    l = hello(state.port, &pc, why, sizeof(why));
    a = l.fd >= 0 ? ask(&l, "{\"op\":\"space\",\"id\":1}") : NULL;
    check("still paired after a restart, with the same key", code >= 0 && a && strstr(a, "\"ok\":true") && !memcmp(player_before, pc.player_key, WS_DER_LEN));
    free(a);
    a = l.fd >= 0 ? ask(&l, "{\"op\":\"info\",\"id\":1}") : NULL;
    check("one that can't take a backup in says nothing of it", a && strstr(a, "\"ok\":true") && !strstr(a, "takesBackup"));
    free(a);
    check("and doesn't know the request",
          refuses(l.fd >= 0 ? ask(&l, "{\"op\":\"takeBackup\",\"id\":1,\"name\":\"Before the trip\"}") : NULL, "Unknown request takeBackup"));
    /* A write cut short by a restart leaves nothing behind at the next start */
    a = l.fd >= 0 ? ask(&l, "{\"op\":\"space\",\"id\":2}") : NULL;
    free(a);
    char json2[300];
    snprintf(json2, sizeof(json2), "{\"op\":\"write\",\"id\":3,\"path\":\"Music/cut.flac\",\"offset\":0,\"end\":false}");
    sealed_out(&l, json2, "abc", 3);
    a = sealed_in(&l, NULL, NULL);
    free(a);
    snprintf(temp, sizeof(temp), "%s/Music/.cut.flac.oasis-tmp", card);
    bool there = exists(temp);
    close(l.fd);
    usleep(200000);
    check("a write cut short: its temporary file goes with the connection", there && !exists(temp));
    /* Too many tries in a minute */
    int refused = 0;
    for (int i = 0; i < 6; i++) {
        fd = dial(state.port);
        snprintf(json, sizeof(json), "{\"op\":\"pair\",\"v\":1,\"computer\":\"Many\",\"computerID\":\"many\",\"key\":\"AAAA\"}");
        r1 = plain_out(fd, json) ? plain_in(fd) : NULL;
        refused += r1 && strstr(r1, "Too many");
        free(r1);
        close(fd);
    }
    check("more than five pairings a minute refused", refused > 0);
    fd = dial(state.port);
    r1 = plain_out(fd, "{\"op\":\"what\"}") ? plain_in(fd) : NULL;
    check("an unknown opening refused", r1 && strstr(r1, "\"ok\":false"));
    free(r1);
    close(fd);
    fd = dial(state.port);
    uint8_t huge[4] = {0x7f, 0, 0, 0};
    send(fd, huge, 4, MSG_NOSIGNAL);
    r1 = plain_in(fd);
    check("a frame too large: closed", !r1);
    close(fd);
    wifi_sync_stop();
    main_running = false;
    pthread_join(mt, NULL);
    free(big);
    ws_key_free(pc.key);
    ws_key_free(other.key);
}

/* ---- The stand-in ---- */

static bool stand_done(void *u, const char *computer, char (*changed)[256], int n, const WifiSyncProgress *what, int step, WifiSyncTook *took) {
    (void)u;
    (void)took;
    if (step + 1 < WIFI_SYNC_STEPS)
        return true;
    printf("STANDIN done from %s: %d changed (%s), %d new, %d replaced, %d removed, %d playlists\n", computer, n, n > 0 ? changed[0] : "",
           what->written, what->replaced, what->removed, what->playlists);
    fflush(stdout);
    return false;
}
static void stand_snapshot(void *u) {
    (void)u;
    puts("STANDIN snapshot");
    fflush(stdout);
}
static int serve_mode(const char *card, const char *home, int port) {
    char why[200] = "";
    if (!wifi_sync_init(home, why, sizeof(why))) {
        printf("STANDIN failed: %s\n", why);
        return 1;
    }
    WifiSyncSetup s = {.card = card, .home = home, .player_id = "Oasis-Standin-1", .model = "HiBy R1", .name = "Firmware stand-in",
                       .firmware = "Oasis Core (stand-in)", .storage = "STAND-IN", .format = "exfat", .port = port, .no_mdns = true,
                       .test_pair_yes = true, .take_backup = main_take};
    take_card = card;
    if (!wifi_sync_start(&s)) {
        WifiSyncState st;
        wifi_sync_state(&st);
        printf("STANDIN failed: %s\n", st.error);
        return 1;
    }
    WifiSyncState st;
    wifi_sync_state(&st);
    printf("STANDIN port %d\n", st.port);
    fflush(stdout);
    WifiSyncMain m = {.snapshot = stand_snapshot, .done = stand_done};
    /* Until stdin closes: the one who started it is gone. */
    for (;;) {
        wifi_sync_main(&m);
        struct timeval t = {.tv_usec = 20000};
        fd_set r;
        FD_ZERO(&r);
        FD_SET(0, &r);
        if (select(1, &r, NULL, NULL, &t) > 0) {
            char b[64];
            if (read(0, b, sizeof(b)) <= 0)
                break;
        }
    }
    wifi_sync_stop();
    return 0;
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc >= 4 && !strcmp(argv[1], "serve"))
        return serve_mode(argv[2], argv[3], argc > 4 ? atoi(argv[4]) : 0);
    if (argc < 3) {
        fprintf(stderr, "usage: %s <scratch folder> <tools/fixtures/named-backup-r1> | serve <card> <home> [port]\n", argv[0]);
        return 2;
    }
    vectors();
    mdns();
    switched_off(argv[1]);
    service(argv[1], argv[2]);
    printf(failures ? "wifi-sync: %d FAILED\n" : "wifi-sync: all good\n", failures);
    return failures ? 1 : 0;
}
