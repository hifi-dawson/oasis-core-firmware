/* The firmware's feed on the player (D336). firmware/stable.json, as tools/firmware_feed.py writes it and the apps read it
 * (the Mac's docs/UPDATES.md, "Firmware"):
 *
 *     {"schema": 1, "app": "com.hifioasis.firmware", "channel": "stable",
 *      "releases": [{"version": "0.9.0-beta.2", "build": 202612101500, "date": "…", "notes": "…",
 *                    "files": [{"arch": "hiby", "kind": "firmware", "name": "Oasis-Core-Firmware-0.9.0-beta.2-hiby.bin",
 *                               "size": 6196804, "sha256": "…"}]}]}
 *
 * and beside it stable.json.sig, base64 of an Ed25519 signature over the feed's exact bytes by the firmware's key: the
 * same keys update_keys.h holds for the files themselves (D315, decision 4 of docs/FIRMWARE-UPDATES-PLAN.md). Every field
 * is judged as Windows' reader and firmware_feed.py's `check` judge it, so that a feed one of them refuses the player
 * refuses too. What it offers is the newest release not withdrawn with a firmware file for this program, newer than this
 * version; the file itself is judged later, as every update file is (update.c). */
#include "update_feed.h"
#include "update_keys.h"
#include "version.h"
#include "ws_json.h"
#include "monocypher-ed25519.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define APP "com.hifioasis.firmware"

#ifdef OASIS_UPDATE_TEST /* tools/update-feed-test.c: its own keys, version and program, never a player's */
extern OasisUpdateKey oasis_update_test_keys[];
extern int oasis_update_test_key_count;
#define KEYS oasis_update_test_keys
#define KEY_COUNT oasis_update_test_key_count
static const char *this_version(void) { return getenv("OASIS_UPDATE_TEST_VERSION"); }
static const char *this_program(void) { return getenv("OASIS_UPDATE_TEST_PROGRAM"); }
#else
#define KEYS OASIS_UPDATE_KEYS
#define KEY_COUNT OASIS_UPDATE_KEY_COUNT
static const char *this_version(void) { return OASIS_VERSION; }
static const char *this_program(void) { return OASIS_PROGRAM; }
#endif

static int b64_value(char c) {
    if (c >= 'A' && c <= 'Z')
        return c - 'A';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 26;
    if (c >= '0' && c <= '9')
        return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}
/* The signature: base64 of exactly 64 bytes, white space around it allowed and nothing else. */
static bool signature_of(const char *sig, size_t n, unsigned char out[64]) {
    while (n && (sig[n - 1] == '\n' || sig[n - 1] == '\r' || sig[n - 1] == ' ' || sig[n - 1] == '\t'))
        n--;
    while (n && (*sig == ' ' || *sig == '\t' || *sig == '\n' || *sig == '\r'))
        sig++, n--;
    if (n != 88 || sig[86] != '=' || sig[87] != '=') /* 64 bytes: 86 characters and two of padding */
        return false;
    unsigned bits = 0, have = 0;
    size_t o = 0;
    for (size_t i = 0; i < 86; i++) {
        int v = b64_value(sig[i]);
        if (v < 0)
            return false;
        bits = bits << 6 | (unsigned)v;
        have += 6;
        if (have >= 8) {
            have -= 8;
            out[o++] = (unsigned char)(bits >> have);
            bits &= (1u << have) - 1;
        }
    }
    return o == 64 && bits == 0;
}
static bool signed_by_a_key(const char *feed, size_t n, const char *sig, size_t sig_n) {
    unsigned char s[64];
    if (!sig || !signature_of(sig, sig_n, s))
        return false;
    for (int k = 0; k < KEY_COUNT; k++)
        if (!crypto_ed25519_check(s, KEYS[k].key, (const unsigned char *)feed, n))
            return true;
    return false;
}

static bool all_of(const char *s, const char *set, size_t least, size_t most) {
    size_t n = s ? strlen(s) : 0;
    return s && n >= least && n <= most && strspn(s, set) == n;
}
/* A name a feed may give a file (Windows' rule, firmware_feed.py's FILE_NAME): no folders, no "..". */
static bool file_name_ok(const char *s) {
    static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    return s && s[0] && strchr(letters, s[0]) && all_of(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-", 1, 200) &&
           !strstr(s, "..");
}
static bool is_type(const Doc *d, int node, JType t) { return node >= 0 && d->nodes[node].type == t; }
static long long whole(const Doc *d, int obj, const char *key) {
    int n = j_get(d, obj, key);
    return n >= 0 && d->nodes[n].type == J_NUM && d->nodes[n].is_whole ? d->nodes[n].whole : -1;
}
/* The notes, cut at 400 bytes where a character ends. */
static void notes_of(const char *notes, char *out) {
    size_t n = notes ? strlen(notes) : 0;
    if (n > FEED_NOTES - 1) {
        n = FEED_NOTES - 1;
        while (n && ((unsigned char)notes[n] & 0xc0) == 0x80) /* the next byte goes on a character: end before it */
            n--;
    }
    memcpy(out, notes ? notes : "", n);
    out[n] = 0;
}

int update_feed_judge(const char *feed, size_t n, const char *sig, size_t sig_n, unsigned long long *seen,
                      OasisOnlineRelease *out) {
    memset(out, 0, sizeof(*out));
    if (!feed || n > FEED_LONGEST)
        return FEED_UNREADABLE;
    if (!signed_by_a_key(feed, n, sig, sig_n))
        return FEED_UNSIGNED;
    Doc d;
    memset(&d, 0, sizeof(d));
    int root = j_parse_max(&d, feed, n, 4000), state = FEED_UNREADABLE;
    if (root < 0 || whole(&d, root, "schema") != 1 || !j_str(&d, root, "app") || !j_str(&d, root, "channel"))
        goto done;
    int releases = j_get(&d, root, "releases");
    if (!is_type(&d, releases, J_ARR))
        goto done;
    /* Every release and file read as Windows' reader reads them: one it would refuse refuses the feed. */
    unsigned long long newest = 0;
    for (int r = d.nodes[releases].first; r >= 0; r = d.nodes[r].next) {
        const char *version = is_type(&d, r, J_OBJ) ? j_str(&d, r, "version") : NULL;
        long long build = is_type(&d, r, J_OBJ) ? whole(&d, r, "build") : -1;
        int files = is_type(&d, r, J_OBJ) ? j_get(&d, r, "files") : -1;
        if (!version || !version[0] || build <= 0 || !is_type(&d, files, J_ARR) || d.nodes[files].first < 0)
            goto done;
        for (int f = d.nodes[files].first; f >= 0; f = d.nodes[f].next) {
            if (!is_type(&d, f, J_OBJ) || !j_str(&d, f, "arch") || !j_str(&d, f, "kind") || !file_name_ok(j_str(&d, f, "name")) ||
                !all_of(j_str(&d, f, "sha256"), "0123456789abcdefABCDEF", 64, 64) || whole(&d, f, "size") <= 0)
                goto done;
        }
        if ((unsigned long long)build > newest)
            newest = (unsigned long long)build;
    }
    if (strcmp(j_str(&d, root, "app"), APP)) {
        state = FEED_OTHER_APP;
        goto done;
    }
    if (newest < *seen) {
        state = FEED_ROLLED_BACK;
        goto done;
    }
    *seen = newest;
    state = FEED_NOTHING;
    OasisVersion here, best, v;
    if (!oasis_version_parse(this_version(), &here))
        goto done; /* a build that can't say what it is takes nothing */
    for (int r = d.nodes[releases].first; r >= 0; r = d.nodes[r].next) {
        if (j_bool(&d, r, "withdrawn") == 1 || !oasis_version_parse(j_str(&d, r, "version"), &v) || oasis_version_compare(&v, &here) <= 0)
            continue;
        int file = -1, files = j_get(&d, r, "files");
        for (int f = d.nodes[files].first; f >= 0 && file < 0; f = d.nodes[f].next)
            if (!strcmp(j_str(&d, f, "arch"), this_program()) && !strcmp(j_str(&d, f, "kind"), "firmware"))
                file = f;
        unsigned long long build = (unsigned long long)whole(&d, r, "build");
        if (file < 0 || (state == FEED_NEWER && (oasis_version_compare(&v, &best) < 0 ||
                                                 (oasis_version_compare(&v, &best) == 0 && build <= out->build))))
            continue;
        best = v;
        state = FEED_NEWER;
        snprintf(out->version, sizeof(out->version), "%s", j_str(&d, r, "version"));
        snprintf(out->name, sizeof(out->name), "%s", j_str(&d, file, "name"));
        const char *sha = j_str(&d, file, "sha256");
        for (int i = 0; i < 64; i++)
            out->sha256[i] = (char)(sha[i] >= 'A' && sha[i] <= 'F' ? sha[i] - 'A' + 'a' : sha[i]);
        out->sha256[64] = 0;
        out->size = (unsigned long)whole(&d, file, "size");
        out->build = build;
        notes_of(j_str(&d, r, "notes"), out->notes);
    }
    if (state != FEED_NEWER)
        memset(out, 0, sizeof(*out));
done:
    j_free(&d);
    return state;
}
