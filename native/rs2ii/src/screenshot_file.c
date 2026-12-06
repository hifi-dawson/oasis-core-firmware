/* What is on the screen, as a PNG (D115). Not compressed: a PNG may simply store its rows, which a
 * card takes in a moment and any viewer reads. Sonix build only. */
#ifdef OASIS_SONIX
#include "screenshot_file.h"
#include "device.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    uint16_t *pixels;
    int width, height, stride; /* stride in pixels */
    char path[300];
} Job;

static uint32_t crc_table[256];
static void crc_start(void) {
    if (crc_table[1])
        return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++)
            c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
        crc_table[i] = c;
    }
}
static uint32_t crc_add(uint32_t crc, const unsigned char *data, size_t length) {
    for (size_t i = 0; i < length; i++)
        crc = crc_table[(crc ^ data[i]) & 0xff] ^ (crc >> 8);
    return crc;
}
static void be32(unsigned char *out, uint32_t v) {
    out[0] = (unsigned char)(v >> 24);
    out[1] = (unsigned char)(v >> 16);
    out[2] = (unsigned char)(v >> 8);
    out[3] = (unsigned char)v;
}
static bool put(FILE *f, const void *data, size_t length, uint32_t *crc) {
    if (crc)
        *crc = crc_add(*crc, data, length);
    return fwrite(data, 1, length, f) == length;
}
static bool write_png(const Job *job) {
    FILE *f = fopen(job->path, "wb");
    if (!f)
        return false;
    int row_bytes = job->width * 3 + 1;
    unsigned char *row = malloc((size_t)row_bytes);
    unsigned char head[32];
    uint32_t crc;
    bool ok = row != NULL;
    crc_start();
    /* The signature, and the header: 8 bits a channel, RGB. */
    static const unsigned char SIGNATURE[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    ok = ok && put(f, SIGNATURE, 8, NULL);
    be32(head, 13);
    ok = ok && put(f, head, 4, NULL);
    memcpy(head, "IHDR", 4);
    be32(head + 4, (uint32_t)job->width);
    be32(head + 8, (uint32_t)job->height);
    head[12] = 8;
    head[13] = 2;
    head[14] = head[15] = head[16] = 0;
    crc = 0xffffffffu;
    ok = ok && put(f, head, 17, &crc);
    be32(head, crc ^ 0xffffffffu);
    ok = ok && put(f, head, 4, NULL);
    /* The rows, stored: a block each, under the zlib wrapper. */
    be32(head, (uint32_t)(2 + (5 + row_bytes) * job->height + 4));
    ok = ok && put(f, head, 4, NULL);
    crc = 0xffffffffu;
    ok = ok && put(f, "IDAT", 4, &crc);
    static const unsigned char ZLIB[2] = {0x78, 0x01};
    ok = ok && put(f, ZLIB, 2, &crc);
    uint32_t a = 1, b = 0;
    for (int y = 0; ok && y < job->height; y++) {
        const uint16_t *from = job->pixels + y * job->stride;
        unsigned char *to = row;
        *to++ = 0; /* no filter */
        for (int x = 0; x < job->width; x++) {
            uint16_t p = from[x];
            *to++ = (unsigned char)(((p >> 11) & 31) * 255 / 31);
            *to++ = (unsigned char)(((p >> 5) & 63) * 255 / 63);
            *to++ = (unsigned char)((p & 31) * 255 / 31);
        }
        unsigned char block[5];
        block[0] = y == job->height - 1;
        block[1] = (unsigned char)(row_bytes & 255);
        block[2] = (unsigned char)(row_bytes >> 8);
        block[3] = (unsigned char)(~row_bytes & 255);
        block[4] = (unsigned char)((~row_bytes >> 8) & 255);
        ok = put(f, block, 5, &crc) && put(f, row, (size_t)row_bytes, &crc);
        for (int i = 0; i < row_bytes; i++) {
            a = (a + row[i]) % 65521;
            b = (b + a) % 65521;
        }
    }
    be32(head, (b << 16) | a);
    ok = ok && put(f, head, 4, &crc);
    be32(head, crc ^ 0xffffffffu);
    ok = ok && put(f, head, 4, NULL);
    /* The end. */
    be32(head, 0);
    ok = ok && put(f, head, 4, NULL);
    crc = 0xffffffffu;
    ok = ok && put(f, "IEND", 4, &crc);
    be32(head, crc ^ 0xffffffffu);
    ok = ok && put(f, head, 4, NULL);
    free(row);
    ok = !fflush(f) && !fsync(fileno(f)) && ok;
    ok = !fclose(f) && ok;
    return ok;
}
static void *writer(void *argument) {
    Job *job = argument;
    bool ok = write_png(job);
    printf("OASIS_SCREENSHOT %s %s\n", ok ? "saved" : "could not save", job->path);
    if (!ok)
        unlink(job->path);
    free(job->pixels);
    free(job);
    return NULL;
}
bool screenshot_file_take(const char *folder) {
    int fd = open("/dev/fb0", O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        printf("OASIS_SCREENSHOT no screen to read: %s\n", strerror(errno));
        return false;
    }
    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
    Job *job = NULL;
    void *screen = MAP_FAILED;
    bool ok = false;
    /* 16-bit on the HiBys; 32-bit (XRGB8888) on the M1 Plus, each pixel taken back to the RGB565 Oasis drew (D202). */
    if (ioctl(fd, FBIOGET_VSCREENINFO, &var) || ioctl(fd, FBIOGET_FSCREENINFO, &fix) ||
        (var.bits_per_pixel != 16 && var.bits_per_pixel != 32) || !fix.line_length) {
        puts("OASIS_SCREENSHOT not a screen this reads");
        goto done;
    }
    size_t bytes = (size_t)fix.line_length * var.yres, from = (size_t)var.yoffset * fix.line_length;
    if (from + bytes > fix.smem_len) {
        printf("OASIS_SCREENSHOT page %u is past the screen's memory\n", var.yoffset);
        goto done;
    }
    /* Mapped, not read: a read stops after the first page, and the screen flips between two. */
    screen = mmap(NULL, fix.smem_len, PROT_READ, MAP_SHARED, fd, 0);
    if (screen == MAP_FAILED) {
        printf("OASIS_SCREENSHOT could not map the screen: %s\n", strerror(errno));
        goto done;
    }
    job = calloc(1, sizeof(*job));
    bool wide = var.bits_per_pixel == 32;
    if (!job || !(job->pixels = malloc(wide ? (size_t)var.xres * var.yres * 2 : bytes))) {
        puts("OASIS_SCREENSHOT no memory");
        goto done;
    }
    job->width = (int)var.xres;
    job->height = (int)var.yres;
    if (wide) {
        for (unsigned y = 0; y < var.yres; y++) {
            const uint32_t *in = (const uint32_t *)(const void *)((const char *)screen + from + (size_t)y * fix.line_length);
            uint16_t *out = job->pixels + (size_t)y * var.xres;
            if (oasis_device()->fb_565_in_32) /* the F28's: RGB565 in each pixel's low half already (D276) */
                for (unsigned x = 0; x < var.xres; x++)
                    out[x] = (uint16_t)in[x];
            else
                for (unsigned x = 0; x < var.xres; x++)
                    out[x] = (uint16_t)((in[x] >> 8 & 0xf800) | (in[x] >> 5 & 0x07e0) | (in[x] >> 3 & 0x001f));
        }
        job->stride = (int)var.xres;
    } else {
        memcpy(job->pixels, (const char *)screen + from, bytes);
        job->stride = (int)(fix.line_length / 2);
    }
    mkdir(folder, 0755);
    time_t now = time(NULL);
    struct tm at;
    localtime_r(&now, &at);
    snprintf(job->path, sizeof(job->path), "%s/%04d%02d%02d-%02d%02d%02d.png", folder, at.tm_year + 1900, at.tm_mon + 1, at.tm_mday, at.tm_hour, at.tm_min, at.tm_sec);
    pthread_attr_t attr;
    pthread_t thread;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    int failed = pthread_create(&thread, &attr, writer, job);
    pthread_attr_destroy(&attr);
    ok = !failed;
    if (failed)
        printf("OASIS_SCREENSHOT no thread: %s\n", strerror(failed));
done:
    if (screen != MAP_FAILED)
        munmap(screen, fix.smem_len);
    close(fd);
    if (!ok && job) {
        free(job->pixels);
        free(job);
    }
    return ok;
}
#endif
