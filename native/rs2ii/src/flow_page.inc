/* ---- Cover Flow (D190) ----
 * Every album, from Music's Cover Flow, or an artist's, from their page, as the iPod showed them: a row of
 * covers on a dark floor, the middle one facing, the others turned towards it, reflections under them; a
 * finger drags the row and throws it, a tap on a side cover brings it to the middle, and a tap on the
 * middle one turns it round to its tracks. flow.c draws the row into a picture an LVGL image shows; this is
 * everything around it: the finger and the glide, the covers held, the names under the middle cover, the
 * letter or decade the row is at, the turn to the tracks, and what each motion cost. Included by ui.c. */

#define FLOW_SCREEN_W 480 /* the width the covers' sizes are given for, the RS2 II's: a narrower stage takes them smaller (D214) */
#define FLOW_SIDE 164     /* the side covers' pictures: the size every album's is made ahead at (D60) */
#define FLOW_MIDDLE 256   /* the middle one's, made ahead for every album: the largest the card's cache keeps (THUMB_MAX, D192) */
#define FLOW_REACH 8      /* side covers held either way of the middle */
#define FLOW_AHEAD 6      /* side covers held either way of where a throw will land, asked for as it is thrown */
#define FLOW_SEEN 5       /* covers in sight either way of the middle */
#define FLOW_SLOTS (2 * FLOW_REACH + 1 + 3 + 2 * FLOW_AHEAD + 1)
#define FLOW_FRAME_MS 16  /* a frame in 16 ms at most: 60 a second */
#define FLOW_DRAG_PX 100  /* a finger's travel for one album */
#define FLOW_TAP_PX 12    /* less than this either way is a tap */
#define FLOW_HINT_MS 900  /* the letter stays this long once the row is still, then fades */
#define FLOW_FADE_MS 250
#define FLOW_TURN_MS 180  /* each half of the turn to the tracks */
#define FLOW_EDGE 56      /* Back's edge (BACK_EDGE): a drag from there is Back's */
#define FLOW_HINT_H (COMPACT ? 36 : 44) /* the pill with the letter or decade, at the stage's top (D192); a step smaller in the compact size (D214) */
#define FLOW_NAMES_LEAST (COMPACT ? 48 : 62) /* the album and artist, at the stage's foot, under the compact size's smaller type (D204, D214) */
#define FLOW_EDGE_GAP 10  /* between them and the stage's edges */
#define FLOW_CARD_ROW 52
#define FLOW_STAND_INS 1  /* a packed cover stands in for one on its way (D418) */
#define FLOW_GATHER_MS 60 /* covers that come to a row at rest are drawn together, this often: each alone is a whole picture */
#define FLOW_ASK_MS 500   /* how often the page asks for what it reads behind the screen */
/* The slider along the stage's foot (D413): what a finger has of it, clear of Back's edge at the left and as far in at
 * the right, and how many albums it takes for there to be one, as on the Mac. */
#define FLOW_SLIDER_H (oasis.large_controls ? (COMPACT ? 46 : 56) : COMPACT ? 36 : 44)
#define FLOW_SLIDER_X (FLOW_EDGE + 2)
#define FLOW_SLIDER_LEAST 8
#define FLOW_SLIDE_NEAR 14    /* the row passes over this many albums at most on its way to the finger's: past them it starts there */
#define FLOW_SLIDE_MS 70.0f   /* and closes most of what is left in this long */
#define FLOW_SLIDE_REST_MS 200 /* the finger still this long: the middle cover's own picture is made */

typedef struct {
    int index, album, size;
    int ask; /* what it was asked for as: the size, below 0 in its own shape (D449) */
    const lv_image_dsc_t *image;
} FlowSlot;
enum { FLOW_STILL, FLOW_DRAG, FLOW_GLIDE, FLOW_SLIDE };
/* The turn to the tracks: the cover turns edge on, then the card with the tracks turns in from edge on and
 * grows to its size; it goes back the same way. */
enum { TURN_NONE, TURN_OUT, TURN_CARD_IN, TURN_OPEN, TURN_CARD_OUT, TURN_BACK };
/* One motion's frames and their cost, from the first frame that moved to the last (D190). */
typedef struct {
    bool on;
    uint32_t began;
    unsigned frames, gaps_over;
    uint64_t draw_us, draw_max, gap_sum, gap_max, cpu_us, began_us, last_us;
    long long idle0, total0; /* the whole processor's, from /proc/stat */
    unsigned touches;              /* the panel's reports during the drag, for its rate */
    uint32_t touch_first, touch_last;
    unsigned blank_frames, blanks; /* frames with a grey card in them, and the cards */
    unsigned softs; /* packed covers drawn for ones on their way */
} FlowMotion;

static struct {
    int owner, count; /* whose albums (-1 all, -2 none), how many */
    float pos;        /* where the row is, in albums; part way between two while it moves */
    int phase;
    float from, to;
    uint32_t glide_at, glide_ms;
    int ease; /* the power of a glide's slowing; 0: slow at both ends */
    /* the finger */
    lv_point_t down;
    float down_pos;
    bool dragging, caught, edge, held, moved;
    uint32_t sample_at[8];
    int sample_x[8], samples;
    /* the slider */
    lv_obj_t *slider, *thumb;
    int slider_w, thumb_w, thumb_at; /* the room the thumb has, its width, and where it stands */
    bool sliding, slid;   /* a finger on it; the row on its way to where the finger left it */
    float slide_to, thumb_share, slide_share; /* the album, and the thumb's place, 0 to 1: under the finger, and as it let go */
    int slide_grip;       /* the finger's distance from the thumb's middle as it was taken */
    int slide_down;       /* where it was taken, until the finger has moved from there; then -1 */
    uint32_t slide_at, slide_moved;
    /* the picture */
    FlowShape shape;
    uint16_t *pixels;
    int w, h;
    lv_image_dsc_t dsc;
    lv_obj_t *panel, *image, *name, *by, *hint, *hint_text;
    NameRun runs[2]; /* the names going by (Long names' Scroll, D442): the album's, the artist's */
    int run_for, names_y, name_lines; /* whose they are, a place in the row; where the names stand, and the album's lines */
    float drawn_pos, drawn_flip;
    bool redraw, whole; /* whole: the card is drawn too, so all of the picture changes */
    uint32_t drawn_at;
    int named, hinted;
    uint32_t still_at;
    lv_opa_t hint_opa;
    FlowSlot slots[FLOW_SLOTS];
    int slot_count;
    /* the turn to the tracks */
    int turning, card_album;
    uint32_t turn_at;
    float flip, card_turn, card_scale;
    lv_obj_t *card;
    lv_draw_buf_t *card_picture;
    int card_w, card_h, card_mid;
    FlowMotion motion;
    unsigned blanks_now, soft_now; /* grey cards in the frame being drawn, and packed covers (D418) */
    uint32_t came_at, asked_at;    /* a cover came to the row at rest, not drawn yet; what is behind the screen asked for */
} flow = {.owner = -2, .named = -1, .hinted = -1, .run_for = -1, .card_album = -1};

static uint64_t flow_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}
static int flow_owner_of_route(void) {
    if (route.page == COVER_FLOW_PAGE)
        return -1;
    if (route.page == ALBUMS && route.id >= 0 && oasis.flow_artist)
        return route.id;
    return -2;
}
static int flow_centre(void) {
    int c = (int)lroundf(flow.pos);
    return c < 0 ? 0 : c >= flow.count ? flow.count - 1 : c;
}
bool flow_moving(void) { /* also for the session's loop: a page is not drawn again under a moving row */
    return flow.image && (flow.phase != FLOW_STILL || (flow.turning != TURN_NONE && flow.turning != TURN_OPEN));
}
/* How long the session's loop may wait for input before the row's next frame is due: up to 4 ms as always,
 * less when a frame comes sooner, so that frames land every 16 ms and not at the next 4 ms after. */
int oasis_frame_wait_ms(void) {
    if (!flow_moving())
        return 4;
    int left = (int)(flow.drawn_at + FLOW_FRAME_MS - lv_tick_get());
    return left < 0 ? 0 : left > 4 ? 4 : left;
}

/* ---- the albums' ids, kept for the row ----
 * The library hands a list over 40 rows at a time, one window kept, and a window read is a query on the card
 * (29 ms on the RS2 II's 850 albums). The row asks for albums either side of the middle, so where a window's
 * edge falls among them every other question read one again: 86 ms frames. The row keeps every id it has
 * been told, a window's worth at a time, and while it is still it reads the windows ahead of it, nearest
 * first, so that a throw seldom waits for the card. */
#define FLOW_RUN 40 /* the library's window (WINDOW in lib_sonix.c): one query for each run */
static int *flow_ids;
static int flow_ids_count, flow_ids_owner = -3;
static void flow_ids_forget(void) {
    free(flow_ids);
    flow_ids = NULL;
    flow_ids_count = 0;
    flow_ids_owner = -3;
}
static bool flow_ids_run(int index) {
    if (!flow_ids || flow_ids_owner != flow.owner || flow_ids_count != flow.count) {
        free(flow_ids);
        flow_ids = flow.count > 0 ? malloc((size_t)flow.count * sizeof(int)) : NULL;
        flow_ids_count = flow_ids ? flow.count : 0;
        flow_ids_owner = flow.owner;
        for (int i = 0; i < flow_ids_count; i++)
            flow_ids[i] = -2; /* not asked yet */
    }
    if (!flow_ids || index < 0 || index >= flow_ids_count)
        return false;
    if (flow_ids[index] != -2)
        return false;
    int base = index - index % FLOW_RUN;
    for (int i = base; i < base + FLOW_RUN && i < flow_ids_count; i++)
        flow_ids[i] = lib->at(LIST_ALBUMS, flow.owner, i);
    return true;
}
static int flow_album_at(int index) {
    if (index < 0 || index >= flow.count)
        return -1;
    int known = flow.owner == -1 ? lib->flow_album(index, flow.count) : -1; /* the whole row, once it is read (D418) */
    if (known >= 0)
        return known;
    flow_ids_run(index);
    return flow_ids && index < flow_ids_count ? flow_ids[index] : lib->at(LIST_ALBUMS, flow.owner, index);
}
/* With the row still: the next run not read yet, nearest the middle, one at a time. */
static void flow_ids_ahead(void) {
    static uint32_t read_at;
    if (flow.phase != FLOW_STILL || lv_tick_get() - read_at < 120 ||
        (flow.owner == -1 && lib->flow_album(flow_centre(), flow.count) >= 0))
        return;
    int c = flow_centre();
    for (int k = 0; k * FLOW_RUN < flow.count; k++)
        for (int side = -1; side <= 1; side += 2) {
            int index = c + side * k * FLOW_RUN;
            if (index >= 0 && index < flow.count && flow_ids_run(index)) {
                read_at = lv_tick_get();
                return;
            }
        }
}

/* ---- the covers held: the side size either way of the middle, the middle size for it and its neighbours ---- */

static int flow_ask(int size) { return oasis.flow_own_shape ? -size : size; }
static void flow_slots_release(void) {
    for (int i = 0; i < flow.slot_count; i++)
        lib->cover_release(flow.slots[i].album, flow.slots[i].ask);
    flow.slot_count = 0;
}
static FlowSlot *flow_slot(int index, int size) {
    for (int i = 0; i < flow.slot_count; i++)
        if (flow.slots[i].index == index && flow.slots[i].size == size)
            return &flow.slots[i];
    return NULL;
}
/* The middle size is asked for only once the row is slow: a picture made from the card's file takes a
 * fifth of a second the first time, wasted on an album thrown past. */
static bool flow_slow(void) {
    if (flow.phase == FLOW_STILL)
        return true;
    if (flow.phase == FLOW_SLIDE)
        return flow.pos == flow.slide_to && lv_tick_get() - flow.slide_moved >= FLOW_SLIDE_REST_MS;
    if (flow.phase == FLOW_GLIDE) {
        uint32_t spent = lv_tick_get() - flow.glide_at;
        return spent + 150 >= flow.glide_ms;
    }
    return false;
}
/* Where a throw will land, or the album the slider is at; or -1. */
static int flow_landing(void) {
    return flow.phase == FLOW_SLIDE ? (int)flow.slide_to : flow.phase == FLOW_GLIDE ? (int)lroundf(flow.to) : -1;
}
/* How near the middle, or where the row will land: the nearer, the sooner made. */
static int flow_near(int index, int c) {
    int d = abs(index - c), land = flow_landing();
    if (land >= 0 && abs(index - land) < d)
        d = abs(index - land);
    return d;
}
static bool flow_wanted(int index, int size, int c, bool middle) {
    if (index < 0 || index >= flow.count)
        return false;
    if (size == FLOW_MIDDLE)
        return middle && flow.shape.cover > FLOW_SIDE && abs(index - c) <= 1;
    int land = flow_landing();
    return abs(index - c) <= FLOW_REACH || (land >= 0 && abs(index - land) <= FLOW_AHEAD);
}
static void flow_take(int index, int size) {
    if (flow_slot(index, size) || flow.slot_count == FLOW_SLOTS)
        return;
    int album = flow_album_at(index);
    if (album >= 0)
        flow.slots[flow.slot_count++] = (FlowSlot){index, album, size, flow_ask(size), lib->cover(album, flow_ask(size))};
}
/* The covers held (D190): those either way of the middle and, while a throw glides, either way of where it will
 * land, asked for the moment it is thrown. The cover thread makes the newest asked first, so they are asked for
 * the furthest first: the landing's, then the middle's from the edges in. The row does not hold them back
 * while it moves, as a list does (D49): they come from the card's cache, made ahead (D60), a small read each. */
/* The row on its way and not yet nearly there: the packed covers, as sharp as a moving row has them, are all it needs, and
 * the card and the processor are the frames' (D418). */
static bool flow_under_way(void) {
    return flow.phase != FLOW_STILL && !flow_slow();
}
static void flow_window(void) {
    int c = flow_centre(), land = flow_landing();
    bool middle = flow_slow();
    for (int i = 0; i < flow.slot_count;) {
        FlowSlot *s = &flow.slots[i];
        if (!flow_wanted(s->index, s->size, c, middle)) {
            lib->cover_release(s->album, s->ask);
            *s = flow.slots[--flow.slot_count];
            continue;
        }
        i++;
    }
    for (int k = 0; k < 5 && flow_under_way(); k++) { /* where they are made; else the row's own, as they come */
        int at = flow_album_at(c + (k & 1 ? -(k + 1) / 2 : k / 2)); /* the middle album may have no cover at all */
        if (at >= 0 && lib->cover_packed(at, NULL, NULL))
            return;
    }
    for (int k = FLOW_AHEAD; land >= 0 && k >= 0; k--) {
        if (flow_wanted(land - k, FLOW_SIDE, c, middle))
            flow_take(land - k, FLOW_SIDE);
        if (k && flow_wanted(land + k, FLOW_SIDE, c, middle))
            flow_take(land + k, FLOW_SIDE);
    }
    for (int k = FLOW_REACH; k >= 0; k--) {
        if (flow_wanted(c - k, FLOW_SIDE, c, middle))
            flow_take(c - k, FLOW_SIDE);
        if (k && flow_wanted(c + k, FLOW_SIDE, c, middle))
            flow_take(c + k, FLOW_SIDE);
    }
    for (int k = 1; k >= 0; k--) {
        if (flow_wanted(c - k, FLOW_MIDDLE, c, middle))
            flow_take(c - k, FLOW_MIDDLE);
        if (k && flow_wanted(c + k, FLOW_MIDDLE, c, middle))
            flow_take(c + k, FLOW_MIDDLE);
    }
}
/* Covers made since they were asked for; those still to come asked for again, the furthest first, so that the
 * cover thread, which makes the newest asked first, takes the nearest next. */
static bool flow_fill_waiting(void) {
    bool came = false, middle = false;
    int waiting[FLOW_SLOTS], n = 0, c = flow_centre();
    for (int i = 0; i < flow.slot_count; i++) {
        FlowSlot *s = &flow.slots[i];
        if (s->image)
            continue;
        s->image = lib->cover(s->album, s->ask);
        lib->cover_release(s->album, s->ask); /* the extra reference just taken */
        came |= s->image != NULL;
        middle |= s->image && s->index == c;
        if (!s->image)
            waiting[n++] = i;
    }
    for (int i = 0; i < n; i++) /* furthest first */
        for (int j = i + 1; j < n; j++)
            if (flow_near(flow.slots[waiting[j]].index, c) > flow_near(flow.slots[waiting[i]].index, c)) {
                int t = waiting[i];
                waiting[i] = waiting[j];
                waiting[j] = t;
            }
    for (int i = 0; i < n; i++) {
        FlowSlot *s = &flow.slots[waiting[i]];
        const lv_image_dsc_t *image = lib->cover(s->album, s->ask); /* asked again: now the newest */
        lib->cover_release(s->album, s->ask);
        if (image) {
            s->image = image;
            came = true;
            middle |= s->index == c;
            n = i + 1 < n ? n : n - 1; /* the last of them: nothing is waited for */
        }
    }
    if (came && (flow.phase != FLOW_STILL || middle || !n)) /* the middle one, and the last, at once */
        flow.redraw = true;
    else if (came && !flow.came_at)
        flow.came_at = lv_tick_get() | 1;
    return came;
}
/* A picture as the row draws it, and a packed one, w by h before it was packed: in its own shape where it came so (D449). */
static FlowCover flow_picture(const lv_image_dsc_t *d) {
    FlowCover c = {(const uint16_t *)d->data, (int)d->header.w, (int)d->header.h, (int)d->header.stride / 2, NULL, 0, 0};
    flow_shares(c.w, c.h, &c.wide, &c.tall);
    return c;
}
static FlowCover flow_from_packed(const uint8_t *packed, int w, int h) {
    FlowCover c = {.w = FLOW_PACK_SIDE, .h = FLOW_PACK_SIDE, .packed = packed};
    flow_shares(w, h, &c.wide, &c.tall);
    return c;
}
static bool flow_get(int index, FlowCover *out, void *user) {
    (void)user;
    bool middle = fabsf((float)index - flow.pos) < 0.5f;
    FlowSlot *big = flow_slot(index, FLOW_MIDDLE), *small = flow_slot(index, FLOW_SIDE);
    FlowSlot *use = middle && big && big->image ? big : small && small->image ? small : big && big->image ? big : NULL;
    if (!use) {
        int album = flow_album_at(index); /* its packed cover until its own is here (D418) */
        int w, h;
        const uint8_t *packed = album >= 0 ? lib->cover_packed(album, &w, &h) : NULL;
        if (packed) {
            flow.soft_now++;
            *out = flow_from_packed(packed, w, h);
            return true;
        }
        flow.blanks_now++; /* a grey card drawn: counted for the motion's line */
        return false;
    }
    *out = flow_picture(use->image);
    return true;
}

/* ---- the words: the middle album's name and artist, and the letter or decade the row is at ---- */

static bool bar_on_page(int page);
static float flow_clamp(float p);
static void flow_motion_begin(void);
static void flow_hint_words(int index, char *out, size_t size) {
    int album = flow_album_at(index);
    out[0] = 0;
    if (album < 0)
        return;
    int o = oasis.album_order;
    if (flow.owner >= 0 && (o == ORDER_ARTIST_AZ || o == ORDER_ARTIST_ZA)) /* one artist's: by year there (D191) */
        o = o == ORDER_ARTIST_AZ ? ORDER_YEAR_UP : ORDER_YEAR_DOWN;
    if (flow.owner >= 0 && o == ORDER_ADDED) /* and newest year first for Recently added (D288) */
        o = ORDER_YEAR_DOWN;
    if (o == ORDER_ADDED) /* by when they came: no letter or decade says where the row is */
        return;
    if (!ORDER_BY_YEAR(o)) { /* by name or by artist: its letter, as the strip has it (D191) */
        char by[100] = "";
        bool artist = o == ORDER_ARTIST_AZ || o == ORDER_ARTIST_ZA;
        if (artist)
            lib->subtitle((Item){ITEM_ALBUM, album}, by, sizeof(by));
        const char *text = artist ? by : item_name((Item){ITEM_ALBUM, album});
        char c = lib->letter(text);
        if ((c >= 'A' && c <= 'Z') || c == '#') {
            snprintf(out, size, "%c", c);
            return;
        }
        const char *name = past_marks(text); /* another alphabet: its own first letter */
        int n = name[0] ? 1 : 0;
        while (n && (name[n] & 0xc0) == 0x80 && n < 4) /* a whole UTF-8 letter */
            n++;
        snprintf(out, size, "%.*s", n, name);
        return;
    }
    int year = lib->album_year(album);
    if (year > 0)
        snprintf(out, size, T("%ds"), year / 10 * 10);
    else
        snprintf(out, size, "%s", T("No year"));
}
static void flow_names(void) {
    int c = flow_centre();
    if (flow.owner != -2 && flow_owner_of_route() == flow.owner) /* only the row's own page: a book's keeps More there */
        route.flow = c; /* where the page comes back to, names shown or not (Immersive Sleeves has none, D403) */
    if (c != flow.named && flow.name) {
        flow.named = c;
        int album = flow_album_at(c);
        Item item = {ITEM_ALBUM, album};
        char artist[100] = "";
        if (album >= 0)
            lib->subtitle(item, artist, sizeof(artist));
        /* As Long names says (D442): Wrap gives the album two lines, cut in the middle past them, Scroll one; the artist has
         * one, cut in the middle, either way. */
        char cut[NAME_BYTES];
        int w = flow.w - 48, line = lv_font_get_line_height(bold);
        int lines = name_cut(album >= 0 ? item_name(item) : "", bold, w, flow.name_lines, cut, sizeof(cut));
        lv_label_set_text(flow.name, cut);
        lv_obj_set_height(flow.name, lines * line);
        name_cut(artist, normal, w, 1, cut, sizeof(cut));
        lv_label_set_text(flow.by, cut);
        lv_obj_set_y(flow.by, flow.names_y + lines * line + 2);
    }
    if (c != flow.hinted && flow.hint_text) {
        flow.hinted = c;
        char words[40];
        flow_hint_words(c, words, sizeof(words));
        lv_label_set_text(flow.hint_text, words);
    }
}
/* Scroll: one of them whole and going by, where it was cut; and cut again. */
static bool flow_name_rest(int which) {
    if (!flow.runs[which].window || lv_obj_is_hidden(flow.runs[which].window))
        return false;
    name_run_away(&flow.runs[which]);
    lv_obj_set_hidden(which ? flow.by : flow.name, false);
    return true;
}
static void flow_name_run(int which) {
    int album = flow_album_at(flow.named), w = flow.w - 48;
    char artist[100] = "";
    if (album < 0)
        return;
    lib->subtitle((Item){ITEM_ALBUM, album}, artist, sizeof(artist));
    const char *whole = which ? artist : item_name((Item){ITEM_ALBUM, album});
    const lv_font_t *f = which ? normal : bold;
    lv_obj_t *cut = which ? flow.by : flow.name;
    if (text_width(whole, f) <= w)
        return;
    name_run_start(&flow.runs[which], flow.panel, whole, 24, lv_obj_get_style_y(cut, 0), w, f, which ? 0x98989f : 0xf2f2f7);
    lv_obj_set_hidden(cut, true);
}
/* ---- the slider (D413): the whole row's length along the stage's foot, the thumb where the row is ---- */

static bool flow_slider_shown(int count) {
    return oasis.flow_slider && count >= FLOW_SLIDER_LEAST;
}
/* The room it takes at the stage's foot: where no bar is under the stage, it keeps off the screen's own edge, from
 * which Now Playing is pulled up (D66). */
static int flow_slider_room(int count) {
    return !flow_slider_shown(count) ? 0 : FLOW_SLIDER_H + (bar_on_page(route.page) ? 0 : RISE_EDGE);
}
static void flow_thumb_place(void) {
    if (!flow.thumb)
        return;
    float last = (float)(flow.count - 1), share = flow.pos / last;
    if (flow.sliding)
        share = flow.thumb_share;
    else if (flow.slid && flow.phase == FLOW_GLIDE) { /* from under the finger to its album's own place */
        float t = (float)(lv_tick_get() - flow.glide_at) / (float)flow.glide_ms;
        share = flow.slide_share + (flow.to / last - flow.slide_share) * (t > 1 ? 1 : t);
    } else
        flow.slid = false;
    share = share < 0 ? 0 : share > 1 ? 1 : share;
    int x = (int)lroundf(share * (float)(flow.slider_w - flow.thumb_w));
    if (x == flow.thumb_at)
        return;
    flow.thumb_at = x;
    lv_obj_set_x(flow.thumb, x);
}
static void flow_slide_to(int x) {
    lv_area_t a;
    lv_obj_get_coords(flow.slider, &a);
    float share = (float)(x - a.x1 - flow.slide_grip - flow.thumb_w / 2) / (float)(flow.slider_w - flow.thumb_w);
    flow.thumb_share = share < 0 ? 0 : share > 1 ? 1 : share;
    float to = roundf(flow.thumb_share * (float)(flow.count - 1));
    if (to != flow.slide_to)
        flow.slide_moved = lv_tick_get();
    flow.slide_to = to;
}
static void flow_glide(float to, uint32_t ms, int ease);
static void flow_slide_end(void) {
    if (!flow.sliding)
        return;
    flow.sliding = false;
    if (flow.phase != FLOW_SLIDE)
        return;
    flow.slid = true;
    flow.slide_share = flow.thumb_share;
    float way = fabsf(flow.slide_to - flow.pos);
    flow_glide(flow.slide_to, oasis.reduced_motion ? 1 : 120 + (uint32_t)(12 * way), 3);
}
static void flow_slider_touch(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *in = lv_indev_active();
    if (!in || !flow.slider)
        return;
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        flow_slide_end();
        return;
    }
    lv_point_t p;
    lv_indev_get_point(in, &p);
    if (code == LV_EVENT_PRESSED) {
        if (flow.turning != TURN_NONE) /* the tracks are up: the row waits under them */
            return;
        lv_area_t a;
        lv_obj_get_coords(flow.slider, &a);
        int off = p.x - (a.x1 + flow.thumb_at + flow.thumb_w / 2);
        bool taken = abs(off) <= flow.thumb_w / 2 + 10; /* by the thumb: nothing moves until the finger does */
        flow.slide_grip = taken ? off : 0;
        flow.slide_down = taken ? p.x : -1;
        flow.slide_to = flow_clamp(roundf(flow.pos));
        flow.sliding = true;
        flow.slid = false;
        flow.phase = FLOW_SLIDE;
        flow.slide_at = flow.slide_moved = lv_tick_get();
        flow_motion_begin();
        if (taken)
            flow.thumb_share = (float)flow.thumb_at / (float)(flow.slider_w - flow.thumb_w);
        else
            flow_slide_to(p.x);
        return;
    }
    if (code == LV_EVENT_PRESSING && flow.sliding) {
        if (flow.slide_down >= 0 && abs(p.x - flow.slide_down) < 3) /* a pixel is an album or three on a long row */
            return;
        flow.slide_down = -1;
        flow_slide_to(p.x);
        flow_thumb_place();
    }
}
/* The row after the finger's album, eased, so that a finger that moves an album or ten at a time still moves a row and
 * not a string of pictures; from farther than that it starts near, and the albums between are never asked for. */
static void flow_slide_tick(uint32_t now) {
    uint32_t dt = now - flow.slide_at;
    flow.slide_at = now;
    float way = flow.slide_to - flow.pos;
    if (!way)
        return;
    if (oasis.reduced_motion || fabsf(way) < 0.02f) {
        flow.pos = flow.slide_to;
        return;
    }
    if (fabsf(way) > FLOW_SLIDE_NEAR) {
        way = way > 0 ? FLOW_SLIDE_NEAR : -FLOW_SLIDE_NEAR;
        flow.pos = flow.slide_to - way;
    }
    flow.pos += way * (1 - expf(-(float)(dt > 50 ? 50 : dt) / FLOW_SLIDE_MS));
}
static void flow_slider_build(int h) {
    int zone = FLOW_SLIDER_H, y = h - flow_slider_room(flow.count), w = flow.w - 2 * FLOW_SLIDER_X;
    lv_obj_t *s = box(flow.panel, FLOW_SLIDER_X, y, w, zone, 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_TRANSP, 0);
    lv_obj_set_clickable(s, true);
    lv_obj_set_style_clip_corner(s, false, 0);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(s, flow_slider_touch, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s, flow_slider_touch, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(s, flow_slider_touch, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(s, flow_slider_touch, LV_EVENT_PRESS_LOST, NULL);
    /* A line and a round thumb, as Now Playing's place in a track; white and grey on the dark floor whatever the theme,
     * as the words are. */
    int rail_h = oasis.large_controls ? 6 : 4, thumb_s = oasis.large_controls ? 24 : 18, inset = thumb_s / 4;
    lv_obj_t *rail = box(s, inset, (zone - rail_h) / 2, w - 2 * inset, rail_h, 0x3a3a3c);
    lv_obj_set_style_radius(rail, rail_h / 2, 0);
    lv_obj_set_clickable(rail, false);
    lv_obj_t *thumb = box(s, 0, (zone - thumb_s) / 2, thumb_s, thumb_s, 0xf2f2f7);
    lv_obj_set_style_radius(thumb, thumb_s / 2, 0);
    lv_obj_set_clickable(thumb, false);
    flow.slider = s;
    flow.thumb = thumb;
    flow.slider_w = w;
    flow.thumb_w = thumb_s;
    flow.thumb_at = -1;
    lv_obj_set_hidden(s, flow.turning != TURN_NONE);
    flow_thumb_place();
}

/* Shown while the row moves, gone a moment after it stops: an iPod list's letter as it scrolls fast. */
static bool flow_hint_tick(uint32_t now) {
    if (flow.slider && lv_obj_is_hidden(flow.slider) != (flow.turning != TURN_NONE)) /* under the tracks there is no row to move */
        lv_obj_set_hidden(flow.slider, flow.turning != TURN_NONE);
    if (!flow.hint)
        return false;
    int opa = 0;
    if (flow.phase != FLOW_STILL)
        opa = 255;
    else if (now - flow.still_at < FLOW_HINT_MS)
        opa = 255;
    else if (now - flow.still_at < FLOW_HINT_MS + FLOW_FADE_MS)
        opa = 255 - (int)((now - flow.still_at - FLOW_HINT_MS) * 255 / FLOW_FADE_MS);
    if (oasis.reduced_motion && opa)
        opa = 255;
    if (flow.turning != TURN_NONE)
        opa = 0;
    if (opa == flow.hint_opa)
        return false;
    flow.hint_opa = (lv_opa_t)opa;
    lv_obj_set_style_opa(flow.hint, (lv_opa_t)opa, 0);
    lv_obj_set_hidden(flow.hint, !opa);
    return true;
}

/* ---- measuring: each motion's frames, their spacing and the processor's time (D190) ---- */

static void flow_cpu(long long *idle, long long *total) {
    *idle = *total = 0;
    FILE *f = fopen("/proc/stat", "r");
    if (!f)
        return;
    long long v[8] = {0};
    if (fscanf(f, "cpu %lld %lld %lld %lld %lld %lld %lld %lld", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]) >= 4) {
        for (int i = 0; i < 8; i++)
            *total += v[i];
        *idle = v[3] + v[4];
    }
    fclose(f);
}
static uint64_t flow_self_us(void) {
    struct rusage u;
    if (getrusage(RUSAGE_SELF, &u))
        return 0;
    return (uint64_t)u.ru_utime.tv_sec * 1000000u + (uint64_t)u.ru_utime.tv_usec + (uint64_t)u.ru_stime.tv_sec * 1000000u +
           (uint64_t)u.ru_stime.tv_usec;
}
static void flow_motion_begin(void) {
    if (flow.motion.on)
        return;
    memset(&flow.motion, 0, sizeof(flow.motion));
    flow.motion.on = true;
    flow.motion.began = lv_tick_get();
    flow.motion.began_us = flow_us();
    flow.motion.cpu_us = flow_self_us();
    flow_cpu(&flow.motion.idle0, &flow.motion.total0);
}
static void flow_motion_end(void) {
    FlowMotion *m = &flow.motion;
    if (!m->on)
        return;
    m->on = false;
    if (m->frames < 2)
        return;
    uint64_t spent = flow_us() - m->began_us;
    uint64_t self = flow_self_us() - m->cpu_us;
    long long idle, total;
    flow_cpu(&idle, &total);
    long long all = total - m->total0, busy = all - (idle - m->idle0);
    printf("OASIS_FLOW_MOTION ms=%llu frames=%u fps=%.1f draw_mean_us=%llu draw_max_us=%llu gap_mean_ms=%.1f "
           "gap_max_ms=%llu gaps_over_33=%u cpu_oasis=%llu%% cpu_all=%lld%% albums=%d touch_hz=%u blank_frames=%u blanks=%u "
           "small=%u\n",
           (unsigned long long)(spent / 1000), m->frames, spent ? m->frames * 1e6 / (double)spent : 0,
           (unsigned long long)(m->draw_us / m->frames), (unsigned long long)m->draw_max,
           m->frames > 1 ? m->gap_sum / 1000.0 / (m->frames - 1) : 0, (unsigned long long)(m->gap_max / 1000), m->gaps_over,
           (unsigned long long)(spent ? self * 100 / spent : 0), all > 0 ? busy * 100 / all : -1, flow.count,
           m->touches > 1 && m->touch_last > m->touch_first ? (m->touches - 1) * 1000u / (m->touch_last - m->touch_first) : 0,
           m->blank_frames, m->blanks, m->softs);
}

/* ---- the picture ---- */

/* A moving row's next frame stands about as far on as this one is from the last: its covers, the packed ones, are read from
 * the card while this one goes to the screen (D418). */
static void flow_coming(void) {
    float step = flow.pos - flow.drawn_pos;
    if (flow.phase == FLOW_STILL || step == 0)
        return;
    int next = (int)lroundf(flow.pos + step), albums[2 * FLOW_SEEN + 1], n = 0;
    for (int i = next - FLOW_SEEN; i <= next + FLOW_SEEN; i++) {
        int album = flow_album_at(i);
        if (album >= 0)
            albums[n++] = album;
    }
    if (n)
        lib->packed_coming(albums, n);
}
static void flow_paint(void) {
    uint32_t started = lv_tick_get(); /* the frames' spacing counts from their starts */
    flow_window();
    flow.blanks_now = flow.soft_now = 0;
    flow.came_at = 0;
    uint64_t t0 = flow_us();
    if (flow.whole)
        flow_fill(&flow.shape, flow.pixels);
    float flip = flow.turning == TURN_NONE ? 0 : flow.turning == TURN_OUT || flow.turning == TURN_BACK ? flow.flip : 1;
    flow_draw(&flow.shape, flow.pixels, flow.pos, flow.count, flip, flow_get, NULL);
    if (flow.card_picture && (flow.turning == TURN_CARD_IN || flow.turning == TURN_CARD_OUT)) {
        lv_draw_buf_t *b = flow.card_picture;
        FlowCover back = {(const uint16_t *)b->data, (int)b->header.w, (int)b->header.h, (int)b->header.stride / 2};
        flow_draw_card(&flow.shape, flow.pixels, &back, flow.card_mid, flow.card_turn, flow.card_scale);
    }
    flow_coming();
    uint64_t t1 = flow_us();
    /* LVGL is told only of the rows that changed: the covers' band, or all of it with the card. */
    lv_area_t a;
    lv_obj_get_coords(flow.image, &a);
    if (!flow.whole) {
        int top, bottom;
        flow_band(&flow.shape, flip, &top, &bottom);
        int y0 = a.y1;
        a.y1 = y0 + (top < 0 ? 0 : top);
        a.y2 = y0 + (bottom >= flow.h ? flow.h - 1 : bottom);
    }
    lv_obj_invalidate_area(flow.image, &a);
    flow.whole = flow.turning == TURN_CARD_IN || flow.turning == TURN_CARD_OUT; /* and the frame after, to clear it */
    uint32_t now = lv_tick_get();
    FlowMotion *m = &flow.motion;
    if (m->on) {
        uint64_t d = t1 - t0, at = flow_us();
        m->draw_us += d;
        m->draw_max = d > m->draw_max ? d : m->draw_max;
        if (m->frames) { /* the time since the last frame: what the eye sees as smooth or not */
            uint64_t gap = at - m->last_us;
            m->gap_sum += gap;
            m->gap_max = gap > m->gap_max ? gap : m->gap_max;
            m->gaps_over += gap > 33000;
        }
        m->last_us = at;
        m->frames++;
        m->blanks += flow.blanks_now;
        m->softs += flow.soft_now;
        m->blank_frames += flow.blanks_now > 0;
    }
    flow.drawn_pos = flow.pos;
    flow.drawn_flip = flow.flip + flow.card_turn * 2 + flow.card_scale * 4;
    (void)now;
    flow.drawn_at = started;
    flow.redraw = false;
    flow_names();
    flow_thumb_place();
}

/* ---- motion: the glide a throw or a tap starts, and the finger ---- */

static float flow_clamp(float p) {
    return p < 0 ? 0 : p > (float)(flow.count - 1) ? (float)(flow.count - 1) : p;
}
static void flow_glide(float to, uint32_t ms, int ease) {
    flow.from = flow.pos;
    flow.to = to;
    flow.glide_at = lv_tick_get();
    flow.glide_ms = ms ? ms : 1;
    flow.ease = ease;
    flow.phase = FLOW_GLIDE;
    flow_motion_begin();
}
/* A throw at `speed` albums a second: on to the album it would carry to, slowing all the way (an ease-out
 * that leaves at the finger's own speed), or back to the nearest one when it was hardly moving. FLOW_THROW_BEFORE here
 * is the feel before D441. */
static void flow_throw(float speed) {
    float to;
    uint32_t ms;
    int ease = flow_throw_plan(&FLOW_THROW_NOW, flow.pos, speed, flow.count, &to, &ms);
    flow_glide(to, oasis.reduced_motion ? 1 : ms, ease);
}
/* Past either end the row gives a little, less the further it is pulled. */
static float flow_rubber(float p) {
    float last = (float)(flow.count - 1);
    if (p < 0)
        return -0.8f * (1.0f - 1.0f / (1.0f - p * 0.8f));
    if (p > last)
        return last + 0.8f * (1.0f - 1.0f / (1.0f + (p - last) * 0.8f));
    return p;
}
static void flow_sample(uint32_t now, int x) {
    if (flow.samples == 8) {
        memmove(flow.sample_at, flow.sample_at + 1, 7 * sizeof(flow.sample_at[0]));
        memmove(flow.sample_x, flow.sample_x + 1, 7 * sizeof(flow.sample_x[0]));
        flow.samples--;
    }
    flow.sample_at[flow.samples] = now;
    flow.sample_x[flow.samples++] = x;
}
/* The finger's speed as it let go, in albums a second: over its last tenth of a second. */
static float flow_release_speed(void) {
    if (flow.samples < 2)
        return 0;
    int last = flow.samples - 1, first = last;
    while (first > 0 && flow.sample_at[last] - flow.sample_at[first - 1] <= 100)
        first--;
    uint32_t dt = flow.sample_at[last] - flow.sample_at[first];
    if (dt < 8 || lv_tick_get() - flow.sample_at[last] > 80) /* held still before letting go */
        return 0;
    return -(float)(flow.sample_x[last] - flow.sample_x[first]) * 1000.0f / (float)dt / FLOW_DRAG_PX;
}

/* ---- the turn to the tracks ---- */

static void flow_play_cb(lv_event_t *e);
static void flow_open_album_cb(lv_event_t *e);
static void flow_card_build(void) {
    int album = flow.card_album;
    Item item = {ITEM_ALBUM, album};
    const uint32_t CARD = 0x1c1c1e, INK = 0xf2f2f7, GREY = 0x8e8e93, RULE = 0x3a3a3c;
    /* As tall as its tracks, a cover's height at least, the stage's at most; standing where the cover stood. */
    int tracks = lib->count(LIST_ALBUM_TRACKS, album);
    int want = 77 + (tracks < 200 ? tracks : 200) * FLOW_CARD_ROW, most = flow.h - 40, least = flow.shape.cover + 40;
    flow.card_h = want > most ? most : want < least ? least : want;
    int mid = flow.shape.cy;
    mid = mid - flow.card_h / 2 < 20 ? 20 + flow.card_h / 2 : mid;
    mid = mid + flow.card_h / 2 > flow.h - 20 ? flow.h - 20 - flow.card_h / 2 : mid;
    flow.card_mid = mid;
    lv_obj_t *card = box(flow.panel, (flow.w - flow.card_w) / 2, flow.card_mid - flow.card_h / 2, flow.card_w, flow.card_h, CARD);
    flow.card = card;
    /* The heading: the album, and its page a tap away. */
    lv_obj_t *head = box(card, 0, 0, flow.card_w, 76, CARD);
    lv_obj_set_style_bg_color(head, lv_color_hex(0x2c2c2e), LV_STATE_PRESSED);
    lv_obj_add_event_cb(head, flow_open_album_cb, LV_EVENT_SHORT_CLICKED, NULL);
    label(head, item_name(item), 18, 12, flow.card_w - 66, bold, INK);
    char artist[100] = "";
    lib->subtitle(item, artist, sizeof(artist));
    label(head, artist, 18, 14 + lv_font_get_line_height(bold), flow.card_w - 66, small, GREY);
    small_icon(head, IC_CHEVRON, flow.card_w - 38, 26, GREY);
    box(card, 0, 76, flow.card_w, 1, RULE);
    lv_obj_t *list = box(card, 0, 77, flow.card_w, flow.card_h - 77, CARD);
    lv_obj_set_scrollable(list, true);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    int n = lib->count(LIST_ALBUM_TRACKS, album);
    for (int i = 0; i < n && i < 200; i++) {
        int track = lib->at(LIST_ALBUM_TRACKS, album, i);
        lv_obj_t *row = box(list, 0, i * FLOW_CARD_ROW, flow.card_w, FLOW_CARD_ROW, CARD);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x2c2c2e), LV_STATE_PRESSED);
        lv_obj_add_event_cb(row, flow_play_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
        int disc = 1, number = 0;
        lib->track_place(album, i, &disc, &number);
        char num[12];
        snprintf(num, sizeof(num), "%d", number > 0 ? number : i + 1);
        int text_y = (FLOW_CARD_ROW - lv_font_get_line_height(normal)) / 2;
        lv_obj_t *nl = label(row, num, 8, text_y, 36, normal, GREY);
        lv_obj_set_style_text_align(nl, LV_TEXT_ALIGN_RIGHT, 0);
        label(row, item_name((Item){ITEM_TRACK, track}), 58, text_y, flow.card_w - 74, normal, INK);
        if (i + 1 < n)
            box(row, 58, FLOW_CARD_ROW - 1, flow.card_w - 58, 1, RULE);
    }
}
static void flow_card_picture_take(void) {
    if (flow.card_picture)
        lv_draw_buf_destroy(flow.card_picture);
    lv_obj_update_layout(flow.card);
    flow.card_picture = lv_snapshot_take(flow.card, LV_COLOR_FORMAT_RGB565);
}
static void flow_card_forget(void) {
    if (flow.card_picture)
        lv_draw_buf_destroy(flow.card_picture);
    flow.card_picture = NULL;
}
static void flow_turn_open(void) {
    if (flow.turning != TURN_NONE || flow.count <= 0)
        return;
    flow.card_album = flow_album_at(flow_centre());
    if (flow.card_album < 0)
        return;
    flow.pos = (float)flow_centre();
    flow.turning = oasis.reduced_motion ? TURN_CARD_IN : TURN_OUT;
    flow.turn_at = lv_tick_get();
    flow.flip = 0;
    flow_motion_begin();
    if (flow.turning == TURN_CARD_IN) { /* Reduced motion: the card at once */
        flow.turning = TURN_OPEN;
        flow_card_build();
        flow.flip = 1;
        flow.redraw = true;
    }
}
static void flow_turn_close(void) {
    if (flow.turning != TURN_OPEN)
        return;
    if (oasis.reduced_motion || !flow.card) {
        if (flow.card)
            lv_obj_delete(flow.card);
        flow.card = NULL;
        flow.turning = TURN_NONE;
        flow.flip = 0;
        flow.redraw = true;
        return;
    }
    flow_card_picture_take();
    lv_obj_delete(flow.card);
    flow.card = NULL;
    flow.turning = TURN_CARD_OUT;
    flow.turn_at = lv_tick_get();
    flow.whole = true;
    flow_motion_begin();
}
bool flow_card_open(void) { /* Back closes the card first */
    return flow.image && flow.turning == TURN_OPEN;
}
static void flow_play_cb(lv_event_t *e) {
    int place = (int)(intptr_t)lv_event_get_user_data(e);
    if (flow.card_album < 0)
        return;
    if (oasis.album_unshuffles) { /* an album is heard in order (D128) */
        bool shuffle;
        int repeat;
        lib->modes(&shuffle, &repeat);
        if (shuffle)
            lib->set_modes(false, repeat);
    }
    if (!lib->play_list(LIST_ALBUM_TRACKS, flow.card_album, place)) {
        tell(T("Could not start playback"));
        return;
    }
    navigate(PLAYER, 0);
}
static void flow_open_album_cb(lv_event_t *e) {
    (void)e;
    if (flow.card_album >= 0)
        navigate(ALBUM, flow.card_album);
}
/* One step of the turn; true while it goes on. */
static bool flow_turn_tick(uint32_t now) {
    if (flow.turning == TURN_NONE || flow.turning == TURN_OPEN)
        return false;
    float t = (float)(now - flow.turn_at) / FLOW_TURN_MS;
    if (t > 1)
        t = 1;
    float small_scale = (float)flow.shape.cover / (float)flow.card_w;
    switch (flow.turning) {
    case TURN_OUT: /* the cover turns away, faster as it goes */
        flow.flip = t * t;
        if (t >= 1) {
            flow_card_build();
            flow_card_picture_take();
            lv_obj_set_hidden(flow.card, true);
            flow.turning = TURN_CARD_IN;
            flow.turn_at = now;
            flow.card_turn = 1;
            flow.card_scale = small_scale;
            flow.whole = true;
        }
        break;
    case TURN_CARD_IN: { /* the card turns in and grows, slowing as it comes */
        float e = 1 - (1 - t) * (1 - t);
        flow.card_turn = 1 - e;
        flow.card_scale = small_scale + (1 - small_scale) * e;
        if (t >= 1) {
            flow_card_forget();
            lv_obj_set_hidden(flow.card, false);
            flow.turning = TURN_OPEN;
            flow.whole = true;
            flow_motion_end();
        }
        break;
    }
    case TURN_CARD_OUT: {
        float e = t * t;
        flow.card_turn = e;
        flow.card_scale = 1 - (1 - small_scale) * e;
        if (t >= 1) {
            flow_card_forget();
            flow.turning = TURN_BACK;
            flow.turn_at = now;
            flow.flip = 1;
            flow.whole = true;
        }
        break;
    }
    case TURN_BACK:
        flow.flip = (1 - t) * (1 - t);
        if (t >= 1) {
            flow.turning = TURN_NONE;
            flow.flip = 0;
            flow.card_album = -1;
            flow.whole = true; /* the rows only a cover part way round reaches, cleared once */
            flow_motion_end();
        }
        break;
    }
    return true;
}

/* ---- the finger on the row ---- */

static void flow_touch(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *in = lv_indev_active();
    if (!in || !flow.image)
        return;
    lv_point_t p;
    lv_indev_get_point(in, &p);
    uint32_t now = lv_tick_get();
    int dx = p.x - flow.down.x, dy = p.y - flow.down.y;
    if (code == LV_EVENT_PRESSED) {
        flow.down = p;
        flow.dragging = flow.held = flow.moved = false;
        flow.edge = p.x <= FLOW_EDGE;
        flow.caught = flow.phase == FLOW_GLIDE;
        if (flow.caught) { /* a finger on a moving row stops it where it is */
            flow.phase = FLOW_STILL;
            flow_motion_end();
        }
        flow.down_pos = flow.pos;
        flow.samples = 0;
        flow_sample(now, p.x);
        return;
    }
    if (code == LV_EVENT_PRESSING) {
        flow.moved |= abs(dx) >= FLOW_TAP_PX || abs(dy) >= FLOW_TAP_PX;
        if (flow.turning != TURN_NONE || flow.held)
            return;
        if (!flow.dragging) {
            if (flow.edge || abs(dx) < FLOW_TAP_PX || abs(dx) < abs(dy))
                return;
            flow.dragging = true;
            flow.phase = FLOW_DRAG;
            flow.down.x = p.x; /* from here: no jump by the distance it took to tell a drag from a tap */
            flow.down_pos = flow.pos;
            flow_motion_begin();
            dx = 0;
        }
        flow.pos = flow_rubber(flow.down_pos - (float)dx / FLOW_DRAG_PX);
        flow_sample(now, p.x);
        if (!flow.motion.touches++)
            flow.motion.touch_first = now;
        flow.motion.touch_last = now;
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        if (flow.dragging)
            flow_throw(0);
        flow.dragging = false;
        return;
    }
    if (code == LV_EVENT_LONG_PRESSED) {
        if (flow.dragging || flow.caught || flow.moved || flow.turning != TURN_NONE)
            return;
        lv_area_t a;
        lv_obj_get_coords(flow.image, &a);
        int hit = flow_hit(&flow.shape, flow.pos, flow.count, p.x - a.x1, p.y - a.y1);
        if (hit < 0 || hit != flow_centre())
            return;
        flow.held = true; /* the album's menu, as a held cover has anywhere (D98) */
        context = (Item){ITEM_ALBUM, flow_album_at(hit)};
        modal = CONTEXT;
        animate_next_sheet = true;
        overlay_pending = true;
        return;
    }
    if (code != LV_EVENT_RELEASED)
        return;
    flow.moved |= abs(dx) >= FLOW_TAP_PX || abs(dy) >= FLOW_TAP_PX;
    if (flow.turning == TURN_OPEN) { /* a tap beside the card turns it back */
        if (!flow.moved)
            flow_turn_close();
        return;
    }
    if (flow.turning != TURN_NONE || flow.held)
        return;
    if (flow.dragging) {
        flow.dragging = false;
        flow_sample(now, p.x);
        flow_throw(flow_release_speed());
        return;
    }
    if (flow.moved || flow.caught) { /* Back's swipe, a swipe up or down, or the row caught: to the nearest */
        if (flow.caught || flow.pos != roundf(flow.pos))
            flow_throw(0);
        return;
    }
    lv_area_t a;
    lv_obj_get_coords(flow.image, &a);
    int hit = flow_hit(&flow.shape, flow.pos, flow.count, p.x - a.x1, p.y - a.y1);
    if (hit < 0)
        return;
    if (hit == flow_centre()) {
        flow_turn_open();
        return;
    }
    /* A side cover comes to the middle: quicker for the near ones. */
    float way = fabsf((float)hit - flow.pos);
    uint32_t ms = (uint32_t)(220 + 45 * (way > 10 ? 10 : way));
    flow_glide((float)hit, oasis.reduced_motion ? 1 : ms, 0);
}

/* ---- the page ---- */

static void flow_close(void) {
    flow_motion_end();
    flow_slots_release();
    flow_ids_forget();
    flow_card_forget();
    free(flow.pixels);
    flow.pixels = NULL;
    flow.owner = -2;
    flow.count = 0;
    flow.phase = FLOW_STILL;
    flow.turning = TURN_NONE;
    flow.card_album = -1;
    flow.flip = 0;
    flow.sliding = flow.slid = false;
}
/* The old screen's objects go with it; what is held stays until the next page says whether it is the row's. */
static void flow_detach(void) {
    if (flow.phase == FLOW_SLIDE) { /* drawn again under a finger, whose release goes with the slider: at its album */
        flow.pos = flow.slide_to;
        flow.phase = FLOW_STILL;
    }
    flow.sliding = flow.slid = false;
    flow.slider = flow.thumb = NULL;
    flow.panel = flow.image = flow.name = flow.by = flow.hint = flow.hint_text = flow.card = NULL;
    flow.runs[0].window = flow.runs[1].window = NULL;
    flow.run_for = -1;
}
static uint16_t flow_floor(void) {
    /* The covers stand on the theme's own dark, or on black where the theme is light, as the iPod's did. */
    return lv_color_to_u16(lv_color_hex(oasis.day ? 0x000000 : bg));
}
static void flow_preview_free(lv_event_t *e) {
    lv_image_dsc_t *d = lv_event_get_user_data(e);
    free((void *)d->data);
    free(d);
}
static bool flow_preview_get(int index, FlowCover *out, void *user) {
    int owner = *(int *)user, album = lib->at(LIST_ALBUMS, owner, index);
    if (album < 0)
        return false;
    int w, h;
    const lv_image_dsc_t *d = lib->cover(album, flow_ask(FLOW_SIDE));
    lib->cover_release(album, flow_ask(FLOW_SIDE)); /* drawn now; the picture keeps it */
    const uint8_t *packed = d ? NULL : lib->cover_packed(album, &w, &h);
    if (packed)
        *out = flow_from_packed(packed, w, h);
    if (!d)
        return packed != NULL;
    *out = flow_picture(d);
    return true;
}
/* What stands with the covers (D192): the pill with the letter or decade on Music's Cover Flow only, the names
 * everywhere; neither with Immersive Cover Flow on. */
static bool flow_hint_shown(int owner) {
    return !oasis.flow_immersive && owner < 0;
}
static bool flow_names_shown(void) {
    return !oasis.flow_immersive;
}
/* The room the names have: with Long names' Wrap the album's may take two lines, so there is room for them (D442); and what
 * their type needs where it is larger. */
static int flow_names_room(int lines) {
    int need = lines * lv_font_get_line_height(bold) + lv_font_get_line_height(normal) + 6;
    return need > FLOW_NAMES_LEAST ? need : FLOW_NAMES_LEAST;
}
/* The row's geometry for a stage of this size (D192): the pill at the stage's top, the names at its foot, and the
 * covers as large as the room between them allows, up to FLOW_MIDDLE. The room holds the covers and the first
 * quarter of their reflections; the rest of a reflection may run on under the names, faded nearly to nothing. Room
 * to spare goes under the covers first, until the whole reflection (0.42 of a cover, flow_shape's) clears the names,
 * and only what is left is shared above and below: on the R3 Pro II's 720 the names stood on the reflection's end
 * (D237). A stage with more than that to spare, as the RS2 II's, is as it was. Returns the lines the album's name may
 * take: one with Wrap too where a second would leave covers too small to know, as with everything on at the V1's 240. */
#define FLOW_LEAST_COVER 60
static int flow_layout(FlowShape *s, int w, int h, int owner, int count) {
    int above = flow_hint_shown(owner) ? FLOW_EDGE_GAP + FLOW_HINT_H + 14 : 16;
    int slider = flow_slider_room(count); /* it has its own air about it, in place of the gap under the names (D413) */
    int lines = oasis.long_names == NAMES_WRAP ? 2 : 1, room, cover;
    for (;; lines = 1) {
        int below = flow_names_shown() ? flow_names_room(lines) + (slider ? slider : FLOW_EDGE_GAP) : slider ? slider + 8 : 16;
        room = h - above - below;
        cover = FLOW_MIDDLE * w / FLOW_SCREEN_W;
        if (cover + cover / 4 > room)
            cover = room * 4 / 5;
        if (lines == 1 || !flow_names_shown() || cover >= FLOW_LEAST_COVER)
            break;
    }
    cover &= ~1;
    int spare = room - (cover + cover / 4), rest = cover * 42 / 100 - cover / 4; /* the reflection past its quarter */
    int over = spare / 2;
    if (spare - over < rest)
        over = spare > rest ? spare - rest : 0;
    flow_shape(s, w, h, cover, above + over + cover / 2);
    s->floor = flow_floor();
    return lines;
}
static void flow_build(int owner, int top, int bottom) {
    int w = SCREEN_W, h = bottom - top; /* the screen's width: 360 on the AP80 Pro Max, 320 on the M1 Plus (D214) */
    if (h < 160) /* Pocket's with the choice above it has 170 (D447) */
        return;
    int count = lib->count(LIST_ALBUMS, owner);
    lv_obj_t *panel = box(root, 0, top, w, h, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(oasis.day ? 0x000000 : bg), 0);
    lv_obj_t *image = lv_image_create(panel);
    lv_obj_set_pos(image, 0, 0);
    lv_obj_set_size(image, w, h);
    lv_obj_set_clickable(image, false);
    if (drawing_preview) { /* the page behind, as a picture for Back's slide: its own copy, no state touched */
        FlowShape s;
        flow_layout(&s, w, h, owner, count);
        lv_image_dsc_t *d = calloc(1, sizeof(*d));
        uint16_t *px = malloc((size_t)w * h * 2);
        if (!d || !px) {
            free(d);
            free(px);
            return;
        }
        flow_fill(&s, px);
        flow_draw(&s, px, (float)(route.flow < count ? route.flow : 0), count, 0, flow_preview_get, &owner);
        *d = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, .w = (uint32_t)w,
                                         .h = (uint32_t)h, .stride = (uint32_t)w * 2},
                              .data_size = (uint32_t)(w * h * 2),
                              .data = (const uint8_t *)px};
        lv_image_set_src(image, d);
        lv_obj_add_event_cb(image, flow_preview_free, LV_EVENT_DELETE, d);
        return;
    }
    if (owner != flow.owner || count != flow.count) { /* another row, or the library changed under it */
        flow_close();
        flow.owner = owner;
        flow.count = count;
        flow.pos = (float)(route.flow > 0 && route.flow < count ? route.flow : 0);
        flow.named = flow.hinted = -1;
        flow.still_at = 0;
    }
    if (flow.turning != TURN_NONE && flow.turning != TURN_OPEN) { /* drawn again mid-turn: to the end of it */
        bool opening = flow.turning == TURN_OUT || flow.turning == TURN_CARD_IN;
        flow_card_forget();
        flow.turning = opening ? TURN_OPEN : TURN_NONE;
        flow.flip = opening ? 1 : 0;
        if (!opening)
            flow.card_album = -1;
        flow_motion_end();
    }
    if (!flow.pixels || flow.w != w || flow.h != h) {
        free(flow.pixels);
        flow.pixels = malloc((size_t)w * h * 2);
        if (!flow.pixels) {
            flow_close();
            return;
        }
        flow.w = w;
        flow.h = h;
    }
    flow.name_lines = flow_layout(&flow.shape, w, h, owner, count);
    flow.dsc = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, .w = (uint32_t)w,
                                           .h = (uint32_t)h, .stride = (uint32_t)w * 2},
                                .data_size = (uint32_t)(w * h * 2),
                                .data = (const uint8_t *)flow.pixels};
    lv_image_set_src(image, &flow.dsc);
    flow.panel = panel;
    flow.image = image;
    lv_obj_set_clickable(panel, true);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(panel, flow_touch, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(panel, flow_touch, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(panel, flow_touch, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(panel, flow_touch, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(panel, flow_touch, LV_EVENT_LONG_PRESSED, NULL);
    if (!count) {
        flow_fill(&flow.shape, flow.pixels);
        lv_obj_t *none = label(panel, owner >= 0 ? T("No albums by this artist in the library.") : T("No albums yet."), 24,
                               h / 2 - 20, w - 48, normal, 0xa9b9cc);
        lv_obj_set_style_text_align(none, LV_TEXT_ALIGN_CENTER, 0);
        return;
    }
    /* The words: white and grey on the dark floor whatever the theme; the names at the stage's foot, the pill at
     * its top (D192). */
    if (flow_names_shown()) {
        int slider = flow_slider_room(count), names_y = h - (slider ? slider : FLOW_EDGE_GAP) - flow_names_room(flow.name_lines);
        flow.names_y = names_y;
        flow.name = label(panel, "", 24, names_y, w - 48, bold, 0xf2f2f7);
        lv_obj_set_style_text_align(flow.name, LV_TEXT_ALIGN_CENTER, 0);
        flow.by = label(panel, "", 24, names_y + lv_font_get_line_height(bold) + 2, w - 48, normal, 0x98989f);
        lv_obj_set_style_text_align(flow.by, LV_TEXT_ALIGN_CENTER, 0);
    }
    if (flow_slider_shown(count))
        flow_slider_build(h);
    if (flow_hint_shown(owner)) {
        int hint_w = 150;
        flow.hint = box(panel, (w - hint_w) / 2, FLOW_EDGE_GAP, hint_w, FLOW_HINT_H, 0x2c2c2e);
        lv_obj_set_style_radius(flow.hint, FLOW_HINT_H / 2, 0);
        lv_obj_set_clickable(flow.hint, false);
        flow.hint_text = label(flow.hint, "", 0, (FLOW_HINT_H - lv_font_get_line_height(title_font)) / 2, hint_w,
                               title_font, 0xf2f2f7);
        lv_obj_set_style_text_align(flow.hint_text, LV_TEXT_ALIGN_CENTER, 0);
    }
    flow.hint_opa = 255;
    flow.named = flow.hinted = -1;
    flow_hint_tick(lv_tick_get());
    /* The card for the tracks, where it stands when open. */
    flow.card_w = w - 64 < 420 ? w - 64 : 420;
    if (flow.turning == TURN_OPEN && flow.card_album >= 0)
        flow_card_build();
    flow_fill(&flow.shape, flow.pixels);
    flow.whole = false;
    flow_paint();
}
/* Each pass of the loop: the glide, the turn, the letter, and a new picture when something moved and a
 * frame's time has gone by. True when the screen should be drawn. */
static bool flow_tick(void) {
    if (!flow.image)
        return false;
    uint32_t now = lv_tick_get();
    if (flow.phase == FLOW_GLIDE) {
        float t = (float)(now - flow.glide_at) / (float)flow.glide_ms;
        if (t >= 1) {
            flow.pos = flow.to;
            flow.phase = FLOW_STILL;
            flow.still_at = now ? now : 1;
            flow.redraw = true; /* the middle size, asked for now it is still */
        } else {
            float left = 1 - t, e = !flow.ease ? t * t * (3 - 2 * t) : 1 - left * left * (flow.ease > 2 ? left : 1);
            flow.pos = flow.from + (flow.to - flow.from) * e;
        }
    }
    if (flow.phase == FLOW_DRAG && flow.samples >= 2) {
        /* The panel reports a finger fewer times a second than frames are drawn: between reports the row goes
         * on where the finger was going, at most a frame's worth, three quarters of the way. */
        int l = flow.samples - 1;
        uint32_t t1 = flow.sample_at[l], t0 = flow.sample_at[l - 1];
        if (t1 > t0 && t1 - t0 <= 50 && now > t1) {
            uint32_t ahead = now - t1 > FLOW_FRAME_MS ? FLOW_FRAME_MS : now - t1;
            float v = (float)(flow.sample_x[l] - flow.sample_x[l - 1]) / (float)(t1 - t0);
            float x = (float)flow.sample_x[l] + v * (float)ahead * 0.75f;
            flow.pos = flow_rubber(flow.down_pos - (x - (float)flow.down.x) / FLOW_DRAG_PX);
        }
    }
    if (flow.phase == FLOW_SLIDE) {
        flow_slide_tick(now);
        if (flow_slow() && flow_wanted(flow_centre(), FLOW_MIDDLE, flow_centre(), true) && !flow_slot(flow_centre(), FLOW_MIDDLE))
            flow.redraw = true; /* the middle size, where this screen has one, asked for now the finger rests */
    }
    if (flow.came_at && now - flow.came_at >= FLOW_GATHER_MS)
        flow.redraw = true;
    bool turning = flow_turn_tick(now);
    bool changed = flow.pos != flow.drawn_pos || flow.redraw || turning ||
                   flow.flip + flow.card_turn * 2 + flow.card_scale * 4 != flow.drawn_flip;
    bool drew = false;
    if (changed && (now - flow.drawn_at >= FLOW_FRAME_MS || flow.phase == FLOW_STILL)) {
        flow_paint();
        drew = true;
    }
    if (flow.phase == FLOW_STILL && (flow.turning == TURN_NONE || flow.turning == TURN_OPEN) && flow.motion.on && !changed)
        flow_motion_end();
    if (flow.phase == FLOW_DRAG || flow.phase == FLOW_GLIDE || (flow.phase == FLOW_SLIDE && !flow_slow()))
        lib_flow_moved_ms = (uint32_t)(flow_us() / 1000); /* the covers made ahead wait; the row's own do not */
    drew |= flow_hint_tick(now);
    flow_ids_ahead();
    if (now - flow.asked_at >= FLOW_ASK_MS) {
        flow.asked_at = now;
        lib->flow_ready(flow.owner == -1 ? flow.phase == FLOW_SLIDE ? (int)flow.slide_to : flow_centre() : 0);
    }
    return drew;
}
/* Timed runs for measuring (D190), asked for by a file the PC leaves, /tmp/oasis-bench: "flow N" throws the
 * Cover Flow row one way and the other for N seconds, as a hand would, a throw each time it has come to rest;
 * "list N" throws the Albums list the same way; "still N" leaves the page as it is, the screen on. Each logs
 * the frames put on the screen, the processor's time (Oasis's own, and the whole processor's) and the
 * battery, at the start, each minute and at the end, so that a run off the cable can be read back after. */
/* The battery chip's own readings (the AXP's), raw: whether they move off the cable says if they can be used. */
static long bench_axp(const char *what) {
    char path[96];
    snprintf(path, sizeof(path), "/sys/class/power_supply/axp_battery/%s", what);
    FILE *f = fopen(path, "r");
    long v = -1;
    if (f) {
        if (fscanf(f, "%ld", &v) != 1)
            v = -1;
        fclose(f);
    }
    return v;
}
static int bench_battery(int *mv) {
    int percent = -1;
    *mv = -1;
    FILE *f = fopen("/sys/class/power_supply/battery/capacity", "r");
    if (f) {
        if (fscanf(f, "%d", &percent) != 1)
            percent = -1;
        fclose(f);
    }
    f = fopen("/sys/class/power_supply/battery/voltage_now", "r");
    if (f) {
        long uv;
        if (fscanf(f, "%ld", &uv) == 1)
            *mv = (int)(uv > 100000 ? uv / 1000 : uv);
        fclose(f);
    }
    return percent;
}
/* Where the time of a timed run went (D246): with /tmp/oasis-prof there as the run is asked for, the interface's
 * thread is sampled at each tick of the processor's time it uses, and the addresses are written to the log at the
 * end, with the map of what is loaded where, for addr2line on the PC against oasis-ui-debug. */
#include <signal.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <ucontext.h>
#define SPROF_MOST 12000
static unsigned sprof_pc[SPROF_MOST], sprof_count, sprof_other;
static pid_t sprof_thread;
static bool sprof_on;
static void sprof_tick(int sig, siginfo_t *info, void *context) {
    (void)sig;
    (void)info;
    if ((pid_t)syscall(SYS_gettid) != sprof_thread)
        sprof_other++;
    else if (sprof_count < SPROF_MOST)
#ifdef __mips__
        sprof_pc[sprof_count++] = (unsigned)((ucontext_t *)context)->uc_mcontext.pc;
#else
        sprof_pc[sprof_count++] = 0, (void)context; /* the players are MIPS: nothing to read on the PC */
#endif
}
static void sprof_start(void) {
    sprof_on = !access("/tmp/oasis-prof", F_OK);
    if (!sprof_on)
        return;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = sprof_tick;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGPROF, &sa, NULL);
    sprof_count = sprof_other = 0;
    sprof_thread = (pid_t)syscall(SYS_gettid);
    struct itimerval every = {{0, 1000}, {0, 1000}};
    setitimer(ITIMER_PROF, &every, NULL);
}
static void sprof_stop(const char *what) {
    if (!sprof_on)
        return;
    sprof_on = false;
    struct itimerval none = {{0, 0}, {0, 0}};
    setitimer(ITIMER_PROF, &none, NULL);
    signal(SIGPROF, SIG_IGN);
    printf("OASIS_SPROF %s samples=%u other=%u\n", what, sprof_count, sprof_other);
    for (unsigned i = 0; i < sprof_count; i += 12) {
        printf("SP");
        for (unsigned k = i; k < i + 12 && k < sprof_count; k++)
            printf(" %x", sprof_pc[k]);
        putchar('\n');
    }
    FILE *maps = fopen("/proc/self/maps", "r");
    char line[256];
    while (maps && fgets(line, sizeof(line), maps))
        if (strstr(line, "r-xp"))
            printf("SPMAP %s", line);
    if (maps)
        fclose(maps);
}
/* The pages a hand opens most, in the order the timed run "pages N" builds them (D246), as the check does too (D308). */
static const int TIMED_PAGES[] = {HOME, MUSIC, ALBUMS, ARTISTS, TRACKS, PLAYLISTS, PLAYER, QUEUE, SETTINGS,
                                  SET_PAGE, SET_DISPLAY, SET_POWER, SET_ABOUT, LIBRARY_PAGE};
enum { BENCH_NONE, BENCH_FLOW, BENCH_LIST, BENCH_STILL };
static struct {
    int kind, way;
    unsigned throws, frames0;
    uint32_t until, next, minute;
    uint64_t began_us, cpu_us;
    long long idle0, total0;
} bench;
static const char *const BENCH_NAMES[] = {"", "flow", "list", "still"};
static void bench_report(const char *when) {
    uint64_t spent = flow_us() - bench.began_us, self = flow_self_us() - bench.cpu_us;
    long long idle, total;
    flow_cpu(&idle, &total);
    long long all = total - bench.total0, busy = all - (idle - bench.idle0);
    unsigned frames = oasis_frames_shown - bench.frames0;
    int mv, percent = bench_battery(&mv);
    printf("OASIS_BENCH %s kind=%s s=%llu throws=%u frames=%u fps=%.1f cpu_oasis=%llu%% cpu_all=%lld%% battery=%d%% mv=%d "
           "axp_current=%ld axp_voltage=%ld\n",
           when, BENCH_NAMES[bench.kind], (unsigned long long)(spent / 1000000), bench.throws, frames,
           spent ? frames * 1e6 / (double)spent : 0, (unsigned long long)(spent ? self * 100 / spent : 0),
           all > 0 ? busy * 100 / all : -1, percent, mv, bench_axp("current_now"), bench_axp("voltage_now"));
}
bool oasis_bench_awake;
static bool bench_ready(int kind) {
    return kind == BENCH_STILL || (kind == BENCH_FLOW && flow.image && flow.count > 1 && route.page == COVER_FLOW_PAGE) ||
           (kind == BENCH_LIST && route.page == ALBUMS && route.id < 0 && rows.on && body);
}
static bool bench_tick(void) {
    static uint32_t looked, asked_at;
    static int asked;
    static unsigned asked_seconds;
    uint32_t now = lv_tick_get();
    if (!bench.kind && !asked) {
        if (now - looked < 1000)
            return false;
        looked = now;
        FILE *f = fopen("/tmp/oasis-bench", "r");
        if (!f)
            return false;
        char what[16] = "";
        int seconds = 0;
        if (fscanf(f, "%15s %d", what, &seconds) != 2)
            seconds = 0;
        fclose(f);
        unlink("/tmp/oasis-bench");
        /* "pages N": each of the pages a hand opens most, built and drawn N times over, the time of each said: what
         * a page costs to come, with this library, apart from any slide (D246). */
        if (!strcmp(what, "pages") && seconds > 0 && !modal) {
            Route kept = route;
            sprof_start();
            for (size_t i = 0; i < sizeof(TIMED_PAGES) / sizeof(TIMED_PAGES[0]); i++) {
                unsigned build = 0, draw = 0, worst = 0;
                for (int n = 0; n < seconds && n < 20; n++) {
                    route = (Route){TIMED_PAGES[i], TIMED_PAGES[i] == SET_PAGE ? SP_PLAYING : -1, 0, 0, 0};
                    uint32_t a = clock_ms();
                    render();
                    uint32_t b = clock_ms();
                    lv_obj_update_layout(root);
                    lv_refr_now(NULL);
                    uint32_t c = clock_ms();
                    build += b - a;
                    draw += c - b;
                    if (c - a > worst)
                        worst = c - a;
                }
                int n = seconds < 20 ? seconds : 20;
                printf("OASIS_BENCH_PAGE page=%d build=%u draw=%u worst=%u\n", TIMED_PAGES[i], build / (unsigned)n, draw / (unsigned)n, worst);
            }
            sprof_stop("pages");
            route = kept;
            render();
            puts("OASIS_BENCH_PAGES done");
            return true;
        }
        int kind = !strcmp(what, "flow") ? BENCH_FLOW : !strcmp(what, "list") ? BENCH_LIST : !strcmp(what, "still") ? BENCH_STILL : 0;
        if (!kind || seconds <= 0 || modal) {
            printf("OASIS_BENCH refused %s %d (page %d)\n", what, seconds, route.page);
            return false;
        }
        /* To its page first: Cover Flow, or the Albums list, from Home as a finger would go. */
        asked = kind;
        asked_at = now;
        asked_seconds = (unsigned)seconds;
        if (!bench_ready(kind) && kind != BENCH_STILL) {
            action(A_HOME, 0);
            nav(kind == BENCH_FLOW ? NAV_COVER_FLOW : NAV_ALBUMS);
        }
        return false;
    }
    if (asked) {
        if (!bench_ready(asked)) {
            if (now - asked_at > 10000) {
                printf("OASIS_BENCH refused: its page did not come (page %d)\n", route.page);
                asked = 0;
            }
            return false;
        }
        memset(&bench, 0, sizeof(bench));
        bench.kind = asked;
        asked = 0;
        oasis_bench_awake = true;
        bench.way = 1;
        bench.until = now + asked_seconds * 1000u;
        bench.next = now + 1000; /* a second for the page's covers to come */
        bench.minute = now;
        bench.began_us = flow_us();
        bench.cpu_us = flow_self_us();
        bench.frames0 = oasis_frames_shown;
        sprof_start();
        flow_cpu(&bench.idle0, &bench.total0);
        bench_report("begin");
        return false;
    }
    if ((int32_t)(now - bench.until) >= 0) {
        bench_report("end");
        sprof_stop(BENCH_NAMES[bench.kind]);
        bench.kind = BENCH_NONE;
        oasis_bench_awake = false;
        return false;
    }
    if (now - bench.minute >= 60000) {
        bench.minute = now;
        bench_report("minute");
    }
    if (modal || (int32_t)(now - bench.next) < 0)
        return false;
    if (bench.kind == BENCH_FLOW && flow.image && flow.phase == FLOW_STILL && flow.turning == TURN_NONE) {
        /* About eight albums a throw, the other way at either end, then a moment's rest: six in 1.3 s until D441, so a
         * run's frames compare with one from before, its throws do not. */
        if ((bench.way > 0 && flow.pos >= (float)(flow.count - 1)) || (bench.way < 0 && flow.pos <= 0))
            bench.way = -bench.way;
        flow_throw((float)bench.way * 14.0f);
        bench.throws++;
        bench.next = now + 400;
    } else if (bench.kind == BENCH_LIST && route.page == ALBUMS && body && !lv_anim_get(body, NULL)) {
        /* A throw of about eighteen rows, as LVGL's own scroll carries one, then the same rest. */
        int down = (int)lv_obj_get_scroll_bottom(body), up = (int)lv_obj_get_scroll_y(body);
        if ((bench.way > 0 && down <= 0) || (bench.way < 0 && up <= 0))
            bench.way = -bench.way;
        lv_obj_scroll_by(body, 0, -bench.way * 1600, LV_ANIM_ON);
        bench.throws++;
        bench.next = now + 400;
    }
    return false;
}
