/* update.c on the PC (D107, D315): the update file's form, its signature, and what Software update installs and
 * refuses, in a folder of the test's standing in for the player's own storage and its card. The programs are shell
 * scripts that answer --abi-check as Oasis does and carry the line tools/update_file.py reads. Files are signed here by
 * Monocypher and, where the tool's path is given, by tools/update_file.py, which signs through OpenSSL, so that what
 * the PC makes is what a player checks. The key is the test's own, trusted only by this build of update.c
 * (OASIS_UPDATE_TEST); no player's build trusts it.
 *
 *   cc -std=gnu11 -DOASIS_SONIX -DOASIS_UPDATE_TEST -I src -I vendor/monocypher tools/update-test.c src/update.c \
 *      vendor/monocypher/monocypher.c vendor/monocypher/monocypher-ed25519.c \
 *      -Wl,--wrap=fread,--wrap=open,--wrap=write,--wrap=fsync,--wrap=close,--wrap=rename -o /tmp/update-test
 *   /tmp/update-test DIR [tools/update_file.py]
 */
#include "update.h"
#include "update_keys.h"
#include "version.h"
#include "monocypher.h"
#include "monocypher-ed25519.h"
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

OasisUpdateKey oasis_update_test_keys[2];
int oasis_update_test_key_count;

/* A card that stops answering as it is read (-Wl,--wrap=fread). */
size_t __real_fread(void *to, size_t size, size_t n, FILE *f);
size_t __wrap_fread(void *to, size_t size, size_t n, FILE *f);
static bool reads_fail;
size_t __wrap_fread(void *to, size_t size, size_t n, FILE *f) {
    return reads_fail ? 0 : __real_fread(to, size, n, f);
}

/* Storage that fails at one step of one file (D479): `fault_call` on `fault_path`, or on that with ".new" after it, a
 * rename by where it goes and only the first. A write can also stop short, as it does when space runs out in the middle. */
int __real_open(const char *path, int flags, ...);
int __wrap_open(const char *path, int flags, ...);
ssize_t __real_write(int fd, const void *data, size_t n);
ssize_t __wrap_write(int fd, const void *data, size_t n);
int __real_fsync(int fd);
int __wrap_fsync(int fd);
int __real_close(int fd);
int __wrap_close(int fd);
int __real_rename(const char *from, const char *to);
int __wrap_rename(const char *from, const char *to);
static const char *fault_call, *fault_path;
static int faults;
static bool fails(const char *call, const char *path) {
    if (!fault_call || strcmp(call, fault_call) || (faults && !strcmp(call, "rename")))
        return false;
    const char *found = strstr(path, fault_path);
    if (!found || (found[strlen(fault_path)] && strcmp(found + strlen(fault_path), ".new")))
        return false;
    faults++;
    errno = !strcmp(call, "open") || !strcmp(call, "write") ? ENOSPC : EIO;
    return true;
}
static const char *path_of(int fd) {
    static char path[400];
    char link[40];
    snprintf(link, sizeof(link), "/proc/self/fd/%d", fd);
    ssize_t n = fault_call ? readlink(link, path, sizeof(path) - 1) : 0;
    path[n > 0 ? n : 0] = 0;
    return path;
}
int __wrap_open(const char *path, int flags, ...) {
    va_list ap;
    va_start(ap, flags);
    int mode = flags & O_CREAT ? va_arg(ap, int) : 0;
    va_end(ap);
    return (flags & O_CREAT) && fails("open", path) ? -1 : __real_open(path, flags, mode);
}
ssize_t __wrap_write(int fd, const void *data, size_t n) {
    if (fails("write", path_of(fd)))
        return -1;
    return fails("short write", path_of(fd)) ? __real_write(fd, data, n / 2) : __real_write(fd, data, n);
}
int __wrap_fsync(int fd) { return fails("fsync", path_of(fd)) ? -1 : __real_fsync(fd); }
int __wrap_close(int fd) {
    bool failed = fails("close", path_of(fd));
    int rc = __real_close(fd);
    if (failed)
        errno = EIO;
    return failed ? -1 : rc;
}
int __wrap_rename(const char *from, const char *to) { return fails("rename", to) ? -1 : __real_rename(from, to); }

static const char *dir, *tool;
static int failures, checks;
static unsigned char secret[2][64]; /* the test's key, and one no build trusts */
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
static void run(const char *fmt, ...) {
    char command[1200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(command, sizeof(command), fmt, ap);
    va_end(ap);
    if (system(command))
        printf("note: '%s' did not succeed\n", command);
}
static void put(const char *path, const void *data, size_t n, int mode) {
    int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, mode);
    if (fd < 0 || write(fd, data, n) != (ssize_t)n) {
        printf("cannot write %s: %s\n", path, strerror(errno));
        exit(2);
    }
    close(fd);
}
static unsigned char *get(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return *n = 0, NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *data = malloc((size_t)size + 1);
    *n = fread(data, 1, (size_t)size, f);
    fclose(f);
    return data;
}
static bool same_file(const char *a, const char *b) {
    size_t m, n;
    unsigned char *x = get(a, &m), *y = get(b, &n);
    bool same = x && y && m == n && !memcmp(x, y, m);
    free(x);
    free(y);
    return same;
}
static void base64(const unsigned char *in, size_t n, char *out) {
    static const char B[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = (unsigned)in[i] << 16 | (i + 1 < n ? (unsigned)in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        out[o++] = B[v >> 18 & 63];
        out[o++] = B[v >> 12 & 63];
        out[o++] = i + 1 < n ? B[v >> 6 & 63] : '=';
        out[o++] = i + 2 < n ? B[v & 63] : '=';
    }
    out[o] = 0;
}
static bool there(const char *path) {
    return !access(path, F_OK);
}
static void sha_of(const char *path, char out[65]) {
    char command[500];
    snprintf(command, sizeof(command), "sha256sum '%s'", path);
    FILE *p = popen(command, "r");
    out[0] = 0;
    if (!p || !fgets(out, 65, p))
        out[0] = 0;
    if (p)
        pclose(p);
}

/* A program: a script that answers --abi-check as Oasis does (main.c), with the line update_file.py reads after its
 * end, and `extra` bytes after that, so it can be as large as Oasis is. `says` is the program it answers to. */
typedef struct {
    unsigned char *data;
    size_t size;
} Program;
static Program program(const char *version, const char *which, const char *says, int build, size_t extra) {
    char head[600];
    int n = snprintf(head, sizeof(head),
                     "#!/bin/sh\n# build %d\n[ \"$1\" = --abi-check ] && echo \"OASIS_ABI_OK no_hardware_access version=%s program=%s\"\n"
                     "exit 0\nOASIS-PROGRAM-ID version=%s program=%s",
                     build, version, says, version, which);
    Program p = {malloc((size_t)n + 1 + extra), (size_t)n + 1 + extra};
    memcpy(p.data, head, (size_t)n + 1); /* its nul too */
    for (size_t i = 0; i < extra; i++)
        p.data[n + 1 + i] = (unsigned char)(i * 2654435761u >> 13);
    return p;
}
static void program_file(const char *path, Program p) {
    put(path, p.data, p.size, 0755);
}
enum { PLAIN = 0, TAMPER_PROGRAM = 1, TAMPER_VERSION = 2, LINE_AFTER = 4, CUT_SHORT = 8, NO_SIGNATURE = 16, SAYS_NOTHING = 32 };
/* oasis-update.bin as update_file.py makes it, signed here with key `key`, then spoiled as `how` says. */
static void update_file(const char *path, Program p, const char *version, const char *which, int key, int how) {
    put(at("program.tmp"), p.data, p.size, 0644);
    char sha[65];
    sha_of(at("program.tmp"), sha);
    char head[600];
    int n = snprintf(head, sizeof(head), "OASIS-UPDATE 1\nsize=%zu\nsha256=%s\n", p.size, sha);
    if (!(how & SAYS_NOTHING))
        n += snprintf(head + n, sizeof(head) - (size_t)n, "version=%s\nprogram=%s\n", version, which);
    size_t signed_n = (size_t)n;
    unsigned char *message = malloc(signed_n + p.size), sig[64];
    memcpy(message, head, signed_n);
    memcpy(message + signed_n, p.data, p.size);
    crypto_ed25519_sign(sig, secret[key], message, signed_n + p.size);
    free(message);
    if (!(how & NO_SIGNATURE)) {
        n += snprintf(head + n, sizeof(head) - (size_t)n, "signature=");
        for (int i = 0; i < 64; i++)
            n += snprintf(head + n, sizeof(head) - (size_t)n, "%02x", sig[i]);
        n += snprintf(head + n, sizeof(head) - (size_t)n, "\n");
    }
    if (how & LINE_AFTER)
        n += snprintf(head + n, sizeof(head) - (size_t)n, "note=after the signature\n");
    n += snprintf(head + n, sizeof(head) - (size_t)n, "\n");
    if (how & TAMPER_VERSION) { /* the same length, so only the signature can tell */
        char *v = strstr(head, "version=");
        v[strlen("version=") + strlen(version) - 1] ^= 1;
    }
    size_t total = (size_t)n + p.size;
    unsigned char *file = malloc(total);
    memcpy(file, head, (size_t)n);
    memcpy(file + n, p.data, p.size);
    if (how & TAMPER_PROGRAM)
        file[total - 1] ^= 0x40;
    put(path, file, how & CUT_SHORT ? total - 10 : total, 0644);
    free(file);
    unlink(at("program.tmp"));
}

static void env(const char *name, const char *value) {
    if (value)
        setenv(name, value, 1);
    else
        unsetenv(name);
}
/* A player of `which`, running `p` at `version`, with nothing installed beyond it and an empty card. */
static void player(const char *version, const char *which, Program p) {
    run("rm -rf '%s/home' '%s/card' '%s/m1' '%s/tmp' && mkdir -p '%s/home' '%s/card'", dir, dir, dir, dir, dir, dir);
    program_file(at("home/oasis-ui"), p);
    env("OASIS_UPDATE_TEST_HOME", at("home"));
    env("OASIS_UPDATE_TEST_VERSION", version);
    env("OASIS_UPDATE_TEST_PROGRAM", which);
    env("OASIS_IMAGE_DIR", at("no-image"));
    env("OASIS_PROGRAM_HOME", NULL);
    env("OASIS_RUN_DIR", NULL);
    env("OASIS_RESTART_MARK", NULL);
    env("OASIS_RUNNING_SHA", NULL);
}
static int look(OasisUpdateState *u) {
    update_look(at("card"), u);
    return u->state;
}
static const char *install(void) {
    static char why[80];
    why[0] = 0;
    return update_install(at("card"), why, sizeof(why)) ? "" : why;
}
static void build_of(const char *path, char out[12]) {
    char sha[65];
    sha_of(path, sha);
    snprintf(out, 12, "%.8s", sha);
}

static void rfc8032(void) { /* Monocypher against RFC 8032's first three, as the PC's OpenSSL gives them too */
    static const char *V[][4] = {
        {"9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
         "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"},
        {"4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb", "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
         "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"},
        {"c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7", "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
         "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a"},
    };
    for (int v = 0; v < 3; v++) {
        unsigned char seed[32], sk[64], pk[32], want_pk[32], msg[8], sig[64], want_sig[64];
        size_t m = strlen(V[v][2]) / 2;
        for (int i = 0; i < 32; i++)
            sscanf(V[v][0] + 2 * i, "%2hhx", &seed[i]), sscanf(V[v][1] + 2 * i, "%2hhx", &want_pk[i]);
        for (size_t i = 0; i < m; i++)
            sscanf(V[v][2] + 2 * i, "%2hhx", &msg[i]);
        for (int i = 0; i < 64; i++)
            sscanf(V[v][3] + 2 * i, "%2hhx", &want_sig[i]);
        crypto_ed25519_key_pair(sk, pk, seed);
        crypto_ed25519_sign(sig, sk, msg, m);
        CHECK(!memcmp(pk, want_pk, 32) && !memcmp(sig, want_sig, 64) && !crypto_ed25519_check(want_sig, want_pk, msg, m),
              "RFC 8032 test %d", v + 1);
        want_sig[5] ^= 1;
        CHECK(crypto_ed25519_check(want_sig, want_pk, msg, m), "RFC 8032 test %d spoiled still passes", v + 1);
    }
}

static void versions(void) {
    static const char *ORDER[] = {"0.8.0", "0.9.0-alpha", "0.9.0-beta", "0.9.0-beta.1", "0.9.0-beta.2", "0.9.0-beta.10",
                                  "0.9.0-beta.rc", "0.9.0-rc.1", "0.9.0", "0.9.1", "0.10.0", "1.0.0-beta.1", "1.0.0", "10.0.0"};
    int n = (int)(sizeof(ORDER) / sizeof(ORDER[0]));
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) {
            OasisVersion a, b;
            CHECK(oasis_version_parse(ORDER[i], &a) && oasis_version_parse(ORDER[j], &b), "%s or %s does not parse", ORDER[i], ORDER[j]);
            int c = oasis_version_compare(&a, &b);
            CHECK((i < j && c < 0) || (i == j && c == 0) || (i > j && c > 0), "%s against %s: %d", ORDER[i], ORDER[j], c);
        }
    OasisVersion a, b;
    CHECK(oasis_version_parse("0.9.0-beta.2+development", &a) && a.development && !strcmp(a.pre, "beta.2"), "a development build");
    CHECK(oasis_version_parse("0.9.0-beta.2", &b) && !b.development && !oasis_version_compare(&a, &b), "development is level with its release");
    CHECK(oasis_version_parse("1.0.0+build.development", &a) && a.development, "development among other words");
    CHECK(oasis_version_parse("1.0.0+developments", &a) && !a.development, "a word that is not development");
    static const char *BAD[] = {"", "0.9", "0.9.0.1", "01.0.0", "1.00.0", "v1.0.0", "1.0.0-", "1.0.0+", "1.0.0-beta..1",
                                "1.0.0-beta.", "1.0.0 ", "1.0.0-beta_1", "1.0.0-be ta", "12345678901.0.0", NULL};
    for (int i = 0; BAD[i]; i++)
        CHECK(!oasis_version_parse(BAD[i], &a), "'%s' should not parse", BAD[i]);
}

static void hiby(void) {
    OasisUpdateState u;
    Program a = program("0.9.0-beta.1", "hiby", "hiby", 1, 0), b = program("0.9.0-beta.2", "hiby", "hiby", 2, 0);
    char build_a[12], build_b[12];
    player("0.9.0-beta.1", "hiby", a);
    build_of(at("home/oasis-ui"), build_a);
    CHECK(look(&u) == UPDATE_NONE && !strcmp(u.running, build_a) && !strcmp(u.this_version, "0.9.0-beta.1"), "nothing on the card");

    /* Today's files, from before D315: no signature, so not offered and not installed. */
    update_file(at("card/oasis-update.bin"), b, NULL, NULL, 0, NO_SIGNATURE | SAYS_NOTHING);
    CHECK(look(&u) == UPDATE_UNSIGNED, "an unsigned file: %d", u.state);
    CHECK(!strcmp(install(), "This update isn't signed"), "unsigned refused");
    program_file(at("a.ref"), a);
    CHECK(same_file(at("home/oasis-ui"), at("a.ref")) && !there(at("home/oasis-ui.previous")) && !there(at("home/oasis-ui.new")),
          "the unsigned file left the program as it was");

    /* Signed with the trusted key, this program, newer: offered and installed, the one before kept. */
    update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    program_file(at("b.ref"), b);
    build_of(at("b.ref"), build_b);
    CHECK(look(&u) == UPDATE_READY && !strcmp(u.version, "0.9.0-beta.2") && !strcmp(u.build, build_b), "a signed file: %d", u.state);
    CHECK(there(at("home/update-checked")), "its signature judged and noted");
    CHECK(!strcmp(install(), ""), "the signed file was refused");
    CHECK(same_file(at("home/oasis-ui"), at("b.ref")) && same_file(at("home/oasis-ui.previous"), at("a.ref")) &&
              there(at("home/update-trial")) && !there(at("home/oasis-ui.new")),
          "installed, the one before kept, on trial");
    /* D395: the one that installed it runs on, from the file now kept as the one before, and its minute comes after
     * the install: the trial is the new one's, and stays. The new one's own minute ends it. */
    env("OASIS_UPDATE_TEST_SELF", at("home/oasis-ui.previous"));
    update_proven();
    CHECK(there(at("home/update-trial")), "the old one's minute leaves the new one on trial");
    env("OASIS_UPDATE_TEST_SELF", at("home/oasis-ui"));
    update_proven();
    CHECK(!there(at("home/update-trial")), "the new one's minute ends its trial");
    char sha_b[65];
    sha_of(at("b.ref"), sha_b);
    run("printf %%s '%s' > '%s/home/update-trial'", sha_b, dir); /* back on trial, for what follows */
    env("OASIS_UPDATE_TEST_SELF", "");
    CHECK(look(&u) == UPDATE_SAME && !strcmp(u.running, build_b) && !strcmp(u.previous, build_a), "after it: the same build, %d", u.state);
    char why[80];
    CHECK(update_back(why, sizeof(why)) && same_file(at("home/oasis-ui"), at("a.ref")) && same_file(at("home/oasis-ui.previous"), at("b.ref")),
          "Go back, as it was (D112)");
    CHECK(look(&u) == UPDATE_READY && !strcmp(u.running, build_a) && !strcmp(u.previous, build_b), "after Go back the file is offered again");

    /* Changed after it was signed: the program, or the version line. Not offered, not installed. */
    static const int SPOILED[] = {TAMPER_PROGRAM, TAMPER_VERSION};
    for (int i = 0; i < 2; i++) {
        update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", "hiby", 0, SPOILED[i]);
        CHECK(look(&u) == UPDATE_BAD_SIGNATURE, "changed after signing (%d): %d", i, u.state);
        CHECK(!strcmp(install(), "This update isn't signed by Oasis") && same_file(at("home/oasis-ui"), at("a.ref")) &&
                  !there(at("home/oasis-ui.new")),
              "changed after signing (%d) was installed", i);
    }
    /* The note of a judged signature serves only the look: the file changed under it, its time put back, is still
     * offered there, and the install, which judges it again as it copies, refuses it. */
    update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY, "signed again");
    struct stat st;
    stat(at("card/oasis-update.bin"), &st);
    size_t n;
    unsigned char *file = get(at("card/oasis-update.bin"), &n);
    file[n - 1] ^= 0x40;
    put(at("card/oasis-update.bin"), file, n, 0644);
    free(file);
    struct timespec times[2] = {st.st_atim, st.st_mtim};
    utimensat(AT_FDCWD, at("card/oasis-update.bin"), times, 0);
    CHECK(look(&u) == UPDATE_READY, "the look trusts its note");
    CHECK(!strcmp(install(), "This update isn't signed by Oasis") && same_file(at("home/oasis-ui"), at("a.ref")), "the install does not");

    /* By a key no build trusts; for another program; older; a line after the signature; cut short. */
    update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", "hiby", 1, PLAIN);
    CHECK(look(&u) == UPDATE_BAD_SIGNATURE && !strcmp(install(), "This update isn't signed by Oasis"), "another key: %d", u.state);
    Program m = program("0.9.0-beta.2", "m1plus", "m1plus", 3, 0);
    update_file(at("card/oasis-update.bin"), m, "0.9.0-beta.2", "m1plus", 0, PLAIN);
    CHECK(look(&u) == UPDATE_OTHER_PROGRAM && !strcmp(install(), "This update is for another player"), "the M1 Plus's: %d", u.state);
    Program old = program("0.8.0", "hiby", "hiby", 4, 0);
    update_file(at("card/oasis-update.bin"), old, "0.8.0", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_OLDER && !strcmp(u.version, "0.8.0") && !strcmp(install(), "This update is older than this version"),
          "an older one: %d", u.state);
    update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", "hiby", 0, LINE_AFTER);
    CHECK(look(&u) == UPDATE_DAMAGED && !strcmp(install(), "The update file is damaged"), "a line after the signature: %d", u.state);
    update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", "hiby", 0, CUT_SHORT);
    CHECK(look(&u) == UPDATE_DAMAGED && !strcmp(install(), "The update file is damaged"), "cut short: %d", u.state);
    update_file(at("card/oasis-update.bin"), b, NULL, NULL, 0, SAYS_NOTHING);
    CHECK(look(&u) == UPDATE_DAMAGED, "signed, but saying neither version nor program: %d", u.state);
    /* Signed, its header saying this program, its program another's: the program's own answer is asked first. */
    Program liar = program("0.9.0-beta.2", "hiby", "m1plus", 5, 0);
    update_file(at("card/oasis-update.bin"), liar, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && !strcmp(install(), "This update isn't for this player") && same_file(at("home/oasis-ui"), at("a.ref")) &&
              !there(at("home/oasis-ui.new")),
          "a program that answers to another");
    /* The same version again, a rebuild: not older, so offered. */
    Program again = program("0.9.0-beta.1", "hiby", "hiby", 6, 0);
    update_file(at("card/oasis-update.bin"), again, "0.9.0-beta.1", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY, "the same version, another build: %d", u.state);

    /* A development build is level with its release: that release is offered on it, the one before is not. */
    player("0.9.0-beta.2+development", "hiby", a);
    update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY, "its release on a development build: %d", u.state);
    Program before = program("0.9.0-beta.1", "hiby", "hiby", 7, 0);
    update_file(at("card/oasis-update.bin"), before, "0.9.0-beta.1", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_OLDER, "the release before on a development build: %d", u.state);
    free(before.data);
    free(a.data);
    free(b.data);
    free(m.data);
    free(old.data);
    free(liar.data);
    free(again.data);
}

/* The file update_file.py makes, through OpenSSL: offered and installed here, and its own check agrees. */
static void made_on_the_pc(void) {
    if (!tool) {
        puts("note: no update_file.py given; the PC's own files not tried");
        return;
    }
    OasisUpdateState u;
    Program a = program("0.9.0-beta.1", "hiby", "hiby", 11, 0), b = program("0.9.0-beta.2", "hiby", "hiby", 12, 4 << 20);
    player("0.9.0-beta.1", "hiby", a);
    program_file(at("b.ref"), b);
    char seed64[80], pub64[80];
    base64(secret[0], 32, seed64); /* Monocypher's secret key is the seed, then the public half */
    base64(secret[0] + 32, 32, pub64);
    put(at("test-key.private"), seed64, strlen(seed64), 0600);
    char command[1200];
    snprintf(command, sizeof(command), "python3 '%s' make '%s/b.ref' '%s/card/oasis-update.bin' --key '%s/test-key.private' > '%s/tool.log' 2>&1",
             tool, dir, dir, dir, dir);
    CHECK(!system(command), "update_file.py make");
    snprintf(command, sizeof(command), "python3 '%s' check '%s/card/oasis-update.bin' --public '%s' >> '%s/tool.log' 2>&1", tool, dir, pub64, dir);
    CHECK(!system(command), "update_file.py check of its own file");
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    CHECK(look(&u) == UPDATE_READY && !strcmp(u.version, "0.9.0-beta.2"), "the PC's file: %d", u.state);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    printf("note: the signature of a %zu-byte program judged in %.0f ms on the PC\n", b.size,
           (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6);
    CHECK(!strcmp(install(), "") && same_file(at("home/oasis-ui"), at("b.ref")), "the PC's file installed");
    /* Spoiled on its way: refused here, on a player that does not run it yet, and by the tool's own check. */
    run("cp '%s/card/oasis-update.bin' '%s/pc-made.bin'", dir, dir);
    player("0.9.0-beta.1", "hiby", a);
    run("cp '%s/pc-made.bin' '%s/card/oasis-update.bin'", dir, dir);
    size_t n;
    unsigned char *file = get(at("card/oasis-update.bin"), &n);
    file[n / 2] ^= 1;
    put(at("card/oasis-update.bin"), file, n, 0644);
    free(file);
    snprintf(command, sizeof(command), "python3 '%s' check '%s/card/oasis-update.bin' --public '%s' >> '%s/tool.log' 2>&1", tool, dir, pub64, dir);
    CHECK(system(command), "update_file.py check passed a spoiled file");
    CHECK(look(&u) == UPDATE_BAD_SIGNATURE && !strcmp(install(), "This update isn't signed by Oasis"), "the spoiled file: %d", u.state);
    /* The tool takes a program only as it says it is. */
    Program none = program("0.9.0-beta.2", "pc", "pc", 13, 0);
    program_file(at("pc.ref"), none);
    snprintf(command, sizeof(command), "python3 '%s' make '%s/pc.ref' '%s/pc.bin' --key '%s/test-key.private' >> '%s/tool.log' 2>&1", tool, dir,
             dir, dir, dir);
    CHECK(system(command) && !there(at("pc.bin")), "update_file.py made a file for the PC's own build");
    put(at("plain.ref"), "#!/bin/sh\nexit 0\n", 17, 0755);
    snprintf(command, sizeof(command), "python3 '%s' make '%s/plain.ref' '%s/plain.bin' --key '%s/test-key.private' >> '%s/tool.log' 2>&1",
             tool, dir, dir, dir, dir);
    CHECK(system(command) && !there(at("plain.bin")), "update_file.py made a file for a program that does not say what it is");
    free(a.data);
    free(b.data);
    free(none.data);
}

/* The M1 Plus (D202, D216): its program on the card, run from a copy in /tmp. Tried in /tmp, written to the card beside
 * the one before, which is kept, with no hard link, and run-oasis.sh told to start it. */
static void m1plus(void) {
    OasisUpdateState u;
    Program a = program("0.9.0-beta.1", "m1plus", "m1plus", 21, 0), b = program("0.9.0-beta.2", "m1plus", "m1plus", 22, 0);
    player("0.9.0-beta.1", "m1plus", a);
    unlink(at("home/oasis-ui")); /* nothing in Oasis's own folder there */
    run("mkdir -p '%s/m1/oasis/oasis-core' '%s/tmp/oasis-core'", dir, dir);
    program_file(at("m1/oasis/oasis-core/oasis-ui"), a);
    program_file(at("tmp/oasis-core/oasis-ui"), a);
    program_file(at("a.ref"), a);
    program_file(at("b.ref"), b);
    char sha[65], build_a[12], build_b[12];
    sha_of(at("a.ref"), sha);
    build_of(at("a.ref"), build_a);
    build_of(at("b.ref"), build_b);
    env("OASIS_RUNNING_SHA", sha);
    update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", "m1plus", 0, PLAIN);
    put(at("m1/oasis/oasis-core/boot-tries"), "2\n", 2, 0644); /* left by two updates in this run, under a release from before D419 */
    /* A run-oasis.sh from before D315 names no place for it: shown, but not installed. */
    CHECK(look(&u) == UPDATE_READY && !strcmp(u.running, build_a), "the M1 Plus's old run: %d", u.state);
    CHECK(!strcmp(install(), "Copy the new run-oasis.sh to the card first"), "the old run refuses");
    env("OASIS_PROGRAM_HOME", at("m1/oasis/oasis-core"));
    env("OASIS_RUN_DIR", at("tmp/oasis-core"));
    env("OASIS_RESTART_MARK", at("tmp/oasis-updated"));
    CHECK(look(&u) == UPDATE_READY && !u.previous[0], "the M1 Plus's, nothing kept yet: %d", u.state);
    CHECK(!strcmp(install(), ""), "installed on the M1 Plus's card");
    CHECK(same_file(at("m1/oasis/oasis-core/oasis-ui"), at("b.ref")) && same_file(at("m1/oasis/oasis-core/oasis-ui.previous"), at("a.ref")) &&
              there(at("m1/oasis/oasis-core/update-trial")) && there(at("tmp/oasis-updated")) && !there(at("tmp/oasis-core/oasis-ui.new")) &&
              !there(at("m1/oasis/oasis-core/oasis-ui.new")) && same_file(at("tmp/oasis-core/oasis-ui"), at("a.ref")),
          "the card has the new one and the one before; /tmp's runs on until its run starts the new one");
    CHECK(!there(at("m1/oasis/oasis-core/boot-tries")), "a new one's starts are counted from none, whatever an earlier one left");
    struct stat x, y;
    stat(at("m1/oasis/oasis-core/oasis-ui"), &x);
    stat(at("m1/oasis/oasis-core/oasis-ui.previous"), &y);
    CHECK(x.st_ino != y.st_ino && x.st_nlink == 1, "two files on the card, not a link");
    /* Started again by its run: it runs b now. */
    sha_of(at("b.ref"), sha);
    env("OASIS_RUNNING_SHA", sha);
    program_file(at("tmp/oasis-core/oasis-ui"), b);
    unlink(at("tmp/oasis-updated"));
    char news[120];
    CHECK(look(&u) == UPDATE_SAME && !strcmp(u.previous, build_a), "after it: %d, previous %s", u.state, u.previous);
    update_outcome(&u, news, sizeof(news));
    CHECK(!strncmp(news, "Oasis updated to ", 17), "the news: %s", news);
    update_news(&u, at("card"), news, sizeof(news));
    CHECK(!news[0], "how an update went isn't told again as one on the card: '%s'", news);
    put(at("m1/oasis/oasis-core/boot-tries"), "1\n", 2, 0644); /* its run counted this start */
    sha_of(at("a.ref"), sha);
    env("OASIS_RUNNING_SHA", sha);
    update_proven();
    CHECK(there(at("m1/oasis/oasis-core/boot-tries")) && there(at("m1/oasis/oasis-core/update-trial")),
          "the one before's own minute ends neither the trial nor its count");
    sha_of(at("b.ref"), sha);
    env("OASIS_RUNNING_SHA", sha);
    update_proven();
    update_outcome(&u, news, sizeof(news));
    CHECK(!news[0], "nor once it stays: '%s'", news);
    CHECK(!there(at("m1/oasis/oasis-core/update-trial")), "up a minute: it stays");
    CHECK(!there(at("m1/oasis/oasis-core/boot-tries")), "and its count goes with its trial, or a third update in one run would be taken back at once");
    put(at("m1/oasis/oasis-core/boot-tries"), "2\n", 2, 0644);
    char why[80];
    CHECK(update_back(why, sizeof(why)) && same_file(at("m1/oasis/oasis-core/oasis-ui"), at("a.ref")) &&
              same_file(at("m1/oasis/oasis-core/oasis-ui.previous"), at("b.ref")) && there(at("tmp/oasis-updated")) &&
              !there(at("m1/oasis/oasis-core/oasis-ui.swap")),
          "Go back on the card");
    CHECK(!there(at("m1/oasis/oasis-core/boot-tries")), "Go back leaves no count either");
    /* The HiBys' program on the M1 Plus: another program's. */
    Program h = program("0.9.0-beta.2", "hiby", "hiby", 23, 0);
    update_file(at("card/oasis-update.bin"), h, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_OTHER_PROGRAM && !strcmp(install(), "This update is for another player") &&
              same_file(at("m1/oasis/oasis-core/oasis-ui"), at("a.ref")),
          "the HiBys' on the M1 Plus: %d", u.state);
    free(a.data);
    free(b.data);
    free(h.data);
}

/* No update goes in without the mark that lets the boot script go back from it (D479). Each step of writing the mark
 * fails in turn, then the rename that puts the program in place: the program is the one it was, nothing half done is
 * left, an update already on trial keeps its own mark, and the same file goes in once the storage answers again. On the
 * HiBys' storage and on the M1 Plus's card. */
static void storage_fails(bool card) {
    static const struct {
        const char *call, *path;
    } FAULTS[] = {{"open", "/update-trial"},  {"write", "/update-trial"}, {"short write", "/update-trial"}, {"fsync", "/update-trial"},
                  {"close", "/update-trial"}, {"rename", "/update-trial"}, {"rename", "/oasis-ui"},
                  {"rename", "/oasis-ui.previous"}}; /* the last on the card alone: the HiBys' is a link */
    const char *which = card ? "m1plus" : "hiby", *home = card ? "m1/oasis/oasis-core" : "home";
    Program o = program("0.9.0-beta.0", which, which, 90, 0), a = program("0.9.0-beta.1", which, which, 91, 0),
            b = program("0.9.0-beta.2", which, which, 92, 0);
    char sha_o[65], sha_a[65], sha_b[65], build_a[12], build_b[12], note[80];
    for (int earlier = 0; earlier < 2; earlier++)
        for (size_t i = 0; i < sizeof(FAULTS) / sizeof(FAULTS[0]); i++) {
            const char *name = FAULTS[i].call;
            if (!card && !strcmp(FAULTS[i].path, "/oasis-ui.previous"))
                continue;
            player("0.9.0-beta.1", which, a);
            if (card) {
                run("rm -f '%s/home/oasis-ui' && mkdir -p '%s/%s' '%s/tmp/oasis-core'", dir, dir, home, dir);
                program_file(at("%s/oasis-ui", home), a);
                env("OASIS_PROGRAM_HOME", at("%s", home));
                env("OASIS_RUN_DIR", at("tmp/oasis-core"));
                env("OASIS_RESTART_MARK", at("tmp/oasis-updated"));
            }
            program_file(at("%s/oasis-ui.previous", home), o);
            program_file(at("o.ref"), o);
            program_file(at("a.ref"), a);
            program_file(at("b.ref"), b);
            sha_of(at("o.ref"), sha_o);
            sha_of(at("a.ref"), sha_a);
            sha_of(at("b.ref"), sha_b);
            build_of(at("a.ref"), build_a);
            build_of(at("b.ref"), build_b);
            if (card)
                env("OASIS_RUNNING_SHA", sha_a);
            if (earlier) /* the one running has not been up its minute */
                put(at("%s/update-trial", home), sha_a, 64, 0644);
            update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", which, 0, PLAIN);
            OasisUpdateState u;
            CHECK(look(&u) == UPDATE_READY, "%s: offered before %s: %d", which, name, u.state);
            faults = 0;
            fault_call = name;
            fault_path = FAULTS[i].path;
            const char *said = install();
            fault_call = NULL;
            CHECK(faults > 0, "%s: %s of %s never came", which, name, FAULTS[i].path);
            CHECK(said[0], "%s: installed though %s of %s failed", which, name, FAULTS[i].path);
            CHECK(same_file(at("%s/oasis-ui", home), at("a.ref")), "%s: %s of %s changed the program", which, name, FAULTS[i].path);
            CHECK(!there(at("%s/oasis-ui.new", home)) && !there(at("%s/update-trial.new", home)) && !there(at("tmp/oasis-core/oasis-ui.new")) &&
                      !there(at("%s/oasis-ui.swap", home)) && !there(at("tmp/oasis-updated")),
                  "%s: %s of %s left something half done", which, name, FAULTS[i].path);
            if (!strcmp(FAULTS[i].path, "/update-trial") && strcmp(name, "rename"))
                CHECK(same_file(at("%s/oasis-ui.previous", home), at("o.ref")), "%s: %s of the mark lost the one kept", which, name);
            size_t n = 0;
            unsigned char *mark = there(at("%s/update-trial", home)) ? get(at("%s/update-trial", home), &n) : NULL;
            snprintf(note, sizeof(note), "%.*s", (int)(n < 70 ? n : 70), mark ? (char *)mark : "");
            free(mark);
            CHECK(!strcmp(note, earlier ? sha_a : ""), "%s: after %s of %s the mark says '%s'", which, name, FAULTS[i].path, note);
            /* The storage answers again: the same file goes in, on trial, with the one it replaced kept. */
            said = install();
            CHECK(!said[0] && same_file(at("%s/oasis-ui", home), at("b.ref")) && same_file(at("%s/oasis-ui.previous", home), at("a.ref")),
                  "%s: not installed after %s of %s: %s", which, name, FAULTS[i].path, said);
            mark = there(at("%s/update-trial", home)) ? get(at("%s/update-trial", home), &n) : NULL;
            CHECK(mark && n == 64 && !memcmp(mark, sha_b, 64), "%s: and its own mark is there after %s", which, name);
            free(mark);
        }
    /* The notes of which program is which are worked out again when they can't be written: never the one before's. */
    static const char *const NOTES[] = {"/installed.txt", "/previous.txt"};
    for (int i = 0; i < 2; i++) {
        player("0.9.0-beta.1", which, a);
        if (card) {
            run("rm -f '%s/home/oasis-ui' && mkdir -p '%s/%s' '%s/tmp/oasis-core'", dir, dir, home, dir);
            program_file(at("%s/oasis-ui", home), a);
            env("OASIS_PROGRAM_HOME", at("%s", home));
            env("OASIS_RUN_DIR", at("tmp/oasis-core"));
            env("OASIS_RESTART_MARK", at("tmp/oasis-updated"));
            env("OASIS_RUNNING_SHA", sha_a);
        }
        program_file(at("%s/oasis-ui.previous", home), o);
        put(at("%s/previous.txt", home), sha_o, 64, 0644);
        OasisUpdateState u;
        update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", which, 0, PLAIN);
        CHECK(look(&u) == UPDATE_READY, "%s: offered: %d", which, u.state);
        faults = 0;
        fault_call = "open";
        fault_path = NOTES[i];
        const char *said = install();
        fault_call = NULL;
        CHECK(!said[0] && faults > 0, "%s: a note that can't be written stopped the update: %s", which, said);
        if (card)
            env("OASIS_RUNNING_SHA", sha_b);
        look(&u);
        /* The HiBys' offers no Go back without its note, as before; the boot script needs none. */
        CHECK(!strcmp(u.running, build_b) && (!strcmp(u.previous, build_a) || (!card && i == 1 && !u.previous[0])),
              "%s: without %s it says %s, before it %s", which, NOTES[i] + 1, u.running, u.previous);
    }
    free(o.data);
    free(a.data);
    free(b.data);
}

/* What a computer's sync brings (D330): .oasis-sync/firmware/<program>.bin, beside the one at the card's top. */
static const char *brought(const char *which) {
    run("mkdir -p '%s/card/.oasis-sync/firmware'", dir);
    return at("card/.oasis-sync/firmware/%s.bin", which);
}
/* The file's last bytes changed and its time put back: a look that trusts its note reads nothing of it. */
static void spoil_unseen(const char *path) {
    struct stat st;
    stat(path, &st);
    size_t n;
    unsigned char *file = get(path, &n);
    file[n - 1] ^= 0x40;
    put(path, file, n, 0644);
    free(file);
    struct timespec times[2] = {st.st_atim, st.st_mtim};
    utimensat(AT_FDCWD, path, times, 0);
}
static void delivered(void) {
    OasisUpdateState u;
    char news[120], build_c[12];
    Program a = program("0.9.0-beta.1", "hiby", "hiby", 31, 0), b = program("0.9.0-beta.2", "hiby", "hiby", 32, 0),
            c = program("0.9.0-beta.3", "hiby", "hiby", 33, 0), other_b = program("0.9.0-beta.2", "hiby", "hiby", 34, 0),
            m = program("0.9.0-beta.2", "m1plus", "m1plus", 35, 0), old = program("0.8.0", "hiby", "hiby", 36, 0);
    const char *top = "card/oasis-update.bin";
    program_file(at("a.ref"), a);
    program_file(at("b.ref"), b);
    program_file(at("c.ref"), c);
    build_of(at("c.ref"), build_c);

    /* Alone: offered, told once, installed, and after it the same build, with nothing said of it. */
    player("0.9.0-beta.1", "hiby", a);
    update_file(brought("hiby"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.delivered && !strcmp(u.version, "0.9.0-beta.2"), "delivered-only: %d", u.state);
    update_news(&u, at("card"), news, sizeof(news));
    CHECK(strstr(news, "An update is on the card"), "told-once: '%s'", news);
    update_news(&u, at("card"), news, sizeof(news));
    CHECK(!news[0], "told-once, the second time: '%s'", news);
    CHECK(!strcmp(install(), "") && same_file(at("home/oasis-ui"), at("b.ref")) && same_file(at("home/oasis-ui.previous"), at("a.ref")) &&
              there(at("home/update-trial")),
          "delivered-only installed, the one before kept, on trial");
    CHECK(there(at("card/.oasis-sync/firmware/hiby.bin")), "the computer's file is left where it is");
    env("OASIS_UPDATE_TEST_VERSION", "0.9.0-beta.2");
    CHECK(look(&u) == UPDATE_NONE && !u.delivered && !u.version[0] && !u.build[0], "the build running: nothing said of it, %d", u.state);

    /* Both: the newer, and level, the one at the top. */
    player("0.9.0-beta.1", "hiby", a);
    update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    update_file(brought("hiby"), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.delivered && !strcmp(u.version, "0.9.0-beta.3") && !strcmp(u.build, build_c), "delivered-newer: %s", u.version);
    CHECK(!strcmp(install(), "") && same_file(at("home/oasis-ui"), at("c.ref")), "delivered-newer is what is installed");
    player("0.9.0-beta.1", "hiby", a);
    update_file(at(top), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    update_file(brought("hiby"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && !u.delivered && !strcmp(u.version, "0.9.0-beta.3"), "top-newer: %s", u.version);
    CHECK(!strcmp(install(), "") && same_file(at("home/oasis-ui"), at("c.ref")), "top-newer is what is installed");
    player("0.9.0-beta.1", "hiby", a);
    update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    update_file(brought("hiby"), other_b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && !u.delivered, "level: the one at the top");
    CHECK(!strcmp(install(), "") && same_file(at("home/oasis-ui"), at("b.ref")), "level: the one at the top is installed");

    /* One at the top that can't be offered never hides a good one a computer brought. */
    static const struct {
        const char *what;
        int key, how;
    } BAD[] = {{"cut short", 0, CUT_SHORT}, {"unsigned", 0, NO_SIGNATURE}, {"changed", 0, TAMPER_PROGRAM}, {"another key's", 1, PLAIN}};
    for (size_t i = 0; i < sizeof(BAD) / sizeof(BAD[0]); i++) {
        player("0.9.0-beta.1", "hiby", a);
        update_file(at(top), c, "0.9.0-beta.3", "hiby", BAD[i].key, BAD[i].how);
        int alone = look(&u);
        CHECK(alone != UPDATE_READY && !u.delivered, "top %s, alone: %d", BAD[i].what, alone);
        update_file(brought("hiby"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
        CHECK(look(&u) == UPDATE_READY && u.delivered && !strcmp(u.version, "0.9.0-beta.2"), "delivered-wins-over-bad, top %s: %d", BAD[i].what, u.state);
        CHECK(!strcmp(install(), "") && same_file(at("home/oasis-ui"), at("b.ref")), "delivered-wins-over-bad, top %s, installed", BAD[i].what);
        /* And one a computer brought that can't be is never spoken of, whatever is at the top. */
        player("0.9.0-beta.1", "hiby", a);
        update_file(brought("hiby"), c, "0.9.0-beta.3", "hiby", BAD[i].key, BAD[i].how);
        CHECK(look(&u) == UPDATE_NONE && !u.delivered && !u.version[0] && !u.build[0], "delivered-bad-is-quiet, %s: %d", BAD[i].what, u.state);
        update_news(&u, at("card"), news, sizeof(news));
        CHECK(!news[0] && strcmp(install(), "") && same_file(at("home/oasis-ui"), at("a.ref")) && !there(at("home/oasis-ui.new")),
              "delivered-bad, %s: neither told of nor installed", BAD[i].what);
        update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
        CHECK(look(&u) == UPDATE_READY && !u.delivered && !strcmp(u.version, "0.9.0-beta.2"), "top good, delivered %s: %d", BAD[i].what, u.state);
        CHECK(!strcmp(install(), "") && same_file(at("home/oasis-ui"), at("b.ref")), "top good, delivered %s: the top's installed", BAD[i].what);
    }
    player("0.9.0-beta.1", "hiby", a);
    update_file(brought("hiby"), m, "0.9.0-beta.2", "m1plus", 0, PLAIN);
    CHECK(look(&u) == UPDATE_NONE, "delivered-bad-is-quiet, another program's under this name: %d", u.state);
    update_file(brought("hiby"), old, "0.8.0", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_NONE, "delivered-bad-is-quiet, older: %d", u.state);
    update_file(brought("hiby"), a, "0.9.0-beta.1", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_NONE, "delivered-bad-is-quiet, the same build: %d", u.state);
    update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, NO_SIGNATURE);
    update_file(brought("hiby"), old, "0.8.0", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_UNSIGNED && !u.delivered, "top-bad-still-said: %d", u.state);
    CHECK(!strcmp(install(), "This update isn't signed"), "top-bad-still-said, installing");

    /* Another program's own file is not looked at: each has its own name. */
    player("0.9.0-beta.1", "hiby", a);
    update_file(brought("m1plus"), m, "0.9.0-beta.2", "m1plus", 0, PLAIN);
    CHECK(look(&u) == UPDATE_NONE, "the M1 Plus's beside it: %d", u.state);
    update_file(brought("hiby"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.delivered, "and its own: %d", u.state);
    CHECK(there(at("home/update-checked-delivered")), "its signature judged and noted");

    /* Each has its own note: with both there, neither is read through again at the next look. */
    player("0.9.0-beta.1", "hiby", a);
    update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    update_file(brought("hiby"), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.delivered, "note-each");
    spoil_unseen(at("card/.oasis-sync/firmware/hiby.bin"));
    CHECK(look(&u) == UPDATE_READY && u.delivered, "note-each: the delivered one's kept");
    CHECK(!strcmp(install(), "This update isn't signed by Oasis") && same_file(at("home/oasis-ui"), at("a.ref")) && !there(at("home/oasis-ui.new")),
          "note-each: the install judges it again");
    unlink(at("card/.oasis-sync/firmware/hiby.bin"));
    CHECK(look(&u) == UPDATE_READY && !u.delivered, "note-each: the top's, alone");
    update_file(brought("hiby"), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.delivered, "note-each: both again");
    spoil_unseen(at(top));
    unlink(at("card/.oasis-sync/firmware/hiby.bin"));
    CHECK(look(&u) == UPDATE_READY && !u.delivered, "note-each: the top's kept");

    /* A card that stopped answering as a file was read says nothing of the file: it is judged again at the next look. */
    for (int sync = 0; sync < 2; sync++) {
        player("0.9.0-beta.1", "hiby", a);
        update_file(sync ? brought("hiby") : at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
        reads_fail = true;
        CHECK(look(&u) != UPDATE_READY, "a file that can't be read is not offered");
        reads_fail = false;
        CHECK(look(&u) == UPDATE_READY && u.delivered == sync, "read again, it is: %d, sync %d", u.state, sync);
    }
    /* Nor does a verdict outlive the keys it was made with: a build that trusts another judges it again. */
    for (int sync = 0; sync < 2; sync++) {
        player("0.9.0-beta.1", "hiby", a);
        update_file(sync ? brought("hiby") : at(top), b, "0.9.0-beta.2", "hiby", 1, PLAIN);
        CHECK(look(&u) == (sync ? UPDATE_NONE : UPDATE_BAD_SIGNATURE), "a key this build doesn't trust: %d", u.state);
        memcpy(oasis_update_test_keys[1].key, secret[1] + 32, 32);
        oasis_update_test_keys[1].name = "next";
        oasis_update_test_key_count = 2;
        CHECK(look(&u) == UPDATE_READY && u.delivered == sync, "a build that does: %d, sync %d", u.state, sync);
        oasis_update_test_key_count = 1;
        CHECK(look(&u) != UPDATE_READY, "and one that doesn't, after it: %d", u.state);
    }
    /* One a computer brought that would not install, or would not start, is passed over: the one at the top can go on. */
    Program liar = program("0.9.0-beta.3", "hiby", "m1plus", 37, 0);
    player("0.9.0-beta.1", "hiby", a);
    update_file(brought("hiby"), liar, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.delivered && !strcmp(install(), "This update isn't for this player"), "a sync's that doesn't answer");
    CHECK(look(&u) == UPDATE_NONE, "passed over: %d", u.state);
    update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && !u.delivered && !strcmp(install(), "") && same_file(at("home/oasis-ui"), at("b.ref")), "the top's goes on");
    player("0.9.0-beta.1", "hiby", a);
    update_file(brought("hiby"), liar, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && strcmp(install(), ""), "refused again");
    update_file(brought("hiby"), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.delivered, "another build in its place is offered: %d", u.state);
    update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    spoil_unseen(at("card/.oasis-sync/firmware/hiby.bin"));
    CHECK(look(&u) == UPDATE_READY && u.delivered && !strcmp(install(), "This update isn't signed by Oasis"), "its bytes went bad under its note");
    CHECK(look(&u) == UPDATE_READY && !u.delivered && !strcmp(install(), "") && same_file(at("home/oasis-ui"), at("b.ref")), "the top's goes on then too");
    player("0.9.0-beta.1", "hiby", a);
    update_file(brought("hiby"), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && !strcmp(install(), ""), "one that installs");
    run("mv '%s/home/update-trial' '%s/home/update-failed'", dir, dir); /* as alone.sh does, going back */
    program_file(at("home/oasis-ui"), a);
    unlink(at("home/installed.txt"));
    CHECK(look(&u) == UPDATE_NONE, "and wouldn't start, at the start that went back: %d", u.state);
    update_outcome(&u, news, sizeof(news));
    CHECK(strstr(news, "went back") && look(&u) == UPDATE_NONE, "said, and passed over after it: '%s' %d", news, u.state);
    update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && !u.delivered && !strcmp(install(), ""), "the top's goes on");
    free(liar.data);
    /* What is installed is what was offered, or nothing: the sync's file taken away while its sheet is up. */
    player("0.9.0-beta.1", "hiby", a);
    update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    update_file(brought("hiby"), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.delivered, "two, the sync's offered");
    unlink(at("card/.oasis-sync/firmware/hiby.bin"));
    CHECK(strcmp(install(), "") && same_file(at("home/oasis-ui"), at("a.ref")) && !there(at("home/oasis-ui.previous")), "the other is not installed unseen");
    update_file(brought("hiby"), other_b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(strcmp(install(), "") && same_file(at("home/oasis-ui"), at("a.ref")), "nor another put in its place");
    CHECK(look(&u) == UPDATE_READY && !u.delivered && !strcmp(install(), "") && same_file(at("home/oasis-ui"), at("b.ref")), "looked at again, it is");
    /* The everyday one: the file this build came from left at the top, and a newer one brought. */
    env("OASIS_UPDATE_TEST_VERSION", "0.9.0-beta.2");
    update_file(brought("hiby"), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.delivered && !strcmp(install(), "") && same_file(at("home/oasis-ui"), at("c.ref")) &&
              same_file(at("home/oasis-ui.previous"), at("b.ref")),
          "beside this build's own file: %d", u.state);

    /* A newer one brought is told of as the one before was. */
    player("0.9.0-beta.1", "hiby", a);
    update_file(brought("hiby"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    look(&u);
    update_news(&u, at("card"), news, sizeof(news));
    CHECK(news[0], "told of the first");
    update_file(brought("hiby"), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    look(&u);
    update_news(&u, at("card"), news, sizeof(news));
    CHECK(news[0], "told of the next");
    free(a.data);
    free(b.data);
    free(c.data);
    free(other_b.data);
    free(m.data);
    free(old.data);
}

/* What the player downloaded itself (D336): .oasis/firmware/<program>.bin, Oasis's own, beside the other two. */
static const char *fetched(const char *which) {
    run("mkdir -p '%s/card/.oasis/firmware'", dir);
    return at("card/.oasis/firmware/%s.bin", which);
}
static void downloaded(void) {
    OasisUpdateState u;
    char news[120], build_c[12];
    Program a = program("0.9.0-beta.1", "hiby", "hiby", 41, 0), b = program("0.9.0-beta.2", "hiby", "hiby", 42, 0),
            c = program("0.9.0-beta.3", "hiby", "hiby", 43, 0), other_b = program("0.9.0-beta.2", "hiby", "hiby", 44, 0),
            other_b2 = program("0.9.0-beta.2", "hiby", "hiby", 45, 0), m = program("0.9.0-beta.2", "m1plus", "m1plus", 46, 0),
            old = program("0.8.0", "hiby", "hiby", 47, 0);
    const char *top = "card/oasis-update.bin";
    char mine[400];
    program_file(at("a.ref"), a);
    program_file(at("b.ref"), b);
    program_file(at("c.ref"), c);
    build_of(at("c.ref"), build_c);

    /* downloaded-only: offered, told once, installed; the file is the player's, so it goes once installed. */
    player("0.9.0-beta.1", "hiby", a);
    snprintf(mine, sizeof(mine), "%s", fetched("hiby"));
    update_file(mine, b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.where == UPDATE_FROM_DOWNLOAD && !u.delivered && !strcmp(u.version, "0.9.0-beta.2"),
          "downloaded-only: %d %d", u.state, u.where);
    update_news(&u, at("card"), news, sizeof(news));
    CHECK(strstr(news, "An update is on the card"), "downloaded, told once: '%s'", news);
    update_news(&u, at("card"), news, sizeof(news));
    CHECK(!news[0], "downloaded, told once, the second time: '%s'", news);
    CHECK(!strcmp(install(), "") && same_file(at("home/oasis-ui"), at("b.ref")) && same_file(at("home/oasis-ui.previous"), at("a.ref")),
          "install-takes-downloaded");
    CHECK(there(mine), "the downloaded file stays while the new build is on trial's first look");
    env("OASIS_UPDATE_TEST_VERSION", "0.9.0-beta.2");
    CHECK(look(&u) == UPDATE_NONE && !there(mine), "installed-tidies: the downloaded file goes once it is this build: %d", u.state);

    /* The newest of three, and level, the top's, then the sync's, then the download. */
    player("0.9.0-beta.1", "hiby", a);
    update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    update_file(brought("hiby"), other_b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    update_file(fetched("hiby"), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.where == UPDATE_FROM_DOWNLOAD && !strcmp(u.build, build_c), "downloaded-newer: %d", u.where);
    CHECK(there(at("home/update-checked")) && there(at("home/update-checked-delivered")) && there(at("home/update-checked-downloaded")),
          "note-each: three notes");
    CHECK(!strcmp(install(), "") && same_file(at("home/oasis-ui"), at("c.ref")), "downloaded-newer is what is installed");
    player("0.9.0-beta.1", "hiby", a);
    update_file(brought("hiby"), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    update_file(fetched("hiby"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.where == UPDATE_FROM_SYNC && u.delivered, "delivered-newer: %d", u.where);
    CHECK(there(at("card/.oasis/firmware/hiby.bin")), "an older good download beside a newer one stays: the feed decides");
    player("0.9.0-beta.1", "hiby", a);
    update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    update_file(brought("hiby"), other_b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    update_file(fetched("hiby"), other_b2, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.where == UPDATE_FROM_TOP, "level-three: the top's");
    unlink(at(top));
    CHECK(look(&u) == UPDATE_READY && u.where == UPDATE_FROM_SYNC, "level-two: the sync's");

    /* same-as-delivered: one file in two places, the computer's offered and the player's own deleted. */
    player("0.9.0-beta.1", "hiby", a);
    update_file(brought("hiby"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    run("cp '%s' '%s'", brought("hiby"), fetched("hiby"));
    CHECK(look(&u) == UPDATE_READY && u.where == UPDATE_FROM_SYNC && !there(at("card/.oasis/firmware/hiby.bin")), "same-as-delivered");
    player("0.9.0-beta.1", "hiby", a);
    update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    run("cp '%s' '%s'", at(top), fetched("hiby"));
    CHECK(look(&u) == UPDATE_READY && u.where == UPDATE_FROM_TOP && !there(at("card/.oasis/firmware/hiby.bin")), "same-as-top");

    /* downloaded-bad-is-quiet-and-goes: never spoken of, deleted, the others untouched. */
    static const struct {
        const char *what;
        int key, how;
        bool program_m, older;
    } BAD[] = {{"cut short", 0, CUT_SHORT, false, false}, {"unsigned", 0, NO_SIGNATURE, false, false},
               {"changed", 0, TAMPER_PROGRAM, false, false}, {"another key's", 1, PLAIN, false, false},
               {"another program's", 0, PLAIN, true, false}, {"older", 0, PLAIN, false, true}};
    for (size_t i = 0; i < sizeof(BAD) / sizeof(BAD[0]); i++) {
        player("0.9.0-beta.1", "hiby", a);
        snprintf(mine, sizeof(mine), "%s", fetched("hiby"));
        if (BAD[i].program_m)
            update_file(mine, m, "0.9.0-beta.2", "m1plus", 0, PLAIN);
        else if (BAD[i].older)
            update_file(mine, old, "0.8.0", "hiby", 0, PLAIN);
        else
            update_file(mine, c, "0.9.0-beta.3", "hiby", BAD[i].key, BAD[i].how);
        CHECK(look(&u) == UPDATE_NONE && !u.version[0] && !there(mine), "downloaded %s: quiet and gone (%d)", BAD[i].what, u.state);
        update_file(mine, c, "0.9.0-beta.3", "hiby", BAD[i].key, BAD[i].program_m || BAD[i].older ? CUT_SHORT : BAD[i].how);
        update_file(at(top), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
        update_file(brought("hiby"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
        CHECK(look(&u) == UPDATE_READY && u.where == UPDATE_FROM_TOP && there(at(top)) && there(brought("hiby")) && !there(mine),
              "downloaded %s: the others untouched", BAD[i].what);
    }
    /* A card that stopped answering as it was read: not offered, and not deleted for it. */
    player("0.9.0-beta.1", "hiby", a);
    snprintf(mine, sizeof(mine), "%s", fetched("hiby"));
    update_file(mine, b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    reads_fail = true;
    CHECK(look(&u) != UPDATE_READY && there(mine), "unread: kept");
    reads_fail = false;
    CHECK(look(&u) == UPDATE_READY && u.where == UPDATE_FROM_DOWNLOAD, "unread, then read: offered");
    /* One that would not start is passed over, as a sync's is, and kept unoffered, so the same file isn't fetched again. */
    Program liar = program("0.9.0-beta.3", "hiby", "m1plus", 48, 0);
    player("0.9.0-beta.1", "hiby", a);
    snprintf(mine, sizeof(mine), "%s", fetched("hiby"));
    update_file(mine, liar, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.where == UPDATE_FROM_DOWNLOAD && !strcmp(install(), "This update isn't for this player"),
          "a download that doesn't answer");
    CHECK(look(&u) == UPDATE_NONE && there(mine), "passed over, and kept as its own mark: %d", u.state);
    update_file(mine, c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && u.where == UPDATE_FROM_DOWNLOAD, "another build downloaded in its place is offered");
    free(liar.data);
    free(a.data);
    free(b.data);
    free(c.data);
    free(other_b.data);
    free(other_b2.data);
    free(m.data);
    free(old.data);
}

/* The file at the card's top as it came (D344): any name, found by what its own lines say. */
static void named(void) {
    OasisUpdateState u;
    Program a = program("0.9.0-beta.1", "hiby", "hiby", 1, 0), b = program("0.9.0-beta.2", "hiby", "hiby", 2, 0),
            c = program("0.9.0-beta.3", "hiby", "hiby", 3, 0), m = program("0.9.0-beta.3", "m1plus", "m1plus", 4, 0);
    char build_b[12], build_c[12];
    program_file(at("a.ref"), a);
    program_file(at("b.ref"), b);
    build_of(at("b.ref"), build_b);
    program_file(at("c.ref"), c);
    build_of(at("c.ref"), build_c);

    /* As the Release names it, and nothing else on the card: offered and installed. */
    player("0.9.0-beta.1", "hiby", a);
    update_file(at("card/Oasis-Core-Firmware-0.9.0-beta.2-hiby.bin"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && !strcmp(u.version, "0.9.0-beta.2") && !strcmp(u.build, build_b) && u.where == UPDATE_FROM_TOP,
          "the Release's own name: %d", u.state);
    CHECK(!strcmp(install(), "") && same_file(at("home/oasis-ui"), at("b.ref")), "installed from the Release's own name");

    /* A browser's second copy, a name of the listener's own, and Shanling's update.bin beside it, which is no update. */
    player("0.9.0-beta.1", "hiby", a);
    put(at("card/update.bin"), "ustar\0not an update at all\n", 27, 0644);
    update_file(at("card/Oasis-Core-Firmware-0.9.0-beta.2-hiby (1).bin"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && !strcmp(u.build, build_b), "a browser's second copy: %d", u.state);
    update_file(at("card/my update.BIN"), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && !strcmp(u.build, build_c), "of two, the newer by its lines: %s", u.build);

    /* An older oasis-update.bin left at the top does not hide a newer one beside it; level, oasis-update.bin is offered. */
    player("0.9.0-beta.1", "hiby", a);
    update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    update_file(at("card/Oasis-Core-Firmware-0.9.0-beta.3-hiby.bin"), c, "0.9.0-beta.3", "hiby", 0, PLAIN);
    CHECK(look(&u) == UPDATE_READY && !strcmp(u.build, build_c), "the newer beside an older oasis-update.bin: %s", u.build);
    CHECK(!strcmp(install(), "") && same_file(at("home/oasis-ui"), at("c.ref")), "the newer installed");
    player("0.9.0-beta.1", "hiby", a);
    update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", "hiby", 0, PLAIN);
    update_file(at("card/Another-0.9.0-beta.2-hiby.bin"), b, "0.9.0-beta.2", "hiby", 1, PLAIN); /* signed by a key not trusted */
    CHECK(look(&u) == UPDATE_READY && !strcmp(u.build, build_b), "level, oasis-update.bin first: %d", u.state);

    /* Only another player's file: said to be for another player, as oasis-update.bin was. */
    player("0.9.0-beta.1", "hiby", a);
    update_file(at("card/Oasis-Core-Firmware-0.9.0-beta.3-m1plus.bin"), m, "0.9.0-beta.3", "m1plus", 0, PLAIN);
    CHECK(look(&u) == UPDATE_OTHER_PROGRAM, "another player's file under its own name: %d", u.state);
    CHECK(strcmp(install(), "") && same_file(at("home/oasis-ui"), at("a.ref")), "and not installed");

    /* A spoiled oasis-update.bin is still said to be damaged when nothing else is there; another .bin that is no update
     * changes nothing. */
    player("0.9.0-beta.1", "hiby", a);
    update_file(at("card/oasis-update.bin"), b, "0.9.0-beta.2", "hiby", 0, CUT_SHORT);
    put(at("card/update.bin"), "ustar\0not an update at all\n", 27, 0644);
    CHECK(look(&u) == UPDATE_DAMAGED, "a spoiled oasis-update.bin as ever: %d", u.state);
    free(a.data);
    free(b.data);
    free(c.data);
    free(m.data);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: update-test DIR [update_file.py]\n");
        return 2;
    }
    dir = argv[1];
    tool = argc > 2 ? argv[2] : NULL;
    mkdir(dir, 0755);
    /* The test's keys, from seeds of its own: nothing a player trusts. */
    for (int k = 0; k < 2; k++) {
        unsigned char seed[32], pk[32];
        for (int i = 0; i < 32; i++)
            seed[i] = (unsigned char)(0x5a ^ (i * 7) ^ (k * 0x31));
        crypto_ed25519_key_pair(secret[k], pk, seed);
        if (!k)
            memcpy(oasis_update_test_keys[0].key, pk, 32);
    }
    oasis_update_test_keys[0].name = "test";
    oasis_update_test_key_count = 1;
    /* What a development build of a player trusts: the development key, and no release is made without the production
     * key (update_keys.h stops one compiling; tools/asan-check.sh tries it). */
    bool development = false;
    for (int k = 0; k < OASIS_UPDATE_KEY_COUNT; k++)
        development |= !strcmp(OASIS_UPDATE_KEYS[k].name, "development");
    CHECK(!OASIS_RELEASE && development, "a development build trusts the development key");
    rfc8032();
    versions();
    hiby();
    made_on_the_pc();
    m1plus();
    storage_fails(false);
    storage_fails(true);
    delivered();
    downloaded();
    named();
    if (failures) {
        printf("update-test: %d of %d checks failed\n", failures, checks);
        return 1;
    }
    printf("OASIS_UPDATE_TEST_OK %d checks\n", checks);
    return 0;
}
