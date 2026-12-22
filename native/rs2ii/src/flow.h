#ifndef OASIS_FLOW_H
#define OASIS_FLOW_H
/* Cover Flow's picture (D190): a row of covers seen from in front, the one in the middle facing the eye and
 * the ones either side turned towards it, standing on a dark floor with their reflections under them, as on
 * the iPod. Plain C on RGB565, with no LVGL in it, so the PC test can draw it and time it.
 *
 * LVGL turns pictures only in their own plane; a cover turned about its upright axis is a trapezoid whose
 * far edge is shorter than its near one. That is drawn a column at a time: every column of the screen a
 * turned cover crosses is one column of the cover (perspective-correct), stretched to the height the cover
 * has there. One division per column, two loads and a store per pixel, and next to nothing drawn twice: a
 * side cover hides the part of the one behind it, so that part is not drawn. */
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    const uint16_t *pixels; /* RGB565, `stride` pixels a row; NULL: none yet, a blank card */
    int w, h, stride;
    const uint8_t *packed; /* or, with no pixels, a picture flow_pack packed; w and h are FLOW_PACK_SIDE */
    float wide, tall;      /* its shape where it keeps its own (flow_shares, D449); 0: a square */
} FlowCover;
/* A cover of w by h in its own shape (D449): how much of a square cover's width and height it stands in, the longer side
 * all of it; both 1 within 1.5 % of square. */
void flow_shares(int w, int h, float *wide, float *tall);

/* A cover packed to a quarter of its pixels' room (D418), to be read from the card within a frame: blocks of 4x4, each
 * two colours and two bits a pixel for where between them it lies, as graphics processors keep their pictures. The
 * blocks and the pixels in them go down the columns, as the row is drawn, so a column of the picture is unpacked from a
 * few hundred bytes that lie together. */
#define FLOW_PACK_SIDE 164
#define FLOW_PACK_BLOCKS (FLOW_PACK_SIDE / 4)
#define FLOW_PACK_BYTES (FLOW_PACK_BLOCKS * FLOW_PACK_BLOCKS * 8)
void flow_pack(const uint16_t *pixels, int stride, uint8_t out[FLOW_PACK_BYTES]);
/* Column x of it, from the top. */
void flow_unpack_column(const uint8_t *packed, int x, uint16_t out[FLOW_PACK_SIDE]);
/* The whole of a picture drawn out to FLOW_PACK_SIDE both ways, to be packed: drawn, it has its own shape again. */
void flow_stretch(const uint16_t *pixels, int w, int h, int stride, uint16_t out[FLOW_PACK_SIDE * FLOW_PACK_SIDE]);

/* The row's shape for one picture size, worked out by flow_shape and tunable after. */
typedef struct {
    int width, height; /* the picture */
    int cover;         /* the middle cover's side at rest */
    int cx, cy;        /* the middle cover's middle */
    float camera;      /* the eye's distance in front of the middle cover, px */
    float angle;       /* a side cover's turn, radians */
    float depth;       /* how far behind the middle cover the side covers stand */
    float first;       /* the first side cover's middle, from the row's middle (px, at its depth) */
    float step;        /* the gap between side covers after it */
    float reflect;     /* the reflection's length, a share of the cover's */
    float reflect_inverse, sin_angle; /* worked out with the rest, for every column's use */
    int fade;          /* its strength at the cover's foot, of 256 */
    int shade_near;    /* how much a turned cover is darkened at its near edge, of 256 */
    int shade_far;     /* and at its far edge */
    uint16_t floor;    /* what the covers stand on */
    uint16_t blank;    /* a cover not here yet */
} FlowShape;

/* The cover at an album's place in the list, or false for none (a blank card is drawn). */
typedef bool (*FlowGet)(int index, FlowCover *out, void *user);

void flow_shape(FlowShape *s, int width, int height, int cover, int cy);
/* The row's look: a side cover's turn, its near edge's height against the middle cover's, the gap between
 * side covers and the eye's distance, both in covers. flow_shape's choice is in flow.c (FLOW_LOOK). */
void flow_tune(FlowShape *s, float angle_degrees, float near_scale, float step_share, float camera_share);
/* The rows flow_draw clears and draws in for that flip: everything outside them is left as it is. */
void flow_band(const FlowShape *s, float flip, int *top, int *bottom);
/* The whole picture as bare floor. */
void flow_fill(const FlowShape *s, uint16_t *dst);
/* Draws the covers around `pos` (0 the first album, count - 1 the last; between two, part way) into
 * `dst`, width x height. `flip`, 0 to 1, turns the cover nearest the middle about its upright axis
 * until it is edge on (the iPod's turn to its tracks). Answers how many pixels were written. */
long flow_draw(const FlowShape *s, uint16_t *dst, float pos, int count, float flip, FlowGet get, void *user);
/* A picture of any size, the back of the middle cover, standing with its middle at (cx, mid_y): turned `turn`
 * (0 facing, 1 edge on, the other way from flow_draw's flip, so that the two make one turn) and at `scale`
 * of its own size. Drawn over what is there, with no reflection. */
long flow_draw_card(const FlowShape *s, uint16_t *dst, const FlowCover *card, int mid_y, float turn, float scale);
/* A throw's feel (D441): how many seconds of the finger's speed it carries, the power of its slowing (it leaves at the
 * finger's own speed, whatever the power), and the least and most it takes. */
typedef struct {
    float carry;
    int power;
    float least, most; /* seconds */
} FlowThrow;
extern const FlowThrow FLOW_THROW_NOW;    /* the one in use */
extern const FlowThrow FLOW_THROW_BEFORE; /* the one before 2026-12-21: name it in flow_page.inc's flow_throw to have it back */
#define FLOW_SPEED_MAX 36.0f              /* albums a second, however hard it is thrown */
/* A throw at `speed` albums a second from `pos` on a row of `count`: the album it lands on, how long it takes, and its
 * power. Hardly moving, or let go past an end: to the nearest album in 300 ms, slowing by the third power. */
int flow_throw_plan(const FlowThrow *feel, float pos, float speed, int count, float *to, uint32_t *ms);
/* Lets go of the scratch the drawing keeps between frames (a third of a megabyte). */
void flow_release(void);
/* The album whose cover is under (x, y) of the picture, -1 if none: what a tap there means. */
int flow_hit(const FlowShape *s, float pos, int count, int x, int y);
/* Where a cover's left and right edges fall on the screen, for tests: false if it is off the picture. */
bool flow_span(const FlowShape *s, float pos, int index, int *left, int *right);
#endif
