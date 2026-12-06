/* Music picked on the player (D327): a paired computer's shared library browsed, what is ticked in it, and Send. Part of
 * ui.c, included after wifi_sync_pages.inc; what they read and drive is wireless.h's oasis_shared.
 *
 *   Settings, Connections   Pick music
 *   its page                the libraries paired and found, an address typed in
 *   a sheet                 pairing: the six digits, until the computer answers
 *   a library               why nothing can be picked, or what the ticks take; its artists, albums, genres, playlists, books,
 *                           podcasts, a search; Forget
 *   a list in it            rows read as they are scrolled to; each with its tick
 *   Send                    what changes, the room, Send, Undo
 *
 * Where a library's page is (route.id) is its place in pk_places: the library's own first, each list opened from it after.
 * Their actions are A_SERVICE_PAGE's values from PK_ACT on, as the actions enum is full. Like every page, they are
 * driven by touch: the keys and the wheel keep the music's volume and tracks. */

typedef struct {
    int kind;
    char of[SHARED_ID], title[128];
    char artist[200]; /* an album's, as its row said */
} PkPlace;
static PkPlace pk_places[PK_PLACES];
static SharedState pk_shown;
static SharedLibrary pk_libs[SHARED_FOUND];
static int pk_lib_count;
static unsigned pk_rows_seen, pk_pair_seen;
static bool pk_was_here, pk_joined, pk_sum_due, pk_had_picks, pk_asked_room;
static uint32_t pk_sum_at, pk_room_due, pk_libs_at;
static char pk_settings_words[48];
/* The list on the page: a pool of rows over however many there are. */
static struct {
    bool on;
    unsigned view;
    int place, top, count;
    lv_obj_t *row[POOL], *title[POOL], *sub[POOL], *tick[POOL], *hit[POOL], *rule[POOL];
    int bound[POOL];
} pl;

static bool pk_page(int page) { return page == PICK_PAGE || page == PICK_LIBRARY || page == PICK_SEND; }
static bool pk_here(void) { return pk_page(route.page) || (route.page == NAME_PLAYLIST && naming_shared) || modal == SHARED_PAIR; }
static Picks *pk_picks(void) { return oasis_shared->picks(); }
static const PkPlace *pk_place(int id) { return &pk_places[id < 0 ? 0 : id >= PK_PLACES ? PK_PLACES - 1 : id]; }

/* ---- Words ---- */

static void pk_error_words(int error, const char *why, char *out, size_t size) {
    const char *words = error == SL_UNREACHABLE ? T("The computer doesn't answer. Is Oasis Core open there, on this network, with Share my library on?")
                        : error == SL_UNPAIRED ? T("The computer doesn't know this player any more. Pair with it again.")
                        : error == SL_MISMATCH ? T("What answers there isn't the computer this player paired with. Pair with it again.")
                        : error == SL_BROKEN   ? T("The connection to the computer ended.")
                        : error == SL_DECLINED ? T("It wasn't allowed on the computer.")
                        : why[0]               ? why
                                               : T("The computer couldn't do it.");
    snprintf(out, size, "%s", words);
}
/* Whether music can be picked from the library open now, or why not. */
static bool pk_may(char *why, size_t size) {
    SharedState s;
    oasis_shared->state(&s);
    why[0] = 0;
    if (s.phase == SHARED_LOST) {
        pk_error_words(s.error, s.why, why, size);
        return false;
    }
    if (s.phase != SHARED_OPEN) {
        snprintf(why, size, "%s", T("Connecting"));
        return false;
    }
    if (!s.info.pick) { /* the computer's own why, where the ticks would be */
        snprintf(why, size, "%s",
                 s.info.no_pick_why[0]                  ? s.info.no_pick_why
                 : !strcmp(s.info.no_pick, "pro")     ? T("Picking music on the player needs Pro on the computer.")
                 : !strcmp(s.info.no_pick, "off")     ? T("Let this player choose its music is off on the computer.")
                 : !strcmp(s.info.no_pick, "other")   ? T("This card is synced from another library.")
                 : !strcmp(s.info.no_pick, "unknown") ? T("This player isn't set up for sync on the computer yet.")
                                                       : T("The Oasis on this computer is too old to take picks. Update it there."));
        return false;
    }
    Picks *p = pk_picks();
    if (!p) {
        snprintf(why, size, "%s", oasis_no_card ? T("No card in the player") : T("Reading the card"));
        return false;
    }
    switch (picks_may(p)) {
    case PICKS_MAY:
        return true;
    case PICKS_NO_CARD:
        snprintf(why, size, "%s", T("This card isn't set up on the computer yet. Sync it there once first."));
        return false;
    case PICKS_OFF:
        snprintf(why, size, "%s", T("Let this player choose its music is off for this card. Turn it on in the player's Sync page on the computer, and sync once."));
        return false;
    case PICKS_OTHER:
        snprintf(why, size, "%s", T("This card is synced from another library."));
        return false;
    case PICKS_EVERYTHING:
        snprintf(why, size, "%s", T("Everything is chosen for this card on the computer."));
        return false;
    case PICKS_NO_MUSIC:
        snprintf(why, size, "%s", T("Music isn't copied to this card, as it is set up on the computer."));
        return false;
    default:
        snprintf(why, size, "%s", T("What the computer wrote on the card can't be read."));
        return false;
    }
}
/* What is changed: "12 to add · 3 to take off". */
static void pk_change_words(const Picks *p, char *out, size_t size) {
    int added = 0, removed = 0;
    picks_changes(p, &added, &removed);
    if (added && removed)
        say(out, size, T("%d to add · %d to take off"), added, removed);
    else if (added)
        say(out, size, T("%d to add"), added);
    else if (removed)
        say(out, size, T("%d to take off"), removed);
    else
        snprintf(out, size, "%s", T("No changes"));
}
/* And what they take: the computer's estimate, where it makes one. */
static void pk_room_words(const SharedState *s, char *out, size_t size) {
    char bytes[32], room[32];
    out[0] = 0;
    if (s->estimate == SHARED_EST_ASKED)
        snprintf(out, size, "%s", T("Working out the room"));
    else if (s->estimate == SHARED_EST_GOT && !s->room.fits) {
        card_size_words(s->room.short_by, bytes, sizeof(bytes));
        snprintf(out, size, T("%s too much for the card"), bytes);
    } else if (s->estimate == SHARED_EST_GOT) {
        card_size_words(s->room.bytes, bytes, sizeof(bytes));
        if (s->room.free >= 0) {
            card_size_words(s->room.free, room, sizeof(room));
            if (s->room.bytes)
                snprintf(out, size, T("Takes %s · %s free"), bytes, room);
            else /* nothing to copy */
                snprintf(out, size, T("%s free"), room);
        } else
            snprintf(out, size, T("Takes %s"), bytes);
    } else if (s->estimate == SHARED_EST_FAILED)
        snprintf(out, size, "%s", s->estimate_error == SL_MISSING ? T("The room is known when the computer is connected for a sync") : T("The room couldn't be worked out"));
}
/* Settings' words at the row's right. */
static void picks_words(char *out, size_t size) {
    Picks *p = pk_picks();
    if (p && picks_changes(p, NULL, NULL) && picks_unsent(p))
        snprintf(out, size, "%s", T("Not sent"));
    else if (p && picks_waiting(p))
        snprintf(out, size, "%s", T("Waiting"));
    else
        out[0] = 0;
    snprintf(pk_settings_words, sizeof(pk_settings_words), "%s", out);
}

/* ---- Ticks ---- */

static int pk_list_of(int type) {
    return type == ROW_ARTIST     ? PICK_ARTISTS
           : type == ROW_ALBUM    ? PICK_ALBUMS
           : type == ROW_GENRE    ? PICK_GENRES
           : type == ROW_PLAYLIST ? PICK_PLAYLISTS
           : type == ROW_TRACK    ? PICK_TRACKS
                                  : -1;
}
static int pk_list_of_place(int kind) {
    return kind == SHARED_ARTIST     ? PICK_ARTISTS
           : kind == SHARED_ALBUM    ? PICK_ALBUMS
           : kind == SHARED_GENRE    ? PICK_GENRES
           : kind == SHARED_PLAYLIST ? PICK_PLAYLISTS
                                     : -1;
}
/* What chooses a row that isn't in a list itself: the ones it is in, as the pages came to it, or an album's artist. "" for none. */
static void pk_chosen_by(const Picks *p, int place, const SharedRow *r, char *out, size_t size) {
    out[0] = 0;
    for (int i = place; i > 0 && !out[0]; i--) {
        const PkPlace *at = &pk_places[i];
        int list = pk_list_of_place(at->kind);
        /* An artist's and a genre's page list albums; only an album's and a playlist's list tracks of their own. */
        if (list >= 0 && picks_ticked(p, list, at->of))
            snprintf(out, size, "%s", at->title);
        else if (at->kind == SHARED_ALBUM && r->type == ROW_TRACK && at->artist[0] && picks_ticked(p, PICK_ARTISTS, at->artist))
            snprintf(out, size, "%s", at->artist);
        if (at->kind == SHARED_SEARCH || at->kind == SHARED_ALBUMS || at->kind == SHARED_ARTISTS)
            break;
    }
    if (!out[0] && r->type == ROW_ALBUM && r->subtitle[0] && picks_ticked(p, PICK_ARTISTS, r->subtitle))
        snprintf(out, size, "%s", r->subtitle);
}
static void pk_changed(void) {
    pk_sum_due = true;
    pk_sum_at = lv_tick_get() + 900; /* once the ticks pause */
    pk_room_due = lv_tick_get() + 700;
    if (!pk_room_due)
        pk_room_due = 1;
    oasis_shared->estimate_clear();
}
static void pk_tick(int list, const char *id, bool on) {
    Picks *p = pk_picks();
    if (!p)
        return;
    switch (picks_set(p, list, id, on)) {
    case PICKS_FULL:
        tell(T("That is as much as can be picked at once. Send it first."));
        break;
    case PICKS_UNFIT:
        tell(T("This can't be picked"));
        break;
    default:
        pk_changed();
    }
}

/* ---- A list's rows ---- */

static void pk_row_words(const SharedRow *r, int kind, char *out, size_t size) {
    out[0] = 0;
    if (r->type == ROW_TRACK && kind == SHARED_ALBUM && r->duration >= 0)
        snprintf(out, size, "%d:%02d", r->duration / 60, r->duration % 60);
    else if (r->type == ROW_ARTIST)
        say(out, size, T("Albums: %d"), r->count < 0 ? 0 : r->count);
    else if (r->type == ROW_GENRE)
        say(out, size, T("Albums: %d"), r->count < 0 ? 0 : r->count);
    else if (r->type == ROW_PLAYLIST && r->count >= 0)
        say(out, size, T("%d tracks"), r->count);
    else
        snprintf(out, size, "%s", r->subtitle);
}
static void pk_fill(int slot, int position) {
    pl.bound[slot] = position;
    bool visible = position >= 0 && position < pl.count;
    lv_obj_set_hidden(pl.row[slot], !visible);
    lv_obj_set_hidden(pl.hit[slot], !visible);
    lv_obj_set_hidden(pl.rule[slot], !visible || position + 1 >= pl.count);
    if (!visible)
        return;
    int y = pl.top + position * ROW_CLOSE, h = ROW_CLOSE - 6;
    lv_obj_set_y(pl.row[slot], y);
    lv_obj_set_y(pl.hit[slot], y);
    lv_obj_set_y(pl.rule[slot], y + h + 2);
    SharedRow r;
    char words[260] = "", state[260] = "", by[200] = "", why[8];
    bool here = oasis_shared->row(pl.view, position, &r), may = pk_may(why, sizeof(why));
    int list = here ? pk_list_of(r.type) : -1, icon = -1;
    uint32_t color = muted;
    bool lit = false;
    if (!here) {
        lv_label_set_text(pl.title[slot], "");
        lv_label_set_text(pl.sub[slot], "");
    } else {
        pk_row_words(&r, pk_place(pl.place)->kind, words, sizeof(words));
        if (may && list >= 0 && r.id[0]) {
            Picks *p = pk_picks();
            int mark = picks_mark(p, list, r.id);
            lit = mark == PICK_CHOSEN || mark == PICK_ADDED;
            if (!lit)
                pk_chosen_by(p, pl.place, &r, by, sizeof(by));
            icon = lit || by[0] ? IC_BOX_CHECK : IC_BOX;
            color = lit ? accent : muted;
            if (mark == PICK_ADDED)
                snprintf(state, sizeof(state), "%s", T("To add"));
            else if (mark == PICK_REMOVED)
                snprintf(state, sizeof(state), "%s", T("To take off"));
            else if (by[0]) {
                snprintf(state, sizeof(state), T("By %s"), by);
                if (!strcmp(by, words)) /* an album's artist, said once */
                    words[0] = 0;
            } else if (!lit && r.type == ROW_TRACK && picks_on_card(p, r.id))
                snprintf(state, sizeof(state), "%s", T("On the player"));
        }
        lv_label_set_text(pl.title[slot], r.title);
        char sub[540];
        snprintf(sub, sizeof(sub), state[0] && words[0] ? "%s · %s" : "%s%s", state, words);
        lv_label_set_text(pl.sub[slot], sub);
        int title_h = lv_font_get_line_height(bold), sub_h = sub[0] ? lv_font_get_line_height(small) : 0;
        lv_obj_set_y(pl.title[slot], (h - title_h - sub_h) / 2);
        lv_obj_set_y(pl.sub[slot], (h - title_h - sub_h) / 2 + title_h);
    }
    if (here && icon < 0 && list != PICK_TRACKS) /* only to open: a book, a show, a library nothing is picked from */
        icon = IC_CHEVRON;
    lv_obj_set_hidden(pl.tick[slot], icon < 0);
    if (icon >= 0) {
        lv_image_set_src(pl.tick[slot], &icon_small_images[icon]);
        lv_obj_set_style_image_recolor(pl.tick[slot], lv_color_hex(icon == IC_CHEVRON ? faint : color), 0);
    }
    lv_obj_set_style_bg_color(pl.row[slot], lv_color_hex(soft), 0);
    lv_obj_set_style_bg_opa(pl.row[slot], lit ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
}
static void pk_place_rows(void) {
    if (!pl.on || !body)
        return;
    int first = (lv_obj_get_scroll_y(body) - pl.top) / ROW_CLOSE - 1;
    if (first > pl.count - POOL)
        first = pl.count - POOL;
    if (first < 0)
        first = 0;
    for (int position = first; position < first + POOL; position++)
        if (pl.bound[position % POOL] != position)
            pk_fill(position % POOL, position);
}
static void pk_refill(void) {
    for (int slot = 0; pl.on && slot < POOL; slot++)
        if (pl.bound[slot] >= 0)
            pk_fill(slot, pl.bound[slot]);
    hint_changed = true;
}
static void pk_scrolled(lv_event_t *e) {
    (void)e;
    pk_place_rows();
}
/* Into what a row is. */
static void pk_go(int from, int kind, const char *of, const char *title, const char *artist) {
    int at = from + 1 < PK_PLACES ? from + 1 : PK_PLACES - 1;
    PkPlace *p = &pk_places[at];
    *p = (PkPlace){.kind = kind};
    snprintf(p->of, sizeof(p->of), "%s", of);
    snprintf(p->title, sizeof(p->title), "%s", title);
    snprintf(p->artist, sizeof(p->artist), "%s", artist);
    navigate(PICK_LIBRARY, at);
}
static void pk_toggle_row(const SharedRow *r) {
    char why[300], by[200] = "";
    if (!pk_may(why, sizeof(why))) {
        tell(T("Nothing can be picked now: the library's page says why"));
        return;
    }
    Picks *p = pk_picks();
    int list = pk_list_of(r->type);
    if (list < 0 || !r->id[0]) {
        tell(T("This can't be picked"));
        return;
    }
    bool on = picks_ticked(p, list, r->id);
    if (!on)
        pk_chosen_by(p, pl.place, r, by, sizeof(by));
    if (by[0]) { /* choices can't say "all of it but this" (README.md) */
        static char said[300];
        snprintf(said, sizeof(said), T("It is there by %s: untick that instead"), by);
        tell(said);
        return;
    }
    pk_tick(list, r->id, !on);
    pk_refill();
}
static bool pk_row_under(lv_event_t *e, SharedRow *r) {
    lv_indev_t *in = lv_indev_active();
    int slot = (int)(uintptr_t)lv_event_get_user_data(e), position = pl.bound[slot];
    return pl.on && !(in && lv_indev_get_scroll_obj(in)) && position >= 0 && position < pl.count && oasis_shared->row(pl.view, position, r);
}
static void pk_tick_clicked(lv_event_t *e) {
    static SharedRow r;
    if (!pk_row_under(e, &r))
        return;
    char why[300];
    if (pk_list_of(r.type) >= 0 && pk_may(why, sizeof(why)))
        pk_toggle_row(&r);
    else /* the chevron's side of the row */
        lv_obj_send_event(pl.row[(int)(uintptr_t)lv_event_get_user_data(e)], LV_EVENT_SHORT_CLICKED, NULL);
}
static void pk_row_clicked(lv_event_t *e) {
    static SharedRow r;
    if (!pk_row_under(e, &r))
        return;
    if (r.type == ROW_TRACK)
        pk_toggle_row(&r);
    else if (r.id[0] && r.type != ROW_OTHER && r.type != ROW_PLACE)
        pk_go(pl.place,
              r.type == ROW_ARTIST     ? SHARED_ARTIST
              : r.type == ROW_ALBUM    ? SHARED_ALBUM
              : r.type == ROW_GENRE    ? SHARED_GENRE
              : r.type == ROW_PLAYLIST ? SHARED_PLAYLIST
              : r.type == ROW_BOOK     ? SHARED_BOOK
                                       : SHARED_SHOW,
              r.id, r.title[0] ? r.title : r.id, r.type == ROW_ALBUM ? r.subtitle : "");
}
static void pk_rows_build(int place, unsigned view, int top, int count) {
    pl.on = true;
    pl.place = place;
    pl.view = view;
    pl.top = top;
    pl.count = count;
    int h = ROW_CLOSE - 6, w = 432 - WD, title_h = lv_font_get_line_height(bold);
    for (int i = 0; i < POOL; i++) {
        lv_obj_t *o = lv_button_create(body);
        lv_obj_remove_style_all(o);
        lv_obj_set_pos(o, 4, 0);
        lv_obj_set_size(o, w - 4, h);
        lv_obj_set_style_radius(o, R_SMALL, 0);
        lv_obj_set_style_bg_color(o, lv_color_hex(line), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_add_event_cb(o, pk_row_clicked, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)i);
        pl.row[i] = o;
        pl.title[i] = label(o, "", 12, (h - title_h) / 2, w - 4 - 12 - 60, bold, ink);
        pl.sub[i] = label(o, "", 12, (h - title_h) / 2 + title_h, w - 4 - 12 - 60, small, muted);
        pl.tick[i] = small_icon(o, IC_BOX, w - 4 - 42, (h - 24) / 2, muted);
        /* The tick's own touch: the row's whole right end. */
        pl.hit[i] = quiet(button(body, "", w - 64, 0, 64, h, A_CLOSE, 0));
        lv_obj_remove_event_cb(pl.hit[i], event);
        lv_obj_set_style_bg_opa(pl.hit[i], LV_OPA_TRANSP, LV_STATE_PRESSED);
        lv_obj_add_event_cb(pl.hit[i], pk_tick_clicked, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)i);
        pl.rule[i] = box(body, 16, 0, w - 16, 1, line);
        lv_obj_set_clickable(pl.rule[i], false);
        pl.bound[i] = -1;
        pk_fill(i, -1);
    }
    if (count) /* the body scrolls over every row, not only the pool */
        box(body, 0, top + count * ROW_CLOSE - 1, 1, 1, bg);
    lv_obj_add_event_cb(body, pk_scrolled, LV_EVENT_SCROLL, NULL);
    pk_place_rows();
}

/* ---- The pages ---- */

/* What the page is built from; the live one's is what picks_poll compares with. */
static SharedState pk_state(void) {
    SharedState s;
    oasis_shared->state(&s);
    if (!drawing_preview)
        pk_shown = s;
    return s;
}
static void pick_page(void) {
    char wifi_text[96];
    int y = 0;
    SharedState s = pk_state();
    if (!drawing_preview) { /* a page behind another is only a picture: what its rows mean is the live one's */
        pk_lib_count = oasis_shared->libraries(pk_libs, SHARED_FOUND);
        pk_libs_at = lv_tick_get();
    }
    if (!wifi_joined()) {
        wifi_words(wifi_text, sizeof(wifi_text));
        Group w = group(body, y);
        grow(&w, IC_WIFI, T("Wi-Fi"), wifi_text, END_CHEVRON, false, NULL, A_WIFI_PAGE, 0);
        y = note(T("This needs a Wi-Fi network joined."), group_end(&w)) + 8;
    }
    if (s.problem[0])
        y = note(s.problem, y) + 8;
    section(body, T("LIBRARIES"), y);
    Group g = group(body, y + 28);
    for (int i = 0; i < pk_lib_count; i++) {
        char sub[96];
        const SharedLibrary *l = &pk_libs[i];
        if (l->paired)
            snprintf(sub, sizeof(sub), "%s", l->here ? T("Paired") : T("Paired · not found now"));
        else if (l->tracks >= 0) {
            char songs[48];
            say(songs, sizeof(songs), T("%d tracks"), l->tracks);
            snprintf(sub, sizeof(sub), "%s · %s", T("Not paired"), songs);
        } else
            snprintf(sub, sizeof(sub), "%s", T("Not paired"));
        grow(&g, IC_MUSIC, l->name, sub, END_CHEVRON, false, NULL, A_SERVICE_PAGE, PK_LIB + i);
    }
    if (!pk_lib_count)
        grow(&g, NO_ICON, wifi_joined() ? T("Looking for libraries") : T("No libraries yet"), NULL, END_NONE, false, NULL, 0, 0);
    grow(&g, IC_PLUS, T("Enter an address"), NULL, END_CHEVRON, false, NULL, A_SERVICE_PAGE, PK_ADDRESS);
    y = group_end(&g);
    note(T("Browse a computer's library here, tick the music this card should have, and send it: Oasis Core there then syncs the card. "
           "On the computer, turn on Share my library, and Let this player choose its music in the player's Sync page. "
           "It pairs once with a code of its own, apart from Wi-Fi sync's."),
         y);
}
/* The row that says what is changed and what it takes, where something can be picked. */
static int pk_summary(const SharedState *s, int y) {
    char words[96], room[120];
    Picks *p = pk_picks();
    pk_change_words(p, words, sizeof(words));
    pk_room_words(s, room, sizeof(room));
    bool unsent = picks_unsent(p);
    if (!unsent && picks_waiting(p)) /* sent: until the computer's sync takes it in */
        snprintf(room, sizeof(room), "%s", T("Sent: waiting for the computer's sync"));
    Group g = group(body, y);
    grow(&g, WD ? NO_ICON : unsent ? IC_UPLOAD : IC_CHECK, words, room[0] ? room : NULL, END_CHEVRON, false, NULL, A_SERVICE_PAGE, PK_SEND_PAGE);
    return group_end(&g);
}
static int pk_status(const SharedState *s, int y) {
    char why[300];
    if (pk_may(why, sizeof(why)))
        return pk_summary(s, y);
    /* A card of words, as many lines as they need: the computer's may be long. */
    lv_obj_t *card = box(body, 0, y, (432 - WD), 10, surface);
    card_shape(card);
    lv_obj_set_clickable(card, false);
    icon_tile(card, s->phase == SHARED_LOST ? IC_LINK : IC_INFO, 16, 16);
    lv_obj_t *words = label(card, why, 72, 18, (344 - WD), small, ink);
    lv_label_set_long_mode(words, LV_LABEL_LONG_WRAP);
    lv_obj_set_height(words, LV_SIZE_CONTENT);
    lv_obj_update_layout(words);
    int h = lv_obj_get_height(words) + 36;
    lv_obj_set_height(card, h < 72 ? 72 : h);
    y += (h < 72 ? 72 : h) + 16;
    if (s->phase == SHARED_LOST) {
        bool pair = s->error == SL_UNPAIRED || s->error == SL_MISMATCH;
        button(body, pair ? T("Pair again") : T("Try again"), 0, y, (432 - WD), 56, A_SERVICE_PAGE, pair ? PK_PAIR_AGAIN : PK_AGAIN);
        y += 72;
    }
    return y;
}
static void pk_home_page(const SharedState *s) {
    static const struct {
        const char *word, *title;
        int icon, kind;
    } PLACES[] = {{"artists", "Artists", IC_ARTIST, SHARED_ARTISTS},       {"albums", "Albums", IC_ALBUM, SHARED_ALBUMS},
                  {"genres", "Genres", IC_TAG, SHARED_GENRES},             {"playlists", "Playlists", IC_PLAYLIST, SHARED_PLAYLISTS},
                  {"books", "Audiobooks", IC_BOOK, SHARED_BOOKS},          {"podcasts", "Podcasts", IC_PODCAST, SHARED_PODCASTS}};
    int y = pk_status(s, 0);
    if (s->phase == SHARED_OPEN) {
        /* The places it has, as it says them, in this player's order and language. */
        bool have[6] = {true, true, true, true, false, false};
        unsigned home = oasis_shared->view(SHARED_HOME, "");
        int n = oasis_shared->total(home, NULL, 0, NULL, 0);
        for (int i = 0; i < n; i++) {
            SharedRow r;
            for (int k = 0; oasis_shared->row(home, i, &r) && k < 6; k++)
                have[k] = have[k] || !strcmp(r.id, PLACES[k].word);
        }
        Group g = group(body, y);
        for (int k = 0; k < 6; k++)
            if (have[k])
                grow(&g, PLACES[k].icon, T(PLACES[k].title), NULL, END_CHEVRON, false, NULL, A_SERVICE_PAGE, PK_VIEW + PLACES[k].kind);
        if (s->info.search)
            grow(&g, IC_SEARCH, T("Search"), NULL, END_CHEVRON, false, NULL, A_SERVICE_PAGE, PK_SEARCH);
        y = group_end(&g);
    }
    lv_obj_t *forget = button(body, T("Forget this library"), 0, y, (432 - WD), 56, A_SERVICE_PAGE, PK_FORGET);
    lv_obj_set_style_text_color(lv_obj_get_child(forget, 0), lv_color_hex(danger), 0);
}
static void pk_list_page(const SharedState *s, int id) {
    const PkPlace *at = pk_place(id);
    char why[300], said[240];
    int y = pk_status(s, 0);
    if (s->phase == SHARED_CLOSED || (s->phase == SHARED_LOST && oasis_shared->total(oasis_shared->view(at->kind, at->of), NULL, 0, NULL, 0) < 0))
        return;
    unsigned view = oasis_shared->view(at->kind, at->of);
    int total = oasis_shared->total(view, NULL, 0, said, sizeof(said)), list = pk_list_of_place(at->kind);
    if (pk_may(why, sizeof(why)) && list >= 0) { /* all of it at once */
        bool on = picks_ticked(pk_picks(), list, at->of);
        Group g = group(body, y);
        lv_obj_t *row = grow(&g, NO_ICON,
                             list == PICK_ARTISTS  ? T("Everything by this artist")
                             : list == PICK_ALBUMS ? T("The whole album")
                             : list == PICK_GENRES ? T("Everything in this genre")
                                                   : T("The whole playlist"),
                             NULL, END_CHEVRON, false, NULL, A_SERVICE_PAGE, PK_WHOLE);
        lv_obj_t *mark = lv_obj_get_child(row, -1);
        lv_image_set_src(mark, &icon_small_images[on ? IC_BOX_CHECK : IC_BOX]);
        lv_obj_set_style_image_recolor(mark, lv_color_hex(on ? accent : muted), 0);
        y = group_end(&g);
    } else if (pk_may(why, sizeof(why)) && (at->kind == SHARED_BOOK || at->kind == SHARED_SHOW) && total > 0) {
        lv_obj_t *b = button(body, s->collecting ? T("Reading") : at->kind == SHARED_BOOK ? T("Tick every part") : T("Tick every episode"), 0, y, (432 - WD),
                             56, A_SERVICE_PAGE, PK_ALL);
        if (s->collecting)
            lv_obj_add_state(b, LV_STATE_DISABLED);
        y += 72;
    }
    if (total == -2) {
        y = note(said[0] ? said : T("The computer couldn't do it."), y);
        button(body, T("Try again"), 0, y, (432 - WD), 56, A_SERVICE_PAGE, PK_ROWS_AGAIN);
    } else if (total < 0)
        note(T("Reading"), y);
    else if (!total)
        note(at->kind == SHARED_SEARCH ? T("Nothing found") : T("Nothing here"), y);
    else
        pk_rows_build(id, view, y, total);
}
static void pick_library_page(void) {
    SharedState s = pk_state();
    if (route.id <= 0)
        pk_home_page(&s);
    else
        pk_list_page(&s, route.id);
}
static void pk_detail(LibDetail *l, const char *name, const char *value) {
    snprintf(l->name, sizeof(l->name), "%s", name);
    snprintf(l->value, sizeof(l->value), "%s", value);
}
static void pick_send_page(void) {
    char why[300], text[160];
    const SharedState now = pk_state(), *s = &now;
    if (!pk_may(why, sizeof(why))) {
        pk_status(s, 0);
        return;
    }
    Picks *p = pk_picks();
    LibDetail lines[4];
    int n = 0, y = 0;
    pk_change_words(p, text, sizeof(text));
    pk_detail(&lines[n++], T("Changes"), text);
    if (s->estimate == SHARED_EST_GOT) {
        char bytes[32];
        card_size_words(s->room.bytes, bytes, sizeof(bytes));
        char tracks[48];
        say(tracks, sizeof(tracks), T("%d tracks"), s->room.copy);
        snprintf(text, sizeof(text), "%s · %s", tracks, bytes);
        pk_detail(&lines[n++], T("The sync would copy"), text);
        say(text, sizeof(text), T("%d tracks"), s->room.remove);
        pk_detail(&lines[n++], T("And take off"), text);
    }
    pk_room_words(s, text, sizeof(text));
    if (s->estimate == SHARED_EST_GOT && s->room.free >= 0 && s->room.fits)
        card_size_words(s->room.free, text, sizeof(text));
    if (text[0])
        pk_detail(&lines[n++], s->estimate == SHARED_EST_GOT && s->room.fits ? T("Free now") : T("Room"), text);
    y = detail_card(lines, n, y) + 16;
    int changes = picks_changes(p, NULL, NULL);
    bool unsent = picks_unsent(p);
    if (unsent || changes) {
        primary(button(body, changes ? (unsent ? T("Send") : T("Send again")) : T("Take back what was sent"), 0, y, (432 - WD), 56, A_SERVICE_PAGE, PK_SEND));
        y += 72;
    }
    if (changes) {
        button(body, T("Undo these changes"), 0, y, (432 - WD), 56, A_SERVICE_PAGE, PK_UNDO);
        y += 72;
    }
    if (s->estimate == SHARED_EST_GOT && s->room.waiting > 0) {
        say(text, sizeof(text), T("%d tracks would wait for room until the sync after."), s->room.waiting);
        y = note(text, y);
    }
    if (!unsent && picks_waiting(p))
        y = note(T("Sent: waiting for the computer's sync"), y);
    WifiSyncState ws;
    oasis_wifisync->state(&ws);
    WifiSyncComputer one[1];
    note(!oasis.wifi_sync || !oasis_wifisync->computers(one, 1)
             ? T("Wi-Fi sync is off, or no computer is paired for it: what is sent is kept on the card, and the next sync takes it in.")
             : T("Sending asks the computer to sync this card. It waits for a click there if it doesn't fit."),
         y);
}
static const char *picks_heading(void) {
    if (route.page == PICK_SEND)
        return T("Send");
    if (route.page == PICK_PAGE)
        return T("Pick music");
    if (route.id > 0) {
        const PkPlace *p = pk_place(route.id);
        return p->kind >= SHARED_ALBUM && p->kind <= SHARED_SHOW ? p->title
               : p->kind == SHARED_SEARCH                       ? p->of
                                                                : T(p->title);
    }
    static char name[SL_NAME];
    SharedState s;
    oasis_shared->state(&s);
    snprintf(name, sizeof(name), "%s", s.name);
    return name;
}

/* ---- Pairing's sheet ---- */

static const char *picks_pair_heading(void) { return pk_shown.pair_name[0] ? pk_shown.pair_name : T("A computer"); }
static const char *picks_pair_sub(void) { return pk_shown.pairing == SHARED_PAIR_CODE ? T("Waiting for the computer") : T("Asking the computer"); }
static int picks_pair_height(void) { return pk_shown.pairing == SHARED_PAIR_CODE ? 268 : 168; }
static void picks_pair_sheet(void) {
    int e = 0, y = 96;
    if (pk_shown.pairing == SHARED_PAIR_CODE) {
        lv_obj_t *words = label(sheet, T("Check that the computer shows the same six digits, and choose Allow there."), 24, 100, (416 - SW), small, muted);
        e = wrapped(words);
        if (e > sheet_grow)
            sheet_grow = e;
        char code[16];
        const char *c = pk_shown.pair_code;
        snprintf(code, sizeof(code), "%.3s %.3s", c, strlen(c) > 3 ? c + 3 : "");
        label(sheet, code, 24, 132 + e, (416 - SW), title_font, accent);
        y = 196 + e;
    }
    menu_item(T("Cancel"), IC_CLOSE, y, A_CLOSE, 0);
}

/* ---- Actions ---- */

static void pk_type(int what) { /* 1: an address, 2: what to search for */
    naming_wifi[0] = 0;
    naming_shown = false;
    naming_item = (Item){ITEM_TRACK, -1};
    naming_rename = naming_sound = -1;
    naming_unsplit = false;
    naming_text[0] = 0;
    naming_shift = false;
    naming_numbers = what == 1;
    naming_shared = what;
    navigate(NAME_PLAYLIST, 0);
}
/* The keyboard's Done, and the page's button. */
static void picks_typed(void) {
    if (!naming_text[0]) {
        tell(naming_shared == 1 ? T("Type the address first") : T("Type what to look for first"));
        return;
    }
    if (naming_shared == 1) {
        if (!oasis_shared->pair_address(naming_text)) {
            tell(T("An address is a name or a number, a colon and a port: 192.168.1.20:52000"));
            return;
        }
        action(A_BACK, 0);
        return;
    }
    char q[64];
    snprintf(q, sizeof(q), "%s", naming_text);
    if (depth) /* what was typed on is gone: the results are under the page it was opened from */
        route = history[--depth];
    pk_go(route.id, SHARED_SEARCH, q, q, "");
}
static void pk_open(const char *id) {
    oasis_shared->open(id);
    pk_places[0] = (PkPlace){.kind = SHARED_HOME};
    navigate(PICK_LIBRARY, 0);
}
static void picks_action(int v) {
    static char id[64];
    Picks *p = pk_picks();
    const PkPlace *at = pk_place(route.id);
    switch (v) {
    case PK_OPEN:
        navigate(PICK_PAGE, 0);
        break;
    case PK_ADDRESS:
        if (!wifi_joined())
            tell(T("Join a Wi-Fi network first"));
        else
            pk_type(1);
        break;
    case PK_SEARCH:
        pk_type(2);
        break;
    case PK_AGAIN:
        oasis_shared->state(&pk_shown);
        snprintf(id, sizeof(id), "%s", pk_shown.id);
        oasis_shared->open(id);
        pending = true;
        break;
    case PK_PAIR_AGAIN:
        oasis_shared->state(&pk_shown);
        snprintf(id, sizeof(id), "%s", pk_shown.id);
        oasis_shared->pair_found(id);
        pending = true;
        break;
    case PK_FORGET:
        oasis_shared->state(&pk_shown);
        snprintf(id, sizeof(id), "%s", pk_shown.id);
        oasis_shared->forget(id);
        tell(T("Forgotten"));
        action(A_BACK, 0);
        break;
    case PK_SEND_PAGE:
        navigate(PICK_SEND, 0);
        break;
    case PK_WHOLE:
        if (p && pk_list_of_place(at->kind) >= 0) {
            pk_tick(pk_list_of_place(at->kind), at->of, !picks_ticked(p, pk_list_of_place(at->kind), at->of));
            pending = true;
        }
        break;
    case PK_ALL:
        oasis_shared->collect(at->kind, at->of, PICKS_MOST);
        pending = true;
        break;
    case PK_ROWS_AGAIN:
        oasis_shared->again(oasis_shared->view(at->kind, at->of));
        pending = true;
        break;
    case PK_UNDO:
        if (p) {
            picks_undo(p);
            pk_changed();
        }
        pending = true;
        break;
    case PK_SEND:
        switch (oasis_shared->send()) {
        case SHARED_SEND_ASKED:
            tell(T("Sent: the computer syncs the card when it next looks"));
            break;
        case SHARED_SEND_KEPT:
            tell(p && picks_changes(p, NULL, NULL) ? T("Kept on the card for the next sync") : T("Taken back"));
            break;
        default:
            tell(T("It couldn't be written to the card"));
        }
        pending = true;
        break;
    default:
        if (v >= PK_VIEW && v < PK_VIEW + SHARED_SEARCH) {
            static const char *const TITLES_OF[] = {"", "Albums", "Artists", "Genres", "Playlists", "Audiobooks", "Podcasts"};
            int kind = v - PK_VIEW;
            pk_go(0, kind, "", kind <= SHARED_PODCASTS ? TITLES_OF[kind] : "", "");
        } else if (v >= PK_LIB && v - PK_LIB < pk_lib_count) {
            const SharedLibrary *l = &pk_libs[v - PK_LIB];
            snprintf(id, sizeof(id), "%s", l->id);
            if (!wifi_joined())
                tell(T("Join a Wi-Fi network first"));
            else if (l->paired)
                pk_open(id);
            else
                oasis_shared->pair_found(id);
        }
        break;
    }
}

/* ---- Once a frame ---- */

static void picks_closed_sheet(void) { oasis_shared->pair_cancel(); }
static void pk_room_ask(const SharedState *s) {
    char why[300];
    if (!s->info.estimate || !pk_may(why, sizeof(why)) || !picks_card_id(pk_picks())[0])
        return;
    size_t n = 0;
    char *changes = picks_fields(pk_picks(), &n);
    if (changes)
        oasis_shared->estimate(picks_card_id(pk_picks()), changes, n);
    free(changes);
}
static void picks_poll(void) {
    if (route.page != NAME_PLAYLIST)
        naming_shared = 0;
    if (!oasis_shared)
        return;
    if (!pk_here()) {
        if (pk_was_here) { /* the pages left: no connection, and nothing of the card but what isn't sent yet */
            pk_was_here = false;
            oasis_shared->pair_cancel();
            oasis_shared->find(false);
            oasis_shared->leave();
            oasis_shared->estimate_clear();
            Picks *p = pk_picks();
            if (p && !picks_unsent(p))
                oasis_shared->picks_drop();
        }
        if (route.page == SETTINGS) {
            char words[48], was[48];
            snprintf(was, sizeof(was), "%s", pk_settings_words);
            picks_words(words, sizeof(words));
            if (strcmp(words, was))
                pending = true;
        }
        return;
    }
    SharedState s;
    if (!oasis_shared->awake())
        return;
    if (!pk_was_here) {
        pk_was_here = true;
        pk_joined = wifi_joined();
        pk_asked_room = pk_had_picks = false;
        oasis_shared->state(&s);
        pk_pair_seen = s.pair_ended;
        oasis_shared->info_again(); /* the answer follows the computer's settings (SHARING.md) */
    }
    oasis_shared->find(route.page == PICK_PAGE || modal == SHARED_PAIR);
    oasis_shared->state(&s);
    /* The pairing's sheet, over whichever of the pages, and how it ended. */
    if (s.pairing != SHARED_PAIR_NONE && (modal != SHARED_PAIR || s.pairing != pk_shown.pairing)) {
        pk_shown = s;
        modal = SHARED_PAIR;
        pending = true;
    } else if (s.pairing == SHARED_PAIR_NONE && modal == SHARED_PAIR) {
        modal = NONE;
        pending = true;
    }
    if (s.pair_ended != pk_pair_seen) {
        pk_pair_seen = s.pair_ended;
        if (s.pair_result == SL_OK) {
            tell(T("Paired"));
            pending = true;
            if (route.page == PICK_LIBRARY && s.phase == SHARED_LOST) /* paired again from the library's page */
                oasis_shared->open(s.id);
        } else if (s.pair_result != SL_STOPPED) {
            static char said[300];
            pk_error_words(s.pair_result, s.pair_why, said, sizeof(said));
            tell(said);
        }
    }
    bool joined = wifi_joined(), came = joined && !pk_joined;
    if (joined != pk_joined)
        pending = pending || pk_page(route.page);
    pk_joined = joined;
    /* The library: connected while its pages show, and again when the screen or the network comes back. */
    if ((route.page == PICK_LIBRARY || route.page == PICK_SEND) && s.id[0] && joined &&
        (s.phase == SHARED_CLOSED || (came && s.phase == SHARED_LOST)))
        oasis_shared->open(s.id);
    if (s.phase == SHARED_OPEN && s.info.library_id[0])
        oasis_shared->picks_want(s.info.library_id);
    Picks *p = pk_picks();
    if ((p != NULL) != pk_had_picks) { /* read, or read again after a sync */
        pk_had_picks = p != NULL;
        pk_asked_room = false;
        if (pk_page(route.page))
            pending = true;
    }
    /* A book's parts, a show's episodes: ticked as they come. */
    char *ids = NULL, why[240];
    int count = 0;
    if (oasis_shared->collected(&ids, &count, why, sizeof(why))) {
        char *id = ids;
        bool full = false;
        for (int i = 0; p && id && i < count && !full; i++, id += strlen(id) + 1)
            full = picks_set(p, PICK_TRACKS, id, true) == PICKS_FULL;
        free(ids);
        static char said[240];
        if (full)
            tell(T("That is as much as can be picked at once. Send it first."));
        else if (count < 0) {
            snprintf(said, sizeof(said), "%s", why[0] ? why : T("The computer couldn't do it."));
            tell(said);
        }
        pk_changed();
        pending = true;
    }
    /* What it takes, once the ticks pause, and once as a library opens. */
    if (s.phase == SHARED_OPEN && p && s.info.estimate && !pk_asked_room) {
        pk_asked_room = true;
        pk_room_due = lv_tick_get() + 1;
    }
    if (pk_room_due && (int32_t)(lv_tick_get() - pk_room_due) >= 0 && s.phase == SHARED_OPEN) {
        pk_room_due = 0;
        pk_room_ask(&s);
        oasis_shared->state(&s);
    }
    /* The page follows; but never under a finger, as it would stop the list it is on. */
    if (s.serial != pk_shown.serial) {
        bool now = s.phase != pk_shown.phase || s.pairing != pk_shown.pairing || s.collecting != pk_shown.collecting || s.info.pick != pk_shown.info.pick;
        bool room = s.estimate != pk_shown.estimate || memcmp(&s.room, &pk_shown.room, sizeof(s.room));
        pk_shown = s;
        if (now || route.page == PICK_PAGE)
            pending = pending || pk_page(route.page);
        else if (room && s.estimate != SHARED_EST_ASKED) {
            pk_sum_due = true;
            pk_sum_at = lv_tick_get();
        }
    }
    if (s.rows != pk_rows_seen) {
        pk_rows_seen = s.rows;
        if (route.page == PICK_LIBRARY && route.id > 0 && pl.on && oasis_shared->total(pl.view, NULL, 0, NULL, 0) == pl.count)
            pk_refill();
        else if (route.page == PICK_LIBRARY)
            pending = true;
    }
    if (route.page == PICK_PAGE && lv_tick_get() - pk_libs_at > 500) { /* what is found comes and goes */
        pk_libs_at = lv_tick_get();
        static SharedLibrary list[SHARED_FOUND];
        memset(list, 0, sizeof(list));
        int n = oasis_shared->libraries(list, SHARED_FOUND);
        bool same = n == pk_lib_count;
        for (int i = 0; same && i < n; i++)
            same = !strcmp(list[i].id, pk_libs[i].id) && !strcmp(list[i].name, pk_libs[i].name) && list[i].here == pk_libs[i].here &&
                   list[i].paired == pk_libs[i].paired && list[i].tracks == pk_libs[i].tracks;
        if (!same)
            pending = true;
    }
    lv_indev_t *in = lv_indev_get_next(NULL);
    if (pk_sum_due && (int32_t)(lv_tick_get() - pk_sum_at) >= 0 && pk_page(route.page) && !(body && lv_obj_is_scrolling(body)) &&
        !(in && lv_indev_get_state(in) == LV_INDEV_STATE_PRESSED)) {
        pk_sum_due = false;
        pending = true;
    }
}
