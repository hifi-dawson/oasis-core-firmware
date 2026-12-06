#include "menu_art.h"
#include <stdlib.h>
#include <string.h>

/* Frosted is worked out at a quarter of the size and scaled back up: a blur leaves nothing finer. */
#define CELL 4
#define BLUR_REACH 2 /* cells, three times over: about 10 px of a Gaussian (D125) */
#define BLUR_PASSES 3
#define KNEE (140 * 16) /* above this, in 8.4, brightness is held down to three tenths of what it was */
#define LIFT_TO (70 * 16) /* a dark cover is brought up to this on average, in 8.4, or it is lost on a dark page (D124) */
#define LIFT_MOST 563 /* but by no more than 2.2 times, in 256ths */
#define MORE_COLOR 307 /* 1.2 times, in 256ths: what shows through a blur is mostly its colour */
#define VEIL_FROSTED 108 /* of 256: towards the page */
#define VEIL_FROSTED_LIGHT 158
#define VEIL_SEE_THROUGH 184

/* RGB565 shows bands in the slow changes of a dim picture. */
static const uint8_t DITHER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

/* From 8.8 values, with a place in the dither. */
static inline uint16_t pack(unsigned r, unsigned g, unsigned b, unsigned d) {
    unsigned r5 = (r + d * 128) >> 11, g6 = (g + d * 64) >> 10, b5 = (b + d * 128) >> 11;
    return (uint16_t)((r5 > 31 ? 31 : r5) << 11 | (g6 > 63 ? 63 : g6) << 5 | (b5 > 31 ? 31 : b5));
}
static inline void pixel(const uint8_t *row, int x, unsigned *r, unsigned *g, unsigned *b) {
    unsigned p = row[x * 2] | (unsigned)row[x * 2 + 1] << 8;
    unsigned r5 = p >> 11 & 31, g6 = p >> 5 & 63, b5 = p & 31;
    *r = r5 << 3 | r5 >> 2;
    *g = g6 << 2 | g6 >> 4;
    *b = b5 << 3 | b5 >> 2;
}
/* The cover's column for a column of the picture. */
static inline int cover_x(int column, int left, int width) {
    int x = column - left;
    if (x < 0)
        x = -x - 1;
    return x < width ? x : width - 1;
}
static void see_through(uint16_t *out, const lv_image_dsc_t *cover, int left, int width, uint32_t page) {
    const uint8_t *data = cover->data;
    int cover_w = (int)cover->header.w, height = (int)cover->header.h;
    unsigned keep = 256 - VEIL_SEE_THROUGH, pr = (page >> 16 & 255) * VEIL_SEE_THROUGH, pg = (page >> 8 & 255) * VEIL_SEE_THROUGH,
             pb = (page & 255) * VEIL_SEE_THROUGH;
    for (int y = 0; y < height; y++) {
        const uint8_t *row = data + (size_t)y * cover->header.stride;
        const uint8_t *dither = DITHER[y & 3];
        for (int c = 0; c < width; c++) {
            unsigned r, g, b;
            pixel(row, cover_x(c, left, cover_w), &r, &g, &b);
            *out++ = pack(r * keep + pr, g * keep + pg, b * keep + pb, dither[c & 3]);
        }
    }
}
static inline int mirrored(int at, int count) {
    if (at < 0)
        at = -at - 1;
    return at < count ? at : 2 * count - at - 1;
}
static void blur_line(uint16_t *line, int count, int step, uint16_t *copy) {
    for (int i = 0; i < count; i++)
        copy[i] = line[i * step];
    unsigned sum = 0;
    for (int k = -BLUR_REACH; k <= BLUR_REACH; k++)
        sum += copy[mirrored(k, count)];
    for (int i = 0; i < count; i++) {
        line[i * step] = (uint16_t)(sum / (2 * BLUR_REACH + 1));
        sum += copy[mirrored(i + BLUR_REACH + 1, count)];
        sum -= copy[mirrored(i - BLUR_REACH, count)];
    }
}
static bool frosted_picture(uint16_t *out, const lv_image_dsc_t *cover, int left, int width, uint32_t page, bool light_page) {
    const uint8_t *data = cover->data;
    int cover_w = (int)cover->header.w, height = (int)cover->header.h;
    int gw = (cover_w + CELL - 1) / CELL, gh = (height + CELL - 1) / CELL, most = gw > gh ? gw : gh;
    size_t cells = (size_t)gw * gh;
    uint16_t *grid = malloc(cells * 3 * sizeof(uint16_t) + (size_t)most * sizeof(uint16_t) + (size_t)gw * 3 * sizeof(unsigned));
    int *columns = malloc((size_t)width * 2 * sizeof(int));
    if (!grid || !columns) {
        free(grid);
        free(columns);
        return false;
    }
    uint16_t *copy = grid + cells * 3;
    unsigned *across = (unsigned *)(void *)(((uintptr_t)(copy + most) + sizeof(unsigned) - 1) & ~(uintptr_t)(sizeof(unsigned) - 1));
    /* A quarter of the size, from every other pixel, in 8.4. */
    for (int gy = 0; gy < gh; gy++)
        for (int gx = 0; gx < gw; gx++) {
            unsigned sum[3] = {0, 0, 0}, n = 0;
            for (int y = gy * CELL; y < (gy + 1) * CELL && y < height; y += 2) {
                const uint8_t *row = data + (size_t)y * cover->header.stride;
                for (int x = gx * CELL; x < (gx + 1) * CELL && x < cover_w; x += 2) {
                    unsigned r, g, b;
                    pixel(row, x, &r, &g, &b);
                    sum[0] += r;
                    sum[1] += g;
                    sum[2] += b;
                    n++;
                }
            }
            for (int plane = 0; plane < 3; plane++)
                grid[(size_t)plane * cells + (size_t)gy * gw + gx] = (uint16_t)(sum[plane] * 16 / n);
        }
    for (int plane = 0; plane < 3; plane++) {
        uint16_t *g = grid + (size_t)plane * cells;
        for (int pass = 0; pass < BLUR_PASSES; pass++) {
            for (int gy = 0; gy < gh; gy++)
                blur_line(g + (size_t)gy * gw, gw, 1, copy);
            for (int gx = 0; gx < gw; gx++)
                blur_line(g + gx, gh, gw, copy);
        }
    }
    /* On a dark page: lifted if it is dark, with more colour and its highlights held down. Then towards
     * the page, on either: now in 8.8. */
    unsigned veil = light_page ? VEIL_FROSTED_LIGHT : VEIL_FROSTED, keep = 256 - veil;
    unsigned toward[3] = {(page >> 16 & 255) * veil, (page >> 8 & 255) * veil, (page & 255) * veil};
    unsigned long long all = 0;
    for (size_t i = 0; i < cells; i++)
        all += (2u * grid[i] + 5u * grid[i + cells] + grid[i + cells * 2]) / 8;
    unsigned mean = (unsigned)(all / cells), lift = 256;
    if (mean * LIFT_MOST < LIFT_TO * 256u)
        lift = LIFT_MOST;
    else if (mean < LIFT_TO)
        lift = LIFT_TO * 256u / mean;
    for (size_t i = 0; i < cells; i++) {
        unsigned r = grid[i], g = grid[i + cells], b = grid[i + cells * 2];
        if (!light_page) {
            r = r * lift >> 8;
            g = g * lift >> 8;
            b = b * lift >> 8;
            unsigned bright = (2 * r + 5 * g + b) / 8;
            int more_r = (int)bright + ((int)r - (int)bright) * MORE_COLOR / 256;
            int more_g = (int)bright + ((int)g - (int)bright) * MORE_COLOR / 256;
            int more_b = (int)bright + ((int)b - (int)bright) * MORE_COLOR / 256;
            r = more_r < 0 ? 0 : (unsigned)more_r;
            g = more_g < 0 ? 0 : (unsigned)more_g;
            b = more_b < 0 ? 0 : (unsigned)more_b;
            if (bright > KNEE) {
                unsigned held = KNEE + (bright - KNEE) * 3 / 10;
                r = r * held / bright;
                g = g * held / bright;
                b = b * held / bright;
            }
        }
        unsigned v[3] = {r, g, b};
        for (int plane = 0; plane < 3; plane++) {
            unsigned value = v[plane] * keep / 16 + toward[plane];
            grid[i + cells * (size_t)plane] = (uint16_t)(value > 65535 ? 65535 : value);
        }
    }
    /* Back up to size. Each column's two cells, once. */
    for (int c = 0; c < width; c++) {
        int at = (cover_x(c, left, cover_w) * 2 + 1 - CELL) * 128 / CELL; /* in 256ths of a cell, from the first cell's middle */
        int cell = at < 0 ? -1 : at >> 8;
        columns[c * 2] = cell;
        columns[c * 2 + 1] = at - cell * 256;
    }
    for (int y = 0; y < height; y++) {
        int at = (y * 2 + 1 - CELL) * 128 / CELL;
        int cell = at < 0 ? -1 : at >> 8, f = at - cell * 256;
        int top = cell < 0 ? 0 : cell, bottom = cell + 1 >= gh ? gh - 1 : cell + 1;
        for (int plane = 0; plane < 3; plane++) {
            const uint16_t *g = grid + (size_t)plane * cells;
            const uint16_t *a = g + (size_t)top * gw, *b = g + (size_t)bottom * gw;
            unsigned *line = across + plane * gw;
            for (int x = 0; x < gw; x++)
                line[x] = (a[x] * (unsigned)(256 - f) + b[x] * (unsigned)f) >> 8;
        }
        const uint8_t *dither = DITHER[y & 3];
        for (int c = 0; c < width; c++) {
            int cell_x = columns[c * 2], fx = columns[c * 2 + 1];
            int l = cell_x < 0 ? 0 : cell_x, m = cell_x + 1 >= gw ? gw - 1 : cell_x + 1;
            unsigned from = (unsigned)(256 - fx), to = (unsigned)fx;
            unsigned r = (across[l] * from + across[m] * to) >> 8;
            unsigned g = (across[gw + l] * from + across[gw + m] * to) >> 8;
            unsigned b = (across[2 * gw + l] * from + across[2 * gw + m] * to) >> 8;
            *out++ = pack(r, g, b, dither[c & 3]);
        }
    }
    free(grid);
    free(columns);
    return true;
}
bool menu_art_make(lv_image_dsc_t *out, const lv_image_dsc_t *cover, int left, int travel, bool frosted,
                   uint32_t page, bool light_page) {
    int width = left + (travel > 0 ? travel : 0), height = (int)cover->header.h;
    size_t bytes = (size_t)width * height * 2;
    uint16_t *pixels = malloc(bytes);
    memset(out, 0, sizeof(*out));
    if (!pixels)
        return false;
    if (frosted) {
        if (!frosted_picture(pixels, cover, left, width, page, light_page)) {
            free(pixels);
            return false;
        }
    } else
        see_through(pixels, cover, left, width, page);
    out->header.magic = LV_IMAGE_HEADER_MAGIC;
    out->header.cf = LV_COLOR_FORMAT_RGB565;
    out->header.w = (uint32_t)width;
    out->header.h = (uint32_t)height;
    out->header.stride = (uint32_t)width * 2;
    out->data = (const uint8_t *)pixels;
    out->data_size = (uint32_t)bytes;
    return true;
}
void menu_art_free(lv_image_dsc_t *image) {
    free((void *)image->data);
    memset(image, 0, sizeof(*image));
}
