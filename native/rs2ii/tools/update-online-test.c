/* update_online.c on the PC (D336 to D339, docs/FIRMWARE-UPDATES-ONLINE.md Task 4): when the player checks and downloads
 * by itself, and what stops it, against a player of the test's (its clock, uptime, Wi-Fi, battery and card) and a
 * stand-in for the update service. Feeds and files are signed by Monocypher with the test's own key, trusted only by this
 * build (OASIS_UPDATE_TEST).
 *
 *   cc -std=gnu11 -pthread -DOASIS_SONIX -DOASIS_UPDATE_TEST -I src -I $SONIX -I vendor/monocypher \
 *      tools/update-online-test.c src/update_online.c src/update_fetch.c src/update_feed.c src/update.c src/ws_json.c \
 *      $SONIX/src/system/core/sha256.c vendor/monocypher/monocypher.c vendor/monocypher/monocypher-ed25519.c
 *   ./a.out DIR
 */
#include "update_online.h"
#include "update.h"
#include "update_keys.h"
#include "monocypher.h"
#include "monocypher-ed25519.h"
#include "src/system/core/sha256.h"
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

OasisUpdateKey oasis_update_test_keys[2];
int oasis_update_test_key_count;

static const char *dir;
static int failures, checks;
static unsigned char secret[64], public_key[32];
#define CHECK(cond, ...)                                                                                                     \
    do {                                                                                                                     \
        checks++;                                                                                                            \
        if (!(cond)) {                                                                                                       \
            printf("FAIL  line %d: ", __LINE__);                                                                             \
            printf(__VA_ARGS__);                                                                                             \
            printf("\n");                                                                                                    \
            failures++;                                                                                                      \
        }                                                                                                                    \
    } while (0)

static char *at(const char *fmt, ...) {
    static char paths[8][400];
    static int next;
    char *out = paths[next++ % 8];
    va_list ap;
    va_start(ap, fmt);
    int n = snprintf(out, 400, "%s/", dir);
    vsnprintf(out + n, (size_t)(400 - n), fmt, ap);
    va_end(ap);
    return out;
}
static bool there(const char *path) { return !access(path, F_OK); }
static void run(const char *fmt, ...) {
    char command[1200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(command, sizeof(command), fmt, ap);
    va_end(ap);
    if (system(command))
        printf("note: '%s' did not succeed\n", command);
}
static void sha_hex(const void *p, size_t n, char out[65]) {
    sha256_ctx c;
    sha256_init(&c);
    sha256_update(&c, p, n);
    sha256_final_hex(&c, out);
}

/* An update file of `version` for hiby, signed with the test's key. */
typedef struct {
    unsigned char *data;
    size_t n;
    char sha[65];
} Blob;
static Blob update_file(const char *version, size_t program_size) {
    unsigned char *prog = malloc(program_size);
    for (size_t i = 0; i < program_size; i++)
        prog[i] = (unsigned char)((i * 2654435761u) >> 11 ^ (unsigned)version[strlen(version) - 1]);
    char prog_sha[65], lines[600];
    sha_hex(prog, program_size, prog_sha);
    int head = snprintf(lines, sizeof(lines), "OASIS-UPDATE 1\nsize=%zu\nsha256=%s\nversion=%s\nprogram=hiby\n", program_size,
                        prog_sha, version);
    unsigned char *message = malloc((size_t)head + program_size), signature[64];
    memcpy(message, lines, (size_t)head);
    memcpy(message + head, prog, program_size);
    crypto_ed25519_sign(signature, secret, message, (size_t)head + program_size);
    free(message);
    int n = head + snprintf(lines + head, sizeof(lines) - (size_t)head, "signature=");
    for (int i = 0; i < 64; i++)
        n += snprintf(lines + n, sizeof(lines) - (size_t)n, "%02x", signature[i]);
    n += snprintf(lines + n, sizeof(lines) - (size_t)n, "\n\n");
    Blob b = {malloc((size_t)n + program_size), (size_t)n + program_size, ""};
    memcpy(b.data, lines, (size_t)n);
    memcpy(b.data + n, prog, program_size);
    free(prog);
    sha_hex(b.data, b.n, b.sha);
    return b;
}

/* The stand-in service. */
#define BASE "https://updates.example/firmware/"
static struct {
    pthread_mutex_t lock;
    char feed[8000], sig[200];
    bool no_feed;        /* 404 */
    bool down;           /* nothing answers */
    const Blob *file;
    char file_name[200];
    int feed_asks, range_asks;
    int slow_ms;         /* each piece takes this long */
} svc = {.lock = PTHREAD_MUTEX_INITIALIZER};
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static void publish(const Blob *b, const char *version, unsigned long long build, bool withdrawn) {
    pthread_mutex_lock(&svc.lock);
    svc.file = b;
    snprintf(svc.file_name, sizeof(svc.file_name), "Oasis-Core-Firmware-%s-hiby.bin", version);
    snprintf(svc.feed, sizeof(svc.feed),
             "{\n \"schema\": 1,\n \"app\": \"com.hifioasis.firmware\",\n \"channel\": \"stable\",\n \"releases\": [{\"version\": "
             "\"%s\", \"build\": %llu, \"date\": \"2026-12-10T15:00:00Z\", \"notes\": \"What's new in %s.\", \"files\": "
             "[{\"arch\": \"hiby\", \"kind\": \"firmware\", \"name\": \"%s\", \"size\": %zu, \"sha256\": \"%s\"}]%s}]\n}\n",
             version, build, version, svc.file_name, b->n, b->sha, withdrawn ? ", \"withdrawn\": true" : "");
    unsigned char s[64];
    crypto_ed25519_sign(s, secret, (const unsigned char *)svc.feed, strlen(svc.feed));
    size_t o = 0;
    for (size_t i = 0; i < 64; i += 3) {
        unsigned v = (unsigned)s[i] << 16 | (i + 1 < 64 ? (unsigned)s[i + 1] << 8 : 0) | (i + 2 < 64 ? s[i + 2] : 0);
        svc.sig[o++] = B64[v >> 18 & 63];
        svc.sig[o++] = B64[v >> 12 & 63];
        svc.sig[o++] = i + 1 < 64 ? B64[v >> 6 & 63] : '=';
        svc.sig[o++] = i + 2 < 64 ? B64[v & 63] : '=';
    }
    svc.sig[o++] = '\n';
    svc.sig[o] = 0;
    pthread_mutex_unlock(&svc.lock);
}
static bool get_small(const char *url, size_t limit, char **body, size_t *n, int *status) {
    pthread_mutex_lock(&svc.lock);
    svc.feed_asks++;
    bool down = svc.down, none = svc.no_feed;
    const char *text = !strcmp(url, BASE "stable.json") ? svc.feed : !strcmp(url, BASE "stable.json.sig") ? svc.sig : NULL;
    *body = strdup(none || !text ? "Not here.\n" : text);
    pthread_mutex_unlock(&svc.lock);
    if (down) {
        free(*body);
        *body = NULL;
        return false;
    }
    *n = strlen(*body);
    *status = none || !text ? 404 : 200;
    if (*n > limit)
        *n = limit;
    return true;
}
static bool get_range(void *ctx, const char *url, unsigned long from, unsigned long to, char **body, size_t *n, int *status) {
    (void)ctx;
    pthread_mutex_lock(&svc.lock);
    svc.range_asks++;
    int slow = svc.slow_ms;
    bool ok = !svc.down && svc.file && !strncmp(url, BASE, strlen(BASE)) && !strcmp(url + strlen(BASE), svc.file_name);
    const Blob *f = svc.file;
    pthread_mutex_unlock(&svc.lock);
    if (slow)
        usleep((useconds_t)slow * 1000);
    *body = NULL;
    *n = 0;
    if (!ok) {
        *status = 404;
        *body = strdup("");
        return true;
    }
    if (to >= f->n)
        to = (unsigned long)f->n - 1;
    *n = to - from + 1;
    *body = malloc(*n);
    memcpy(*body, f->data + from, *n);
    *status = 206;
    return true;
}

/* The player. */
static struct {
    bool wifi, card_free, charging, ntp_works;
    int battery;
    long long now, uptime;
    int clock_asks;
} me;
static bool wifi_joined(void) { return __atomic_load_n(&me.wifi, __ATOMIC_SEQ_CST); }
static bool card_free(void) { return __atomic_load_n(&me.card_free, __ATOMIC_SEQ_CST); }
static int battery(bool *charging) {
    *charging = me.charging;
    return me.battery;
}
static long long now(void) { return me.now; }
static long long uptime(void) { return me.uptime; }
static bool clock_sync(int wait_s) {
    (void)wait_s;
    me.clock_asks++;
    if (me.ntp_works)
        me.now = 1796000000LL; /* 2026-12-29 */
    return me.ntp_works;
}
#define BUILT 1795000000LL /* 2026-11-17 */
static OasisOnlineHost host;

static void player(void) {
    update_online_reset();
    run("rm -rf '%s/card' '%s/home' && mkdir -p '%s/card' '%s/home'", dir, dir, dir, dir);
    me = (typeof(me)){.wifi = true, .card_free = true, .battery = 80, .now = 1795500000LL, .uptime = 100, .ntp_works = true};
    pthread_mutex_lock(&svc.lock);
    svc.feed_asks = svc.range_asks = 0;
    svc.down = svc.no_feed = false;
    svc.slow_ms = 0;
    pthread_mutex_unlock(&svc.lock);
    host = (OasisOnlineHost){.card = at("card"), .home = at("home"), .address = BASE "stable.json", .built = BUILT,
                             .release = false, .wifi_joined = wifi_joined, .card_free = card_free, .battery = battery,
                             .now = now, .uptime = uptime, .clock_sync = clock_sync, .get_small = get_small,
                             .get_range = get_range, .free_bytes = NULL};
    static char card[400], home[400];
    snprintf(card, sizeof(card), "%s", at("card"));
    snprintf(home, sizeof(home), "%s", at("home"));
    host.card = card;
    host.home = home;
}
/* Waits for the thread to finish, up to ten seconds. */
static OasisOnline settled(void) {
    OasisOnline o;
    for (int i = 0; i < 1000; i++) {
        update_online_get(&o);
        if (!o.running)
            return o;
        usleep(10000);
    }
    printf("FAIL  the thread never finished\n");
    failures++;
    return o;
}
static const char *mine(void) { return at("card/.oasis/firmware/hiby.bin"); }
static unsigned long long tiny(void *ctx) {
    (void)ctx;
    return 1000;
}

static void cases(Blob *b2, Blob *b3) {
    OasisOnline o;
    publish(b2, "0.9.0-beta.2", 202612101500ULL, false);

    /* Nothing runs before it is started: a player with no Wi-Fi never starts it. */
    update_online_reset();
    CHECK(!update_online_check(true), "noWifiNoThread: no check");
    update_online_tick();
    update_online_get(&o);
    CHECK(o.state == ONLINE_IDLE && !o.running, "noWifiNoThread: idle");

    /* daily, and checkAndDownload, the default */
    player();
    update_online_start(&host, ONLINE_AUTO_DOWNLOAD);
    me.wifi = false;
    update_online_tick();
    me.wifi = true;
    me.uptime = 110;
    update_online_tick(); /* joined, not settled */
    o = settled();
    CHECK(svc.feed_asks == 0 && o.state == ONLINE_IDLE, "not before it has settled: %d asks", svc.feed_asks);
    me.uptime = 110 + ONLINE_SETTLE;
    update_online_tick();
    o = settled();
    CHECK(o.state == ONLINE_DOWNLOADED && !strcmp(o.version, "0.9.0-beta.2") && there(mine()), "checkAndDownload: %d", o.state);
    CHECK(o.last_checked == me.now && !strcmp(o.notes, "What's new in 0.9.0-beta.2."), "the time checked and the notes");
    CHECK(update_online_news() == ONLINE_NEWS_DOWNLOADED && update_online_news() == ONLINE_NEWS_NONE, "notice: once");
    int asks = svc.feed_asks;
    me.now += 3600;
    me.uptime += 3600;
    update_online_tick();
    o = settled();
    CHECK(svc.feed_asks == asks, "daily: not again within the day");
    me.wifi = false;
    update_online_tick();
    me.wifi = true;
    me.uptime += 60;
    update_online_tick();
    settled();
    CHECK(svc.feed_asks == asks, "daily: joined again within the day, not again");
    me.now += ONLINE_DAY;
    me.uptime += ONLINE_SETTLE;
    update_online_tick();
    o = settled();
    CHECK(svc.feed_asks > asks && o.state == ONLINE_DOWNLOADED, "daily: a day on, again (%d)", o.state);
    CHECK(update_online_news() == ONLINE_NEWS_NONE, "the same file again is no news");

    /* byHandAnyTime */
    asks = svc.feed_asks;
    CHECK(update_online_check(true), "byHand: started");
    o = settled();
    CHECK(svc.feed_asks > asks, "byHand: checked at once");

    /* A newer release replaces the download; one withdrawn takes it away. */
    publish(b3, "0.9.0-beta.3", 202612111500ULL, false);
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_DOWNLOADED && !strcmp(o.version, "0.9.0-beta.3") && update_online_news() == ONLINE_NEWS_DOWNLOADED,
          "a newer one: %d", o.state);
    publish(b3, "0.9.0-beta.3", 202612111500ULL, true);
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_NOTHING && !there(mine()), "withdrawn: nothing, the download gone (%d)", o.state);

    /* rollback: an older feed after a newer one, across a restart */
    update_online_reset();
    update_online_start(&host, ONLINE_AUTO_DOWNLOAD);
    publish(b2, "0.9.0-beta.2", 202612101500ULL, false);
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_NOTHING && !there(mine()), "rollback: taken as nothing new (%d)", o.state);

    /* checkOnly */
    player();
    update_online_start(&host, ONLINE_AUTO_CHECK);
    update_online_tick(); /* Wi-Fi seen joined */
    me.uptime += ONLINE_SETTLE;
    update_online_tick();
    o = settled();
    CHECK(o.state == ONLINE_FOUND && !strcmp(o.version, "0.9.0-beta.2") && o.of == b2->n && !there(mine()), "checkOnly: found (%d)", o.state);
    CHECK(update_online_news() == ONLINE_NEWS_FOUND && update_online_news() == ONLINE_NEWS_NONE, "checkOnly: told once");
    CHECK(svc.range_asks == 0, "checkOnly: nothing downloaded");
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_FOUND && svc.range_asks == 0 && update_online_news() == ONLINE_NEWS_NONE,
          "checkOnly, by hand: found again, not told again");
    CHECK(update_online_download(), "checkOnly: Download");
    o = settled();
    CHECK(o.state == ONLINE_DOWNLOADED && there(mine()) && update_online_news() == ONLINE_NEWS_DOWNLOADED, "checkOnly: downloaded");

    /* onlyWhenAsked */
    player();
    update_online_start(&host, ONLINE_AUTO_NONE);
    for (int day = 0; day < 3; day++) {
        me.now += ONLINE_DAY;
        me.uptime += ONLINE_DAY;
        update_online_tick();
        settled();
    }
    CHECK(svc.feed_asks == 0, "onlyWhenAsked: nothing by itself");
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_DOWNLOADED && there(mine()), "onlyWhenAsked: by hand, checked and downloaded (%d)", o.state);

    /* The setting changed while running. */
    update_online_set_auto(ONLINE_AUTO_CHECK);
    CHECK(update_online_auto() == ONLINE_AUTO_CHECK, "the setting");

    /* clockWrong */
    player();
    update_online_start(&host, ONLINE_AUTO_DOWNLOAD);
    me.now = BUILT - 1;
    me.ntp_works = false;
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_CLOCK && me.clock_asks == 1 && svc.feed_asks == 0, "clockWrong: asked, then nothing (%d)", o.state);
    me.ntp_works = true;
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_DOWNLOADED && me.clock_asks == 2, "clockWrong, then the network's time: on (%d)", o.state);

    /* battery */
    player();
    update_online_start(&host, ONLINE_AUTO_DOWNLOAD);
    me.battery = ONLINE_BATTERY_LEAST - 1;
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_BATTERY && svc.range_asks == 0 && !strcmp(o.version, "0.9.0-beta.2"), "battery (%d)", o.state);
    me.charging = true;
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_DOWNLOADED, "battery, on the cable (%d)", o.state);

    /* A 404: no feed yet (D338), said as nothing new. The service down: failed, and a check by itself an hour on. */
    player();
    update_online_start(&host, ONLINE_AUTO_DOWNLOAD);
    svc.no_feed = true;
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_NOTHING && o.last_checked == me.now, "no feed: nothing, and checked (%d)", o.state);
    player();
    update_online_start(&host, ONLINE_AUTO_DOWNLOAD);
    svc.down = true;
    update_online_tick();
    me.uptime += ONLINE_SETTLE;
    update_online_tick();
    o = settled();
    CHECK(o.state == ONLINE_FAILED && o.last_checked == 0 && svc.feed_asks == 1, "down: failed, not counted as checked (%d)", o.state);
    svc.down = false;
    asks = svc.feed_asks;
    me.uptime += 60;
    update_online_tick();
    settled();
    CHECK(svc.feed_asks == asks, "down: not again at once");
    me.uptime += ONLINE_RETRY;
    update_online_tick();
    o = settled();
    CHECK(o.state == ONLINE_DOWNLOADED, "down: again an hour on (%d)", o.state);

    /* No Wi-Fi, asked by hand. */
    player();
    update_online_start(&host, ONLINE_AUTO_DOWNLOAD);
    me.wifi = false;
    CHECK(!update_online_check(true), "no Wi-Fi: nothing started");
    update_online_get(&o);
    CHECK(o.state == ONLINE_NO_WIFI, "no Wi-Fi: said (%d)", o.state);

    /* lendWaits, wifiDrops, wifiSyncWaits, Stop: the part kept, the thread out before the call returns */
    for (int how = 0; how < 4; how++) {
        player();
        update_online_start(&host, ONLINE_AUTO_DOWNLOAD);
        svc.slow_ms = 40;
        update_online_check(true);
        for (int i = 0; i < 500; i++) {
            update_online_get(&o);
            if (o.state == ONLINE_DOWNLOADING && o.got >= FETCH_PIECE)
                break;
            usleep(2000);
        }
        if (how == 0)
            update_online_release_card();
        else if (how == 1)
            __atomic_store_n(&me.wifi, false, __ATOMIC_SEQ_CST);
        else if (how == 2)
            __atomic_store_n(&me.card_free, false, __ATOMIC_SEQ_CST);
        else
            update_online_stop();
        if (how == 0) {
            update_online_get(&o);
            CHECK(!o.running, "lendWaits: the thread is out when it returns");
        }
        o = settled();
        struct stat st;
        bool part = !stat(at("card/.oasis/firmware/hiby.bin.part"), &st);
        CHECK(o.state == ONLINE_STOPPED && part && st.st_size % (long)FETCH_PIECE == 0 && st.st_size > 0 && !there(mine()),
              "stopped %d: %d, the part %ld", how, o.state, part ? (long)st.st_size : -1L);
        me.wifi = me.card_free = true;
        svc.slow_ms = 0;
        update_online_check(true);
        o = settled();
        CHECK(o.state == ONLINE_DOWNLOADED, "stopped %d, then on (%d)", how, o.state);
    }

    /* noRoom */
    player();
    update_online_start(&host, ONLINE_AUTO_DOWNLOAD);
    host.free_bytes = tiny;
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_NO_ROOM && o.of == b2->n, "noRoom (%d)", o.state);
}

static void addresses(void) {
    char out[400];
    run("rm -rf '%s/home' && mkdir -p '%s/home'", dir, dir);
    update_online_address(at("home"), false, out, sizeof(out));
    CHECK(!strcmp(out, ONLINE_ADDRESS), "the plain address: %s", out);
    run("printf 'http://192.168.1.20:8790/firmware/stable.json\\n' > '%s/home/update-address.txt'", dir);
    update_online_address(at("home"), false, out, sizeof(out));
    CHECK(!strcmp(out, "http://192.168.1.20:8790/firmware/stable.json"), "a development build reads the stand-in's: %s", out);
    update_online_address(at("home"), true, out, sizeof(out));
    CHECK(!strcmp(out, ONLINE_ADDRESS), "a release ignores it: %s", out);
    run("printf 'not an address' > '%s/home/update-address.txt'", dir);
    update_online_address(at("home"), false, out, sizeof(out));
    CHECK(!strcmp(out, ONLINE_ADDRESS), "one that isn't an address: the plain one");
    CHECK(update_online_address_ok("https://updates.hifioasis.com/firmware/stable.json", true), "https, a release");
    CHECK(!update_online_address_ok("http://updates.hifioasis.com/firmware/stable.json", true), "releaseRefusesHttp");
    CHECK(update_online_address_ok("http://127.0.0.1:8790/firmware/stable.json", false), "http, a development build");
    CHECK(!update_online_address_ok("ftp://x/y", false) && !update_online_address_ok("", false), "anything else");

    /* A release refuses an http:// address it is given anyway. */
    player();
    host.release = true;
    host.address = "http://updates.example/firmware/stable.json";
    update_online_start(&host, ONLINE_AUTO_DOWNLOAD);
    update_online_check(true);
    OasisOnline o = settled();
    CHECK(o.state == ONLINE_FAILED && svc.feed_asks == 0, "a release given http: nothing asked (%d)", o.state);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: update-online-test DIR\n");
        return 2;
    }
    dir = argv[1];
    setvbuf(stdout, NULL, _IOLBF, 0);
    mkdir(dir, 0755);
    unsigned char seed[32];
    for (int i = 0; i < 32; i++)
        seed[i] = (unsigned char)(i * 3 + 9);
    crypto_ed25519_key_pair(secret, public_key, seed);
    oasis_update_test_keys[0].name = "test";
    memcpy(oasis_update_test_keys[0].key, public_key, 32);
    oasis_update_test_key_count = 1;
    setenv("OASIS_UPDATE_TEST_VERSION", "0.9.0-beta.1", 1);
    setenv("OASIS_UPDATE_TEST_PROGRAM", "hiby", 1);
    mkdir(at("player-home"), 0755);
    setenv("OASIS_UPDATE_TEST_HOME", at("player-home"), 1);
    Blob b2 = update_file("0.9.0-beta.2", 3 * FETCH_PIECE + 999), b3 = update_file("0.9.0-beta.3", 2 * FETCH_PIECE + 77);
    cases(&b2, &b3);
    addresses();
    update_online_reset();
    free(b2.data);
    free(b3.data);
    printf("update-online-test: %d of %d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
