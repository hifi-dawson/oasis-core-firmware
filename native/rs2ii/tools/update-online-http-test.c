/* The player's update over Wi-Fi through Sonix's own HTTP client on the PC (D336, D337; docs/FIRMWARE-UPDATES-ONLINE.md
 * Task 5): update_online.c with update_online_http.c, net/http.c and net/tls.c as the player has them, against
 * tools/range-server.py on 127.0.0.1 (plain HTTP, which only a development build takes). A release and its feed are
 * made here and signed by Monocypher with the test's own key, trusted only by this build (OASIS_UPDATE_TEST).
 * tools/update-online-http-test.sh builds it, starts the server and runs it:
 *
 *   update-online-http-test DIR PORT        (DIR/www is what the server serves)
 */
#include "update_online.h"
#include "update_online_http.h"
#include "update_keys.h"
#include "monocypher.h"
#include "monocypher-ed25519.h"
#include "src/system/core/sha256.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

OasisUpdateKey oasis_update_test_keys[2];
int oasis_update_test_key_count;
/* What net/tls.c and net/http.c ask of Sonix's language files: the words as they are, here. */
const char *tr(const char *text) { return text; }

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
static void put(const char *path, const void *data, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f || fwrite(data, 1, n, f) != n) {
        printf("cannot write %s\n", path);
        exit(2);
    }
    fclose(f);
}
static void sha_hex(const void *p, size_t n, char out[65]) {
    sha256_ctx c;
    sha256_init(&c);
    sha256_update(&c, p, n);
    sha256_final_hex(&c, out);
}
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static void base64(const unsigned char *in, size_t n, char *out) {
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = (unsigned)in[i] << 16 | (i + 1 < n ? (unsigned)in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        out[o++] = B64[v >> 18 & 63];
        out[o++] = B64[v >> 12 & 63];
        out[o++] = i + 1 < n ? B64[v >> 6 & 63] : '=';
        out[o++] = i + 2 < n ? B64[v & 63] : '=';
    }
    out[o] = 0;
}

/* The release: an update file for hiby, its feed, and the feed's .sig, under www/firmware. */
static unsigned char *file;
static size_t file_n;
static void release(void) {
    size_t program_size = 3 * FETCH_PIECE + 4321;
    unsigned char *prog = malloc(program_size);
    for (size_t i = 0; i < program_size; i++)
        prog[i] = (unsigned char)((i * 2654435761u) >> 9);
    char prog_sha[65], lines[600], file_sha[65];
    sha_hex(prog, program_size, prog_sha);
    int head = snprintf(lines, sizeof(lines), "OASIS-UPDATE 1\nsize=%zu\nsha256=%s\nversion=0.9.0-beta.2\nprogram=hiby\n",
                        program_size, prog_sha);
    unsigned char *message = malloc((size_t)head + program_size), signature[64];
    memcpy(message, lines, (size_t)head);
    memcpy(message + head, prog, program_size);
    crypto_ed25519_sign(signature, secret, message, (size_t)head + program_size);
    free(message);
    int n = head + snprintf(lines + head, sizeof(lines) - (size_t)head, "signature=");
    for (int i = 0; i < 64; i++)
        n += snprintf(lines + n, sizeof(lines) - (size_t)n, "%02x", signature[i]);
    n += snprintf(lines + n, sizeof(lines) - (size_t)n, "\n\n");
    file_n = (size_t)n + program_size;
    file = malloc(file_n);
    memcpy(file, lines, (size_t)n);
    memcpy(file + n, prog, program_size);
    free(prog);
    sha_hex(file, file_n, file_sha);
    mkdir(at("www"), 0755);
    mkdir(at("www/firmware"), 0755);
    put(at("www/firmware/Oasis-Core-Firmware-0.9.0-beta.2-hiby.bin"), file, file_n);
    char feed[2000], sig[120];
    snprintf(feed, sizeof(feed),
             "{\n \"schema\": 1,\n \"app\": \"com.hifioasis.firmware\",\n \"channel\": \"stable\",\n \"releases\": [{\"version\": "
             "\"0.9.0-beta.2\", \"build\": 202612101500, \"date\": \"2026-12-10T15:00:00Z\", \"notes\": \"Over the network.\", "
             "\"files\": [{\"arch\": \"hiby\", \"kind\": \"firmware\", \"name\": \"Oasis-Core-Firmware-0.9.0-beta.2-hiby.bin\", "
             "\"size\": %zu, \"sha256\": \"%s\"}]}]\n}\n",
             file_n, file_sha);
    put(at("www/firmware/stable.json"), feed, strlen(feed));
    unsigned char s[64];
    crypto_ed25519_sign(s, secret, (const unsigned char *)feed, strlen(feed));
    base64(s, 64, sig);
    strcat(sig, "\n");
    put(at("www/firmware/stable.json.sig"), sig, strlen(sig));
}

static bool yes(void) { return true; }
static int battery(bool *charging) {
    *charging = false;
    return 90;
}
static long long now(void) { return (long long)time(NULL); }
static long long uptime(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec;
}
static bool clock_sync(int wait_s) {
    (void)wait_s;
    return true;
}
static OasisOnline settled(void) {
    OasisOnline o;
    for (int i = 0; i < 3000; i++) {
        update_online_get(&o);
        if (!o.running)
            return o;
        usleep(10000);
    }
    printf("FAIL  the thread never finished\n");
    failures++;
    return o;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: update-online-http-test DIR PORT\n");
        return 2;
    }
    dir = argv[1];
    setvbuf(stdout, NULL, _IOLBF, 0);
    unsigned char seed[32];
    for (int i = 0; i < 32; i++)
        seed[i] = (unsigned char)(i * 11 + 5);
    crypto_ed25519_key_pair(secret, public_key, seed);
    oasis_update_test_keys[0].name = "test";
    memcpy(oasis_update_test_keys[0].key, public_key, 32);
    oasis_update_test_key_count = 1;
    setenv("OASIS_UPDATE_TEST_VERSION", "0.9.0-beta.1", 1);
    setenv("OASIS_UPDATE_TEST_PROGRAM", "hiby", 1);
    setenv("OASIS_UPDATE_TEST_HOME", at("player-home"), 1);
    mkdir(at("player-home"), 0755);
    mkdir(at("card"), 0755);
    mkdir(at("home"), 0755);
    release();

    static char address[200], card[400], home[400];
    snprintf(address, sizeof(address), "http://127.0.0.1:%s/firmware/stable.json", argv[2]);
    snprintf(card, sizeof(card), "%s", at("card"));
    snprintf(home, sizeof(home), "%s", at("home"));
    OasisOnlineHost host = {.card = card, .home = home, .address = address, .built = 1796083200LL, .release = false,
                            .wifi_joined = yes, .card_free = yes, .battery = battery, .now = now, .uptime = uptime,
                            .clock_sync = clock_sync, .get_small = update_online_http_small,
                            .get_range = update_online_http_range, .free_bytes = NULL};
    update_online_start(&host, ONLINE_AUTO_DOWNLOAD);

    /* Cut off part-way through the second piece: failed, and the first piece kept. */
    put(at("www/.cut"), "1 1000", 6);
    CHECK(update_online_check(true), "a check starts");
    OasisOnline o = settled();
    struct stat st;
    CHECK(o.state == ONLINE_FAILED && !stat(at("card/.oasis/firmware/hiby.bin.part"), &st) && st.st_size == (off_t)FETCH_PIECE,
          "cut: failed with the first piece kept (%d, %ld)", o.state, (long)st.st_size);
    /* Again: on from there, whole, its notes said. */
    CHECK(update_online_check(true), "a check starts again");
    o = settled();
    CHECK(o.state == ONLINE_DOWNLOADED && !strcmp(o.version, "0.9.0-beta.2") && !strcmp(o.notes, "Over the network."),
          "resumed and downloaded (%d)", o.state);
    FILE *f = fopen(at("card/.oasis/firmware/hiby.bin"), "rb");
    unsigned char *got = malloc(file_n + 1);
    size_t got_n = f ? fread(got, 1, file_n + 1, f) : 0;
    if (f)
        fclose(f);
    CHECK(got_n == file_n && !memcmp(got, file, file_n), "the file came byte for byte (%zu of %zu)", got_n, file_n);
    CHECK(update_online_news() == ONLINE_NEWS_DOWNLOADED, "and is told");
    free(got);

    /* Nothing at the address (the folder not yet open, D338): nothing new. */
    update_online_reset();
    snprintf(address, sizeof(address), "http://127.0.0.1:%s/elsewhere/stable.json", argv[2]);
    update_online_start(&host, ONLINE_AUTO_DOWNLOAD);
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_NOTHING, "a 404: nothing new (%d)", o.state);

    /* Nothing listening at all: failed. */
    update_online_reset();
    snprintf(address, sizeof(address), "http://127.0.0.1:9/firmware/stable.json");
    update_online_start(&host, ONLINE_AUTO_DOWNLOAD);
    update_online_check(true);
    o = settled();
    CHECK(o.state == ONLINE_FAILED, "nothing listening: failed (%d)", o.state);
    update_online_reset();
    free(file);
    printf("update-online-http-test: %d of %d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
