/* ---- Every page and sheet in every variation (D482) ----
 * The user, 2026-12-25: "when we do UI testing, we need to test all variations (larger controls off/on, larger text off/on,
 * immersive off/on, combinations of these enabled, etc)". Each player's pages, sheets and services, with the longest values
 * they can hold, in all eight combinations of the three, with the bottom player and without: none of Oasis's own words cut
 * or drawn over others, nothing past the right edge or under the foot, and nothing hanging out of its card. A name from the
 * library may be cut.
 *
 * On the PC alone: OASIS_PARITY_ONLY=variations OASIS_VARIATIONS=<a player's file name in SETTINGS_ON, or all>, one process
 * for each player side by side (tools/asan-check.sh). OASIS_VARIATIONS_LOOK=<part of a page's name> writes those as pictures.
 * Included by parity_checks.inc. */
static int variation_faults, variation_pages;
static const char *variation_seen[600]; /* a fault said once for each player, with the first variation it is in */
static int variation_seen_count;
static bool variation_new(const char *what) {
    for (int i = 0; i < variation_seen_count; i++)
        if (!strcmp(variation_seen[i], what))
            return false;
    assert(variation_seen_count < (int)(sizeof(variation_seen) / sizeof(variation_seen[0])));
    variation_seen[variation_seen_count++] = strdup(what);
    return true;
}
static void variation_fault(const char *kind, const char *where, const char *page, const char *words) {
    char what[600];
    snprintf(what, sizeof(what), "%s %s: %s", kind, page, words);
    variation_faults++;
    if (variation_new(what))
        printf("OASIS_VARIATION_%s %s: %s\n", kind, where, words);
}
/* The listener's own, which may be longer than any room: a title, an artist, a list, a book and its author, what a phone
 * plays. And the demo's own mark, which no player shows. */
static bool variation_name(const char *t) {
    if (!strcmp(t, "DEMO / NO AUDIO"))
        return true;
    OasisService s;
    for (int i = 0; oasis_services && i < SERVICES; i++)
        if (oasis_services->get(i, &s) && ((s.title[0] && strstr(t, s.title)) || (s.artist[0] && strstr(t, s.artist))))
            return true;
    BookInfo book;
    for (int i = 0, b; i < lib->count(LIST_BOOKS, 0) && (b = lib->at(LIST_BOOKS, 0, i)) >= 0; i++)
        if (lib->book_info(b, &book) && book.author && book.author[0] && strstr(t, book.author))
            return true;
    static const int KINDS[] = {LIST_TRACKS, LIST_PLAYLISTS, LIST_ALL_ARTISTS, LIST_GENRES, LIST_RECENT_ALBUMS, LIST_BOOKS, LIST_SHOWS, LIST_EPISODES_LATEST};
    for (size_t k = 0; k < sizeof(KINDS) / sizeof(KINDS[0]); k++)
        for (int i = 0, id; i < lib->count(KINDS[k], 0) && (id = lib->at(KINDS[k], 0, i)) >= 0; i++) {
            ItemType kind = KINDS[k] == LIST_TRACKS          ? ITEM_TRACK
                            : KINDS[k] == LIST_PLAYLISTS     ? ITEM_PLAYLIST
                            : KINDS[k] == LIST_ALL_ARTISTS   ? ITEM_ARTIST
                            : KINDS[k] == LIST_GENRES        ? ITEM_GENRE
                            : KINDS[k] == LIST_RECENT_ALBUMS ? ITEM_ALBUM
                            : KINDS[k] == LIST_BOOKS         ? ITEM_BOOK
                            : KINDS[k] == LIST_SHOWS         ? ITEM_SHOW
                                                             : ITEM_EPISODE;
            const char *name = lib->title((Item){kind, id});
            if (name && name[0] && strstr(t, name))
                return true;
        }
    return false;
}
/* Where a label's words are drawn, not the box they are given. */
static bool variation_ink(lv_obj_t *o, lv_area_t *a) {
    if (!lv_obj_check_type(o, &lv_label_class) || lv_obj_is_hidden(o) || !lv_label_get_text(o)[0] || lv_obj_get_style_opa(o, 0) < 128)
        return false;
    lv_obj_get_coords(o, a);
    lv_point_t size;
    const lv_font_t *f = lv_obj_get_style_text_font(o, 0);
    int w = lv_area_get_width(a), h = lv_area_get_height(a);
    lv_text_get_size(&size, lv_label_get_text(o), f, lv_obj_get_style_text_letter_space(o, 0), lv_obj_get_style_text_line_space(o, 0), w, LV_TEXT_FLAG_NONE);
    int align = lv_obj_get_style_text_align(o, 0), free = LV_MAX(w - size.x, 0);
    a->x1 += align == LV_TEXT_ALIGN_CENTER ? free / 2 : align == LV_TEXT_ALIGN_RIGHT ? free : 0;
    a->x2 = a->x1 + LV_MIN(w, size.x) - 1;
    a->y2 = a->y1 + LV_MIN(h, size.y) - 1;
    return true;
}
/* Two labels of one box drawn over each other, by more than the room a line has over and under its letters: a third of
 * it, and half for the letters down the side of a list, capitals alone. */
static void variation_over(lv_obj_t *o, const char *where, const char *page) {
    int n = (int)lv_obj_get_child_count(o);
    for (int i = 0; i < n; i++) {
        lv_area_t a, b, both;
        lv_obj_t *c = lv_obj_get_child(o, i);
        if (!variation_ink(c, &a))
            continue;
        for (int k = i + 1; k < n; k++) {
            lv_obj_t *d = lv_obj_get_child(o, k);
            if (!variation_ink(d, &b))
                continue;
            both = (lv_area_t){LV_MAX(a.x1, b.x1), LV_MAX(a.y1, b.y1), LV_MIN(a.x2, b.x2), LV_MIN(a.y2, b.y2)};
            bool letters = !lv_label_get_text(c)[1] && !lv_label_get_text(d)[1];
            int room = lv_font_get_line_height(lv_obj_get_style_text_font(c, 0)) / (letters ? 2 : 3);
            if (both.x2 - both.x1 >= 2 && both.y2 - both.y1 >= room) {
                char words[500];
                snprintf(words, sizeof(words), "%.200s | %.200s, %d by %d px", lv_label_get_text(c), lv_label_get_text(d), (int)lv_area_get_width(&both), (int)lv_area_get_height(&both));
                variation_fault("OVER", where, page, words);
            }
        }
    }
}
static void variation_look(lv_obj_t *o, const char *where, const char *page) {
    variation_over(o, where, page);
    for (uint32_t i = 0; o && i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *c = lv_obj_get_child(o, (int32_t)i);
        if (lv_obj_is_hidden(c))
            continue;
        bool words = lv_obj_check_type(c, &lv_label_class);
        if (words && lv_label_get_long_mode(c) == LV_LABEL_LONG_DOT) {
            const char *t = lv_label_get_text(c);
            size_t n = strlen(t);
            if (n > 3 && !strcmp(t + n - 3, "...")) {
                lv_label_set_long_mode(c, LV_LABEL_LONG_CLIP); /* gives the words back whole, once laid out */
                lv_obj_update_layout(c);
                char whole[400];
                snprintf(whole, sizeof(whole), "%s", lv_label_get_text(c));
                lv_label_set_long_mode(c, LV_LABEL_LONG_DOT);
                lv_obj_update_layout(c);
                if (!variation_name(whole))
                    variation_fault("CUT", where, page, whole);
            }
        }
        /* Out of the box it is in: past its foot, where the box is one that is seen and does not scroll. */
        lv_area_t a, b;
        lv_obj_get_coords(c, &a);
        lv_obj_get_coords(o, &b);
        if (a.y2 > b.y2 && a.y1 < b.y2 && lv_obj_get_style_bg_opa(o, 0) > 0 && !lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE) &&
            (words ? lv_label_get_text(c)[0] != 0 : lv_obj_get_style_bg_opa(c, 0) > 0) && o != root) {
            char by[500];
            snprintf(by, sizeof(by), "%d px %s", (int)(a.y2 - b.y2), words ? lv_label_get_text(c) : "(a box)");
            variation_fault("HANGS", where, page, by);
        }
        variation_look(c, where, page);
    }
}
/* A capital down the side of a list whose own foot is on the screen: only the room for a tail under its line is past it. */
static int variation_capitals(lv_obj_t *o) {
    int whole = 0;
    lv_area_t a;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *c = lv_obj_get_child(o, (int32_t)i);
        if (lv_obj_is_hidden(c))
            continue;
        if (variation_ink(c, &a) && !lv_label_get_text(c)[1] && a.y2 >= SCREEN_H && a.y1 < SCREEN_H) {
            const lv_font_t *f = lv_obj_get_style_text_font(c, 0);
            whole += a.y1 + lv_font_get_line_height(f) - f->base_line <= SCREEN_H;
        }
        whole += variation_capitals(c);
    }
    return whole;
}
static void variation_page(void (*capture)(const char *), const char *look, const char *page) {
    char where[160], name[200];
    snprintf(where, sizeof(where), "%s %s", look, page);
    lv_obj_update_layout(lv_screen_active());
    variation_pages++;
    lv_obj_t *seen = modal != NONE && sheet ? sheet : root; /* a sheet's own: what is under it has its own turn */
    variation_look(seen, where, page);
    if (service_art && strstr(page, "airplay-cover") && !strstr(page, "title")) { /* its words are seen with it (D496) */
        lv_area_t words, page_at;
        lv_obj_get_coords(lv_obj_get_child(lv_obj_get_parent(service_art), -1), &words); /* the last line on its card */
        lv_obj_get_coords(body, &page_at);
        if (words.y2 > page_at.y2)
            variation_fault("PAST", where, page, "the words under the cover");
    }
    int past = narrow_overflow_in(seen, where, 1) + narrow_overflow_in(lv_layer_top(), where, 0) + low_overflow_in(seen, where, seen == root ? 0 : 1);
    if (past > variation_capitals(seen))
        variation_fault("PAST", where, page, "past the screen's edge");
    const char *eye = getenv("OASIS_VARIATIONS_LOOK");
    if (eye && strstr(page, eye)) {
        lv_refr_now(NULL);
        snprintf(name, sizeof(name), "variation-%s-%s.ppm", look, page);
        for (char *p = name; *p; p++)
            if (*p == ' ')
                *p = '-';
        capture(name);
    }
}
/* What the services say, with the longest they can: the address a home network can give, and the page's own name. */
static const struct {
    const char *name;
    int which;
    OasisService says;
} VARIATION_SERVICES[] = {
    {"transfer-starting", SERVICE_TRANSFER, {.on = true}},
    {"transfer-on", SERVICE_TRANSFER, {.on = true, .running = true, .address = "http://192.168.100.200", .url = "http://oasis-transfer.local"}},
    {"transfer-no-name", SERVICE_TRANSFER, {.on = true, .running = true, .address = "http://192.168.100.200"}},
    {"airplay-waiting", SERVICE_AIRPLAY, {.on = true, .running = true}},
    {"airplay-connected", SERVICE_AIRPLAY, {.on = true, .running = true, .connected = true}},
    {"airplay-cover", SERVICE_AIRPLAY, {.on = true, .running = true, .connected = true, .playing = true, .cover = 2,
                                        .title = "Safe from Harm", .artist = "Massive Attack", .album = "Blue Lines"}},
    {"airplay-cover-title", SERVICE_AIRPLAY, {.on = true, .running = true, .connected = true, .cover = 1, .title = "Angel"}},
    {"airplay-error", SERVICE_AIRPLAY, {.on = true, .running = true, .error = "The track could not be fetched from the controller"}},
    {"dlna-waiting", SERVICE_DLNA, {.on = true, .running = true}},
    {"dlna-fetching", SERVICE_DLNA, {.on = true, .running = true, .busy = true}},
};
/* Pages that a setting draws another way: Home's three styles, Music's two, and Sleeves, which has an Immersive of its own. */
static const struct {
    const char *name;
    int page;
    bool wall, tiles, slider;
} VARIATION_LOOKS[] = {{"home-wall", HOME, true, false, false},       {"home-list", HOME, false, false, false},
                       {"home-tiles", HOME, false, true, false},      {"music-list", MUSIC, false, false, false},
                       {"music-tiles", MUSIC, false, true, false},    {"sleeves", COVER_FLOW_PAGE, true, false, false},
                       {"sleeves-slider", COVER_FLOW_PAGE, true, false, true}};
/* A network's password being typed: letters, the signs, and their second page (D492). */
static const char *const VARIATION_KEYS[] = {"password", "password-signs", "password-more-signs"};
static void variation_checks(void (*capture)(const char *)) {
    const char *player = getenv("OASIS_VARIATIONS");
    if (!player)
        return;
    int players = 0;
    settings_world_begin();
    settings_with_dac(); /* the USB DAC page as a session has it, with its switch for charging (D513) */
    for (int p = 0; p < SETTINGS_PLAYERS; p++) {
        if (strcmp(player, "all") && strcmp(player, SETTINGS_ON[p].file))
            continue;
        players++;
        variation_seen_count = 0;
        for (int v = 0; v < 16; v++) {
            char look[80];
            settings_as(p);
            settings_more(); /* the radios on and a network joined: a service says nothing without one */
            oasis.bottom_player = !(v & 8);
            notice[0] = 0;
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = oasis.flow_immersive = v & 4;
            snprintf(look, sizeof(look), "%s%s%s%s%s%s", SETTINGS_ON[p].file, v ? "" : " plain", v & 1 ? " large-controls" : "", v & 2 ? " large-text" : "", v & 4 ? " immersive" : "",
                     v & 8 ? " no-bar" : "");
            for (size_t i = 0; i < sizeof(PASS_PAGES) / sizeof(PASS_PAGES[0]); i++) {
                int page = PASS_PAGES[i].page, id = PASS_PAGES[i].id == -2 ? lib->at(LIST_PLAYLISTS, -1, 0) : PASS_PAGES[i].id;
                if ((page == LOGO_PAGE && oasis_device()->no_boot_logo) || (page == SERVICE_PAGE && !oasis_services) ||
                    ((page == WIFI_PAGE || page == WIFI_NETWORK) && !oasis_wifi) || ((page == BT_PAGE || page == BT_DEVICE || page == BT_RECEIVER) && !oasis_bt))
                    continue;
                drop_open = DROP_NONE;
                parity_at(page, id);
                variation_page(capture, look, PASS_PAGES[i].name);
            }
            Model kept = oasis;
            for (size_t i = 0; i < sizeof(VARIATION_LOOKS) / sizeof(VARIATION_LOOKS[0]); i++) {
                oasis.home_wall = VARIATION_LOOKS[i].wall;
                oasis.sections_tiles = VARIATION_LOOKS[i].tiles;
                oasis.flow_slider = VARIATION_LOOKS[i].slider;
                parity_at(VARIATION_LOOKS[i].page, -1);
                assert(route.page == VARIATION_LOOKS[i].page);
                variation_page(capture, look, VARIATION_LOOKS[i].name);
            }
            oasis = kept;
            if (lib->play_setting(PLAY_DIGITAL_OUT) >= 0) { /* on, with its tag in the status line (D494) */
                static const struct {
                    const char *name;
                    int page, id;
                } DIGITAL[] = {{"digital-volume", SET_PAGE, SP_VOLUME}, {"digital-signal-path", SIGNAL_PATH, -1}, {"digital-home", HOME, -1}, {"digital-now-playing", PLAYER, -1}};
                lib->play_setting_set(PLAY_DIGITAL_OUT, 1);
                for (size_t i = 0; i < sizeof(DIGITAL) / sizeof(DIGITAL[0]); i++) {
                    const OasisBtOps *bt = oasis_bt;
                    if (DIGITAL[i].page == SIGNAL_PATH) /* its own words, which headphones connected take the place of */
                        oasis_bt = NULL;
                    parity_at(DIGITAL[i].page, DIGITAL[i].id);
                    variation_page(capture, look, DIGITAL[i].name);
                    oasis_bt = bt;
                }
                lib->play_setting_set(PLAY_DIGITAL_OUT, 0);
            }
            for (size_t i = 0; oasis_services && i < sizeof(VARIATION_SERVICES) / sizeof(VARIATION_SERVICES[0]); i++) {
                oasis_services_demo_say(VARIATION_SERVICES[i].which, &VARIATION_SERVICES[i].says);
                parity_at(SERVICE_PAGE, VARIATION_SERVICES[i].which);
                assert(wifi_joined() && !find_text(root, "This needs a Wi-Fi network joined."));
                variation_page(capture, look, VARIATION_SERVICES[i].name);
            }
            { /* Files with a song ticked, and the playlists it can go into (D497) */
                const char *was = files_one_ticked();
                variation_page(capture, look, "files-ticked");
                for (int l = -1; !(v & ~2) && l < WORD_LANGUAGE_COUNT; l++) { /* the bar in each language, by Larger text */
                    char in[120];
                    word_language = l < 0 ? NULL : &WORD_LANGUAGES[l];
                    snprintf(in, sizeof(in), "%s, Files' bar in %s", look, l < 0 ? "en" : word_language->code);
                    for (int all = 0; all < 2; all++) {
                        action(A_FILE_OPEN, FILE_OP_TICK_ALL);
                        render();
                        lv_obj_update_layout(root);
                        if (cut_labels(tick_bar, in) + (tick_words() ? tick_words_cut(in) : 0))
                            variation_fault("CUT", in, "files-ticked", "the bar's words");
                    }
                }
                files_ticks_end();
                parity_at(TRACKS, -1);
                assert(ticks_start(0));
                for (int l = -1; !(v & ~2) && l < WORD_LANGUAGE_COUNT; l++) { /* and the library's */
                    char in[120];
                    word_language = l < 0 ? NULL : &WORD_LANGUAGES[l];
                    snprintf(in, sizeof(in), "%s, tracks' bar in %s", look, l < 0 ? "en" : word_language->code);
                    for (int all = 0; all < 2; all++) {
                        action(A_TICKS, 0);
                        render();
                        lv_obj_update_layout(root);
                        if (cut_labels(tick_bar, in) + (tick_words() ? tick_words_cut(in) : 0))
                            variation_fault("CUT", in, "tracks-ticked", "the bar's words");
                    }
                }
                ticks_end();
                word_language = NULL;
                files_one_ticked();
                action(A_FILE_OPEN, FILE_OP_TICKED_PLAYLIST);
                oasis_update(38);
                assert(modal == PLAYLIST_PICKER && sheet);
                lv_anim_delete(sheet, sheet_y);
                lv_obj_set_y(sheet, sheet_top_now);
                variation_page(capture, look, "sheet-files-picker");
                picker_ticks = false;
                modal = NONE;
                files_ticks_end();
                demo_files_root = was;
            }
            for (int i = 0; oasis_wifi && i < 3; i++) {
                parity_at(HOME, -1);
                wifi_ask_password("Lakeside 5G");
                naming_numbers = i > 0;
                naming_more = i > 1;
                oasis_update(38);
                assert(key_with(i > 1 ? "$" : i ? "1" : "q"));
                variation_page(capture, look, VARIATION_KEYS[i]);
            }
            naming_wifi[0] = 0;
            { /* The Japanese keyboards (D514), a name being typed. */
/* The demo's scan, ended some pages back, is told of when its state is next looked at, a quarter of a second on, and its
 * card lay over the keys in every picture of the first of these pages: that time is let pass, and the card ended. */
#define variation_untold() \
    do { \
        parity_wait(320, 40); \
        if (notice[0]) { \
            notice_at = NOTICE_SEEN; \
            notice_until = lv_tick_get(); \
            oasis_update(38); \
        } \
        assert(!toast && !notice[0]); \
    } while (0)
                static const char *const KANA_PAGES[] = {"kana-romaji", "kana-romaji-katakana", "kana-pad", "kana-pad-katakana"};
                int kept_keyboard = oasis.keyboard;
                Item kept_context = context;
                for (size_t i = 0; i < sizeof(KANA_PAGES) / sizeof(KANA_PAGES[0]); i++) {
                    oasis.keyboard = i < 2 ? KEYBOARD_ROMAJI : KEYBOARD_KANA;
                    parity_at(HOME, -1);
                    context = (Item){ITEM_TRACK, -1}; /* a new, empty playlist: nothing chosen is left for the pages after */
                    action(A_NEW_PLAYLIST, 0);
                    oasis_update(38);
                    if (i % 2)
                        naming_key("Shift");
                    if (i < 2)
                        kana_keys("kana");
                    else {
                        pad_taps(1, 1);
                        pad_taps(4, 1);
                        pad_look(i % 2);
                    }
                    variation_untold();
                    assert(route.page == NAME_PLAYLIST && mode_reads(i % 2 ? "ア" : "あ") && !strcmp(naming_text, i % 2 ? "カナ" : "かな"));
                    variation_page(capture, look, KANA_PAGES[i]);
                    naming_text[0] = 0;
                    action(A_BACK, 0);
                    oasis_update(38);
                }
                for (int k = KEYBOARD_ROMAJI; k <= KEYBOARD_KANA; k++) { /* and Settings' line for the one chosen */
                    kana_chosen_whole(k);
                    variation_untold();
                    variation_page(capture, look, k == KEYBOARD_ROMAJI ? "kana-chosen-romaji" : "kana-chosen-pad");
                }
                oasis.keyboard = kept_keyboard;
                context = kept_context;
#undef variation_untold
            }
            for (size_t i = 0; i < sizeof(PASS_SHEETS) / sizeof(PASS_SHEETS[0]); i++) {
                parity_at(HOME, -1);
                context = (Item){ITEM_TRACK, 0};
                modal = PASS_SHEETS[i].modal;
                render();
                oasis_update(38);
                if (sheet) {
                    lv_anim_delete(sheet, sheet_y);
                    lv_obj_set_y(sheet, sheet_top_now);
                }
                char name[80];
                snprintf(name, sizeof(name), "sheet-%s", PASS_SHEETS[i].name);
                variation_page(capture, look, name);
            }
            modal = NONE;
        }
    }
    settings_less();
    settings_world_end();
    assert(players);
    printf("OASIS_VARIATIONS %s %d pages, %d faults\n", player, variation_pages, variation_faults);
    assert(!variation_faults);
}
