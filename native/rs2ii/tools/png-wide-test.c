/* PNGs of 16 bits a channel, shrunk as they are read (D473): Sonix's png_scaled.c with png_scaled_oasis.sed's lines, held
 * against the pixels each picture was made of, for every kind of PNG with 16 bits and with 8, each row's filter and rows
 * that run over the pieces the file comes in. And what it is not to take. Run by asan-check.sh. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/system/image/png_scaled.h"

static uint8_t *file;
static size_t file_len;
static uint32_t seed = 1;
static uint32_t any(void) { return seed = seed * 1103515245u + 12345u, seed >> 8; }
static void be(uint8_t *at, uint32_t v) {
    for (int i = 0; i < 4; i++)
        at[i] = (uint8_t)(v >> (24 - 8 * i));
}
static void chunk(const char *type, const uint8_t *body, size_t n) { /* its sum is not looked at */
    file = realloc(file, file_len + n + 12);
    be(file + file_len, (uint32_t)n);
    memcpy(file + file_len + 4, type, 4);
    if (n)
        memcpy(file + file_len + 8, body, n);
    memset(file + file_len + 8 + n, 0, 4);
    file_len += n + 12;
}
static int channels(int type) { return type == 0 || type == 3 ? 1 : type == 2 ? 3 : type == 4 ? 2 : 4; }
/* A picture of `px` (every channel's 16 bits, or its 8), its rows filtered by each of the five ways in turn. */
static void png(const uint16_t *px, int w, int h, int type, int bits, int interlace) {
    int ch = channels(type), bytes = bits == 16 ? 2 : 1, bpp = ch * bytes;
    size_t row = (size_t)w * (size_t)bpp, n = (row + 1) * (size_t)h, at = 0;
    uint8_t *plain = calloc(row, (size_t)h), *raw = malloc(n);
    for (size_t i = 0; i < (size_t)w * (size_t)h * (size_t)ch; i++)
        if (bytes == 2)
            plain[2 * i] = (uint8_t)(px[i] >> 8), plain[2 * i + 1] = (uint8_t)px[i];
        else
            plain[i] = (uint8_t)px[i];
    for (int y = 0; y < h; y++) {
        const uint8_t *line = plain + (size_t)y * row, *up = y ? line - row : NULL;
        int filter = y % 5;
        raw[at++] = (uint8_t)filter;
        for (size_t i = 0; i < row; i++) {
            int a = i >= (size_t)bpp ? line[i - (size_t)bpp] : 0, b = up ? up[i] : 0, c = up && i >= (size_t)bpp ? up[i - (size_t)bpp] : 0;
            int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
            int guess = filter == 1 ? a : filter == 2 ? b : filter == 3 ? (a + b) / 2 : filter == 4 ? (pa <= pb && pa <= pc ? a : pb <= pc ? b : c) : 0;
            raw[at++] = (uint8_t)(line[i] - guess);
        }
    }
    /* zlib with nothing compressed, and its sum */
    uint8_t *z = malloc(n + n / 60000 * 5 + 16);
    size_t zn = 0;
    uint32_t s1 = 1, s2 = 0;
    z[zn++] = 0x78, z[zn++] = 0x01;
    for (size_t i = 0; i < n;) {
        size_t take = n - i < 60000 ? n - i : 60000;
        z[zn++] = i + take == n;
        z[zn++] = (uint8_t)take, z[zn++] = (uint8_t)(take >> 8), z[zn++] = (uint8_t)~take, z[zn++] = (uint8_t)(~take >> 8);
        memcpy(z + zn, raw + i, take);
        zn += take, i += take;
    }
    for (size_t i = 0; i < n; i++)
        s1 = (s1 + raw[i]) % 65521, s2 = (s2 + s1) % 65521;
    be(z + zn, s2 << 16 | s1), zn += 4;
    uint8_t head[13] = {0};
    be(head, (uint32_t)w), be(head + 4, (uint32_t)h);
    head[8] = (uint8_t)bits, head[9] = (uint8_t)type, head[12] = (uint8_t)interlace;
    file_len = 8;
    file = realloc(file, 8);
    memcpy(file, "\x89PNG\r\n\x1a\n", 8);
    chunk("IHDR", head, 13);
    if (type == 3)
        chunk("PLTE", (const uint8_t *)"\1\2\3\4\5\6", 6);
    for (size_t i = 0; i < zn; i += 8191)
        chunk("IDAT", z + i, zn - i < 8191 ? zn - i : 8191);
    chunk("IEND", NULL, 0);
    free(plain), free(raw), free(z);
}
static int failed;
static void told(bool ok, const char *what, int w, int h, int type, int bits, int box) {
    if (!ok)
        printf("OASIS_PNG_WIDE FAIL %s: %dx%d type %d, %d bits, box %d\n", what, w, h, type, bits, box);
    failed += !ok;
}
/* Every pixel of the smaller picture: the mean of the square it stands for, by each channel's upper 8 bits. */
static void shrunk(int w, int h, int type, int bits, int box) {
    int ch = channels(type), k = (w < h ? w : h) / box, ow = 0, oh = 0;
    k = k < 1 ? 1 : k;
    uint16_t *px = malloc(sizeof(*px) * (size_t)w * (size_t)h * (size_t)ch);
    for (size_t i = 0; i < (size_t)w * (size_t)h * (size_t)ch; i++)
        px[i] = (uint16_t)(bits == 16 ? any() : any() & 255);
    png(px, w, h, type, bits, 0);
    uint8_t *got = png_scaled_decode(file, file_len, box, &ow, &oh);
    told(got && ow == w / k && oh == h / k, "not shrunk", w, h, type, bits, box);
    bool same = got && ow == w / k && oh == h / k;
    for (int y = 0; same && y < oh; y++)
        for (int x = 0; same && x < ow; x++)
            for (int c = 0; same && c < 3; c++) {
                uint32_t sum = 0;
                for (int j = 0; j < k; j++)
                    for (int i = 0; i < k; i++) {
                        uint16_t v = px[((size_t)(y * k + j) * (size_t)w + (size_t)(x * k + i)) * (size_t)ch + (size_t)(type == 0 || type == 4 ? 0 : c)];
                        sum += bits == 16 ? v >> 8 : v;
                    }
                same = got[((size_t)y * (size_t)ow + (size_t)x) * 3 + (size_t)c] == sum / (uint32_t)(k * k);
            }
    told(same || !got, "another picture", w, h, type, bits, box);
    free(got);
    got = png_scaled_decode(file, file_len - file_len / 3, box, &ow, &oh); /* cut short: none rather than a part of it */
    told(!got, "a part of it taken", w, h, type, bits, box);
    free(got), free(px);
}
int main(void) {
    static const int TYPES[] = {0, 2, 4, 6}, SIZES[][2] = {{1, 1}, {7, 5}, {64, 64}, {301, 200}, {200, 301}, {1000, 1003}};
    int tried = 0;
    for (int bits = 8; bits <= 16; bits += 8)
        for (size_t t = 0; t < sizeof(TYPES) / sizeof(TYPES[0]); t++)
            for (size_t s = 0; s < sizeof(SIZES) / sizeof(SIZES[0]); s++, tried++)
                shrunk(SIZES[s][0], SIZES[s][1], TYPES[t], bits, 64);
    /* Not taken: 16 bits of a palette, which is no PNG, and the rows of an interlaced one. */
    uint16_t px[64 * 64 * 3] = {0};
    int w, h;
    static const int NOT[][3] = {{3, 16, 0}, {2, 16, 1}, {2, 8, 1}, {0, 4, 0}};
    for (size_t i = 0; i < sizeof(NOT) / sizeof(NOT[0]); i++) {
        png(px, 64, 64, NOT[i][0], NOT[i][1], NOT[i][2]);
        uint8_t *got = png_scaled_decode(file, file_len, 64, &w, &h);
        told(!got, "taken", 64, 64, NOT[i][0], NOT[i][1], 64);
        free(got);
    }
    free(file);
    printf("OASIS_PNG_WIDE_OK %d pictures=%d failed=%d\n", !failed, tried, failed);
    return failed != 0;
}
