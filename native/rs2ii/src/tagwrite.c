#include "tagwrite.h"
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#define FLAC_PADDING 8192 /* what a FLAC written again whole is given to grow into, as taggers do */
#define ID3_PADDING 2048
#define BLOCKS_MAX 128

static const char *const KEYS[4] = {"REPLAYGAIN_TRACK_GAIN", "REPLAYGAIN_TRACK_PEAK", "REPLAYGAIN_ALBUM_GAIN",
                                    "REPLAYGAIN_ALBUM_PEAK"};

/* ---- Bytes ---- */

typedef struct {
    uint8_t *p;
    size_t len, cap;
    bool failed;
} Buf;
static void add(Buf *b, const void *data, size_t n) {
    if (b->failed)
        return;
    if (b->len + n > b->cap) {
        size_t cap = b->cap ? b->cap : 1024;
        while (cap < b->len + n)
            cap *= 2;
        uint8_t *more = realloc(b->p, cap);
        if (!more) {
            b->failed = true;
            return;
        }
        b->p = more;
        b->cap = cap;
    }
    if (n)
        memcpy(b->p + b->len, data, n);
    b->len += n;
}
static void add_zeros(Buf *b, size_t n) {
    uint8_t zero[256] = {0};
    while (n) {
        size_t k = n < sizeof(zero) ? n : sizeof(zero);
        add(b, zero, k);
        n -= k;
    }
}
static void add_le32(Buf *b, uint32_t v) {
    uint8_t x[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    add(b, x, 4);
}
static void add_be32(Buf *b, uint32_t v) {
    uint8_t x[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
    add(b, x, 4);
}
static void add_syncsafe(Buf *b, uint32_t v) {
    uint8_t x[4] = {(uint8_t)(v >> 21 & 127), (uint8_t)(v >> 14 & 127), (uint8_t)(v >> 7 & 127), (uint8_t)(v & 127)};
    add(b, x, 4);
}
static void add_block_head(Buf *b, bool last, int type, uint32_t len) {
    uint8_t x[4] = {(uint8_t)((last ? 0x80 : 0) | type), (uint8_t)(len >> 16), (uint8_t)(len >> 8), (uint8_t)len};
    add(b, x, 4);
}
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t syncsafe(const uint8_t *p) { return (uint32_t)p[0] << 21 | p[1] << 14 | p[2] << 7 | p[3]; }

static bool read_at(int fd, off_t at, void *buf, size_t n) {
    uint8_t *p = buf;
    while (n) {
        ssize_t k = pread(fd, p, n, at);
        if (k <= 0) {
            if (k < 0 && errno == EINTR)
                continue;
            return false;
        }
        p += k;
        n -= (size_t)k;
        at += k;
    }
    return true;
}
static bool write_at(int fd, off_t at, const void *buf, size_t n) {
    const uint8_t *p = buf;
    while (n) {
        ssize_t k = pwrite(fd, p, n, at);
        if (k <= 0) {
            if (k < 0 && errno == EINTR)
                continue;
            return false;
        }
        p += k;
        n -= (size_t)k;
        at += k;
    }
    return true;
}
/* Appends `n` bytes of `from` at `at` to `to`; n < 0 is to the end. */
static bool copy_out(int from, off_t at, off_t n, int to) {
    static uint8_t buf[65536];
    for (;;) {
        size_t want = n < 0 || n > (off_t)sizeof(buf) ? sizeof(buf) : (size_t)n;
        if (!want)
            return true;
        ssize_t k = pread(from, buf, want, at);
        if (k < 0 && errno == EINTR)
            continue;
        if (k < 0 || (k == 0 && n > 0))
            return false;
        if (k == 0)
            return true;
        const uint8_t *p = buf;
        for (ssize_t left = k; left > 0;) {
            ssize_t w = write(to, p, (size_t)left);
            if (w <= 0) {
                if (w < 0 && errno == EINTR)
                    continue;
                return false;
            }
            p += w;
            left -= w;
        }
        at += k;
        if (n > 0)
            n -= k;
    }
}

static int which_keys(const TagGains *g, const char *values[4], char text[4][24]) {
    int n = 0;
    for (int i = 0; i < 4; i++)
        values[i] = NULL;
    if (g->track) {
        snprintf(text[0], sizeof(text[0]), "%.2f dB", g->tg);
        snprintf(text[1], sizeof(text[1]), "%.6f", g->tp);
        values[0] = text[0];
        values[1] = text[1];
        n += 2;
    }
    if (g->album) {
        snprintf(text[2], sizeof(text[2]), "%.2f dB", g->ag);
        snprintf(text[3], sizeof(text[3]), "%.6f", g->ap);
        values[2] = text[2];
        values[3] = text[3];
        n += 2;
    }
    return n;
}
/* The key a "KEY=value" names, if it is one of those being set. */
static bool is_set(const char *values[4], const char *key, size_t len) {
    for (int i = 0; i < 4; i++)
        if (values[i] && strlen(KEYS[i]) == len && !strncasecmp(KEYS[i], key, len))
            return true;
    return false;
}

/* The copy beside the file, then renamed over it: the file is either as it was or as it now is. */
static bool room_for(const char *path, off_t size) {
    char dir[1024];
    snprintf(dir, sizeof(dir), "%s", path);
    char *slash = strrchr(dir, '/');
    if (slash)
        *slash = 0;
    struct statvfs v;
    if (statvfs(slash ? (dir[0] ? dir : "/") : ".", &v))
        return false;
    return (unsigned long long)v.f_bavail * v.f_frsize > (unsigned long long)size + 1024 * 1024;
}
static int write_copy(const char *path, int from, const Buf *head, off_t audio, off_t expect) {
    char temp[1100];
    snprintf(temp, sizeof(temp), "%s.oasis-new", path);
    int to = open(temp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (to < 0)
        return TAGW_IO;
    bool ok = write_at(to, 0, head->p, head->len) && lseek(to, (off_t)head->len, SEEK_SET) == (off_t)head->len &&
              copy_out(from, audio, -1, to) && fsync(to) == 0;
    struct stat st;
    ok = ok && fstat(to, &st) == 0 && st.st_size == expect;
    ok = close(to) == 0 && ok;
    if (!ok || rename(temp, path)) {
        unlink(temp);
        return TAGW_IO;
    }
    char dir[1024];
    snprintf(dir, sizeof(dir), "%s", path);
    char *slash = strrchr(dir, '/');
    if (slash) {
        *slash = 0;
        int d = open(dir[0] ? dir : "/", O_RDONLY);
        if (d >= 0) {
            fsync(d);
            close(d);
        }
    }
    return TAGW_DONE;
}

/* ---- FLAC ---- */

typedef struct {
    off_t at;
    int type;
    uint32_t len;
    bool last;
} Block;
static int flac_blocks(int fd, off_t size, Block *blocks, int *count, off_t *audio) {
    uint8_t h[4];
    if (!read_at(fd, 0, h, 4) || memcmp(h, "fLaC", 4))
        return TAGW_ODD;
    off_t at = 4;
    int n = 0;
    for (bool last = false; !last;) {
        if (n == BLOCKS_MAX || !read_at(fd, at, h, 4))
            return TAGW_ODD;
        last = h[0] & 0x80;
        Block b = {at, h[0] & 0x7f, (uint32_t)h[1] << 16 | h[2] << 8 | h[3], last};
        if (b.type == 127 || at + 4 + (off_t)b.len > size)
            return TAGW_ODD;
        blocks[n++] = b;
        at += 4 + (off_t)b.len;
    }
    if (blocks[0].type != 0)
        return TAGW_ODD; /* STREAMINFO comes first, always */
    *count = n;
    *audio = at;
    return TAGW_DONE;
}
/* The Vorbis comment's body as it will be: the vendor and every comment kept, but those being set. */
static int flac_comment(int fd, const Block *vc, const char *values[4], Buf *body) {
    Buf kept = {0};
    uint32_t count = 0;
    const char *vendor = "Oasis";
    uint8_t *old = NULL;
    uint32_t vendor_len = 5;
    if (vc) {
        old = malloc(vc->len ? vc->len : 1);
        if (!old)
            return TAGW_IO;
        if (!read_at(fd, vc->at + 4, old, vc->len) || vc->len < 8) {
            free(old);
            return TAGW_ODD;
        }
        vendor_len = le32(old);
        if ((uint64_t)vendor_len + 8 > vc->len) {
            free(old);
            return TAGW_ODD;
        }
        vendor = (const char *)old + 4;
        size_t p = 4 + vendor_len;
        uint32_t n = le32(old + p);
        p += 4;
        for (uint32_t i = 0; i < n; i++) {
            if (p + 4 > vc->len) {
                free(old);
                free(kept.p);
                return TAGW_ODD;
            }
            uint32_t len = le32(old + p);
            if ((uint64_t)p + 4 + len > vc->len) {
                free(old);
                free(kept.p);
                return TAGW_ODD;
            }
            const char *c = (const char *)old + p + 4;
            const char *eq = memchr(c, '=', len);
            if (!eq || !is_set(values, c, (size_t)(eq - c))) {
                add_le32(&kept, len);
                add(&kept, c, len);
                count++;
            }
            p += 4 + len;
        }
    }
    add_le32(body, vendor_len);
    add(body, vendor, vendor_len);
    for (int i = 0; i < 4; i++)
        if (values[i])
            count++;
    add_le32(body, count);
    add(body, kept.p, kept.len);
    for (int i = 0; i < 4; i++)
        if (values[i]) {
            char line[64];
            int len = snprintf(line, sizeof(line), "%s=%s", KEYS[i], values[i]);
            add_le32(body, (uint32_t)len);
            add(body, line, (size_t)len);
        }
    free(old);
    free(kept.p);
    return body->failed || body->len >= 1u << 24 ? TAGW_IO : TAGW_DONE;
}
static int flac_write(const char *path, const TagGains *g, bool *copied) {
    const char *values[4];
    char text[4][24];
    if (!which_keys(g, values, text))
        return TAGW_DONE;
    int fd = open(path, O_RDWR);
    if (fd < 0)
        return TAGW_IO;
    struct stat st;
    Block blocks[BLOCKS_MAX];
    int n = 0, vc = -1;
    off_t audio = 0;
    int r = fstat(fd, &st) ? TAGW_IO : flac_blocks(fd, st.st_size, blocks, &n, &audio);
    for (int i = 0; r == TAGW_DONE && i < n; i++)
        if (blocks[i].type == 4) {
            if (vc >= 0)
                r = TAGW_ODD; /* two of them: which counts is anyone's guess */
            vc = i;
        }
    Buf body = {0};
    if (r == TAGW_DONE)
        r = flac_comment(fd, vc >= 0 ? &blocks[vc] : NULL, values, &body);
    if (r != TAGW_DONE) {
        close(fd);
        free(body.p);
        return r;
    }
    /* In place: the comment and the padding straight after it, written again as one, the padding
     * taking up what the comment no longer needs. Nothing after them moves. */
    if (vc >= 0) {
        int end = vc;
        while (end + 1 < n && blocks[end + 1].type == 1)
            end++;
        off_t region = blocks[end].at + 4 + (off_t)blocks[end].len - blocks[vc].at;
        off_t left = region - 4 - (off_t)body.len;
        if (left == 0 || left >= 4) {
            Buf out = {0};
            add_block_head(&out, left == 0 && blocks[end].last, 4, (uint32_t)body.len);
            add(&out, body.p, body.len);
            if (left >= 4) {
                add_block_head(&out, blocks[end].last, 1, (uint32_t)(left - 4));
                add_zeros(&out, (size_t)(left - 4));
            }
            bool ok = !out.failed && (off_t)out.len == region && write_at(fd, blocks[vc].at, out.p, out.len) && fsync(fd) == 0;
            free(out.p);
            free(body.p);
            close(fd);
            *copied = false;
            return ok ? TAGW_DONE : TAGW_IO;
        }
    }
    /* Else written again whole: every block as it was but the old padding, the comment in its place
     * (after STREAMINFO if there was none), and new padding straight after the comment, so the
     * next change is made in place. The last block written says it is the last. */
    enum { COPY, COMMENT, PAD };
    struct Item {
        int kind, block;
    } order[BLOCKS_MAX + 2];
    int items = 0;
    for (int i = 0; i < n; i++) {
        if (blocks[i].type == 1)
            continue;
        order[items++] = (struct Item){i == vc ? COMMENT : COPY, i};
        if (i == vc || (i == 0 && vc < 0)) {
            if (i != vc)
                order[items++] = (struct Item){COMMENT, -1};
            order[items++] = (struct Item){PAD, -1};
        }
    }
    Buf head = {0};
    add(&head, "fLaC", 4);
    for (int k = 0; k < items && !head.failed; k++) {
        bool last = k == items - 1;
        if (order[k].kind == COMMENT) {
            add_block_head(&head, last, 4, (uint32_t)body.len);
            add(&head, body.p, body.len);
        } else if (order[k].kind == PAD) {
            add_block_head(&head, last, 1, FLAC_PADDING);
            add_zeros(&head, FLAC_PADDING);
        } else {
            const Block *b = &blocks[order[k].block];
            uint8_t *data = malloc(b->len ? b->len : 1);
            if (!data || !read_at(fd, b->at + 4, data, b->len))
                head.failed = true;
            else {
                add_block_head(&head, last, b->type, b->len);
                add(&head, data, b->len);
            }
            free(data);
        }
    }
    free(body.p);
    off_t expect = (off_t)head.len + st.st_size - audio;
    r = head.failed ? TAGW_IO : !room_for(path, expect) ? TAGW_ROOM : write_copy(path, fd, &head, audio, expect);
    free(head.p);
    close(fd);
    *copied = true;
    return r;
}

/* ---- MP3: ID3v2.3 and 2.4 ---- */

/* A TXXX frame's description, as ASCII, whatever its encoding. */
static void txxx_text(const uint8_t *d, size_t n, size_t *used, char *out, size_t size) {
    size_t o = 0, p = 1;
    int enc = n ? d[0] : 0;
    if (enc == 0 || enc == 3) {
        for (; p < n && d[p]; p++)
            if (o + 1 < size)
                out[o++] = (char)(d[p] < 128 ? d[p] : '?');
        p++;
    } else {
        bool little = false;
        if (enc == 1 && p + 1 < n && ((d[p] == 0xff && d[p + 1] == 0xfe) || (d[p] == 0xfe && d[p + 1] == 0xff))) {
            little = d[p] == 0xff;
            p += 2;
        }
        for (; p + 1 < n; p += 2) {
            unsigned c = little ? d[p] | d[p + 1] << 8 : d[p] << 8 | d[p + 1];
            if (!c) {
                p += 2;
                break;
            }
            if (o + 1 < size)
                out[o++] = (char)(c < 128 ? c : '?');
        }
    }
    out[o] = 0;
    if (used)
        *used = p < n ? p : n;
}
typedef struct {
    int version;
    uint32_t size; /* of what follows the header */
    bool has;
} Id3;
static int id3_head(int fd, off_t file, Id3 *t) {
    uint8_t h[10];
    memset(t, 0, sizeof(*t));
    t->version = 3;
    if (file < 10 || !read_at(fd, 0, h, 10) || memcmp(h, "ID3", 3))
        return TAGW_DONE; /* none: one goes in front */
    if ((h[3] != 3 && h[3] != 4) || h[4] == 0xff || (h[5] & 0xd0) || ((h[6] | h[7] | h[8] | h[9]) & 0x80))
        return TAGW_ODD; /* 2.2, unsynchronised, an extended header or a footer */
    t->has = true;
    t->version = h[3];
    t->size = syncsafe(h + 6);
    return 10 + (off_t)t->size > file ? TAGW_ODD : TAGW_DONE;
}
/* Walks the frames; each one kept is added to `kept`, those being set are left out. With values
 * NULL, reads the gains into `found` instead. */
static int id3_frames(const uint8_t *tag, uint32_t size, int version, const char *values[4], Buf *kept, TagGains *found) {
    size_t p = 0;
    while (p + 10 <= size && tag[p]) {
        for (int i = 0; i < 4; i++)
            if (!((tag[p + i] >= 'A' && tag[p + i] <= 'Z') || (tag[p + i] >= '0' && tag[p + i] <= '9')))
                return TAGW_ODD;
        uint32_t len = version == 4 ? syncsafe(tag + p + 4) : be32(tag + p + 4);
        if (version == 4 && ((tag[p + 4] | tag[p + 5] | tag[p + 6] | tag[p + 7]) & 0x80))
            return TAGW_ODD;
        if ((uint64_t)p + 10 + len > size)
            return TAGW_ODD;
        uint8_t flags = tag[p + 9];
        bool ours = false;
        if (!memcmp(tag + p, "TXXX", 4)) {
            if (version == 3 ? flags & 0xc0 : flags & 0x0e)
                return TAGW_ODD; /* compressed or encrypted: its name cannot be read */
            size_t skip = version == 4 && (flags & 0x01) ? 4 : 0;
            if (skip > len)
                return TAGW_ODD;
            char desc[64], value[64];
            size_t used = 0;
            txxx_text(tag + p + 10 + skip, len - skip, &used, desc, sizeof(desc));
            if (values)
                ours = is_set(values, desc, strlen(desc));
            else if (found) {
                uint8_t again[66];
                size_t rest = len - skip - used;
                if (rest > 64)
                    rest = 64;
                again[0] = tag[p + 10 + skip]; /* the same encoding, for the value */
                memcpy(again + 1, tag + p + 10 + skip + used, rest);
                txxx_text(again, rest + 1, NULL, value, sizeof(value));
                for (int i = 0; i < 4; i++)
                    if (!strcasecmp(desc, KEYS[i])) {
                        float v = strtof(value, NULL);
                        if (i == 0)
                            found->tg = v, found->track = true;
                        else if (i == 1)
                            found->tp = v;
                        else if (i == 2)
                            found->ag = v, found->album = true;
                        else
                            found->ap = v;
                    }
            }
        }
        if (kept && !ours)
            add(kept, tag + p, 10 + len);
        p += 10 + len;
    }
    return TAGW_DONE;
}
static void id3_frame(Buf *b, int version, const char *key, const char *value) {
    uint32_t len = (uint32_t)(1 + strlen(key) + 1 + strlen(value));
    add(b, "TXXX", 4);
    if (version == 4)
        add_syncsafe(b, len);
    else
        add_be32(b, len);
    add_zeros(b, 2);
    add_zeros(b, 1); /* ISO-8859-1: the names and numbers are ASCII */
    add(b, key, strlen(key) + 1);
    add(b, value, strlen(value));
}
static int mp3_write(const char *path, const TagGains *g, bool *copied) {
    const char *values[4];
    char text[4][24];
    if (!which_keys(g, values, text))
        return TAGW_DONE;
    int fd = open(path, O_RDWR);
    if (fd < 0)
        return TAGW_IO;
    struct stat st;
    Id3 t;
    int r = fstat(fd, &st) ? TAGW_IO : id3_head(fd, st.st_size, &t);
    uint8_t *tag = NULL;
    Buf frames = {0};
    if (r == TAGW_DONE && t.has) {
        tag = malloc(t.size ? t.size : 1);
        r = !tag || !read_at(fd, 10, tag, t.size) ? TAGW_IO : id3_frames(tag, t.size, t.version, values, &frames, NULL);
    }
    free(tag);
    if (r != TAGW_DONE) {
        free(frames.p);
        close(fd);
        return r;
    }
    for (int i = 0; i < 4; i++)
        if (values[i])
            id3_frame(&frames, t.version, KEYS[i], values[i]);
    Buf out = {0};
    bool in_place = t.has && frames.len <= t.size;
    uint32_t size = in_place ? t.size : (uint32_t)frames.len + ID3_PADDING;
    uint8_t head[6] = {'I', 'D', '3', (uint8_t)t.version, 0, 0};
    add(&out, head, 6);
    add_syncsafe(&out, size);
    add(&out, frames.p, frames.len);
    add_zeros(&out, size - frames.len);
    free(frames.p);
    if (out.failed || size >= 1u << 28)
        r = TAGW_IO;
    else if (in_place) { /* the tag's own room: the frames, then zeros to where the audio begins */
        r = write_at(fd, 0, out.p, out.len) && fsync(fd) == 0 ? TAGW_DONE : TAGW_IO;
        *copied = false;
    } else {
        off_t audio = t.has ? 10 + (off_t)t.size : 0, expect = (off_t)out.len + st.st_size - audio;
        r = !room_for(path, expect) ? TAGW_ROOM : write_copy(path, fd, &out, audio, expect);
        *copied = true;
    }
    free(out.p);
    close(fd);
    return r;
}

/* ---- Either ---- */

static bool ends_with(const char *s, const char *end) {
    size_t a = strlen(s), b = strlen(end);
    return a > b && !strcasecmp(s + a - b, end);
}
bool tag_writable(const char *path) { return path && (ends_with(path, ".flac") || ends_with(path, ".mp3")); }
int tag_write_gains(const char *path, const TagGains *g, bool *copied) {
    bool dummy;
    if (!copied)
        copied = &dummy;
    *copied = false;
    if (!path)
        return TAGW_FORMAT;
    if (ends_with(path, ".flac"))
        return flac_write(path, g, copied);
    if (ends_with(path, ".mp3"))
        return mp3_write(path, g, copied);
    return TAGW_FORMAT;
}
bool tag_read_gains(const char *path, TagGains *out) {
    memset(out, 0, sizeof(*out));
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return false;
    struct stat st;
    bool ok = false;
    if (!fstat(fd, &st) && ends_with(path, ".flac")) {
        Block blocks[BLOCKS_MAX];
        int n = 0;
        off_t audio;
        if (flac_blocks(fd, st.st_size, blocks, &n, &audio) == TAGW_DONE)
            for (int i = 0; i < n; i++)
                if (blocks[i].type == 4) {
                    uint8_t *c = malloc(blocks[i].len + 1);
                    if (!c || blocks[i].len < 8 || !read_at(fd, blocks[i].at + 4, c, blocks[i].len)) {
                        free(c);
                        break;
                    }
                    size_t p = 4 + (size_t)le32(c);
                    uint32_t count = p + 4 <= blocks[i].len ? le32(c + p) : 0;
                    p += 4;
                    for (uint32_t k = 0; k < count && p + 4 <= blocks[i].len; k++) {
                        uint32_t len = le32(c + p);
                        if ((uint64_t)p + 4 + len > blocks[i].len)
                            break;
                        char line[96];
                        snprintf(line, sizeof(line), "%.*s", (int)(len < 95 ? len : 95), (const char *)c + p + 4);
                        char *eq = strchr(line, '=');
                        for (int j = 0; eq && j < 4; j++)
                            if ((size_t)(eq - line) == strlen(KEYS[j]) && !strncasecmp(line, KEYS[j], strlen(KEYS[j]))) {
                                float v = strtof(eq + 1, NULL);
                                if (j == 0)
                                    out->tg = v, out->track = true;
                                else if (j == 1)
                                    out->tp = v;
                                else if (j == 2)
                                    out->ag = v, out->album = true;
                                else
                                    out->ap = v;
                            }
                        p += 4 + len;
                    }
                    free(c);
                    ok = true;
                }
    } else if (!fstat(fd, &st) && ends_with(path, ".mp3")) {
        Id3 t;
        if (id3_head(fd, st.st_size, &t) == TAGW_DONE && t.has) {
            uint8_t *tag = malloc(t.size ? t.size : 1);
            ok = tag && read_at(fd, 10, tag, t.size) && id3_frames(tag, t.size, t.version, NULL, NULL, out) == TAGW_DONE;
            free(tag);
        }
    }
    close(fd);
    return ok;
}

/* ---- MQA (D423) ---- */

/* One VORBIS_COMMENT block's comments, each looked at by its first bytes alone, so long lyrics or a picture kept as text
 * cost nothing. A length past the block ends it. */
#define COMMENTS_MAX 1024
static bool mqa_comments(int fd, off_t at, uint32_t left) {
    static const char KEY[] = "MQAENCODER=", NAMED[] = "ENCODER=MQAEncode";
    uint8_t n[4];
    if (left < 8 || !read_at(fd, at, n, 4) || le32(n) > left - 8)
        return false;
    at += 8 + (off_t)le32(n); /* the vendor, and how many there are: the block's end says it better */
    left -= 8 + le32(n);
    for (int i = 0; i < COMMENTS_MAX && left >= 4; i++) {
        if (!read_at(fd, at, n, 4) || le32(n) > left - 4)
            return false;
        uint32_t len = le32(n);
        char start[sizeof(NAMED)] = "";
        if (!read_at(fd, at + 4, start, len < sizeof(start) - 1 ? len : sizeof(start) - 1))
            return false;
        if (!strncasecmp(start, KEY, sizeof(KEY) - 1) || !strncasecmp(start, NAMED, sizeof(NAMED) - 1))
            return true;
        at += 4 + (off_t)len;
        left -= 4 + len;
    }
    return false;
}
bool tag_mqa(const char *path) {
    if (!ends_with(path, ".flac"))
        return false;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    uint8_t h[10];
    off_t at = 0;
    bool told = false;
    if (read_at(fd, 0, h, 10) && !memcmp(h, "ID3", 3)) /* put in front by a tagger that did not know FLAC */
        at = 10 + (off_t)syncsafe(h + 6) + (h[5] & 0x10 ? 10 : 0);
    if (read_at(fd, at, h, 4) && !memcmp(h, "fLaC", 4)) {
        at += 4;
        for (int i = 0; i < BLOCKS_MAX && read_at(fd, at, h, 4); i++) {
            uint32_t len = (uint32_t)h[1] << 16 | h[2] << 8 | h[3];
            if ((h[0] & 0x7f) == 4) {
                told = mqa_comments(fd, at + 4, len);
                break;
            }
            if (h[0] & 0x80 || (h[0] & 0x7f) == 127)
                break;
            at += 4 + (off_t)len;
        }
    }
    close(fd);
    return told;
}

/* ---- What it should do ---- */

static Buf slurp(const char *path) {
    Buf b = {0};
    FILE *f = fopen(path, "rb");
    if (!f) {
        b.failed = true;
        return b;
    }
    uint8_t chunk[4096];
    size_t k;
    while ((k = fread(chunk, 1, sizeof(chunk), f)) > 0)
        add(&b, chunk, k);
    fclose(f);
    return b;
}
static void put_file(const char *path, const Buf *b) {
    FILE *f = fopen(path, "wb");
    if (f) {
        fwrite(b->p, 1, b->len, f);
        fclose(f);
    }
}
static int check(bool ok, const char *what) {
    if (!ok)
        printf("OASIS_TAGWRITE_FAIL %s\n", what);
    return ok ? 0 : 1;
}
/* The audio: what comes after the tags, the same bytes as before. */
static bool tail_same(const Buf *now, const uint8_t *audio, size_t n) { return now->len >= n && !memcmp(now->p + now->len - n, audio, n); }
static void vc_add(Buf *b, const char *comment) {
    add_le32(b, (uint32_t)strlen(comment));
    add(b, comment, strlen(comment));
}
static Buf flac_fixture(bool comment, uint32_t padding, bool picture_between, const uint8_t *audio, size_t audio_n) {
    Buf f = {0}, vc = {0};
    add(&f, "fLaC", 4);
    add_block_head(&f, false, 0, 34);
    for (int i = 0; i < 34; i++)
        add(&f, &(uint8_t){(uint8_t)(i * 7)}, 1);
    add_le32(&vc, 9);
    add(&vc, "reference", 9);
    add_le32(&vc, 3);
    vc_add(&vc, "TITLE=Hey Sugar");
    vc_add(&vc, "replaygain_track_gain=-1.00 dB");
    vc_add(&vc, "ARTIST=On");
    if (comment) {
        add_block_head(&f, false, 4, (uint32_t)vc.len);
        add(&f, vc.p, vc.len);
    }
    if (picture_between) {
        add_block_head(&f, false, 6, 1000);
        for (int i = 0; i < 1000; i++)
            add(&f, &(uint8_t){(uint8_t)(i * 13)}, 1);
    }
    add_block_head(&f, true, 1, padding);
    add_zeros(&f, padding);
    add(&f, audio, audio_n);
    free(vc.p);
    return f;
}
static bool has_bytes(const Buf *b, const void *bytes, size_t n) {
    for (size_t i = 0; i + n <= b->len; i++)
        if (!memcmp(b->p + i, bytes, n))
            return true;
    return false;
}
static bool count_key(const Buf *b, const char *key, int want) {
    int n = 0;
    for (size_t i = 0; i + strlen(key) <= b->len; i++)
        if (!strncasecmp((const char *)b->p + i, key, strlen(key)))
            n++;
    return n == want;
}
/* A FLAC of its tags and a little audio: `id3` bytes of an ID3v2 tag in front, `picture` bytes of one before the
 * comments, then those comments, the block saying there are `claimed` of them. */
static bool mqa_told(const char *dir, const char *name, const char *const *comments, int n, uint32_t claimed, uint32_t id3,
                     uint32_t picture) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    Buf f = {0}, vc = {0};
    if (id3) {
        add(&f, "ID3\x03\x00\x00", 6);
        add_syncsafe(&f, id3);
        add_zeros(&f, id3);
    }
    add(&f, "fLaC", 4);
    add_block_head(&f, false, 0, 34);
    add_zeros(&f, 34);
    if (picture) {
        add_block_head(&f, false, 6, picture);
        add_zeros(&f, picture);
    }
    add_le32(&vc, 9);
    add(&vc, "reference", 9);
    add_le32(&vc, claimed);
    for (int i = 0; i < n; i++)
        vc_add(&vc, comments[i]);
    add_block_head(&f, true, 4, (uint32_t)vc.len);
    add(&f, vc.p, vc.len);
    add_zeros(&f, 100);
    put_file(path, &f);
    free(vc.p);
    free(f.p);
    return tag_mqa(path);
}
static int mqa_self_test(const char *dir) {
    int bad = 0;
    char *lyrics = malloc(100001);
    if (!lyrics)
        return 1;
    memset(lyrics, 'x', 100000);
    memcpy(lyrics, "LYRICS=", 7);
    lyrics[100000] = 0;
#define TOLD(n, id3, picture, ...) mqa_told(dir, "mqa.flac", (const char *const[]){__VA_ARGS__}, n, n, id3, picture)
    bad += check(TOLD(2, 0, 0, "TITLE=Arcadia", "MQAENCODER=MQAEncode v1.1, 2.3.3+800"), "mqa: MQAENCODER");
    bad += check(TOLD(1, 0, 0, "mqaEncoder="), "mqa: MQAENCODER in any case, with nothing in it");
    bad += check(TOLD(2, 0, 0, "Encoder=mqaencode v1.1, 2.4.0+0", "TITLE=Arcadia"), "mqa: ENCODER naming MQAEncode");
    bad += check(TOLD(3, 0, 200000, "TITLE=Arcadia", lyrics, "MQAENCODER=x"), "mqa: after a picture and long lyrics");
    bad += check(TOLD(1, 3000, 0, "MQAENCODER=x"), "mqa: behind an ID3 tag");
    bad += check(!TOLD(2, 0, 0, "ENCODER=reference libFLAC 1.3.2", "TITLE=MQAENCODER=x"), "mqa: another encoder");
    bad += check(!TOLD(3, 0, 0, "COMMENT=ENCODER=MQAEncode", "MQAENCODERS=x", "MQAENCODER"), "mqa: names that are near it");
    bad += check(!mqa_told(dir, "mqa.flac", NULL, 0, 0, 0, 0), "mqa: no comments");
    bad += check(!mqa_told(dir, "mqa.flac", NULL, 0, 0xffffffffu, 0, 0), "mqa: a count past the block");
    bad += check(!mqa_told(dir, "mqa.mp3", (const char *const[]){"MQAENCODER=x"}, 1, 1, 0, 0), "mqa: not a FLAC by name");
#undef TOLD
    free(lyrics);
    char path[512];
    snprintf(path, sizeof(path), "%s/none.flac", dir);
    bad += check(!tag_mqa(path) && !tag_mqa(""), "mqa: no file");
    Buf zeros = {0}; /* "fLaC" and nothing but zeros: blocks with no end to them */
    add(&zeros, "fLaC", 4);
    add_zeros(&zeros, 100000);
    put_file(path, &zeros);
    bad += check(!tag_mqa(path), "mqa: a damaged file");
    free(zeros.p);
    if (!bad)
        puts("OASIS_MQA_TAGS_OK");
    return bad;
}
int tagwrite_self_test(const char *dir) {
    int bad = 0;
    char path[512];
    uint8_t audio[50000];
    for (size_t i = 0; i < sizeof(audio); i++)
        audio[i] = (uint8_t)(i * 2654435761u >> 13);
    audio[0] = 0xff, audio[1] = 0xf8; /* a FLAC frame's sync, for the look of it */
    TagGains both = {true, true, -6.39f, 0.950317f, -7.78f, 0.983215f}, got;
    bool copied;
    /* FLAC, a comment with room after it: in place, the same size, the old figure replaced */
    snprintf(path, sizeof(path), "%s/room.flac", dir);
    Buf f = flac_fixture(true, 400, false, audio, sizeof(audio)), now;
    put_file(path, &f);
    bad += check(tag_write_gains(path, &both, &copied) == TAGW_DONE && !copied, "flac in place");
    now = slurp(path);
    bad += check(now.len == f.len && tail_same(&now, audio, sizeof(audio)), "flac in place: size and audio");
    bad += check(count_key(&now, "REPLAYGAIN_TRACK_GAIN", 1) && count_key(&now, "TITLE=Hey Sugar", 1) && count_key(&now, "ARTIST=On", 1),
                 "flac in place: one figure, the rest kept");
    bad += check(tag_read_gains(path, &got) && got.track && got.album && got.tg > -6.4f && got.tg < -6.38f && got.ap > 0.9832f &&
                     got.ap < 0.9833f,
                 "flac in place: read back");
    free(now.p);
    /* and again, the figures changed: still in place, still one of each */
    TagGains again = {true, false, 1.5f, 0.5f, 0, 0};
    bad += check(tag_write_gains(path, &again, &copied) == TAGW_DONE && !copied && tag_read_gains(path, &got) &&
                     got.tg > 1.49f && got.tg < 1.51f && got.album && got.ag < -7.7f,
                 "flac again: the track pair replaced, the album kept");
    free(f.p);
    /* FLAC, no room: written again whole, its picture kept and padding to grow into */
    snprintf(path, sizeof(path), "%s/tight.flac", dir);
    f = flac_fixture(true, 10, true, audio, sizeof(audio));
    put_file(path, &f);
    bad += check(tag_write_gains(path, &both, &copied) == TAGW_DONE && copied, "flac copy");
    now = slurp(path);
    char temp[600];
    snprintf(temp, sizeof(temp), "%s.oasis-new", path);
    bad += check(tail_same(&now, audio, sizeof(audio)) && now.len > f.len + FLAC_PADDING / 2 && access(temp, F_OK) != 0,
                 "flac copy: audio, padding, no copy left");
    bad += check(tag_read_gains(path, &got) && got.track && got.album && count_key(&now, "TITLE=Hey Sugar", 1), "flac copy: read back");
    free(now.p);
    /* and now it has room: in place */
    bad += check(tag_write_gains(path, &again, &copied) == TAGW_DONE && !copied, "flac copy then in place");
    free(f.p);
    /* FLAC with no comment at all: one made after STREAMINFO */
    snprintf(path, sizeof(path), "%s/bare.flac", dir);
    f = flac_fixture(false, 300, false, audio, sizeof(audio));
    put_file(path, &f);
    bad += check(tag_write_gains(path, &both, &copied) == TAGW_DONE && tag_read_gains(path, &got) && got.track && got.album,
                 "flac with no comment");
    now = slurp(path);
    bad += check(tail_same(&now, audio, sizeof(audio)), "flac with no comment: audio");
    free(now.p);
    free(f.p);
    /* FLAC cut short: left alone */
    snprintf(path, sizeof(path), "%s/cut.flac", dir);
    f = flac_fixture(true, 400, false, audio, sizeof(audio));
    f.len = 60;
    put_file(path, &f);
    bad += check(tag_write_gains(path, &both, &copied) == TAGW_ODD, "flac cut short: odd");
    now = slurp(path);
    bad += check(now.len == 60 && !memcmp(now.p, f.p, 60), "flac cut short: untouched");
    free(now.p);
    free(f.p);
    /* MP3, ID3v2.3 with a UTF-16 figure as taggers write it, and room: in place */
    snprintf(path, sizeof(path), "%s/room.mp3", dir);
    Buf frames = {0};
    const char *title = "Obstacle 1";
    add(&frames, "TIT2", 4);
    add_be32(&frames, (uint32_t)(1 + strlen(title)));
    add_zeros(&frames, 2);
    add_zeros(&frames, 1);
    add(&frames, title, strlen(title));
    const char *desc = "replaygain_track_gain", *value = "-10.83 dB";
    Buf utf16 = {0};
    add(&utf16, "\x01\xff\xfe", 3);
    for (const char *c = desc; *c; c++)
        add(&utf16, (uint8_t[]){(uint8_t)*c, 0}, 2);
    add_zeros(&utf16, 2);
    add(&utf16, "\xff\xfe", 2);
    for (const char *c = value; *c; c++)
        add(&utf16, (uint8_t[]){(uint8_t)*c, 0}, 2);
    add(&frames, "TXXX", 4);
    add_be32(&frames, (uint32_t)utf16.len);
    add_zeros(&frames, 2);
    add(&frames, utf16.p, utf16.len);
    Buf m = {0};
    add(&m, "ID3\x03\x00\x00", 6);
    add_syncsafe(&m, (uint32_t)frames.len + 600);
    add(&m, frames.p, frames.len);
    add_zeros(&m, 600);
    add(&m, audio, sizeof(audio));
    put_file(path, &m);
    bad += check(tag_read_gains(path, &got) && got.track && got.tg < -10.8f && got.tg > -10.9f, "mp3 v2.3 utf-16 read");
    bad += check(tag_write_gains(path, &both, &copied) == TAGW_DONE && !copied, "mp3 in place");
    now = slurp(path);
    bad += check(now.len == m.len && tail_same(&now, audio, sizeof(audio)) && count_key(&now, title, 1), "mp3 in place: size, audio, title");
    bad += check(tag_read_gains(path, &got) && got.track && got.album && got.tg > -6.4f && got.tg < -6.38f, "mp3 in place: read back");
    bad += check(!has_bytes(&now, "r\0e\0p\0l\0a\0y\0", 12) && !has_bytes(&now, "-\0001\0000\0.\0008\0003", 12),
                 "mp3 in place: the old figure gone");
    free(now.p);
    free(m.p);
    /* MP3, ID3v2.4 with no room: a new copy, the tag grown */
    snprintf(path, sizeof(path), "%s/tight.mp3", dir);
    m = (Buf){0};
    add(&m, "ID3\x04\x00\x00", 6);
    add_syncsafe(&m, (uint32_t)(10 + 1 + strlen(title))); /* the one frame exactly: no padding */
    add(&m, "TIT2", 4);
    add_syncsafe(&m, (uint32_t)(1 + strlen(title)));
    add_zeros(&m, 2);
    add_zeros(&m, 1);
    add(&m, title, strlen(title));
    add(&m, audio, sizeof(audio));
    put_file(path, &m);
    bad += check(tag_write_gains(path, &both, &copied) == TAGW_DONE && copied, "mp3 v2.4 copy");
    now = slurp(path);
    bad += check(tail_same(&now, audio, sizeof(audio)) && tag_read_gains(path, &got) && got.track && got.album && count_key(&now, title, 1),
                 "mp3 v2.4 copy: audio, figures, title");
    free(now.p);
    free(m.p);
    /* MP3 with no tag: one put in front */
    snprintf(path, sizeof(path), "%s/bare.mp3", dir);
    m = (Buf){0};
    add(&m, audio, sizeof(audio));
    put_file(path, &m);
    bad += check(tag_write_gains(path, &both, &copied) == TAGW_DONE && copied && tag_read_gains(path, &got) && got.track && got.album,
                 "mp3 with no tag");
    now = slurp(path);
    bad += check(tail_same(&now, audio, sizeof(audio)), "mp3 with no tag: audio");
    free(now.p);
    free(m.p);
    /* MP3 unsynchronised: left alone */
    snprintf(path, sizeof(path), "%s/unsync.mp3", dir);
    m = (Buf){0};
    add(&m, "ID3\x03\x00\x80", 6);
    add_syncsafe(&m, (uint32_t)frames.len + 10);
    add(&m, frames.p, frames.len);
    add_zeros(&m, 10);
    add(&m, audio, 1000);
    put_file(path, &m);
    bad += check(tag_write_gains(path, &both, &copied) == TAGW_ODD, "mp3 unsynchronised: odd");
    now = slurp(path);
    bad += check(now.len == m.len && !memcmp(now.p, m.p, m.len), "mp3 unsynchronised: untouched");
    free(now.p);
    free(m.p);
    free(frames.p);
    free(utf16.p);
    snprintf(path, sizeof(path), "%s/song.m4a", dir);
    bad += check(tag_write_gains(path, &both, &copied) == TAGW_FORMAT && !tag_writable(path), "m4a: not written");
    bad += mqa_self_test(dir);
    if (!bad)
        puts("OASIS_TAGWRITE_OK flac mp3 in-place copy odd");
    return bad;
}
