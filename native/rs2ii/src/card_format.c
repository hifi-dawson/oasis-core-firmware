/* Format card (D292). See card_format.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "card_format.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/fs.h>
#include <sys/ioctl.h>
#include <sys/sysmacros.h>
#endif

#define SECTOR 512u

/* exFAT's up-case table, compressed as its specification allows (tools/upcase-gen.py): each character's capital, by
 * Unicode's simple mapping, and each run of characters that are their own capitals as 0xFFFF and its length. */
static const uint16_t UPCASE[] = {
#include "exfat_upcase.inc"
};
#define UPCASE_COUNT (sizeof(UPCASE) / sizeof(UPCASE[0]))

static void put16(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static void put32(uint8_t *p, uint32_t v) {
    put16(p, v);
    put16(p + 2, v >> 16);
}
static void put64(uint8_t *p, uint64_t v) {
    put32(p, (uint32_t)v);
    put32(p + 4, (uint32_t)(v >> 32));
}
static uint32_t get16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t get32(const uint8_t *p) { return get16(p) | get16(p + 2) << 16; }

/* ---- Where everything goes ---- */

/* The SD standard's boundary unit for a card this size, in sectors. */
static uint64_t boundary_for(uint64_t bytes) {
    return bytes <= CARD_FORMAT_SDHC ? 8192 : bytes <= (128ull << 30) ? 32768 : bytes <= (512ull << 30) ? 65536 : 131072;
}
bool card_format_layout(int fs, uint64_t bytes, CardLayout *out) {
    if (bytes < CARD_FORMAT_SMALLEST || bytes > CARD_FORMAT_LARGEST || (fs != CARD_FS_EXFAT && fs != CARD_FS_FAT32))
        return false;
    CardLayout g = {.fs = fs, .disk_sectors = bytes / SECTOR, .boundary = boundary_for(bytes)};
    g.part_start = g.boundary;
    uint64_t part = g.disk_sectors - g.part_start;
    if (part > 0xFFFFFFFFull) /* an MBR's reach */
        part = 0xFFFFFFFFull;
    g.part_sectors = part;
    uint64_t bu = g.boundary;
    if (fs == CARD_FS_FAT32) {
        /* 32 KiB clusters, the SD standard's for SDHC (and kept above, where FAT32 is the listener's choice); smaller
         * only where a small card would have too few clusters to be FAT32. */
        static const unsigned SC[] = {64, 32, 16, 8, 4, 2, 1};
        for (size_t i = 0; i < sizeof(SC) / sizeof(SC[0]); i++) {
            uint64_t sc = SC[i], fat = (part / sc + 2) * 4 / SECTOR + 1;
            /* Reserved sectors so the data area, after two FATs, starts on a boundary unit (at least 32, for the
             * boot sector, FSInfo and their copies). The count is 16 bits: past that the FATs grow to fill it. */
            uint64_t needed = (bu - (32 + 2 * fat) % bu) % bu, rsc = 32 + needed;
            if (rsc > 0xFFFF) {
                fat += needed / 2;
                rsc = 32;
            }
            if (part <= rsc + 2 * fat)
                continue;
            uint64_t clusters = (part - rsc - 2 * fat) / sc;
            if (clusters < 65525 + 16)
                continue;
            if (clusters > 0x0FFFFFF4)
                return false;
            g.cluster_sectors = (uint32_t)sc;
            g.clusters = (uint32_t)clusters;
            g.reserved = g.fat_offset = rsc;
            g.fat_sectors = fat;
            g.data_offset = rsc + 2 * fat;
            *out = g;
            return true;
        }
        return false;
    }
    /* 128 KiB clusters on SDXC cards, as the SD standard's; 32 KiB at 32 GiB or less (what Windows uses at that size);
     * 4 KiB below 256 MiB. The FAT half a boundary unit in, the cluster heap on a boundary unit. */
    uint64_t sc = bytes > CARD_FORMAT_SDHC ? 256 : bytes >= (256ull << 20) ? 64 : 8;
    uint64_t fat_offset = bu / 2, fat_length = (part / sc + 2) * 4 / SECTOR + 1;
    uint64_t heap = (fat_offset + fat_length + bu - 1) / bu * bu;
    if (part <= heap)
        return false;
    g.cluster_sectors = (uint32_t)sc;
    g.clusters = (uint32_t)((part - heap) / sc);
    g.reserved = 24;
    g.fat_offset = fat_offset;
    g.fat_sectors = fat_length;
    g.data_offset = heap;
    *out = g;
    return true;
}

/* ---- The label ---- */

/* The next code point of UTF-8, or -1 for a byte that isn't one (skipped). */
static long next_utf8(const unsigned char **s) {
    const unsigned char *p = *s;
    long c = *p++;
    int more = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
    if (more < 0) {
        *s = p;
        return -1;
    }
    if (more)
        c &= 0x3F >> more;
    for (int i = 0; i < more; i++) {
        if ((*p & 0xC0) != 0x80) {
            *s = p;
            return -1;
        }
        c = c << 6 | (*p++ & 0x3F);
    }
    *s = p;
    return c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF) ? -1 : c;
}
static size_t put_utf8(char *out, long c) {
    if (c < 0x80) {
        out[0] = (char)c;
        return 1;
    }
    if (c < 0x800) {
        out[0] = (char)(0xC0 | c >> 6);
        out[1] = (char)(0x80 | (c & 0x3F));
        return 2;
    }
    if (c < 0x10000) {
        out[0] = (char)(0xE0 | c >> 12);
        out[1] = (char)(0x80 | (c >> 6 & 0x3F));
        out[2] = (char)(0x80 | (c & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | c >> 18);
    out[1] = (char)(0x80 | (c >> 12 & 0x3F));
    out[2] = (char)(0x80 | (c >> 6 & 0x3F));
    out[3] = (char)(0x80 | (c & 0x3F));
    return 4;
}
/* The label as code points, at most 11 UTF-16 units: n of them in cp. */
static int label_points(const char *name, int fs, long cp[11]) {
    static const char BANNED[] = "\"*/:<>?\\|+,;=[]", FAT_KEPT[] = " !#$%&'()-@^_`{}~";
    int n = 0, units = 0;
    for (const unsigned char *s = (const unsigned char *)(name ? name : ""); *s;) {
        long c = next_utf8(&s);
        if (c < 0x20 || c == 0x7F || (c < 0x80 && strchr(BANNED, (int)c)))
            continue;
        if (fs == CARD_FS_FAT32) {
            if (c >= 0x80)
                continue;
            if (c >= 'a' && c <= 'z')
                c -= 'a' - 'A';
            if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr(FAT_KEPT, (int)c)))
                continue;
        }
        int u = c >= 0x10000 ? 2 : 1;
        if (units + u > 11)
            continue; /* as the Mac and Windows: a character that doesn't fit is left out, a later one may */
        cp[n++] = c;
        units += u;
    }
    int from = 0;
    while (from < n && cp[from] == ' ')
        from++;
    while (n > from && cp[n - 1] == ' ')
        n--;
    if (from)
        memmove(cp, cp + from, (size_t)(n - from) * sizeof(cp[0]));
    n -= from;
    if (!n) {
        static const char OASIS[] = "OASIS";
        for (n = 0; OASIS[n]; n++)
            cp[n] = OASIS[n];
    }
    return n;
}
void card_format_label(const char *name, int fs, char *out, size_t size) {
    long cp[11];
    int n = label_points(name, fs, cp);
    size_t at = 0;
    for (int i = 0; i < n && at + 5 <= size; i++)
        at += put_utf8(out + at, cp[i]);
    if (size)
        out[at < size ? at : size - 1] = 0;
}

/* ---- Which to offer ---- */

/* The profiles' cardFormat, as sync-spec/profiles has them (Mac PR 5): oasis-core-firmware and mtouch-os exFAT,
 * snowsky-os FAT32 but the SnowSky DISC exFAT. Others say nothing. */
static int profile_says(const char *id, const char *models) {
    if (!strcmp(id, "oasis-core-firmware") || !strcmp(id, "mtouch-os"))
        return CARD_FS_EXFAT;
    if (!strcmp(id, "snowsky-os")) {
        /* by model only when every SnowSky model the card names is the DISC */
        bool disc = models && strstr(models, "\"SnowSky DISC\""), other = models && strstr(models, "\"SnowSky Echo");
        return disc && !other ? CARD_FS_EXFAT : CARD_FS_FAT32;
    }
    return -1;
}
int card_format_default(const char *card_json, uint64_t bytes, bool exfat_here) {
    (void)bytes; /* this player's own profile says exFAT: by size never decides here */
    bool fat32 = false;
    char players[2048], models[2048] = "";
    if (card_json && card_format_json_member(card_json, "players", players, sizeof(players))) {
        if (!card_format_json_member(card_json, "models", models, sizeof(models)))
            models[0] = 0;
        for (const char *p = strchr(players, '"'); p; p = strchr(p, '"')) {
            const char *end = strchr(p + 1, '"');
            if (!end)
                break;
            char id[64];
            snprintf(id, sizeof(id), "%.*s", (int)(end - p - 1), p + 1);
            fat32 = fat32 || profile_says(id, models) == CARD_FS_FAT32;
            p = end + 1;
        }
    }
    return fat32 || !exfat_here ? CARD_FS_FAT32 : CARD_FS_EXFAT;
}

/* ---- Writing ---- */

static bool put_at(int fd, uint64_t offset, const void *data, size_t length) {
    const uint8_t *p = data;
    while (length) {
        ssize_t n = pwrite(fd, p, length, (off_t)offset);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        p += n;
        offset += (uint64_t)n;
        length -= (size_t)n;
    }
    return true;
}
typedef struct {
    void (*progress)(int, void *);
    void *user;
    uint64_t done, total;
    int said;
} Progress;
static void moved(Progress *g, uint64_t bytes) {
    g->done += bytes;
    int percent = g->total ? (int)(g->done * 100 / g->total) : 100;
    if (percent > 99)
        percent = 99; /* 100 once it is whole and flushed */
    if (g->progress && percent != g->said)
        g->progress(g->said = percent, g->user);
}
static bool zero_at(int fd, uint64_t offset, uint64_t length, Progress *g) {
    static uint8_t *zeros;
    enum { CHUNK = 1 << 20 };
    if (!zeros && !(zeros = calloc(1, CHUNK)))
        return false;
    while (length) {
        size_t n = length < CHUNK ? (size_t)length : CHUNK;
        if (!put_at(fd, offset, zeros, n))
            return false;
        offset += n;
        length -= n;
        moved(g, n);
    }
    return true;
}
/* Cylinder, head and sector for 255 heads and 63 sectors a track; past their reach, the top. */
static void chs(uint8_t *p, uint64_t lba) {
    uint64_t c = lba / (255 * 63), h = lba / 63 % 255, s = lba % 63 + 1;
    if (c > 1023) {
        c = 1023;
        h = 254;
        s = 63;
    }
    p[0] = (uint8_t)h;
    p[1] = (uint8_t)((s & 0x3F) | ((c >> 2) & 0xC0));
    p[2] = (uint8_t)(c & 0xFF);
}
static void dos_now(uint16_t *date, uint16_t *time_of_day) {
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    int year = t.tm_year + 1900 < 1980 ? 1980 : t.tm_year + 1900;
    *date = (uint16_t)((year - 1980) << 9 | (t.tm_mon + 1) << 5 | t.tm_mday);
    *time_of_day = (uint16_t)(t.tm_hour << 11 | t.tm_min << 5 | t.tm_sec / 2);
}
static bool write_fat32(int fd, const CardLayout *g, const char *label, uint32_t serial, Progress *pr) {
    uint64_t p = g->part_start * SECTOR;
    char vol[16];
    card_format_label(label, CARD_FS_FAT32, vol, sizeof(vol)); /* ASCII only */
    char padded[16];
    snprintf(padded, sizeof(padded), "%-11.11s", vol);
    /* The reserved sectors, both FATs and the root folder's cluster start empty. */
    if (!zero_at(fd, p, (g->data_offset + g->cluster_sectors) * SECTOR, pr))
        return false;
    uint8_t boot[SECTOR] = {0xEB, 0x58, 0x90}, info[SECTOR] = {0}, third[SECTOR] = {0};
    memcpy(boot + 3, "MSWIN4.1", 8);
    put16(boot + 11, SECTOR);
    boot[13] = (uint8_t)g->cluster_sectors;
    put16(boot + 14, (uint32_t)g->reserved);
    boot[16] = 2;    /* FATs */
    boot[21] = 0xF8; /* a fixed disk, as SD cards say */
    put16(boot + 24, 63);
    put16(boot + 26, 255);
    put32(boot + 28, (uint32_t)g->part_start);
    put32(boot + 32, (uint32_t)g->part_sectors);
    put32(boot + 36, (uint32_t)g->fat_sectors);
    put32(boot + 44, 2); /* the root folder's cluster */
    put16(boot + 48, 1); /* FSInfo */
    put16(boot + 50, 6); /* the boot sector's copy */
    boot[64] = 0x80;
    boot[66] = 0x29;
    put32(boot + 67, serial);
    memcpy(boot + 71, padded, 11);
    memcpy(boot + 82, "FAT32   ", 8);
    boot[90] = 0xEB; /* no system on it: a jump to itself where the code would be */
    boot[91] = 0xFE;
    boot[510] = 0x55;
    boot[511] = 0xAA;
    put32(info, 0x41615252);
    put32(info + 484, 0x61417272);
    put32(info + 488, g->clusters - 1); /* free: all but the root folder's */
    put32(info + 492, 3);
    put32(info + 508, 0xAA550000);
    put32(third + 508, 0xAA550000);
    for (uint64_t at = 0; at <= 6; at += 6)
        if (!put_at(fd, p + at * SECTOR, boot, SECTOR) || !put_at(fd, p + (at + 1) * SECTOR, info, SECTOR) ||
            !put_at(fd, p + (at + 2) * SECTOR, third, SECTOR))
            return false;
    uint8_t fat[SECTOR] = {0};
    put32(fat, 0x0FFFFFF8);
    put32(fat + 4, 0x0FFFFFFF);
    put32(fat + 8, 0x0FFFFFFF); /* the root folder: one cluster */
    if (!put_at(fd, p + g->reserved * SECTOR, fat, SECTOR) || !put_at(fd, p + (g->reserved + g->fat_sectors) * SECTOR, fat, SECTOR))
        return false;
    uint8_t root[SECTOR] = {0};
    uint16_t date, tod;
    dos_now(&date, &tod);
    memcpy(root, padded, 11);
    root[11] = 0x08; /* the volume's label */
    put16(root + 22, tod);
    put16(root + 24, date);
    return put_at(fd, p + g->data_offset * SECTOR, root, SECTOR);
}
static uint32_t table_sum(const uint8_t *b, size_t n) {
    uint32_t sum = 0;
    for (size_t i = 0; i < n; i++)
        sum = ((sum & 1) ? 0x80000000u : 0) + (sum >> 1) + b[i];
    return sum;
}
static bool write_exfat(int fd, const CardLayout *g, const char *label, uint32_t serial, Progress *pr) {
    uint64_t p = g->part_start * SECTOR, cb = (uint64_t)g->cluster_sectors * SECTOR;
    size_t upcase_bytes = UPCASE_COUNT * 2;
    uint8_t *upcase = malloc(upcase_bytes + SECTOR);
    if (!upcase)
        return false;
    memset(upcase, 0, upcase_bytes + SECTOR);
    for (size_t i = 0; i < UPCASE_COUNT; i++)
        put16(upcase + 2 * i, UPCASE[i]);
    uint64_t bitmap_bytes = ((uint64_t)g->clusters + 7) / 8;
    uint32_t bitmap_clusters = (uint32_t)((bitmap_bytes + cb - 1) / cb), upcase_clusters = (uint32_t)((upcase_bytes + cb - 1) / cb);
    uint32_t bitmap_at = 2, upcase_at = bitmap_at + bitmap_clusters, root_at = upcase_at + upcase_clusters;
    uint32_t used = bitmap_clusters + upcase_clusters + 1;
    /* The boot regions and the FAT start empty, and so do the bitmap's, the table's and the root folder's clusters. */
    bool ok = zero_at(fd, p, (g->fat_offset + g->fat_sectors) * SECTOR, pr) &&
              zero_at(fd, p + g->data_offset * SECTOR, (uint64_t)used * cb, pr);
    uint8_t region[12 * SECTOR] = {0}, *boot = region;
    boot[0] = 0xEB;
    boot[1] = 0x76;
    boot[2] = 0x90;
    memcpy(boot + 3, "EXFAT   ", 8);
    put64(boot + 64, g->part_start);
    put64(boot + 72, g->part_sectors);
    put32(boot + 80, (uint32_t)g->fat_offset);
    put32(boot + 84, (uint32_t)g->fat_sectors);
    put32(boot + 88, (uint32_t)g->data_offset);
    put32(boot + 92, g->clusters);
    put32(boot + 96, root_at);
    put32(boot + 100, serial);
    put16(boot + 104, 0x0100); /* revision 1.00 */
    boot[108] = 9;             /* 512-byte sectors */
    int shift = 0;
    while ((1u << shift) < g->cluster_sectors)
        shift++;
    boot[109] = (uint8_t)shift;
    boot[110] = 1; /* one FAT */
    boot[111] = 0x80;
    boot[112] = (uint8_t)(used * 100ull / g->clusters > 100 ? 100 : used * 100ull / g->clusters);
    memset(boot + 120, 0xF4, 510 - 120);
    boot[510] = 0x55;
    boot[511] = 0xAA;
    /* The eight extended boot sectors carry only their signature; the OEM parameters and the reserved sector stay
     * empty; the twelfth sector is the region's checksum, again and again. */
    for (int i = 1; i <= 8; i++)
        put32(region + i * SECTOR + 508, 0xAA550000);
    uint32_t sum = 0;
    for (size_t i = 0; i < 11 * SECTOR; i++) {
        if (i == 106 || i == 107 || i == 112)
            continue;
        sum = ((sum & 1) ? 0x80000000u : 0) + (sum >> 1) + region[i];
    }
    for (size_t i = 0; i < SECTOR; i += 4)
        put32(region + 11 * SECTOR + i, sum);
    ok = ok && put_at(fd, p, region, sizeof(region)) && put_at(fd, p + 12 * SECTOR, region, sizeof(region));
    /* The FAT: its first two entries, then each of the three as one run of clusters. */
    size_t fat_bytes = ((size_t)(root_at + 1) * 4 + SECTOR - 1) / SECTOR * SECTOR;
    uint8_t *fat = calloc(1, fat_bytes);
    size_t bits_bytes = ((size_t)(used + 7) / 8 + SECTOR - 1) / SECTOR * SECTOR;
    uint8_t *bits = calloc(1, bits_bytes);
    ok = ok && fat && bits;
    if (ok) {
        put32(fat, 0xFFFFFFF8);
        put32(fat + 4, 0xFFFFFFFF);
        const uint32_t runs[3][2] = {{bitmap_at, bitmap_clusters}, {upcase_at, upcase_clusters}, {root_at, 1}};
        for (int r = 0; r < 3; r++)
            for (uint32_t c = runs[r][0]; c < runs[r][0] + runs[r][1]; c++)
                put32(fat + (size_t)c * 4, c == runs[r][0] + runs[r][1] - 1 ? 0xFFFFFFFF : c + 1);
        for (uint32_t i = 0; i < used; i++)
            bits[i / 8] |= (uint8_t)(1 << (i % 8));
    }
#define CLUSTER(c) (p + g->data_offset * SECTOR + (uint64_t)((c) - 2) * cb)
    ok = ok && put_at(fd, p + g->fat_offset * SECTOR, fat, fat_bytes) && put_at(fd, CLUSTER(bitmap_at), bits, bits_bytes) &&
         put_at(fd, CLUSTER(upcase_at), upcase, (upcase_bytes + SECTOR - 1) / SECTOR * SECTOR);
    uint8_t root[SECTOR] = {0};
    long cp[11];
    int n = label_points(label, CARD_FS_EXFAT, cp), at = 0, units = 0;
    root[0] = 0x83; /* the volume's label, in UTF-16 */
    for (int i = 0; i < n; i++)
        if (cp[i] >= 0x10000) {
            long v = cp[i] - 0x10000;
            put16(root + 2 + 2 * units++, (uint32_t)(0xD800 + (v >> 10)));
            put16(root + 2 + 2 * units++, (uint32_t)(0xDC00 + (v & 0x3FF)));
        } else
            put16(root + 2 + 2 * units++, (uint32_t)cp[i]);
    root[1] = (uint8_t)units;
    at = 32;
    root[at] = 0x81; /* the allocation bitmap */
    put32(root + at + 20, bitmap_at);
    put64(root + at + 24, bitmap_bytes);
    at += 32;
    root[at] = 0x82; /* the up-case table */
    put32(root + at + 4, table_sum(upcase, upcase_bytes));
    put32(root + at + 20, upcase_at);
    put64(root + at + 24, upcase_bytes);
    ok = ok && put_at(fd, CLUSTER(root_at), root, SECTOR);
#undef CLUSTER
    free(upcase);
    free(fat);
    free(bits);
    return ok;
}
bool card_format_write(int fd, uint64_t bytes, int fs, const char *label, uint32_t serial, uint32_t disk_signature,
                       void (*progress)(int percent, void *user), void *user) {
    CardLayout g;
    if (!card_format_layout(fs, bytes, &g))
        return false;
    uint64_t disk_end = g.disk_sectors * SECTOR, start = g.part_start * SECTOR;
    /* What a reader could still find of what was there: the old table and boot sectors at the start, and a GPT's copy
     * at the end. */
    uint64_t tail = disk_end - start - SECTOR < (1u << 20) ? disk_end - start - SECTOR : (1u << 20);
    tail = tail / SECTOR * SECTOR;
    uint64_t own = fs == CARD_FS_FAT32 ? (g.data_offset + g.cluster_sectors) * SECTOR
                                       : (g.fat_offset + g.fat_sectors) * SECTOR + 64ull * g.cluster_sectors * SECTOR;
    Progress pr = {progress, user, 0, start + tail + own, -1};
    bool ok = zero_at(fd, 0, start, &pr) && zero_at(fd, disk_end - tail, tail, &pr);
    ok = ok && (fs == CARD_FS_FAT32 ? write_fat32(fd, &g, label, serial, &pr) : write_exfat(fd, &g, label, serial, &pr));
    /* The partition table last: a format cut short leaves no table pointing at half a file system. */
    uint8_t mbr[SECTOR] = {0}, *e = mbr + 446;
    put32(mbr + 440, disk_signature);
    e[0] = 0x00; /* not active */
    chs(e + 1, g.part_start);
    e[4] = fs == CARD_FS_FAT32 ? 0x0C : 0x07; /* FAT32 (LBA), exFAT */
    chs(e + 5, g.part_start + g.part_sectors - 1);
    put32(e + 8, (uint32_t)g.part_start);
    put32(e + 12, (uint32_t)g.part_sectors);
    mbr[510] = 0x55;
    mbr[511] = 0xAA;
    ok = ok && put_at(fd, 0, mbr, SECTOR) && !fsync(fd);
    if (ok && progress)
        progress(100, user);
    return ok;
}

/* ---- Reading what is there ---- */

static bool read_at(int fd, uint64_t offset, void *out, size_t length) {
    uint8_t *p = out;
    while (length) {
        ssize_t n = pread(fd, p, length, (off_t)offset);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        p += n;
        offset += (uint64_t)n;
        length -= (size_t)n;
    }
    return true;
}
static void ascii_label(const uint8_t *name, char *out, size_t size) {
    size_t n = 0;
    for (int i = 0; i < 11 && n + 1 < size; i++)
        if (name[i] >= 0x20 && name[i] < 0x7F)
            out[n++] = (char)name[i];
    while (n && out[n - 1] == ' ')
        n--;
    if (size)
        out[n] = 0;
}
bool card_format_read(int fd, uint32_t *disk_signature, int *fs, char *label, size_t size) {
    uint8_t s[SECTOR];
    if (size)
        label[0] = 0;
    *fs = -1;
    if (!read_at(fd, 0, s, SECTOR))
        return false;
    *disk_signature = get32(s + 440);
    uint64_t start = 0;
    bool boot_here = !memcmp(s + 3, "EXFAT   ", 8) || !memcmp(s + 82, "FAT32   ", 8) || !memcmp(s + 54, "FAT1", 4);
    if (!boot_here && s[510] == 0x55 && s[511] == 0xAA && get32(s + 446 + 8))
        start = get32(s + 446 + 8);
    uint8_t b[SECTOR];
    if (!read_at(fd, start * SECTOR, b, SECTOR) || b[510] != 0x55 || b[511] != 0xAA)
        return false;
    enum { MOST = 64 * 1024 };
    uint8_t *dir = malloc(MOST);
    if (!dir)
        return false;
    bool found = false;
    if (!memcmp(b + 3, "EXFAT   ", 8)) {
        *fs = CARD_FS_EXFAT;
        unsigned bps = 1u << (b[108] & 15), spc = 1u << (b[109] & 31);
        uint64_t heap = get32(b + 88), root = get32(b + 96);
        size_t length = (uint64_t)bps * spc < MOST ? bps * spc : MOST;
        found = true;
        if (root >= 2 && read_at(fd, (start + heap) * bps + (root - 2) * (uint64_t)bps * spc, dir, length))
            for (size_t i = 0; i + 32 <= length && dir[i]; i += 32)
                if (dir[i] == 0x83) {
                    size_t n = 0;
                    for (int k = 0; k < dir[i + 1] && k < 11; k++) {
                        long c = (long)get16(dir + i + 2 + 2 * k);
                        if (c >= 0xD800 && c < 0xDC00 && k + 1 < dir[i + 1]) {
                            long lo = (long)get16(dir + i + 4 + 2 * k);
                            c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
                            k++;
                        }
                        if (n + 5 < size)
                            n += put_utf8(label + n, c);
                    }
                    if (size)
                        label[n] = 0;
                    break;
                }
    } else if (!memcmp(b + 82, "FAT32   ", 8) || !memcmp(b + 54, "FAT1", 4)) {
        bool fat32 = !memcmp(b + 82, "FAT32   ", 8);
        *fs = fat32 ? CARD_FS_FAT32 : -1;
        unsigned bps = get16(b + 11), spc = b[13];
        uint64_t rsc = get16(b + 14), fats = b[16], fat_size = fat32 ? get32(b + 36) : get16(b + 22);
        uint64_t root_entries = get16(b + 17), root_dir = start + rsc + fats * fat_size;
        uint64_t data = root_dir + (root_entries * 32 + bps - 1) / (bps ? bps : 1);
        uint64_t at = fat32 ? (data + (get32(b + 44) - 2) * spc) * bps : root_dir * bps;
        size_t length = fat32 ? ((uint64_t)bps * spc < MOST ? bps * spc : MOST) : (root_entries * 32 < MOST ? root_entries * 32 : MOST);
        found = bps >= 512;
        ascii_label(b + (fat32 ? 71 : 43), label, size); /* the boot sector's, unless the folder has its own */
        if (!strcmp(label, "NO NAME"))
            label[0] = 0;
        if (found && read_at(fd, at, dir, length))
            for (size_t i = 0; i + 32 <= length && dir[i]; i += 32)
                if (dir[i] != 0xE5 && (dir[i + 11] & 0x3F) == 0x08) {
                    ascii_label(dir + i, label, size);
                    break;
                }
    }
    free(dir);
    return found;
}

/* ---- The guards ---- */

static void join(char *out, size_t size, const char *a, const char *b) { snprintf(out, size, "%s/%s", a, b); }
/* The first line of a small file, its end trimmed. */
static bool read_text(const char *path, char *out, size_t size) {
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    if (!fgets(out, (int)size, f))
        out[0] = 0;
    fclose(f);
    size_t n = strlen(out);
    while (n && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' '))
        out[--n] = 0;
    return true;
}
/* Whether a device's name is the disk's or one of its partitions' ("mmcblk1", "mmcblk1p2"). */
static bool of_disk(const char *name, const char *disk) {
    size_t n = strlen(disk);
    if (strncmp(name, disk, n))
        return false;
    if (!name[n])
        return true;
    if (name[n] != 'p' || !name[n + 1])
        return false;
    for (const char *s = name + n + 1; *s; s++)
        if (*s < '0' || *s > '9')
            return false;
    return true;
}
static const char *base_of(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}
/* /proc/self/mountinfo escapes a space as \040. */
static void unescape(char *s) {
    char *o = s;
    for (; *s; s++)
        if (s[0] == '\\' && s[1] >= '0' && s[1] <= '3' && s[2] >= '0' && s[2] <= '7' && s[3] >= '0' && s[3] <= '7') {
            *o++ = (char)((s[1] - '0') << 6 | (s[2] - '0') << 3 | (s[3] - '0'));
            s += 3;
        } else
            *o++ = *s;
    *o = 0;
}
/* Whether the player's image has an Oasis of its own, by the two files its launcher looks for before it starts that
 * one (D331), neither of them empty. */
static bool oasis_in_image(const char *folder) {
    static const char *const FILES[] = {"oasis-ui", "run-oasis.sh"};
    char path[1024];
    struct stat st;
    for (size_t i = 0; folder && i < sizeof(FILES) / sizeof(FILES[0]); i++) {
        join(path, sizeof(path), folder, FILES[i]);
        if (stat(path, &st) || !S_ISREG(st.st_mode) || !st.st_size)
            return false;
    }
    return folder != NULL;
}
#define FAIL(code, ...)                                                                                                \
    do {                                                                                                               \
        if (size)                                                                                                      \
            snprintf(detail, size, __VA_ARGS__);                                                                       \
        return code;                                                                                                   \
    } while (0)
bool card_format_on_card(const char *path, const char *card_root) {
    size_t n = strlen(card_root);
    return path && !strncmp(path, card_root, n) && path[n] == '/';
}
int card_format_check(const CardFormatPlaces *p, CardFormatCard *c, char *detail, size_t size) {
    char path[1024], text[256];
    memset(c, 0, sizeof(*c));
    if (size)
        detail[0] = 0;
    if (p->oasis_on_card && !oasis_in_image(p->oasis_image)) /* D333: with one there, the player starts that */
        FAIL(CARD_FORMAT_OASIS_ON_CARD, "Oasis runs from this player's card, and its image has none");
    /* The block device of the slot, by the host it hangs from, as card.c finds it: only one may answer. */
    join(path, sizeof(path), p->sys, "block");
    DIR *d = opendir(path);
    if (!d)
        FAIL(CARD_FORMAT_UNSURE, "no %s", path);
    int found = 0;
    for (struct dirent *e; (e = readdir(d));) {
        char link[256];
        if (strncmp(e->d_name, "mmcblk", 6) || strstr(e->d_name, "boot") || strstr(e->d_name, "rpmb"))
            continue;
        snprintf(path, sizeof(path), "%s/block/%s/device", p->sys, e->d_name);
        ssize_t n = readlink(path, link, sizeof(link) - 1);
        if (n <= 0)
            continue;
        link[n] = 0;
        if (!p->host || !p->host[0] || !strstr(link, p->host))
            continue;
        if (found++ == 0)
            snprintf(c->disk, sizeof(c->disk), "%.31s", e->d_name);
    }
    closedir(d);
    if (!found)
        FAIL(CARD_FORMAT_NO_CARD, "no block device on %s", p->host ? p->host : "?");
    if (found > 1)
        FAIL(CARD_FORMAT_UNSURE, "%d block devices on %s", found, p->host);
    snprintf(c->node, sizeof(c->node), "%s/%s", p->dev, c->disk);
    char sysdisk[300];
    snprintf(sysdisk, sizeof(sysdisk), "%s/block/%s", p->sys, c->disk);
    /* An SD card, not eMMC: the MMC core's own word for what answered on the slot. */
    snprintf(path, sizeof(path), "%s/device/type", sysdisk);
    if (!read_text(path, text, sizeof(text)))
        FAIL(CARD_FORMAT_UNSURE, "no %s", path);
    if (strcmp(text, "SD"))
        FAIL(CARD_FORMAT_NOT_SD, "%s says %s, not SD", c->disk, text);
    snprintf(path, sizeof(path), "%s/device/cid", sysdisk);
    if (!read_text(path, c->cid, sizeof(c->cid)) || !c->cid[0])
        FAIL(CARD_FORMAT_UNSURE, "%s has no CID", c->disk);
    snprintf(path, sizeof(path), "%s/device/name", sysdisk);
    read_text(path, c->name, sizeof(c->name));
    snprintf(path, sizeof(path), "%s/device/manfid", sysdisk);
    if (read_text(path, text, sizeof(text)))
        c->maker = (unsigned)strtoul(text, NULL, 0);
    snprintf(path, sizeof(path), "%s/dev", sysdisk);
    if (!read_text(path, text, sizeof(text)) || sscanf(text, "%u:%u", &c->major, &c->minor) != 2)
        FAIL(CARD_FORMAT_UNSURE, "%s has no device numbers", c->disk);
    snprintf(path, sizeof(path), "%s/ro", sysdisk);
    if (!read_text(path, text, sizeof(text)))
        FAIL(CARD_FORMAT_UNSURE, "no %s", path);
    c->read_only = strcmp(text, "0") != 0;
    if (c->read_only && !p->read_only_ok)
        FAIL(CARD_FORMAT_LOCKED, "%s is read-only", c->disk);
    snprintf(path, sizeof(path), "%s/queue/logical_block_size", sysdisk);
    if (!read_text(path, text, sizeof(text)) || strcmp(text, "512"))
        FAIL(CARD_FORMAT_SIZE, "%s's sectors are %s bytes", c->disk, text);
    snprintf(path, sizeof(path), "%s/size", sysdisk);
    if (!read_text(path, text, sizeof(text)))
        FAIL(CARD_FORMAT_UNSURE, "no %s", path);
    c->bytes = strtoull(text, NULL, 10) * 512;
    if (c->bytes < CARD_FORMAT_SMALLEST || c->bytes > CARD_FORMAT_LARGEST)
        FAIL(CARD_FORMAT_SIZE, "%s is %llu bytes", c->disk, (unsigned long long)c->bytes);
    /* Its partitions' numbers, to know them however a mount names them. */
    unsigned numbers[33][2] = {{c->major, c->minor}};
    int count = 1;
    if ((d = opendir(sysdisk))) {
        for (struct dirent *e; count < 33 && (e = readdir(d));) {
            if (!of_disk(e->d_name, c->disk) || !strcmp(e->d_name, c->disk))
                continue;
            snprintf(path, sizeof(path), "%s/%s/dev", sysdisk, e->d_name);
            if (read_text(path, text, sizeof(text)) && sscanf(text, "%u:%u", &numbers[count][0], &numbers[count][1]) == 2)
                count++;
        }
        closedir(d);
    }
    if (p->lent)
        FAIL(CARD_FORMAT_LENT, "the card is with a computer");
    /* Nothing of it in use but the card's own mount. */
    FILE *f = fopen(p->mountinfo, "r");
    if (!f)
        FAIL(CARD_FORMAT_UNSURE, "no %s", p->mountinfo);
    char line[2048];
    while (fgets(line, sizeof(line), f)) {
        unsigned major, minor;
        char point[1024], source[512] = "";
        if (sscanf(line, "%*s %*s %u:%u %*s %1023s", &major, &minor, point) != 3)
            continue;
        const char *dash = strstr(line, " - ");
        if (dash && sscanf(dash + 3, "%*s %511s", source) != 1)
            source[0] = 0;
        unescape(point);
        bool ours = of_disk(base_of(source), c->disk);
        for (int i = 0; !ours && i < count; i++)
            ours = major == numbers[i][0] && minor == numbers[i][1];
        if (!ours)
            continue;
        if (strcmp(point, p->card_root)) {
            fclose(f);
            FAIL(CARD_FORMAT_IN_USE, "%s is mounted at %s", source[0] ? source : c->disk, point);
        }
        c->mounted = true;
    }
    fclose(f);
    if ((f = fopen(p->swaps, "r"))) {
        size_t root_len = strlen(p->card_root);
        while (fgets(line, sizeof(line), f)) {
            char what[512];
            if (sscanf(line, "%511s", what) != 1 || !strcmp(what, "Filename"))
                continue;
            if (of_disk(base_of(what), c->disk) || (!strncmp(what, p->card_root, root_len) && what[root_len] == '/')) {
                fclose(f);
                FAIL(CARD_FORMAT_IN_USE, "swap on %s", what);
            }
        }
        fclose(f);
    }
    /* Lent through any USB gadget's mass storage, whatever Oasis believes. */
    snprintf(path, sizeof(path), "%s/kernel/config/usb_gadget", p->sys);
    if ((d = opendir(path))) {
        for (struct dirent *gadget; (gadget = readdir(d));) {
            if (gadget->d_name[0] == '.')
                continue;
            char functions[1400];
            snprintf(functions, sizeof(functions), "%s/%s/functions", path, gadget->d_name);
            DIR *fd = opendir(functions);
            for (struct dirent *fn; fd && (fn = readdir(fd));) {
                if (strncmp(fn->d_name, "mass_storage.", 13))
                    continue;
                char function[1700];
                snprintf(function, sizeof(function), "%s/%s", functions, fn->d_name);
                DIR *ld = opendir(function);
                for (struct dirent *lun; ld && (lun = readdir(ld));) {
                    char file[2000], held[256];
                    if (strncmp(lun->d_name, "lun.", 4))
                        continue;
                    snprintf(file, sizeof(file), "%s/%s/file", function, lun->d_name);
                    if (read_text(file, held, sizeof(held)) && held[0] && of_disk(base_of(held), c->disk)) {
                        if (size) /* said while the names are still there */
                            snprintf(detail, size, "%s is in %s's %s", held, gadget->d_name, fn->d_name);
                        closedir(ld);
                        closedir(fd);
                        closedir(d);
                        return CARD_FORMAT_LENT;
                    }
                }
                if (ld)
                    closedir(ld);
            }
            if (fd)
                closedir(fd);
        }
        closedir(d);
    }
    if (card_format_on_card(p->self_exe, p->card_root))
        FAIL(CARD_FORMAT_OASIS_ON_CARD, "Oasis runs from %s", p->self_exe);
    if ((f = fopen(p->filesystems, "r"))) {
        while (fgets(line, sizeof(line), f)) {
            char *last = strrchr(line, '\t');
            last = last ? last + 1 : line;
            last[strcspn(last, " \r\n")] = 0;
            c->exfat = c->exfat || !strcmp(last, "exfat");
            c->fat32 = c->fat32 || !strcmp(last, "vfat");
        }
        fclose(f);
    }
    if (!c->exfat && !c->fat32)
        FAIL(CARD_FORMAT_NO_FS, "this kernel mounts neither exFAT nor FAT32");
    return CARD_FORMAT_OK;
}
int card_format_open(const CardFormatPlaces *p, const CardFormatCard *want, int *why, char *detail, size_t size) {
    CardFormatCard now;
    *why = card_format_check(p, &now, detail, size);
    if (*why != CARD_FORMAT_OK)
        return -1;
#undef FAIL
#define FAIL(code, ...)                                                                                                \
    do {                                                                                                               \
        if (size)                                                                                                      \
            snprintf(detail, size, __VA_ARGS__);                                                                       \
        *why = code;                                                                                                   \
        return -1;                                                                                                     \
    } while (0)
    if (strcmp(now.disk, want->disk) || now.major != want->major || now.minor != want->minor || now.bytes != want->bytes ||
        strcmp(now.cid, want->cid))
        FAIL(CARD_FORMAT_CHANGED, "%s %u:%u %llu %s, confirmed %s %u:%u %llu %s", now.disk, now.major, now.minor,
             (unsigned long long)now.bytes, now.cid, want->disk, want->major, want->minor, (unsigned long long)want->bytes, want->cid);
    if (now.mounted)
        FAIL(CARD_FORMAT_IN_USE, "still mounted at %s", p->card_root);
    bool image = false;
#ifdef CARD_FORMAT_TEST
    image = p->image;
#endif
    /* Exclusive: the kernel refuses it while any partition of the disk is mounted or held. Each write on the card
     * before the next (O_DSYNC), so what the progress says has happened, and no long flush waits at the end. */
    int fd = open(now.node, (p->read_only_ok ? O_RDONLY : O_RDWR | O_DSYNC) | O_CLOEXEC | (image ? 0 : O_EXCL));
    if (fd < 0)
        FAIL(errno == EBUSY ? CARD_FORMAT_IN_USE : CARD_FORMAT_UNSURE, "%s: %s", now.node, strerror(errno));
    struct stat st;
    bool same = !fstat(fd, &st);
    if (image)
        same = same && S_ISREG(st.st_mode) && (uint64_t)st.st_size == now.bytes;
    else {
#ifdef __linux__
        uint64_t length = 0;
        int sector = 0;
        same = same && S_ISBLK(st.st_mode) && major(st.st_rdev) == now.major && minor(st.st_rdev) == now.minor &&
               !ioctl(fd, BLKGETSIZE64, &length) && length == now.bytes && !ioctl(fd, BLKSSZGET, &sector) && sector == 512;
#else
        same = false;
#endif
    }
    if (!same) {
        close(fd);
        FAIL(CARD_FORMAT_UNSURE, "%s is not the block device %u:%u of %llu bytes", now.node, now.major, now.minor,
             (unsigned long long)now.bytes);
    }
    return fd;
#undef FAIL
}
const char *card_format_maker(unsigned manfid) {
    /* The SD Association's manufacturer IDs as Linux and card readers commonly show them. */
    switch (manfid) {
    case 0x01: return "Panasonic";
    case 0x02: return "Toshiba";
    case 0x03: return "SanDisk";
    case 0x1b: return "Samsung";
    case 0x1d: return "ADATA";
    case 0x27: return "Phison";
    case 0x28: return "Lexar";
    case 0x41: return "Kingston";
    case 0x74: return "Transcend";
    case 0x76: return "Patriot";
    case 0x82: return "Sony";
    case 0x9f: return "Kingston";
    default: return "";
    }
}

/* ---- JSON, enough to keep the card's set-up ---- */

static const char *ws(const char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')
        s++;
    return s;
}
static const char *skip_string(const char *s) {
    for (s++; *s; s++)
        if (*s == '\\') {
            if (!*++s)
                return NULL;
        } else if (*s == '"')
            return s + 1;
    return NULL;
}
static const char *skip_value(const char *s) {
    s = ws(s);
    if (*s == '"')
        return skip_string(s);
    if (*s == '{' || *s == '[') {
        int depth = 0;
        while (*s) {
            if (*s == '"') {
                if (!(s = skip_string(s)))
                    return NULL;
                continue;
            }
            if (*s == '{' || *s == '[')
                depth++;
            else if ((*s == '}' || *s == ']') && --depth == 0)
                return s + 1;
            s++;
        }
        return NULL;
    }
    const char *start = s;
    while (*s && !strchr(",}] \t\r\n", *s))
        s++;
    return s > start ? s : NULL;
}
/* Each top-level member in turn: false from each stops it; false when the text isn't an object. */
typedef bool (*member_fn)(const char *key, size_t key_length, const char *value, const char *value_end, void *user);
static bool members(const char *json, member_fn each, void *user) {
    const char *s = ws(json ? json : "");
    if (*s++ != '{')
        return false;
    s = ws(s);
    if (*s == '}')
        return true;
    for (;;) {
        if (*s != '"')
            return false;
        const char *key_end = skip_string(s);
        if (!key_end)
            return false;
        const char *v = ws(key_end);
        if (*v++ != ':')
            return false;
        v = ws(v);
        const char *v_end = skip_value(v);
        if (!v_end)
            return false;
        if (!each(s + 1, (size_t)(key_end - s - 2), v, v_end, user))
            return true;
        s = ws(v_end);
        if (*s == '}')
            return true;
        if (*s++ != ',')
            return false;
        s = ws(s);
    }
}
typedef struct {
    const char *key;
    char *out;
    size_t size;
    bool found;
} Find;
static bool find_member(const char *k, size_t n, const char *v, const char *end, void *user) {
    Find *f = user;
    if (strlen(f->key) != n || strncmp(k, f->key, n))
        return true;
    size_t length = (size_t)(end - v);
    f->found = length < f->size;
    if (f->found) {
        memcpy(f->out, v, length);
        f->out[length] = 0;
    }
    return false;
}
bool card_format_json_member(const char *json, const char *key, char *out, size_t size) {
    Find f = {key, out, size, false};
    return members(json, find_member, &f) && f.found;
}
typedef struct {
    char *out;
    size_t size, at;
    int count;
    bool fits;
} Copy;
static bool copy_member(const char *k, size_t n, const char *v, const char *end, void *user) {
    Copy *c = user;
    /* What the Mac clears (CardFormat.swift: lastSync, answeredRequest and checkStep), left out as its encoder does. */
    static const char *const CLEARED[] = {"lastSync", "answeredRequest", "checkStep"};
    for (size_t i = 0; i < sizeof(CLEARED) / sizeof(CLEARED[0]); i++)
        if (strlen(CLEARED[i]) == n && !strncmp(k, CLEARED[i], n))
            return true;
    int w = snprintf(c->out + c->at, c->size - c->at, "%s\"%.*s\":%.*s", c->count++ ? "," : "", (int)n, k, (int)(end - v), v);
    if (w < 0 || (size_t)w >= c->size - c->at) {
        c->fits = false;
        return false;
    }
    c->at += (size_t)w;
    return true;
}
bool card_format_card_json(const char *card_json, char *out, size_t size) {
    if (size < 4)
        return false;
    out[0] = '{';
    Copy c = {out, size - 2, 1, 0, true};
    if (!members(card_json, copy_member, &c) || !c.fits)
        return false;
    snprintf(out + c.at, size - c.at, "}\n");
    return true;
}
bool card_format_sync_json(const char *sync_json, const char *card_json, char *out, size_t size) {
    char id[256], library[4096];
    if (!card_format_json_member(sync_json, "cardID", id, sizeof(id)) && !card_format_json_member(card_json, "cardID", id, sizeof(id)))
        return false;
    if (id[0] != '"' || !card_format_json_member(sync_json, "library", library, sizeof(library)) || library[0] != '{')
        return false;
    time_t now = time(NULL);
    struct tm t;
    char synced[32];
    gmtime_r(&now, &t);
    strftime(synced, sizeof(synced), "%Y-%m-%dT%H:%M:%SZ", &t);
    /* Every key the Mac's SyncRecord needs, as its freshRecord makes it: the same card and home library, nothing on
     * it yet. */
    int n = snprintf(out, size, "{\"format\":1,\"cardID\":%s,\"library\":%s,\"synced\":\"%s\",\"inProgress\":false,\"files\":[],"
                     "\"playlists\":[]}\n", id, library, synced);
    return n > 0 && (size_t)n < size;
}
bool card_format_put(const char *path, const char *text) {
    char part[1100];
    snprintf(part, sizeof(part), "%s.part", path);
    int fd = open(part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0)
        return false;
    size_t length = strlen(text);
    bool ok = put_at(fd, 0, text, length);
    ok = !fsync(fd) && ok;
    ok = !close(fd) && ok;
    ok = ok && !rename(part, path);
    if (!ok)
        unlink(part);
    return ok;
}
