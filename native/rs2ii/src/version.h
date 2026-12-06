#ifndef OASIS_VERSION_H
#define OASIS_VERSION_H
/* Which Oasis Core this is (D315). One version for a release across every player, from one tagged commit: VERSION at
 * the top of the repository, such as 0.9.0-beta.1, checked against the tag by Makefile.sonix, which builds a release
 * only from a commit tagged v<VERSION> with nothing changed. Any other build is that version with "+development" after
 * it, and says "development". And which program it is, as an update file is for one: "hiby" (the RS2 II, R1, R3 Pro II,
 * AP80 Pro Max and V1, one program), "m1plus" or "f28". The PC's own builds, the demo and the asan check, are a
 * development build of no player's program. */
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#ifdef OASIS_VERSION_HEADER /* Makefile.sonix's, written only when they change */
#include OASIS_VERSION_HEADER
#endif
#ifndef OASIS_VERSION
#define OASIS_VERSION "0.0.0+development"
#endif
#ifndef OASIS_PROGRAM
#define OASIS_PROGRAM "pc"
#endif
#ifndef OASIS_RELEASE
#define OASIS_RELEASE 0
#endif
/* The one line the PC's tools/update_file.py reads out of a built program, to put in its update file. */
#define OASIS_PROGRAM_ID "OASIS-PROGRAM-ID version=" OASIS_VERSION " program=" OASIS_PROGRAM

/* A version as semver reads one: 0.9.0-beta.1, 1.0.0, 1.0.0+development. */
typedef struct {
    unsigned long major, minor, patch;
    char pre[32];     /* "beta.1", "" for a release */
    bool development; /* "+development" */
} OasisVersion;

static inline bool oasis_version_number(const char **s, unsigned long *out) {
    const char *p = *s;
    if (*p < '0' || *p > '9' || (*p == '0' && p[1] >= '0' && p[1] <= '9'))
        return false;
    unsigned long n = 0;
    for (; *p >= '0' && *p <= '9'; p++) {
        if (n > 99999999UL)
            return false;
        n = n * 10 + (unsigned long)(*p - '0');
    }
    *out = n;
    *s = p;
    return true;
}
static inline bool oasis_version_ident_char(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-';
}
/* Dot-separated identifiers, none empty, up to the end or `stop`; their length. */
static inline size_t oasis_version_idents(const char *s, char stop) {
    size_t n = 0;
    bool empty = true;
    for (; s[n] && s[n] != stop; n++) {
        if (s[n] == '.') {
            if (empty)
                return 0;
            empty = true;
        } else if (oasis_version_ident_char(s[n]))
            empty = false;
        else
            return 0;
    }
    return empty ? 0 : n;
}
static inline bool oasis_version_parse(const char *s, OasisVersion *v) {
    memset(v, 0, sizeof(*v));
    if (!s || strlen(s) > 64 || !oasis_version_number(&s, &v->major) || *s++ != '.' || !oasis_version_number(&s, &v->minor) ||
        *s++ != '.' || !oasis_version_number(&s, &v->patch))
        return false;
    if (*s == '-') {
        size_t n = oasis_version_idents(++s, '+');
        if (!n || n >= sizeof(v->pre))
            return false;
        memcpy(v->pre, s, n);
        v->pre[n] = 0;
        s += n;
    }
    if (*s == '+') {
        size_t n = oasis_version_idents(++s, 0);
        if (!n)
            return false;
        for (const char *p = s; p < s + n; p += strcspn(p, ".") + (p[strcspn(p, ".")] == '.'))
            if (!strncmp(p, "development", 11) && (p[11] == '.' || !p[11]))
                v->development = true;
        s += n;
    }
    return !*s;
}
/* Which comes first, as semver orders them: by number, then a prerelease before its release, its identifiers one by
 * one, numbers by value and below words, words as ASCII, fewer before more. What is after "+" does not count, so a
 * development build is level with the release it comes from. */
static inline int oasis_version_compare(const OasisVersion *a, const OasisVersion *b) {
    if (a->major != b->major)
        return a->major < b->major ? -1 : 1;
    if (a->minor != b->minor)
        return a->minor < b->minor ? -1 : 1;
    if (a->patch != b->patch)
        return a->patch < b->patch ? -1 : 1;
    if (!a->pre[0] || !b->pre[0])
        return !a->pre[0] - !b->pre[0];
    const char *p = a->pre, *q = b->pre;
    while (*p && *q) {
        size_t m = strcspn(p, "."), n = strcspn(q, ".");
        bool pn = strspn(p, "0123456789") == m, qn = strspn(q, "0123456789") == n;
        int c;
        if (pn && qn)
            c = m != n ? (m < n ? -1 : 1) : strncmp(p, q, m);
        else if (pn || qn)
            c = pn ? -1 : 1;
        else {
            c = strncmp(p, q, m < n ? m : n);
            if (!c && m != n)
                c = m < n ? -1 : 1;
        }
        if (c)
            return c < 0 ? -1 : 1;
        p += m + (p[m] == '.');
        q += n + (q[n] == '.');
    }
    return !*p && !*q ? 0 : *p ? 1 : -1;
}
#endif
