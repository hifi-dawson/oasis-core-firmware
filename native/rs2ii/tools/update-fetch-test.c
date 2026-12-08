/* update_fetch.c on the PC (D336, docs/FIRMWARE-UPDATES-ONLINE.md Task 2): the player's update downloaded by ranges
 * into Oasis's folder on a card of the test's, from a stand-in for the update service that can be cut off, refuse
 * ranges or answer wrongly. The files are update files signed by Monocypher with the test's own key, judged by
 * update.c itself (OASIS_UPDATE_TEST), which no player's build trusts.
 *
 *   cc -std=gnu11 -DOASIS_SONIX -DOASIS_UPDATE_TEST -I src -I $SONIX -I vendor/monocypher tools/update-fetch-test.c \
 *      src/update_fetch.c src/update.c $SONIX/src/system/core/sha256.c vendor/monocypher/monocypher.c \
 *      vendor/monocypher/monocypher-ed25519.c -o /tmp/update-fetch-test
 *   /tmp/update-fetch-test DIR
 */
#include "update_fetch.h"
#include "update.h"
#include "update_keys.h"
#include "monocypher.h"
#include "monocypher-ed25519.h"
#include "src/system/core/sha256.h"
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

OasisUpdateKey oasis_update_test_keys[2];
int oasis_update_test_key_count;

static const char *dir;
static int failures, checks;
static unsigned char secret[2][64], public_key[2][32];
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
static long size_of(const char *path) {
    struct stat st;
    return stat(path, &st) ? -1 : (long)st.st_size;
}
static void sha_hex(const unsigned char *p, size_t n, char out[65]) {
    sha256_ctx c;
    sha256_init(&c);
    sha256_update(&c, p, n);
    sha256_final_hex(&c, out);
}

/* An update file, as update_file.py makes it: its lines, the signature over them and the program, an empty line, the
 * program. `key` 0 is the one this build trusts. */
typedef struct {
    unsigned char *data;
    size_t n;
    char sha[65];
} Blob;
static Blob update_file(const char *version, const char *program, int key, size_t program_size) {
    unsigned char *prog = malloc(program_size);
    for (size_t i = 0; i < program_size; i++)
        prog[i] = (unsigned char)((i * 2654435761u) >> 13 ^ (unsigned)version[strlen(version) - 1]);
    char prog_sha[65], lines[600];
    sha_hex(prog, program_size, prog_sha);
    int head = snprintf(lines, sizeof(lines), "OASIS-UPDATE 1\nsize=%zu\nsha256=%s\nversion=%s\nprogram=%s\n", program_size,
                        prog_sha, version, program);
    unsigned char *message = malloc((size_t)head + program_size), signature[64];
    memcpy(message, lines, (size_t)head);
    memcpy(message + head, prog, program_size);
    crypto_ed25519_sign(signature, secret[key], message, (size_t)head + program_size);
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
static OasisOnlineRelease release_of(const Blob *b, const char *version, const char *name) {
    OasisOnlineRelease r;
    memset(&r, 0, sizeof(r));
    snprintf(r.version, sizeof(r.version), "%s", version);
    snprintf(r.name, sizeof(r.name), "%s", name);
    snprintf(r.sha256, sizeof(r.sha256), "%s", b->sha);
    r.size = (unsigned long)b->n;
    r.build = 202612101500ULL;
    return r;
}

/* The stand-in service: one file at one address. */
static struct {
    const Blob *file;
    char url[400];          /* where the file is; anything else is a 404 */
    long cut_after;         /* bytes it sends in all before every answer fails, -1 for none */
    int status;             /* answered instead, 0 for the proper one */
    bool ignores_range;     /* 200 with the whole file to a ranged ask */
    long sent, asked;       /* bytes sent, and requests */
    unsigned char *counted; /* how often each byte was sent */
    unsigned long long room;
    int stop_after;         /* go_on false after this many requests, -1 for never */
    char last_url[400];
} net;
static void net_reset(const Blob *file, const char *url) {
    free(net.counted);
    memset(&net, 0, sizeof(net));
    net.file = file;
    snprintf(net.url, sizeof(net.url), "%s", url);
    net.cut_after = -1;
    net.stop_after = -1;
    net.room = 1ULL << 40;
    net.counted = calloc(file ? file->n : 1, 1);
}
static bool net_get(void *ctx, const char *url, unsigned long from, unsigned long to, char **body, size_t *n, int *status) {
    (void)ctx;
    net.asked++;
    snprintf(net.last_url, sizeof(net.last_url), "%s", url);
    *body = NULL;
    *n = 0;
    if (net.cut_after >= 0 && net.sent >= net.cut_after)
        return false;
    if (strcmp(url, net.url) || !net.file) {
        *status = 404;
        *body = strdup("Not here.\n");
        *n = strlen(*body);
        return true;
    }
    if (net.status) {
        *status = net.status;
        *body = strdup("");
        return true;
    }
    unsigned long first = net.ignores_range ? 0 : from, last = net.ignores_range ? (unsigned long)net.file->n - 1 : to;
    if (first >= net.file->n) {
        *status = 416;
        *body = strdup("");
        return true;
    }
    if (last >= net.file->n)
        last = (unsigned long)net.file->n - 1;
    size_t want = last - first + 1;
    if (net.cut_after >= 0 && net.sent + (long)want > net.cut_after)
        want = (size_t)(net.cut_after - net.sent); /* the connection drops part-way: a short body */
    *body = malloc(want ? want : 1);
    memcpy(*body, net.file->data + first, want);
    for (size_t i = 0; i < want; i++)
        net.counted[first + i]++;
    *n = want;
    net.sent += (long)want;
    *status = net.ignores_range ? 200 : 206;
    return true;
}
static bool net_go_on(void *ctx) {
    (void)ctx;
    return net.stop_after < 0 || net.asked < net.stop_after;
}
static unsigned long long net_room(void *ctx) {
    (void)ctx;
    return net.room;
}
static const OasisFetchOps ops = {net_get, net_go_on, net_room, NULL, NULL};

static bool sent_twice(void) {
    for (size_t i = 0; net.file && i < net.file->n; i++)
        if (net.counted[i] > 1)
            return true;
    return false;
}
#define FEED "https://updates.example/firmware/stable.json"
#define FILE_URL "https://updates.example/firmware/Oasis-Core-Firmware-0.9.0-beta.2-hiby.bin"
#define NAME "Oasis-Core-Firmware-0.9.0-beta.2-hiby.bin"

static void fresh_card(void) {
    char command[600];
    snprintf(command, sizeof(command), "rm -rf '%s/card' && mkdir -p '%s/card'", dir, dir);
    if (system(command))
        exit(2);
}
static bool same_as(const char *path, const Blob *b) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    unsigned char *got = malloc(b->n + 1);
    size_t n = fread(got, 1, b->n + 1, f);
    fclose(f);
    bool same = n == b->n && !memcmp(got, b->data, b->n);
    free(got);
    return same;
}

static void cases(void) {
    const size_t big = 3 * FETCH_PIECE + 12345; /* four pieces, the last a short one */
    Blob good = update_file("0.9.0-beta.2", "hiby", 0, big);
    OasisOnlineRelease r = release_of(&good, "0.9.0-beta.2", NAME);
    char bin[400], part[400], note[400];
    snprintf(bin, sizeof(bin), "%s", at("card/.oasis/firmware/hiby.bin"));
    snprintf(part, sizeof(part), "%s", at("card/.oasis/firmware/hiby.bin.part"));
    snprintf(note, sizeof(note), "%s", at("card/.oasis/firmware/hiby.part.txt"));
    char path[400];
    update_fetch_path(at("card"), path, sizeof(path));
    CHECK(!strcmp(path, bin), "the path: %s", path);

    /* whole */
    fresh_card();
    net_reset(&good, FILE_URL);
    CHECK(update_fetch(at("card"), FEED, &r, &ops) == FETCH_DONE, "whole");
    CHECK(same_as(bin, &good) && !there(part) && !there(note), "whole: the file under its name, nothing beside it");
    CHECK(net.asked == 4 && !sent_twice(), "whole: four pieces (%ld)", net.asked);

    /* already there: nothing asked */
    net_reset(&good, FILE_URL);
    CHECK(update_fetch(at("card"), FEED, &r, &ops) == FETCH_HAD && net.asked == 0, "already there");

    /* cut, then resume where it stopped */
    fresh_card();
    net_reset(&good, FILE_URL);
    net.cut_after = (long)(FETCH_PIECE + FETCH_PIECE / 2);
    CHECK(update_fetch(at("card"), FEED, &r, &ops) == FETCH_FAILED, "cut");
    CHECK(!there(bin) && there(part) && there(note), "cut: only the part and its note");
    CHECK(size_of(part) == (long)FETCH_PIECE, "cut: only whole pieces kept (%ld)", size_of(part));
    long before = net.sent;
    net.cut_after = -1;
    CHECK(update_fetch(at("card"), FEED, &r, &ops) == FETCH_DONE, "resume");
    CHECK(same_as(bin, &good) && !there(part) && !there(note), "resume: whole");
    CHECK(net.sent - before == (long)(good.n - FETCH_PIECE), "resume: from where it stopped (%ld)", net.sent - before);

    /* a part of another release is thrown away and begun again */
    fresh_card();
    Blob other = update_file("0.9.0-beta.3", "hiby", 0, big);
    OasisOnlineRelease r3 = release_of(&other, "0.9.0-beta.3", "Oasis-Core-Firmware-0.9.0-beta.3-hiby.bin");
    net_reset(&other, "https://updates.example/firmware/Oasis-Core-Firmware-0.9.0-beta.3-hiby.bin");
    net.cut_after = (long)FETCH_PIECE * 2;
    CHECK(update_fetch(at("card"), FEED, &r3, &ops) == FETCH_FAILED && there(part), "otherRelease: a part of beta.3");
    net_reset(&good, FILE_URL);
    CHECK(update_fetch(at("card"), FEED, &r, &ops) == FETCH_DONE && same_as(bin, &good), "otherRelease: beta.2 instead");
    CHECK(net.sent == (long)good.n, "otherRelease: begun from nothing (%ld)", net.sent);

    /* a new release replaces the file that was there */
    net_reset(&other, "https://updates.example/firmware/Oasis-Core-Firmware-0.9.0-beta.3-hiby.bin");
    CHECK(update_fetch(at("card"), FEED, &r3, &ops) == FETCH_DONE && same_as(bin, &other), "a newer release in its place");

    /* Whole, but not what this player takes: nothing kept. */
    struct {
        const char *what;
        Blob b;
        const char *version;
        bool feed_sha_wrong, feed_size_short;
    } bad[] = {
        {"wrongSha", good, "0.9.0-beta.2", true, false},
        {"wrongSize", good, "0.9.0-beta.2", false, true},
        {"badSignature", update_file("0.9.0-beta.2", "hiby", 1, 5000), "0.9.0-beta.2", false, false},
        {"otherProgram", update_file("0.9.0-beta.2", "m1plus", 0, 5000), "0.9.0-beta.2", false, false},
        {"older", update_file("0.8.0", "hiby", 0, 5000), "0.8.0", false, false},
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        fresh_card();
        OasisOnlineRelease rb = release_of(&bad[i].b, bad[i].version, NAME);
        if (bad[i].feed_sha_wrong)
            rb.sha256[0] = rb.sha256[0] == '0' ? '1' : '0';
        if (bad[i].feed_size_short)
            rb.size -= 10;
        net_reset(&bad[i].b, FILE_URL);
        int said = update_fetch(at("card"), FEED, &rb, &ops);
        CHECK(said == FETCH_BAD_FILE && !there(bin) && !there(part) && !there(note), "%s: %d", bad[i].what, said);
        if (i >= 2)
            free(bad[i].b.data);
    }
    free(other.data);

    /* noRoom: one byte short of what is to come and the spare */
    fresh_card();
    net_reset(&good, FILE_URL);
    net.room = good.n + FETCH_SPARE - 1;
    CHECK(update_fetch(at("card"), FEED, &r, &ops) == FETCH_NO_ROOM && !there(part) && !there(note) && net.asked == 0, "noRoom");
    net.room = good.n + FETCH_SPARE;
    CHECK(update_fetch(at("card"), FEED, &r, &ops) == FETCH_DONE, "room enough");

    /* stopped: the part kept */
    fresh_card();
    net_reset(&good, FILE_URL);
    net.stop_after = 2;
    CHECK(update_fetch(at("card"), FEED, &r, &ops) == FETCH_STOPPED && there(part) && !there(bin), "stopped");
    CHECK(size_of(part) == (long)(2 * FETCH_PIECE), "stopped: two pieces kept (%ld)", size_of(part));

    /* the service answering wrongly */
    int statuses[] = {404, 500, 403};
    for (size_t i = 0; i < 3; i++) {
        fresh_card();
        net_reset(&good, FILE_URL);
        net.status = statuses[i];
        CHECK(update_fetch(at("card"), FEED, &r, &ops) == FETCH_FAILED && !there(bin), "status %d", statuses[i]);
    }
    fresh_card();
    net_reset(&good, "https://updates.example/elsewhere.bin");
    CHECK(update_fetch(at("card"), FEED, &r, &ops) == FETCH_FAILED && !there(bin), "status404 for another name");

    /* ignoresRange: a 200 with the whole file is taken */
    fresh_card();
    net_reset(&good, FILE_URL);
    net.ignores_range = true;
    CHECK(update_fetch(at("card"), FEED, &r, &ops) == FETCH_DONE && same_as(bin, &good), "ignoresRange");
    CHECK(net.asked == 1, "ignoresRange: once (%ld)", net.asked);

    /* relative: beside the feed, with the code it carries */
    fresh_card();
    net_reset(&good, "https://updates.example/a/made-up-code-0123456789/firmware/" NAME);
    CHECK(update_fetch(at("card"), "https://updates.example/a/made-up-code-0123456789/firmware/stable.json", &r, &ops) == FETCH_DONE,
          "relative: %s", net.last_url);
    fresh_card();
    net_reset(&good, "http://127.0.0.1:8790/firmware/" NAME);
    CHECK(update_fetch(at("card"), "http://127.0.0.1:8790/firmware/stable.json?x=1", &r, &ops) == FETCH_DONE,
          "relative, a query dropped: %s", net.last_url);

    /* forget: the download and any part */
    net_reset(&good, FILE_URL);
    net.cut_after = (long)FETCH_PIECE;
    update_fetch(at("card"), FEED, &r3, &ops);
    update_fetch_forget(at("card"));
    CHECK(!there(bin) && !there(part) && !there(note), "forget");

    /* noCard: the card's folder can't be made */
    fresh_card();
    char command[600];
    snprintf(command, sizeof(command), "touch '%s/card/.oasis'", dir);
    if (system(command))
        exit(2);
    net_reset(&good, FILE_URL);
    CHECK(update_fetch(at("card"), FEED, &r, &ops) == FETCH_NO_CARD, "noCard");
    CHECK(update_fetch(at("no-such-card"), FEED, &r, &ops) == FETCH_NO_CARD, "no card at all");
    free(good.data);
    free(net.counted);
    net.counted = NULL;
}

static void masked(void) {
    struct {
        const char *in, *out;
    } forms[] = {
        {"https://updates.hifioasis.com/firmware/stable.json", "https://updates.hifioasis.com/firmware/stable.json"},
        {"https://updates.hifioasis.com/a/made-up-code-0123456789/firmware/stable.json", "https://updates.hifioasis.com/a/…/firmware/stable.json"},
        {"https://updates.hifioasis.com/a/made-up-code-0123456789", "https://updates.hifioasis.com/a/…"},
        {"https://updates.hifioasis.com/a/made-up-code-0123456789/", "https://updates.hifioasis.com/a/…/"},
        {"https://me:secret@updates.example/firmware/stable.json", "https://…@updates.example/firmware/stable.json"},
        {"https://me:secret@updates.example/a/code-0123456789abcdef/x", "https://…@updates.example/a/…/x"},
        {"http://127.0.0.1:8790/x/a/b/a/code-0123456789abcdef/firmware/stable.json", "http://127.0.0.1:8790/x/a/…/a/…/firmware/stable.json"},
        {"https://updates.example/firmware/stable.json?code=made-up-code-0123456789", "https://updates.example/firmware/stable.json?…"},
    };
    for (size_t i = 0; i < sizeof(forms) / sizeof(forms[0]); i++) {
        char out[400];
        update_mask_address(forms[i].in, out, sizeof(out));
        CHECK(!strcmp(out, forms[i].out), "masked %zu: %s", i, out);
    }
    char small[12];
    update_mask_address("https://updates.hifioasis.com/a/made-up-code-0123456789/firmware/stable.json", small, sizeof(small));
    CHECK(!strstr(small, "made"), "masked into a small buffer: %s", small);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: update-fetch-test DIR\n");
        return 2;
    }
    dir = argv[1];
    setvbuf(stdout, NULL, _IOLBF, 0);
    mkdir(dir, 0755);
    for (int k = 0; k < 2; k++) {
        unsigned char seed[32];
        for (int i = 0; i < 32; i++)
            seed[i] = (unsigned char)(i * 5 + k * 77 + 1);
        crypto_ed25519_key_pair(secret[k], public_key[k], seed);
    }
    oasis_update_test_keys[0].name = "test";
    memcpy(oasis_update_test_keys[0].key, public_key[0], 32);
    oasis_update_test_key_count = 1;
    setenv("OASIS_UPDATE_TEST_VERSION", "0.9.0-beta.1", 1);
    setenv("OASIS_UPDATE_TEST_PROGRAM", "hiby", 1);
    setenv("OASIS_UPDATE_TEST_HOME", at("home"), 1);
    mkdir(at("home"), 0755);
    cases();
    masked();
    printf("update-fetch-test: %d of %d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
