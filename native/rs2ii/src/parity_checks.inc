/* ---- What came by parity with Android on 2026-12-21 (D439 on) ----
 * Each part on every size of screen on the PC; on a player its own size alone, as its check has 270 s for everything.
 * OASIS_PARITY_ONLY runs these and nothing else, for a quick look. Included by ui.c. */
extern Item demo_named_item[2]; /* lib_demo.c: an album and an artist by longer names, for a moment */
extern const char *demo_named_is[2];
extern const char *demo_files_root;
extern int demo_file_plays;
static const struct {
    const char *device, *name;
} PARITY_ON[] = {{"RS2 II", "rs2"}, {"R3 Pro II", "r3p2"}, {"AP80 Pro Max", "ap80"}, {"M1 Plus", "m1plus"}, {"V1", "v1"}};
static int parity_sizes(void) { return getenv("OASIS_TEST_ALL_WORDS") ? (int)(sizeof(PARITY_ON) / sizeof(PARITY_ON[0])) : 1; }
static void parity_at(int page, int id) {
    modal = NONE;
    depth = 1;
    history[0] = (Route){HOME, -1, 0, 0, 0};
    route = (Route){page, id, 0, 0, 0};
    render();
    oasis_update(38);
    lv_obj_update_layout(root);
}
static void parity_wait(int ms, int step) {
    for (int i = 0; i < ms; i += step) {
        lv_tick_inc((uint32_t)step);
        oasis_update(38);
    }
}
/* These words of a page cut short: those that came with parity, on a page whose older ones are cut in places at 240. */
static int cut_of(lv_obj_t *o, const char *const *words, int n, const char *where) {
    int cut = 0;
    for (uint32_t i = 0; o && i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *c = lv_obj_get_child(o, (int32_t)i);
        if (lv_obj_check_type(c, &lv_label_class) && !lv_obj_is_hidden(c)) {
            const char *t = lv_label_get_text(c);
            size_t len = strlen(t);
            for (int k = 0; len > 3 && !strcmp(t + len - 3, "...") && k < n; k++)
                if (!strncmp(t, T(words[k]), len - 3)) {
                    printf("OASIS_CUT %s: %s\n", where, t);
                    cut++;
                }
        }
        cut += cut_of(c, words, n, where);
    }
    return cut;
}
/* The rows on Music settings that came by parity, and what is under them. */
static const char *const PARITY_MUSIC_WORDS[] = {"Next album in order", "Goes on to the next album or folder", "Track opens Now Playing", "When you tap a track in a list", "Show artists as", "List", "Covers",
    "Artist page header", "Cover, name, Play and Shuffle on top", "Albums on artist pages", "Show this choice on artist pages",
    "List, Covers or " FLOW_LABEL ", on the page", FLOW_LABEL, "Play", "Shuffle"};
#define PARITY_MUSIC_COUNT (int)(sizeof(PARITY_MUSIC_WORDS) / sizeof(PARITY_MUSIC_WORDS[0]))
static int bottom_of(lv_obj_t *o) {
    lv_area_t a;
    lv_obj_update_layout(o);
    lv_obj_get_coords(o, &a);
    return a.y2;
}
/* Long names under Sleeves' middle cover (D442): Wrap, two lines for the album and one for the artist, cut in the middle
 * and inside the stage, clear of the slider; Scroll, one line each that goes by once the row is still. */
static void parity_sleeves_names(void (*capture)(const char *)) {
    static const char *const ALBUM_NAME = "Symphony No. 3 in E minor, Op. 42 (1897 version) and other works for a very large orchestra";
    static const char *const ARTIST_NAME = "The Northern Philharmonic Orchestra, Ada Lindqvist and Tomas Berg";
    char file[80];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        int album = lib->at(LIST_ALBUMS, -1, 0);
        demo_named_item[0] = (Item){ITEM_ALBUM, album};
        demo_named_item[1] = (Item){ITEM_ARTIST, library[album].artist};
        demo_named_is[0] = ALBUM_NAME;
        demo_named_is[1] = ARTIST_NAME;
        for (int i = 0; i < 8; i++) {
            oasis.long_names = i & 1 ? NAMES_SCROLL : NAMES_WRAP;
            oasis.flow_slider = i & 2;
            oasis.large_text = oasis.large_controls = i & 4;
            parity_at(COVER_FLOW_PAGE, -1);
            assert(flow.image && flow.name && flow_centre() == 0);
            const char *name = lv_label_get_text(flow.name), *by = lv_label_get_text(flow.by);
            bool two = strchr(name, '\n');
            printf("OASIS_PARITY_SLEEVES %s names=%d slider=%d large=%d cover=%d album=%d artist=%d: %s | %s\n", PARITY_ON[d].name, oasis.long_names,
                   oasis.flow_slider, oasis.large_text, flow.shape.cover, lv_obj_get_height(flow.name), lv_obj_get_height(flow.by), name, by);
            assert(strstr(name, "…") && !strncmp(name, "Sym", 3) && !strcmp(name + strlen(name) - 5, "estra"));
            assert(two == (flow.name_lines == 2) && (two ? oasis.long_names == NAMES_WRAP && flow.shape.cover >= FLOW_LEAST_COVER : oasis.long_names == NAMES_SCROLL || SCREEN_W == 240));
            assert(lv_obj_get_height(flow.name) == (two ? 2 : 1) * lv_font_get_line_height(bold));
            assert(strstr(by, "…") ? !strncmp(by, "The", 3) && !strcmp(by + strlen(by) - 4, "Berg") : !strcmp(by, ARTIST_NAME));
            assert(!strchr(by, '\n') && lv_obj_get_y(flow.by) >= lv_obj_get_y(flow.name) + lv_obj_get_height(flow.name));
            assert(bottom_of(flow.by) < (flow.slider ? bottom_of(flow.slider) - lv_obj_get_height(flow.slider) + 1 : bottom_of(flow.panel)));
            assert(flow.shape.cy + flow.shape.cover / 2 <= lv_obj_get_y(flow.name));
            snprintf(file, sizeof(file), "parity-%s-sleeves-%s%s%s.ppm", PARITY_ON[d].name, i & 1 ? "scroll" : "wrap", i & 2 ? "-slider" : "", i & 4 ? "-large" : "");
            if (two) /* a name going by is wider than its window, which cuts it */
                narrow_overflow(file);
            capture(file);
        }
        oasis.large_text = oasis.large_controls = oasis.flow_slider = false;
        /* Scroll: nothing moves at first, then both, and they rest cut after their passes; the next album has its own. */
        parity_at(COVER_FLOW_PAGE, -1);
        flow_close();
        parity_at(COVER_FLOW_PAGE, -1);
        parity_wait(200, 20);
        assert(flow.runs[0].window && !lv_obj_is_hidden(flow.runs[0].window) && lv_obj_is_hidden(flow.name) && !flow.runs[0].x);
        parity_wait(NAME_PAUSE_MS + 1000, 20);
        assert(flow.runs[0].x > 10 && flow.runs[0].x < 40);
        snprintf(file, sizeof(file), "parity-%s-sleeves-scrolling.ppm", PARITY_ON[d].name);
        capture(file);
        int was = flow.runs[0].x;
        flow_glide(1, 200, 0); /* the row moves: its name is the cut one again */
        parity_wait(40, 20);
        assert(lv_obj_is_hidden(flow.runs[0].window) && !lv_obj_is_hidden(flow.name));
        parity_wait(400, 20);
        assert(flow_centre() == 1 && lv_obj_is_hidden(flow.runs[0].window) && !lv_obj_is_hidden(flow.name) && was); /* a name that fits stays */
        flow_glide(0, 200, 0);
        parity_wait(400, 20);
        assert(!lv_obj_is_hidden(flow.runs[0].window));
        int steps = 0;
        while (steps++ < 4000 && (!lv_obj_is_hidden(flow.runs[0].window) || (flow.runs[1].window && !lv_obj_is_hidden(flow.runs[1].window)))) {
            lv_tick_inc(50);
            oasis_update(38);
        }
        assert(steps < 4000 && !lv_obj_is_hidden(flow.name) && !lv_obj_is_hidden(flow.by));
        parity_wait(3000, 50);
        assert(lv_obj_is_hidden(flow.runs[0].window)); /* at rest: a still screen draws nothing */
        oasis.reduced_motion = true;
        flow_close();
        parity_at(COVER_FLOW_PAGE, -1);
        parity_wait(3000, 50);
        assert(!flow.runs[0].window || lv_obj_is_hidden(flow.runs[0].window));
        oasis.reduced_motion = false;
        demo_named_item[0] = demo_named_item[1] = (Item){ITEM_ALBUM, -1};
    }
    puts("OASIS_PARITY_SLEEVES_NAMES_OK");
}
/* Track opens Now Playing (D443): on, as it always was, a track tapped in a list plays and Now Playing comes, from Files
 * too; off, the page stays and the track plays. Play and a track on Sleeves' card open it either way. */
/* On a player, whose run is timed, one page in PARITY_STEP of a long list. */
#define PARITY_STEP (getenv("OASIS_TEST_ALL_WORDS") ? 1 : 5)
static void parity_track_opens(void (*capture)(const char *)) {
    static const struct {
        int page, id;
    } LISTS[] = {{ALBUM, 2}, {PLAYLIST, 0}, {TRACKS, -1}, {MOST_PLAYED, -1}};
    static Model fresh;
    model_init(&fresh);
    assert(fresh.track_opens);
    prefs_read(&fresh, "version=13\n"); /* settings from before it: as it was */
    assert(fresh.track_opens);
    prefs_read(&fresh, "version=13\ntrack_opens=0\n");
    assert(!fresh.track_opens);
    static char text[PREFS_MAX];
    assert(prefs_write(&fresh, text, sizeof(text)) > 0 && strstr(text, "\ntrack_opens=0\n"));
    const char *kept_root = demo_files_root;
    demo_files_root = "/tmp/oasis-parity-files";
    mkdir(demo_files_root, 0755);
    fclose(fopen("/tmp/oasis-parity-files/01 Song.flac", "w"));
    for (int on = 0; on < 2; on++) {
        oasis.track_opens = on;
        for (size_t i = 0; i < sizeof(LISTS) / sizeof(LISTS[0]); i++) {
            parity_at(LISTS[i].page, LISTS[i].id);
            assert(rows.count > 1);
            int track = row_item(1).id;
            action(A_PLAY, 1);
            oasis_update(38);
            assert(lib->now_track() == track && lib->playing() && route.page == (on ? PLAYER : LISTS[i].page));
        }
        parity_at(TRACKS, -1);
        action(A_ITEM, packed((Item){ITEM_TRACK, 4})); /* as a found track's row, or a pin */
        oasis_update(38);
        assert(lib->now_track() == 4 && route.page == (on ? PLAYER : TRACKS));
        parity_at(ALBUM, 2);
        action(A_PLAY, -1); /* Play */
        oasis_update(38);
        assert(route.page == PLAYER);
        files_place[0] = 0;
        parity_at(FILES, 0);
        int at = -1, plays = demo_file_plays;
        for (int f = 0; f < files_list.count; f++)
            at = !strcmp(files_list.entries[f].name, "01 Song.flac") ? f : at;
        assert(at >= 0);
        action(A_FILE_OPEN, at);
        oasis_update(38);
        assert(demo_file_plays == plays + 1 && route.page == (on ? PLAYER : FILES));
    }
    demo_files_root = kept_root;
    char file[80];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        parity_at(SET_PAGE, SP_NOW_PLAYING);
        lv_obj_t *row = lv_obj_get_parent(find_text(root, "Track opens Now Playing"));
        lv_obj_scroll_to_view_recursive(row, LV_ANIM_OFF);
        oasis_update(38);
        snprintf(file, sizeof(file), "parity-%s-track-opens.ppm", PARITY_ON[d].name);
        narrow_overflow(file);
        capture(file);
        bool was = oasis.track_opens;
        lv_obj_send_event(row, LV_EVENT_SHORT_CLICKED, NULL);
        lv_obj_send_event(row, LV_EVENT_CLICKED, NULL);
        oasis_update(38);
        assert(oasis.track_opens != was);
        oasis.track_opens = true;
    }
    puts("OASIS_PARITY_TRACK_OPENS_OK");
}
/* Album color behind pages (D444): its own switch, off at first; the pages for finding music and no others, down to the
 * theme's own by 70 % of the way. */
static bool parity_washed(void) {
    bool on = lv_obj_get_style_bg_image_src(root, 0) != NULL;
    assert(lv_obj_get_style_bg_opa(body, 0) == (on ? LV_OPA_TRANSP : LV_OPA_COVER));
    return on;
}
static void parity_color_pages(void (*capture)(const char *)) {
    static const struct {
        int page, id;
    } FINDING[] = {{MUSIC, -1},     {ALBUMS, -1},       {ALBUMS, 1},       {ARTISTS, -1},    {ALL_ARTISTS, -1}, {TRACKS, -1},
                   {FAVORITES, -1}, {GENRES, -1},       {GENRE, 0},        {PLAYLISTS, -1},  {PLAYLIST, 0},     {MOST_PLAYED, -1},
                   {HISTORY, -1},   {RECENTLY_ADDED, -1}, {AUDIOBOOKS, -1}, {PODCASTS, -1},  {SHOW, 0},         {BOOK, 0},
                   {SEARCH, -1},    {SEARCH_ALL, 0},    {ALBUM, 2},        {FILES, 0}},
      OTHERS[] = {{HOME, -1}, {SETTINGS, -1}, {SET_DISPLAY, -1}, {QUEUE, -1}, {COVER_FLOW_PAGE, -1}, {SET_PAGE, SP_ALBUMS}, {STATS_PAGE, -1}};
    static Model fresh;
    model_init(&fresh);
    assert(!fresh.color_pages && fresh.album_color);
    prefs_read(&fresh, "version=13\ncolor_pages=1\n");
    assert(fresh.color_pages);
    static char text[PREFS_MAX];
    assert(prefs_write(&fresh, text, sizeof(text)) > 0 && strstr(text, "\ncolor_pages=1\n"));
    assert(lib->play_list(LIST_ALBUM_TRACKS, 2, 0));
    files_place[0] = 0;
    for (int on = 0; on < 2; on++) {
        oasis.color_pages = on;
        oasis.album_color = !on; /* each its own */
        for (size_t i = 0; i < sizeof(FINDING) / sizeof(FINDING[0]); i += PARITY_STEP) {
            parity_at(FINDING[i].page, FINDING[i].id);
            assert(parity_washed() == on);
        }
        for (size_t i = 0; i < sizeof(OTHERS) / sizeof(OTHERS[0]); i += PARITY_STEP) {
            parity_at(OTHERS[i].page, OTHERS[i].id);
            assert(!lv_obj_get_style_bg_image_src(root, 0));
        }
        parity_at(PLAYER, -1);
        assert(parity_washed() == !on);
    }
    oasis.album_color = true;
    oasis.flow_artist = true; /* Sleeves has its own floor there */
    parity_at(ALBUMS, 1);
    assert(!parity_washed());
    oasis.flow_artist = false;
    /* The color comes with the bar at the foot hidden too, and goes with a cover that has none. */
    oasis.bottom_player = false;
    parity_at(GENRES, -1);
    assert(lib->play_list(LIST_ALBUM_TRACKS, 1, 0));
    render();
    oasis_update(38);
    assert(parity_washed() && album_color_known && album_color_of == lib->album_of((Item){ITEM_TRACK, lib->now_track()}));
    oasis.bottom_player = true;
    album_color_known = false;
    album_color_apply();
    assert(!parity_washed());
    char file[80];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int day = 0; day < 2; day++) {
            oasis.theme_auto = false;
            oasis.day = day;
            parity_at(ALBUMS, -1);
            assert(parity_washed());
            const uint16_t *pixels = (const uint16_t *)((const lv_image_dsc_t *)lv_obj_get_style_bg_image_src(root, 0))->data;
            uint16_t foot = pixels[(WASH_H - 1) * WASH_W];
            assert(pixels[0] != foot);
            int at = SCREEN_H * 70 / 100;
            for (int y = at; y < SCREEN_H; y++) /* the theme's own from there: nothing left but its dither */
                assert(pixels[y * WASH_W] == pixels[(WASH_H - 8 + y % 4) * WASH_W]);
            snprintf(file, sizeof(file), "parity-%s-color-pages-%s.ppm", PARITY_ON[d].name, day ? "day" : "dark");
            capture(file);
        }
        parity_at(ARTISTS, -1);
        snprintf(file, sizeof(file), "parity-%s-color-artists.ppm", PARITY_ON[d].name);
        capture(file);
        parity_at(SET_DISPLAY, -1);
        lv_obj_t *row = lv_obj_get_parent(find_text(root, "Album color behind pages"));
        lv_obj_scroll_to_view_recursive(row, LV_ANIM_OFF);
        oasis_update(38);
        snprintf(file, sizeof(file), "parity-%s-color-switch.ppm", PARITY_ON[d].name);
        narrow_overflow(file);
        capture(file);
        lv_obj_send_event(row, LV_EVENT_SHORT_CLICKED, NULL);
        lv_obj_send_event(row, LV_EVENT_CLICKED, NULL);
        assert(!oasis.color_pages);
        oasis.color_pages = true;
    }
    /* A page picked up by Back is drawn with it under the finger too. */
    test_device("RS2 II");
    parity_at(ARTISTS, -1);
    depth = 1;
    history[0] = (Route){MUSIC, -1, 0, 0, 0};
    move_slide(200);
    lv_refr_now(NULL);
    capture("parity-rs2-color-back.ppm");
    clear_slide();
    depth = 0;
    puts("OASIS_PARITY_COLOR_PAGES_OK");
}
/* Sync details (D445): a sync row by row as it copies and as it finishes, then what it did, and nothing yet. */
static const WifiSyncProgress PARITY_COPYING = {.plan_files = 340, .plan_bytes = 10540000000LL, .plan_removing = 2, .written = 11, .replaced = 1,
                                                .bytes = 373000000, .music_bytes = 372000000, .now = "Music/Massive Attack/Mezzanine",
                                                .stage = WIFI_SYNC_COPYING, .checked = 2412, .started = 1766325900, .seconds = 65, .rate = 5720000};
/* One that came by cable or in a card reader (D462), as the session would answer. */
static struct {
    LastSyncOther is;
    bool there, reading, unread;
} parity_other;
/* The page's one "i", opened, says this; closed again. */
static int about_buttons(lv_obj_t *o, lv_obj_t **out, int n, int max);
static bool parity_i_says(const char *what) {
    lv_obj_t *b[4];
    lv_obj_update_layout(root);
    assert(about_buttons(body, b, 0, 4) == 1);
    lv_obj_send_event(b[0], LV_EVENT_SHORT_CLICKED, NULL);
    oasis_update(38);
    bool said = modal == ABOUT_SHEET && find_part(sheet, what);
    action(A_CLOSE, 0);
    oasis_update(38);
    assert(modal == NONE);
    return said;
}
static bool parity_last_sync(LastSyncOther *out, bool *reading, bool *unread) {
    *out = parity_other.is;
    *reading = parity_other.reading;
    *unread = parity_other.unread;
    return parity_other.there;
}
static void parity_sync_details(void (*capture)(const char *)) {
    static const char *const COPYING[] = {"Studio Mac", "The card", "Copying music", "Massive Attack \xc2\xb7 Mezzanine", "3 %", "2412", "12 of 340",
                                          "372 MB of 10.5 GB", "373 MB", "0 of 2", "5.7 MB/s", "About 29 min 37 s"},
                             *const FINISHING[] = {"Finishing, step 1 of 2", "Taking in plays and favorites", "0 %", "340 of 340"},
                             *const LAST[] = {"Studio Mac", "Finished", "31 min 08 s", "The card", "340, 10.6 GB", "2", "57", "3"};
    static const WifiSyncLast last = {.computer = "Studio Mac", .outcome = WIFI_SYNC_DONE, .ended = 1766327768, .seconds = 1868, .tracks = 340, .removed = 2,
                                      .bytes = 10552000000LL, .took = {57, 3, 0}};
    const OasisWifiSyncOps *kept = oasis_wifisync;
    const OasisWifiOps *kept_wifi = oasis_wifi;
    oasis_wifi_demo_reset();
    oasis_wifi = &oasis_wifi_demo;
    oasis_wifi->set_on(true);
    oasis_wifi->join("Home", NULL);
    char said[OASIS_SSID_MAX];
    oasis_wifi->done(said, sizeof(said));
    oasis_wifisync_demo_reset();
    oasis_wifisync = &oasis_wifisync_demo;
    oasis.wifi_sync = true;
    oasis_wifisync_demo_running(true);
    parity_at(WIFI_SYNC_PAGE, 0);
    tap_text("Sync details");
    oasis_update(38);
    finish_test_slide();
    assert(route.page == WIFI_SYNC_DETAILS && find_text(root, "No sync yet on this player"));
    oasis_wifisync_demo_sync("Studio Mac", 12, 340);
    oasis_wifisync_demo_progress(&PARITY_COPYING);
    parity_wait(80, 38); /* a sync begun shows by itself */
    for (size_t i = 0; i < sizeof(COPYING) / sizeof(COPYING[0]); i++)
        assert(find_text(root, COPYING[i]));
    WifiSyncProgress p = PARITY_COPYING;
    p.written = 20;
    oasis_wifisync_demo_progress(&p);
    parity_wait(80, 38);
    assert(find_text(root, "12 of 340")); /* no page drawn again for each file */
    parity_wait(1100, 38);
    assert(find_text(root, "21 of 340"));
    p.written = 340, p.replaced = 0, p.music_bytes = p.plan_bytes, p.stage = WIFI_SYNC_FINISHING;
    oasis_wifisync_demo_progress(&p);
    parity_wait(80, 38); /* Finishing at once: the player is held by it next */
    for (size_t i = 0; i < sizeof(FINISHING) / sizeof(FINISHING[0]); i++)
        assert(find_text(root, FINISHING[i]));
    p.step = 1;
    oasis_wifisync_demo_progress(&p);
    parity_wait(80, 38);
    assert(find_text(root, "Finishing, step 2 of 2") && find_text(root, "50 %"));
    parity_at(WIFI_SYNC_PAGE, 0);
    assert(find_text(root, "Writing what was played here, for the next sync")); /* the sync page's card says it too */
    parity_at(WIFI_SYNC_DETAILS, 0);
    oasis_wifisync_demo_last(&last);
    oasis_wifisync_demo_sync("", 0, -1);
    parity_wait(80, 38);
    for (size_t i = 0; i < sizeof(LAST) / sizeof(LAST[0]); i++)
        assert(find_text(root, LAST[i]));
    assert(find_text(root, "How it was synced") && find_text(root, "Wi-Fi"));
    /* D462: the card's record still read, then newer than that one, then each of its states and ways. */
    static const LastSyncOther CABLE = {.computer = "Desktop PC", .state = LAST_SYNC_FINISHED, .how = LAST_SYNC_CABLE, .ended = 1766413200};
    parity_other = (typeof(parity_other)){.reading = true};
    oasis_last_sync = parity_last_sync;
    parity_wait(80, 38);
    assert(find_text(root, "Reading the card") && !find_text(root, "Studio Mac"));
    parity_other = (typeof(parity_other)){.is = CABLE, .there = true};
    parity_wait(80, 38);
    assert(find_text(root, "Desktop PC") && find_text(root, "Finished") && find_text(root, "Cable") && find_text(root, "When"));
    assert(!find_text(root, "Tracks added") && !find_text(root, "Took") && !find_text(root, "None"));
    parity_at(WIFI_SYNC_PAGE, 0);
    assert(!find_text(root, "Studio Mac") || !strstr(lv_label_get_text(find_text(root, "Studio Mac")), ","));
    parity_other.is = (LastSyncOther){.computer = "Desktop PC", .state = LAST_SYNC_UNFINISHED, .how = LAST_SYNC_READER};
    parity_at(WIFI_SYNC_DETAILS, 0);
    assert(find_text(root, "Not finished") && find_text(root, "Card reader") && !find_text(root, "When"));
    parity_other.is.state = LAST_SYNC_STOPPED, parity_other.is.how = LAST_SYNC_UNKNOWN, parity_other.is.ended = 1766413200;
    parity_at(WIFI_SYNC_DETAILS, 0);
    assert(find_text(root, "Stopped on the computer") && !find_text(root, "How it was synced"));
    /* A record that can't be read after one that could: that comes before what the one before it would say. */
    static const char UNREAD[] = "What a computer last wrote on the card couldn't be read, so there may be a newer sync by cable or in a card reader.";
    parity_other.is.state = LAST_SYNC_UNFINISHED, parity_other.unread = true;
    parity_at(WIFI_SYNC_DETAILS, 0);
    assert(find_text(root, "Not finished") && find_text(root, UNREAD));
    parity_other = (typeof(parity_other)){.unread = true};
    parity_at(WIFI_SYNC_DETAILS, 0);
    assert(find_text(root, UNREAD));
    assert(find_text(root, "Studio Mac") && find_text(root, "340, 10.6 GB")); /* the last one known, and that there may be a newer */
    oasis_wifisync_demo_last(NULL);
    parity_at(WIFI_SYNC_DETAILS, 0);
    assert(find_text(root, "The last sync couldn't be read") && !find_text(root, "No sync yet on this player"));
    /* The player off in a Wi-Fi sync: no counts, and no None for them. */
    static const WifiSyncLast off = {.computer = "Studio Mac", .outcome = WIFI_SYNC_CUT, .ended = 1766327768};
    parity_other = (typeof(parity_other)){0};
    oasis_wifisync_demo_last(&off);
    parity_at(WIFI_SYNC_DETAILS, 0);
    assert(find_text(root, "Not finished") && find_text(root, "Started") && !find_text(root, "None") && !find_text(root, "Took"));
    /* With Wi-Fi sync off, and on a player with no Wi-Fi, whose row is in Settings. */
    oasis.wifi_sync = false;
    parity_other = (typeof(parity_other)){.is = CABLE, .there = true};
    parity_at(WIFI_SYNC_PAGE, 0);
    tap_text("Sync details");
    oasis_update(38);
    finish_test_slide();
    assert(route.page == WIFI_SYNC_DETAILS && find_text(root, "Desktop PC"));
    oasis.wifi_sync = true;
    const bool was_alone = oasis_alone;
    oasis_alone = true;
    oasis_wifisync = NULL;
    oasis_wifi = NULL;
    parity_at(SET_PAGE, SP_USB);
    tap_text("Sync details");
    oasis_update(38);
    finish_test_slide();
    assert(route.page == WIFI_SYNC_DETAILS && find_text(root, "Desktop PC") && find_text(root, "Cable"));
    assert(parity_i_says("This is what the computer wrote on the card as it synced."));
    parity_other = (typeof(parity_other)){0};
    parity_at(WIFI_SYNC_DETAILS, 0);
    assert(find_text(root, "No sync yet on this player"));
    assert(parity_i_says("The last sync from Oasis Core on a Mac or a PC shows here"));
    oasis_alone = was_alone;
    oasis_wifi = &oasis_wifi_demo;
    oasis_wifisync = &oasis_wifisync_demo;
    oasis_wifisync_demo_last(&last);
    char file[80], where[80];
    int cut = 0;
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int l = -1; l < (getenv("OASIS_TEST_ALL_WORDS") ? WORD_LANGUAGE_COUNT : 0); l++) {
            word_language = l < 0 ? NULL : &WORD_LANGUAGES[l];
            for (int state = 0; state < 9; state++) { /* copying, finishing, the last one, and the sync page with its row; then D462's */
                parity_other = (typeof(parity_other)){0};
                if (state >= 4)
                    parity_other.is = CABLE, parity_other.there = state < 7, parity_other.reading = state == 7, parity_other.unread = state == 8;
                if (state == 5)
                    parity_other.is.state = LAST_SYNC_UNFINISHED, parity_other.is.how = LAST_SYNC_READER, parity_other.is.ended = 0;
                if (state == 6)
                    parity_other.is.state = LAST_SYNC_STOPPED;
                oasis_wifisync_demo_sync(state < 2 ? "Studio Mac" : "", 0, state < 2 ? 340 : -1);
                p = PARITY_COPYING;
                p.stage = state ? WIFI_SYNC_FINISHING : WIFI_SYNC_COPYING;
                if (state < 2)
                    oasis_wifisync_demo_progress(&p);
                parity_at(state == 3 ? WIFI_SYNC_PAGE : WIFI_SYNC_DETAILS, 0);
                snprintf(where, sizeof(where), "sync-details %d %s %s", state, PARITY_ON[d].name, l < 0 ? "en" : WORD_LANGUAGES[l].code);
                cut += cut_labels(root, where);
                if (l < 0) {
                    snprintf(file, sizeof(file), "parity-%s-sync-%s.ppm", PARITY_ON[d].name,
                             state == 0   ? "copying"
                             : state == 1 ? "finishing"
                             : state == 2 ? "last"
                             : state == 3 ? "page"
                             : state == 4 ? "cable"
                             : state == 5 ? "unfinished"
                             : state == 6 ? "stopped"
                             : state == 7 ? "reading"
                                          : "unread");
                    capture(file);
                }
            }
        }
    }
    word_language = NULL;
    assert(!cut);
    oasis_last_sync = NULL;
    oasis_wifisync_demo_last(NULL);
    oasis_wifisync = kept;
    oasis_wifi = kept_wifi;
    puts("OASIS_PARITY_SYNC_DETAILS_OK");
}
/* Artists, and albums, as covers side by side (D446): a list at first; the page's own button, Music settings and the
 * columns there; each cover where its line has it, whole, with its words under it, and doing what its row did. */
static void parity_covers(void (*capture)(const char *)) {
    static const char *const LONG_ALBUM = "Symphony No. 3 in E minor, Op. 42 (1897 version) and other works for a very large orchestra";
    static const char *const LONG_ARTIST = "The Northern Philharmonic Orchestra, Ada Lindqvist and Tomas Berg";
    static const struct {
        int page;
        const char *name;
    } PAGES[] = {{ARTISTS, "artists"}, {ALL_ARTISTS, "all-artists"}, {ALBUMS, "albums"}, {RECENTLY_ADDED, "recent"}};
    static Model fresh;
    model_init(&fresh);
    assert(!fresh.artists_covers && !fresh.albums_covers && !fresh.cover_columns);
    prefs_read(&fresh, "version=13\nartists_covers=1\nalbums_covers=1\ncover_columns=3\n");
    assert(fresh.artists_covers && fresh.albums_covers && fresh.cover_columns == 3);
    static char text[PREFS_MAX];
    assert(prefs_write(&fresh, text, sizeof(text)) > 0 && strstr(text, "\nartists_covers=1\n") && strstr(text, "\ncover_columns=3\n"));
    prefs_read(&fresh, "version=13\ncover_columns=9\n");
    assert(fresh.cover_columns == 3);
    char file[80];
    int cut = 0;
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        oasis.artists_covers = oasis.albums_covers = false;
        oasis.cover_columns = 0;
        oasis.long_names = NAMES_WRAP;
        for (size_t p = 0; p < sizeof(PAGES) / sizeof(PAGES[0]); p++) { /* the button in the heading, there and back */
            bool artists = p < 2;
            parity_at(PAGES[p].page, -1);
            assert(rows.on && rows.columns == 1 && rows.pool == POOL && find_text(root, "Covers"));
            int count = rows.count, first = row_item(0).id;
            tap_text("Covers");
            oasis_update(38);
            assert(oasis.artists_covers == artists && oasis.albums_covers == !artists && rows.columns == 2 && rows.count == count && row_item(0).id == first);
            for (oasis.cover_columns = 0; oasis.cover_columns <= 4; oasis.cover_columns += oasis.cover_columns ? 1 : 2)
                for (int large = 0; large < 2; large++) {
                    oasis.large_text = large;
                    parity_at(PAGES[p].page, -1);
                    int across = oasis.cover_columns ? LV_MIN(oasis.cover_columns, SCREEN_W == 240 ? 3 : 4) : 2;
                    assert(rows.columns == across && rows.pool % across == 0 && rows.pool * rows.pitch / across >= SCREEN_H + rows.pitch);
                    lv_area_t a, b, page;
                    lv_obj_get_coords(body, &page);
                    for (int i = 0; i < rows.count; i++) {
                        lv_obj_get_coords(rows.row[i], &a);
                        lv_obj_get_coords(rows.art[i].image, &b);
                        assert(rows.bound[i] == i && a.x1 >= page.x1 && a.x2 <= page.x2 && b.x2 - b.x1 == b.y2 - b.y1 && b.x2 - b.x1 + 1 == rows.tile);
                        assert(rows.art[i].album == lib->album_of(row_item(i)));
                        assert(lv_obj_get_y(rows.sub[i]) + lv_obj_get_height(rows.sub[i]) <= rows.row_h || !lv_label_get_text(rows.sub[i])[0]);
                        assert(lv_obj_get_y(rows.sub[i]) >= lv_obj_get_y(rows.title[i]) + lv_obj_get_height(rows.title[i]));
                        if (i % across) { /* beside the one before it; else under the line before */
                            lv_obj_get_coords(rows.row[i - 1], &b);
                            assert(a.y1 == b.y1 && a.x1 > b.x2);
                        } else if (i) {
                            lv_obj_get_coords(rows.row[i - across], &b);
                            assert(a.x1 == b.x1 && a.y1 > b.y2);
                        }
                    }
                    snprintf(file, sizeof(file), "parity-%s-covers-%s-%d%s.ppm", PARITY_ON[d].name, PAGES[p].name, oasis.cover_columns, large ? "-large" : "");
                    narrow_overflow(file);
                    capture(file);
                    /* The end of the page is the end of its last line. */
                    lv_obj_scroll_to_y(body, LV_COORD_MAX / 2, LV_ANIM_OFF);
                    lv_obj_scroll_to_y(body, lv_obj_get_scroll_y(body) + lv_obj_get_scroll_bottom(body), LV_ANIM_OFF);
                    rows_place();
                    lv_obj_update_layout(root);
                    lv_obj_get_coords(rows.row[(rows.count - 1) % rows.pool], &a);
                    assert(rows.bound[(rows.count - 1) % rows.pool] == rows.count - 1 && a.y2 <= page.y2);
                }
            oasis.large_text = false;
            oasis.cover_columns = 0;
            parity_at(PAGES[p].page, -1);
            lv_obj_send_event(rows.row[1], LV_EVENT_SHORT_CLICKED, NULL); /* the second one along opens */
            oasis_update(38);
            finish_test_slide();
            assert(route.page == (artists ? ALBUMS : ALBUM));
            parity_at(PAGES[p].page, -1);
            Item held = row_item(1);
            lv_obj_send_event(rows.row[1], LV_EVENT_LONG_PRESSED, NULL);
            oasis_update(38);
            assert(modal == CONTEXT && context.type == held.type && context.id == held.id);
            tap_text("Select"); /* ticked, in the cover's corner */
            oasis_update(38);
            assert(ticking() && ticks_has(1) && !ticks_has(0) && rows.columns == 2 && !lv_obj_is_hidden(rows.tick[0]));
            lv_obj_send_event(rows.row[0], LV_EVENT_SHORT_CLICKED, NULL);
            oasis_update(38);
            assert(ticks_has(0) && ticks.ticked == 2);
            snprintf(file, sizeof(file), "parity-%s-covers-%s-ticked.ppm", PARITY_ON[d].name, PAGES[p].name);
            capture(file);
            ticks_end();
            parity_at(PAGES[p].page, -1);
            tap_text("List");
            oasis_update(38);
            assert(rows.columns == 1 && !oasis.artists_covers && !oasis.albums_covers);
        }
        /* Drawn again the other way, the page stays at what was at its top. */
        parity_at(ALBUMS, -1);
        lv_obj_scroll_to_y(body, row_y(2), LV_ANIM_OFF);
        oasis_update(38);
        int top = row_at_y(lv_obj_get_scroll_y(body)), reach = lv_obj_get_scroll_bottom(body);
        tap_text("Covers");
        oasis_update(38);
        lv_obj_update_layout(root);
        assert(row_at_y(lv_obj_get_scroll_y(body)) == top / 2 * 2 || reach <= 0 || lv_obj_get_scroll_bottom(body) <= 0);
        /* Long names: two lines cut in the middle, or one with the one playing going by. */
        int now = lib->now_track(), album = now >= 0 ? lib->album_of((Item){ITEM_TRACK, now}) : 0;
        demo_named_item[0] = (Item){ITEM_ALBUM, album};
        demo_named_item[1] = (Item){ITEM_ARTIST, library[album].artist};
        demo_named_is[0] = LONG_ALBUM;
        demo_named_is[1] = LONG_ARTIST;
        oasis.artists_covers = true;
        for (int scroll = 0; scroll < 2; scroll++)
            for (int p = 0; p < 4; p += 2) {
                oasis.long_names = scroll ? NAMES_SCROLL : NAMES_WRAP;
                name_rested = -1;
                parity_at(PAGES[p].page, -1);
                int slot = -1;
                for (int i = 0; i < rows.count; i++)
                    if (row_item(i).id == demo_named_item[p ? 0 : 1].id)
                        slot = i;
                assert(slot >= 0 && slot < rows.pool);
                const char *name = lv_label_get_text(rows.title[slot]);
                assert(strstr(name, "…") && !strchr(name, '\n') == scroll);
                assert(lv_obj_get_height(rows.title[slot]) == (scroll ? 1 : 2) * lv_font_get_line_height(rows.name_font));
                if (now >= 0)
                    assert((rows.name_slot == slot) == (scroll == 1));
                if (scroll && now >= 0) {
                    parity_wait(NAME_PAUSE_MS + 1000, 20);
                    assert(rows.run.x > 5 && lv_obj_is_hidden(rows.title[slot]));
                }
                snprintf(file, sizeof(file), "parity-%s-covers-%s-%s.ppm", PARITY_ON[d].name, PAGES[p].name, scroll ? "scroll" : "wrap");
                capture(file);
            }
        demo_named_item[0] = demo_named_item[1] = (Item){ITEM_ALBUM, -1};
        oasis.long_names = NAMES_WRAP;
        if (SCREEN_W == 240) { /* Pocket's keys: from one cover to the next, across and then down, each marked alone */
            oasis.keys_select = true;
            parity_at(ALBUMS, -1);
            oasis_key(OASIS_KEY_NEXT);
            lv_obj_update_layout(select_mark);
            assert(select_shown && select_row == 0 && lv_obj_get_width(select_mark) == rows.tile + 8);
            int x = lv_obj_get_x(select_mark), y = lv_obj_get_y(select_mark);
            oasis_key(OASIS_KEY_NEXT);
            lv_obj_update_layout(select_mark);
            assert(select_row == 1 && lv_obj_get_x(select_mark) > x && lv_obj_get_y(select_mark) == y);
            capture("parity-v1-covers-keys.ppm");
            oasis_key(OASIS_KEY_NEXT);
            assert(select_row == 2);
            select_clear();
        }
        /* Music settings: both choices and the columns, their words whole in every language. */
        oasis.artists_covers = oasis.albums_covers = false;
        for (int l = -1; l < (getenv("OASIS_TEST_ALL_WORDS") ? WORD_LANGUAGE_COUNT : 0); l++)
            for (int k = 0; k < 4; k++) {
                word_language = l < 0 ? NULL : &WORD_LANGUAGES[l];
                drop_open = k == 1 ? DROP_ARTISTS_AS : k == 2 ? DROP_ALBUMS_AS : k == 3 ? DROP_COLUMNS : DROP_NONE;
                parity_at(SET_PAGE, k < 2 ? SP_ARTISTS : SP_ALBUMS);
                snprintf(file, sizeof(file), "covers-settings %s %s", PARITY_ON[d].name, l < 0 ? "en" : WORD_LANGUAGES[l].code);
                cut += k < 2 ? cut_of(body, PARITY_MUSIC_WORDS, PARITY_MUSIC_COUNT, file) : cut_labels(body, file);
            }
        word_language = NULL;
        drop_open = DROP_NONE;
        parity_at(SET_PAGE, SP_ALBUMS);
        tap_text("Columns of covers");
        oasis_update(38);
        assert(!find_text(root, "4") == (SCREEN_W == 240));
        snprintf(file, sizeof(file), "parity-%s-covers-settings.ppm", PARITY_ON[d].name);
        capture(file);
        tap_text("3");
        assert(oasis.cover_columns == 3);
        oasis_update(38);
        action(A_DROPDOWN, DROP_ALBUMS_AS); /* the page has the row's name too */
        oasis_update(38);
        tap_text("Covers");
        assert(oasis.albums_covers);
    }
    assert(!cut);
    puts("OASIS_PARITY_COVERS_OK");
}
/* An artist's page (D447): its head, which scrolls away; Play and Shuffle; its albums as a list, covers or Sleeves, by
 * Music settings and, when asked, on the page; the page as it was with the head off. */
static void parity_artist(void (*capture)(const char *)) {
    static Model fresh;
    model_init(&fresh);
    assert(fresh.artist_head && !fresh.artist_covers && !fresh.artist_choice && !fresh.flow_artist);
    prefs_read(&fresh, "version=13\nflow_artist=1\n"); /* from before: who had Sleeves has them, and the head like everyone */
    assert(fresh.flow_artist && fresh.artist_head && !fresh.artist_covers);
    static char text[PREFS_MAX];
    fresh.artist_choice = true;
    assert(prefs_write(&fresh, text, sizeof(text)) > 0 && strstr(text, "\nartist_head=1\n") && strstr(text, "\nartist_choice=1\n") && strstr(text, "\nartist_covers=0\n"));
    char file[80], counts[64];
    int cut = 0, artist = 0, albums = lib->count(LIST_ALBUMS, 0), tracks_n = lib->count(LIST_ARTIST_TRACKS, 0);
    assert(albums > 1 && tracks_n > albums);
    snprintf(counts, sizeof(counts), "%d albums · %d tracks", albums, tracks_n);
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        oasis.flow_artist = oasis.artist_covers = oasis.artist_choice = false;
        oasis.artist_head = true;
        for (int look = 0; look < ARTIST_LOOKS; look++)
            for (int shown = 0; shown < 2; shown++) { /* without the choice on the page, and with it */
                action(A_FLOW_ARTIST, look);
                oasis.artist_choice = shown;
                parity_at(ALBUMS, artist);
                lv_obj_scroll_to_y(body, 0, LV_ANIM_OFF);
                rows_place();
                snprintf(file, sizeof(file), "parity-%s-artist-%s%s.ppm", PARITY_ON[d].name, ARTIST_LOOK_NAMES[look], shown ? "-choice" : "");
                narrow_overflow(file);
                capture(file);
                assert(!find_text(root, "Covers") == !shown);
                if (look == ARTIST_SLEEVES) {
                    lv_area_t panel;
                    assert(flow.image && !rows.on && !find_text(root, "Play"));
                    lv_obj_get_coords(flow.panel, &panel);
                    assert(panel.y1 == HEAD_H + (shown ? 56 : 0) && flow.shape.cover >= FLOW_LEAST_COVER);
                    continue;
                }
                lv_area_t play, shuffle, first;
                lv_obj_get_coords(lv_obj_get_parent(find_text(body, "Play")), &play);
                lv_obj_get_coords(lv_obj_get_parent(find_text(body, "Shuffle")), &shuffle);
                lv_obj_get_coords(rows.row[0], &first);
                assert(find_text(body, counts) && find_text(body, artist_names[artist]));
                assert(play.y2 < shuffle.y1 && shuffle.y2 < first.y1 && play.x1 == shuffle.x1 && play.x2 == shuffle.x2);
                assert(rows.on && rows.count == albums && rows.columns == (look == ARTIST_COVERS ? 2 : 1));
                lv_obj_scroll_to_y(body, rows.top, LV_ANIM_OFF); /* the head scrolls away */
                lv_obj_update_layout(root);
                lv_obj_get_coords(rows.row[0], &first);
                assert(first.y1 == HEAD_H || lv_obj_get_scroll_bottom(body) <= 0);
            }
        /* The choice there does what Music settings' does. */
        action(A_FLOW_ARTIST, ARTIST_LIST);
        oasis.artist_choice = true;
        parity_at(ALBUMS, artist);
        tap_text("Covers");
        oasis_update(38);
        assert(oasis.artist_covers && !oasis.flow_artist && !oasis.albums_covers && rows.columns == 2);
        tap_text(FLOW_LABEL);
        oasis_update(38);
        assert(oasis.flow_artist && !oasis.artist_covers && flow.image);
        tap_text("List");
        oasis_update(38);
        assert(!oasis.flow_artist && rows.on && rows.columns == 1);
        oasis.artist_choice = false;
        /* Play from the first track, in order; Shuffle the same tracks, shuffled. */
        bool shuffled;
        int repeat;
        lib->set_modes(true, REPEAT_OFF);
        parity_at(ALBUMS, artist);
        tap_text("Play");
        lib->modes(&shuffled, &repeat);
        assert(!shuffled && lib->queue_count() == tracks_n && lib->now_track() == lib->at(LIST_ARTIST_TRACKS, artist, 0) && route.page == PLAYER);
        parity_at(ALBUMS, artist);
        tap_text("Shuffle");
        lib->modes(&shuffled, &repeat);
        assert(shuffled && lib->queue_count() == tracks_n && route.page == PLAYER);
        lib->set_modes(false, REPEAT_OFF);
        /* A long name: two lines there, cut in the middle; and Long names' own way for the albums'. */
        demo_named_item[0] = (Item){ITEM_ARTIST, artist};
        demo_named_is[0] = "The Northern Philharmonic Orchestra and Chorus, Ada Lindqvist and Tomas Berg, live";
        parity_at(ALBUMS, artist);
        snprintf(file, sizeof(file), "parity-%s-artist-long.ppm", PARITY_ON[d].name);
        capture(file);
        demo_named_item[0] = (Item){ITEM_ALBUM, -1};
        /* Off: the page as it was, its name in the heading and the albums from the top; the choice above them. */
        oasis.artist_head = false;
        for (int shown = 0; shown < 2; shown++) {
            oasis.artist_choice = shown;
            parity_at(ALBUMS, artist);
            assert(rows.on && !find_text(body, "Shuffle") && find_text(root, artist_names[artist]) && !find_text(body, counts));
            assert(shown ? rows.top > 0 : rows.top == 0);
            snprintf(file, sizeof(file), "parity-%s-artist-before%s.ppm", PARITY_ON[d].name, shown ? "-choice" : "");
            capture(file);
        }
        oasis.artist_head = true;
        oasis.artist_choice = false;
        for (int l = -1; l < (getenv("OASIS_TEST_ALL_WORDS") ? WORD_LANGUAGE_COUNT : 0); l++) {
            word_language = l < 0 ? NULL : &WORD_LANGUAGES[l];
            assert(strcmp(T("Covers"), T(FLOW_LABEL)) && strcmp(T("Covers"), T("List"))); /* three choices, three words */
            for (int k = 0; k < 2; k++) {
                oasis.artist_head = !k;
                drop_open = k ? DROP_ARTIST_ALBUMS : DROP_NONE;
                parity_at(SET_PAGE, SP_ARTISTS);
                snprintf(file, sizeof(file), "artist-settings %s %s", PARITY_ON[d].name, l < 0 ? "en" : WORD_LANGUAGES[l].code);
                cut += cut_of(body, PARITY_MUSIC_WORDS, PARITY_MUSIC_COUNT, file);
            }
            oasis.artist_head = oasis.artist_choice = true;
            drop_open = DROP_NONE;
            parity_at(ALBUMS, artist);
            cut += cut_of(body, PARITY_MUSIC_WORDS, PARITY_MUSIC_COUNT, file);
            oasis.artist_choice = false;
        }
        word_language = NULL;
        parity_at(SET_PAGE, SP_ARTISTS);
        lv_obj_update_layout(root);
        lv_area_t row_at, page_at;
        lv_obj_get_coords(lv_obj_get_parent(find_text(body, "Artist page header")), &row_at);
        lv_obj_get_coords(body, &page_at);
        lv_obj_scroll_to_y(body, lv_obj_get_scroll_y(body) + row_at.y1 - page_at.y1, LV_ANIM_OFF);
        snprintf(file, sizeof(file), "parity-%s-artist-settings.ppm", PARITY_ON[d].name);
        capture(file);
    }
    assert(!cut);
    puts("OASIS_PARITY_ARTIST_OK");
}
/* Hide bars while scrolling (D448): with a finger down a list the heading and the player bar go, the rows staying under it;
 * back as it comes up, and at the top; wholly one way once let go; and put where they are told to stay. */
static int bars_row_on_screen(int position) {
    lv_area_t a;
    lv_obj_update_layout(root);
    lv_obj_get_coords(body, &a);
    return a.y1 - lv_obj_get_scroll_y(body) + row_y(position);
}
static void bars_press(lv_indev_t *input, int y) {
    test_touch.state = LV_INDEV_STATE_RELEASED; /* seen up first: a page drawn again lets go of the finger until it lifts */
    lv_tick_inc(10);
    lv_indev_read(input);
    test_touch = (lv_indev_data_t){.point = {SCREEN_W / 2, y}, .state = LV_INDEV_STATE_PRESSED};
    lv_tick_inc(10);
    lv_indev_read(input);
    oasis_update(38);
}
static void bars_drag(lv_indev_t *input, int to, int step) {
    while (test_touch.point.y != to) {
        int left = to - test_touch.point.y;
        test_touch.point.y += abs(left) < step ? left : left < 0 ? -step : step;
        lv_tick_inc(16);
        lv_indev_read(input);
        oasis_update(38);
    }
}
static void bars_lift(lv_indev_t *input) {
    for (int i = 0; i < 8; i++) { /* held still first, so that nothing runs on */
        lv_tick_inc(16);
        lv_indev_read(input);
    }
    test_touch.state = LV_INDEV_STATE_RELEASED;
    lv_tick_inc(16);
    lv_indev_read(input);
    for (int i = 0; i < 40; i++) {
        lv_tick_inc(16);
        lv_indev_read(input);
        lv_anim_refr_now(); /* what a list runs on by */
        oasis_update(38);
    }
}
static void bars_are_at(bool away, int line) {
    if (bars.fold != (away ? bars_span() : 0))
        printf("OASIS_BARS line %d: %d wide, fold %d of %d, scroll %d of %d, modal %d\n", line, SCREEN_W, bars.fold, bars_span(), (int)lv_obj_get_scroll_y(body),
               (int)(lv_obj_get_scroll_y(body) + lv_obj_get_scroll_bottom(body)), modal);
    lv_area_t a, m;
    lv_obj_update_layout(root);
    lv_obj_get_coords(body, &a);
    assert(bars.fold == (away ? bars_span() : 0) && a.y1 == (away ? bars_status() : HEAD_H));
    assert(a.y2 + 1 == (away ? SCREEN_H : page_foot()));
    if (mini_bar) {
        lv_obj_get_coords(mini_bar, &m);
        assert(m.y1 == (away ? SCREEN_H : MINI_PLAYER_Y));
    }
}
#define bars_are(away) bars_are_at(away, __LINE__)
static void parity_bars(void (*capture)(const char *)) {
    static Model fresh;
    model_init(&fresh);
    assert(!fresh.hide_bars);
    prefs_read(&fresh, "version=13\nhide_bars=1\n");
    assert(fresh.hide_bars);
    static char text[PREFS_MAX];
    assert(prefs_write(&fresh, text, sizeof(text)) > 0 && strstr(text, "\nhide_bars=1\n"));
    oasis.hide_bars = false; /* a player with settings from before: as it was. A new one, or reset: on */
    player_defaults(12);
    player_defaults(13);
    assert(!oasis.hide_bars);
    Model kept = oasis;
    player_defaults(0);
    assert(oasis.hide_bars);
    oasis = kept;
    lv_indev_t *input = lv_indev_create();
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(input, read_test_touch);
    lv_indev_set_mode(input, LV_INDEV_MODE_EVENT);
    lv_indev_set_scroll_limit(input, 16);
    lv_indev_add_event_cb(input, oasis_pointer, LV_EVENT_ALL, NULL);
    char file[80];
    int cut = 0;
    static const char *const WORDS[] = {"Hide bars while scrolling", "In lists of music"};
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        oasis.albums_covers = oasis.artists_covers = false;
        for (int bar = 1; bar >= 0; bar--) {
            oasis.bottom_player = bar;
            oasis.hide_bars = false;
            parity_at(HOME, -1);
            parity_at(TRACKS, -1);
            int middle = SCREEN_H / 2, far = middle + (HEAD_H + 30 - middle) * 9 / 10;
            bars_press(input, middle);
            bars_drag(input, far, 8);
            bars_lift(input);
            bars_are(false); /* off: they stay */
            oasis.hide_bars = true;
            parity_at(HOME, -1);
            parity_at(TRACKS, -1);
            bars_are(false);
            /* Down the list: each step moves the rows as far as the finger, and the bars with it. */
            bars_press(input, middle);
            bars_drag(input, middle - 30, 6); /* the scroll taken up */
            int row = 3, at = bars_row_on_screen(row), finger = test_touch.point.y, folded = bars.fold;
            assert(folded > 0 && folded < bars_span());
            while (bars.fold < bars_span()) {
                bars_drag(input, test_touch.point.y - 5, 5);
                assert(abs(bars_row_on_screen(row) - at - (test_touch.point.y - finger)) <= 1 && bars.fold >= folded);
                folded = bars.fold;
                assert(test_touch.point.y > HEAD_H / 2);
            }
            bars_lift(input);
            bars_are(true);
            assert(find_text(root, "All tracks"));
            if (bar) {
                snprintf(file, sizeof(file), "parity-%s-bars-away.ppm", PARITY_ON[d].name);
                capture(file);
            }
            /* No part of the page without a row: the ones kept reach from its top to its foot. */
            lv_obj_scroll_to_y(body, row_y(20) + rows.pitch - 1, LV_ANIM_OFF);
            oasis_update(38);
            for (int y = 0; y < lv_obj_get_height(body); y += rows.pitch / 2) {
                int want = row_at_y(lv_obj_get_scroll_y(body) + y);
                assert(want >= rows.count || rows.bound[want % rows.pool] == want);
            }
            /* The page drawn again, as when the next track plays: as it was. */
            int where = bars_row_on_screen(20);
            render();
            oasis_update(38);
            bars_are(true);
            assert(bars_row_on_screen(20) == where);
            /* Up a little: part of the way, then wholly out or in as it is let go. */
            bars_press(input, middle);
            bars_drag(input, middle + 20, 5);
            bars_lift(input);
            bars_are(true);
            bars_press(input, middle);
            bars_drag(input, middle + bars_span() * 3 / 4 + 10, 5);
            assert(bars.fold > 0 && !bars_away());
            where = bars_row_on_screen(18);
            bars_lift(input);
            bars_are(false);
            assert(abs(bars_row_on_screen(18) - where) <= 2); /* the rows stay as the heading comes over them */
            /* At the top, whole, whatever took the list there. */
            bars_press(input, middle);
            bars_drag(input, middle - bars_span() - 20, 8);
            bars_lift(input);
            bars_are(true);
            lv_obj_scroll_to_y(body, 0, LV_ANIM_OFF);
            parity_wait(300, 16);
            bars_are(false);
            assert(lv_obj_get_scroll_y(body) == 0);
            /* Another page has them, and Back here too. */
            bars_press(input, middle);
            bars_drag(input, middle - bars_span() - 20, 8);
            bars_lift(input);
            bars_are(true);
            navigate(FAVORITES, -1);
            oasis_update(38);
            assert(!bars.fold);
            action(A_BACK, 0);
            oasis_update(38);
            finish_test_slide();
            assert(route.page == TRACKS && lv_obj_get_scroll_y(body) > 0);
            bars_are(false);
        }
        oasis.bottom_player = true;
        /* Ticking rows, Reduced motion and Pocket's keys: shown, the rows where they were. */
        for (int how = 0; how < 3; how++) {
            if (how == 2 && !POCKET)
                break;
            parity_at(HOME, -1);
            parity_at(TRACKS, -1);
            int middle = SCREEN_H / 2;
            bars_press(input, middle);
            bars_drag(input, middle - bars_span() - 40, 8);
            bars_lift(input);
            bars_are(true);
            int where = bars_row_on_screen(5);
            if (how == 0) {
                lv_obj_send_event(rows.row[5 % rows.pool], LV_EVENT_LONG_PRESSED, NULL);
                oasis_update(38);
                tap_text("Select");
            } else if (how == 1)
                oasis.reduced_motion = true;
            else {
                oasis.keys_select = true;
                oasis_key(OASIS_KEY_NEXT);
            }
            oasis_update(38);
            assert(!bars.fold);
            if (how < 2)
                assert(bars_row_on_screen(5) == where);
            ticks_end();
            select_clear();
            render();
            bars_press(input, middle);
            bars_drag(input, middle - bars_span() - 40, 8);
            bars_lift(input);
            assert(how != 1 || !bars.fold);
            oasis.reduced_motion = oasis.keys_select = false;
        }
        /* A list with little more than the screen holds: nothing to gain, they stay. Home has no such thing. */
        parity_at(ARTISTS, -1);
        bars_press(input, SCREEN_H / 2);
        bars_drag(input, SCREEN_H / 2 - 90, 8);
        bars_lift(input);
        if (rows.count * rows.pitch < SCREEN_H)
            bars_are(false);
        parity_at(HOME, -1);
        assert(!bars.head);
        oasis.albums_covers = true; /* covers, as the tester's */
        parity_at(ALBUMS, -1);
        bars_press(input, SCREEN_H / 2);
        bars_drag(input, SCREEN_H / 2 - bars_span() - 40, 8);
        bars_lift(input);
        bars_are(true);
        snprintf(file, sizeof(file), "parity-%s-bars-covers.ppm", PARITY_ON[d].name);
        capture(file);
        oasis.albums_covers = false;
        for (int l = -1; l < (getenv("OASIS_TEST_ALL_WORDS") ? WORD_LANGUAGE_COUNT : 0); l++) {
            word_language = l < 0 ? NULL : &WORD_LANGUAGES[l];
            parity_at(SET_DISPLAY, -1);
            snprintf(file, sizeof(file), "bars-settings %s %s", PARITY_ON[d].name, l < 0 ? "en" : WORD_LANGUAGES[l].code);
            cut += cut_of(body, WORDS, 2, file);
        }
        word_language = NULL;
        parity_at(SET_DISPLAY, -1);
        assert(oasis.hide_bars);
        tap_text("Hide bars while scrolling");
        assert(!oasis.hide_bars);
    }
    lv_indev_delete(input);
    assert(!cut);
    puts("OASIS_PARITY_BARS_OK");
}
/* Covers keep their shape (D449): in Sleeves alone, the middle album wide and then tall, at each size; its packed cover in
 * the same shape until its own is here; off, and in every other place, the squares. */
extern int lib_demo_wide_album, lib_demo_tall_album;
static uint16_t shape_pixel(int x, int y) { return ((const uint16_t *)flow.pixels)[y * flow.shape.width + x]; }
static void parity_shape(void (*capture)(const char *)) {
    static Model fresh;
    model_init(&fresh);
    assert(!fresh.flow_own_shape && !oasis.flow_own_shape); /* off at first */
    prefs_read(&fresh, "version=13\nflow_own_shape=1\n");
    assert(fresh.flow_own_shape);
    static char text[PREFS_MAX];
    assert(prefs_write(&fresh, text, sizeof(text)) > 0 && strstr(text, "\nflow_own_shape=1\n"));
    static const char *const WORDS[] = {"Covers keep their shape", "Not cut square"};
    int cut = 0;
    char file[80];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int on = 0; on < 2; on++) {
            parity_at(SET_PAGE, SP_SLEEVES);
            if (oasis.flow_own_shape != on)
                tap_text("Covers keep their shape");
            oasis_update(38);
            assert(oasis.flow_own_shape == on);
            parity_at(COVER_FLOW_PAGE, -1);
            lib_demo_wide_album = flow_album_at(2);
            lib_demo_tall_album = flow_album_at(3);
            for (int k = 2; k <= 3; k++)
                for (int late = 0; late < 2; late++) { /* late: from its packed one */
                    lib_demo_flow_late = lib_demo_large_wait = late;
                    flow_slots_release();
                    flow_glide((float)k, 1, 0);
                    parity_wait(400, 16);
                    assert(flow.phase == FLOW_STILL && flow_centre() == k);
                    int side = flow.shape.cover, top = flow.shape.cy - side / 2, foot = top + side, left = flow.shape.cx - side / 2;
                    int x = k == 2 || !on ? left + 1 : left + side / 6 + 2, y = k == 3 || !on ? top + 1 : foot - side * 9 / 16 + 2;
                    assert(shape_pixel(x + side / 8, y + 2) != flow.shape.floor && shape_pixel(x + 1, foot - 4) != flow.shape.floor);
                    if (on && k == 2) /* nothing of it above, right across */
                        for (int at = left; at < left + side; at++)
                            assert(shape_pixel(at, top + side / 4) == flow.shape.floor);
                    if (on && k == 3) /* the ones beside it stand clear of the middle one's place */
                        assert(shape_pixel(left + side / 12, foot - 4) == flow.shape.floor);
                    FlowCover c = {0};
                    assert(flow_get(k, &c, NULL) && (late ? c.packed != NULL : c.pixels != NULL));
                    assert(on ? k == 2 ? c.wide == 1 && fabsf(c.tall - 0.5625f) < 0.01f : c.tall == 1 && fabsf(c.wide - 0.6667f) < 0.01f
                              : c.wide == 1 && c.tall == 1);
                    if (on) {
                        snprintf(file, sizeof(file), "parity-%s-shape-%s%s.ppm", PARITY_ON[d].name, k == 2 ? "wide" : "tall", late ? "-packed" : "");
                        capture(file);
                    }
                }
            lib_demo_flow_late = lib_demo_large_wait = false;
            flow_slots_release();
            flow_glide(1, 1, 0); /* and both turned, at the side */
            parity_wait(400, 16);
            if (on) {
                snprintf(file, sizeof(file), "parity-%s-shape-side.ppm", PARITY_ON[d].name);
                capture(file);
            }
            for (int i = 0; i < flow.slot_count; i++)
                assert(flow.slots[i].ask == (on ? -flow.slots[i].size : flow.slots[i].size));
            const lv_image_dsc_t *square = lib->cover(lib_demo_wide_album, 164);
            lib->cover_release(lib_demo_wide_album, 164);
            assert(square && square->header.w == 164 && square->header.h == 164); /* everywhere else */
        }
        for (int l = -1; l < (getenv("OASIS_TEST_ALL_WORDS") ? WORD_LANGUAGE_COUNT : 0); l++) {
            word_language = l < 0 ? NULL : &WORD_LANGUAGES[l];
            parity_at(SET_PAGE, SP_SLEEVES);
            snprintf(file, sizeof(file), "shape-settings %s %s", PARITY_ON[d].name, l < 0 ? "en" : WORD_LANGUAGES[l].code);
            cut += cut_of(body, WORDS, 2, file);
        }
        word_language = NULL;
        parity_at(SET_PAGE, SP_SLEEVES);
        tap_text("Covers keep their shape");
        assert(!oasis.flow_own_shape);
    }
    lib_demo_wide_album = lib_demo_tall_album = -1;
    assert(!cut);
    puts("OASIS_PARITY_SHAPE_OK");
}
/* Next album in order (D450): off at first, its row after Shuffle albums', and never both on; an album's last track then goes
 * on to the next in the Album order, its first back to the one before, and past the last it stays. */
static void parity_in_order(void (*capture)(const char *)) {
    bool kept_shuffle, fits = true;
    int kept_repeat, kept_order = oasis.album_order, albums = lib->count(LIST_ALBUMS, -1);
    lib->modes(&kept_shuffle, &kept_repeat);
    lib->set_modes(false, kept_repeat);
    assert(!lib->play_setting(PLAY_NEXT_IN_ORDER) && albums > 6);
    char file[80];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        parity_at(SET_PAGE, SP_PLAYING);
        lib->play_setting_set(PLAY_SHUFFLE_ALBUMS, 1);
        render();
        oasis_update(38);
        lv_obj_t *row = lv_obj_get_parent(find_text(root, "Next album in order")), *shuffle = lv_obj_get_parent(find_text(root, "Shuffle albums"));
        assert(lv_obj_get_y(row) > lv_obj_get_y(shuffle) && !find_text(root, "Goes on to the next album or folder") == POCKET); /* the V1's is behind the i */
        lv_obj_scroll_to_view_recursive(row, LV_ANIM_OFF);
        lv_obj_send_event(row, LV_EVENT_SHORT_CLICKED, NULL);
        lv_obj_send_event(row, LV_EVENT_CLICKED, NULL);
        oasis_update(38);
        assert(lib->play_setting(PLAY_NEXT_IN_ORDER) == 1 && !lib->play_setting(PLAY_SHUFFLE_ALBUMS));
        snprintf(file, sizeof(file), "parity-%s-in-order.ppm", PARITY_ON[d].name);
        narrow_overflow(file);
        capture(file);
        action(A_PLAY_SWITCH, PLAY_SHUFFLE_ALBUMS);
        oasis_update(38);
        assert(!lib->play_setting(PLAY_NEXT_IN_ORDER) && lib->play_setting(PLAY_SHUFFLE_ALBUMS) == 1);
        action(A_PLAY_SWITCH, PLAY_SHUFFLE_ALBUMS);
        oasis_update(38);
    }
    lib->play_setting_set(PLAY_NEXT_IN_ORDER, 1);
    for (int way = 0; way < 2; way++) {
        lib->album_order(way ? ORDER_ZA : ORDER_AZ);
        lib->play((Item){ITEM_ALBUM, lib->at(LIST_ALBUMS, -1, 2)}, lib->count(LIST_ALBUM_TRACKS, lib->at(LIST_ALBUMS, -1, 2)) - 1);
        lib->step(1);
        int next = lib->at(LIST_ALBUMS, -1, 3);
        fits = fits && lib->now_track() == lib->at(LIST_ALBUM_TRACKS, next, 0) && lib->queue_current() == 0;
        lib->step(-1);
        int before = lib->at(LIST_ALBUMS, -1, 2);
        fits = fits && lib->now_track() == lib->at(LIST_ALBUM_TRACKS, before, lib->count(LIST_ALBUM_TRACKS, before) - 1);
        int last = lib->at(LIST_ALBUMS, -1, albums - 1), end = lib->count(LIST_ALBUM_TRACKS, last) - 1;
        lib->play((Item){ITEM_ALBUM, last}, end);
        lib->step(1);
        fits = fits && lib->now_track() == lib->at(LIST_ALBUM_TRACKS, last, end);
    }
    assert(fits);
    lib->play_setting_set(PLAY_NEXT_IN_ORDER, 0);
    lib->album_order(kept_order);
    lib->set_modes(kept_shuffle, kept_repeat);
    puts("OASIS_PARITY_IN_ORDER_OK");
}
/* ---- Key lock and the buttons (D474) ----
 * The lock as session.c keeps it, on the presses button_press.h answers: a press, its letting go, and the time a second one
 * may take gone by. What was done, and FN_NONE for nothing. */
static struct {
    DoubleClick twice;
    uint32_t now;
    bool on;
} lock_keys;
static int lock_did(int what) {
    if (what == FN_LOCK_KEYS)
        oasis_lock_notice(lock_keys.on = !lock_keys.on);
    return what;
}
static int lock_press(int button) {
    int what = button_pressed(&lock_keys.twice, &oasis, button, lock_keys.now += 100, lock_keys.on, NULL);
    button_released(&lock_keys.twice, &oasis, button);
    return lock_did(what);
}
static int lock_wait(void) {
    int button, what;
    return button_waited(&lock_keys.twice, &oasis, lock_keys.now += DOUBLE_CLICK_MS, lock_keys.on, &button, &what) ? lock_did(what) : FN_NONE;
}
static void lock_buttons_plain(void) {
    static const int OWN[BTN_COUNT] = {[BTN_PREV] = FN_PREV, [BTN_PLAY] = FN_PLAY_PAUSE, [BTN_NEXT] = FN_NEXT, [BTN_VOL_UP] = FN_VOLUME_UP, [BTN_VOL_DOWN] = FN_VOLUME_DOWN};
    memcpy(oasis.button_action, OWN, sizeof(OWN));
    oasis.fn_action = FN_NOW_PLAYING;
    oasis.fn_held = FN_NONE;
    oasis.double_button = BTN_NONE;
    oasis.double_action = FN_NONE;
    memset(&lock_keys, 0, sizeof(lock_keys));
}
/* The button that has Key lock unlocks too, pressed again; every other does nothing meanwhile. */
static void lock_undone(void (*capture)(const char *)) {
    (void)capture;
    int mine[BTN_COUNT];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        int n = player_buttons(mine);
        for (int k = 0; k < n; k++) {
            int b = mine[k], other = mine[(k + 1) % n], others;
            lock_buttons_plain(); /* on the button by itself */
            others = oasis.button_action[other];
            oasis.button_action[b] = FN_LOCK_KEYS;
            assert(lock_press(other) == others);
            assert(lock_press(b) == FN_LOCK_KEYS && lock_keys.on);
            assert(lock_press(other) == FN_NONE && lock_keys.on);
            assert(lock_press(b) == FN_LOCK_KEYS && !lock_keys.on);
            assert(lock_press(other) == others);

            lock_buttons_plain(); /* on its second press: one press does its own thing, and nothing while they are locked */
            oasis.double_button = b;
            oasis.double_action = FN_LOCK_KEYS;
            assert(lock_press(b) == FN_NONE && lock_wait() == oasis.button_action[b]);
            assert(lock_press(b) == FN_NONE && lock_press(b) == FN_LOCK_KEYS && lock_keys.on);
            assert(lock_wait() == FN_NONE && lock_press(other) == FN_NONE);
            assert(lock_press(b) == FN_NONE && lock_wait() == FN_NONE && lock_keys.on);
            assert(lock_press(b) == FN_NONE && lock_press(b) == FN_LOCK_KEYS && !lock_keys.on);

            lock_buttons_plain(); /* on one press of a button that does something else at the second */
            oasis.button_action[b] = FN_LOCK_KEYS;
            oasis.double_button = b;
            oasis.double_action = FN_SCREENSHOT;
            assert(lock_press(b) == FN_NONE && lock_wait() == FN_LOCK_KEYS && lock_keys.on);
            assert(lock_press(b) == FN_NONE && lock_press(b) == FN_NONE && lock_wait() == FN_NONE && lock_keys.on);
            assert(lock_press(b) == FN_NONE && lock_wait() == FN_LOCK_KEYS && !lock_keys.on);
        }
    }
    puts("OASIS_LOCK_UNDONE_OK");
}
/* The notice as they are locked names something that unlocks them on this player as it is set. */
static void lock_said(void (*capture)(const char *)) {
    static const char *const PULL_DOWN = "Key lock in the pull-down unlocks them";
    char file[80], said[120];
    int mine[BTN_COUNT];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        parity_at(HOME, -1);
        bool fn = oasis_device()->fn_slider;
        int n = player_buttons(mine);
        for (int way = 0; way < 4 + n; way++) {
            lock_buttons_plain();
            snprintf(said, sizeof(said), "%s", PULL_DOWN);
            const char *button = way < 4 ? NULL : T(BUTTON_NAMES[mine[way - 4]]);
            if (way == 1) { /* the Fn slider's own action as it comes, which a player without one has set too */
                oasis.fn_action = FN_LOCK_KEYS;
                if (fn)
                    snprintf(said, sizeof(said), "Slide Fn to unlock them");
            } else if (way == 2) {
                oasis.fn_held = FN_LOCK_KEYS;
                if (fn)
                    snprintf(said, sizeof(said), "Hold Fn to unlock them");
            } else if (way == 3) {
                oasis.double_button = BTN_NEXT;
                oasis.double_action = FN_LOCK_KEYS;
                snprintf(said, sizeof(said), "Press Next twice to unlock them");
            } else if (button) {
                oasis.button_action[mine[way - 4]] = FN_LOCK_KEYS;
                oasis.fn_action = fn ? FN_NOW_PLAYING : FN_LOCK_KEYS;
                snprintf(said, sizeof(said), "Press %s to unlock them", button);
            } else if (!oasis_device()->prev_button) /* a button this player hasn't got says nothing */
                oasis.button_action[BTN_PREV] = FN_LOCK_KEYS;
            oasis_lock_notice(true);
            oasis_update(38);
            printf("OASIS_LOCK_SAID %s %d: %s\n", PARITY_ON[d].name, way, notice_sub);
            assert(find_text(root, "Buttons locked") && !strcmp(notice_sub, said) && find_text(root, said));
            snprintf(file, sizeof(file), "lock-said-%s-%d.ppm", PARITY_ON[d].name, way);
            capture(file);
            oasis_lock_notice(false);
            oasis_update(38);
            assert(find_text(root, "Buttons unlocked") && !notice_sub[0]);
        }
        for (int l = 0; getenv("OASIS_TEST_ALL_WORDS") && l < WORD_LANGUAGE_COUNT; l++) { /* the longest name, in whole */
            word_language = &WORD_LANGUAGES[l];
            for (int k = 0; k < 2 * n; k++) {
                lock_buttons_plain();
                if (k < n)
                    oasis.button_action[mine[k]] = FN_LOCK_KEYS;
                else
                    oasis.double_button = mine[k - n], oasis.double_action = FN_LOCK_KEYS;
                oasis_lock_notice(true);
                render();
                lv_obj_update_layout(root);
                lv_obj_t *words = find_text(root, notice_sub);
                assert(words && strstr(notice_sub, T(BUTTON_NAMES[mine[k % n]])) && !strstr(notice_sub, "Press ") && !cut_labels(toast, "lock-said"));
                assert(lv_obj_get_y(words) + lv_obj_get_height(words) < lv_obj_get_height(toast));
            }
        }
        word_language = NULL;
    }
    lock_buttons_plain();
    notice[0] = 0;
    puts("OASIS_LOCK_SAID_OK");
}
/* ---- Another model's backup (D477) ----
 * The sheet says that this player's volume, gain and filter stay, for one made on another model alone; and with a name of
 * its own, the library in it and SonixOS on the player, in every language, plain and larger, Cancel is within reach. */
static const char *restore_made_on; /* the player each backup in the list was made on */
static int restore_list(OasisBackup *out, int max, bool keep_named) {
    (void)keep_named;
    OasisBackup b = {"Long", "2026-12-21 09:30", BACKUP_MANUAL, true, 99, "", "0.9.0-beta.21", NAMED_LONG};
    snprintf(b.device, sizeof(b.device), "%s", restore_made_on);
    if (max > 0)
        out[0] = b;
    return max > 0;
}
static void restore_said(void (*capture)(const char *)) {
    static const char *const OWN = "This player keeps its own volume, gain and filter.";
    int (*kept_list)(OasisBackup *, int, bool) = oasis_backups_list;
    bool kept_sonixos = oasis_sonixos_there, all = getenv("OASIS_TEST_ALL_WORDS");
    char file[80];
    oasis_backups_list = restore_list;
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        const char *here = oasis_device()->product, *other = strcmp(here, "RS2 II") ? "RS2 II" : "R3 Pro II";
        int least = SCREEN_H;
        for (int l = -1; l < (all ? WORD_LANGUAGE_COUNT : 0); l++)
            for (int i = 0; i < 8; i++) { /* made here or elsewhere, with SonixOS there or not, plain or larger */
                bool elsewhere = i & 1;
                word_language = l < 0 ? NULL : &WORD_LANGUAGES[l];
                restore_made_on = elsewhere ? other : here;
                oasis_sonixos_there = i & 2;
                oasis.large_text = oasis.large_controls = i & 4;
                parity_at(BACKUP_PAGE, -1);
                action(A_BACKUP_OPEN, 0);
                oasis_update(38);
                lv_obj_update_layout(lv_screen_active());
                lv_obj_t *words = find_part(sheet, NAMED_LONG), *first = find_shown(sheet, T("Restore settings and library")),
                         *last = find_shown(sheet, T("Cancel"));
                assert(modal == BACKUP_ASK && words && first && last);
                const char *text = lv_label_get_text(words);
                lv_area_t w, f, c, s;
                lv_obj_get_coords(words, &w);
                lv_obj_get_coords(lv_obj_get_parent(first), &f);
                lv_obj_get_coords(sheet, &s);
                if (!strstr(text, T(OWN)) == elsewhere)
                    printf("OASIS_RESTORE %s %s %d: %s\n", PARITY_ON[d].name, l < 0 ? "en" : WORD_LANGUAGES[l].code, i, text);
                assert(!strstr(text, T(OWN)) == !elsewhere);
                assert(!strstr(text, "SonixOS") == !(elsewhere && oasis_sonixos_there));
                if (f.y1 <= w.y2)
                    printf("OASIS_RESTORE %s %s %d: words to %d, the first button from %d\n", PARITY_ON[d].name, l < 0 ? "en" : WORD_LANGUAGES[l].code, i, (int)w.y2, (int)f.y1);
                assert(on_screen(sheet) && f.y1 > w.y2);
                if (s.y1 < least)
                    least = s.y1;
                if (l < 0 && elsewhere) {
                    snprintf(file, sizeof(file), "restore-%s-%d.ppm", PARITY_ON[d].name, i);
                    capture(file);
                }
                if (lv_obj_is_scrollable(sheet)) /* too tall for the screen: it scrolls (D201) */
                    lv_obj_scroll_to_y(sheet, LV_COORD_MAX, LV_ANIM_OFF);
                lv_obj_update_layout(sheet);
                lv_obj_get_coords(lv_obj_get_parent(last), &c);
                assert(on_screen(lv_obj_get_parent(last)) && c.y2 <= s.y2);
                action(A_CLOSE, 0);
                oasis_update(38);
            }
        printf("OASIS_RESTORE %s highest at %d of %d\n", PARITY_ON[d].name, least, SCREEN_H);
    }
    word_language = NULL;
    oasis.large_text = oasis.large_controls = false;
    oasis_sonixos_there = kept_sonixos;
    oasis_backups_list = kept_list;
    puts("OASIS_RESTORE_OK");
}
/* A genre held (D475): no menu, as its "..." never had one. The track-list menu took it for the playlist of its number, and
 * queued that one's tracks. */
static void genre_held(void (*capture)(const char *)) {
    (void)capture;
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        parity_at(GENRES, -1);
        assert(rows.on && rows.count == 3);
        for (int i = 0; i < rows.count; i++) {
            assert(row_item(rows.bound[i]).type == ITEM_GENRE);
            lv_obj_send_event(rows.row[i], LV_EVENT_LONG_PRESSED, NULL);
            assert(modal == NONE);
            oasis_update(38);
            assert(modal == NONE && !sheet && route.page == GENRES);
        }
        lv_obj_send_event(rows.row[1], LV_EVENT_SHORT_CLICKED, NULL); /* a tap still opens it, and its albums have their menu */
        oasis_update(38);
        assert(route.page == GENRE && route.id == 1 && rows.count > 0);
        lv_obj_send_event(rows.row[0], LV_EVENT_LONG_PRESSED, NULL);
        oasis_update(38);
        assert(modal == CONTEXT && context.type == ITEM_ALBUM && context.id == row_item(0).id);
        modal = NONE;
    }
    puts("OASIS_GENRE_HELD_OK");
}
/* The keyboard's signs (D492): every character a password can have, on 123's two pages, Shift between them; Latin letters
 * for a password and an address whatever the layout; and a password as long as they come. */
static lv_obj_t *key_with(const char *text) {
    for (int k = 0; k < KEY_CHARS; k++)
        if (!lv_obj_has_flag(key_box[k], LV_OBJ_FLAG_HIDDEN) && !strcmp(lv_label_get_text(key_text[k]), text))
            return key_box[k];
    return NULL;
}
static void key_tap(lv_obj_t *key) {
    assert(key);
    lv_obj_send_event(key, LV_EVENT_SHORT_CLICKED, NULL);
}
static void keys_typed(const char *text) { /* on the page that is up */
    for (; *text; text++)
        key_tap(key_with((char[]){*text, 0}));
}
/* What the keys say now, each inside the panel, clear of the next, wide enough, and in a font that has it. */
static int keys_look(bool have[128]) {
    int shown = 0, ends[3] = {0, 0, 0};
    lv_obj_update_layout(naming_keys);
    for (int k = 0; k < KEY_CHARS; k++) {
        if (lv_obj_has_flag(key_box[k], LV_OBJ_FLAG_HIDDEN))
            continue;
        const char *text = lv_label_get_text(key_text[k]);
        int x = lv_obj_get_x(key_box[k]), y = lv_obj_get_y(key_box[k]), w = lv_obj_get_width(key_box[k]), r = y == keys_y[0] ? 0 : y == keys_y[1] ? 1 : 2;
        assert(text[0] && x >= ends[r] && x + w <= KEYBOARD_W);
        ends[r] = x + w;
        lv_font_glyph_dsc_t glyph;
        const unsigned char *u = (const unsigned char *)text; /* one letter, of three bytes at most */
        uint32_t letter = u[0] < 0x80 ? u[0] : u[0] < 0xE0 ? (u[0] & 0x1Fu) << 6 | (u[1] & 0x3Fu) : (u[0] & 0x0Fu) << 12 | (u[1] & 0x3Fu) << 6 | (u[2] & 0x3Fu);
        assert(lv_font_get_glyph_dsc(lv_obj_get_style_text_font(key_text[k], 0), &glyph, letter, 0) && !glyph.is_placeholder);
        if (have && !text[1])
            have[(int)text[0]] = true;
        shown++;
    }
    return shown;
}
static char keys_joined[128];
static void keys_join(const char *ssid, const char *password) {
    (void)ssid;
    snprintf(keys_joined, sizeof(keys_joined), "%s", password ? password : "");
}
static void parity_keys(void (*capture)(const char *)) {
    lv_obj_t *layer;
    char file[80];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        oasis.keyboard = 0;
        parity_at(HOME, -1);
        wifi_ask_password("Lakeside 5G");
        oasis_update(38);
        assert(route.page == NAME_PLAYLIST && naming_wifi[0] && key_with("q"));
        layer = lv_obj_get_parent(layer_text);
        bool have[128] = {false};
        keys_look(have);
        key_tap(shift_key);
        keys_look(have);
        key_tap(shift_key);
        key_tap(layer);
        assert(keys_look(have) == SIGN_CHARS && key_with("1") && !key_with("$"));
        assert(lv_obj_get_style_opa(shift_key, 0) == LV_OPA_COVER); /* there is something behind it */
        snprintf(file, sizeof(file), "parity-%s-keys-signs.ppm", PARITY_ON[d].name);
        capture(file);
        key_tap(shift_key);
        assert(keys_look(have) == SIGN_CHARS && key_with("$") && !key_with("1"));
        assert(lv_color_to_u32(lv_obj_get_style_bg_color(shift_key, 0)) == lv_color_to_u32(lv_color_hex(accent)));
        for (int c = 33; c < 127; c++)
            if (!have[c]) {
                printf("OASIS_KEYS %s: no key for %c\n", PARITY_ON[d].name, c);
                assert(have[c]);
            }
        /* The page stays for more than one of them, and goes back by Shift. */
        keys_typed("$_\\");
        assert(!strcmp(naming_text, "$_\\") && key_with("|"));
        snprintf(file, sizeof(file), "parity-%s-keys-more-signs.ppm", PARITY_ON[d].name);
        capture(file);
        key_tap(shift_key);
        assert(key_with("1") && !key_with("$") && lv_color_to_u32(lv_obj_get_style_bg_color(shift_key, 0)) != lv_color_to_u32(lv_color_hex(accent)));
        keys_typed("7\"");
        key_tap(shift_key);
        key_tap(layer); /* to the letters from the second page: small ones, and 123 starts at its first page again */
        assert(key_with("q") && !key_with("Q"));
        keys_typed("qz");
        key_tap(layer);
        assert(key_with("1"));
        assert(!strcmp(naming_text, "$_\\7\"qz"));
        /* Left on the second page, the keyboard starts with letters where it comes up next. */
        key_tap(shift_key);
        action(A_BACK, 0);
        oasis_update(38);
        action(A_NEW_PLAYLIST, 0);
        oasis_update(38);
        assert(route.page == NAME_PLAYLIST && !naming_wifi[0] && key_with("Q"));
        for (int i = 0; i < 70; i++)
            naming_key("x");
        assert(strlen(naming_text) == 60); /* a name, as before */
        action(A_BACK, 0);
        oasis_update(38);
        /* A passphrase of 63, the most there is; 64 only as the key itself, in hexadecimal. All of it goes to the radio. */
        static OasisWifiOps told;
        const OasisWifiOps *kept_wifi = oasis_wifi;
        char longest[65];
        for (int hex = 0; hex < 2; hex++) {
            told = oasis_wifi_demo;
            told.join = keys_join;
            keys_joined[0] = 0;
            wifi_ask_password("Lakeside 5G");
            oasis_update(38);
            for (int i = 0; i < 70; i++)
                naming_key(hex ? "a" : i % 2 ? "x" : "a");
            memset(longest, 0, sizeof(longest));
            for (int i = 0; i < (hex ? 64 : 63); i++)
                longest[i] = hex || i % 2 == 0 ? 'a' : 'x';
            assert(!strcmp(naming_text, longest) && !strcmp(lv_textarea_get_text(naming_area), longest));
            oasis_wifi = &told;
            naming_key("Done");
            oasis_wifi = kept_wifi;
            assert(!strcmp(keys_joined, longest) && !naming_text[0]);
            oasis_update(38);
        }
        /* Russian letters for a name; Latin ones for a password and for a computer's address, which have no others. */
        oasis.keyboard = 6;
        action(A_NEW_PLAYLIST, 0);
        oasis_update(38);
        assert(key_with("Й") && !key_with("Q"));
        action(A_BACK, 0);
        oasis_update(38);
        wifi_ask_password("Lakeside 5G");
        oasis_update(38);
        assert(key_with("q") && !key_with("й") && keys_look(NULL) == 26);
        keys_typed("latin");
        assert(!strcmp(naming_text, "latin"));
        snprintf(file, sizeof(file), "parity-%s-keys-russian-password.ppm", PARITY_ON[d].name);
        capture(file);
        action(A_BACK, 0);
        oasis_update(38);
        pk_type(1);
        oasis_update(38);
        assert(key_with("1"));
        key_tap(lv_obj_get_parent(layer_text));
        assert(key_with("q") && !key_with("й"));
        action(A_BACK, 0);
        oasis_update(38);
        action(A_SEARCH, 0); /* and Search is the library's, whose names are in any alphabet */
        oasis_update(38);
        assert(key_with("й"));
        action(A_BACK, 0);
        oasis_update(38);
        oasis.keyboard = 0;
    }
    puts("OASIS_KEYS_OK");
}
/* A genre's page (D493): Play and Shuffle over its albums, going away with them; what they play is the tracks of that
 * genre, not every track on those albums. */
static void parity_genre(void (*capture)(const char *)) {
    char file[80];
    int cut = 0;
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int genre = 0; genre < lib->count(LIST_GENRES, -1); genre++) {
            int tracks_n = lib->count(LIST_GENRE_TRACKS, genre), on_albums = 0;
            for (int i = 0; i < lib->count(LIST_GENRE_ALBUMS, genre); i++)
                on_albums += lib->count(LIST_ALBUM_TRACKS, lib->at(LIST_GENRE_ALBUMS, genre, i));
            assert(tracks_n > 1 && tracks_n < on_albums); /* an album with a track of another genre on it */
            parity_at(GENRE, genre);
            assert(rows.on && rows.count == lib->count(LIST_GENRE_ALBUMS, genre) && rows.top > 0 && row_item(0).type == ITEM_ALBUM);
            lv_area_t play, shuffle, first;
            lv_obj_get_coords(lv_obj_get_parent(find_text(body, "Play")), &play);
            lv_obj_get_coords(lv_obj_get_parent(find_text(body, "Shuffle")), &shuffle);
            lv_obj_get_coords(rows.row[0], &first);
            assert(play.y1 >= HEAD_H && play.y1 == shuffle.y1 && play.y2 == shuffle.y2 && play.x2 < shuffle.x1 && shuffle.x2 < SCREEN_W && shuffle.y2 < first.y1);
            if (!genre) {
                snprintf(file, sizeof(file), "parity-%s-genre.ppm", PARITY_ON[d].name);
                narrow_overflow(file);
                capture(file);
            }
            bool shuffled;
            int repeat;
            for (int shuffle_it = 0; shuffle_it < 2; shuffle_it++) {
                lib->set_modes(!shuffle_it, REPEAT_ALL); /* the other way about: each button says which it is, and leaves repeat */
                parity_at(GENRE, genre);
                tap_text(shuffle_it ? "Shuffle" : "Play");
                lib->modes(&shuffled, &repeat);
                assert(shuffled == shuffle_it && repeat == REPEAT_ALL && route.page == PLAYER && lib->queue_count() == tracks_n);
                assert(shuffle_it || lib->now_track() == lib->at(LIST_GENRE_TRACKS, genre, 0));
                for (int q = 0; q < tracks_n; q++) {
                    bool of_it = false;
                    for (int i = 0; i < tracks_n && !of_it; i++)
                        of_it = lib->queue_track(q) == lib->at(LIST_GENRE_TRACKS, genre, i);
                    assert(of_it);
                }
            }
            lib->set_modes(false, REPEAT_OFF);
        }
        for (int l = 0; l < (getenv("OASIS_TEST_ALL_WORDS") ? WORD_LANGUAGE_COUNT : 0); l++) {
            word_language = &WORD_LANGUAGES[l];
            for (int larger = 0; larger < 2; larger++) {
                oasis.large_text = larger;
                parity_at(GENRE, 0);
                snprintf(file, sizeof(file), "genre %s %s%s", PARITY_ON[d].name, WORD_LANGUAGES[l].code, larger ? " larger" : "");
                cut += cut_of(body, PARITY_MUSIC_WORDS, PARITY_MUSIC_COUNT, file);
            }
            oasis.large_text = false;
        }
        word_language = NULL;
        parity_at(GENRE, 99); /* one that has gone: no buttons with nothing to play */
        assert(!find_text(body, "Play") && !find_text(body, "Shuffle") && find_text(body, "No albums in this genre."));
    }
    assert(!cut);
    puts("OASIS_GENRE_OK");
}
#include "settings_checks.inc"
#include "variation_checks.inc"
static const struct {
    const char *name;
    void (*check)(void (*capture)(const char *));
} PARITY_CHECKS[] = {
    {"names", parity_sleeves_names},
    {"tapped", parity_track_opens},
    {"color", parity_color_pages},
    {"sync", parity_sync_details},
    {"covers", parity_covers},
    {"artist", parity_artist},
    {"bars", parity_bars},
    {"shape", parity_shape},
    {"order", parity_in_order},
    {"undone", lock_undone},
    {"said", lock_said},
    {"genre", genre_held},
    {"genres", parity_genre},
    {"keys", parity_keys},
    {"restore", restore_said},
    {"settings", settings_checks},
    {"variations", variation_checks},
};
/* All of them, or with OASIS_PARITY_ONLY the ones it names. */
static void parity_checks(void (*capture)(const char *)) {
    setvbuf(stdout, NULL, _IOLBF, 0); /* a check that stops says how far it came */
    static Model kept, start;
    Route kept_route = route;
    int kept_depth = depth, kept_modal = modal;
    const char *device = oasis_device()->product, *only = getenv("OASIS_PARITY_ONLY");
    kept = oasis;
    bool kept_itself = oasis_by_itself;
    oasis_by_itself = true; /* as a player shows it from its image */
    oasis.reduced_motion = oasis.large_text = oasis.large_controls = false;
    start = oasis;
    for (size_t i = 0; i < sizeof(PARITY_CHECKS) / sizeof(PARITY_CHECKS[0]); i++) {
        if (only && strcmp(only, "1") && !strstr(only, PARITY_CHECKS[i].name))
            continue;
        PARITY_CHECKS[i].check(capture);
        oasis = start;
        test_device(device);
    }
    oasis = kept;
    oasis_by_itself = kept_itself;
    test_device(device);
    route = kept_route;
    depth = kept_depth;
    modal = kept_modal;
    render();
    oasis_update(38);
    puts("OASIS_PARITY_OK");
}
