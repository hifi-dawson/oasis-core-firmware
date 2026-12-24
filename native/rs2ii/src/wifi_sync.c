/* Wi-Fi sync (D297), the player's end: see wifi_sync.h, and sync-spec/WIFI.md for the protocol. The working
 * references are the Mac's Sync/Wifi/LauncherStandIn.swift, Windows' Sync/Wifi/LauncherStandIn.cs and the Launcher's
 * sync/SyncSession.kt; where they say the same, this does too. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "wifi_sync.h"

#include "backup.h" /* a refusal's words; the taking in itself is setup.take_backup */
#include "card_layout.h"
#include "wifi_sync_crypto.h"
#include "wifi_sync_mdns.h"
#include "ws_json.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define MAX_PLAIN (1 << 20)          /* a frame before the keys */
#define MAX_FRAME (9 << 20)          /* a sealed frame */
#define CHUNK (4 << 20)              /* the most a read or a write carries */
#define HEADS_MOST 65536             /* heads' count */
#define REPLY_DATA_MOST (8 << 20)    /* what one answer carries after its JSON */
#define DATA_AT (8 + 65536)          /* where an answer's bytes are put while its JSON is made */
#define PLAIN_TIMEOUT_S 30
#define IDLE_TIMEOUT_S 600           /* WIFI.md: a connection idle for ten minutes is closed */
#define SEND_TIMEOUT_S 60
#define PAIR_WAIT_S 120              /* the listener has two minutes to answer */
#define PAIR_TRIES 5                 /* a minute */
#define CONNECTIONS 4
#define HOLD_MS 30000                /* a request this recent holds standby off */
#define SNAPSHOT_WAIT_S 15
#define DONE_WAIT_S 240              /* Oasis Core on a computer waits 300 s for done's answer */

/* ---- What the service holds ---- */

typedef struct {
    char id[64], name[WIFI_SYNC_NAME];
    uint8_t key[WS_DER_LEN];
    long long paired;
    int away;
} Computer;

typedef struct Conn {
    int fd;
    bool used, session;
    char computer_id[64], computer[WIFI_SYNC_NAME];
    uint8_t send_key[WS_KEY_LEN], receive_key[WS_KEY_LEN];
    uint64_t sent, received;
    Buf in;
    /* A write under way: chunks in order to a temporary file beside its place. */
    int wfd;
    char wpath[PATH_MAX], wtemp[PATH_MAX], wtarget[PATH_MAX];
    long long wsize;
    bool wexisted;
    WsSha256 wsha;
    bool recorded; /* it wrote sync.json, and the player has not been told since (record_left) */
} Conn;

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;     /* everything below, but the requests' own state */
static pthread_mutex_t req_mu = PTHREAD_MUTEX_INITIALIZER; /* one request at a time, from every connection */
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static bool inited, running, stopping;
static char home[PATH_MAX];
static WsKey *me;
static Computer computers[WIFI_SYNC_COMPUTERS];
static int computer_count;
static char connect_at[40]; /* the last Reconnect, for the TXT record */
static WifiSyncSetup setup;
static char setup_text[10][256]; /* setup's strings, copied */
static int listen_fd = -1;
static pthread_t listener;
static Conn conns[CONNECTIONS];
static int conn_threads;
static WifiSyncState state;
static char busy_why[160];
static uint32_t last_request_ms;
static long long pair_tries[PAIR_TRIES];
static long long sync_at_ms, copying_at_ms; /* the sync's start and its first music's, by the clock that never jumps */
static WifiSyncLast last;
static int pair_answer; /* -1 waiting, 0 no, 1 yes */
static unsigned pair_seq;
static char music_folder[256] = "Music", playlist_folder[256] = "Playlist";
static Buf out, jbuf; /* the answer being made: under req_mu */

static uint32_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000);
}
static void changed_locked(void) { state.serial++; }
static long long steady_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* ---- The player's own files: home/key, home/computers.txt, home/connect.txt, home/writing.txt ---- */

static void home_path(char *out_path, size_t size, const char *name) { snprintf(out_path, size, "%s/%s", home, name); }

static bool mkdirs(const char *path) {
    char p[PATH_MAX];
    if (snprintf(p, sizeof(p), "%s", path) >= (int)sizeof(p))
        return false;
    for (char *s = p + 1; *s; s++)
        if (*s == '/') {
            *s = 0;
            if (mkdir(p, 0755) && errno != EEXIST)
                return false;
            *s = '/';
        }
    if (mkdir(p, 0755) && errno != EEXIST)
        return false;
    struct stat st;
    return !stat(p, &st) && S_ISDIR(st.st_mode);
}

/* A whole file written to a ".part" beside it, flushed, then renamed: a power cut leaves the old one or the new. */
static bool write_whole(const char *path, const void *data, size_t n, mode_t mode) {
    char part[PATH_MAX];
    if (snprintf(part, sizeof(part), "%s.part", path) >= (int)sizeof(part))
        return false;
    int fd = open(part, O_WRONLY | O_CREAT | O_TRUNC, mode);
    if (fd < 0)
        return false;
    bool ok = write(fd, data, n) == (ssize_t)n && !fsync(fd);
    ok = !close(fd) && ok;
    ok = ok && !rename(part, path);
    if (!ok)
        unlink(part);
    return ok;
}

static void save_computers_locked(void) {
    Buf b = {0};
    for (int i = 0; i < computer_count; i++) {
        char key[200], line[600];
        ws_base64(computers[i].key, WS_DER_LEN, key);
        char name[WIFI_SYNC_NAME];
        snprintf(name, sizeof(name), "%s", computers[i].name);
        for (char *p = name; *p; p++) /* one line each, tabs between */
            if (*p == '\t' || *p == '\n' || *p == '\r')
                *p = ' ';
        int n = snprintf(line, sizeof(line), "%s\t%s\t%lld\t%d\t%s\n", computers[i].id, key, computers[i].paired, computers[i].away, name);
        buf_add(&b, line, (size_t)n);
    }
    char path[PATH_MAX];
    home_path(path, sizeof(path), "computers.txt");
    if (!write_whole(path, b.p ? (const void *)b.p : "", b.n, 0600))
        printf("OASIS_WIFI_SYNC computers not kept: %s\n", strerror(errno));
    buf_free(&b);
}

static void load_computers_locked(void) {
    char path[PATH_MAX], line[700];
    home_path(path, sizeof(path), "computers.txt");
    computer_count = 0;
    FILE *f = fopen(path, "r");
    while (f && computer_count < WIFI_SYNC_COMPUTERS && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *parts[5] = {0}, *s = line;
        for (int i = 0; i < 5 && s; i++) {
            parts[i] = s;
            s = i < 4 ? strchr(s, '\t') : NULL;
            if (s)
                *s++ = 0;
        }
        Computer c = {0};
        if (!parts[4] || !parts[0][0] || strlen(parts[0]) >= sizeof(c.id) || ws_unbase64(parts[1], c.key, sizeof(c.key)) != WS_DER_LEN)
            continue;
        snprintf(c.id, sizeof(c.id), "%s", parts[0]);
        c.paired = atoll(parts[2]);
        c.away = atoi(parts[3]);
        if (c.away < WIFI_SYNC_HERE || c.away > WIFI_SYNC_AWAY_PLAYER)
            c.away = WIFI_SYNC_HERE;
        snprintf(c.name, sizeof(c.name), "%s", parts[4]);
        computers[computer_count++] = c;
    }
    if (f)
        fclose(f);
    home_path(path, sizeof(path), "connect.txt");
    connect_at[0] = 0;
    if ((f = fopen(path, "r"))) {
        if (fgets(connect_at, sizeof(connect_at), f))
            connect_at[strcspn(connect_at, "\r\n")] = 0;
        fclose(f);
    }
}

/* ---- The last sync (D445) ---- */

static void last_save_locked(void) {
    Buf b = {0};
    JW w = {.b = &b};
    jw_begin(&w, '{');
    jw_key(&w, "computer");
    jw_str(&w, last.computer);
    const struct {
        const char *key;
        long long v;
    } N[] = {{"outcome", last.outcome}, {"ended", last.ended},           {"seconds", last.seconds},
             {"tracks", last.tracks},   {"removed", last.removed},       {"bytes", last.bytes},
             {"plays", last.took.plays}, {"favorites", last.took.favorites}, {"places", last.took.places}};
    for (size_t i = 0; i < sizeof(N) / sizeof(N[0]); i++) {
        jw_key(&w, N[i].key);
        jw_int(&w, N[i].v);
    }
    jw_end(&w, '}');
    char path[PATH_MAX];
    home_path(path, sizeof(path), "sync-last.json");
    if (!write_whole(path, b.p ? (const void *)b.p : "", b.n, 0600))
        printf("OASIS_WIFI_SYNC the last sync not kept: %s\n", strerror(errno));
    buf_free(&b);
}
static void last_load_locked(void) {
    char path[PATH_MAX], text[2048];
    last = (WifiSyncLast){0};
    home_path(path, sizeof(path), "sync-last.json");
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    size_t n = fread(text, 1, sizeof(text), f);
    fclose(f);
    Doc d = {0};
    int r = j_parse(&d, text, n);
    const char *computer = r >= 0 ? j_str(&d, r, "computer") : NULL;
    if (computer && computer[0]) {
        snprintf(last.computer, sizeof(last.computer), "%s", computer);
        last.outcome = (int)j_long(&d, r, "outcome", WIFI_SYNC_DONE);
        last.ended = j_long(&d, r, "ended", 0);
        last.seconds = (int)j_long(&d, r, "seconds", 0);
        last.tracks = (int)j_long(&d, r, "tracks", 0);
        last.removed = (int)j_long(&d, r, "removed", 0);
        last.bytes = j_long(&d, r, "bytes", 0);
        last.took = (WifiSyncTook){(int)j_long(&d, r, "plays", 0), (int)j_long(&d, r, "favorites", 0), (int)j_long(&d, r, "places", 0)};
    }
    j_free(&d);
}
static void sync_begins_locked(const char *computer) {
    state.syncing = true;
    sync_at_ms = steady_ms();
    copying_at_ms = 0;
    state.progress.started = (long long)time(NULL);
    snprintf(state.computer, sizeof(state.computer), "%s", computer);
    if (setup.sync_began)
        setup.sync_began(computer);
}
/* The sync under way over, however it ended: what it did kept, and the screen's counts begun again. */
static void sync_ends_locked(int outcome, const WifiSyncTook *took) {
    if (!state.syncing)
        return;
    last = (WifiSyncLast){.outcome = outcome,
                          .ended = (long long)time(NULL),
                          .seconds = (int)((steady_ms() - sync_at_ms) / 1000),
                          .tracks = state.progress.written + state.progress.replaced,
                          .removed = state.progress.removed,
                          .bytes = state.progress.bytes,
                          .took = took ? *took : (WifiSyncTook){0}};
    snprintf(last.computer, sizeof(last.computer), "%s", state.computer);
    last_save_locked();
    if (setup.sync_over)
        setup.sync_over();
    state.syncing = false;
    state.progress = (WifiSyncProgress){.plan_files = -1, .plan_removing = -1};
}

static Computer *computer_locked(const char *id) {
    for (int i = 0; id && i < computer_count; i++)
        if (!strcmp(computers[i].id, id))
            return &computers[i];
    return NULL;
}

/* The key made once and kept: its 32 bytes, readable by Oasis alone. */
static bool load_key(char *why, size_t size) {
    char path[PATH_MAX];
    uint8_t raw[WS_RAW_LEN];
    home_path(path, sizeof(path), "key");
    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        ssize_t n = read(fd, raw, sizeof(raw));
        close(fd);
        if (n == (ssize_t)sizeof(raw) && (me = ws_key_from_raw(raw))) {
            memset(raw, 0, sizeof(raw));
            return true;
        }
        printf("OASIS_WIFI_SYNC the key kept is damaged: a new one, and every computer pairs again\n");
    }
    WsKey *k = ws_key_new();
    if (!k || !ws_key_raw(k, raw) || !write_whole(path, raw, sizeof(raw), 0600)) {
        ws_key_free(k);
        snprintf(why, size, "%s", "The player's key couldn't be kept");
        return false;
    }
    memset(raw, 0, sizeof(raw));
    me = k;
    computer_count = 0; /* paired with the old key: none of them opens anything now */
    save_computers_locked();
    return true;
}

/* The temporary file of the write under way, noted in /tmp: a restart of Oasis mid-write (a share, an update) leaves
 * it, and it goes at the next start. In /tmp, as a note written to the player's own storage twice a file would wear it
 * and slow every sync; a power cut mid-write leaves a hidden .oasis-tmp file on the card. One note per home. */
static void writing_note(char *out, size_t size) {
    uint32_t h = 2166136261u;
    for (const char *p = home; *p; p++)
        h = (h ^ (uint8_t)*p) * 16777619u;
    snprintf(out, size, "/tmp/oasis-wifi-sync-%08x.txt", h);
}
static void tidy_last_write(void) {
    char path[PATH_MAX], temp[PATH_MAX] = "";
    writing_note(path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    if (fgets(temp, sizeof(temp), f))
        temp[strcspn(temp, "\r\n")] = 0;
    fclose(f);
    size_t n = strlen(temp), card_n = strlen(setup.card ? setup.card : "");
    if (n > 10 && !strcmp(temp + n - 10, ".oasis-tmp") && card_n && !strncmp(temp, setup.card, card_n) && temp[card_n] == '/' &&
        !unlink(temp))
        printf("OASIS_WIFI_SYNC a write cut short taken away\n");
    unlink(path);
}
static void note_writing(const char *temp) {
    char path[PATH_MAX];
    writing_note(path, sizeof(path));
    if (temp && temp[0])
        write_whole(path, temp, strlen(temp), 0600);
    else
        unlink(path);
}

/* ---- The TXT record ---- */

static void txt_locked(char rows[][256], int *n) {
    *n = 0;
    snprintf(rows[(*n)++], 256, "v=1");
    snprintf(rows[(*n)++], 256, "id=%s", setup.player_id);
    snprintf(rows[(*n)++], 256, "model=%s", setup.model);
    snprintf(rows[(*n)++], 256, "name=%s", setup.name);
    if (setup.storage && setup.storage[0])
        snprintf(rows[(*n)++], 256, "storage=%s", setup.storage);
    if (state.want[0])
        snprintf(rows[(*n)++], 256, "want=%s", state.want);
    if (connect_at[0])
        snprintf(rows[(*n)++], 256, "connect=%s", connect_at);
}
static void announce_locked(void) {
    if (!running || setup.no_mdns)
        return;
    char rows[8][256];
    const char *ptrs[8];
    int n;
    txt_locked(rows, &n);
    for (int i = 0; i < n; i++)
        ptrs[i] = rows[i];
    ws_mdns_update(ptrs, n);
}

/* ---- The interface thread's work, which a connection waits for ---- */

enum { JOB_NONE, JOB_SNAPSHOT, JOB_DONE };
static struct {
    int kind;
    unsigned seq;
    bool taken, finished, orphan;
    char computer[WIFI_SYNC_NAME];
    char changed[WIFI_SYNC_CHANGED][256];
    int n;
    WifiSyncProgress what;
    int step;
    long long due_ms; /* a step waits until then: the frame that says it first */
    WifiSyncTook took;
} job;
#define STEP_SEEN_MS 60
static unsigned job_seq;

static void deadline(struct timespec *t, int seconds) {
    clock_gettime(CLOCK_REALTIME, t);
    t->tv_sec += seconds;
}

/* Posted and waited for: false when it was given up (the service stopping, or the interface thread not there). */
static bool run_on_main(int kind, const char *computer, char (*changed)[256], int n, const WifiSyncProgress *what, WifiSyncTook *took,
                        int wait_s) {
    struct timespec until;
    deadline(&until, wait_s);
    pthread_mutex_lock(&mu);
    while (job.kind != JOB_NONE && !stopping) /* another connection's first */
        if (pthread_cond_timedwait(&cv, &mu, &until) == ETIMEDOUT)
            break;
    if (job.kind != JOB_NONE || stopping) {
        pthread_mutex_unlock(&mu);
        return false;
    }
    unsigned seq = ++job_seq;
    job.kind = kind;
    job.seq = seq;
    job.taken = job.finished = job.orphan = false;
    snprintf(job.computer, sizeof(job.computer), "%s", computer ? computer : "");
    job.n = n;
    for (int i = 0; i < n && i < WIFI_SYNC_CHANGED; i++)
        snprintf(job.changed[i], sizeof(job.changed[i]), "%s", changed[i]);
    job.what = what ? *what : (WifiSyncProgress){0};
    job.step = 0;
    job.due_ms = kind == JOB_DONE ? steady_ms() + STEP_SEEN_MS : 0;
    job.took = (WifiSyncTook){0};
    while (!job.finished && !stopping)
        if (pthread_cond_timedwait(&cv, &mu, &until) == ETIMEDOUT)
            break;
    bool done = job.finished && job.seq == seq;
    if (done && took)
        *took = job.took;
    if (job.seq == seq) {
        if (job.taken && !job.finished)
            job.orphan = true; /* the interface thread clears it once it is through */
        else
            job.kind = JOB_NONE;
    }
    pthread_cond_broadcast(&cv);
    pthread_mutex_unlock(&mu);
    return done;
}

void wifi_sync_main(const WifiSyncMain *m) {
    pthread_mutex_lock(&mu);
    if (job.kind == JOB_NONE || job.finished || steady_ms() < job.due_ms) {
        pthread_mutex_unlock(&mu);
        return;
    }
    job.taken = true;
    int kind = job.kind, n = job.n, step = job.step;
    bool more = false;
    WifiSyncTook took = job.took;
    char computer[WIFI_SYNC_NAME];
    static char changed[WIFI_SYNC_CHANGED][256];
    snprintf(computer, sizeof(computer), "%s", job.computer);
    for (int i = 0; i < n && i < WIFI_SYNC_CHANGED; i++)
        memcpy(changed[i], job.changed[i], sizeof(changed[i]));
    WifiSyncProgress what = job.what;
    pthread_mutex_unlock(&mu);
    if (kind == JOB_SNAPSHOT && m && m->snapshot)
        m->snapshot(m->user);
    else if (kind == JOB_DONE && m && m->done)
        more = m->done(m->user, computer, changed, n, &what, step, &took);
    pthread_mutex_lock(&mu);
    job.took = took;
    if (more) { /* the next once a frame has said it */
        job.step++;
        job.due_ms = steady_ms() + STEP_SEEN_MS;
        if (state.syncing)
            state.progress.step = job.step;
        changed_locked();
        pthread_mutex_unlock(&mu);
        return;
    }
    job.finished = true;
    if (job.orphan)
        job.kind = JOB_NONE;
    pthread_cond_broadcast(&cv);
    pthread_mutex_unlock(&mu);
}

/* ---- The connection: bytes and frames ---- */

static bool recv_all(int fd, void *p, size_t n) {
    uint8_t *b = p;
    while (n) {
        ssize_t r = recv(fd, b, n, 0);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            return false;
        b += r;
        n -= (size_t)r;
    }
    return true;
}
static bool send_all(int fd, const void *p, size_t n) {
    const uint8_t *b = p;
    while (n) {
        ssize_t r = send(fd, b, n, MSG_NOSIGNAL);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            return false;
        b += r;
        n -= (size_t)r;
    }
    return true;
}
static void be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void timeout(int fd, int seconds) {
    struct timeval t = {.tv_sec = seconds};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof(t));
}

/* A frame before the keys: one JSON object, parsed into d. */
static int recv_plain(Conn *c, Doc *d) {
    uint8_t len[4];
    if (!recv_all(c->fd, len, 4))
        return -1;
    uint32_t n = rd32(len);
    if (n == 0 || n > MAX_PLAIN)
        return -1;
    c->in.n = 0;
    if (!buf_room(&c->in, n) || !recv_all(c->fd, c->in.p, n))
        return -1;
    int root = j_parse(d, c->in.p, n);
    if (root < 0)
        j_free(d);
    return root;
}
static bool send_plain(Conn *c, Buf *json) {
    uint8_t len[4];
    be32(len, (uint32_t)json->n);
    return !json->bad && send_all(c->fd, len, 4) && send_all(c->fd, json->p, json->n);
}
static bool send_refusal(Conn *c, const char *error, const char *why) {
    Buf b = {0};
    JW w = {.b = &b};
    jw_begin(&w, '{');
    jw_key(&w, "ok");
    jw_bool(&w, false);
    jw_key(&w, "error");
    jw_str(&w, error);
    jw_key(&w, "why");
    jw_str(&w, why);
    jw_end(&w, '}');
    bool ok = send_plain(c, &b);
    buf_free(&b);
    return ok;
}

/* The next sealed message: its JSON parsed into d, *data and *dn its bytes after the JSON (in c->in). -1 when the
 * connection ends, or a frame doesn't open: then the connection is closed with no answer. */
static int recv_sealed(Conn *c, Doc *d, const uint8_t **data, size_t *dn) {
    uint8_t len[4];
    if (!recv_all(c->fd, len, 4))
        return -1;
    uint32_t n = rd32(len);
    if (n < 4 + WS_TAG_LEN || n > MAX_FRAME)
        return -1;
    c->in.n = 0;
    if (!buf_room(&c->in, n) || !recv_all(c->fd, c->in.p, n))
        return -1;
    size_t plain = n - WS_TAG_LEN;
    if (!ws_open(c->receive_key, c->received, len, c->in.p, plain, c->in.p + plain)) {
        printf("OASIS_WIFI_SYNC %s: a frame that doesn't open with the paired keys: closed\n", c->computer);
        return -1;
    }
    c->received++;
    uint32_t jn = rd32(c->in.p);
    if (jn > plain - 4)
        return -1;
    int root = j_parse(d, c->in.p + 4, jn);
    if (root < 0) {
        j_free(d);
        *d = (Doc){0};
        return -2; /* opened, but not a request: answered as one that isn't */
    }
    *data = c->in.p + 4 + jn;
    *dn = plain - 4 - jn;
    return root;
}

/* out holds [4 length][4 JSON length][JSON][data][tag]: the answer's JSON is jbuf, its data (dn bytes) is at
 * DATA_AT in out. Sealed in place and sent. Under req_mu. */
static bool send_answer(Conn *c, size_t dn) {
    size_t jn = jbuf.n;
    if (jbuf.bad || out.bad || (dn && 8 + jn > DATA_AT)) /* an answer with bytes has a short JSON: room was kept for it */
        return false;
    size_t total = 8 + jn + dn + WS_TAG_LEN;
    if (!buf_cap(&out, total > DATA_AT + dn ? total : DATA_AT + dn))
        return false;
    if (dn)
        memmove(out.p + 8 + jn, out.p + DATA_AT, dn);
    memcpy(out.p + 8, jbuf.p, jn);
    be32(out.p, (uint32_t)(total - 4));
    be32(out.p + 4, (uint32_t)jn);
    if (!ws_seal(c->send_key, c->sent, out.p, out.p + 4, 4 + jn + dn, out.p + 8 + jn + dn))
        return false;
    c->sent++;
    return send_all(c->fd, out.p, total);
}

/* ---- Paths ---- */

/* WIFI.md: no "..", ".", empty part, leading "/", "\" or NUL (a NUL can't reach here). The empty path is the root. */
static bool path_safe(const char *p) {
    if (!p)
        return false;
    if (!p[0])
        return true;
    if (p[0] == '/' || strchr(p, '\\'))
        return false;
    for (const char *s = p;;) {
        const char *e = strchr(s, '/');
        size_t n = e ? (size_t)(e - s) : strlen(s);
        if (!n || (n == 1 && s[0] == '.') || (n == 2 && s[0] == '.' && s[1] == '.') || n > 255)
            return false;
        if (!e)
            return true;
        s = e + 1;
    }
}
/* Under folder, or it (any case; the folder from the card's root, no "/" at either end). */
static bool under(const char *p, const char *folder) {
    size_t n = strlen(folder);
    return n && !strncasecmp(p, folder, n) && (p[n] == 0 || p[n] == '/');
}
/* What the computer may change: its own folder, the music folder, the playlist folder, and the folders at the card's top
 * where Oasis reads books and podcasts (D328, as info gives them). Never the player's own, whatever card.json, which it
 * writes, names: looked at at each change too, as the folder may have come since card.json was read (D460). */
#define MAY_CHANGE_WHY "Oasis may only change its own folder and the music, playlist, audiobook and podcast folders"
static bool may_change(const char *p) {
    return path_safe(p) && p[0] && (under(p, ".oasis-sync") || under(p, music_folder) || under(p, playlist_folder) ||
                                    under(p, CARD_LAYOUT_BOOKS) || under(p, CARD_LAYOUT_PODCASTS)) &&
           !card_layout_kept(setup.card, p);
}
static bool full_path(const char *p, char *out_path, size_t size) {
    return path_safe(p) && snprintf(out_path, size, p[0] ? "%s/%s" : "%s", setup.card, p) < (int)size;
}
static bool visible(const char *p) {
    for (const char *s = p; s; s = strchr(s, '/'), s = s ? s + 1 : NULL)
        if (s[0] == '.')
            return false;
    return true;
}
static bool is_audio(const char *p) {
    static const char *const kinds[] = {"flac", "mp3", "m4a", "m4b", "mp4", "aac", "alac", "wav", "aif", "aiff", "ogg",
                                        "oga", "opus", "dsf", "dff", "wv", "ape", "iso"};
    const char *dot = strrchr(p, '.'), *slash = strrchr(p, '/');
    if (!dot || (slash && dot < slash))
        return false;
    for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
        if (!strcasecmp(dot + 1, kinds[i]))
            return true;
    return false;
}
/* A video episode's file (D334): its sound plays, in the podcasts' folder only (an .mp4 is audio's already). */
static bool is_video_episode(const char *p) {
    const char *dot = strrchr(p, '.'), *slash = strrchr(p, '/');
    return dot && (!slash || dot > slash) && (!strcasecmp(dot, ".m4v") || !strcasecmp(dot, ".mov")) &&
           under(p, CARD_LAYOUT_PODCASTS);
}
/* A track of any kind: music, a book's part or an episode, a video episode's too. */
static bool counts_as_track(const char *p) {
    return visible(p) && ((is_audio(p) && (under(p, music_folder) || under(p, CARD_LAYOUT_BOOKS) ||
                                           under(p, CARD_LAYOUT_PODCASTS))) ||
                          is_video_episode(p));
}
static bool counts_as_playlist(const char *p) {
    const char *dot = strrchr(p, '.');
    return dot && (!strcasecmp(dot, ".m3u") || !strcasecmp(dot, ".m3u8")) && visible(p) && under(p, playlist_folder);
}

/* card.json's own music folder and playlist style, where it says them, else the firmware profile's. One that is one of the
 * player's own folders, or in one, is as none (D460). */
static void read_card_folders(void) {
    char path[PATH_MAX];
    snprintf(music_folder, sizeof(music_folder), "%s", "Music");
    snprintf(playlist_folder, sizeof(playlist_folder), "%s", "Playlist");
    if (snprintf(path, sizeof(path), "%s/.oasis-sync/card.json", setup.card) >= (int)sizeof(path))
        return;
    FILE *f = fopen(path, "rb");
    if (!f)
        return;
    Buf b = {0};
    char chunk[4096];
    size_t n;
    while ((n = fread(chunk, 1, sizeof(chunk), f)) > 0 && b.n < MAX_PLAIN)
        buf_add(&b, chunk, n);
    fclose(f);
    Doc d;
    int root = b.p ? j_parse(&d, b.p, b.n) : -1;
    if (root >= 0) {
        const char *m = j_str(&d, root, "musicFolder");
        int style = j_get(&d, root, "playlistStyle");
        const char *pl = style >= 0 ? j_str(&d, style, "folder") : NULL;
        char clean[256];
        if (m && snprintf(clean, sizeof(clean), "%s", m) < (int)sizeof(clean)) {
            while (clean[0] && clean[strlen(clean) - 1] == '/')
                clean[strlen(clean) - 1] = 0;
            if (clean[0] && path_safe(clean) && !card_layout_kept(setup.card, clean))
                snprintf(music_folder, sizeof(music_folder), "%s", clean);
        }
        if (pl && snprintf(clean, sizeof(clean), "%s", pl) < (int)sizeof(clean)) {
            while (clean[0] && clean[strlen(clean) - 1] == '/')
                clean[strlen(clean) - 1] = 0;
            /* "" (the card's root) gives no playlist folder to change */
            if (path_safe(clean) && !card_layout_kept(setup.card, clean))
                snprintf(playlist_folder, sizeof(playlist_folder), "%s", clean);
        }
    }
    j_free(&d);
    buf_free(&b);
}

/* ---- Files ---- */

/* Every folder of path made. */
static bool make_parents(const char *full) {
    char p[PATH_MAX];
    snprintf(p, sizeof(p), "%s", full);
    char *slash = strrchr(p, '/');
    if (!slash || slash == p)
        return true;
    *slash = 0;
    return mkdirs(p);
}

/* A file or a folder and all in it; how many music files went counted into *music. */
static bool remove_tree(char *full, size_t size, const char *rel, int *music) {
    struct stat st;
    if (lstat(full, &st))
        return errno == ENOENT;
    if (!S_ISDIR(st.st_mode)) {
        if (unlink(full))
            return false;
        if (music && counts_as_track(rel))
            (*music)++;
        return true;
    }
    DIR *dir = opendir(full);
    if (!dir)
        return false;
    bool ok = true;
    size_t n = strlen(full), rn = strlen(rel);
    char *child_rel = malloc(PATH_MAX);
    for (struct dirent *e; child_rel && (e = readdir(dir));) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (n + 1 + strlen(e->d_name) >= size || snprintf(child_rel, PATH_MAX, rn ? "%s/%s" : "%s%s", rel, e->d_name) >= PATH_MAX) {
            ok = false;
            continue;
        }
        full[n] = '/';
        strcpy(full + n + 1, e->d_name);
        ok = remove_tree(full, size, child_rel, music) && ok;
        full[n] = 0;
    }
    free(child_rel);
    closedir(dir);
    return rmdir(full) == 0 && ok;
}

static bool copy_file(const char *from, const char *to) {
    int in = open(from, O_RDONLY), o = -1;
    bool ok = false;
    char *b = malloc(1 << 16);
    if (b && in >= 0 && (o = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644)) >= 0) {
        ssize_t r = 0;
        ok = true;
        while (ok && (r = read(in, b, 1 << 16)) > 0)
            ok = write(o, b, (size_t)r) == r;
        ok = ok && r == 0 && !fsync(o);
    }
    free(b);
    if (o >= 0 && close(o))
        ok = false;
    if (in >= 0)
        close(in);
    return ok;
}
static bool copy_tree(char *from, char *to, size_t size) {
    struct stat st;
    if (lstat(from, &st))
        return false;
    if (!S_ISDIR(st.st_mode))
        return copy_file(from, to);
    if (mkdir(to, 0755) && errno != EEXIST)
        return false;
    DIR *dir = opendir(from);
    if (!dir)
        return false;
    bool ok = true;
    size_t fn = strlen(from), tn = strlen(to);
    for (struct dirent *e; (e = readdir(dir));) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        size_t en = strlen(e->d_name);
        if (fn + 1 + en >= size || tn + 1 + en >= size) {
            ok = false;
            continue;
        }
        from[fn] = to[tn] = '/';
        strcpy(from + fn + 1, e->d_name);
        strcpy(to + tn + 1, e->d_name);
        ok = copy_tree(from, to, size) && ok;
        from[fn] = to[tn] = 0;
    }
    closedir(dir);
    return ok;
}

/* list's rule, as the Launcher's (CardPaths.listed): "._" files never; hidden ones only when asked; the system's own
 * folders anywhere; Android at the top. */
static bool listed(const char *rel, const char *name, bool folder, bool hidden) {
    static const char *const system_folders[] = {"System Volume Information", "LOST.DIR", "$RECYCLE.BIN", "data", "obb"};
    if (!strncmp(name, "._", 2))
        return false;
    if (!hidden && name[0] == '.')
        return false;
    for (size_t i = 0; folder && i < sizeof(system_folders) / sizeof(system_folders[0]); i++)
        if (!strcmp(name, system_folders[i]))
            return false;
    return !(folder && !strcasecmp(rel, "Android"));
}
static bool walk(char *full, size_t size, char *rel, size_t rel_size, bool hidden, JW *w) {
    DIR *dir = opendir(full);
    if (!dir)
        return true;
    size_t n = strlen(full), rn = strlen(rel);
    bool ok = true;
    for (struct dirent *e; ok && (e = readdir(dir));) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        size_t en = strlen(e->d_name);
        if (n + 1 + en >= size || rn + 1 + en >= rel_size)
            continue;
        full[n] = '/';
        strcpy(full + n + 1, e->d_name);
        if (rn)
            rel[rn] = '/';
        strcpy(rel + rn + (rn ? 1 : 0), e->d_name);
        struct stat st;
        if (!lstat(full, &st) && (S_ISDIR(st.st_mode) || S_ISREG(st.st_mode)) && listed(rel, e->d_name, S_ISDIR(st.st_mode), hidden)) {
            if (S_ISDIR(st.st_mode))
                ok = walk(full, size, rel, rel_size, hidden, w);
            else {
                jw_begin(w, '[');
                jw_str(w, rel);
                jw_int(w, (long long)st.st_size);
                jw_int(w, (long long)st.st_mtime);
                jw_end(w, ']');
                ok = !w->b->bad && w->b->n < MAX_FRAME - (1 << 20);
            }
        }
        full[n] = 0;
        rel[rn] = 0;
    }
    closedir(dir);
    return ok;
}

/* ---- Requests ---- */

typedef struct {
    const char *error; /* NULL: answered; else "missing", "refused", "mismatch", "failed" */
    char why[256];
} Answer;

static void say(Answer *a, const char *error, const char *why) {
    a->error = error;
    snprintf(a->why, sizeof(a->why), "%s", why);
}
static void say_errno(Answer *a, int e) {
    if (e == ENOSPC)
        say(a, "failed", "The card is full");
    else if (e == EFBIG)
        say(a, "failed", "Too large for the card's file system");
    else if (e == EROFS)
        say(a, "failed", "The card can't be written to");
    else
        say(a, "failed", strerror(e));
}

static void space_fields(JW *w) {
    struct statvfs v;
    long long free_b = 0, total = 0;
    if (!statvfs(setup.card, &v)) {
        free_b = (long long)v.f_bavail * (long long)v.f_frsize;
        total = (long long)v.f_blocks * (long long)v.f_frsize;
    }
    char why[sizeof(busy_why)];
    pthread_mutex_lock(&mu);
    snprintf(why, sizeof(why), "%s", busy_why);
    pthread_mutex_unlock(&mu);
    jw_key(w, "free");
    jw_int(w, free_b);
    jw_key(w, "total");
    jw_int(w, total);
    jw_key(w, "writable");
    jw_bool(w, !why[0]);
    if (why[0]) {
        jw_key(w, "why");
        jw_str(w, why);
    }
}

/* A write to a music file, or to its copy under way (".Name.flac.oasis-partial"). */
static bool is_music_write(const char *path) {
    char name[NAME_MAX + 1];
    const char *slash = strrchr(path, '/');
    snprintf(name, sizeof(name), "%s", slash ? slash + 1 : path);
    if (name[0] == '.') {
        static const char *const ENDS[] = {".oasis-partial", ".oasis-tmp"};
        for (int i = 0; i < 2; i++) {
            size_t n = strlen(name), e = strlen(ENDS[i]);
            if (n > e && !strcmp(name + n - e, ENDS[i]))
                name[n - e] = 0;
        }
    }
    return is_audio(name);
}
/* Files the computer looks at, counted for the screen: no change to draw a page again for. */
static void looked(int files) {
    pthread_mutex_lock(&mu);
    state.progress.checked += files;
    pthread_mutex_unlock(&mu);
}
/* What the computer is changing, for the screen: a sync shows once something outside its own folder changes. */
static void changing(Conn *c, const char *path, long long bytes) {
    c->recorded |= !strcasecmp(path, ".oasis-sync/sync.json");
    pthread_mutex_lock(&mu);
    state.progress.bytes += bytes;
    if (bytes > 0 && is_music_write(path)) {
        if (!copying_at_ms)
            copying_at_ms = steady_ms();
        state.progress.music_bytes += bytes;
    }
    if (!under(path, ".oasis-sync") || under(path, ".oasis-sync/removed")) {
        if (!state.syncing) {
            sync_begins_locked(c->computer);
            printf("OASIS_WIFI_SYNC %s: syncing\n", c->computer);
        }
        snprintf(state.computer, sizeof(state.computer), "%s", c->computer);
        if (under(path, ".oasis-sync/removed"))
            state.progress.stage = WIFI_SYNC_REMOVING;
        else if (is_music_write(path))
            state.progress.stage = WIFI_SYNC_COPYING;
        else if (under(path, playlist_folder))
            state.progress.stage = WIFI_SYNC_PLAYLISTS;
        char folder[160];
        snprintf(folder, sizeof(folder), "%s", path);
        char *slash = strrchr(folder, '/');
        if (slash)
            *slash = 0;
        snprintf(state.progress.now, sizeof(state.progress.now), "%s", folder);
    }
    changed_locked();
    pthread_mutex_unlock(&mu);
}
/* The record this connection's computer wrote, as it now is. */
static void record_left(Conn *c) {
    if (c->recorded && setup.record_left)
        setup.record_left(c->computer);
    c->recorded = false;
}
static void landed(const char *path, bool existed) {
    pthread_mutex_lock(&mu);
    if (counts_as_track(path))
        (*(existed ? &state.progress.replaced : &state.progress.written))++;
    else if (counts_as_playlist(path))
        state.progress.playlists++;
    changed_locked();
    pthread_mutex_unlock(&mu);
}

/* 0 while the temporary file of the write under way is still the file at its own place. The computer can move it, or put
 * another there, and what is moved may be taken in as a backup, which nothing writes in (D460): ENOENT then. Else what the
 * card says instead of telling, one pulled out for example. */
static int write_misplaced(const Conn *c) {
    struct stat open_one, there;
    if (fstat(c->wfd, &open_one) || lstat(c->wtemp, &there))
        return errno;
    return open_one.st_dev == there.st_dev && open_one.st_ino == there.st_ino ? 0 : ENOENT;
}
static void write_drop(Conn *c) {
    if (c->wfd >= 0) {
        if (!write_misplaced(c)) /* else what is there isn't this write's */
            unlink(c->wtemp);
        close(c->wfd);
        note_writing(NULL);
    }
    c->wfd = -1;
    c->wpath[0] = 0;
    ws_sha256_drop(&c->wsha);
}

/* The write given up, for e. */
static void write_fails(Conn *c, Answer *a, int e) {
    write_drop(c);
    if (e == ENOENT)
        say(a, "refused", "The file being written was moved");
    else
        say_errno(a, e);
}
static void op_write(Conn *c, const Doc *d, int r, const uint8_t *data, size_t dn, Answer *a) {
    const char *path = j_str(d, r, "path");
    char target[PATH_MAX];
    if (!path || !may_change(path) || !full_path(path, target, sizeof(target)))
        return say(a, "refused", path && path_safe(path) ? MAY_CHANGE_WHY
                                                       : "Not a path on this player");
    long long offset = j_long(d, r, "offset", 0);
    if (offset == 0) {
        write_drop(c);
        if (!make_parents(target))
            return say_errno(a, errno);
        const char *name = strrchr(target, '/') + 1;
        char temp[PATH_MAX];
        size_t dir_n = (size_t)(name - target);
        uint32_t h = 2166136261u; /* a name too long to take ".<name>.oasis-tmp": FNV-1a of it in its place */
        for (const char *p = name; *p; p++)
            h = (h ^ (uint8_t)*p) * 16777619u;
        int n = strlen(name) + 12 <= 255 ? snprintf(temp, sizeof(temp), "%.*s.%s.oasis-tmp", (int)dir_n, target, name)
                                         : snprintf(temp, sizeof(temp), "%.*s.%08x.oasis-tmp", (int)dir_n, target, h);
        if (n >= (int)sizeof(temp))
            return say(a, "refused", "Not a path on this player");
        struct stat st;
        c->wexisted = !stat(target, &st);
        if (c->wexisted && S_ISDIR(st.st_mode))
            return say(a, "refused", "A folder is there");
        note_writing(temp);
        c->wfd = open(temp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (c->wfd < 0) {
            int e = errno;
            note_writing(NULL);
            return say_errno(a, e);
        }
        if (!ws_sha256_begin(&c->wsha)) {
            write_drop(c);
            return say(a, "failed", "SHA-256 is not to be had");
        }
        snprintf(c->wpath, sizeof(c->wpath), "%s", path);
        snprintf(c->wtemp, sizeof(c->wtemp), "%s", temp);
        snprintf(c->wtarget, sizeof(c->wtarget), "%s", target);
        c->wsize = 0;
    }
    if (c->wfd < 0 || strcmp(c->wpath, path) || c->wsize != offset) {
        write_drop(c);
        return say(a, "refused", "A chunk out of order");
    }
    int e = write_misplaced(c);
    if (e)
        return write_fails(c, a, e);
    if (dn > CHUNK) {
        write_drop(c);
        return say(a, "refused", "A chunk is at most 4 MiB");
    }
    for (size_t done = 0; done < dn;) {
        ssize_t w = write(c->wfd, data + done, dn - done);
        if (w < 0 && errno == EINTR)
            continue;
        if (w <= 0) {
            e = w < 0 ? errno : ENOSPC;
            write_drop(c);
            return say_errno(a, e);
        }
        done += (size_t)w;
    }
    ws_sha256_add(&c->wsha, data, dn);
    c->wsize += (long long)dn;
    changing(c, path, (long long)dn);
    if (j_bool(d, r, "end") != 1)
        return;
    /* The end: checked, then in its place over any file there. */
    uint8_t digest[WS_KEY_LEN];
    char hex[2 * WS_KEY_LEN + 1];
    if (fsync(c->wfd)) {
        e = errno;
        write_drop(c);
        return say_errno(a, e);
    }
    if ((e = write_misplaced(c)))
        return write_fails(c, a, e);
    e = close(c->wfd) ? errno : 0;
    c->wfd = -1;
    bool hashed = c->wsha.ctx != NULL;
    ws_sha256_end(&c->wsha, digest);
    ws_hex(digest, sizeof(digest), hex);
    const char *want = j_str(d, r, "sha256");
    if (e) {
        unlink(c->wtemp);
        note_writing(NULL);
        c->wpath[0] = 0;
        return say_errno(a, e);
    }
    if (!hashed || j_long(d, r, "size", -1) != c->wsize || !want || strcasecmp(want, hex)) {
        unlink(c->wtemp);
        note_writing(NULL);
        c->wpath[0] = 0;
        return say(a, "mismatch", "What arrived wasn't what was sent");
    }
    struct stat st;
    if (!stat(c->wtarget, &st) && S_ISDIR(st.st_mode)) {
        unlink(c->wtemp);
        note_writing(NULL);
        c->wpath[0] = 0;
        return say(a, "refused", "A folder is there");
    }
    /* Over what is there: rename's own, or, where a driver won't rename over a file, that file taken away first. */
    if (rename(c->wtemp, c->wtarget) && !(errno == EEXIST && !unlink(c->wtarget) && !rename(c->wtemp, c->wtarget))) {
        int err = errno;
        unlink(c->wtemp);
        note_writing(NULL);
        c->wpath[0] = 0;
        return say_errno(a, err);
    }
    note_writing(NULL);
    c->wpath[0] = 0;
    landed(path, c->wexisted);
    if (!strcasecmp(path, ".oasis-sync/card.json")) /* set up just now, or its folders changed */
        read_card_folders();
}

static void op_move_copy(Conn *c, bool move, const Doc *d, int r, Answer *a) {
    const char *from = j_str(d, r, "from"), *to = j_str(d, r, "to");
    char f[PATH_MAX], t[PATH_MAX];
    if (!from || !to || !full_path(from, f, sizeof(f)) || !full_path(to, t, sizeof(t)))
        return say(a, "refused", "Not a path on this player");
    if ((move && !may_change(from)) || !may_change(to))
        return say(a, "refused", MAY_CHANGE_WHY);
    struct stat fs, ts;
    if (lstat(f, &fs))
        return say(a, "missing", "It isn't there");
    changing(c, to, 0);
    if (!make_parents(t))
        return say_errno(a, errno);
    /* Over anything there, unless it is the very thing moved (another case of the same name, on a card blind to case). */
    bool existed = !lstat(t, &ts);
    if (existed && !(ts.st_dev == fs.st_dev && ts.st_ino == fs.st_ino)) {
        int gone = 0;
        if (!remove_tree(t, sizeof(t), to, &gone))
            return say_errno(a, errno);
        pthread_mutex_lock(&mu);
        state.progress.removed += gone;
        pthread_mutex_unlock(&mu);
    }
    if (move) {
        int gone = 0;
        if (rename(f, t))
            return say_errno(a, errno);
        /* A track moved out of its folders (into .oasis-sync/removed) is taken away; from one to another, it isn't. */
        if (S_ISREG(fs.st_mode) && counts_as_track(from) && !counts_as_track(to))
            gone = 1;
        pthread_mutex_lock(&mu);
        state.progress.removed += gone;
        changed_locked();
        pthread_mutex_unlock(&mu);
    } else if (!copy_tree(f, t, sizeof(f)))
        return say_errno(a, errno);
    if (S_ISREG(fs.st_mode) && (!move || !counts_as_track(from)))
        landed(to, existed);
}

static void op_delete(Conn *c, const Doc *d, int r, Answer *a) {
    const char *path = j_str(d, r, "path");
    char full[PATH_MAX];
    if (!path || !full_path(path, full, sizeof(full)))
        return say(a, "refused", "Not a path on this player");
    if (!may_change(path))
        return say(a, "refused", MAY_CHANGE_WHY);
    struct stat st;
    if (lstat(full, &st))
        return say(a, "missing", "It isn't there");
    changing(c, path, 0);
    int gone = 0;
    bool ok = remove_tree(full, sizeof(full), path, &gone);
    int e = errno;
    pthread_mutex_lock(&mu);
    state.progress.removed += gone;
    changed_locked();
    pthread_mutex_unlock(&mu);
    if (!ok)
        say_errno(a, e);
}

/* Bytes of a file from offset into the answer's data: at most count, fewer at the end. -1 when it can't be read. */
static long long read_into(const char *full, long long offset, size_t count, size_t at) {
    int fd = open(full, O_RDONLY);
    struct stat st;
    if (fd < 0)
        return -1;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode)) {
        close(fd);
        return -1;
    }
    if (offset < 0)
        offset = 0;
    long long left = offset >= (long long)st.st_size ? 0 : (long long)st.st_size - offset;
    size_t n = left < (long long)count ? (size_t)left : count;
    if (!buf_cap(&out, at + n)) {
        close(fd);
        return -1;
    }
    if (out.n < at + n)
        out.n = at + n;
    size_t got = 0;
    while (got < n) {
        ssize_t r = pread(fd, out.p + at + got, n - got, (off_t)(offset + (long long)got));
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            break;
        got += (size_t)r;
    }
    close(fd);
    return (long long)got;
}

static bool busy_now(char *why, size_t size) {
    pthread_mutex_lock(&mu);
    snprintf(why, size, "%s", busy_why);
    pthread_mutex_unlock(&mu);
    return why[0] != 0;
}

/* One request: its answer's fields into w, its bytes at DATA_AT in out (*dn of them). */
static void handle(Conn *c, const char *op, const Doc *d, int r, const uint8_t *data, size_t dn, JW *w, size_t *odn, Answer *a) {
    char full[PATH_MAX], why[sizeof(busy_why)];
    *odn = 0;
    bool changes = !strcmp(op, "write") || !strcmp(op, "mkdir") || !strcmp(op, "delete") || !strcmp(op, "move") || !strcmp(op, "copy");
    if (changes && busy_now(why, sizeof(why)))
        return say(a, "refused", why);
    if (!strcmp(op, "info")) {
        jw_key(w, "device");
        jw_begin(w, '{');
        jw_key(w, "model");
        jw_str(w, setup.model);
        jw_key(w, "playerID");
        jw_str(w, setup.player_id);
        jw_key(w, "firmware");
        jw_str(w, setup.firmware);
        if (setup.version[0]) {
            jw_key(w, "version");
            jw_str(w, setup.version);
        }
        if (setup.program[0]) {
            jw_key(w, "program");
            jw_str(w, setup.program);
        }
        jw_end(w, '}');
        jw_key(w, "name");
        jw_str(w, setup.name);
        jw_key(w, "storage");
        jw_str(w, setup.storage);
        jw_key(w, "musicFolder");
        jw_str(w, music_folder);
        jw_key(w, "playlistFolder");
        jw_str(w, playlist_folder);
        jw_key(w, "bookFolder");
        jw_str(w, CARD_LAYOUT_BOOKS);
        jw_key(w, "podcastFolder");
        jw_str(w, CARD_LAYOUT_PODCASTS);
        jw_key(w, "format");
        jw_str(w, setup.format);
        space_fields(w);
        if (setup.take_backup) {
            jw_key(w, "takesBackup");
            jw_bool(w, true);
        }
    } else if (!strcmp(op, "space")) {
        space_fields(w);
    } else if (!strcmp(op, "stat")) {
        struct stat st;
        if (!full_path(j_str(d, r, "path"), full, sizeof(full)))
            return say(a, "refused", "Not a path on this player");
        if (stat(full, &st) || !(S_ISDIR(st.st_mode) || S_ISREG(st.st_mode)))
            return say(a, "missing", "It isn't there");
        jw_key(w, "type");
        jw_str(w, S_ISDIR(st.st_mode) ? "folder" : "file");
        if (S_ISREG(st.st_mode)) {
            looked(1);
            jw_key(w, "size");
            jw_int(w, (long long)st.st_size);
            jw_key(w, "modified");
            jw_int(w, (long long)st.st_mtime);
        }
    } else if (!strcmp(op, "names")) {
        if (!full_path(j_str(d, r, "path"), full, sizeof(full)))
            return say(a, "refused", "Not a path on this player");
        DIR *dir = opendir(full);
        if (!dir)
            return say(a, "missing", "It isn't there");
        jw_key(w, "names");
        jw_begin(w, '[');
        for (struct dirent *e; (e = readdir(dir));)
            if (strcmp(e->d_name, ".") && strcmp(e->d_name, ".."))
                jw_str(w, e->d_name);
        jw_end(w, ']');
        closedir(dir);
    } else if (!strcmp(op, "list")) {
        const char *path = j_str(d, r, "path");
        struct stat st;
        if (!full_path(path, full, sizeof(full)))
            return say(a, "refused", "Not a path on this player");
        if (stat(full, &st) || !S_ISDIR(st.st_mode))
            return say(a, "missing", "It isn't there");
        char rel[PATH_MAX];
        snprintf(rel, sizeof(rel), "%s", path);
        jw_key(w, "files");
        jw_begin(w, '[');
        bool ok = walk(full, sizeof(full), rel, sizeof(rel), j_bool(d, r, "hidden") == 1, w);
        jw_end(w, ']');
        if (!ok)
            return say(a, "failed", "Too many files to list at once");
    } else if (!strcmp(op, "read")) {
        struct stat st;
        if (!full_path(j_str(d, r, "path"), full, sizeof(full)))
            return say(a, "refused", "Not a path on this player");
        if (stat(full, &st) || !S_ISREG(st.st_mode))
            return say(a, "missing", "It isn't there");
        long long count = j_long(d, r, "count", CHUNK);
        if (count < 0)
            count = 0;
        if (count > CHUNK)
            count = CHUNK;
        long long got = read_into(full, j_long(d, r, "offset", 0), (size_t)count, DATA_AT);
        if (got < 0)
            return say(a, "failed", "It couldn't be read");
        looked(j_long(d, r, "offset", 0) == 0);
        *odn = (size_t)got;
    } else if (!strcmp(op, "heads")) {
        int paths = j_get(d, r, "paths");
        if (paths < 0 || d->nodes[paths].type != J_ARR)
            return say(a, "refused", "No paths");
        long long count = j_long(d, r, "count", 64);
        if (count < 0)
            count = 0;
        if (count > HEADS_MOST)
            count = HEADS_MOST;
        jw_key(w, "sizes");
        jw_begin(w, '[');
        size_t at = 0;
        int asked = 0;
        for (int p = d->nodes[paths].first; p >= 0; p = d->nodes[p].next, asked++) {
            long long got = -1;
            if (d->nodes[p].type == J_STR && !d->nodes[p].nul && at + (size_t)count <= REPLY_DATA_MOST &&
                full_path(d->nodes[p].str, full, sizeof(full)))
                got = read_into(full, 0, (size_t)count, DATA_AT + at);
            jw_int(w, got);
            if (got > 0)
                at += (size_t)got;
        }
        jw_end(w, ']');
        looked(asked);
        *odn = at;
    } else if (!strcmp(op, "write")) {
        op_write(c, d, r, data, dn, a);
    } else if (!strcmp(op, "mkdir")) {
        const char *path = j_str(d, r, "path");
        if (!path || !full_path(path, full, sizeof(full)))
            return say(a, "refused", "Not a path on this player");
        if (!may_change(path))
            return say(a, "refused", MAY_CHANGE_WHY);
        changing(c, path, 0);
        if (!mkdirs(full))
            return say_errno(a, errno == EEXIST ? ENOTDIR : errno);
    } else if (!strcmp(op, "delete")) {
        op_delete(c, d, r, a);
    } else if (!strcmp(op, "move") || !strcmp(op, "copy")) {
        op_move_copy(c, !strcmp(op, "move"), d, r, a);
    } else if (!strcmp(op, "plan")) {
        pthread_mutex_lock(&mu);
        state.progress = (WifiSyncProgress){.plan_files = (int)j_long(d, r, "files", 0), .plan_bytes = j_long(d, r, "bytes", 0),
                                            .plan_removing = (int)j_long(d, r, "removing", 0),
                                            .stage = WIFI_SYNC_COPYING, .checked = state.progress.checked};
        sync_begins_locked(c->computer);
        changed_locked();
        printf("OASIS_WIFI_SYNC %s: a plan of %d files, %lld MB, %d to take away\n", c->computer, state.progress.plan_files,
               state.progress.plan_bytes / 1000000, state.progress.plan_removing);
        pthread_mutex_unlock(&mu);
    } else if (!strcmp(op, "done")) {
        static char changed[WIFI_SYNC_CHANGED][256];
        int list = j_get(d, r, "changed"), n = 0;
        for (int p = list >= 0 && d->nodes[list].type == J_ARR ? d->nodes[list].first : -1; p >= 0 && n >= 0; p = d->nodes[p].next) {
            if (d->nodes[p].type != J_STR || d->nodes[p].nul)
                continue;
            if (n == WIFI_SYNC_CHANGED || strlen(d->nodes[p].str) >= sizeof(changed[0]))
                n = -1; /* more than are carried: the whole card */
            else
                snprintf(changed[n++], sizeof(changed[0]), "%s", d->nodes[p].str);
        }
        pthread_mutex_lock(&mu);
        WifiSyncProgress what = state.progress;
        WifiSyncTook took = {0};
        state.progress.stage = WIFI_SYNC_FINISHING;
        state.progress.step = 0;
        changed_locked();
        pthread_mutex_unlock(&mu);
        printf("OASIS_WIFI_SYNC %s: done, %d folders changed (%d new, %d replaced, %d removed, %d playlists)\n", c->computer, n,
               what.written, what.replaced, what.removed, what.playlists);
        if (!run_on_main(JOB_DONE, c->computer, changed, n, &what, &took, DONE_WAIT_S))
            printf("OASIS_WIFI_SYNC %s: what came wasn't taken in now; at the next start\n", c->computer);
        record_left(c);
        pthread_mutex_lock(&mu);
        sync_ends_locked(WIFI_SYNC_DONE, &took);
        state.progress = (WifiSyncProgress){.plan_files = -1, .plan_removing = -1}; /* with no sync to end too: an exchange of plays */
        changed_locked();
        pthread_mutex_unlock(&mu);
    } else if (!strcmp(op, "bye")) {
        /* answered, then the connection ends (session()) */
    } else if (!strcmp(op, "library")) {
        /* The computer offers its shared library (WIFI.md, "The library, offered"). The connection has already shown
         * that each end holds the key the other paired with, so nothing is proved again here; the parts are read, and
         * what to do with them is shared_library.c's, which owns the listener's files and its own lock. Refusing
         * leaves the six digits as they were, which is also what an older player does with an op it doesn't know. */
        const char *offer = j_str(d, r, "offer"), *library = j_str(d, r, "libraryID"), *key = j_str(d, r, "key");
        SharedOffer in = {0};
        SharedOfferAnswer answer;
        if (!setup.library_offered)
            return say(a, "refused", "This player has nothing to pick music from");
        if (!offer || !library || !key || ws_unbase64(key, in.key, sizeof(in.key)) != WS_DER_LEN)
            return say(a, "refused", "An offer without its parts");
        if (strlen(offer) >= sizeof(in.offer) || strlen(library) >= sizeof(in.library))
            return say(a, "refused", "An offer whose names are too long");
        snprintf(in.computer, sizeof(in.computer), "%s", c->computer_id);
        snprintf(in.offer, sizeof(in.offer), "%s", offer);
        snprintf(in.library, sizeof(in.library), "%s", library);
        snprintf(in.name, sizeof(in.name), "%s", j_str(d, r, "name") ? j_str(d, r, "name") : "");
        snprintf(in.app, sizeof(in.app), "%s", j_str(d, r, "app") ? j_str(d, r, "app") : "");
        snprintf(in.edition, sizeof(in.edition), "%s", j_str(d, r, "edition") ? j_str(d, r, "edition") : "");
        if (!setup.library_offered(&in, &answer))
            return say(a, "refused", "The offer wasn't taken; pair with the six digits");
        char text[200];
        jw_key(w, "listenerID");
        jw_str(w, answer.listener_id);
        jw_key(w, "listener");
        jw_str(w, answer.listener);
        jw_key(w, "kind");
        jw_str(w, "player");
        jw_key(w, "key");
        ws_base64(answer.key, WS_DER_LEN, text);
        jw_str(w, text);
    } else if (!strcmp(op, "takeBackup") && setup.take_backup) {
        const char *name = j_str(d, r, "name");
        char no[sizeof(a->why)] = "";
        if (!name)
            return say(a, "refused", BACKUP_NOT_A_NAME);
        if (!setup.take_backup(name, no, sizeof(no)))
            return say(a, "refused", no);
    } else if (!strcmp(op, "backups") || !strcmp(op, "readBackup") || !strcmp(op, "putBackup")) {
        return say(a, "refused", "This player doesn't share its backups: they are in Oasis Backups on its card");
    } else {
        char text[96];
        snprintf(text, sizeof(text), "Unknown request %.60s", op);
        return say(a, "refused", text);
    }
    (void)why;
}

/* ---- Pairing ---- */

static void pairing(Conn *c, const Doc *d, int r) {
    long long now = (long long)time(NULL);
    pthread_mutex_lock(&mu);
    int recent = 0, oldest = 0;
    for (int i = 0; i < PAIR_TRIES; i++) {
        if (pair_tries[i] && now - pair_tries[i] < 60)
            recent++;
        if (pair_tries[i] < pair_tries[oldest])
            oldest = i;
    }
    bool busy = state.pairing;
    if (recent < PAIR_TRIES && !busy)
        pair_tries[oldest] = now;
    pthread_mutex_unlock(&mu);
    if (recent >= PAIR_TRIES) {
        send_refusal(c, "refused", "Too many pairing tries; wait a minute.");
        return;
    }
    if (busy) {
        send_refusal(c, "refused", "Another pairing is on the player's screen.");
        return;
    }
    uint8_t ckey[WS_DER_LEN + 8];
    const char *id = j_str(d, r, "computerID"), *name = j_str(d, r, "computer");
    int kn = ws_unbase64(j_str(d, r, "key"), ckey, sizeof(ckey));
    if (kn != WS_DER_LEN || !ws_public_ok(ckey, (size_t)kn) || !id || !id[0] || strlen(id) >= sizeof(((Computer *)0)->id) ||
        strchr(id, '\t') || strchr(id, '\n')) {
        send_refusal(c, "refused", "A pairing request without its key");
        return;
    }
    char computer[WIFI_SYNC_NAME];
    snprintf(computer, sizeof(computer), "%s", name && name[0] ? name : "A computer");
    uint8_t np[WS_NONCE_LEN], nc[WS_NONCE_LEN + 4], commit[WS_KEY_LEN];
    char b64[200];
    if (!ws_random(np, sizeof(np)) || !ws_commitment(ws_key_public(me), ckey, np, commit)) {
        send_refusal(c, "refused", "The player couldn't make its part of the pairing");
        return;
    }
    Buf b = {0};
    JW w = {.b = &b};
    jw_begin(&w, '{');
    jw_key(&w, "ok");
    jw_bool(&w, true);
    jw_key(&w, "key");
    ws_base64(ws_key_public(me), WS_DER_LEN, b64);
    jw_str(&w, b64);
    jw_key(&w, "playerID");
    jw_str(&w, setup.player_id);
    jw_key(&w, "model");
    jw_str(&w, setup.model);
    jw_key(&w, "name");
    jw_str(&w, setup.name);
    jw_key(&w, "commit");
    ws_base64(commit, sizeof(commit), b64);
    jw_str(&w, b64);
    jw_end(&w, '}');
    bool sent = send_plain(c, &b);
    buf_free(&b);
    Doc d2;
    int r2 = sent ? recv_plain(c, &d2) : -1;
    int nn = r2 >= 0 ? ws_unbase64(j_str(&d2, r2, "nonce"), nc, sizeof(nc)) : -1;
    if (r2 >= 0)
        j_free(&d2);
    if (nn != WS_NONCE_LEN)
        return;
    b = (Buf){0};
    w = (JW){.b = &b};
    jw_begin(&w, '{');
    jw_key(&w, "nonce");
    ws_base64(np, sizeof(np), b64);
    jw_str(&w, b64);
    jw_end(&w, '}');
    sent = send_plain(c, &b);
    buf_free(&b);
    int code = sent ? ws_pairing_code(ckey, ws_key_public(me), nc, np) : -1;
    if (code < 0)
        return;
    /* On the screen until answered, two minutes, or the computer goes. */
    pthread_mutex_lock(&mu);
    if (state.pairing) {
        pthread_mutex_unlock(&mu);
        send_refusal(c, "refused", "Another pairing is on the player's screen.");
        return;
    }
    unsigned seq = ++pair_seq;
    state.pairing = true;
    snprintf(state.pair_computer, sizeof(state.pair_computer), "%s", computer);
    snprintf(state.pair_code, sizeof(state.pair_code), "%06d", code);
    pair_answer = setup.test_pair_yes ? 1 : -1;
    changed_locked();
    pthread_mutex_unlock(&mu);
    printf("OASIS_WIFI_SYNC \"%s\" asks to pair%s\n", computer, setup.test_pair_yes ? ", taken at once (a test)" : "");
    if (setup.test_pair_yes)
        printf("OASIS_WIFI_SYNC pairing code %06d\n", code);
    uint32_t until = now_ms() + PAIR_WAIT_S * 1000;
    bool gone = false;
    for (;;) {
        pthread_mutex_lock(&mu);
        int answer = pair_answer;
        bool stop = stopping;
        pthread_mutex_unlock(&mu);
        if (answer >= 0 || stop || (int32_t)(now_ms() - until) >= 0)
            break;
        struct pollfd p = {.fd = c->fd, .events = POLLIN};
        if (poll(&p, 1, 250) > 0) { /* the computer said nothing more is coming: it gave up */
            char peek;
            if (recv(c->fd, &peek, 1, MSG_PEEK | MSG_DONTWAIT) <= 0) {
                gone = true;
                break;
            }
        }
    }
    pthread_mutex_lock(&mu);
    int answer = pair_answer;
    if (pair_seq == seq) {
        state.pairing = false;
        state.pair_computer[0] = state.pair_code[0] = 0;
        changed_locked();
    }
    bool yes = answer == 1 && !stopping && !gone;
    /* Which sync pairing this one ends, read before anything is kept. Only a pairing that completes ends one, which
     * is why this is read here and nowhere earlier: one refused, given up, or at the key already known ends none. */
    char rekeyed[64] = "", dropped[64] = "";
    if (yes) {
        Computer *k = computer_locked(id);
        if (k && memcmp(k->key, ckey, WS_DER_LEN) != 0)
            snprintf(rekeyed, sizeof(rekeyed), "%s", id); /* known already, and at another key */
        else if (!k && computer_count >= WIFI_SYNC_COMPUTERS) {
            int at = 0; /* full: the one paired longest ago makes room, and the player then knows it not at all */
            for (int i = 1; i < computer_count; i++)
                if (computers[i].paired < computers[at].paired)
                    at = i;
            snprintf(dropped, sizeof(dropped), "%s", computers[at].id);
        }
    }
    pthread_mutex_unlock(&mu);
    /* What rested on that pairing goes first, before the new key is kept: power lost in between leaves the libraries
     * gone and the old pairing still there, which is the safe way round (WIFI.md, "Ending it"; the Mac, 2026-12-03).
     * The listener's own files are shared_library.c's, reached through the setup's pointer, so nothing here links
     * against it -- and nothing of this module's is held while it runs. */
    if (rekeyed[0])
        printf("OASIS_WIFI_SYNC \"%s\" paired again at another key: what the first key's connection made goes with it\n", computer);
    if (dropped[0])
        printf("OASIS_WIFI_SYNC \"%s\" dropped to make room: what its connection made goes with it\n", dropped);
    if (setup.computer_unpaired && rekeyed[0])
        setup.computer_unpaired(rekeyed);
    if (setup.computer_unpaired && dropped[0])
        setup.computer_unpaired(dropped);
    /* Kept now. The list is looked at again, as it was let go of in between, so what is dropped to make room may not
     * be what was read above -- a computer forgotten meanwhile only leaves room, but another pairing could have taken
     * it. That one's libraries go after the keep rather than before: the window is a moment wide, and the alternative
     * is turning down a pairing the user said yes to. */
    char late[64] = "";
    pthread_mutex_lock(&mu);
    if (yes) {
        Computer *k = computer_locked(id);
        if (!k && computer_count < WIFI_SYNC_COMPUTERS)
            k = &computers[computer_count++];
        if (!k) { /* full: the one paired longest ago makes room */
            int at = 0;
            for (int i = 1; i < computer_count; i++)
                if (computers[i].paired < computers[at].paired)
                    at = i;
            k = &computers[at];
            if (strcmp(k->id, dropped))
                snprintf(late, sizeof(late), "%s", k->id);
        }
        *k = (Computer){.paired = now, .away = WIFI_SYNC_HERE};
        snprintf(k->id, sizeof(k->id), "%s", id);
        snprintf(k->name, sizeof(k->name), "%s", computer);
        memcpy(k->key, ckey, WS_DER_LEN);
        save_computers_locked();
    }
    pthread_mutex_unlock(&mu);
    if (late[0]) {
        printf("OASIS_WIFI_SYNC \"%s\" dropped to make room: what its connection made goes with it\n", late);
        if (setup.computer_unpaired)
            setup.computer_unpaired(late);
    }
    if (gone)
        return;
    b = (Buf){0};
    w = (JW){.b = &b};
    jw_begin(&w, '{');
    jw_key(&w, "paired");
    jw_bool(&w, yes);
    if (!yes) {
        jw_key(&w, "why");
        jw_str(&w, answer == 0 ? "Pairing was turned down on the player." : "No one answered on the player.");
    }
    jw_end(&w, '}');
    send_plain(c, &b);
    buf_free(&b);
    printf("OASIS_WIFI_SYNC \"%s\" %s\n", computer, yes ? "paired" : answer == 0 ? "turned down" : "not answered");
}

/* ---- A paired computer's connection ---- */

static void session(Conn *c, const Doc *d, int r) {
    const char *id = j_str(d, r, "computerID");
    uint8_t theirs[WS_DER_LEN], eph[WS_DER_LEN + 8], nc[WS_NONCE_LEN + 4];
    pthread_mutex_lock(&mu);
    Computer *k = computer_locked(id);
    int away = k ? k->away : 0;
    if (k) {
        memcpy(theirs, k->key, WS_DER_LEN);
        snprintf(c->computer, sizeof(c->computer), "%s", k->name);
        snprintf(c->computer_id, sizeof(c->computer_id), "%s", k->id);
        if (away == WIFI_SYNC_AWAY_COMPUTER) { /* its Connect: it came back by itself */
            k->away = WIFI_SYNC_HERE;
            save_computers_locked();
        }
    }
    pthread_mutex_unlock(&mu);
    if (!k) {
        send_refusal(c, "unpaired", "This player isn't paired with this computer. Pair with it again.");
        return;
    }
    int en = ws_unbase64(j_str(d, r, "eph"), eph, sizeof(eph)), nn = ws_unbase64(j_str(d, r, "nonce"), nc, sizeof(nc));
    if (en != WS_DER_LEN || !ws_public_ok(eph, WS_DER_LEN) || nn != WS_NONCE_LEN) {
        send_refusal(c, "refused", "A hello without its parts");
        return;
    }
    if (away == WIFI_SYNC_AWAY_PLAYER) {
        send_refusal(c, "paused", "Disconnected on the player. Choose Reconnect there, in Settings › Sync.");
        return;
    }
    /* One connection per computer: a new one takes the place of one left behind. */
    pthread_mutex_lock(&mu);
    for (int i = 0; i < CONNECTIONS; i++)
        if (&conns[i] != c && conns[i].used && conns[i].session && !strcmp(conns[i].computer_id, c->computer_id))
            shutdown(conns[i].fd, SHUT_RDWR);
    pthread_mutex_unlock(&mu);
    /* What is current, before the computer reads it: on the interface thread, as the library is its. */
    run_on_main(JOB_SNAPSHOT, c->computer, NULL, 0, NULL, NULL, SNAPSHOT_WAIT_S);
    WsKey *mine_eph = ws_key_new();
    uint8_t np[WS_NONCE_LEN];
    if (!mine_eph || !ws_random(np, sizeof(np)) ||
        !ws_session_keys(me, theirs, mine_eph, eph, nc, np, c->receive_key, c->send_key)) {
        ws_key_free(mine_eph);
        send_refusal(c, "refused", "The player couldn't make the connection's keys");
        return;
    }
    char b64[200];
    Buf b = {0};
    JW w = {.b = &b};
    jw_begin(&w, '{');
    jw_key(&w, "ok");
    jw_bool(&w, true);
    jw_key(&w, "playerID");
    jw_str(&w, setup.player_id);
    jw_key(&w, "eph");
    ws_base64(ws_key_public(mine_eph), WS_DER_LEN, b64);
    jw_str(&w, b64);
    jw_key(&w, "nonce");
    ws_base64(np, sizeof(np), b64);
    jw_str(&w, b64);
    jw_end(&w, '}');
    ws_key_free(mine_eph);
    bool sent = send_plain(c, &b);
    buf_free(&b);
    if (!sent)
        return;
    c->sent = c->received = 0;
    c->session = true;
    timeout(c->fd, IDLE_TIMEOUT_S);
    pthread_mutex_lock(&mu);
    state.connected++;
    snprintf(state.computer, sizeof(state.computer), "%s", c->computer);
    changed_locked();
    pthread_mutex_unlock(&mu);
    printf("OASIS_WIFI_SYNC %s connected\n", c->computer);
    pthread_mutex_lock(&req_mu);
    read_card_folders();
    pthread_mutex_unlock(&req_mu);
    bool bye = false;
    while (!bye) {
        Doc rd = {0};
        const uint8_t *data = NULL;
        size_t dn = 0;
        int root = recv_sealed(c, &rd, &data, &dn);
        if (root == -1)
            break;
        pthread_mutex_lock(&mu);
        last_request_ms = now_ms();
        bool stop = stopping;
        pthread_mutex_unlock(&mu);
        if (stop) {
            j_free(&rd);
            break;
        }
        pthread_mutex_lock(&req_mu);
        const char *op = root >= 0 ? j_str(&rd, root, "op") : NULL;
        jbuf.n = 0;
        jbuf.bad = false;
        out.n = 0;
        out.bad = false;
        if (!buf_room(&out, DATA_AT))
            out.bad = true;
        out.n = DATA_AT;
        JW jw = {.b = &jbuf};
        jw_begin(&jw, '{');
        size_t mark = jbuf.n, odn = 0;
        Answer a = {0};
        if (!op)
            say(&a, "refused", "Not a request");
        else
            handle(c, op, &rd, root, data, dn, &jw, &odn, &a);
        if (a.error) { /* whatever the request had begun to say, its refusal alone */
            jbuf.n = mark;
            jw.depth = 1;
            jw.more[1] = false;
            jw.after_key = false;
            odn = 0;
            jw_key(&jw, "ok");
            jw_bool(&jw, false);
            jw_key(&jw, "error");
            jw_str(&jw, a.error);
            jw_key(&jw, "why");
            jw_str(&jw, a.why);
            if (strcmp(a.error, "missing"))
                printf("OASIS_WIFI_SYNC %s: %s %s: %s\n", c->computer, op ? op : "?", a.error, a.why);
        } else {
            jw_key(&jw, "ok");
            jw_bool(&jw, true);
        }
        jw_key(&jw, "id");
        int idn = root >= 0 ? j_get(&rd, root, "id") : -1;
        if (idn >= 0 && rd.nodes[idn].type == J_NUM)
            jw_int(&jw, rd.nodes[idn].is_whole ? rd.nodes[idn].whole : (long long)rd.nodes[idn].num);
        else
            jw_null(&jw);
        jw_end(&jw, '}');
        bye = op && !strcmp(op, "bye");
        bool ok = send_answer(c, odn);
        pthread_mutex_unlock(&req_mu);
        j_free(&rd);
        if (!ok)
            break;
    }
    pthread_mutex_lock(&req_mu);
    write_drop(c); /* a write left part-way goes */
    record_left(c);
    pthread_mutex_unlock(&req_mu);
    pthread_mutex_lock(&mu);
    state.connected--;
    if (bye) {
        Computer *k2 = computer_locked(c->computer_id);
        if (k2) {
            k2->away = WIFI_SYNC_AWAY_COMPUTER;
            save_computers_locked();
        }
    }
    if (state.syncing && !state.connected) { /* the computer went before its done: the sync stopped part-way */
        const Computer *k3 = computer_locked(c->computer_id);
        sync_ends_locked(bye ? WIFI_SYNC_BYE : k3 && k3->away == WIFI_SYNC_AWAY_PLAYER ? WIFI_SYNC_PAUSED : WIFI_SYNC_STOPPED, NULL);
        printf("OASIS_WIFI_SYNC %s: the connection ended before the sync was done\n", c->computer);
    }
    changed_locked();
    pthread_mutex_unlock(&mu);
    printf("OASIS_WIFI_SYNC %s %s\n", c->computer, bye ? "disconnected by choice (bye)" : "left");
}

static void *serve(void *arg) {
    Conn *c = arg;
    int one = 1;
    setsockopt(c->fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    setsockopt(c->fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
    struct timeval t = {.tv_sec = SEND_TIMEOUT_S};
    setsockopt(c->fd, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof(t));
    timeout(c->fd, PLAIN_TIMEOUT_S);
    Doc d;
    int r = recv_plain(c, &d);
    if (r >= 0) {
        const char *op = j_str(&d, r, "op");
        if (op && !strcmp(op, "pair"))
            pairing(c, &d, r);
        else if (op && !strcmp(op, "hello"))
            session(c, &d, r);
        else
            send_refusal(c, "refused", "Unknown request");
        j_free(&d);
    }
    /* Marked gone before it is closed: a stop shuts down only a socket that is still this connection's, never a number
     * another open has taken since. */
    pthread_mutex_lock(&mu);
    int fd = c->fd;
    c->fd = -1;
    pthread_mutex_unlock(&mu);
    close(fd);
    buf_free(&c->in);
    pthread_mutex_lock(&mu);
    c->used = false;
    conn_threads--;
    bool none = conn_threads == 0;
    pthread_cond_broadcast(&cv);
    pthread_mutex_unlock(&mu);
    if (none) { /* nobody connected: the answer's buffers go back */
        pthread_mutex_lock(&req_mu);
        buf_free(&out);
        buf_free(&jbuf);
        pthread_mutex_unlock(&req_mu);
    }
    return NULL;
}

static void *listening(void *unused) {
    (void)unused;
    while (!stopping) {
        struct pollfd p = {.fd = listen_fd, .events = POLLIN};
        if (poll(&p, 1, 500) <= 0)
            continue;
        int fd = accept4(listen_fd, NULL, NULL, SOCK_CLOEXEC);
        if (fd < 0)
            continue;
        pthread_mutex_lock(&mu);
        Conn *c = NULL;
        for (int i = 0; i < CONNECTIONS && !c; i++)
            if (!conns[i].used)
                c = &conns[i];
        if (!c || stopping) {
            pthread_mutex_unlock(&mu);
            close(fd);
            continue;
        }
        *c = (Conn){.fd = fd, .used = true, .wfd = -1};
        conn_threads++;
        pthread_mutex_unlock(&mu);
        pthread_t t;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        pthread_attr_setstacksize(&attr, 256 * 1024);
        if (pthread_create(&t, &attr, serve, c)) {
            close(fd);
            pthread_mutex_lock(&mu);
            c->used = false;
            conn_threads--;
            pthread_mutex_unlock(&mu);
        }
        pthread_attr_destroy(&attr);
    }
    return NULL;
}

/* ---- What the player calls ---- */

bool wifi_sync_init(const char *where, char *why, size_t size) {
    char reason[160] = "";
    if (!ws_crypto_ready(reason, sizeof(reason))) {
        snprintf(why, size, "%s", reason);
        return false;
    }
    pthread_mutex_lock(&mu);
    if (inited && !strcmp(home, where)) {
        pthread_mutex_unlock(&mu);
        return true;
    }
    if (running) {
        pthread_mutex_unlock(&mu);
        snprintf(why, size, "%s", "Wi-Fi sync is running");
        return false;
    }
    snprintf(home, sizeof(home), "%s", where);
    bool ok = mkdirs(home);
    if (!ok)
        snprintf(why, size, "%s", "The player's folder for Wi-Fi sync couldn't be made");
    ws_key_free(me);
    me = NULL;
    if (ok) {
        load_computers_locked();
        last_load_locked();
        ok = load_key(why, size);
    }
    inited = ok;
    pthread_mutex_unlock(&mu);
    return ok;
}

bool wifi_sync_start(const WifiSyncSetup *s) {
    pthread_mutex_lock(&mu);
    bool ready = inited && !running;
    pthread_mutex_unlock(&mu);
    if (!ready || !s || !s->card || !s->player_id || !s->player_id[0]) {
        pthread_mutex_lock(&mu);
        snprintf(state.error, sizeof(state.error), "%s", inited ? "Wi-Fi sync has nothing to serve" : "Wi-Fi sync isn't set up");
        changed_locked();
        pthread_mutex_unlock(&mu);
        return false;
    }
    setup = *s;
    const char **fields[] = {&setup.card, &setup.player_id, &setup.model, &setup.name, &setup.firmware, &setup.storage, &setup.format, &setup.interface, &setup.version,
                             &setup.program};
    for (int i = 0; i < 10; i++) {
        const char *v = *fields[i];
        snprintf(setup_text[i], sizeof(setup_text[i]), "%s", v ? v : "");
        *fields[i] = setup_text[i];
    }
    if (!setup.interface[0])
        setup.interface = NULL;
    tidy_last_write();
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), one = 1;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)setup.port), .sin_addr.s_addr = htonl(INADDR_ANY)};
    socklen_t al = sizeof(a);
    if (fd >= 0)
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (fd < 0 || bind(fd, (struct sockaddr *)&a, sizeof(a)) || listen(fd, 8) || getsockname(fd, (struct sockaddr *)&a, &al)) {
        int e = errno;
        if (fd >= 0)
            close(fd);
        pthread_mutex_lock(&mu);
        snprintf(state.error, sizeof(state.error), "Wi-Fi sync can't listen: %s", strerror(e));
        changed_locked();
        pthread_mutex_unlock(&mu);
        return false;
    }
    pthread_mutex_lock(&mu);
    listen_fd = fd;
    stopping = false;
    state.running = true;
    state.error[0] = 0;
    state.port = ntohs(a.sin_port);
    state.progress = (WifiSyncProgress){.plan_files = -1, .plan_removing = -1};
    for (int i = 0; i < CONNECTIONS; i++)
        conns[i] = (Conn){.fd = -1, .wfd = -1};
    running = true;
    changed_locked();
    pthread_mutex_unlock(&mu);
    if (pthread_create(&listener, NULL, listening, NULL)) {
        close(fd);
        pthread_mutex_lock(&mu);
        listen_fd = -1;
        running = state.running = false;
        snprintf(state.error, sizeof(state.error), "%s", "Wi-Fi sync couldn't start");
        changed_locked();
        pthread_mutex_unlock(&mu);
        return false;
    }
    if (!setup.no_mdns) {
        char host[64], rows[8][256];
        const char *ptrs[8];
        int n;
        snprintf(host, sizeof(host), "oasis-%s", setup.player_id);
        for (char *p = host; *p; p++)
            if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '-'))
                *p = '-';
        pthread_mutex_lock(&mu);
        txt_locked(rows, &n);
        pthread_mutex_unlock(&mu);
        for (int i = 0; i < n; i++)
            ptrs[i] = rows[i];
        WsMdnsSetup m = {.instance = setup.player_id, .host = host, .port = (uint16_t)state.port, .interface = setup.interface,
                         .mdns_port = setup.mdns_port};
        if (!ws_mdns_start(&m, ptrs, n))
            printf("OASIS_WIFI_SYNC mdns would not start: found only by its address\n");
    }
    printf("OASIS_WIFI_SYNC listening on port %d for %s (%s)\n", state.port, setup.player_id, setup.card);
    return true;
}

void wifi_sync_stop(void) {
    pthread_mutex_lock(&mu);
    if (!running) {
        pthread_mutex_unlock(&mu);
        return;
    }
    stopping = true;
    pthread_cond_broadcast(&cv);
    for (int i = 0; i < CONNECTIONS; i++)
        if (conns[i].used && conns[i].fd >= 0)
            shutdown(conns[i].fd, SHUT_RDWR);
    pthread_mutex_unlock(&mu);
    ws_mdns_stop();
    pthread_join(listener, NULL);
    close(listen_fd);
    struct timespec until;
    deadline(&until, 5);
    pthread_mutex_lock(&mu);
    while (conn_threads > 0)
        if (pthread_cond_timedwait(&cv, &mu, &until) == ETIMEDOUT)
            break;
    if (conn_threads)
        printf("OASIS_WIFI_SYNC %d connections still ending\n", conn_threads);
    listen_fd = -1;
    running = false;
    state.running = false;
    state.pairing = false;
    sync_ends_locked(WIFI_SYNC_STOPPED, NULL); /* one whose connection has not ended by now */
    state.port = 0;
    state.address[0] = 0;
    changed_locked();
    pthread_mutex_unlock(&mu);
    puts("OASIS_WIFI_SYNC stopped");
}

void wifi_sync_state(WifiSyncState *o) {
    char address[48] = "";
    if (running && !setup.no_mdns)
        ws_mdns_address(address, sizeof(address));
    pthread_mutex_lock(&mu);
    if (strcmp(state.address, address)) {
        snprintf(state.address, sizeof(state.address), "%s", address);
        changed_locked();
    }
    *o = state;
    if (state.syncing) {
        long long now = steady_ms(), copying = copying_at_ms ? now - copying_at_ms : 0;
        o->progress.seconds = (int)((now - sync_at_ms) / 1000);
        o->progress.rate = copying >= 3000 ? state.progress.music_bytes * 1000 / copying : 0;
    }
    pthread_mutex_unlock(&mu);
}

void wifi_sync_open(const char *where) {
    pthread_mutex_lock(&mu);
    if (!inited) {
        snprintf(home, sizeof(home), "%s", where);
        load_computers_locked();
        last_load_locked();
    }
    pthread_mutex_unlock(&mu);
}
void wifi_sync_last_cut(const char *computer, long long began) {
    pthread_mutex_lock(&mu);
    last = (WifiSyncLast){.outcome = WIFI_SYNC_CUT, .ended = began};
    snprintf(last.computer, sizeof(last.computer), "%s", computer);
    last_save_locked();
    pthread_mutex_unlock(&mu);
}
bool wifi_sync_last(WifiSyncLast *o) {
    pthread_mutex_lock(&mu);
    *o = last;
    pthread_mutex_unlock(&mu);
    return o->computer[0] != 0;
}

void wifi_sync_set_busy(const char *why) {
    pthread_mutex_lock(&mu);
    snprintf(busy_why, sizeof(busy_why), "%s", why ? why : "");
    pthread_mutex_unlock(&mu);
}

bool wifi_sync_holds(void) {
    pthread_mutex_lock(&mu);
    bool hold = running && (state.syncing || state.pairing || job.kind != JOB_NONE ||
                            (last_request_ms && now_ms() - last_request_ms < HOLD_MS));
    pthread_mutex_unlock(&mu);
    return hold;
}

void wifi_sync_pair_answer(bool yes) {
    pthread_mutex_lock(&mu);
    if (state.pairing && pair_answer < 0)
        pair_answer = yes ? 1 : 0;
    pthread_mutex_unlock(&mu);
}

int wifi_sync_computers(WifiSyncComputer *o, int max) {
    pthread_mutex_lock(&mu);
    int n = 0;
    for (int i = 0; i < computer_count && n < max; i++, n++) {
        o[n] = (WifiSyncComputer){.away = computers[i].away, .paired = computers[i].paired};
        snprintf(o[n].id, sizeof(o[n].id), "%s", computers[i].id);
        snprintf(o[n].name, sizeof(o[n].name), "%s", computers[i].name);
        for (int j = 0; j < CONNECTIONS; j++)
            if (conns[j].used && conns[j].session && !strcmp(conns[j].computer_id, computers[i].id))
                o[n].connected = true;
    }
    pthread_mutex_unlock(&mu);
    return n;
}

static void close_computer_locked(const char *id) {
    for (int i = 0; i < CONNECTIONS; i++)
        if (conns[i].used && conns[i].session && !strcmp(conns[i].computer_id, id))
            shutdown(conns[i].fd, SHUT_RDWR);
}

void wifi_sync_forget(const char *id) {
    pthread_mutex_lock(&mu);
    for (int i = 0; i < computer_count; i++)
        if (!strcmp(computers[i].id, id)) {
            printf("OASIS_WIFI_SYNC \"%s\" forgotten\n", computers[i].name);
            close_computer_locked(id);
            memmove(&computers[i], &computers[i + 1], (size_t)(computer_count - i - 1) * sizeof(Computer));
            computer_count--;
            save_computers_locked();
            changed_locked();
            break;
        }
    pthread_mutex_unlock(&mu);
}

void wifi_sync_disconnect(const char *id) {
    pthread_mutex_lock(&mu);
    Computer *k = computer_locked(id);
    if (k) {
        k->away = WIFI_SYNC_AWAY_PLAYER;
        close_computer_locked(id);
        save_computers_locked();
        changed_locked();
    }
    pthread_mutex_unlock(&mu);
}

void wifi_sync_reconnect(const char *id) {
    pthread_mutex_lock(&mu);
    Computer *k = computer_locked(id);
    if (k) {
        k->away = WIFI_SYNC_HERE;
        save_computers_locked();
    }
    time_t now = time(NULL);
    struct tm t;
    gmtime_r(&now, &t);
    strftime(connect_at, sizeof(connect_at), "%Y-%m-%dT%H:%M:%SZ", &t);
    char path[PATH_MAX];
    home_path(path, sizeof(path), "connect.txt");
    write_whole(path, connect_at, strlen(connect_at), 0600);
    announce_locked();
    changed_locked();
    pthread_mutex_unlock(&mu);
}

void wifi_sync_want(const char *written) {
    pthread_mutex_lock(&mu);
    if (strcmp(state.want, written ? written : "")) {
        snprintf(state.want, sizeof(state.want), "%s", written ? written : "");
        announce_locked();
        changed_locked();
    }
    pthread_mutex_unlock(&mu);
}

bool wifi_sync_volume(const uint8_t s[512], char *id, size_t id_size, char *format, size_t format_size) {
    int at;
    const char *fs;
    if (!memcmp(s + 3, "EXFAT   ", 8)) {
        at = 100;
        fs = "exfat";
    } else if (!memcmp(s + 82, "FAT32   ", 8)) {
        at = 67;
        fs = "vfat";
    } else if (!memcmp(s + 54, "FAT1", 4)) {
        at = 39;
        fs = "vfat";
    } else
        return false;
    uint32_t v = (uint32_t)s[at] | (uint32_t)s[at + 1] << 8 | (uint32_t)s[at + 2] << 16 | (uint32_t)s[at + 3] << 24;
    snprintf(id, id_size, "%04X-%04X", v >> 16, v & 0xffff);
    snprintf(format, format_size, "%s", fs);
    return true;
}
