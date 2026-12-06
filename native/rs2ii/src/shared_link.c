/* A shared library's listener (D327), the wire: see shared_link.h, and sync-spec/SHARING.md and REMOTE.md for the
 * protocol. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "shared_link.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define PLAIN_MOST (64 * 1024) /* a pair or hello answer: a few hundred bytes */
#define DIAL_MS 6000
#define PLAIN_MS 15000
#define ASK_MS 30000
#define PAIR_MS 130000 /* the computer waits two minutes and then says so */
#define SLICE_MS 150

static const char *const WORDS[] = {"ok", "stopped", "unreachable", "unpaired", "refused", "declined", "mismatch", "missing", "failed", "broken"};
const char *sl_word(int r) { return r >= 0 && r <= SL_BROKEN ? WORDS[r] : "?"; }

static long long now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static int tell(char *why, size_t size, int result, const char *words) {
    if (why && size)
        snprintf(why, size, "%s", words);
    return result;
}
/* A library's own words, for the screen: no control characters, cut at a letter. */
static void words_of(char *out, size_t size, const char *s) {
    size_t n = s ? strlen(s) : 0;
    if (n > size - 1) {
        n = size - 1;
        while (n && ((unsigned char)s[n] & 0xC0) == 0x80)
            n--;
    }
    for (size_t i = 0; i < n; i++)
        out[i] = (unsigned char)s[i] < 0x20 || s[i] == 0x7f ? ' ' : s[i];
    out[n] = 0;
}

/* ---- The player's own files ---- */

static bool write_whole(const char *path, const void *data, size_t n) {
    char part[PATH_MAX];
    if (snprintf(part, sizeof(part), "%s.part", path) >= (int)sizeof(part))
        return false;
    int fd = open(part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0)
        return false;
    bool ok = write(fd, data, n) == (ssize_t)n && !fsync(fd);
    ok = !close(fd) && ok;
    ok = ok && !rename(part, path);
    if (!ok)
        unlink(part);
    return ok;
}
static bool make_folder(const char *path) {
    char p[PATH_MAX];
    if (snprintf(p, sizeof(p), "%s", path) >= (int)sizeof(p) || !p[0])
        return false;
    for (char *s = p + 1;; s++) {
        if (*s && *s != '/')
            continue;
        char c = *s;
        *s = 0;
        if (mkdir(p, 0755) && errno != EEXIST)
            return false;
        if (!c)
            break;
        *s = c;
    }
    struct stat st;
    return !stat(path, &st) && S_ISDIR(st.st_mode);
}
/* A field of a line: no tab, no line end. */
static void field(Buf *b, const char *s, char after) {
    for (; *s; s++) {
        char c = *s == '\t' || *s == '\n' || *s == '\r' ? ' ' : *s;
        buf_add(b, &c, 1);
    }
    buf_add(b, &after, 1);
}
/* home/offers.txt: library, computer, offer, what the pairing rests on, whether that offer is ended; one a line, tab
 * apart. The file is the player's own and small; a line it cannot read is left out rather than guessed at, which loses
 * at worst one offer's memory and never pairs anything. An offer remembered as ended must survive that, so a damaged
 * line is read as ended where its library is readable (shared_link.h).
 *
 * The fourth field keeps the three words the format shipped with (PR 131), which said what a pairing rests on and
 * whether the last offer is ended in one breath: made (an offer, not ended), code (the digits, not ended), ended
 * (nothing, ended). The fifth, ended or live, says ended-ness on its own; a line without it -- every line an older
 * build wrote -- reads exactly as it did then. An older build reading a line with it stops at the fourth field, as its
 * reader cuts the fourth at the next tab, so it sees what it always saw. Such a build writing the file drops the fifth
 * field, so a pairing resting on the digits with its offer ended reads back as not ended: a downgrade can let one
 * ended offer pair again, and nothing worse. */
int sl_load_offers(const char *home, SlOffer *out, int max) {
    char path[PATH_MAX], line[400];
    snprintf(path, sizeof(path), "%s/offers.txt", home);
    FILE *f = fopen(path, "re");
    int n = 0;
    while (f && n < max && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *parts[5] = {0}, *s = line;
        for (int i = 0; i < 5 && s; i++) {
            parts[i] = s;
            s = strchr(s, '\t');
            if (s)
                *s++ = 0;
        }
        SlOffer o = {0};
        if (!parts[0] || !parts[0][0] || strlen(parts[0]) >= sizeof(o.library))
            continue;
        snprintf(o.library, sizeof(o.library), "%s", parts[0]);
        /* Anything after the library that cannot be read leaves the record ended, never made: a record that said
         * "made" with no computer to name would be a pairing resting on an offer that forgetting the sync computer
         * could never reach, which is the one thing this must not leave behind. An empty computer is not damage --
         * that is a library forgotten before any offer came. */
        bool damaged = !parts[1] || !parts[2] || !parts[3];
        if (parts[1] && strlen(parts[1]) < sizeof(o.computer))
            snprintf(o.computer, sizeof(o.computer), "%s", parts[1]);
        else if (parts[1])
            damaged = true;
        if (parts[2] && strlen(parts[2]) < sizeof(o.offer))
            snprintf(o.offer, sizeof(o.offer), "%s", parts[2]);
        else if (parts[2])
            damaged = true;
        o.rests = SL_RESTS_NONE;
        o.ended = true;
        if (!damaged && (!strcmp(parts[3], "made") || !strcmp(parts[3], "code") || !strcmp(parts[3], "ended"))) {
            o.rests = !strcmp(parts[3], "made") ? SL_RESTS_OFFER : !strcmp(parts[3], "code") ? SL_RESTS_CODE : SL_RESTS_NONE;
            /* Without the fifth field, the fourth says ended-ness too, as it did when it was the only one. */
            o.ended = o.rests == SL_RESTS_NONE;
            if (parts[4] && !strcmp(parts[4], "ended"))
                o.ended = true;
            else if (parts[4] && !strcmp(parts[4], "live"))
                o.ended = false;
            else if (parts[4]) { /* there, and not readable: as damage is, ended and resting on nothing */
                o.rests = SL_RESTS_NONE;
                o.ended = true;
            }
        }
        /* Resting on an offer, but with no computer named: nothing could end it later, so it rests on nothing. */
        if (o.rests == SL_RESTS_OFFER && !o.computer[0]) {
            o.rests = SL_RESTS_NONE;
            o.ended = true;
        }
        out[n++] = o;
    }
    if (f)
        fclose(f);
    return n;
}

bool sl_save_offers(const char *home, const SlOffer *offers, int count) {
    Buf b = {0};
    char path[PATH_MAX];
    for (int i = 0; i < count; i++) {
        field(&b, offers[i].library, '\t');
        field(&b, offers[i].computer, '\t');
        field(&b, offers[i].offer, '\t');
        field(&b, offers[i].rests == SL_RESTS_OFFER ? "made" : offers[i].rests == SL_RESTS_CODE ? "code" : "ended", '\t');
        field(&b, offers[i].ended ? "ended" : "live", '\n');
    }
    snprintf(path, sizeof(path), "%s/offers.txt", home);
    bool ok = !b.bad && write_whole(path, b.p ? (const void *)b.p : "", b.n);
    buf_free(&b);
    if (!ok)
        printf("OASIS_SHARED the offers weren't kept: %s\n", strerror(errno));
    return ok;
}

bool sl_save_libraries(const char *home, const SlLibrary *libs, int count) {
    Buf b = {0};
    char path[PATH_MAX], t[200];
    for (int i = 0; i < count; i++) {
        field(&b, libs[i].id, '\t');
        ws_base64(libs[i].key, WS_DER_LEN, t);
        field(&b, t, '\t');
        snprintf(t, sizeof(t), "%lld", libs[i].paired);
        field(&b, t, '\t');
        field(&b, libs[i].app, '\t');
        field(&b, libs[i].host, '\t');
        snprintf(t, sizeof(t), "%d", libs[i].port);
        field(&b, t, '\t');
        field(&b, libs[i].name, '\n');
    }
    snprintf(path, sizeof(path), "%s/libraries.txt", home);
    bool ok = !b.bad && write_whole(path, b.p ? (const void *)b.p : "", b.n);
    buf_free(&b);
    if (!ok)
        printf("OASIS_SHARED the libraries weren't kept: %s\n", strerror(errno));
    return ok;
}
static int load_libraries(const char *home, SlLibrary *libs) {
    char path[PATH_MAX], line[900];
    snprintf(path, sizeof(path), "%s/libraries.txt", home);
    FILE *f = fopen(path, "re");
    int n = 0;
    while (f && n < SL_LIBRARIES && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *parts[7] = {0}, *s = line;
        for (int i = 0; i < 7 && s; i++) {
            parts[i] = s;
            s = i < 6 ? strchr(s, '\t') : NULL;
            if (s)
                *s++ = 0;
        }
        SlLibrary l = {0};
        if (!parts[6] || !parts[0][0] || strlen(parts[0]) >= sizeof(l.id) ||
            ws_unbase64(parts[1], l.key, sizeof(l.key)) != WS_DER_LEN)
            continue;
        snprintf(l.id, sizeof(l.id), "%s", parts[0]);
        l.paired = atoll(parts[2]);
        snprintf(l.app, sizeof(l.app), "%s", parts[3]);
        snprintf(l.host, sizeof(l.host), "%s", parts[4]);
        l.port = atoi(parts[5]);
        snprintf(l.name, sizeof(l.name), "%s", parts[6]);
        libs[n++] = l;
    }
    if (f)
        fclose(f);
    return n;
}
bool sl_load(const char *home, SlMe *me, SlLibrary *libs, int *count, char *why, size_t size) {
    char path[PATH_MAX], reason[160] = "";
    uint8_t raw[WS_RAW_LEN];
    *count = 0;
    if (!ws_crypto_ready(reason, sizeof(reason)))
        return tell(why, size, 0, reason);
    if (!make_folder(home))
        return tell(why, size, 0, "The player's folder for shared libraries couldn't be made");
    /* The ID: a random UUID (RFC 4122, version 4). */
    snprintf(path, sizeof(path), "%s/id.txt", home);
    me->id[0] = 0;
    FILE *f = fopen(path, "re");
    if (f) {
        if (fgets(me->id, sizeof(me->id), f))
            me->id[strcspn(me->id, "\r\n")] = 0;
        fclose(f);
    }
    if (strlen(me->id) != 36) {
        uint8_t u[16];
        char h[33];
        if (!ws_random(u, sizeof(u)))
            return tell(why, size, 0, "The player's ID couldn't be made");
        u[6] = (uint8_t)((u[6] & 0x0f) | 0x40);
        u[8] = (uint8_t)((u[8] & 0x3f) | 0x80);
        ws_hex(u, sizeof(u), h);
        snprintf(me->id, sizeof(me->id), "%.8s-%.4s-%.4s-%.4s-%.12s", h, h + 8, h + 12, h + 16, h + 20);
        if (!write_whole(path, me->id, strlen(me->id)))
            return tell(why, size, 0, "The player's ID couldn't be kept");
    }
    snprintf(path, sizeof(path), "%s/key", home);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        ssize_t n = read(fd, raw, sizeof(raw));
        close(fd);
        me->key = n == (ssize_t)sizeof(raw) ? ws_key_from_raw(raw) : NULL;
        memset(raw, 0, sizeof(raw));
        if (me->key) {
            *count = load_libraries(home, libs);
            return true;
        }
        printf("OASIS_SHARED the key kept is damaged: a new one, and every library pairs again\n");
    }
    me->key = ws_key_new();
    if (!me->key || !ws_key_raw(me->key, raw) || !write_whole(path, raw, sizeof(raw))) {
        ws_key_free(me->key);
        me->key = NULL;
        return tell(why, size, 0, "The player's key couldn't be kept");
    }
    memset(raw, 0, sizeof(raw));
    sl_save_libraries(home, libs, 0); /* paired with the key before: nothing of them opens now */
    return true;
}

/* ---- The socket ---- */

static bool halted(const volatile bool *stop) { return stop && *stop; }
/* Waits for events until a time: 1 ready, 0 time up, -1 stop. */
static int wait_for(int fd, short events, long long until, const volatile bool *stop) {
    for (;;) {
        if (halted(stop))
            return -1;
        long long left = until - now_ms();
        if (left <= 0)
            return 0;
        struct pollfd p = {.fd = fd, .events = events};
        int n = poll(&p, 1, left < SLICE_MS ? (int)left : SLICE_MS);
        if (n > 0)
            return 1;
        if (n < 0 && errno != EINTR)
            return 0;
    }
}
static int send_all(int fd, const uint8_t *p, size_t n, long long until, const volatile bool *stop) {
    while (n) {
        ssize_t k = send(fd, p, n, MSG_NOSIGNAL | MSG_DONTWAIT);
        if (k > 0) {
            p += k;
            n -= (size_t)k;
        } else if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            int w = wait_for(fd, POLLOUT, until, stop);
            if (w <= 0)
                return w < 0 ? SL_STOPPED : SL_BROKEN;
        } else if (!(k < 0 && errno == EINTR))
            return SL_BROKEN;
    }
    return SL_OK;
}
static int recv_all(int fd, uint8_t *p, size_t n, long long until, const volatile bool *stop) {
    while (n) {
        ssize_t k = recv(fd, p, n, MSG_DONTWAIT);
        if (k > 0) {
            p += k;
            n -= (size_t)k;
        } else if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            int w = wait_for(fd, POLLIN, until, stop);
            if (w <= 0)
                return w < 0 ? SL_STOPPED : SL_BROKEN;
        } else if (!(k < 0 && errno == EINTR))
            return SL_BROKEN;
    }
    return SL_OK;
}
bool sl_parse_address(const char *text, char *host, size_t size, int *port) {
    while (*text == ' ')
        text++;
    const char *colon = strrchr(text, ':');
    if (!colon || colon == text || (size_t)(colon - text) >= size)
        return false;
    size_t n = (size_t)(colon - text);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)text[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '_'))
            return false;
    }
    long v = 0;
    int digits = 0;
    const char *p = colon + 1;
    for (; *p >= '0' && *p <= '9' && digits < 6; p++, digits++)
        v = v * 10 + (*p - '0');
    while (*p == ' ')
        p++;
    if (!digits || *p || v < 1 || v > 65535)
        return false;
    memcpy(host, text, n);
    host[n] = 0;
    *port = (int)v;
    return true;
}
static int dial(const char *host, int port, const volatile bool *stop, int *out, char *why, size_t size) {
    struct addrinfo want = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *list = NULL;
    char service[16];
    *out = -1;
    snprintf(service, sizeof(service), "%d", port);
    if (!host[0] || port < 1 || port > 65535 || getaddrinfo(host, service, &want, &list) || !list)
        return tell(why, size, SL_UNREACHABLE, "The computer couldn't be found");
    int result = tell(why, size, SL_UNREACHABLE, "The computer doesn't answer");
    for (struct addrinfo *a = list; a && result == SL_UNREACHABLE; a = a->ai_next) {
        int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0), one = 1, error = 0;
        if (fd < 0)
            break;
        if (connect(fd, a->ai_addr, a->ai_addrlen) && errno != EINPROGRESS) {
            close(fd);
            continue;
        }
        int w = wait_for(fd, POLLOUT, now_ms() + DIAL_MS, stop);
        socklen_t n = sizeof(error);
        if (w == 1 && !getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &n) && !error) {
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
            setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
            *out = fd;
            result = SL_OK;
        } else {
            close(fd);
            if (w < 0)
                result = tell(why, size, SL_STOPPED, "");
        }
    }
    freeaddrinfo(list);
    return result;
}

/* ---- Frames before the keys ---- */

static void be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}
static uint32_t of_be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static int send_plain(int fd, Buf *json, const volatile bool *stop) {
    uint8_t head[4];
    if (json->bad)
        return SL_BROKEN;
    be32(head, (uint32_t)json->n);
    int r = send_all(fd, head, 4, now_ms() + PLAIN_MS, stop);
    return r ? r : send_all(fd, json->p, json->n, now_ms() + PLAIN_MS, stop);
}
/* The object received: *root in d, to be freed whatever comes. */
static int recv_plain(int fd, Doc *d, int *root, int ms, const volatile bool *stop) {
    uint8_t head[4];
    *d = (Doc){0};
    *root = -1;
    int r = recv_all(fd, head, 4, now_ms() + ms, stop);
    if (r)
        return r;
    uint32_t n = of_be32(head);
    if (n < 2 || n > PLAIN_MOST)
        return SL_BROKEN;
    uint8_t *p = malloc(n);
    r = p ? recv_all(fd, p, n, now_ms() + PLAIN_MS, stop) : SL_BROKEN;
    if (!r) {
        *root = j_parse_max(d, p, n, 2000);
        r = *root < 0 ? SL_BROKEN : SL_OK;
    }
    free(p);
    return r;
}
/* What an answer that isn't ok says. */
static int refusal(const Doc *d, int root, char *why, size_t size) {
    const char *error = j_str(d, root, "error"), *said = j_str(d, root, "why");
    int r = error && !strcmp(error, "unpaired")  ? SL_UNPAIRED
            : error && !strcmp(error, "missing") ? SL_MISSING
            : error && !strcmp(error, "failed")  ? SL_FAILED
                                                 : SL_REFUSED;
    if (why && size)
        words_of(why, size, said && said[0] ? said : r == SL_UNPAIRED ? "This player isn't paired with it any more" : "The computer refused");
    return r;
}
static int ended(int r, char *why, size_t size) {
    return tell(why, size, r, r == SL_STOPPED ? "" : "The connection to the computer ended");
}
/* A 16-byte nonce and a key as they travel. */
static bool nonce_of(const Doc *d, int root, const char *key, uint8_t out[WS_NONCE_LEN]) {
    uint8_t t[WS_NONCE_LEN + 4];
    const char *s = j_str(d, root, key);
    if (!s || ws_unbase64(s, t, sizeof(t)) != WS_NONCE_LEN)
        return false;
    memcpy(out, t, WS_NONCE_LEN);
    return true;
}
static bool key_of(const Doc *d, int root, const char *key, uint8_t out[WS_DER_LEN]) {
    uint8_t t[WS_DER_LEN + 8];
    const char *s = j_str(d, root, key);
    if (!s || ws_unbase64(s, t, sizeof(t)) != WS_DER_LEN || !ws_public_ok(t, WS_DER_LEN))
        return false;
    memcpy(out, t, WS_DER_LEN);
    return true;
}
static void put_b64(JW *w, const char *key, const uint8_t *p, size_t n) {
    char t[200];
    ws_base64(p, n, t);
    jw_key(w, key);
    jw_str(w, t);
}
static void put(JW *w, const char *key, const char *value) {
    jw_key(w, key);
    jw_str(w, value);
}

/* ---- Pairing, the listener's side ---- */

int sl_pair(const SlMe *me, const char *host, int port, sl_code_cb code, void *user, const volatile bool *stop, SlLibrary *out,
            char *why, size_t size) {
    int fd, root, r = dial(host, port, stop, &fd, why, size);
    if (r)
        return r;
    Buf b = {0};
    JW w = {.b = &b};
    Doc d;
    SlLibrary lib = {.port = port};
    uint8_t theirs[WS_DER_LEN], commit[WS_KEY_LEN + 4], want[WS_KEY_LEN], mine[WS_NONCE_LEN], np[WS_NONCE_LEN];
    snprintf(lib.host, sizeof(lib.host), "%s", host);
    jw_begin(&w, '{');
    put(&w, "op", "pair");
    jw_key(&w, "v");
    jw_int(&w, 1);
    put(&w, "listener", me->name);
    put(&w, "listenerID", me->id);
    put(&w, "kind", "player");
    put_b64(&w, "key", ws_key_public(me->key), WS_DER_LEN);
    jw_end(&w, '}');
    r = send_plain(fd, &b, stop);
    buf_free(&b);
    if (!r)
        r = recv_plain(fd, &d, &root, PLAIN_MS, stop);
    else
        d = (Doc){0};
    if (r)
        r = ended(r, why, size);
    else if (j_bool(&d, root, "ok") != 1)
        r = refusal(&d, root, why, size);
    else {
        const char *id = j_str(&d, root, "libraryID"), *name = j_str(&d, root, "name"), *app = j_str(&d, root, "app"),
                   *said = j_str(&d, root, "commit");
        if (!id || !id[0] || strlen(id) >= sizeof(lib.id) || strpbrk(id, "\t\r\n") || !key_of(&d, root, "key", theirs) || !said ||
            ws_unbase64(said, commit, sizeof(commit)) != WS_KEY_LEN)
            r = tell(why, size, SL_BROKEN, "The computer's answer wasn't a pairing");
        else {
            snprintf(lib.id, sizeof(lib.id), "%s", id);
            words_of(lib.name, sizeof(lib.name), name && name[0] ? name : id);
            words_of(lib.app, sizeof(lib.app), app ? app : "");
            memcpy(lib.key, theirs, WS_DER_LEN);
        }
    }
    j_free(&d);
    if (!r && !ws_random(mine, sizeof(mine)))
        r = tell(why, size, SL_FAILED, "The player couldn't make its part of the pairing");
    if (!r) {
        b = (Buf){0};
        w = (JW){.b = &b};
        jw_begin(&w, '{');
        put_b64(&w, "nonce", mine, sizeof(mine));
        jw_end(&w, '}');
        r = send_plain(fd, &b, stop);
        buf_free(&b);
        if (!r)
            r = recv_plain(fd, &d, &root, PLAIN_MS, stop);
        else
            d = (Doc){0};
        if (r)
            r = ended(r, why, size);
        else if (!nonce_of(&d, root, "nonce", np))
            r = j_bool(&d, root, "ok") == 0 ? refusal(&d, root, why, size) : tell(why, size, SL_BROKEN, "The computer's answer wasn't a pairing");
        j_free(&d);
    }
    /* What it promised before it knew this player's nonce. */
    if (!r && (!ws_commitment_as(&WS_LIBRARY_LABELS, theirs, ws_key_public(me->key), np, want) || memcmp(want, commit, WS_KEY_LEN)))
        r = tell(why, size, SL_MISMATCH, "Something on the network changed the pairing. Nothing was paired.");
    int six = r ? -1 : ws_pairing_code_as(&WS_LIBRARY_LABELS, ws_key_public(me->key), theirs, mine, np);
    if (!r && six < 0)
        r = tell(why, size, SL_FAILED, "The player couldn't make the code");
    if (!r) {
        char digits[8];
        snprintf(digits, sizeof(digits), "%06d", six);
        if (code)
            code(user, digits, lib.name);
        r = recv_plain(fd, &d, &root, PAIR_MS, stop);
        if (r)
            r = ended(r, why, size);
        else if (j_bool(&d, root, "paired") != 1) {
            const char *said = j_str(&d, root, "why");
            r = SL_DECLINED;
            if (why && size)
                words_of(why, size, said && said[0] ? said : "It wasn't allowed on the computer.");
        }
        j_free(&d);
    }
    close(fd);
    if (!r) {
        lib.paired = (long long)time(NULL);
        *out = lib;
    }
    return r;
}

/* ---- A connection to a paired library ---- */

void sl_close(SlLink *l) {
    if (l->fd >= 0)
        close(l->fd);
    l->fd = -1;
    buf_free(&l->in);
    buf_free(&l->json);
    memset(l->send_key, 0, sizeof(l->send_key));
    memset(l->receive_key, 0, sizeof(l->receive_key));
}
int sl_open(SlLink *l, const SlMe *me, const SlLibrary *lib, const char *host, int port, const volatile bool *stop, char *why, size_t size) {
    *l = (SlLink){.fd = -1, .stop = stop};
    int root, r = dial(host, port, stop, &l->fd, why, size);
    if (r)
        return r;
    uint8_t nl[WS_NONCE_LEN], np[WS_NONCE_LEN], eph[WS_DER_LEN];
    WsKey *mine = ws_key_new();
    Doc d = {0};
    if (!mine || !ws_random(nl, sizeof(nl)))
        r = tell(why, size, SL_FAILED, "The player couldn't make the connection's keys");
    if (!r) {
        Buf b = {0};
        JW w = {.b = &b};
        jw_begin(&w, '{');
        put(&w, "op", "hello");
        jw_key(&w, "v");
        jw_int(&w, 1);
        put(&w, "listenerID", me->id);
        put_b64(&w, "eph", ws_key_public(mine), WS_DER_LEN);
        put_b64(&w, "nonce", nl, sizeof(nl));
        jw_end(&w, '}');
        r = send_plain(l->fd, &b, stop);
        buf_free(&b);
        if (!r)
            r = recv_plain(l->fd, &d, &root, PLAIN_MS, stop);
        if (r)
            r = ended(r, why, size);
        else if (j_bool(&d, root, "ok") != 1)
            r = refusal(&d, root, why, size);
        else {
            const char *id = j_str(&d, root, "libraryID");
            if (!id || strcmp(id, lib->id)) /* another computer has the address now */
                r = tell(why, size, SL_MISMATCH, "Another library answers at that address");
            else if (!key_of(&d, root, "eph", eph) || !nonce_of(&d, root, "nonce", np))
                r = tell(why, size, SL_BROKEN, "The computer's answer wasn't a hello");
            else if (!ws_session_keys_as(&WS_LIBRARY_LABELS, me->key, lib->key, mine, eph, nl, np, l->send_key, l->receive_key))
                r = tell(why, size, SL_FAILED, "The player couldn't make the connection's keys");
        }
        j_free(&d);
    }
    ws_key_free(mine);
    if (r)
        sl_close(l);
    return r;
}

JW *sl_begin(SlLink *l, const char *op) {
    l->json.n = 0;
    l->json.bad = false;
    l->w = (JW){.b = &l->json};
    jw_begin(&l->w, '{');
    jw_key(&l->w, "id");
    jw_int(&l->w, l->next_id);
    put(&l->w, "op", op);
    return &l->w;
}
/* The request begun, sealed and sent. */
static int send_request(SlLink *l) {
    jw_end(&l->w, '}');
    size_t n = l->json.n;
    if (l->json.bad || l->fd < 0 || n + 4 + WS_TAG_LEN > SL_FRAME)
        return SL_BROKEN;
    uint8_t *f = malloc(n + 8 + WS_TAG_LEN);
    if (!f)
        return SL_BROKEN;
    be32(f, (uint32_t)(n + 4 + WS_TAG_LEN));
    be32(f + 4, (uint32_t)n);
    memcpy(f + 8, l->json.p, n);
    bool sealed = ws_seal(l->send_key, l->sent++, f, f + 4, n + 4, f + 8 + n);
    int r = sealed ? send_all(l->fd, f, n + 8 + WS_TAG_LEN, now_ms() + ASK_MS, l->stop) : SL_BROKEN;
    free(f);
    return r;
}
/* One sealed message: its object in d, its bytes after. */
static int recv_message(SlLink *l, Doc *d, int *root, const uint8_t **data, size_t *dn, long long until) {
    uint8_t head[4];
    *d = (Doc){0};
    *root = -1;
    int r = recv_all(l->fd, head, 4, until, l->stop);
    if (r)
        return r;
    uint32_t n = of_be32(head);
    l->in.n = 0;
    l->in.bad = false;
    if (n < 4 + 2 + WS_TAG_LEN || n > SL_FRAME || !buf_cap(&l->in, n))
        return SL_BROKEN;
    r = recv_all(l->fd, l->in.p, n, until, l->stop);
    if (r)
        return r;
    size_t plain = n - WS_TAG_LEN;
    if (!ws_open(l->receive_key, l->received++, head, l->in.p, plain, l->in.p + plain))
        return SL_MISMATCH;
    uint32_t jn = of_be32(l->in.p);
    if (jn > plain - 4)
        return SL_BROKEN;
    *root = j_parse_max(d, l->in.p + 4, jn, SL_NODES);
    if (*root < 0)
        return SL_BROKEN;
    if (data)
        *data = l->in.p + 4 + jn;
    if (dn)
        *dn = plain - 4 - jn;
    return SL_OK;
}
/* An event: noted. */
static bool take_event(SlLink *l, const Doc *d, int root) {
    const char *event = j_str(d, root, "event");
    if (event && !strcmp(event, "library"))
        l->library_changed = true;
    return event != NULL;
}
int sl_ask(SlLink *l, Doc *d, int *root, const uint8_t **data, size_t *dn, char *why, size_t size) {
    long long id = l->next_id++, until = now_ms() + ASK_MS;
    int r = send_request(l);
    *d = (Doc){0};
    while (!r) {
        r = recv_message(l, d, root, data, dn, until);
        if (r)
            break;
        if (take_event(l, d, *root)) {
            j_free(d);
            continue;
        }
        if (j_long(d, *root, "id", -1) != id) { /* answered in order, one at a time: another number is not this protocol */
            r = SL_BROKEN;
            break;
        }
        if (j_bool(d, *root, "ok") == 1)
            return SL_OK;
        r = refusal(d, *root, why, size);
        j_free(d);
        if (r == SL_UNPAIRED)
            sl_close(l);
        return r;
    }
    j_free(d);
    sl_close(l);
    if (r == SL_MISMATCH)
        return tell(why, size, r, "What the computer sent couldn't be opened. Pair with it again.");
    return ended(r, why, size);
}
bool sl_idle(SlLink *l) {
    for (int i = 0; i < 16 && l->fd >= 0; i++) {
        struct pollfd p = {.fd = l->fd, .events = POLLIN};
        if (poll(&p, 1, 0) <= 0)
            return true;
        Doc d;
        int root, r = recv_message(l, &d, &root, NULL, NULL, now_ms() + PLAIN_MS);
        bool event = !r && take_event(l, &d, root);
        j_free(&d);
        if (!event) /* ended, or an answer nobody asked for */
            sl_close(l);
    }
    return l->fd >= 0;
}

/* ---- The requests with answers of their own ---- */

/* A word in a list of them. */
static bool lists(const Doc *d, int list, const char *word) {
    if (list < 0 || d->nodes[list].type != J_ARR)
        return false;
    for (int n = d->nodes[list].first; n >= 0; n = d->nodes[n].next)
        if (d->nodes[n].type == J_STR && !d->nodes[n].nul && !strcmp(d->nodes[n].str, word))
            return true;
    return false;
}
int sl_info(SlLink *l, const SlMe *me, SlInfo *out, char *why, size_t size) {
    Doc d;
    int root, r;
    JW *w = sl_begin(l, "info");
    if (me->player_id[0])
        put(w, "playerID", me->player_id);
    *out = (SlInfo){.tracks = -1};
    r = sl_ask(l, &d, &root, NULL, NULL, why, size);
    if (r)
        return r;
    int library = j_get(&d, root, "library"), can = j_get(&d, root, "can"), no = j_get(&d, root, "noPick");
    const struct {
        char *to;
        size_t size;
        int obj;
        const char *key;
    } FIELDS[] = {{out->name, sizeof(out->name), root, "name"},       {out->app, sizeof(out->app), root, "app"},
                  {out->edition, sizeof(out->edition), root, "edition"}, {out->version, sizeof(out->version), root, "version"},
                  {out->library_name, sizeof(out->library_name), library, "name"},
                  {out->no_pick, sizeof(out->no_pick), no, "reason"}, {out->no_pick_why, sizeof(out->no_pick_why), no, "why"}};
    for (size_t i = 0; i < sizeof(FIELDS) / sizeof(FIELDS[0]); i++)
        words_of(FIELDS[i].to, FIELDS[i].size, FIELDS[i].obj >= 0 ? j_str(&d, FIELDS[i].obj, FIELDS[i].key) : NULL);
    const char *id = j_str(&d, library, "id"); /* compared, so whole or not at all */
    if (id && strlen(id) < sizeof(out->library_id))
        snprintf(out->library_id, sizeof(out->library_id), "%s", id);
    long long tracks = library >= 0 ? j_long(&d, library, "tracks", -1) : -1;
    out->tracks = tracks >= 0 && tracks < INT_MAX ? (int)tracks : -1;
    out->browse = lists(&d, can, "browse");
    out->search = lists(&d, can, "search");
    out->art = lists(&d, can, "art");
    out->pick = lists(&d, can, "pick");
    out->estimate = lists(&d, can, "estimate");
    j_free(&d);
    return SL_OK;
}
static int plain_ask(SlLink *l, char *why, size_t size) {
    Doc d;
    int root, r = sl_ask(l, &d, &root, NULL, NULL, why, size);
    if (!r)
        j_free(&d);
    return r;
}
int sl_ping(SlLink *l, char *why, size_t size) {
    sl_begin(l, "ping");
    return plain_ask(l, why, size);
}
int sl_watch(SlLink *l, char *why, size_t size) {
    JW *w = sl_begin(l, "watch");
    jw_key(w, "what");
    jw_begin(w, '[');
    jw_str(w, "library");
    jw_end(w, ']');
    return plain_ask(l, why, size);
}
int sl_art(SlLink *l, const char *art, int pixels, const uint8_t **jpeg, size_t *n, char *why, size_t size) {
    Doc d;
    int root, r;
    JW *w = sl_begin(l, "art");
    put(w, "art", art);
    jw_key(w, "size");
    jw_int(w, pixels < 64 ? 64 : pixels > 1200 ? 1200 : pixels);
    r = sl_ask(l, &d, &root, jpeg, n, why, size);
    if (!r)
        j_free(&d); /* the bytes are the link's, not the document's */
    return r;
}
static int count_of(const Doc *d, int root, const char *key) {
    long long v = j_long(d, root, key, 0);
    return v < 0 ? 0 : v > INT_MAX ? INT_MAX : (int)v;
}
int sl_estimate(SlLink *l, const SlMe *me, const char *card, const char *changes, size_t n, SlEstimate *out, char *why, size_t size) {
    Doc d;
    int root, r;
    JW *w = sl_begin(l, "estimate");
    put(w, "playerID", me->player_id);
    put(w, "card", card);
    if (n) {
        jw_raw(w, ",");
        buf_add(w->b, changes, n);
    }
    r = sl_ask(l, &d, &root, NULL, NULL, why, size);
    if (r)
        return r;
    *out = (SlEstimate){.tracks = count_of(&d, root, "tracks"), .copy = count_of(&d, root, "copy"), .remove = count_of(&d, root, "remove"),
                        .waiting = count_of(&d, root, "waiting"), .unknown = count_of(&d, root, "unknown"),
                        .bytes = j_long(&d, root, "bytes", 0), .free = j_long(&d, root, "free", -1), .room = j_long(&d, root, "room", -1),
                        .short_by = j_long(&d, root, "short", 0), .fits = j_bool(&d, root, "fits") == 1};
    j_free(&d);
    return SL_OK;
}
