/* Cover Flow's picture (D190); see flow.h. */
#include "flow.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SIDE_MAX 14 /* side covers looked at each way; past these every one is off the picture */
#define HALF_PI 1.5707964f
/* The look chosen from captures (D190): side covers turned 76 degrees, their near edges at 0.8 of the middle
 * cover's height, 0.115 of a cover apart, the eye 3.2 covers away. */
#define FLOW_LOOK 76.0f, 0.80f, 0.115f, 3.2f
/* With a larger middle cover (D192: 256 of 480, a 533rd of the width) the side covers stand steeper and closer, so
 * that four still show either side, as on the iPod: 80 degrees, near edges at 0.78, 0.065 apart, the eye 3.4
 * covers away. Between the two the look goes over by the cover's share of the width. */
#define FLOW_LOOK_TIGHT 80.0f, 0.78f, 0.065f, 3.4f
#define FLOW_SHARE_ROOMY 0.45f
#define FLOW_SHARE_TIGHT 0.533f

/* Floor and ceiling for the screen's range (well inside +-65536), without a call into the maths library. */
static inline int down(float v) {
    return (int)(v + 65536.0f) - 65536;
}
static inline int up(float v) {
    return 65536 - (int)(65536.0f - v);
}

/* A cover or card where it stands: its middle across (xc) and back (zc) from the middle cover's, its
 * middle's height on the screen, its size, and its turn. */
typedef struct {
    int index;
    float d, xc, zc, ca, sa, cw, ch;
    float wide, tall; /* the share of that size a cover in its own shape stands in: on its foot, in the middle (D449) */
    int cy;
    bool reflect;
} Placed;

void flow_shares(int w, int h, float *wide, float *tall) {
    int longest = w > h ? w : h;
    *wide = *tall = 1;
    if (w <= 0 || h <= 0 || (float)abs(w - h) <= (float)longest * 0.015f)
        return;
    *wide = (float)w / (float)longest;
    *tall = (float)h / (float)longest;
}
void flow_stretch(const uint16_t *pixels, int w, int h, int stride, uint16_t out[FLOW_PACK_SIDE * FLOW_PACK_SIDE]) {
    for (int y = 0; y < FLOW_PACK_SIDE; y++)
        for (int x = 0; x < FLOW_PACK_SIDE; x++)
            out[y * FLOW_PACK_SIDE + x] = pixels[((2 * y + 1) * h / (2 * FLOW_PACK_SIDE)) * stride + (2 * x + 1) * w / (2 * FLOW_PACK_SIDE)];
}

void flow_tune(FlowShape *s, float angle_degrees, float near_scale, float step_share, float camera_share) {
    float S = (float)s->cover;
    s->camera = camera_share * S;
    s->angle = angle_degrees * 3.14159265f / 180.0f;
    /* The side covers' near edges at `near_scale` of the middle cover's height; the far edges where that puts them. */
    float near_back = s->camera * (1.0f / near_scale - 1.0f), half_turned = 0.5f * S * sinf(s->angle);
    s->depth = near_back + half_turned;
    float far_scale = s->camera / (s->camera + s->depth + half_turned);
    /* The first one's far edge just clear of the middle cover, 4 % of a cover between them. */
    s->first = (0.5f * S + 0.04f * S) / far_scale + 0.5f * S * cosf(s->angle);
    s->step = step_share * S;
    s->sin_angle = sinf(s->angle);
}
void flow_shape(FlowShape *s, int width, int height, int cover, int cy) {
    memset(s, 0, sizeof(*s));
    s->width = width;
    s->height = height;
    s->cover = cover;
    s->cx = width / 2;
    s->cy = cy;
    {
        static const float roomy[] = {FLOW_LOOK}, tight[] = {FLOW_LOOK_TIGHT};
        float share = (float)cover / (float)(width > 0 ? width : 1);
        float t = (share - FLOW_SHARE_ROOMY) / (FLOW_SHARE_TIGHT - FLOW_SHARE_ROOMY);
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        float look[4];
        for (int i = 0; i < 4; i++)
            look[i] = roomy[i] + (tight[i] - roomy[i]) * t;
        flow_tune(s, look[0], look[1], look[2], look[3]);
    }
    s->reflect = 0.42f;
    s->reflect_inverse = 1.0f / s->reflect;
    s->fade = 116; /* a quarter up on the 92 it was before D440 */
    s->shade_near = 18;
    s->shade_far = 74;
    s->floor = 0;
    s->blank = 0x3186; /* a dark grey card */
}
void flow_band(const FlowShape *s, float flip, int *top, int *bottom) {
    /* The tallest a cover gets: the middle one at rest, or part way round with its near edge nearer the eye.
     * No other is ever taller than the middle one: a cover on its way out goes back as fast as it turns. */
    float half = 0.5f * (float)s->cover, tall = flip > 0 ? half * s->camera / (s->camera - half) : half;
    int t = s->cy - (int)ceilf(tall) - 2, b = s->cy + (int)ceilf(tall + 2.0f * tall * s->reflect) + 2;
    t = t < 0 ? 0 : t & ~1; /* in pairs of rows, as they are turned from columns */
    b = b >= s->height ? s->height - 1 : b;
    if ((b - t + 1) & 1 && b + 1 < s->height)
        b++;
    *top = t;
    *bottom = b;
}
static void fill_rows(const FlowShape *s, uint16_t *dst, int top, int bottom) {
    if (bottom < top)
        return;
    uint16_t *p = dst + top * s->width, *end = dst + (bottom + 1) * s->width;
    if (!s->floor)
        memset(p, 0, (size_t)(end - p) * 2);
    else
        while (p < end)
            *p++ = s->floor;
}
void flow_fill(const FlowShape *s, uint16_t *dst) {
    fill_rows(s, dst, 0, s->height - 1);
}

static void place(const FlowShape *s, int index, float pos, float flip, Placed *p) {
    float d = (float)index - pos, ad = fabsf(d), sign = d < 0 ? -1.0f : 1.0f, a;
    p->index = index;
    p->d = d;
    p->cw = p->ch = (float)s->cover;
    p->wide = p->tall = 1;
    p->cy = s->cy;
    p->reflect = true;
    if (ad < 1) { /* on its way between the middle and the first place at the side */
        p->xc = sign * s->first * ad;
        p->zc = s->depth * ad;
        a = -sign * s->angle * ad;
    } else {
        p->xc = sign * (s->first + (ad - 1) * s->step);
        p->zc = s->depth;
        a = -sign * s->angle;
    }
    if (flip > 0 && ad < 0.5f) /* the middle one turning round to its tracks */
        a += (flip < 1 ? flip : 1) * HALF_PI;
    p->ca = cosf(a);
    p->sa = sinf(a);
}
/* The screen's x, from the middle, of the point `u` along a cover from its middle. */
static float screen_x(const FlowShape *s, const Placed *p, float u) {
    return (p->xc + u * p->ca) * s->camera / (s->camera + p->zc + u * p->sa);
}
/* The point along the cover that the screen shows at `sx` from the middle. */
static float along(const FlowShape *s, const Placed *p, float sx) {
    float F = s->camera;
    return (sx * (F + p->zc) - p->xc * F) / (F * p->ca - sx * p->sa);
}
/* The columns a placed cover covers, unclipped; false when it is edge on. */
static bool columns(const FlowShape *s, const Placed *p, int *from, int *to) {
    if (p->ca < 0.01f)
        return false;
    float half = 0.5f * p->cw * p->wide;
    float left = screen_x(s, p, -half) + (float)s->cx, right = screen_x(s, p, half) + (float)s->cx;
    *from = (int)ceilf(left - 0.5f);
    *to = (int)floorf(right - 0.5f);
    return *from <= *to;
}
bool flow_span(const FlowShape *s, float pos, int index, int *left, int *right) {
    Placed p;
    place(s, index, pos, 0, &p);
    return columns(s, &p, left, right) && *right >= 0 && *left < s->width;
}

const FlowThrow FLOW_THROW_NOW = {0.6f, 2, 0.2f, 1.6f};
const FlowThrow FLOW_THROW_BEFORE = {0.45f, 3, 0.25f, 2.0f};
static float in_row(float p, float last) {
    return p < 0 ? 0 : p > last ? last : p;
}
int flow_throw_plan(const FlowThrow *feel, float pos, float speed, int count, float *to, uint32_t *ms) {
    float last = count > 1 ? (float)(count - 1) : 0;
    speed = speed > FLOW_SPEED_MAX ? FLOW_SPEED_MAX : speed < -FLOW_SPEED_MAX ? -FLOW_SPEED_MAX : speed;
    *to = in_row(roundf(in_row(pos + speed * feel->carry, last)), last);
    *ms = 300;
    float way = *to - pos;
    if (fabsf(speed) <= 0.5f || way * speed <= 0)
        return 3;
    float seconds = (float)feel->power * fabsf(way) / fabsf(speed);
    seconds = seconds < feel->least ? feel->least : seconds > feel->most ? feel->most : seconds;
    *ms = (uint32_t)(seconds * 1000);
    return feel->power;
}

/* A blend of two RGB565 colours at f/32 of the first: a cover's edge row, part covered. */
static inline uint16_t mix32(uint32_t a, uint32_t b, uint32_t f) {
    uint32_t x = (a | a << 16) & 0x07E0F81Fu, y = (b | b << 16) & 0x07E0F81Fu;
    x = ((x * f + y * (32 - f)) >> 5) & 0x07E0F81Fu;
    return (uint16_t)(x | x >> 16);
}
/* RGB565 at f/32 of its brightness, in one multiply: the three colours spread apart in a word, so that none
 * reaches into the next. 32 steps are as fine as the screen's red and blue. */
static inline uint16_t dim32(uint32_t c, uint32_t f) {
    uint32_t x = (c | c << 16) & 0x07E0F81Fu;
    x = (x * f >> 5) & 0x07E0F81Fu;
    return (uint16_t)(x | x >> 16);
}

/* ---- packed covers (D418) ---- */

typedef struct {
    float r, g, b;
} Rgb; /* each 0 to 63, as green is */
static Rgb rgb_of(uint16_t c) {
    return (Rgb){(float)(c >> 11) * (63.0f / 31.0f), (float)(c >> 5 & 63), (float)(c & 31) * (63.0f / 31.0f)};
}
static int level(float v, int most) {
    int n = (int)(v * (float)most / 63.0f + 0.5f);
    return v <= 0 ? 0 : n > most ? most : n;
}
static uint16_t of_rgb(Rgb c) {
    return (uint16_t)(level(c.r, 31) << 11 | level(c.g, 63) << 5 | level(c.b, 31));
}
/* The four colours of a block: its two, and those a third and two thirds between. */
static inline void pack_palette(uint32_t a, uint32_t b, uint16_t out[4]) {
    out[0] = (uint16_t)a;
    out[1] = (uint16_t)b;
    out[2] = mix32(a, b, 21);
    out[3] = mix32(a, b, 11);
}
/* The nearest of a block's four colours for every pixel, and how far off they are in all. */
static float pack_pick(const Rgb px[16], uint16_t a, uint16_t b, uint32_t *picks) {
    uint16_t colours[4];
    Rgb at[4];
    float off = 0;
    pack_palette(a, b, colours);
    for (int i = 0; i < 4; i++)
        at[i] = rgb_of(colours[i]);
    *picks = 0;
    for (int i = 0; i < 16; i++) {
        float least = 1e9f;
        uint32_t pick = 0;
        for (uint32_t k = 0; k < 4; k++) {
            float r = px[i].r - at[k].r, g = px[i].g - at[k].g, bl = px[i].b - at[k].b, d = r * r + g * g + bl * bl;
            if (d < least) {
                least = d;
                pick = k;
            }
        }
        off += least;
        *picks |= pick << (2 * i);
    }
    return off;
}
/* Two colours for a block: the ends of the line its pixels lie along, and then, with each pixel's place on it known,
 * the two that fit those places best, where they come nearer. */
static void pack_block(const Rgb px[16], uint8_t out[8]) {
    Rgb mean = {0, 0, 0}, axis = {0, 0, 0};
    for (int i = 0; i < 16; i++) {
        mean.r += px[i].r / 16;
        mean.g += px[i].g / 16;
        mean.b += px[i].b / 16;
    }
    float far = -1;
    for (int i = 0; i < 16; i++) { /* begun at the pixel furthest from the middle */
        Rgb d = {px[i].r - mean.r, px[i].g - mean.g, px[i].b - mean.b};
        float l = d.r * d.r + d.g * d.g + d.b * d.b;
        if (l > far) {
            far = l;
            axis = d;
        }
    }
    uint16_t a = of_rgb(mean), b = a;
    uint32_t picks = 0;
    if (far > 0.01f) {
        for (int turn = 0; turn < 3; turn++) { /* and turned to the way they spread */
            Rgb sum = {0, 0, 0};
            for (int i = 0; i < 16; i++) {
                Rgb d = {px[i].r - mean.r, px[i].g - mean.g, px[i].b - mean.b};
                float t = d.r * axis.r + d.g * axis.g + d.b * axis.b;
                sum.r += d.r * t;
                sum.g += d.g * t;
                sum.b += d.b * t;
            }
            float l = sqrtf(sum.r * sum.r + sum.g * sum.g + sum.b * sum.b);
            if (l < 1e-6f)
                break;
            axis = (Rgb){sum.r / l, sum.g / l, sum.b / l};
        }
        float from = 1e9f, to = -1e9f;
        for (int i = 0; i < 16; i++) {
            float t = (px[i].r - mean.r) * axis.r + (px[i].g - mean.g) * axis.g + (px[i].b - mean.b) * axis.b;
            from = t < from ? t : from;
            to = t > to ? t : to;
        }
        a = of_rgb((Rgb){mean.r + axis.r * from, mean.g + axis.g * from, mean.b + axis.b * from});
        b = of_rgb((Rgb){mean.r + axis.r * to, mean.g + axis.g * to, mean.b + axis.b * to});
        float off = pack_pick(px, a, b, &picks);
        static const float SHARE[4] = {1, 0, 21.0f / 32, 11.0f / 32}; /* of the first colour */
        float aa = 0, ab = 0, bb = 0;
        Rgb ax = {0, 0, 0}, bx = {0, 0, 0};
        for (int i = 0; i < 16; i++) {
            float s = SHARE[picks >> (2 * i) & 3], t = 1 - s;
            aa += s * s;
            ab += s * t;
            bb += t * t;
            ax = (Rgb){ax.r + s * px[i].r, ax.g + s * px[i].g, ax.b + s * px[i].b};
            bx = (Rgb){bx.r + t * px[i].r, bx.g + t * px[i].g, bx.b + t * px[i].b};
        }
        float det = aa * bb - ab * ab;
        if (det > 1e-4f) {
            uint16_t a2 = of_rgb((Rgb){(ax.r * bb - bx.r * ab) / det, (ax.g * bb - bx.g * ab) / det, (ax.b * bb - bx.b * ab) / det});
            uint16_t b2 = of_rgb((Rgb){(bx.r * aa - ax.r * ab) / det, (bx.g * aa - ax.g * ab) / det, (bx.b * aa - ax.b * ab) / det});
            uint32_t picks2;
            if (pack_pick(px, a2, b2, &picks2) < off) {
                a = a2;
                b = b2;
                picks = picks2;
            }
        }
    }
    uint16_t ends[2] = {a, b};
    memcpy(out, ends, 4);
    memcpy(out + 4, &picks, 4);
}
void flow_pack(const uint16_t *pixels, int stride, uint8_t out[FLOW_PACK_BYTES]) {
    for (int bx = 0; bx < FLOW_PACK_BLOCKS; bx++)
        for (int by = 0; by < FLOW_PACK_BLOCKS; by++, out += 8) {
            Rgb px[16];
            for (int i = 0; i < 16; i++)
                px[i] = rgb_of(pixels[(by * 4 + (i & 3)) * stride + bx * 4 + (i >> 2)]);
            pack_block(px, out);
        }
}
void flow_unpack_column(const uint8_t *packed, int x, uint16_t out[FLOW_PACK_SIDE]) {
    const uint8_t *block = packed + (x >> 2) * FLOW_PACK_BLOCKS * 8;
    for (int by = 0; by < FLOW_PACK_BLOCKS; by++, block += 8, out += 4) {
        uint16_t ends[2], colours[4];
        memcpy(ends, block, 4);
        uint32_t picks = block[4 + (x & 3)]; /* this column's four pixels are one byte */
        pack_palette(ends[0], ends[1], colours);
        out[0] = colours[picks & 3];
        out[1] = colours[picks >> 2 & 3];
        out[2] = colours[picks >> 4 & 3];
        out[3] = colours[picks >> 6];
    }
}

/* The covers are drawn a column at a time, into a picture kept by columns, and only then turned into rows.
 * On the players' processor (the X1600E) a column of stores, each to another cache line, costs five to six
 * times a row's, and a row's worth of a turned cover's work, with a multiply and two loads that wait on each
 * other for every pixel, costs more than both: measured on the RS2 II, 53 ns a pixel drawn by rows, 26 drawn
 * down columns and turned (D190). */
#define STRIP 32 /* columns at a time: their scratch stays in the processor's cache from the drawing to the turn */
static uint16_t *scratch;
static int scratch_rows, scratch_cols, strip_x0; /* strip_x0: the picture's column the scratch's first is */
static bool scratch_ready(int cols, int rows) {
    if (scratch && cols <= scratch_cols && rows <= scratch_rows)
        return true;
    free(scratch);
    scratch = malloc((size_t)cols * (size_t)rows * 2);
    scratch_cols = scratch ? cols : 0;
    scratch_rows = scratch ? rows : 0;
    return scratch != NULL;
}
void flow_release(void) {
    free(scratch);
    scratch = NULL;
    scratch_rows = scratch_cols = 0;
}
/* Rows y0 .. y0 + n - 1 of columns x0 .. x1 between the picture and the scratch (by columns, `n` rows each,
 * n even): two pixels of two rows at a time, as words. */
static void scratch_to_rows(const FlowShape *s, uint16_t *dst, int y0, int n, int x0, int x1) {
    const int W = s->width, H = s->height;
    for (int bx = x0; bx <= x1; bx += 16) {
        int ex = bx + 15 < x1 ? bx + 15 : x1;
        for (int j = 0; j < n; j += 2) {
            int y = y0 + j;
            uint16_t *r0 = dst + y * W, *r1 = r0 + W;
            bool second = y + 1 < H;
            int x = bx;
            if (x & 1) { /* to a word's edge */
                uint32_t a = *(const uint32_t *)(scratch + (x - strip_x0) * n + j);
                r0[x] = (uint16_t)a;
                if (second)
                    r1[x] = (uint16_t)(a >> 16);
                x++;
            }
            for (; x + 1 <= ex; x += 2) {
                const uint32_t *c = (const uint32_t *)(scratch + (x - strip_x0) * n + j);
                uint32_t a = c[0], b = c[n / 2];
                *(uint32_t *)(r0 + x) = (a & 0xffffu) | b << 16;
                if (second)
                    *(uint32_t *)(r1 + x) = a >> 16 | (b & 0xffff0000u);
            }
            if (x == ex) {
                uint32_t a = *(const uint32_t *)(scratch + (x - strip_x0) * n + j);
                r0[x] = (uint16_t)a;
                if (second)
                    r1[x] = (uint16_t)(a >> 16);
            }
        }
    }
}
static void rows_to_scratch(const FlowShape *s, const uint16_t *src, int y0, int n, int x0, int x1) {
    const int W = s->width, H = s->height;
    for (int bx = x0; bx <= x1; bx += 16) {
        int ex = bx + 15 < x1 ? bx + 15 : x1;
        for (int j = 0; j < n; j += 2) {
            int y = y0 + j;
            const uint16_t *r0 = src + y * W, *r1 = y + 1 < H ? r0 + W : r0;
            for (int x = bx; x <= ex; x++)
                *(uint32_t *)(scratch + (x - strip_x0) * n + j) = r0[x] | (uint32_t)r1[x] << 16;
        }
    }
}

/* Columns `from` to `to` of one placed cover, with its reflection, into the scratch: rows y0 .. y0 + n - 1. */
static long draw_cover(const FlowShape *s, const Placed *p, const FlowCover *c, int from, int to, int y0, int n) {
    const float F = s->camera, CW = p->cw * p->wide, CH = p->ch, half = 0.5f * CW, square = 0.5f * p->cw;
    const bool packed = !c->pixels && c->packed, blank = !c->pixels && !packed;
    const int cw = blank ? 1 : c->w, chh = blank ? 1 : c->h, stride = blank ? 0 : packed ? 1 : c->stride;
    uint16_t unpacked[FLOW_PACK_SIDE]; /* the packed picture's column sx_now */
    int sx_now = -1;
    const uint16_t blank_px = s->blank;
    float turn = fabsf(p->sa) / s->sin_angle;
    if (turn > 1 || !p->reflect)
        turn = p->reflect ? 1 : 0; /* the card is lit evenly */
    /* The floor's share of a reflection's pixel at each strength: added to the picture's share, with nothing
     * to carry, since the two shares make the whole. */
    uint16_t floor_at[33];
    for (int f = 0; f <= 32; f++)
        floor_at[f] = dim32(s->floor, (uint32_t)(32 - f));
    long written = 0;
    for (int x = from; x <= to; x++) {
        float u = along(s, p, (float)x + 0.5f - (float)s->cx);
        u = u < -half ? -half : u > half ? half : u;
        float depth = F + p->zc + u * p->sa, h = CH * F / depth, top = (float)p->cy - 0.5f * h, bot = top + h;
        if (p->tall < 1)
            top = bot - h * p->tall;
        /* Darker towards the edge turned away. */
        float far = p->sa >= 0 ? (u + square) / p->cw : (square - u) / p->cw;
        int dark = (int)(turn * ((float)s->shade_near + (float)(s->shade_far - s->shade_near) * far));
        uint32_t light = (uint32_t)(256 - dark + 4) >> 3; /* of 32 */
        light = light > 32 ? 32 : light;
        int sx = blank ? 0 : (int)((u + half) * (float)cw / CW);
        sx = sx < 0 ? 0 : sx >= cw ? cw - 1 : sx;
        if (packed && sx != sx_now) {
            flow_unpack_column(c->packed, sx, unpacked);
            sx_now = sx;
        }
        const uint16_t *col = blank ? &blank_px : packed ? unpacked : c->pixels + sx;
        float per_row = (float)chh * 65536.0f * depth / (CH * p->tall * F); /* the picture's rows a screen row */
        int first = up(top), last = down(bot) - 1;
        uint32_t dv = blank ? 0 : (uint32_t)per_row;
        uint32_t v0 = blank ? 0 : (uint32_t)(((float)first + 0.5f - top) * per_row);
        while (last >= first && v0 + (uint32_t)(last - first) * dv >= (uint32_t)chh << 16) /* never past its foot */
            last--;
        uint16_t *column = scratch + (x - strip_x0) * n; /* its row r is column[r - y0] */
        /* The edge rows part covered, blended, so a turned cover's slanting top and foot are smooth. */
        int foot = down(bot);
        float above = (float)first - top, below = bot - (float)foot;
        if (above > 0.02f && first - 1 >= y0 && first - 1 < y0 + n) {
            uint32_t px = col[0];
            column[first - 1 - y0] = mix32(light >= 32 ? px : dim32(px, light), column[first - 1 - y0], (uint32_t)(above * 32.0f));
            written++;
        }
        int a = first < y0 ? y0 : first, b = last >= y0 + n ? y0 + n - 1 : last;
        if (a <= b) {
            uint32_t v = v0 + (uint32_t)(a - first) * dv;
            uint16_t *out = column + (a - y0), *end = column + (b + 1 - y0);
            if (light >= 32)
                for (; out < end; v += dv)
                    *out++ = col[(v >> 16) * stride];
            else
                for (; out < end; v += dv)
                    *out++ = dim32(col[(v >> 16) * stride], light);
            written += b - a + 1;
        }
        if (below > 0.02f && foot >= y0 && foot < y0 + n) {
            uint32_t px = col[(chh - 1) * stride];
            column[foot - y0] = mix32(light >= 32 ? px : dim32(px, light), column[foot - y0], (uint32_t)(below * 32.0f));
            written++;
        }
        /* The reflection: the cover upside down under its foot, fading into the floor, and no longer than it is tall. */
        if (!p->reflect || s->fade <= 0)
            continue;
        float length = h * s->reflect;
        int ra = up(bot), rb = down(bot + length) - 1;
        float d0 = (float)ra + 0.5f - bot, f0 = (float)s->fade * (float)light / 256.0f; /* of 32 */
        int32_t v = blank ? 0 : (int32_t)((float)chh * 65536.0f) - 1 - (int32_t)(d0 * per_row);
        float fade_row = f0 * 65536.0f * s->reflect_inverse * depth / (CH * F); /* f0 / length, a row's fall */
        int32_t df = (int32_t)fade_row, f = (int32_t)(f0 * 65536.0f) - (int32_t)(d0 * fade_row);
        if (ra < y0) { /* rows above the scratch: stepped past */
            v -= (y0 - ra) * (int32_t)dv;
            f -= (y0 - ra) * df;
            ra = y0;
        }
        rb = rb >= y0 + n ? y0 + n - 1 : rb;
        uint16_t *out = column + (ra - y0);
        for (int r = ra; r <= rb && v >= 0 && f > 0; r++, v -= (int32_t)dv, f -= df, written++) {
            uint32_t k = (uint32_t)f >> 16;
            *out++ = (uint16_t)(dim32(col[((uint32_t)v >> 16) * stride], k) + floor_at[k]);
        }
    }
    return written;
}

/* A cover to draw this frame: where it stands, its picture, and the columns of it that show. */
typedef struct {
    Placed p;
    FlowCover c;
    int a, b;
} Todo;

/* The cover at p, in its own shape if it has one, in columns a to b of the picture. True where it hides all behind it: a
 * square one. Past the others those behind show, above and beside them. */
static bool todo_add(const FlowShape *s, Todo *list, int *count, const Placed *p, int a, int b, FlowGet get, void *user) {
    Todo *t = &list[*count];
    t->p = *p;
    t->a = a;
    t->b = b;
    memset(&t->c, 0, sizeof(t->c));
    if (!get(p->index, &t->c, user) || t->c.w <= 0 || t->c.h <= 0) {
        t->c.pixels = NULL;
        t->c.packed = NULL;
        t->c.wide = t->c.tall = 0;
    }
    bool own = t->c.wide > 0 && t->c.tall > 0 && (t->c.wide < 1 || t->c.tall < 1);
    if (own) {
        int from, to;
        t->p.wide = t->c.wide;
        t->p.tall = t->c.tall;
        if (!columns(s, &t->p, &from, &to))
            return false;
        t->a = a > from ? a : from;
        t->b = b < to ? b : to;
        if (t->a > t->b)
            return false;
    }
    (*count)++;
    return !own;
}
static void scratch_floor(const FlowShape *s, int pixels) {
    if (!s->floor)
        memset(scratch, 0, (size_t)pixels * 2);
    else
        for (uint16_t *p = scratch, *end = scratch + pixels; p < end; p++)
            *p = s->floor;
}

long flow_draw(const FlowShape *s, uint16_t *dst, float pos, int count, float flip, FlowGet get, void *user) {
    const int W = s->width;
    int y0, y1;
    flow_band(s, flip, &y0, &y1);
    int n = (y1 - y0 + 2) & ~1;
    if (!scratch_ready(STRIP, n)) { /* no memory: the floor, and no covers */
        fill_rows(s, dst, y0, y1);
        return 0;
    }
    Todo todo[2 * SIDE_MAX + 2];
    int todos = 0;
    Placed p;
    int from, to;
    /* The side covers wholly turned, nearest first, each drawn only where the nearer ones are not: on the
     * left the nearer one covers everything from its own left edge in. They are drawn in that order. */
    int limit = W - 1;
    for (int i = (int)floorf(pos - 1.0f + 1e-4f), k = 0; count > 0 && i >= 0 && k < SIDE_MAX && limit >= 0; i--, k++) {
        if (i >= count)
            continue;
        place(s, i, pos, 0, &p);
        if (!columns(s, &p, &from, &to))
            continue;
        int a = from < 0 ? 0 : from, b = to > limit ? limit : to;
        bool hides = a > b || todo_add(s, todo, &todos, &p, a, b, get, user);
        if (hides && from - 1 < limit)
            limit = from - 1;
    }
    int lefts = todos;
    limit = 0;
    for (int i = (int)ceilf(pos + 1.0f - 1e-4f), k = 0; i < count && k < SIDE_MAX && limit < W; i++, k++) {
        if (i < 0)
            continue;
        place(s, i, pos, 0, &p);
        if (!columns(s, &p, &from, &to))
            continue;
        int a = from < limit ? limit : from, b = to >= W ? W - 1 : to;
        bool hides = a > b || todo_add(s, todo, &todos, &p, a, b, get, user);
        if (hides && to + 1 > limit)
            limit = to + 1;
    }
    /* Drawn from the furthest in: where one doesn't hide all behind it (D449) they overlap. */
    for (int k = 0; k < 2; k++)
        for (int i = k ? lefts : 0, j = (k ? todos : lefts) - 1; i < j; i++, j--) {
            Todo t = todo[i];
            todo[i] = todo[j];
            todo[j] = t;
        }
    /* Then the one or two on their way to or from the middle, the one further out first. */
    int lo = (int)floorf(pos), order[2] = {lo, lo + 1};
    if (fabsf((float)order[0] - pos) < fabsf((float)order[1] - pos)) {
        order[0] = lo + 1;
        order[1] = lo;
    }
    for (int k = 0; k < 2; k++) {
        int i = order[k];
        if (i < 0 || i >= count || fabsf((float)i - pos) >= 1.0f - 1e-4f)
            continue;
        place(s, i, pos, flip, &p);
        if (!columns(s, &p, &from, &to))
            continue;
        int a = from < 0 ? 0 : from, b = to >= W ? W - 1 : to;
        if (a <= b)
            todo_add(s, todo, &todos, &p, a, b, get, user);
    }
    /* A strip of columns at a time: its floor, every cover that crosses it in order, then turned into rows. */
    long written = 0;
    for (int sx = 0; sx < W; sx += STRIP) {
        int ex = sx + STRIP - 1 < W ? sx + STRIP - 1 : W - 1;
        strip_x0 = sx;
        scratch_floor(s, (ex - sx + 1) * n);
        for (int k = 0; k < todos; k++) {
            int a = todo[k].a > sx ? todo[k].a : sx, b = todo[k].b < ex ? todo[k].b : ex;
            if (a <= b)
                written += draw_cover(s, &todo[k].p, &todo[k].c, a, b, y0, n);
        }
        scratch_to_rows(s, dst, y0, n, sx, ex);
    }
    return written;
}

long flow_draw_card(const FlowShape *s, uint16_t *dst, const FlowCover *card, int mid_y, float turn, float scale) {
    Placed p = {.index = -1, .cw = (float)card->w * scale, .ch = (float)card->h * scale, .wide = 1, .tall = 1, .cy = mid_y};
    float a = -(turn < 0 ? 0 : turn > 1 ? 1 : turn) * HALF_PI;
    p.ca = cosf(a);
    p.sa = sinf(a);
    int from, to;
    if (!columns(s, &p, &from, &to))
        return 0;
    from = from < 0 ? 0 : from;
    to = to >= s->width ? s->width - 1 : to;
    /* The rows it can reach, its near edge the tallest. */
    float tall = 0.5f * p.ch * s->camera / (s->camera - 0.5f * p.cw * fabsf(p.sa)) + 2;
    int y0 = (mid_y - (int)ceilf(tall)) & ~1, y1 = mid_y + (int)ceilf(tall);
    y0 = y0 < 0 ? 0 : y0;
    y1 = y1 >= s->height ? s->height - 1 : y1;
    int n = (y1 - y0 + 2) & ~1;
    if (from > to || n <= 0 || !scratch_ready(STRIP, n))
        return 0;
    long written = 0;
    for (int sx = from; sx <= to; sx += STRIP) { /* what is there already, under the card's corners, comes along */
        int ex = sx + STRIP - 1 < to ? sx + STRIP - 1 : to;
        strip_x0 = sx;
        rows_to_scratch(s, dst, y0, n, sx, ex);
        written += draw_cover(s, &p, card, sx, ex, y0, n);
        scratch_to_rows(s, dst, y0, n, sx, ex);
    }
    return written;
}

/* Whether (x, y) is on the placed cover itself, not its reflection. */
static bool on_cover(const FlowShape *s, const Placed *p, int x, int y) {
    int from, to;
    if (!columns(s, p, &from, &to) || x < from || x > to)
        return false;
    float half = 0.5f * p->cw, u = along(s, p, (float)x + 0.5f - (float)s->cx);
    u = u < -half ? -half : u > half ? half : u;
    float h = p->ch * s->camera / (s->camera + p->zc + u * p->sa), top = (float)p->cy - 0.5f * h;
    return (float)y + 0.5f >= top && (float)y + 0.5f <= top + h;
}
int flow_hit(const FlowShape *s, float pos, int count, int x, int y) {
    Placed p;
    /* In the order they are seen: the middle ones on top, then each side's nearest. */
    int lo = (int)floorf(pos), order[2] = {lo, lo + 1};
    if (fabsf((float)order[0] - pos) > fabsf((float)order[1] - pos)) {
        order[0] = lo + 1;
        order[1] = lo;
    }
    for (int k = 0; k < 2; k++) {
        int i = order[k];
        if (i < 0 || i >= count || fabsf((float)i - pos) >= 1.0f - 1e-4f)
            continue;
        place(s, i, pos, 0, &p);
        if (on_cover(s, &p, x, y))
            return i;
    }
    for (int i = (int)floorf(pos - 1.0f + 1e-4f), n = 0; i >= 0 && n < SIDE_MAX; i--, n++) {
        place(s, i, pos, 0, &p);
        if (i < count && on_cover(s, &p, x, y))
            return i;
    }
    for (int i = (int)ceilf(pos + 1.0f - 1e-4f), n = 0; i < count && n < SIDE_MAX; i++, n++) {
        place(s, i, pos, 0, &p);
        if (i >= 0 && on_cover(s, &p, x, y))
            return i;
    }
    return -1;
}
