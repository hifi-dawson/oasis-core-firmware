/* The player's update, downloaded by itself (D336, docs/FIRMWARE-UPDATES-ONLINE.md Task 2). Into Oasis's own folder on
 * the card (D21), never .oasis-sync, the computer's (D330):
 *
 *     .oasis/firmware/<program>.bin        the file, whole, its SHA-256 and size the feed's, judged as update.c judges
 *                                          every update file: only then under this name
 *     .oasis/firmware/<program>.bin.part   what has come so far, in whole pieces of FETCH_PIECE
 *     .oasis/firmware/<program>.part.txt   which file the part is of: its sha256, size and version
 *
 * A piece is one GET with a Range. A download cut off, stopped or failed keeps its part and goes on from there next
 * time, if the feed still names the same file; a part of another file is thrown away. A file that came whole but is
 * not the one the feed names, or not one this player takes, is deleted. */
#include "update_fetch.h"
#include "update.h"
#include "update_state.h"
#include "version.h"
#include "src/system/core/sha256.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#ifdef OASIS_UPDATE_TEST
static const char *this_program(void) { return getenv("OASIS_UPDATE_TEST_PROGRAM"); }
#else
static const char *this_program(void) { return OASIS_PROGRAM; }
#endif

void update_fetch_path(const char *card, char *out, size_t size) {
    snprintf(out, size, "%s/" FETCH_FOLDER "/%s.bin", card, this_program());
}

void update_fetch_forget(const char *card) {
    char bin[340], other[360];
    update_fetch_path(card, bin, sizeof(bin));
    if (!unlink(bin))
        printf("OASIS_UPDATE_ONLINE the download is deleted: the feed offers nothing it is of\n");
    snprintf(other, sizeof(other), "%s.part", bin);
    unlink(other);
    snprintf(other, sizeof(other), "%s/" FETCH_FOLDER "/%s.part.txt", card, this_program());
    unlink(other);
}

void update_mask_address(const char *url, char *out, size_t size) {
    char masked[1200];
    size_t o = 0;
    const char *p = url, *scheme = strstr(url, "://");
#define PUT(s, n)                                                                                                            \
    do {                                                                                                                     \
        size_t put_n = (n);                                                                                                  \
        if (o + put_n < sizeof(masked)) {                                                                                   \
            memcpy(masked + o, (s), put_n);                                                                                  \
            o += put_n;                                                                                                      \
        }                                                                                                                    \
    } while (0)
    if (scheme) {
        PUT(url, (size_t)(scheme + 3 - url));
        p = scheme + 3;
        size_t host = strcspn(p, "/?#");
        const char *sign_in = memchr(p, '@', host);
        if (sign_in) { /* user:password@ */
            PUT("…@", strlen("…@"));
            host -= (size_t)(sign_in + 1 - p);
            p = sign_in + 1;
        }
        PUT(p, host);
        p += host;
    }
    bool after_a = false;
    while (*p && *p != '?' && *p != '#') {
        if (*p == '/') {
            PUT("/", 1);
            p++;
            continue;
        }
        size_t n = strcspn(p, "/?#");
        if (after_a)
            PUT("…", strlen("…"));
        else
            PUT(p, n);
        after_a = n == 1 && *p == 'a' && !after_a;
        p += n;
    }
    if (*p)
        PUT(*p == '?' ? "?…" : "#…", strlen("?…"));
#undef PUT
    masked[o] = 0;
    snprintf(out, size, "%s", masked);
}

/* The file's address: the feed's, its last part (and any query) replaced by the file's name. */
static void file_url(const char *feed_url, const char *name, char *out, size_t size) {
    size_t n = strcspn(feed_url, "?#");
    while (n && feed_url[n - 1] != '/')
        n--;
    snprintf(out, size, "%.*s%s", (int)n, feed_url, name);
}

static bool sha_of(const char *path, char out[65]) {
    static unsigned char chunk[65536];
    int fd = open(path, O_RDONLY);
    out[0] = 0;
    if (fd < 0)
        return false;
    sha256_ctx c;
    sha256_init(&c);
    ssize_t got;
    while ((got = read(fd, chunk, sizeof(chunk))) > 0)
        sha256_update(&c, chunk, (size_t)got);
    close(fd);
    if (got < 0)
        return false;
    sha256_final_hex(&c, out);
    return true;
}
static long size_of(const char *path) {
    struct stat st;
    return stat(path, &st) ? -1 : (long)st.st_size;
}
bool update_fetch_has(const char *card, const OasisOnlineRelease *r) {
    char bin[340], sha[65];
    update_fetch_path(card, bin, sizeof(bin));
    return r->size && size_of(bin) == (long)r->size && sha_of(bin, sha) && !strcmp(sha, r->sha256);
}
static bool write_all(int fd, const char *p, size_t n) {
    while (n) {
        ssize_t w = write(fd, p, n);
        if (w <= 0)
            return false;
        p += w;
        n -= (size_t)w;
    }
    return true;
}
static void sync_folder(const char *folder) {
    int fd = open(folder, O_RDONLY);
    if (fd >= 0) {
        fsync(fd);
        close(fd);
    }
}
/* The part's note says it is of this file. */
static bool part_is_of(const char *note, const OasisOnlineRelease *r) {
    char text[400] = "", want[400];
    FILE *f = fopen(note, "r");
    if (!f)
        return false;
    size_t n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = 0;
    snprintf(want, sizeof(want), "sha256=%s\nsize=%lu\nversion=%s\n", r->sha256, r->size, r->version);
    return !strcmp(text, want);
}
static bool write_note(const char *note, const OasisOnlineRelease *r) {
    char text[400];
    int n = snprintf(text, sizeof(text), "sha256=%s\nsize=%lu\nversion=%s\n", r->sha256, r->size, r->version);
    int fd = open(note, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    bool ok = fd >= 0 && write_all(fd, text, (size_t)n) && !fsync(fd);
    if (fd >= 0)
        close(fd);
    return ok;
}
static bool folder_there(const char *path) {
    struct stat st;
    if (mkdir(path, 0755) && errno != EEXIST)
        return false;
    return !stat(path, &st) && S_ISDIR(st.st_mode);
}

int update_fetch(const char *card, const char *feed_url, const OasisOnlineRelease *r, const OasisFetchOps *ops) {
    char folder[300], bin[340], part[350], note[350], url[1200], shown[1200], sha[65];
    snprintf(folder, sizeof(folder), "%s/.oasis", card);
    if (!folder_there(folder))
        return FETCH_NO_CARD;
    snprintf(folder, sizeof(folder), "%s/" FETCH_FOLDER, card);
    if (!folder_there(folder))
        return FETCH_NO_CARD;
    update_fetch_path(card, bin, sizeof(bin));
    snprintf(part, sizeof(part), "%s.part", bin);
    snprintf(note, sizeof(note), "%s/%s.part.txt", folder, this_program());
    if (!r->size || strlen(r->sha256) != 64)
        return FETCH_BAD_FILE;

    /* Already here. */
    if (update_fetch_has(card, r)) {
        unlink(part);
        unlink(note);
        return FETCH_HAD;
    }
    /* What came before, if it is of this file; otherwise begun again. */
    long had = part_is_of(note, r) ? size_of(part) : -1;
    unsigned long have = had >= 0 && (unsigned long)had <= r->size ? (unsigned long)had : 0;
    if (had < 0 || (unsigned long)had > r->size) {
        unlink(part);
        unlink(note);
    }
    unsigned long long room;
    if (ops->free_bytes)
        room = ops->free_bytes(ops->ctx);
    else {
        struct statvfs v;
        room = statvfs(card, &v) ? 0 : (unsigned long long)v.f_bavail * v.f_frsize;
    }
    if (room < (unsigned long long)(r->size - have) + FETCH_SPARE) {
        printf("OASIS_UPDATE_ONLINE no room for %s: %llu free, %lu to come\n", r->version, room, r->size - have);
        return FETCH_NO_ROOM;
    }
    if (!have) {
        int fd = open(part, O_CREAT | O_WRONLY | O_TRUNC, 0644);
        if (fd < 0 || !write_note(note, r)) {
            if (fd >= 0)
                close(fd);
            return FETCH_NO_CARD;
        }
        close(fd);
    }
    file_url(feed_url, r->name, url, sizeof(url));
    update_mask_address(url, shown, sizeof(shown));
    printf("OASIS_UPDATE_ONLINE %s %s from %lu of %lu\n", have ? "going on with" : "downloading", shown, have, r->size);

    while (have < r->size) {
        if (ops->go_on && !ops->go_on(ops->ctx)) {
            printf("OASIS_UPDATE_ONLINE stopped at %lu of %lu\n", have, r->size);
            return FETCH_STOPPED;
        }
        unsigned long to = (have + FETCH_PIECE < r->size ? have + FETCH_PIECE : r->size) - 1;
        char *body = NULL;
        size_t n = 0;
        int status = 0;
        if (!ops->get(ops->ctx, url, have, to, &body, &n, &status)) {
            free(body);
            printf("OASIS_UPDATE_ONLINE the connection failed at %lu of %lu\n", have, r->size);
            return FETCH_FAILED;
        }
        const char *from = NULL;
        size_t take = 0;
        if (status == 206 && n == to - have + 1)
            from = body, take = n;
        else if (status == 200 && n >= r->size) /* the whole file, ranges or no: what is still to come of it */
            from = body + have, take = r->size - have;
        if (!from) {
            free(body);
            printf("OASIS_UPDATE_ONLINE %s answered %d with %zu bytes for %lu to %lu\n", shown, status, n, have, to);
            return FETCH_FAILED;
        }
        int fd = open(part, O_WRONLY | O_APPEND);
        bool wrote = fd >= 0 && write_all(fd, from, take);
        if (fd >= 0)
            close(fd);
        free(body);
        if (!wrote) {
            printf("OASIS_UPDATE_ONLINE the card would not take it: %s\n", strerror(errno));
            if (truncate(part, (off_t)have)) { /* whole pieces only */
            }
            return FETCH_NO_CARD;
        }
        have += take;
        if (ops->progress)
            ops->progress(ops->ctx, have, r->size);
    }

    int fd = open(part, O_RDONLY);
    if (fd >= 0) {
        fsync(fd);
        close(fd);
    }
    int judged = UPDATE_NONE;
    if (size_of(part) != (long)r->size || !sha_of(part, sha) || strcmp(sha, r->sha256) ||
        (judged = update_judge_file(part)) != UPDATE_READY) {
        printf("OASIS_UPDATE_ONLINE %s came whole but is not taken: sha256 %.8s, wanted %.8s, judged %d\n", r->version, sha,
               r->sha256, judged);
        unlink(part);
        unlink(note);
        return FETCH_BAD_FILE;
    }
    if (rename(part, bin)) {
        printf("OASIS_UPDATE_ONLINE cannot put it in place: %s\n", strerror(errno));
        return FETCH_NO_CARD;
    }
    unlink(note);
    sync_folder(folder);
    printf("OASIS_UPDATE_ONLINE %s downloaded, %.8s\n", r->version, r->sha256);
    return FETCH_DONE;
}
