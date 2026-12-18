/* flow.c on its own (D190): the row's shape, taps, edges of the list, and a frame's time on this machine.
 *
 *   flow-test ART_DIR [OUT_DIR]
 *
 * ART_DIR holds the demo's covers (package/art: N-164.rgb565 and N-300.rgb565). With OUT_DIR, pictures of
 * the row are written there as PPM for a look. */
#include "flow.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ALBUMS 8
#define SIDE 164
#define MIDDLE 216

static uint16_t *load(const char *dir, int album, int size) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%d-%d.rgb565", dir, album, size);
    FILE *f = fopen(path, "rb");
    assert(f);
    uint16_t *p = malloc((size_t)size * size * 2);
    assert(p && fread(p, 2, (size_t)size * size, f) == (size_t)size * size);
    fclose(f);
    return p;
}
/* The middle size from the demo's largest, averaged, as the card's cache would give it. */
static uint16_t *shrink(const uint16_t *from, int fs, int ts) {
    uint16_t *to = malloc((size_t)ts * ts * 2);
    for (int y = 0; y < ts; y++)
        for (int x = 0; x < ts; x++) {
            int r = 0, g = 0, b = 0, n = 0;
            for (int yy = y * fs / ts; yy < (y + 1) * fs / ts; yy++)
                for (int xx = x * fs / ts; xx < (x + 1) * fs / ts; xx++, n++) {
                    uint16_t c = from[yy * fs + xx];
                    r += c >> 11, g += c >> 5 & 63, b += c & 31;
                }
            to[y * ts + x] = (uint16_t)((r / n) << 11 | (g / n) << 5 | (b / n));
        }
    return to;
}
typedef struct {
    uint16_t *side[ALBUMS], *middle[ALBUMS];
    float pos;
    int count, asked;
    uint8_t *packed[ALBUMS];
    bool pack;  /* the side covers from their packed copies (D418) */
    bool solid; /* one colour per album, for shape tests */
    uint16_t solid_px[64];
} Covers;
static bool get(int index, FlowCover *out, void *user) {
    Covers *c = user;
    c->asked++;
    if (index < 0 || index >= c->count)
        return false;
    if (c->solid) {
        static uint16_t squares[64][16 * 16];
        for (int i = 0; i < 16 * 16; i++)
            squares[index % 64][i] = c->solid_px[index % 64];
        *out = (FlowCover){squares[index % 64], 16, 16, 16, NULL};
        return true;
    }
    bool middle = fabsf((float)index - c->pos) < 0.5f;
    if (middle)
        *out = (FlowCover){c->middle[index % ALBUMS], MIDDLE, MIDDLE, MIDDLE, NULL};
    else if (c->pack)
        *out = (FlowCover){.w = SIDE, .h = SIDE, .packed = c->packed[index % ALBUMS]};
    else
        *out = (FlowCover){c->side[index % ALBUMS], SIDE, SIDE, SIDE, NULL};
    return true;
}
static void ppm(const char *dir, const char *name, const uint16_t *px, int w, int h) {
    if (!dir)
        return;
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    assert(f);
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) {
        unsigned char rgb[3] = {(unsigned char)((px[i] >> 11) * 255 / 31), (unsigned char)((px[i] >> 5 & 63) * 255 / 63),
                                (unsigned char)((px[i] & 31) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}
static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

int main(int argc, char **argv) {
    assert(argc >= 2);
    const char *out = argc >= 3 ? argv[2] : NULL;
    Covers c = {.count = 40};
    for (int a = 0; a < ALBUMS; a++) {
        c.side[a] = load(argv[1], a, SIDE);
        uint16_t *big = load(argv[1], a, 300);
        c.middle[a] = shrink(big, 300, MIDDLE);
        free(big);
    }
    /* Packed covers (D418): near enough to their pictures not to be told apart, one colour exact, and the whole row
     * drawn from them as it is from the pictures, the middle one (a picture) untouched. */
    _Static_assert(SIDE == FLOW_PACK_SIDE, "the side covers are the ones packed");
    for (int a = 0; a < ALBUMS; a++) {
        uint16_t column[SIDE];
        double off = 0;
        c.packed[a] = malloc(FLOW_PACK_BYTES);
        flow_pack(c.side[a], SIDE, c.packed[a]);
        for (int x = 0; x < SIDE; x++) {
            flow_unpack_column(c.packed[a], x, column);
            for (int y = 0; y < SIDE; y++) {
                int p = c.side[a][y * SIDE + x], q = column[y];
                double r = ((p >> 11) - (q >> 11)) / 31.0, g = ((p >> 5 & 63) - (q >> 5 & 63)) / 63.0, b = ((p & 31) - (q & 31)) / 31.0;
                off += r * r + g * g + b * b;
            }
        }
        off = -10 * log10(off / (SIDE * SIDE * 3) + 1e-12);
        printf("FLOW_PACK album=%d psnr=%.1f\n", a, off);
        assert(off > 38);
    }
    {
        static uint16_t flat[SIDE * SIDE], column[SIDE];
        static uint8_t packed[FLOW_PACK_BYTES];
        for (int k = 0; k < 65536; k += 257) {
            for (int i = 0; i < SIDE * SIDE; i++)
                flat[i] = (uint16_t)k;
            flow_pack(flat, SIDE, packed);
            flow_unpack_column(packed, k % SIDE, column);
            for (int y = 0; y < SIDE; y++)
                assert(column[y] == k);
        }
    }
    const int W = 480, H = 400;
    FlowShape s;
    flow_shape(&s, W, H, MIDDLE, 140);
    if (getenv("FLOW_TUNE")) { /* angle near step camera, to try a look */
        float a, n, st, cam;
        assert(sscanf(getenv("FLOW_TUNE"), "%f %f %f %f", &a, &n, &st, &cam) == 4);
        flow_tune(&s, a, n, st, cam);
    }
    uint16_t *px = malloc((size_t)W * H * 2), *again = malloc((size_t)W * H * 2);
    flow_fill(&s, px); /* flow_draw clears only the covers' band */
    flow_fill(&s, again);

    /* At rest, the middle cover is its picture exactly: no scaling, no shading. */
    c.pos = 3;
    flow_draw(&s, px, 3, c.count, 0, get, &c);
    int x0 = s.cx - MIDDLE / 2, y0 = s.cy - MIDDLE / 2;
    for (int y = 0; y < MIDDLE; y++)
        assert(!memcmp(px + (y0 + y) * W + x0, c.middle[3] + y * MIDDLE, MIDDLE * 2));
    ppm(out, "rest", px, W, H);
    c.pack = true;
    long whole = flow_draw(&s, again, 3, c.count, 0, get, &c);
    c.pack = false;
    assert(whole == flow_draw(&s, px, 3, c.count, 0, get, &c));
    long apart = 0;
    for (int i = 0; i < W * H; i++)
        apart += abs((px[i] >> 5 & 63) - (again[i] >> 5 & 63));
    assert(apart > 0 && apart < (long)W * H / 2); /* half a step of green a pixel */
    ppm(out, "rest-packed", again, W, H);
    flow_fill(&s, again);
    /* Nothing drawn above the covers' row, and black around. */
    for (int x = 0; x < W; x++)
        assert(!px[x]);

    /* Both sides the same shape, mirrored: covers k places left and right of the middle. */
    for (int k = 1; k <= 6; k++) {
        int l0, l1, r0, r1;
        bool left = flow_span(&s, 3, 3 - k, &l0, &l1), right = flow_span(&s, 3, 3 + k, &r0, &r1);
        assert(left == right);
        if (left)
            assert(abs((W - 1 - l1) - r0) <= 1 && abs((W - 1 - l0) - r1) <= 1);
        if (k > 1 && right) { /* further out, further right */
            int p0, p1;
            assert(flow_span(&s, 3, 3 + k - 1, &p0, &p1) && r0 > p0 && r1 > p1);
        }
    }
    /* The first side cover clear of the middle one. */
    {
        int a, b;
        assert(flow_span(&s, 3, 4, &a, &b) && a > x0 + MIDDLE);
        printf("FLOW_SHAPE first_side=%d..%d middle=%d..%d step=%.1f depth=%.1f first=%.1f\n", a, b, x0,
               x0 + MIDDLE - 1, s.step, s.depth, s.first);
    }

    /* Taps: the middle cover, a side cover's outer strip, its reflection (nothing), the black above. */
    assert(flow_hit(&s, 3, c.count, s.cx, s.cy) == 3);
    {
        int a, b;
        assert(flow_span(&s, 3, 5, &a, &b));
        int seen = flow_hit(&s, 3, c.count, b - 2, s.cy);
        assert(seen == 5);
        assert(flow_span(&s, 3, 1, &a, &b));
        assert(flow_hit(&s, 3, c.count, a + 2, s.cy) == 1);
    }
    assert(flow_hit(&s, 3, c.count, s.cx, s.cy + MIDDLE / 2 + 20) == -1);
    assert(flow_hit(&s, 3, c.count, s.cx, 2) == -1);

    /* Each album its own colour: the middle one seen whole, every side one seen in a strip, none twice. */
    c.solid = true;
    FlowShape keep = s; /* unshaded, so each album's colour is its own on the screen */
    s.shade_near = s.shade_far = 0;
    for (int i = 0; i < 64; i++)
        c.solid_px[i] = (uint16_t)(0x0841 * (i % 31 + 1));
    flow_draw(&s, px, 3, 9, 0, get, &c);
    for (int i = 0; i < 9; i++) {
        int seen = 0;
        for (int x = 0; x < W; x++)
            seen += px[s.cy * W + x] == c.solid_px[i];
        int a, b;
        if (i == 3)
            assert(seen == MIDDLE);
        else if (flow_span(&s, 3, i, &a, &b) && b - a > 8 && a > 0 && b < W - 1)
            assert(seen > 4); /* a strip of each on the screen shows */
    }
    /* The list's ends: the first album in the middle has nothing to its left. */
    flow_draw(&s, px, 0, 9, 0, get, &c);
    for (int x = 0; x < s.cx - MIDDLE / 2 - 1; x++)
        assert(!px[s.cy * W + x]);
    /* Pulled past the end (the rubber band), still drawn, still sane. */
    flow_draw(&s, px, -0.4f, 9, 0, get, &c);
    flow_draw(&s, px, 8.4f, 9, 0, get, &c);
    flow_draw(&s, px, 3, 1, 0, get, &c);
    flow_draw(&s, px, 3, 0, 0, get, &c);
    /* Edge on, the middle cover is gone; part turned, it is narrower. */
    flow_draw(&s, px, 3, 9, 1, get, &c);
    for (int x = 0; x < W; x++)
        assert(px[s.cy * W + x] != c.solid_px[3]);
    flow_draw(&s, px, 3, 9, 0.5f, get, &c);
    {
        int seen = 0;
        for (int x = 0; x < W; x++)
            seen += px[s.cy * W + x] == c.solid_px[3];
        assert(seen > 20 && seen < MIDDLE);
    }
    s = keep;
    /* The same position draws the same picture: after a turn, from a fresh floor, as the page does it. */
    c.solid = false;
    c.pos = 3.37f;
    flow_fill(&s, px);
    flow_fill(&s, again);
    flow_draw(&s, px, 3.37f, c.count, 0, get, &c);
    flow_draw(&s, again, 3.37f, c.count, 0, get, &c);
    assert(!memcmp(px, again, (size_t)W * H * 2));

    /* The back, a card of its own size: facing, it is its picture exactly, and the band the covers clear
     * is all that flow_draw touches. */
    {
        enum { CW = 300, CH = 360 };
        uint16_t *card = malloc(CW * CH * 2);
        for (int i = 0; i < CW * CH; i++)
            card[i] = (uint16_t)(i * 2654435761u >> 16);
        uint16_t *big = malloc((size_t)W * 480 * 2);
        FlowShape tall;
        flow_shape(&tall, W, 480, MIDDLE, 200);
        flow_fill(&tall, big);
        FlowCover back = {card, CW, CH, CW};
        flow_draw_card(&tall, big, &back, 240, 0, 1);
        for (int y = 0; y < CH; y++)
            assert(!memcmp(big + (240 - CH / 2 + y) * W + (W - CW) / 2, card + y * CW, CW * 2));
        flow_fill(&tall, big);
        assert(flow_draw_card(&tall, big, &back, 240, 1, 1) == 0); /* edge on: nothing */
        flow_draw_card(&tall, big, &back, 240, 0.4f, 0.8f);
        ppm(out, "card-40", big, W, 480);
        int top, bottom;
        flow_band(&tall, 0.6f, &top, &bottom);
        flow_fill(&tall, big);
        big[(top - 1) * W] = 0xffff;
        big[(bottom + 1) * W + 5] = 0xffff;
        c.pos = 2;
        flow_draw(&tall, big, 2, c.count, 0.6f, get, &c);
        assert(big[(top - 1) * W] == 0xffff && big[(bottom + 1) * W + 5] == 0xffff);
        /* a cover part way round is the tallest there is: inside the band still */
        for (int x = 0; x < W; x++)
            assert(!big[top * W + x] && !big[bottom * W + x]);
        /* and the floor's colour, under the reflections */
        tall.floor = 0x0882;
        flow_fill(&tall, big);
        flow_draw(&tall, big, 2, c.count, 0, get, &c);
        assert(big[0] == 0x0882 && big[bottom * W + W / 2] == 0x0882);
        free(big);
        free(card);
    }
    /* Pictures for a look. */
    const float looks[] = {3.15f, 3.35f, 3.5f};
    const char *names[] = {"move-15", "move-35", "move-50"};
    for (int i = 0; i < 3; i++) {
        c.pos = looks[i];
        flow_draw(&s, px, looks[i], c.count, 0, get, &c);
        ppm(out, names[i], px, W, H);
    }
    c.pos = 3;
    flow_draw(&s, px, 3, c.count, 0.55f, get, &c);
    ppm(out, "flip-55", px, W, H);
    c.pos = 0;
    flow_draw(&s, px, 0, c.count, 0, get, &c);
    ppm(out, "first", px, W, H);

    /* A flick's frames: time on this machine, and the pixels written each. */
    double t0 = now_ms();
    long most = 0, total = 0;
    int frames = 600;
    for (int f = 0; f < frames; f++) {
        c.pos = 3 + 20.0f * f / frames;
        long n = flow_draw(&s, px, c.pos, c.count, 0, get, &c);
        total += n;
        most = n > most ? n : most;
    }
    double t = now_ms() - t0;
    printf("FLOW_FRAMES frames=%d mean_us=%.0f pixels_mean=%ld pixels_most=%ld\n", frames, t * 1000 / frames,
           total / frames, most);
    /* Where a frame's time goes, with FLOW_PROFILE set: the same flick without shading, without
     * reflections, with neither, with blank cards, and the band's clearing alone. */
    if (getenv("FLOW_PROFILE")) {
        FlowShape keep = s;
        const char *what[] = {"no_shade", "no_reflection", "neither", "blank_cards", "clear_only"};
        for (int v = 0; v < 5; v++) {
            s = keep;
            if (v == 0 || v == 2)
                s.shade_near = s.shade_far = 0;
            if (v == 1 || v == 2)
                s.fade = 0;
            t0 = now_ms();
            for (int f = 0; f < 200; f++) {
                c.pos = 3 + 20.0f * f / 200;
                c.solid = v == 3;
                flow_draw(&s, px, c.pos, v == 4 ? 0 : c.count, 0, get, &c);
            }
            c.solid = false;
            printf("FLOW_PROFILE %s mean_us=%.0f\n", what[v], (now_ms() - t0) * 1000 / 200);
        }
        s = keep;
    }

    /* The AP80's 360 across, with its own size. */
    {
        FlowShape small;
        flow_shape(&small, 360, 320, SIDE, 112);
        uint16_t *p2 = malloc(360 * 320 * 2);
        c.pos = 3.0f;
        flow_draw(&small, p2, 3.0f, c.count, 0, get, &c);
        assert(flow_hit(&small, 3, c.count, 180, 112) == 3);
        ppm(out, "narrow", p2, 360, 320);
        free(p2);
    }
    puts("FLOW_TEST_OK");
    for (int a = 0; a < ALBUMS; a++) {
        free(c.side[a]);
        free(c.middle[a]);
    }
    free(px);
    free(again);
    return 0;
}
