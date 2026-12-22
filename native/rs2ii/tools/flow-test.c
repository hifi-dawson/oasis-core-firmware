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
        *out = (FlowCover){squares[index % 64], 16, 16, 16, NULL, 0, 0};
        return true;
    }
    bool middle = fabsf((float)index - c->pos) < 0.5f;
    if (middle)
        *out = (FlowCover){c->middle[index % ALBUMS], MIDDLE, MIDDLE, MIDDLE, NULL, 0, 0};
    else if (c->pack)
        *out = (FlowCover){.w = SIDE, .h = SIDE, .packed = c->packed[index % ALBUMS]};
    else
        *out = (FlowCover){c->side[index % ALBUMS], SIDE, SIDE, SIDE, NULL, 0, 0};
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
/* Covers in their own shape (D449): album 3 wide by tall of a picture of one colour, those either side squares. */
typedef struct {
    uint16_t px[SIDE * SIDE];
    int w, h, which;
} Own;
static uint16_t own_colour(int index) { return (uint16_t)(0x0841 * (index % 30 + 1)); }
static bool get_own(int index, FlowCover *out, void *user) {
    static uint16_t plain[64];
    Own *o = user;
    plain[index] = own_colour(index);
    *out = (FlowCover){.pixels = plain + index, .w = 1, .h = 1, .stride = 0};
    if (index != o->which)
        return true;
    *out = (FlowCover){.pixels = o->px, .w = o->w, .h = o->h, .stride = o->w};
    flow_shares(o->w, o->h, &out->wide, &out->tall);
    return true;
}
/* How many of a column's and a row's pixels are of that colour, the first and the last. */
static int run_of(const uint16_t *px, int step, int n, uint16_t colour, int *first, int *last) {
    int seen = 0;
    *first = *last = -1;
    for (int i = 0; i < n; i++)
        if (px[i * step] == colour) {
            *first = *first < 0 ? i : *first;
            *last = i;
            seen++;
        }
    return seen;
}
static void own_shape_test(const char *out) {
    float w, t;
    flow_shares(1000, 1000, &w, &t);
    assert(w == 1 && t == 1);
    flow_shares(600, 591, &w, &t); /* 1.5 %: square */
    assert(w == 1 && t == 1);
    flow_shares(1000, 980, &w, &t);
    assert(w == 1 && fabsf(t - 0.98f) < 1e-6f);
    flow_shares(1600, 900, &w, &t);
    assert(w == 1 && fabsf(t - 0.5625f) < 1e-6f);
    flow_shares(1000, 1500, &w, &t);
    assert(t == 1 && fabsf(w - 2 / 3.0f) < 1e-6f);
    flow_shares(0, 5, &w, &t);
    assert(w == 1 && t == 1);
    enum { W = 480, H = 400 };
    static uint16_t px[W * H], squares[W * H];
    static Own o;
    FlowShape s;
    flow_shape(&s, W, H, MIDDLE, 140);
    s.shade_near = s.shade_far = 0;
    const uint16_t red = 0xf800;
    for (int i = 0; i < SIDE * SIDE; i++)
        o.px[i] = red;
    int top = s.cy - MIDDLE / 2, foot = s.cy + MIDDLE / 2, left = s.cx - MIDDLE / 2, a, b;
    /* Wide, in the middle: as wide as a square, on the same floor, and shorter; black above it. */
    o.which = 3;
    o.w = 164, o.h = 82;
    flow_fill(&s, px);
    flow_draw(&s, px, 3, 9, 0, get_own, &o);
    assert(run_of(px + s.cx, W, H, red, &a, &b) == MIDDLE / 2 && a == foot - MIDDLE / 2 && b == foot - 1);
    assert(run_of(px + (foot - 2) * W, 1, W, red, &a, &b) == MIDDLE && a == left);
    assert(!px[(top + 4) * W + s.cx]);
    ppm(out, "own-wide", px, W, H);
    /* Very wide: its reflection stops where the picture does, before a square's would. */
    o.h = 16;
    flow_fill(&s, px);
    flow_draw(&s, px, 3, 9, 0, get_own, &o);
    int tall = MIDDLE * 16 / 164;
    assert(px[(foot + tall - 3) * W + s.cx] && !px[(foot + tall + 2) * W + s.cx] && MIDDLE * 0.42f > tall + 2);
    /* Tall: as tall as a square, narrower, in the middle of its place. */
    o.w = 82, o.h = 164;
    flow_fill(&s, px);
    flow_draw(&s, px, 3, 9, 0, get_own, &o);
    assert(run_of(px + s.cy * W, 1, W, red, &a, &b) == MIDDLE / 2 && a == left + MIDDLE / 4);
    assert(run_of(px + s.cx, W, H, red, &a, &b) == MIDDLE && a == top);
    ppm(out, "own-tall", px, W, H);
    /* A side cover, wide and then tall: what it leaves of its square's place shows the one behind, not a hole. */
    for (int side = -1; side <= 1; side += 2)
        for (int shape = 0; shape < 2; shape++) {
            int l, r, bl, br;
            o.which = 3 + side;
            o.w = shape ? 60 : 164;
            o.h = shape ? 164 : 60;
            flow_fill(&s, px);
            flow_draw(&s, px, 3, 9, 0, get_own, &o);
            assert(flow_span(&s, 3, 3 + side, &l, &r) && flow_span(&s, 3, 3 + 2 * side, &bl, &br));
            int seen = 0, behind = 0, holes = 0;
            for (int x = l > bl ? l : bl; x <= (r < br ? r : br); x++) { /* where the two cross */
                uint16_t c = px[s.cy * W + x];
                seen += c == red;
                behind += c == own_colour(3 + 2 * side);
                holes += !c;
            }
            assert(!holes && behind > 0 && (shape || !seen));
            ppm(out, shape ? side < 0 ? "own-left-tall" : "own-right-tall" : side < 0 ? "own-left-wide" : "own-right-wide", px, W, H);
        }
    /* A square one said to be so: the very picture there was before. */
    o.which = 4;
    o.w = o.h = 164;
    for (float pos = 2; pos <= 4; pos += 0.25f) {
        Own none = {.which = -1};
        uint16_t was = own_colour(4);
        for (int i = 0; i < SIDE * SIDE; i++)
            o.px[i] = was;
        flow_fill(&s, px);
        flow_fill(&s, squares);
        long p = flow_draw(&s, px, pos, 9, 0, get_own, &o), q = flow_draw(&s, squares, pos, 9, 0, get_own, &none);
        assert(p == q && !memcmp(px, squares, sizeof(px)));
    }
    /* Drawn out to a square and packed, it is drawn in its own shape again. */
    static uint16_t half[164 * 82], whole[SIDE * SIDE];
    for (int y = 0; y < 82; y++)
        for (int x = 0; x < 164; x++)
            half[y * 164 + x] = y < 41 ? red : 0x07e0;
    flow_stretch(half, 164, 82, 164, whole);
    for (int y = 0; y < SIDE; y++)
        assert(whole[y * SIDE + 7] == (y < SIDE / 2 ? red : 0x07e0));
    /* At every place in the row and through a turn, with odd shapes: nothing written outside, nothing read past. */
    static const int SHAPES[][2] = {{164, 1}, {1, 164}, {164, 120}, {99, 164}};
    for (int k = 0; k < 4; k++)
        for (float pos = -0.4f; pos < 8.4f; pos += 0.3f) {
            o.which = (int)(pos + 0.5f);
            o.w = SHAPES[k][0];
            o.h = SHAPES[k][1];
            flow_draw(&s, px, pos, 9, 0, get_own, &o);
            flow_draw(&s, px, (float)o.which, 9, 0.7f, get_own, &o);
        }
    puts("FLOW_OWN_SHAPE_OK");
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
    /* The reflection at the middle cover's foot: 116 of 256 of the cover (D440), so 14 steps of 32 on its first row, and
     * gone by the end of its length. */
    {
        uint16_t was = c.solid_px[3];
        c.solid_px[3] = 0xffff;
        flow_draw(&s, px, 3, 9, 0, get, &c);
        int foot = s.cy + MIDDLE / 2;
        assert(px[(foot - 1) * W + s.cx] == 0xffff);
        printf("FLOW_REFLECTION foot=%d of 63\n", px[foot * W + s.cx] >> 5 & 63);
        assert((px[foot * W + s.cx] >> 5 & 63) == 63 * 14 / 32);
        assert(!px[(foot + (int)(MIDDLE * 0.42f) + 1) * W + s.cx]);
        c.solid_px[3] = was;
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
        FlowCover back = {card, CW, CH, CW, NULL, 0, 0};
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
    /* Throws (D441), the numbers Android's ThrowFeelTest has: where each lands, in how long, and that it leaves at the
     * finger's own speed. */
    {
        float to;
        uint32_t ms;
        assert(flow_throw_plan(&FLOW_THROW_NOW, 100, 10, 1000, &to, &ms) == 2 && to == 106 && ms == 1200);
        assert(flow_throw_plan(&FLOW_THROW_BEFORE, 100, 10, 1000, &to, &ms) == 3 && to == 105 && ms == 1500);
        assert(flow_throw_plan(&FLOW_THROW_NOW, 100, 36, 1000, &to, &ms) == 2 && to == 122 && ms == 1222);
        assert(flow_throw_plan(&FLOW_THROW_NOW, 100, 90, 1000, &to, &ms) == 2 && to == 122 && ms == 1222); /* no faster */
        assert(flow_throw_plan(&FLOW_THROW_NOW, 100, -10, 1000, &to, &ms) == 2 && to == 94 && ms == 1200);
        for (float v = 2; v <= 36; v += 0.5f) { /* further and sooner than before, at every speed */
            float was_to;
            uint32_t was_ms;
            flow_throw_plan(&FLOW_THROW_NOW, 100, v, 1000, &to, &ms);
            flow_throw_plan(&FLOW_THROW_BEFORE, 100, v, 1000, &was_to, &was_ms);
            assert(to >= was_to && (ms < was_ms || to > was_to));
            assert(ms >= 200 && ms <= 1600);
            if (ms > 200 && ms < 1600) /* its first moment's pace, 2 x way / time, is the finger's */
                assert(fabsf(2 * (to - 100) / (float)ms * 1000 - v) < 0.05f);
        }
        assert(flow_throw_plan(&FLOW_THROW_NOW, 3, 30, 5, &to, &ms) == 2 && to == 4 && ms == 200); /* the last album */
        assert(flow_throw_plan(&FLOW_THROW_NOW, 3.3f, 0.2f, 50, &to, &ms) == 3 && to == 3 && ms == 300); /* hardly moving */
        assert(flow_throw_plan(&FLOW_THROW_NOW, 4.6f, 20, 5, &to, &ms) == 3 && to == 4 && ms == 300); /* pulled past the end */
        assert(flow_throw_plan(&FLOW_THROW_NOW, -0.5f, -20, 5, &to, &ms) == 3 && to == 0 && ms == 300);
        assert(flow_throw_plan(&FLOW_THROW_NOW, 0, 20, 1, &to, &ms) == 3 && to == 0);
    }
    own_shape_test(out);
    puts("FLOW_TEST_OK");
    for (int a = 0; a < ALBUMS; a++) {
        free(c.side[a]);
        free(c.middle[a]);
        free(c.packed[a]);
    }
    free(px);
    free(again);
    return 0;
}
