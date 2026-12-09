/* A firmware image on the card, looked over before anything is armed (D109). The recovery kernel
 * writes what it is handed, so this is the last place a wrong or damaged file can be stopped.
 *
 * The file is an ISO 9660 image, read here directly as the player has nothing to mount it with:
 *     ota_config.in                        current_version=0, which names the folder
 *     ota_v0/ota_v0.ok                     the folder's mark of being whole
 *     ota_v0/ota_update.in                 img_type, img_name, img_size, img_md5, per image
 *     ota_v0/<img_name>.<NNNN>.<md5>       the image, in pieces
 *
 * Asked of it, in order:
 *     - it has the two small files the recovery copies before anything else, and stops without (D242)
 *     - its kernel is the one on the player, the one thing here that says which hardware it is for
 *     - it holds a kernel and a root filesystem that fit their partitions, and nothing else
 *     - its pieces make up what its list says, to the byte
 *     - its root filesystem is, or is not, the one on the player
 * Sonix build only, with its test in tools/firmware-file-test.c. */
#ifdef OASIS_SONIX
#include "firmware_file.h"
#include <dirent.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef FIRMWARE_KERNEL_DEV /* elsewhere for its test */
#define FIRMWARE_KERNEL_DEV "/dev/mtd1"
#define FIRMWARE_ROOTFS_DEV "/dev/mtd2"
#endif
#define KERNEL_MOST 0x500000u  /* mtd1 */
#define ROOTFS_MOST 0x2d00000u /* mtd2 */
#define SECTOR 2048u
#define MOST_ENTRIES 512
#define MOST_IMAGES 4
#define CHUNK (64 * 1024)

/* MD5, as nothing on the player's system layer offers it to a program. */
typedef struct {
    uint32_t state[4];
    uint64_t bytes;
    unsigned char held[64];
    size_t used;
} Md5;
static uint32_t md5_k[64];
static void md5_start(Md5 *m) {
    if (!md5_k[0])
        for (int i = 0; i < 64; i++)
            md5_k[i] = (uint32_t)(fabs(sin((double)(i + 1))) * 4294967296.0);
    m->state[0] = 0x67452301;
    m->state[1] = 0xefcdab89;
    m->state[2] = 0x98badcfe;
    m->state[3] = 0x10325476;
    m->bytes = 0;
    m->used = 0;
}
static void md5_block(Md5 *m, const unsigned char *p) {
    static const unsigned char SHIFT[4][4] = {{7, 12, 17, 22}, {5, 9, 14, 20}, {4, 11, 16, 23}, {6, 10, 15, 21}};
    uint32_t w[16], a = m->state[0], b = m->state[1], c = m->state[2], d = m->state[3];
    for (int i = 0; i < 16; i++)
        w[i] = (uint32_t)p[i * 4] | (uint32_t)p[i * 4 + 1] << 8 | (uint32_t)p[i * 4 + 2] << 16 | (uint32_t)p[i * 4 + 3] << 24;
    for (int i = 0; i < 64; i++) {
        uint32_t f;
        int g;
        if (i < 16) {
            f = (b & c) | (~b & d);
            g = i;
        } else if (i < 32) {
            f = (d & b) | (~d & c);
            g = (5 * i + 1) % 16;
        } else if (i < 48) {
            f = b ^ c ^ d;
            g = (3 * i + 5) % 16;
        } else {
            f = c ^ (b | ~d);
            g = (7 * i) % 16;
        }
        uint32_t next = d, sum = a + f + md5_k[i] + w[g];
        int s = SHIFT[i / 16][i % 4];
        d = c;
        c = b;
        b += (sum << s) | (sum >> (32 - s));
        a = next;
    }
    m->state[0] += a;
    m->state[1] += b;
    m->state[2] += c;
    m->state[3] += d;
}
static void md5_add(Md5 *m, const unsigned char *data, size_t length) {
    m->bytes += length;
    while (length) {
        if (!m->used && length >= 64) {
            md5_block(m, data);
            data += 64;
            length -= 64;
            continue;
        }
        size_t take = 64 - m->used < length ? 64 - m->used : length;
        memcpy(m->held + m->used, data, take);
        m->used += take;
        data += take;
        length -= take;
        if (m->used == 64) {
            md5_block(m, m->held);
            m->used = 0;
        }
    }
}
static void md5_hex(Md5 *m, char out[33]) {
    uint64_t bits = m->bytes * 8;
    static const unsigned char PAD = 0x80, NONE[64] = {0};
    md5_add(m, &PAD, 1);
    md5_add(m, NONE, (120 - m->used) % 64);
    unsigned char length[8];
    for (int i = 0; i < 8; i++)
        length[i] = (unsigned char)(bits >> (i * 8));
    md5_add(m, length, 8);
    for (int i = 0; i < 16; i++)
        snprintf(out + i * 2, 3, "%02x", (m->state[i / 4] >> ((i % 4) * 8)) & 0xff);
}

typedef struct {
    char name[120];
    uint32_t lba, size;
    bool dir;
} Entry;
typedef struct {
    char type[16], name[64], md5[33];
    uint64_t size;
} Image;
typedef struct {
    uint32_t lba, size;
    int index;
} Piece;

static uint32_t le32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
/* A record's name: its Rock Ridge one if it has one, as the plain one is cut to eight letters. */
static void record_name(const unsigned char *r, unsigned length, char *out, size_t size) {
    unsigned id = r[32], su = 33 + id + (id % 2 ? 0 : 1);
    size_t at = 0;
    while (su + 4 < length) {
        unsigned part = r[su + 2];
        if (part < 4 || su + part > length)
            break;
        if (r[su] == 'N' && r[su + 1] == 'M' && part > 5) {
            for (unsigned i = 5; i < part && at + 1 < size; i++)
                out[at++] = (char)r[su + i];
            out[at] = 0;
            return;
        }
        su += part;
    }
    for (unsigned i = 0; i < id && at + 1 < size && r[33 + i] != ';'; i++)
        out[at++] = (char)(r[33 + i] >= 'A' && r[33 + i] <= 'Z' ? r[33 + i] + 32 : r[33 + i]);
    out[at] = 0;
}
static int list_directory(int fd, uint32_t lba, uint32_t size, Entry *out, int most) {
    unsigned char sector[SECTOR];
    int count = 0;
    if (size > 512 * SECTOR)
        return -1;
    for (uint32_t done = 0; done < size; done += SECTOR, lba++) {
        if (pread(fd, sector, SECTOR, (off_t)lba * SECTOR) != SECTOR)
            return -1;
        for (unsigned at = 0; at + 33 < SECTOR && sector[at];) {
            const unsigned char *r = sector + at;
            unsigned length = r[0];
            if (at + length > SECTOR || length < 34 || 33u + r[32] > length)
                return -1;
            bool self = r[32] == 1 && r[33] <= 1;
            if (!self) {
                if (count == most)
                    return -1;
                Entry *e = &out[count++];
                record_name(r, length, e->name, sizeof(e->name));
                e->lba = le32(r + 2);
                e->size = le32(r + 10);
                e->dir = (r[25] & 2) != 0;
            }
            at += length;
        }
    }
    return count;
}
/* The list of images. False if it cannot be read as one. */
static bool read_list(int fd, const Entry *list, Image *images, int *count) {
    char text[4096];
    if (!list->size || list->size >= sizeof(text))
        return false;
    if (pread(fd, text, list->size, (off_t)list->lba * SECTOR) != (ssize_t)list->size)
        return false;
    text[list->size] = 0;
    *count = 0;
    Image *now = NULL;
    for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        if (!strncmp(line, "img_type=", 9)) {
            if (*count == MOST_IMAGES)
                return false;
            now = &images[(*count)++];
            memset(now, 0, sizeof(*now));
            snprintf(now->type, sizeof(now->type), "%s", line + 9);
        } else if (now && !strncmp(line, "img_name=", 9))
            snprintf(now->name, sizeof(now->name), "%s", line + 9);
        else if (now && !strncmp(line, "img_size=", 9))
            now->size = strtoull(line + 9, NULL, 10);
        else if (now && !strncmp(line, "img_md5=", 8))
            snprintf(now->md5, sizeof(now->md5), "%s", line + 8);
    }
    return *count > 0;
}
/* ota_config.in: the version the recovery will look for a folder of. This page reads ota_v0, so it must say 0. */
static bool says_version_0(int fd, const Entry *config) {
    char text[256];
    if (!config->size || config->size >= sizeof(text) ||
        pread(fd, text, config->size, (off_t)config->lba * SECTOR) != (ssize_t)config->size)
        return false;
    text[config->size] = 0;
    for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n"))
        if (!strncmp(line, "current_version=", 16)) {
            char *end;
            long version = strtol(line + 16, &end, 10);
            return end != line + 16 && !*end && version == 0;
        }
    return false;
}
static int piece_order(const void *a, const void *b) {
    return ((const Piece *)a)->index - ((const Piece *)b)->index;
}
/* What is left of the job, for the percentage. */
static uint64_t progress_done, progress_total;
static void progress(volatile int *percent, size_t bytes) {
    progress_done += bytes;
    if (percent && progress_total)
        *percent = (int)(progress_done * 100 / progress_total);
}
/* The first `size` bytes of a partition against a sum: 1 the same, 0 different, -1 where it cannot be read (D345). */
static int partition_match(const char *device, uint64_t size, const char *md5, unsigned char *chunk, volatile int *percent) {
    int fd = open(device, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    Md5 m;
    char hex[33];
    md5_start(&m);
    uint64_t left = size;
    while (left) {
        ssize_t got = read(fd, chunk, left < CHUNK ? (size_t)left : CHUNK);
        if (got <= 0)
            break;
        md5_add(&m, chunk, (size_t)got);
        left -= (uint64_t)got;
        progress(percent, (size_t)got);
    }
    close(fd);
    if (left)
        return -1;
    md5_hex(&m, hex);
    return !strcmp(hex, md5);
}
/* An image's pieces, in order, against its size and sum. */
static bool pieces_make(int fd, const Image *image, const Entry *entries, int count, uint64_t file_size, unsigned char *chunk, volatile int *percent) {
    static Piece pieces[MOST_ENTRIES];
    int found = 0;
    size_t prefix = strlen(image->name);
    uint64_t total = 0;
    for (int i = 0; i < count; i++) {
        const char *name = entries[i].name;
        if (strncmp(name, image->name, prefix) || name[prefix] != '.')
            continue;
        char *end;
        long index = strtol(name + prefix + 1, &end, 10);
        if (end == name + prefix + 1 || *end != '.' || strlen(end + 1) != 32) /* <name>.<NNNN>.<md5> */
            continue;
        if ((uint64_t)entries[i].lba * SECTOR + entries[i].size > file_size)
            return false; /* cut short */
        pieces[found].lba = entries[i].lba;
        pieces[found].size = entries[i].size;
        pieces[found].index = (int)index;
        found++;
        total += entries[i].size;
    }
    if (!found || total != image->size)
        return false;
    qsort(pieces, (size_t)found, sizeof(Piece), piece_order);
    Md5 m;
    char hex[33];
    md5_start(&m);
    for (int i = 0; i < found; i++) {
        if (pieces[i].index != i)
            return false; /* one is missing, whatever the sizes say */
        off_t at = (off_t)pieces[i].lba * SECTOR;
        uint32_t left = pieces[i].size;
        while (left) {
            ssize_t got = pread(fd, chunk, left < CHUNK ? left : CHUNK, at);
            if (got <= 0)
                return false;
            md5_add(&m, chunk, (size_t)got);
            at += got;
            left -= (uint32_t)got;
            progress(percent, (size_t)got);
        }
    }
    md5_hex(&m, hex);
    return !strcmp(hex, image->md5);
}
int firmware_file_check(const char *path, volatile int *percent) {
    static Entry top[MOST_ENTRIES], entries[MOST_ENTRIES];
    Image images[MOST_IMAGES];
    int result = FIRMWARE_DAMAGED, image_count = 0;
    unsigned char *chunk = malloc(CHUNK);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    struct stat st;
    progress_done = progress_total = 0;
    if (percent)
        *percent = 0;
    if (!chunk || fd < 0 || fstat(fd, &st))
        goto done;
    /* The primary volume descriptor, and from it the top directory. */
    unsigned char volume[SECTOR];
    if (pread(fd, volume, SECTOR, 16 * SECTOR) != SECTOR || volume[0] != 1 || memcmp(volume + 1, "CD001", 5))
        goto done;
    int count = list_directory(fd, le32(volume + 156 + 2), le32(volume + 156 + 10), top, MOST_ENTRIES);
    /* The recovery's script copies ota_config.in and then ota_v0/ota_v0.ok before it looks at anything else, and
     * stops if either is missing, with nothing written. An image whole in every other way and without the first was
     * called ready here and refused there, on the R3 Pro II on 2026-11-15 (D242). */
    const Entry *folder = NULL, *config = NULL;
    for (int i = 0; i < count; i++) {
        if (top[i].dir && !strcasecmp(top[i].name, "ota_v0"))
            folder = &top[i];
        else if (!top[i].dir && !strcmp(top[i].name, "ota_config.in"))
            config = &top[i];
    }
    if (!folder || !config || !says_version_0(fd, config))
        goto done;
    count = list_directory(fd, folder->lba, folder->size, entries, MOST_ENTRIES);
    const Entry *list = NULL;
    bool marked = false;
    for (int i = 0; i < count; i++) {
        if (!entries[i].dir && !strcmp(entries[i].name, "ota_update.in"))
            list = &entries[i];
        else if (!entries[i].dir && !strcmp(entries[i].name, "ota_v0.ok"))
            marked = true;
    }
    if (!list || !marked || !read_list(fd, list, images, &image_count))
        goto done;
    /* Only what this page means to write. An image that writes a bootloader, or anything
     * else, is not one to start from a menu. */
    const Image *kernel = NULL, *rootfs = NULL;
    for (int i = 0; i < image_count; i++) {
        if (!strcmp(images[i].type, "kernel") && !kernel)
            kernel = &images[i];
        else if (!strcmp(images[i].type, "rootfs") && !rootfs)
            rootfs = &images[i];
        else {
            result = FIRMWARE_WRONG;
            goto done;
        }
    }
    if (!kernel || !rootfs || !kernel->size || !rootfs->size || kernel->size > KERNEL_MOST || rootfs->size > ROOTFS_MOST ||
        strlen(kernel->md5) != 32 || strlen(rootfs->md5) != 32) {
        result = FIRMWARE_WRONG;
        goto done;
    }
    progress_total = (kernel->size + rootfs->size) * 2;
    int same_kernel = partition_match(FIRMWARE_KERNEL_DEV, kernel->size, kernel->md5, chunk, percent);
    if (same_kernel != 1) { /* another kernel is the recovery key's to install; one not read, no answer to go on */
        result = same_kernel ? FIRMWARE_WRONG : FIRMWARE_OTHER_KERNEL;
        goto done;
    }
    if (!pieces_make(fd, kernel, entries, count, (uint64_t)st.st_size, chunk, percent) ||
        !pieces_make(fd, rootfs, entries, count, (uint64_t)st.st_size, chunk, percent))
        goto done;
    result = partition_match(FIRMWARE_ROOTFS_DEV, rootfs->size, rootfs->md5, chunk, percent) == 1 ? FIRMWARE_SAME : FIRMWARE_READY;
done:
    if (fd >= 0)
        close(fd);
    free(chunk);
    return result;
}
bool firmware_file_find(const char *card_root, const char *stem, char *out, size_t size) {
    char wanted[80];
    snprintf(wanted, sizeof(wanted), "%s.upt", stem ? stem : "");
    out[0] = 0;
    if (!stem || !stem[0])
        return false;
    DIR *dir = opendir(card_root);
    if (!dir)
        return false;
    bool found = false;
    struct dirent *de;
    while (!found && (de = readdir(dir))) {
        if (strcasecmp(de->d_name, wanted))
            continue;
        snprintf(out, size, "%s/%s", card_root, de->d_name);
        struct stat st;
        found = !stat(out, &st) && S_ISREG(st.st_mode);
    }
    closedir(dir);
    if (!found)
        out[0] = 0;
    return found;
}
static volatile int check_state = FIRMWARE_NOT_LOOKED, check_percent;
static char check_path[600];
static void *check_thread(void *unused) {
    (void)unused;
    /* Behind the music and the screen, which it has no need to get ahead of. */
    if (setpriority(PRIO_PROCESS, 0, 19))
        perror("oasis: firmware check at its usual priority");
    int result = firmware_file_check(check_path, &check_percent);
    printf("OASIS_FIRMWARE checked %s: %d\n", check_path, result);
    check_state = result;
    return NULL;
}
void firmware_file_begin(const char *path) {
    if (check_state != FIRMWARE_NOT_LOOKED)
        return;
    snprintf(check_path, sizeof(check_path), "%s", path);
    check_state = FIRMWARE_CHECKING;
    pthread_t thread;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&thread, &attr, check_thread, NULL))
        check_state = FIRMWARE_DAMAGED;
    pthread_attr_destroy(&attr);
}
int firmware_file_state(int *percent) {
    if (percent)
        *percent = check_percent;
    return check_state;
}
#endif
