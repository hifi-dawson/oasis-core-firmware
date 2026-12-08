/* update_feed.c on the PC (D336, docs/FIRMWARE-UPDATES-ONLINE.md Task 1): the firmware's feed as the player reads it.
 * Feeds are written here and signed by Monocypher with the test's own key, which only this build trusts
 * (OASIS_UPDATE_TEST), and, where the tools' folder is given, made by tools/firmware_feed.py --trial itself, so that what
 * the PC makes is what a player takes.
 *
 *   cc -std=gnu11 -DOASIS_UPDATE_TEST -I src -I vendor/monocypher tools/update-feed-test.c src/update_feed.c \
 *      src/ws_json.c vendor/monocypher/monocypher.c vendor/monocypher/monocypher-ed25519.c -o /tmp/update-feed-test
 *   /tmp/update-feed-test DIR [tools]
 */
#include "update_feed.h"
#include "update_keys.h"
#include "monocypher.h"
#include "monocypher-ed25519.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

OasisUpdateKey oasis_update_test_keys[2];
int oasis_update_test_key_count;

static int failures, checks;
static unsigned char secret[2][64], public_key[2][32]; /* the test's key, and one no build here trusts */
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
/* The .sig beside a feed, as firmware_feed.py writes it: base64 and a line's end. */
static void sign(const char *feed, int key, char *sig) {
    unsigned char s[64];
    crypto_ed25519_sign(s, secret[key], (const unsigned char *)feed, strlen(feed));
    base64(s, 64, sig);
    strcat(sig, "\n");
}

/* A release's text: version, build, then its files as "program" or "program:kind", and "withdrawn" if it is. */
static char *release(const char *version, unsigned long long build, const char *programs, bool withdrawn) {
    static char out[8][2000];
    static int next;
    char *r = out[next++ % 8], files[1400] = "", list[200];
    snprintf(list, sizeof(list), "%s", programs);
    for (char *p = strtok(list, ","); p; p = strtok(NULL, ",")) {
        char program[40], kind[40] = "firmware", *colon = strchr(p, ':');
        snprintf(program, sizeof(program), "%.*s", colon ? (int)(colon - p) : (int)strlen(p), p);
        if (colon)
            snprintf(kind, sizeof(kind), "%s", colon + 1);
        size_t at = strlen(files);
        snprintf(files + at, sizeof(files) - at,
                 "%s{\"arch\": \"%s\", \"kind\": \"%s\", \"name\": \"Oasis-Core-Firmware-%s-%s.bin\", \"size\": 4104508, "
                 "\"sha256\": \"%064llx\"}",
                 at ? ", " : "", program, kind, version, program, build);
    }
    snprintf(r, 2000, "{\"version\": \"%s\", \"build\": %llu, \"date\": \"2026-12-10T15:00:00Z\", \"notes\": \"Fixes for %s.\", "
             "\"files\": [%s]%s}", version, build, version, files, withdrawn ? ", \"withdrawn\": true" : "");
    return r;
}
static char *feed_of(const char *app, int count, ...) {
    static char out[4][20000];
    static int next;
    char *f = out[next++ % 4];
    int n = snprintf(f, 20000, "{\n \"schema\": 1,\n \"app\": \"%s\",\n \"channel\": \"stable\",\n \"releases\": [", app);
    va_list ap;
    va_start(ap, count);
    for (int i = 0; i < count; i++)
        n += snprintf(f + n, (size_t)(20000 - n), "%s%s", i ? ", " : "", va_arg(ap, const char *));
    va_end(ap);
    snprintf(f + n, (size_t)(20000 - n), "]\n}\n");
    return f;
}
#define APP "com.hifioasis.firmware"

/* The feed judged with the test's key, running `running` as `program`. */
static int judge(const char *feed, int key, const char *running, const char *program, unsigned long long *seen,
                 OasisOnlineRelease *r) {
    char sig[200];
    sign(feed, key, sig);
    setenv("OASIS_UPDATE_TEST_VERSION", running, 1);
    setenv("OASIS_UPDATE_TEST_PROGRAM", program, 1);
    memset(r, 0, sizeof(*r));
    return update_feed_judge(feed, strlen(feed), sig, strlen(sig), seen, r);
}

static void cases(void) {
    OasisOnlineRelease r;
    unsigned long long seen = 0;
    const char *two = feed_of(APP, 2, release("0.9.0-beta.2", 202612101500ULL, "hiby,m1plus,f28", false),
                              release("0.9.0-beta.1", 202612031500ULL, "hiby,m1plus,f28", false));

    /* newer: the newest release with a file for this program, newer than this version */
    CHECK(judge(two, 0, "0.9.0-beta.1", "hiby", &seen, &r) == FEED_NEWER, "newer");
    CHECK(!strcmp(r.version, "0.9.0-beta.2") && !strcmp(r.name, "Oasis-Core-Firmware-0.9.0-beta.2-hiby.bin") &&
              r.size == 4104508 && r.build == 202612101500ULL && strlen(r.sha256) == 64 && !strcmp(r.notes, "Fixes for 0.9.0-beta.2."),
          "newer: what it says (%s %s %lu %llu)", r.version, r.name, r.size, r.build);
    CHECK(seen == 202612101500ULL, "newer: the build seen is the feed's newest (%llu)", seen);

    /* nothing: this version is the newest; a development build level with it isn't offered it again */
    seen = 0;
    CHECK(judge(two, 0, "0.9.0-beta.2", "hiby", &seen, &r) == FEED_NOTHING, "nothing");
    CHECK(seen == 202612101500ULL, "nothing: a good feed still raises the build seen");
    CHECK(judge(two, 0, "0.9.0-beta.2+development", "hiby", &seen, &r) == FEED_NOTHING, "levelDevelopment");
    CHECK(judge(two, 0, "0.9.0-beta.1+development", "hiby", &seen, &r) == FEED_NEWER, "a development build behind is offered");
    CHECK(judge(two, 0, "0.9.0", "hiby", &seen, &r) == FEED_NOTHING, "older: the feed's newest is older than this");

    /* withdrawn: never chosen; the one below it decides */
    const char *withdrawn = feed_of(APP, 2, release("0.9.0-beta.3", 202612111500ULL, "hiby", true),
                                    release("0.9.0-beta.2", 202612101500ULL, "hiby", false));
    seen = 0;
    CHECK(judge(withdrawn, 0, "0.9.0-beta.2", "hiby", &seen, &r) == FEED_NOTHING, "withdrawn: nothing newer");
    CHECK(seen == 202612111500ULL, "withdrawn: the withdrawn release's build still counts as seen");
    CHECK(judge(withdrawn, 0, "0.9.0-beta.1", "hiby", &seen, &r) == FEED_NEWER && !strcmp(r.version, "0.9.0-beta.2"),
          "withdrawn: the one below it is offered");

    /* otherProgram: a release with no file for this program offers nothing, and an older one with one may */
    const char *m1 = feed_of(APP, 2, release("0.9.0-beta.3", 202612111500ULL, "m1plus", false),
                             release("0.9.0-beta.2", 202612101500ULL, "hiby,m1plus", false));
    seen = 0;
    CHECK(judge(m1, 0, "0.9.0-beta.2", "hiby", &seen, &r) == FEED_NOTHING, "otherProgram");
    CHECK(judge(m1, 0, "0.9.0-beta.1", "hiby", &seen, &r) == FEED_NEWER && !strcmp(r.version, "0.9.0-beta.2"),
          "otherProgram: the newest with a file for this one");
    const char *kind = feed_of(APP, 1, release("0.9.0-beta.3", 202612111500ULL, "hiby:image", false));
    seen = 0;
    CHECK(judge(kind, 0, "0.9.0-beta.2", "hiby", &seen, &r) == FEED_NOTHING, "a file of another kind is not taken");

    /* The order of the releases doesn't matter: the newest version wins. */
    const char *shuffled = feed_of(APP, 2, release("0.9.0-beta.1", 202612031500ULL, "hiby", false),
                                   release("0.9.0-beta.2", 202612101500ULL, "hiby", false));
    seen = 0;
    CHECK(judge(shuffled, 0, "0.9.0-beta.0", "hiby", &seen, &r) == FEED_NEWER && !strcmp(r.version, "0.9.0-beta.2"), "order");

    /* unsigned, changed, another key */
    seen = 0;
    setenv("OASIS_UPDATE_TEST_VERSION", "0.9.0-beta.1", 1);
    CHECK(update_feed_judge(two, strlen(two), "", 0, &seen, &r) == FEED_UNSIGNED && seen == 0, "unsigned");
    {
        char sig[200], changed[20000];
        sign(two, 0, sig);
        snprintf(changed, sizeof(changed), "%s", two);
        changed[strlen(changed) / 2] ^= 1;
        CHECK(update_feed_judge(changed, strlen(changed), sig, strlen(sig), &seen, &r) == FEED_UNSIGNED && seen == 0, "changed");
        CHECK(update_feed_judge(two, strlen(two) - 1, sig, strlen(sig), &seen, &r) == FEED_UNSIGNED, "a byte short");
        sig[10] = sig[10] == 'A' ? 'B' : 'A';
        CHECK(update_feed_judge(two, strlen(two), sig, strlen(sig), &seen, &r) == FEED_UNSIGNED, "a signature changed");
        CHECK(update_feed_judge(two, strlen(two), "not base64 at all!", 18, &seen, &r) == FEED_UNSIGNED, "a signature that isn't one");
    }
    CHECK(judge(two, 1, "0.9.0-beta.1", "hiby", &seen, &r) == FEED_UNSIGNED && seen == 0, "otherKey");

    /* otherApp */
    CHECK(judge(feed_of("com.hifioasis.launcher", 1, release("0.9.0-beta.2", 202612101500ULL, "hiby", false)), 0,
                "0.9.0-beta.1", "hiby", &seen, &r) == FEED_OTHER_APP && seen == 0, "otherApp");

    /* rollback: an older signed feed after a newer one is nothing new, and the build seen stays */
    seen = 202612111500ULL;
    CHECK(judge(two, 0, "0.9.0-beta.1", "hiby", &seen, &r) == FEED_ROLLED_BACK && seen == 202612111500ULL, "rollback");
    seen = 202612101500ULL;
    CHECK(judge(two, 0, "0.9.0-beta.1", "hiby", &seen, &r) == FEED_NEWER, "the same feed again is not a roll back");

    /* notJson, huge, and fields Windows' reader refuses */
    seen = 0;
    CHECK(judge("this is not a feed\n", 0, "0.9.0-beta.1", "hiby", &seen, &r) == FEED_UNREADABLE, "notJson");
    {
        static char huge[FEED_LONGEST + 100];
        memset(huge, ' ', sizeof(huge) - 1);
        huge[sizeof(huge) - 1] = 0;
        memcpy(huge, two, strlen(two));
        CHECK(judge(huge, 0, "0.9.0-beta.1", "hiby", &seen, &r) == FEED_UNREADABLE, "huge");
    }
    const char *bad[] = {
        "{\"schema\": 2, \"app\": \"" APP "\", \"channel\": \"stable\", \"releases\": []}",
        "{\"schema\": 1, \"app\": \"" APP "\", \"releases\": []}",
        "{\"schema\": 1, \"app\": \"" APP "\", \"channel\": \"stable\"}",
        "{\"schema\": 1, \"app\": \"" APP "\", \"channel\": \"stable\", \"releases\": [{\"build\": 1, \"files\": []}]}",
        "{\"schema\": 1, \"app\": \"" APP "\", \"channel\": \"stable\", \"releases\": [{\"version\": \"0.9.0\", \"build\": 0, \"files\": "
        "[{\"arch\": \"hiby\", \"kind\": \"firmware\", \"name\": \"a.bin\", \"size\": 1, \"sha256\": "
        "\"0000000000000000000000000000000000000000000000000000000000000000\"}]}]}",
        "{\"schema\": 1, \"app\": \"" APP "\", \"channel\": \"stable\", \"releases\": [{\"version\": \"0.9.0\", \"build\": 1, \"files\": []}]}",
        "{\"schema\": 1, \"app\": \"" APP "\", \"channel\": \"stable\", \"releases\": [{\"version\": \"0.9.0\", \"build\": 1, \"files\": "
        "[{\"arch\": \"hiby\", \"kind\": \"firmware\", \"name\": \"../x.bin\", \"size\": 1, \"sha256\": "
        "\"0000000000000000000000000000000000000000000000000000000000000000\"}]}]}",
        "{\"schema\": 1, \"app\": \"" APP "\", \"channel\": \"stable\", \"releases\": [{\"version\": \"0.9.0\", \"build\": 1, \"files\": "
        "[{\"arch\": \"hiby\", \"kind\": \"firmware\", \"name\": \"a/b.bin\", \"size\": 1, \"sha256\": "
        "\"0000000000000000000000000000000000000000000000000000000000000000\"}]}]}",
        "{\"schema\": 1, \"app\": \"" APP "\", \"channel\": \"stable\", \"releases\": [{\"version\": \"0.9.0\", \"build\": 1, \"files\": "
        "[{\"arch\": \"hiby\", \"kind\": \"firmware\", \"name\": \"a.bin\", \"size\": 0, \"sha256\": "
        "\"0000000000000000000000000000000000000000000000000000000000000000\"}]}]}",
        "{\"schema\": 1, \"app\": \"" APP "\", \"channel\": \"stable\", \"releases\": [{\"version\": \"0.9.0\", \"build\": 1, \"files\": "
        "[{\"arch\": \"hiby\", \"kind\": \"firmware\", \"name\": \"a.bin\", \"size\": 1, \"sha256\": \"00\"}]}]}",
        "{\"schema\": 1, \"app\": \"" APP "\", \"channel\": \"stable\", \"releases\": [{\"version\": \"0.9.0\", \"build\": 1.5, \"files\": "
        "[{\"arch\": \"hiby\", \"kind\": \"firmware\", \"name\": \"a.bin\", \"size\": 1, \"sha256\": "
        "\"0000000000000000000000000000000000000000000000000000000000000000\"}]}]}",
        "[1, 2, 3]",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        seen = 0;
        CHECK(judge(bad[i], 0, "0.9.0-beta.1", "hiby", &seen, &r) == FEED_UNREADABLE && seen == 0, "unreadable %zu", i);
    }

    /* A version the player can't read in a release is passed over, not taken. */
    seen = 0;
    CHECK(judge(feed_of(APP, 1, release("tomorrow", 202612101500ULL, "hiby", false)), 0, "0.9.0-beta.1", "hiby", &seen, &r) ==
              FEED_NOTHING, "a version it can't read");

    /* Notes are cut at 400 bytes, at a character's end. */
    {
        char notes[1200] = "", text[3000];
        for (int i = 0; i < 300; i++)
            strcat(notes, "\xc3\xa9"); /* é, two bytes each */
        snprintf(text, sizeof(text), "{\"schema\": 1, \"app\": \"" APP "\", \"channel\": \"stable\", \"releases\": [{\"version\": "
                 "\"0.9.0\", \"build\": 1, \"notes\": \"%s\", \"files\": [{\"arch\": \"hiby\", \"kind\": \"firmware\", \"name\": "
                 "\"a.bin\", \"size\": 1, \"sha256\": \"%064d\"}]}]}", notes, 0);
        seen = 0;
        CHECK(judge(text, 0, "0.9.0-beta.1", "hiby", &seen, &r) == FEED_NEWER && strlen(r.notes) == 400 &&
                  (unsigned char)r.notes[399] == 0xa9, "notes cut (%zu)", strlen(r.notes));
    }
}

/* What tools/firmware_feed.py --trial makes, the player takes (the beta channel, which takes a beta version on any
 * main; the player reads no channel): the test's key put where the tool looks for the
 * development key, a program made into an update file by update_file.py, a feed made in a git repository of its own. */
static void made_by_the_tool(const char *dir, const char *tools) {
    char command[3000], seed64[64], header[400], feed[FEED_LONGEST + 1], sig[300];
    base64(secret[0], 32, seed64);
    snprintf(header, sizeof(header), "%s/keys.h", dir);
    FILE *h = fopen(header, "w");
    fprintf(h, "static const OasisUpdateKey OASIS_UPDATE_KEYS[] = {\n    {\"development\", {");
    for (int i = 0; i < 32; i++)
        fprintf(h, "%s0x%02x", i ? ", " : "", public_key[0][i]);
    fprintf(h, "}},\n};\n");
    fclose(h);
    snprintf(command, sizeof(command),
             "set -e; cd '%s'; printf '%%s' '%s' > dev.private; mkdir -p repo out;"
             "printf '#!/bin/sh\\nexit 0\\nOASIS-PROGRAM-ID version=0.9.0-beta.2+development program=hiby\\0' > repo/oasis-ui;"
             "cd repo; git init -q; git -c user.name=t -c user.email=t@t commit -q --allow-empty -m t;"
             "python3 '%s/update_file.py' make oasis-ui ../hiby.bin --key ../dev.private > ../tool.log 2>&1;"
             "OASIS_UPDATE_KEYS_H='%s' python3 '%s/firmware_feed.py' make --channel beta --out ../out --key ../dev.private "
             "--trial ../hiby.bin >> ../tool.log 2>&1",
             dir, seed64, tools, header, tools);
    if (system(command)) {
        printf("FAIL  the tool would not make a feed: see %s/tool.log\n", dir);
        failures++;
        return;
    }
    char path[400];
    snprintf(path, sizeof(path), "%s/out/beta.json", dir);
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(feed, 1, FEED_LONGEST, f) : 0;
    if (f)
        fclose(f);
    feed[n] = 0;
    snprintf(path, sizeof(path), "%s/out/beta.json.sig", dir);
    f = fopen(path, "rb");
    size_t s = f ? fread(sig, 1, sizeof(sig) - 1, f) : 0;
    if (f)
        fclose(f);
    sig[s] = 0;
    OasisOnlineRelease r;
    unsigned long long seen = 0;
    setenv("OASIS_UPDATE_TEST_VERSION", "0.9.0-beta.1", 1);
    setenv("OASIS_UPDATE_TEST_PROGRAM", "hiby", 1);
    int said = update_feed_judge(feed, n, sig, s, &seen, &r);
    CHECK(said == FEED_NEWER && !strcmp(r.version, "0.9.0-beta.2+development") &&
              !strcmp(r.name, "Oasis-Core-Firmware-Beta-0.9.0-beta.2-development-hiby.bin"),
          "the tool's feed: %d %s %s", said, r.version, r.name);
    struct stat st;
    snprintf(path, sizeof(path), "%s/out/%s", dir, r.name);
    CHECK(!stat(path, &st) && (unsigned long)st.st_size == r.size, "the tool's feed names its file and its size");
    setenv("OASIS_UPDATE_TEST_PROGRAM", "m1plus", 1);
    seen = 0;
    CHECK(update_feed_judge(feed, n, sig, s, &seen, &r) == FEED_NOTHING, "the tool's feed has nothing for the M1 Plus");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: update-feed-test DIR [tools]\n");
        return 2;
    }
    mkdir(argv[1], 0755);
    for (int k = 0; k < 2; k++) {
        unsigned char seed[32];
        for (int i = 0; i < 32; i++)
            seed[i] = (unsigned char)(i * 7 + k * 101 + 3);
        crypto_ed25519_key_pair(secret[k], public_key[k], seed); /* the seed is wiped: secret's first half is it */
    }
    oasis_update_test_keys[0].name = "test";
    memcpy(oasis_update_test_keys[0].key, public_key[0], 32);
    oasis_update_test_key_count = 1;
    cases();
    if (argc > 2)
        made_by_the_tool(argv[1], argv[2]);
    printf("update-feed-test: %d of %d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
