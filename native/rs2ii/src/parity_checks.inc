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
/* The Japanese keyboards (D514). 日本語 ローマ字: the English letter keys type kana by the engine's table, a letter that
 * waits shows as typed, Shift is katakana and stays lit, あ/A gives Latin letters and says which the keys type, and a
 * password or a computer's address has Latin letters alone. */
static void kana_keys(const char *letters) { /* as the keyboard sends them */
    for (; *letters; letters++)
        naming_key((char[]){*letters, 0});
}
static void kana_none(void) {
    for (int i = 0; typed_text()[0] && i < 200; i++)
        naming_key("Del");
    assert(!typed_text()[0] && !naming_kana.pending[0]);
}
static bool key_accented(lv_obj_t *key) {
    return lv_color_to_u32(lv_obj_get_style_bg_color(key, 0)) == lv_color_to_u32(lv_color_hex(accent));
}
/* Every letter of a label is in its font. */
static bool label_drawn(lv_obj_t *label) {
    const unsigned char *u = (const unsigned char *)lv_label_get_text(label);
    while (*u) {
        int n = u[0] < 0x80 ? 1 : u[0] < 0xE0 ? 2 : 3;
        uint32_t letter = n == 1 ? u[0] : n == 2 ? (u[0] & 0x1Fu) << 6 | (u[1] & 0x3Fu) : (u[0] & 0x0Fu) << 12 | (u[1] & 0x3Fu) << 6 | (u[2] & 0x3Fu);
        lv_font_glyph_dsc_t glyph;
        if (!lv_font_get_glyph_dsc(lv_obj_get_style_text_font(label, 0), &glyph, letter, 0) || glyph.is_placeholder)
            return false;
        u += n;
    }
    return true;
}
static bool mode_reads(const char *what) {
    return mode_key && !lv_obj_has_flag(mode_key, LV_OBJ_FLAG_HIDDEN) && !strcmp(lv_label_get_text(mode_text), what);
}
/* The foot row: 123, あ/A where there is one, the space bar and Done, in the panel and clear of each other. */
static void kana_foot(bool mode) {
    lv_obj_t *row[4] = {lv_obj_get_parent(layer_text), mode ? mode_key : NULL, space_key, done_key};
    int end = 0;
    lv_obj_update_layout(naming_keys);
    assert(mode_key && space_key && done_key && lv_obj_has_flag(mode_key, LV_OBJ_FLAG_HIDDEN) == !mode);
    for (int i = 0; i < 4; i++) {
        if (!row[i])
            continue;
        int x = lv_obj_get_x(row[i]), w = lv_obj_get_width(row[i]);
        assert(x >= end && x + w <= KEYBOARD_W && w >= 28 && lv_obj_get_y(row[i]) == keys_y[3] && lv_obj_get_height(row[i]) == keys_rh);
        end = x + w;
    }
    if (mode)
        assert(label_drawn(mode_text) && lv_obj_get_width(mode_text) <= lv_obj_get_width(mode_key) &&
               lv_obj_get_width(mode_key) == lv_obj_get_width(row[0]));
}
/* Settings, with a Japanese keyboard chosen, says which whole: on one line, or its two words one over the other where a
 * line has not the room for both, and never a character alone on a second line. Left on Settings, the row in sight. */
static void kana_chosen_whole(int layout) {
    static const char *const WHOLE[] = {"日本語 ローマ字", "日本語 かな"}, *const BROKEN[] = {"日本語\nローマ字", "日本語\nかな"};
    oasis.keyboard = layout;
    parity_at(SETTINGS, -1);
    lv_obj_t *one = find_text(root, WHOLE[layout - KEYBOARD_ROMAJI]), *two = find_text(root, BROKEN[layout - KEYBOARD_ROMAJI]);
    assert((one != NULL) != (two != NULL));
    if (one)
        assert(lv_obj_get_height(one) < 2 * lv_font_get_line_height(lv_obj_get_style_text_font(one, 0)));
    else
        assert(lv_obj_get_height(two) < 3 * lv_font_get_line_height(lv_obj_get_style_text_font(two, 0)));
    lv_obj_scroll_to_view_recursive(one ? one : two, LV_ANIM_OFF);
    oasis_update(38);
}
static void parity_kana(void (*capture)(const char *)) {
    char file[80];
    assert(KEYBOARD_LAYOUTS == 9);
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        lv_obj_t *layer;
        /* Both are in Settings, Keyboard, and kept. */
        oasis.keyboard = 0;
        parity_at(KEYBOARD_PAGE, -1);
        assert(find_text(root, "English") && find_text(root, "日本語 ローマ字") && find_text(root, "日本語 かな"));
        snprintf(file, sizeof(file), "parity-%s-kana-keyboards.ppm", PARITY_ON[d].name);
        capture(file);
        for (int l = KEYBOARD_ROMAJI; l <= KEYBOARD_KANA; l++) {
            static Model back;
            char text[PREFS_MAX];
            oasis.keyboard = l;
            model_init(&back);
            assert(prefs_write(&oasis, text, sizeof(text)) > 0);
            prefs_read(&back, text);
            assert(back.keyboard == l);
        }
        oasis.keyboard = KEYBOARD_ROMAJI;
        /* Settings' search by what these keys type (D514), in Japanese: Language, 言語, by its reading, and Keyboard,
         * キーボード, by hiragana with the long mark the - key types. */
        {
            static const char *const FOUND[][3] = {{"gengo", "げんご", "language"}, {"ki-bo-do", "きーぼーど", "keyboard"}};
            const WordLanguage *spoke = word_language;
            for (size_t l = 0; l < sizeof(WORD_LANGUAGES) / sizeof(WORD_LANGUAGES[0]); l++)
                if (!strcmp(WORD_LANGUAGES[l].code, "ja"))
                    word_language = &WORD_LANGUAGES[l];
            for (int f = 0; f < 2; f++) {
                oasis.keyboard = KEYBOARD_ROMAJI;
                parity_at(SETTINGS, -1);
                settings_action(SE_FIND);
                oasis_update(38);
                assert(route.page == SET_FIND && find_typing && mode_reads("あ"));
                kana_keys(FOUND[f][0]);
                assert(!strcmp(find_text_now, FOUND[f][1]));
                parity_wait(400, 40);
                bool there = false;
                for (int i = 0; i < find_n; i++)
                    there = there || !strcmp(find_every[find_places[i]].key, FOUND[f][2]);
                assert(there);
                kana_none();
                action(A_BACK, 0);
                oasis_update(38);
            }
            word_language = spoke;
        }
        /* Settings says which is chosen, whole: on one line, or its two words one over the other where a line has not
         * the room for both, and never a character alone on a second line. */
        for (int l = KEYBOARD_ROMAJI; l <= KEYBOARD_KANA; l++) {
            kana_chosen_whole(l);
            snprintf(file, sizeof(file), "parity-%s-kana-chosen-%d.ppm", PARITY_ON[d].name, l);
            capture(file);
        }
        oasis.keyboard = KEYBOARD_ROMAJI;
        parity_at(HOME, -1);
        action(A_NEW_PLAYLIST, 0);
        oasis_update(38);
        /* A name starts in hiragana, whose keys are the small letters. */
        assert(route.page == NAME_PLAYLIST && key_with("q") && !key_with("Q") && keys_look(NULL) == 26 && mode_reads("あ") && !key_accented(shift_key));
        layer = lv_obj_get_parent(layer_text);
        kana_foot(true);
        kana_keys("ka");
        assert(!strcmp(naming_text, "か") && !strcmp(lv_textarea_get_text(naming_area), "か"));
        kana_none();
        kana_keys("sh"); /* what waits shows as typed */
        assert(!strcmp(naming_text, "sh") && !strcmp(lv_textarea_get_text(naming_area), "sh"));
        kana_keys("i");
        assert(!strcmp(naming_text, "し"));
        kana_none();
        kana_keys("kitte");
        assert(!strcmp(naming_text, "きって"));
        kana_none();
        kana_keys("konnichi");
        assert(!strcmp(naming_text, "こんにち"));
        kana_keys("ha");
        assert(!strcmp(naming_text, "こんにちは"));
        kana_none();
        kana_keys("kyouto");
        assert(!strcmp(naming_text, "きょうと"));
        kana_none();
        kana_keys("n");
        naming_key("Space");
        assert(!strcmp(naming_text, "ん "));
        kana_none();
        /* Delete takes a waiting letter first, then a kana whole. */
        kana_keys("k");
        naming_key("Del");
        assert(!naming_text[0]);
        kana_keys("kak");
        assert(!strcmp(naming_text, "かk"));
        naming_key("Del");
        assert(!strcmp(naming_text, "か"));
        naming_key("Del");
        assert(!naming_text[0]);
        keys_typed("neko"); /* by the keys themselves */
        assert(!strcmp(naming_text, "ねこ"));
        snprintf(file, sizeof(file), "parity-%s-kana-romaji.ppm", PARITY_ON[d].name);
        capture(file);
        kana_none();
        /* Shift is katakana, lit until it is tapped again. */
        key_tap(shift_key);
        assert(key_accented(shift_key) && key_with("K") && !key_with("k") && mode_reads("ア"));
        kana_foot(true);
        keys_typed("KA");
        assert(!strcmp(naming_text, "カ") && key_accented(shift_key) && key_with("K"));
        keys_typed("KA");
        assert(!strcmp(naming_text, "カカ") && key_accented(shift_key));
        snprintf(file, sizeof(file), "parity-%s-kana-romaji-katakana.ppm", PARITY_ON[d].name);
        capture(file);
        key_tap(shift_key);
        assert(!key_accented(shift_key) && key_with("k") && mode_reads("あ"));
        keys_typed("ka");
        assert(!strcmp(naming_text, "カカか"));
        kana_none();
        /* 123: a letter that waits is settled, the foot row is as it was without あ/A, and "-" is the long mark. */
        kana_keys("n");
        key_tap(layer);
        assert(key_with("1") && !strcmp(naming_text, "ん"));
        kana_foot(false);
        keys_typed("-1");
        assert(!strcmp(naming_text, "んー1"));
        key_tap(layer);
        assert(key_with("q") && mode_reads("あ"));
        kana_none();
        /* あ/A: Latin letters, Shift a capital for one of them; a letter that waits is settled first. */
        kana_keys("n");
        key_tap(mode_key);
        assert(mode_reads("A") && !strcmp(naming_text, "ん") && key_with("q") && keys_look(NULL) == 26);
        kana_foot(true);
        keys_typed("ka");
        assert(!strcmp(naming_text, "んka"));
        key_tap(shift_key);
        assert(key_with("K") && mode_reads("A") && key_accented(shift_key));
        keys_typed("K");
        assert(!strcmp(naming_text, "んkaK") && !key_accented(shift_key) && key_with("k"));
        key_tap(layer);
        keys_typed("-");
        assert(!strcmp(naming_text, "んkaK-"));
        key_tap(layer);
        snprintf(file, sizeof(file), "parity-%s-kana-romaji-latin.ppm", PARITY_ON[d].name);
        capture(file);
        key_tap(mode_key);
        assert(mode_reads("あ") && !key_accented(shift_key));
        keys_typed("ka");
        assert(!strcmp(naming_text, "んkaK-か"));
        kana_none();
        /* A name holds 60 bytes, which is 20 kana: no more goes in, and nothing is left waiting that has no room. */
        for (int i = 0; i < 25; i++)
            kana_keys("a");
        assert(strlen(naming_text) == 60 && !naming_kana.pending[0]);
        kana_keys("k");
        naming_key("Space");
        assert(strlen(naming_text) == 60 && !naming_kana.pending[0]);
        naming_key("Del");
        assert(strlen(naming_text) == 57);
        kana_keys("ky");
        assert(strlen(naming_text) == 59);
        kana_keys("a"); /* きゃ is six bytes: as it was */
        assert(strlen(naming_text) == 59 && !strcmp(naming_kana.pending, "ky"));
        naming_key("Del");
        naming_key("Del");
        assert(strlen(naming_text) == 57 && !naming_kana.pending[0]);
        kana_keys("ka");
        assert(strlen(naming_text) == 60 && !strcmp(naming_text + 57, "か"));
        kana_none();
        /* The page's own button settles a lone n as Done does. The demo's playlists are fixed: the page stays. */
        kana_keys("hon");
        assert(!strcmp(naming_text, "ほn"));
        action(A_CREATE_PLAYLIST, 0);
        oasis_update(38);
        assert(route.page == NAME_PLAYLIST && !strcmp(naming_text, "ほん") && !naming_kana.pending[0]);
        action(A_BACK, 0);
        oasis_update(38);
        /* Search: Done settles it and looks for that. */
        search_text[0] = 0;
        action(A_SEARCH, 0);
        oasis_update(38);
        assert(route.page == SEARCH && search_typing && mode_reads("あ") && key_with("q"));
        kana_foot(true);
        kana_keys("hon");
        naming_key("Done");
        assert(!strcmp(search_text, "ほん") && !search_typing && !search_due);
        oasis_update(38);
        /* A letter left waiting in a field that is then emptied, or left for another field, is not taken from the next. */
        action(A_SEARCH_FIELD, 0);
        oasis_update(38);
        kana_keys("k");
        assert(!strcmp(search_text, "ほんk"));
        action(A_SEARCH_CLEAR, 0);
        oasis_update(38);
        kana_keys("a");
        assert(!strcmp(search_text, "あ"));
        kana_keys("k");
        action(A_BACK, 0);
        oasis_update(38);
        action(A_NEW_PLAYLIST, 0);
        oasis_update(38);
        naming_key("Space");
        kana_keys("a");
        assert(!strcmp(naming_text, " あ") && !strcmp(search_text, "あk"));
        action(A_BACK, 0);
        oasis_update(38);
        search_text[0] = 0;
        /* A network's password and a computer's address: Latin letters, and no あ/A. */
        wifi_ask_password("Lakeside 5G");
        oasis_update(38);
        assert(route.page == NAME_PLAYLIST && key_with("q"));
        layer = lv_obj_get_parent(layer_text);
        kana_foot(false);
        keys_typed("ka");
        assert(!strcmp(naming_text, "ka"));
        key_tap(shift_key);
        keys_typed("N");
        assert(!strcmp(naming_text, "kaN") && !key_accented(shift_key) && key_with("n"));
        key_tap(layer);
        keys_typed("-");
        assert(!strcmp(naming_text, "kaN-"));
        kana_foot(false);
        snprintf(file, sizeof(file), "parity-%s-kana-password.ppm", PARITY_ON[d].name);
        capture(file);
        action(A_BACK, 0);
        oasis_update(38);
        naming_wifi[0] = 0;
        pk_type(1);
        oasis_update(38);
        assert(key_with("1"));
        layer = lv_obj_get_parent(layer_text);
        keys_typed("-");
        key_tap(layer);
        kana_foot(false);
        keys_typed("ka");
        assert(!strcmp(naming_text, "-ka"));
        action(A_BACK, 0);
        oasis_update(38);
        naming_shared = 0;
        naming_text[0] = 0;
        oasis.keyboard = 0;
    }
    puts("OASIS_KANA_OK");
}
/* 日本語 かな (D514): twelve keys, each a row of kana. A tap types the row's first and another within a second its next;
 * a slide picks by its direction, shown above the key; ゛゜小 turns the kana before it; Shift is katakana; あ/A gives the
 * letter keys and comes back. */
static bool pad_has(lv_obj_t *key) { return key && !lv_obj_has_flag(key, LV_OBJ_FLAG_HIDDEN); }
static bool pad_shown(void) { return pad_has(pad_key[0]); }
static void pad_taps(int key, int times) {
    char name[16];
    snprintf(name, sizeof(name), "Pad:%d", key);
    for (int i = 0; i < times; i++)
        naming_key(name);
}
static void pad_flick(int key, int dir) {
    char name[16];
    snprintf(name, sizeof(name), "Flick:%d:%d", key, dir);
    naming_key(name);
}
static bool bubble_says(const char *kana) {
    return key_bubble && !lv_obj_has_flag(key_bubble, LV_OBJ_FLAG_HIDDEN) && !strcmp(lv_label_get_text(key_bubble_text), kana);
}
/* The pad as it stands: its twelve keys, the arrow, Shift, あ/A, 123, Delete, the space key and Done, each in the panel
 * and clear of the others, 45 wide and 37 tall at least, its words in a font that has them and no wider than it; Done
 * two rows tall; and no letter key. */
static void pad_look(bool katakana) {
    static const char *const HIRAGANA[9] = {"あ", "か", "さ", "た", "な", "は", "ま", "や", "ら"};
    static const char *const KATAKANA[9] = {"ア", "カ", "サ", "タ", "ナ", "ハ", "マ", "ヤ", "ラ"};
    lv_obj_t *all[KANA_KEY_COUNT + 7];
    int n = 0;
    lv_obj_update_layout(naming_keys);
    assert(pad_shown());
    for (int i = 0; i < KANA_KEY_COUNT; i++) {
        assert(pad_has(pad_key[i]) && lv_label_get_text(pad_text[i])[0] && label_drawn(pad_text[i]));
        assert(lv_obj_get_width(pad_text[i]) <= lv_obj_get_width(pad_key[i]) - 2);
        all[n++] = pad_key[i];
    }
    all[n++] = next_key;
    all[n++] = shift_key;
    all[n++] = mode_key;
    all[n++] = lv_obj_get_parent(layer_text);
    all[n++] = delete_key;
    all[n++] = space_key;
    all[n++] = done_key;
    for (int i = 0; i < n; i++) {
        assert(pad_has(all[i]));
        int x = lv_obj_get_x(all[i]), y = lv_obj_get_y(all[i]), w = lv_obj_get_width(all[i]), h = lv_obj_get_height(all[i]);
        assert(x >= 0 && y >= 0 && x + w <= KEYBOARD_W && y + h <= KEYBOARD_H && w >= 45 && h >= 37);
        for (int j = 0; j < i; j++) {
            int ox = lv_obj_get_x(all[j]), oy = lv_obj_get_y(all[j]), ow = lv_obj_get_width(all[j]), oh = lv_obj_get_height(all[j]);
            assert(x >= ox + ow || ox >= x + w || y >= oy + oh || oy >= y + h);
        }
        lv_obj_t *word = lv_obj_get_child(all[i], 0);
        if (word && lv_obj_check_type(word, &lv_label_class))
            assert(label_drawn(word) && lv_obj_get_width(word) <= w - 2);
    }
    for (int k = 0; k < KEY_CHARS; k++)
        assert(lv_obj_has_flag(key_box[k], LV_OBJ_FLAG_HIDDEN));
    for (int i = 0; i < 9; i++)
        assert(!strcmp(lv_label_get_text(pad_text[i]), (katakana ? KATAKANA : HIRAGANA)[i]));
    assert(!strcmp(lv_label_get_text(pad_text[11]), katakana ? "ワ" : "わ") && !strcmp(lv_label_get_text(pad_text[9]), "、。") &&
           !strcmp(lv_label_get_text(pad_text[KANA_KEY_MARK]), "゛゜小"));
    assert(mode_reads(katakana ? "ア" : "あ") && key_accented(shift_key) == katakana);
    assert(lv_obj_get_height(done_key) == 2 * keys_rh + KEY_GAP && lv_obj_get_height(space_key) == keys_rh);
}
/* A page's keyboard is its own after the page behind, with a keyboard too, is drawn for Back (snapshot_route): a name
 * asked for over Search with its keys up. Each key is where it was, and is laid out again by Shift, 123 and あ/A. */
static void parity_kept(void (*capture)(const char *)) {
    (void)capture;
    static const int LAYOUTS[] = {0, KEYBOARD_ROMAJI, KEYBOARD_KANA};
    bool motion = oasis.reduced_motion;
    int keyboard_was = oasis.keyboard;
    for (int d = 0; d < parity_sizes(); d++)
        for (size_t l = 0; l < sizeof(LAYOUTS) / sizeof(LAYOUTS[0]); l++) {
            test_device(PARITY_ON[d].device);
            oasis.keyboard = LAYOUTS[l];
            oasis.reduced_motion = false;
            parity_at(HOME, -1);
            action(A_SEARCH, 0);
            oasis_update(38);
            assert(route.page == SEARCH && search_typing && naming_keys);
            context = (Item){ITEM_ALBUM, 2};
            action(A_NEW_PLAYLIST, 0);
            oasis_update(38);
            assert(route.page == NAME_PLAYLIST && depth && history[depth - 1].page == SEARCH && search_typing && naming_keys);
            lv_obj_t *keys = naming_keys, *del = delete_key, *boxes[KEY_CHARS], *pads[KANA_KEY_COUNT], *words[KANA_KEY_COUNT];
            memcpy(boxes, key_box, sizeof(boxes));
            memcpy(pads, pad_key, sizeof(pads));
            memcpy(words, pad_text, sizeof(words));
            if (back_preview) {
                lv_draw_buf_destroy(back_preview);
                back_preview = NULL;
            }
            prepare_back_preview(); /* as 120 ms after the page is drawn */
            assert(back_preview && route.page == NAME_PLAYLIST && naming_keys == keys);
            assert(delete_key == del && !memcmp(boxes, key_box, sizeof(boxes)));
            assert(!memcmp(pads, pad_key, sizeof(pads)) && !memcmp(words, pad_text, sizeof(words)));
            naming_key("Shift");
            naming_key("123");
            naming_key("abc");
            if (mode_shown())
                naming_key("Mode"), naming_key("Mode");
            naming_key("Shift");
            oasis_update(38);
            naming_text[0] = 0;
            context = (Item){ITEM_TRACK, -1};
            action(A_BACK, 0);
            oasis_update(38);
            action(A_SEARCH_CLEAR, 0);
            oasis_update(38);
        }
    oasis.reduced_motion = motion;
    oasis.keyboard = keyboard_was;
    puts("OASIS_KEYS_KEPT_OK");
}
static void parity_kanapad(void (*capture)(const char *)) {
    char file[80];
    lv_indev_t *input = lv_indev_create();
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(input, read_test_touch);
    lv_indev_set_mode(input, LV_INDEV_MODE_EVENT);
    lv_indev_set_scroll_limit(input, 16);
    lv_indev_add_event_cb(input, oasis_pointer, LV_EVENT_ALL, NULL);
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        oasis.keyboard = KEYBOARD_KANA;
        oasis.theme_auto = false;
        oasis.day = false;
        parity_at(HOME, -1);
        action(A_NEW_PLAYLIST, 0);
        oasis_update(38);
        assert(route.page == NAME_PLAYLIST);
        lv_obj_t *layer = lv_obj_get_parent(layer_text);
        pad_look(false);
        /* Taps step through a key's row, and round; another key, the arrow or a second's wait ends the letter. */
        pad_taps(0, 3);
        assert(!strcmp(naming_text, "う") && !strcmp(lv_textarea_get_text(naming_area), "う"));
        pad_taps(0, 3);
        assert(!strcmp(naming_text, "あ"));
        kana_none();
        pad_taps(0, 1);
        naming_key("Next");
        pad_taps(0, 1);
        assert(!strcmp(naming_text, "ああ"));
        kana_none();
        pad_taps(0, 1);
        pad_taps(1, 1);
        assert(!strcmp(naming_text, "あか"));
        kana_none();
        pad_taps(0, 1);
        lv_tick_inc(PAD_CYCLE_MS + 100);
        pad_taps(0, 1);
        assert(!strcmp(naming_text, "ああ"));
        kana_none();
        pad_taps(7, 3);
        assert(!strcmp(naming_text, "よ"));
        pad_taps(7, 1);
        assert(!strcmp(naming_text, "や"));
        kana_none();
        pad_taps(5, 2);
        pad_taps(1, 1);
        pad_taps(8, 2);
        assert(!strcmp(naming_text, "ひかり"));
        snprintf(file, sizeof(file), "parity-%s-kana-pad.ppm", PARITY_ON[d].name);
        capture(file);
        kana_none();
        /* A slide picks by its direction: left the second, up the third, right the fourth, down the fifth; や has ゆ up
         * and よ down, わ has を, ん and the long mark, and the last key 。 ? and !. Where a key has none, nothing. */
        static const struct {
            int key, dir;
            const char *kana;
        } SLIDES[] = {{0, 1, "い"}, {0, 2, "う"}, {0, 3, "え"}, {0, 4, "お"}, {8, 4, "ろ"},  {7, 2, "ゆ"}, {7, 4, "よ"}, {7, 1, ""}, {7, 3, ""},
                      {11, 1, "を"}, {11, 2, "ん"}, {11, 3, "ー"}, {11, 4, ""},  {9, 1, "。"}, {9, 2, "?"},  {9, 3, "!"},  {9, 4, ""}};
        for (size_t i = 0; i < sizeof(SLIDES) / sizeof(SLIDES[0]); i++) {
            pad_flick(SLIDES[i].key, SLIDES[i].dir);
            assert(!strcmp(naming_text, SLIDES[i].kana));
            kana_none();
        }
        pad_flick(0, 1); /* and the key begins a letter after it */
        pad_taps(0, 2);
        assert(!strcmp(naming_text, "いい"));
        kana_none();
        /* The last key: four signs, round; never the middle dot, which the players' fonts have not. */
        pad_taps(9, 4);
        assert(!strcmp(naming_text, "!"));
        pad_taps(9, 1);
        assert(!strcmp(naming_text, "、"));
        kana_none();
        /* ゛゜小 turns the kana before it, round, and ends its letter; what has no other form stays. */
        pad_taps(1, 1);
        pad_taps(KANA_KEY_MARK, 1);
        assert(!strcmp(naming_text, "が"));
        pad_taps(1, 1);
        assert(!strcmp(naming_text, "がか"));
        pad_taps(KANA_KEY_MARK, 2);
        assert(!strcmp(naming_text, "がか"));
        kana_none();
        pad_taps(5, 1);
        pad_taps(KANA_KEY_MARK, 2);
        assert(!strcmp(naming_text, "ぱ"));
        kana_none();
        pad_taps(3, 3);
        pad_taps(KANA_KEY_MARK, 1);
        assert(!strcmp(naming_text, "っ"));
        pad_taps(KANA_KEY_MARK, 1);
        assert(!strcmp(naming_text, "づ"));
        kana_none();
        pad_taps(KANA_KEY_MARK, 1);
        assert(!naming_text[0]);
        pad_taps(4, 1);
        pad_taps(KANA_KEY_MARK, 1);
        assert(!strcmp(naming_text, "な"));
        kana_none();
        /* Delete takes a kana whole, and the key begins again. */
        pad_taps(0, 2);
        naming_key("Del");
        assert(!naming_text[0]);
        pad_taps(0, 1);
        assert(!strcmp(naming_text, "あ"));
        kana_none();
        /* Shift is katakana, lit until tapped again; the keys say so. */
        key_tap(shift_key);
        pad_look(true);
        pad_taps(1, 1);
        assert(!strcmp(naming_text, "カ") && key_accented(shift_key));
        pad_taps(KANA_KEY_MARK, 1);
        pad_flick(11, 3);
        assert(!strcmp(naming_text, "ガー") && key_accented(shift_key));
        snprintf(file, sizeof(file), "parity-%s-kana-pad-katakana.ppm", PARITY_ON[d].name);
        capture(file);
        key_tap(shift_key);
        pad_look(false);
        pad_taps(1, 1);
        assert(!strcmp(naming_text, "ガーか"));
        kana_none();
        /* あ/A: the letter keys, in Latin letters, and the pad again. A Latin letter has no other form. */
        key_tap(mode_key);
        assert(!pad_shown() && !pad_has(next_key) && keys_look(NULL) == 26 && mode_reads("A") && key_with("q"));
        kana_foot(true);
        keys_typed("ka");
        pad_taps(0, 1); /* no pad, no kana */
        assert(!strcmp(naming_text, "ka"));
        snprintf(file, sizeof(file), "parity-%s-kana-pad-latin.ppm", PARITY_ON[d].name);
        capture(file);
        key_tap(mode_key);
        pad_look(false);
        pad_taps(KANA_KEY_MARK, 1);
        assert(!strcmp(naming_text, "ka"));
        pad_taps(1, 1);
        assert(!strcmp(naming_text, "kaか"));
        kana_none();
        /* 123: the signs as on every layout, their "-" the long mark; and the pad again. */
        key_tap(layer);
        assert(!pad_shown() && !pad_has(next_key) && key_with("1"));
        kana_foot(false);
        keys_typed("-");
        assert(!strcmp(naming_text, "ー"));
        key_tap(layer);
        pad_look(false);
        kana_none();
        /* A name holds 20 kana. No more goes in; the last can still be stepped. */
        for (int i = 0; i < 20; i++)
            pad_taps(i % 2, 1);
        assert(strlen(naming_text) == 60 && !strcmp(naming_text + 57, "か"));
        pad_taps(1, 1);
        assert(strlen(naming_text) == 60 && !strcmp(naming_text + 57, "き"));
        naming_key("Next");
        pad_taps(2, 1);
        pad_flick(2, 1);
        assert(strlen(naming_text) == 60 && !strcmp(naming_text + 57, "き"));
        kana_none();
        /* A finger. A tap types the key's first, shown above the key while it is down. Moved left past two fifths of
         * the key and lifted, the second, once, wherever it is lifted; and no Back begins. */
        lv_area_t on;
        lv_obj_get_coords(pad_key[0], &on);
        int x = (on.x1 + on.x2) / 2, y = (on.y1 + on.y2) / 2, depth_was = depth;
        finger(input, x, y, false, 20);
        finger(input, x, y, true, 20);
        assert(bubble_says("あ") && !naming_text[0]);
        finger(input, x, y, false, 20);
        assert(!strcmp(naming_text, "あ") && !bubble_says("あ"));
        kana_none();
        finger(input, x, y, true, 20);
        finger(input, x - 12, y, true, 20);
        finger(input, x - 30, y, true, 20);
        assert(bubble_says("い") && !naming_text[0] && !lv_indev_get_scroll_obj(input));
        finger(input, x - 30, y, false, 20);
        assert(!strcmp(naming_text, "い") && route.page == NAME_PLAYLIST && depth == depth_was && !edge_claimed && !slide_layer && !swipe_on());
        assert(!key_bubble || lv_obj_has_flag(key_bubble, LV_OBJ_FLAG_HIDDEN));
        kana_none();
        finger(input, x, y, true, 20); /* up, and far off the keyboard */
        finger(input, x, y - 40, true, 20);
        assert(!lv_indev_get_scroll_obj(input));
        finger(input, x + 4, 60, true, 20);
        assert(!lv_indev_get_scroll_obj(input));
        finger(input, x + 4, 60, false, 20);
        assert(!strcmp(naming_text, "う") && route.page == NAME_PLAYLIST && depth == depth_was);
        kana_none();
        lv_obj_get_coords(pad_key[7], &on); /* や has nothing to its left */
        x = (on.x1 + on.x2) / 2, y = (on.y1 + on.y2) / 2;
        finger(input, x, y, true, 20);
        finger(input, x - 30, y, true, 20);
        assert(bubble_says(""));
        finger(input, x - 30, y, false, 20);
        assert(!naming_text[0]);
        finger(input, x, y, true, 20);
        finger(input, x + 3, y + 30, true, 20);
        finger(input, x + 3, y + 30, false, 20);
        assert(!strcmp(naming_text, "よ"));
        kana_none();
        action(A_BACK, 0);
        oasis_update(38);
        /* Search, by day: what is typed is looked for, and a field emptied under a letter leaves the next tap a new one. */
        oasis.day = true;
        search_text[0] = 0;
        action(A_SEARCH, 0);
        oasis_update(38);
        assert(route.page == SEARCH && search_typing);
        pad_look(false);
        pad_taps(5, 2);
        pad_taps(1, 1);
        pad_taps(8, 2);
        assert(!strcmp(search_text, "ひかり"));
        oasis_update(38);
        snprintf(file, sizeof(file), "parity-%s-kana-pad-day.ppm", PARITY_ON[d].name);
        capture(file);
        { /* A slide up on a key, with results on the page behind: its kana, and nothing scrolls or goes back. */
            lv_area_t at;
            int depth_now = depth, results_y = lv_obj_get_scroll_y(body);
            lv_obj_get_coords(pad_key[1], &at);
            finger(input, (at.x1 + at.x2) / 2, (at.y1 + at.y2) / 2, false, 20);
            finger(input, (at.x1 + at.x2) / 2, (at.y1 + at.y2) / 2, true, 20);
            finger(input, (at.x1 + at.x2) / 2, (at.y1 + at.y2) / 2 - 20, true, 20);
            finger(input, (at.x1 + at.x2) / 2, (at.y1 + at.y2) / 2 - 60, true, 20);
            assert(bubble_says("く") && !lv_indev_get_scroll_obj(input));
            finger(input, (at.x1 + at.x2) / 2, (at.y1 + at.y2) / 2 - 60, false, 20);
            assert(!strcmp(search_text, "ひかりく") && route.page == SEARCH && search_typing && depth == depth_now);
            assert(!edge_claimed && !slide_layer && !swipe_on() && lv_obj_get_scroll_y(body) == results_y);
            naming_key("Del");
            assert(!strcmp(search_text, "ひかり"));
        }
        pad_taps(0, 1);
        assert(!strcmp(search_text, "ひかりあ"));
        action(A_SEARCH_CLEAR, 0);
        oasis_update(38);
        pad_taps(0, 1);
        assert(!strcmp(search_text, "あ"));
        naming_key("Done");
        assert(!search_typing && !strcmp(search_text, "あ"));
        oasis_update(38);
        action(A_BACK, 0);
        oasis_update(38);
        search_text[0] = 0;
        oasis.day = false;
        /* A network's password: the letter keys alone. */
        wifi_ask_password("Lakeside 5G");
        oasis_update(38);
        assert(route.page == NAME_PLAYLIST && !pad_shown() && !pad_has(next_key) && key_with("q") && keys_look(NULL) == 26);
        kana_foot(false);
        keys_typed("ka");
        pad_taps(0, 1);
        assert(!strcmp(naming_text, "ka"));
        action(A_BACK, 0);
        oasis_update(38);
        naming_wifi[0] = 0;
        naming_text[0] = 0;
        /* And another layout has no pad. */
        oasis.keyboard = 0;
        action(A_NEW_PLAYLIST, 0);
        oasis_update(38);
        assert(route.page == NAME_PLAYLIST && !pad_shown() && !pad_has(next_key) && key_with("Q"));
        kana_foot(false);
        pad_taps(0, 1);
        assert(!naming_text[0]);
        action(A_BACK, 0);
        oasis_update(38);
    }
    lv_indev_delete(input);
    /* Japanese chosen as the language brings this keyboard, as German brings its own; it can still be changed. */
    int ja = -1, de = -1;
    for (int l = 0; l < WORD_LANGUAGE_COUNT; l++) {
        if (!strcmp(WORD_LANGUAGES[l].code, "ja"))
            ja = l;
        if (!strcmp(WORD_LANGUAGES[l].code, "de"))
            de = l;
    }
    assert(ja >= 0 && de >= 0);
    oasis.keyboard = 0;
    action(A_LANGUAGE_SET, ja);
    assert(oasis.keyboard == KEYBOARD_KANA);
    action(A_LANGUAGE_SET, de);
    assert(oasis.keyboard == 1);
    action(A_LANGUAGE_SET, -1);
    assert(oasis.keyboard == 0 && !oasis.language[0]);
    oasis_update(38);
    puts("OASIS_KANAPAD_OK");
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
/* The label with these words somewhere in it. */
static lv_obj_t *label_saying(lv_obj_t *o, const char *words) {
    if (lv_obj_check_type(o, &lv_label_class) && !lv_obj_is_hidden(o) && strstr(lv_label_get_text(o), words))
        return o;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *l = label_saying(lv_obj_get_child(o, (int32_t)i), words);
        if (l)
            return l;
    }
    return NULL;
}
static int count_unsaid(const char *want, const char *where) {
    lv_obj_t *l = label_saying(body, want);
    if (l && text_width(want, lv_obj_get_style_text_font(l, 0)) <= lv_obj_get_width(l))
        return 0;
    printf("OASIS_COUNT %s: %s \"%s\"\n", where, l ? "cut" : "not there", want);
    return 1;
}
/* D500: the counts under an artist's, a playlist's and an album's name, which come from the library, in the reader's language
 * and as soon as it is chosen, for one, for a few and for many. Czech, Polish and Russian have a third form from five
 * on, so theirs name what is counted and then the number, which reads right with any. */
static void parity_counts(void (*capture)(const char *)) {
    static const struct {
        const char *code, *albums[ARTIST_COUNT], *songs[2], *tracks; /* 1, 5 and 1204 albums; lists of 1 and 5; an album of 6 */
    } SAID[] = {
        {"", {"1 album", "5 albums", "1,204 albums"}, {"1 track", "5 tracks"}, "6 tracks"},
        {"zh", {"1 张专辑", "5 张专辑", "1,204 张专辑"}, {"1 首", "5 首"}, "6 首"},
        {"cs", {"1 album", "Alba: 5", "Alba: 1\xC2\xA0" "204"}, {"Skladby: 1", "Skladby: 5"}, "Skladby: 6"},
        {"de", {"1 Album", "5 Alben", "1.204 Alben"}, {"1 Titel", "5 Titel"}, "6 Titel"},
        {"es", {"1 álbum", "5 álbumes", "1204 álbumes"}, {"1 pista", "5 pistas"}, "6 pistas"},
        {"fr", {"1 album", "5 albums", "1\xC2\xA0" "204 albums"}, {"1 titre", "5 titres"}, "6 titres"},
        {"it", {"1 album", "5 album", "1.204 album"}, {"1 brano", "5 brani"}, "6 brani"},
        {"ja", {"1 アルバム", "5 アルバム", "1,204 アルバム"}, {"1 曲", "5 曲"}, "6 曲"},
        {"nl", {"1 album", "5 albums", "1.204 albums"}, {"1 nummer", "5 nummers"}, "6 nummers"},
        {"pl", {"1 album", "Albumy: 5", "Albumy: 1204"}, {"Utwory: 1", "Utwory: 5"}, "Utwory: 6"},
        {"pt", {"1 álbum", "5 álbuns", "1.204 álbuns"}, {"1 faixa", "5 faixas"}, "6 faixas"},
        {"ru", {"1 альбом", "Альбомов: 5", "Альбомов: 1\xC2\xA0" "204"}, {"Треков: 1", "Треков: 5"}, "Треков: 6"},
    };
    static const char *const PAGE[] = {"artists", "playlists", "album"};
    int unsaid = 0;
    char file[80];
    lib_demo_artist_albums[0] = 1, lib_demo_artist_albums[1] = 5, lib_demo_artist_albums[2] = 1204;
    oasis.artist_counts = oasis.detailed = true;
    oasis.playlists[lib->at(LIST_PLAYLISTS, -1, 0)].count = 1;
    oasis.playlists[lib->at(LIST_PLAYLISTS, -1, 1)].count = 5;
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int v = 0; v < (parity_sizes() > 1 ? 8 : 1); v++) {
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (size_t i = 0; i < sizeof(SAID) / sizeof(SAID[0]); i++) {
                if (parity_sizes() == 1 && i && strcmp(SAID[i].code, "zh") && strcmp(SAID[i].code, "ru"))
                    continue; /* on a player, whose check has its time to keep to, three of them */
                int chosen = -1;
                for (int l = 0; l < WORD_LANGUAGE_COUNT; l++)
                    if (!strcmp(WORD_LANGUAGES[l].code, SAID[i].code))
                        chosen = l;
                assert(chosen >= 0 || !i);
                for (int page = 0; page < 3; page++) {
                    words_use(i ? "" : "de"); /* open in another language, and this one chosen over it */
                    parity_at(page == 0 ? ARTISTS : page == 1 ? PLAYLISTS : ALBUM, page == 2 ? 0 : -1);
                    action(A_LANGUAGE_SET, chosen);
                    oasis_update(38);
                    lv_obj_update_layout(root);
                    snprintf(file, sizeof(file), "%s %s %s variation %d", PAGE[page], PARITY_ON[d].name, i ? SAID[i].code : "en", v);
                    for (int k = 0; page == 0 && k < ARTIST_COUNT; k++)
                        unsaid += count_unsaid(SAID[i].albums[k], file);
                    for (int k = 0; page == 1 && k < 2; k++)
                        unsaid += count_unsaid(SAID[i].songs[k], file);
                    if (page == 2)
                        unsaid += count_unsaid(SAID[i].tracks, file);
                    if (!v || v == 3) { /* as it comes, and at its largest */
                        snprintf(file, sizeof(file), "parity-%s-counts-%s-%s%s.ppm", PARITY_ON[d].name, PAGE[page], i ? SAID[i].code : "en", v ? "-larger" : "");
                        capture(file);
                    }
                }
            }
        }
        oasis.large_controls = oasis.large_text = oasis.immersive = false;
    }
    for (int k = 0; k < ARTIST_COUNT; k++)
        lib_demo_artist_albums[k] = 0;
    words_use("");
    assert(!unsaid);
    puts("OASIS_ITEM_COUNTS_OK");
}
/* D501: what the library says of a playlist once it has added to it, saved it or read it in: in the reader's language, on
 * a card that holds all of it and is all on the screen, with a short name, with a long one, and with one its bytes ran
 * out in the middle of a character of. */
static void parity_list_news(void (*capture)(const char *)) {
    static const struct {
        const char *given, *said;
    } NAMES[] = {{"Night Drive", "Night Drive"},
                 {"Long Evenings by the Fire, Winter 2026 and Spring After", "Long Evenings by the Fire, Winter 2026 and Spring After"},
                 {"A夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜", "A夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜夜"}};
    static const struct {
        int what, count, other;
        const char *en, *de, *ru, *zh; /* the figures as each writes them, and the name's place */
    } NEWS[] = {
        {LIST_NEWS_ADDED, 1, 0, "Added 1 track to %s", "1 Titel zu %s hinzugefügt", "1 трек добавлен в плейлист %s", "已将 1 首添加到 %s"},
        {LIST_NEWS_ADDED, 5, 0, "Added 5 tracks to %s", "5 Titel zu %s hinzugefügt", "Добавлено треков: 5, плейлист %s", "已将 5 首添加到 %s"},
        {LIST_NEWS_ADDED, 1204, 0, "Added 1,204 tracks to %s", "1.204 Titel zu %s hinzugefügt",
         "Добавлено треков: 1\xC2\xA0" "204, плейлист %s", "已将 1,204 首添加到 %s"},
        {LIST_NEWS_ADDED, 0, 0, "Already in %s", "Schon in %s", "Уже в плейлисте %s", "已在 %s 中"},
        {LIST_NEWS_LOOKED, 5, 1, "Playlists from the card: 5 read in, 1 removed", "Playlists von der Karte: 5 eingelesen, 1 entfernt",
         "Плейлисты с карты: прочитано 5, удалено 1", "存储卡中的播放列表：读入 5 个，移除 1 个"},
        {LIST_NEWS_SAVED, 1, 0, "1 playlist saved to the Playlist folder", "1 Playlist im Ordner Playlist gespeichert",
         "1 плейлист сохранён в папку Playlist", "已将 1 个播放列表保存到 Playlist 文件夹"},
        {LIST_NEWS_SAVED, 5, 0, "5 playlists saved to the Playlist folder", "5 Playlists im Ordner Playlist gespeichert",
         "Сохранено плейлистов в папку Playlist: 5", "已将 5 个播放列表保存到 Playlist 文件夹"},
        {LIST_NEWS_FOUND, 18, 1204, "%s: 18 of 1,204 tracks found", "%s: 18 von 1.204 Titeln gefunden",
         "%s: найдено треков 18 из 1\xC2\xA0" "204", "%s：找到 18 / 1,204 首"},
        {LIST_NEWS_UNREAD, 0, 0, "That playlist couldn't be read", "Diese Playlist ist nicht lesbar",
         "Не удалось прочитать этот плейлист", "无法读取该播放列表"},
    };
    const int kinds = (int)(sizeof(NEWS) / sizeof(NEWS[0]));
    int faults = 0;
    char file[96], want[240], english[240];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int v = 0; v < (parity_sizes() > 1 ? 8 : 1); v++) {
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (int l = -1; l < WORD_LANGUAGE_COUNT; l++) {
                const char *code = l < 0 ? "en" : WORD_LANGUAGES[l].code;
                if (parity_sizes() == 1 && l >= 0 && strcmp(code, "zh") && strcmp(code, "ru"))
                    continue; /* on a player, as for the counts */
                words_use(l < 0 ? "" : code);
                parity_at(PLAYLISTS, -1);
                for (int k = 0; k < kinds; k++)
                    for (int m = 0; m < (strstr(NEWS[k].en, "%s") ? 3 : 1); m++) {
                        const char *as = l < 0 ? NEWS[k].en : !strcmp(code, "de") ? NEWS[k].de : !strcmp(code, "ru") ? NEWS[k].ru : !strcmp(code, "zh") ? NEWS[k].zh : NULL;
                        LibListNews news = {.what = NEWS[k].what, .count = NEWS[k].count, .other = NEWS[k].other};
                        snprintf(news.name, sizeof(news.name), "%s", NAMES[m].given);
                        snprintf(english, sizeof(english), NEWS[k].en, NAMES[m].said);
                        snprintf(want, sizeof(want), as ? as : "", NAMES[m].said);
                        oasis_list_news(&news);
                        oasis_update(38);
                        lv_obj_update_layout(root);
                        lv_obj_t *words = toast ? label_saying(toast, notice) : NULL;
                        const char *fault = as ? (strcmp(notice, want) ? "says" : NULL)
                                            : !strcmp(notice, english) ? "English"
                                            : strstr(NEWS[k].en, "%s") && !strstr(notice, NAMES[m].said) ? "no name in"
                                                                                                        : NULL;
                        if (!fault && !words)
                            fault = "not on a card";
                        if (!fault) {
                            lv_point_t size;
                            lv_text_get_size(&size, notice, lv_obj_get_style_text_font(words, 0), 0, 0, lv_obj_get_width(words), LV_TEXT_FLAG_NONE);
                            if (lv_obj_get_height(words) < size.y || lv_obj_get_y(words) < 0 || lv_obj_get_y(words) + size.y > lv_obj_get_height(toast))
                                fault = "out of its card";
                            else if (lv_obj_get_y(toast) < HEAD_H || lv_obj_get_y(toast) + lv_obj_get_height(toast) > SCREEN_H)
                                fault = "off the screen";
                        }
                        if (fault) {
                            faults++;
                            printf("OASIS_LIST_NEWS %s %s variation %d: %s \"%s\"\n", PARITY_ON[d].name, code, v, fault, notice);
                        }
                        if (m == 1 && (k == 1 || k == 7) && (!v || v == 3)) {
                            snprintf(file, sizeof(file), "parity-%s-news-%s-%d%s.ppm", PARITY_ON[d].name, code, k, v ? "-larger" : "");
                            capture(file);
                        }
                    }
            }
        }
        oasis.large_controls = oasis.large_text = oasis.immersive = false;
    }
    words_use("");
    notice[0] = 0;
    assert(!faults);
    puts("OASIS_LIST_NEWS_OK");
}
/* What a row of the Music page says at the right of its name: whole, and clear of the name, whose place its own overlaps
 * at 360. A name on two lines is as wide as the wider. */
static int row_unsaid(const char *name, const char *want, const char *where) {
    lv_obj_t *l = label_saying(body, name), *r = l ? label_saying(lv_obj_get_parent(l), want) : NULL;
    if (!r) {
        printf("OASIS_COUNT %s: not there beside %s \"%s\"\n", where, l ? "its name" : "a name that is not either", want);
        return 1;
    }
    lv_point_t size;
    lv_area_t left, right;
    lv_obj_get_coords(l, &left);
    lv_obj_get_coords(r, &right);
    lv_text_get_size(&size, name, lv_obj_get_style_text_font(l, 0), 0, 0, lv_obj_get_width(l), LV_TEXT_FLAG_NONE);
    int ends = left.x1 + size.x, wide = text_width(want, lv_obj_get_style_text_font(r, 0)), starts = right.x2 + 1 - wide;
    if (wide <= lv_obj_get_width(r) && ends + 4 <= starts)
        return 0;
    printf("OASIS_COUNT %s: %s \"%s\" %d %d\n", where, wide > lv_obj_get_width(r) ? "cut" : "over its name", want, ends, starts);
    return 1;
}
/* D502: how many there are of each on the Music page, as tiles and as a list, and what an artist's page has under the
 * name, for one, for five and for many: Czech, Polish and Russian have a third form from five on, and a number put
 * before a bare "albums" took the second. Those are written out here; the rest are asked to be their own words. */
static void parity_plurals(void (*capture)(const char *)) {
    enum { ALBUMS_N, ARTISTS_N, LISTS_N, TRACKS_N, QUEUED_N, UNITS_N };
    static const char *const ONE[UNITS_N] = {"1 album", "1 artist", "1 playlist", "1 track", "%d queued"};
    static const char *const MANY[UNITS_N] = {"%d albums", "%d artists", "%d playlists", "%d tracks", "%d queued"};
    static const struct {
        const char *code, *one[UNITS_N], *many[UNITS_N], *head_one, *head; /* an album and its tracks; albums and tracks */
    } SAID[] = {
        {"", {"1 album", "1 artist", "1 playlist", "1 track", "%s queued"}, {"%s albums", "%s artists", "%s playlists", "%s tracks", "%s queued"},
         "1 album · %s tracks", "%d albums · %s tracks"},
        {"cs", {"1 album", "1 interpret", "1 playlist", "1 skladba", "Ve frontě: %s"}, {"Alba: %s", "Interpreti: %s", "Playlisty: %s", "Skladby: %s", "Ve frontě: %s"},
         "1 album · skladby: %s", "Alba: %d · skladby: %s"},
        {"pl", {"1 album", "1 wykonawca", "1 playlista", "1 utwór", "W kolejce: %s"}, {"Albumy: %s", "Wykonawcy: %s", "Playlisty: %s", "Utwory: %s", "W kolejce: %s"},
         "1 album · utwory: %s", "Albumy: %d · utwory: %s"},
        {"ru", {"1 альбом", "1 исполнитель", "1 плейлист", "1 трек", "В очереди: %s"}, {"Альбомов: %s", "Исполнителей: %s", "Плейлистов: %s", "Треков: %s", "В очереди: %s"},
         "1 альбом · треков: %s", "Альбомов: %d · треков: %s"},
    };
    static const int OF[] = {ALBUMS_N, ARTISTS_N, LISTS_N, TRACKS_N, TRACKS_N, ALBUMS_N, QUEUED_N}; /* what each of SHOWN counts */
    static const int NUMBERS[] = {1, 5, 1204};
    static const int SHOWN[] = {NAV_ALBUMS, NAV_ARTISTS, NAV_PLAYLISTS, NAV_TRACKS, NAV_FAVORITES, NAV_RECENTLY_ADDED, NAV_QUEUE};
    int unsaid = 0, several = 0;
    char file[96], want[160], number[32];
    while (lib->count(LIST_ALBUMS, several) < 2)
        assert(++several < ARTIST_COUNT);
    oasis.music_counts = oasis.artist_head = true;
    oasis.music_count = (int)(sizeof(SHOWN) / sizeof(SHOWN[0]));
    for (int i = 0; i < oasis.music_count; i++)
        oasis.music[i] = SHOWN[i];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int v = 0; v < (parity_sizes() > 1 ? 8 : 1); v++) {
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (int l = -1; l < WORD_LANGUAGE_COUNT; l++) {
                const char *code = l < 0 ? "" : WORD_LANGUAGES[l].code;
                if (parity_sizes() == 1 && l >= 0 && strcmp(code, "zh") && strcmp(code, "ru"))
                    continue; /* on a player, as for the counts */
                words_use(code);
                int s = -1;
                for (int i = 0; i < (int)(sizeof(SAID) / sizeof(SAID[0])); i++)
                    if (!strcmp(SAID[i].code, code))
                        s = i;
                for (int k = 0; k < 3; k++) {
                    int n = NUMBERS[k];
                    count_words(n, number, sizeof(number));
                    lib_demo_counted = n;
                    for (int list = 0; list < 2; list++) {
                        oasis.music_tiles = !list;
                        parity_at(MUSIC, -1);
                        snprintf(file, sizeof(file), "%s %s %s variation %d", list ? "list" : "tiles", PARITY_ON[d].name, l < 0 ? "en" : code, v);
                        for (int i = 0; i < oasis.music_count && !(list && 432 - WD <= 300); i++) { /* a narrow list has no room for them (nav_row_in) */
                            int u = OF[i], many = u == QUEUED_N ? lib->queue_count() : n;
                            char as[32];
                            count_words(many, as, sizeof(as));
                            if (s >= 0)
                                snprintf(want, sizeof(want), many == 1 ? SAID[s].one[u] : SAID[s].many[u], as);
                            else
                                say(want, sizeof(want), T(many == 1 ? ONE[u] : MANY[u]), many);
                            if (text_width(want, tiny) > (list ? nav_says_room(SHOWN[i], 432 - WD, 4) : 194 - WD / 2)) { /* no room at any size: the number alone */
                                printf("OASIS_PLURALS_NUMBER %s \"%s\"\n", file, want);
                                snprintf(want, sizeof(want), "%s", as);
                            }
                            unsaid += list ? row_unsaid(T(nav_names[SHOWN[i]]), want, file) : count_unsaid(want, file);
                        }
                        if ((!v || v == 3) && k && (parity_sizes() > 1 || k == 1)) {
                            snprintf(file, sizeof(file), "parity-%s-plurals-%s-%s-%d%s.ppm", PARITY_ON[d].name, list ? "list" : "tiles", l < 0 ? "en" : code, n, v ? "-larger" : "");
                            capture(file);
                        }
                    }
                    for (int one = 0; one < 2; one++) {
                        if (n == 1 && !one)
                            continue; /* two albums have two tracks */
                        lib_demo_one_album = one;
                        int albums = lib->count(LIST_ALBUMS, several);
                        parity_at(ALBUMS, several);
                        snprintf(file, sizeof(file), "artist %s %s variation %d", PARITY_ON[d].name, l < 0 ? "en" : code, v);
                        if (n == 1)
                            snprintf(want, sizeof(want), "%s", T("1 album · 1 track"));
                        else if (s < 0)
                            one ? say(want, sizeof(want), T("1 album · %d tracks"), n) : say(want, sizeof(want), T("%d albums · %d tracks"), albums, n);
                        else if (one)
                            snprintf(want, sizeof(want), SAID[s].head_one, number);
                        else
                            snprintf(want, sizeof(want), SAID[s].head, albums, number);
                        unsaid += count_unsaid(want, file);
                        if ((!v || v == 3) && k) {
                            snprintf(file, sizeof(file), "parity-%s-plurals-artist%d-%s-%d%s.ppm", PARITY_ON[d].name, one, l < 0 ? "en" : code, n, v ? "-larger" : "");
                            capture(file);
                        }
                    }
                    lib_demo_counted = 0;
                    lib_demo_one_album = false;
                }
            }
        }
    }
    words_use("");
    assert(!unsaid);
    puts("OASIS_PLURALS_OK");
}
/* The label with these words and no others. */
static lv_obj_t *label_just(lv_obj_t *o, const char *words) {
    if (lv_obj_check_type(o, &lv_label_class) && !lv_obj_is_hidden(o) && !strcmp(lv_label_get_text(o), words))
        return o;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *l = label_just(lv_obj_get_child(o, (int32_t)i), words);
        if (l)
            return l;
    }
    return NULL;
}
/* D505: a tile's name on Music and Home stays in the bold face however far down it steps, so none looks thinner than its
 * neighbours, and stays whole. */
static void parity_tile_names(void (*capture)(const char *)) {
    int faults = 0;
    char file[96];
    oasis.music_counts = oasis.music_tiles = true;
    oasis.music_count = NAV_COUNT;
    for (int i = 0; i < NAV_COUNT; i++) /* the longest first, for the pictures */
        oasis.music[i] = i == NAV_RECENTLY_ADDED ? 0 : i ? i : NAV_RECENTLY_ADDED;
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int v = 0; v < (parity_sizes() > 1 ? 8 : 1); v++) {
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (int l = -1; l < WORD_LANGUAGE_COUNT; l++) {
                const char *code = l < 0 ? "en" : WORD_LANGUAGES[l].code;
                if (parity_sizes() == 1 && l >= 0 && strcmp(code, "zh") && strcmp(code, "ru"))
                    continue; /* on a player, as for the counts */
                words_use(l < 0 ? "" : code);
                parity_at(MUSIC, -1);
                for (int i = 0; i < NAV_COUNT; i++) {
                    const char *name = T(nav_names[i]);
                    lv_obj_t *l2 = label_just(body, name), *tile = l2 ? lv_obj_get_parent(l2) : NULL;
                    lv_font_t *f = l2 ? (lv_font_t *)lv_obj_get_style_text_font(l2, 0) : NULL;
                    const char *fault = NULL;
                    if (!l2 && !fitting_any(name, tiny, NULL, 194 - WD / 2) && !folds(name, tiny, 194 - WD / 2)) /* a word too long for any size: one, on the V1 */
                        printf("OASIS_TILE_CUT %s %s variation %d: \"%s\"\n", PARITY_ON[d].name, code, v, name);
                    else if (!l2)
                        fault = "not there"; /* or cut, which puts dots in it */
                    else if (!bold_face(f)) { /* only where a word has no room in any bold size */
                        if (fitting_any(name, bold_least, NULL, lv_obj_get_width(l2)) || folds(name, bold_least, lv_obj_get_width(l2)))
                            fault = "thin";
                        else
                            printf("OASIS_TILE_THIN %s %s variation %d: \"%s\"\n", PARITY_ON[d].name, code, v, name);
                    }
                    for (uint32_t c = 0; tile && !fault && c < lv_obj_get_child_count(tile); c++) {
                        lv_obj_t *o = lv_obj_get_child(tile, (int32_t)c);
                        bool words = lv_obj_check_type(o, &lv_label_class);
                        if (words && !lv_label_get_text(o)[0])
                            continue; /* the button's own, which has none */
                        if (lv_obj_get_y(o) + lv_obj_get_height(o) > lv_obj_get_height(tile))
                            fault = "out of its tile";
                        else if (o != l2 && lv_obj_get_y(o) < lv_obj_get_y(l2) + lv_obj_get_height(l2) && lv_obj_get_y(l2) < lv_obj_get_y(o) + lv_obj_get_height(o))
                            fault = words ? "on its count" : "on its mark";
                    }
                    if (fault) {
                        faults++;
                        printf("OASIS_TILE %s %s variation %d: %s \"%s\"\n", PARITY_ON[d].name, code, v, fault, name);
                    }
                }
                if (v == 2) {
                    snprintf(file, sizeof(file), "parity-%s-tile-names-%s.ppm", PARITY_ON[d].name, code);
                    capture(file);
                }
            }
        }
    }
    words_use("");
    assert(!faults);
    puts("OASIS_TILE_NAMES_OK");
}
/* D503: what Track details says of a file, which is the library's to find out and the interface's to say: how many bits
 * and channels it has, that it is lossless where it does not say what it is, and the peak beside a gain. */
static void parity_details(void (*capture)(const char *)) {
    static const struct {
        const char *code, *format[4], *gain; /* FLAC in stereo, DSD, a nameless one in mono, six channels */
    } SAID[] = {
        {"", {"FLAC, 16-bit, 44.1 kHz, 2 channels", "DSD64, 1-bit, 2822.4 kHz, 2 channels", "Lossless, 24-bit, 96 kHz, 1 channel", "FLAC, 24-bit, 48 kHz, 6 channels"},
         "-6.39 dB, peak 0.950"},
        {"de", {"FLAC, 16 Bit, 44.1 kHz, 2 Kanäle", "DSD64, 1 Bit, 2822.4 kHz, 2 Kanäle", "Verlustfrei, 24 Bit, 96 kHz, 1 Kanal", "FLAC, 24 Bit, 48 kHz, 6 Kanäle"},
         "-6.39 dB, Spitze 0.950"},
        {"ru", {"FLAC, 16-битный, 44.1 kHz, каналов: 2", "DSD64, 1-битный, 2822.4 kHz, каналов: 2", "Без потерь, 24-битный, 96 kHz, 1 канал", "FLAC, 24-битный, 48 kHz, каналов: 6"},
         "-6.39 dB, пик 0.950"},
        {"zh", {"FLAC, 16 位, 44.1 kHz, 2 声道", "DSD64, 1 位, 2822.4 kHz, 2 声道", "无损, 24 位, 96 kHz, 1 声道", "FLAC, 24 位, 48 kHz, 6 声道"},
         "-6.39 dB, 峰值 0.950"},
    };
    int unsaid = 0;
    char file[96];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int v = 0; v < (parity_sizes() > 1 ? 8 : 1); v++) {
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (int l = -1; l < WORD_LANGUAGE_COUNT; l++) {
                const char *code = l < 0 ? "" : WORD_LANGUAGES[l].code;
                if (parity_sizes() == 1 && l >= 0 && strcmp(code, "zh") && strcmp(code, "ru"))
                    continue; /* on a player, as for the counts */
                words_use(code);
                for (int k = 0; k < 4; k++) {
                    lib_demo_format = k;
                    parity_at(TRACK_DETAILS, 0);
                    snprintf(file, sizeof(file), "details %s %s variation %d", PARITY_ON[d].name, l < 0 ? "en" : code, v);
                    int s = -1;
                    for (int i = 0; i < (int)(sizeof(SAID) / sizeof(SAID[0])); i++)
                        if (!strcmp(SAID[i].code, code))
                            s = i;
                    if (s >= 0) { /* a value takes the lines it needs, so there it is whole */
                        const char *want[] = {SAID[s].format[k], SAID[s].gain};
                        for (int i = 0; i < 2; i++)
                            if (!find_text(body, want[i])) {
                                printf("OASIS_COUNT %s: not there \"%s\"\n", file, want[i]);
                                unsaid++;
                            }
                    } else { /* the others: at least not the English */
                        const char *not[] = {SAID[0].format[k], SAID[0].gain, "FLAC, 16 bit, 44.1 kHz, 2 channels"};
                        for (int i = 0; i < 3; i++)
                            if (find_text(body, not[i])) {
                                printf("OASIS_COUNT %s: in English \"%s\"\n", file, not[i]);
                                unsaid++;
                            }
                    }
                    if ((!v || v == 3) && !(k & 1) && (parity_sizes() > 1 || !k)) {
                        snprintf(file, sizeof(file), "parity-%s-details-%s-%d%s.ppm", PARITY_ON[d].name, l < 0 ? "en" : code, k, v ? "-larger" : "");
                        capture(file);
                    }
                }
            }
        }
    }
    lib_demo_format = 0;
    words_use("");
    printf("OASIS_DETAILS unsaid=%d\n", unsaid);
    assert(!unsaid);
    puts("OASIS_DETAILS_OK");
}
/* D504: what About says of the cards: how full, that one is read-only, that there is none, and a second slot empty or
 * with a card whose size is not known. Each on a line of its own that takes the lines it needs, so there it is whole. */
static void parity_about(void (*capture)(const char *)) {
    static const struct {
        const char *code, *card[3], *slot[3]; /* lib_demo_cards: as it is, read-only, none; empty, how full, a card */
    } SAID[] = {
        {"", {"211.4 GB of 238.3 GB used", "211.4 GB of 238.3 GB used, read-only", "No card"}, {"Empty", "12.0 GB of 58.2 GB used", "A card"}},
        {"de", {"211.4 GB von 238.3 GB belegt", "211.4 GB von 238.3 GB belegt, schreibgeschützt", "Keine Karte"}, {"Leer", "12.0 GB von 58.2 GB belegt", "Eine Karte"}},
        {"ru", {"Занято 211.4 GB из 238.3 GB", "Занято 211.4 GB из 238.3 GB, только для чтения", "Нет карты"}, {"Пусто", "Занято 12.0 GB из 58.2 GB", "Есть карта"}},
        {"zh", {"已用 211.4 GB，共 238.3 GB", "已用 211.4 GB，共 238.3 GB，只读", "没有卡"}, {"空", "已用 12.0 GB，共 58.2 GB", "有卡"}},
    };
    int unsaid = 0;
    char file[96];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int v = 0; v < (parity_sizes() > 1 ? 8 : 1); v++) {
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (int l = -1; l < WORD_LANGUAGE_COUNT; l++) {
                const char *code = l < 0 ? "" : WORD_LANGUAGES[l].code;
                if (parity_sizes() == 1 && l >= 0 && strcmp(code, "zh") && strcmp(code, "ru"))
                    continue; /* on a player, as for the counts */
                words_use(code);
                int s = 0;
                for (int i = 1; i < (int)(sizeof(SAID) / sizeof(SAID[0])); i++)
                    if (!strcmp(SAID[i].code, code))
                        s = i;
                bool english = l >= 0 && !s; /* a language not written out: at least not the English */
                for (int k = 0; k < 3; k++) {
                    lib_demo_cards = k;
                    parity_at(SET_ABOUT, -1);
                    snprintf(file, sizeof(file), "about %s %s variation %d", PARITY_ON[d].name, l < 0 ? "en" : code, v);
                    const char *want[] = {SAID[s].card[k], SAID[s].slot[k]};
                    for (int i = 0; i < 2; i++) {
                        lv_obj_t *there = find_text(body, want[i]);
                        if (!there == english)
                            continue;
                        printf("OASIS_COUNT %s: %s \"%s\"\n", file, english ? "in English" : "not there", want[i]);
                        unsaid++;
                    }
                    if ((!v || v == 3) && (parity_sizes() > 1 || !k)) {
                        lv_obj_scroll_to_y(body, LV_COORD_MAX, LV_ANIM_OFF); /* the cards are at its end */
                        lv_obj_update_layout(body);
                        snprintf(file, sizeof(file), "parity-%s-about-%s-%d%s.ppm", PARITY_ON[d].name, l < 0 ? "en" : code, k, v ? "-larger" : "");
                        capture(file);
                    }
                }
            }
        }
    }
    lib_demo_cards = 0;
    words_use("");
    printf("OASIS_ABOUT unsaid=%d\n", unsaid);
    assert(!unsaid);
    puts("OASIS_ABOUT_OK");
}
#include "settings_checks.inc"
#include "variation_checks.inc"
/* D508: a notice stands in the page's own column, as far from the right edge as from the left, with what is in it inside its
 * card: one line, two, with Undo, and over the pull-down, on every size of screen, in every language and variation. */
static void parity_notice_edges(void (*capture)(const char *)) {
    static const char *const KIND[] = {"line", "two", "undo", "shade"};
    int faults = 0;
    char file[96];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int v = 0; v < (parity_sizes() > 1 ? 8 : 1); v++) {
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (int l = -1; l < WORD_LANGUAGE_COUNT; l++) {
                const char *code = l < 0 ? "en" : WORD_LANGUAGES[l].code;
                if (parity_sizes() == 1 && l >= 0 && strcmp(code, "zh") && strcmp(code, "ru"))
                    continue; /* on a player, as for the counts */
                words_use(l < 0 ? "" : code);
                for (int k = 0; k < 4; k++) {
                    parity_at(k == 2 ? QUEUE : PLAYLISTS, -1);
                    modal = k == 3 ? SHADE : NONE;
                    tell_with(k == 2 ? T("Removed from Up next") : T("Library up to date"), k == 1 ? T("Up to date") : "", IC_INFO);
                    undo.on = k == 2;
                    render();
                    lv_obj_update_layout(root);
                    lv_area_t a, in;
                    const char *fault = toast ? NULL : "not there";
                    if (toast) {
                        lv_obj_get_coords(toast, &a);
                        if (a.x1 != PAGE_X || SCREEN_W - 1 - a.x2 != a.x1)
                            fault = "not in the middle";
                        for (uint32_t i = 0; !fault && i < lv_obj_get_child_count(toast); i++) {
                            lv_obj_get_coords(lv_obj_get_child(toast, (int32_t)i), &in);
                            if (in.x1 < a.x1 || in.x2 > a.x2 || in.y1 < a.y1 || in.y2 > a.y2)
                                fault = "out of its card";
                        }
                    }
                    if (fault && ++faults && l < 0)
                        printf("OASIS_NOTICE %s variation %d %s: %s, %d left and %d right\n", PARITY_ON[d].name, v, KIND[k], fault, toast ? (int)a.x1 : -1, toast ? SCREEN_W - 1 - (int)a.x2 : -1);
                    if ((l < 0 || !strcmp(code, "ru")) && (!v || v == 2)) {
                        snprintf(file, sizeof(file), "parity-%s-notice-%s-%s%s.ppm", PARITY_ON[d].name, KIND[k], code, v ? "-larger" : "");
                        capture(file);
                    }
                    undo.on = false;
                    notice[0] = 0;
                    modal = NONE;
                }
            }
        }
    }
    words_use("");
    printf("OASIS_NOTICE_EDGES faults=%d\n", faults);
    assert(!faults);
    puts("OASIS_NOTICE_EDGES_OK");
}
/* Whether a label's line ends inside a word, as it is drawn: a letter on the line below the one before it, with neither a
 * space nor a sign that a line may end at between them, nor Chinese or Japanese, which may be parted anywhere. */
static bool parted(lv_obj_t *l) {
    const unsigned char *t = (const unsigned char *)lv_label_get_text(l);
    lv_point_t was = {0, 0}, at;
    const unsigned char *before = NULL;
    for (uint32_t i = 0; *t; i++) {
        lv_label_get_letter_pos(l, i, &at);
        if (before && at.y > was.y && *before < 0xe3 && *t < 0xe3 && *t != ' ' && !strchr(" ,.;:-_)]}", *before))
            return true;
        was = at;
        before = t;
        t += *t < 0x80 ? 1 : *t < 0xe0 ? 2 : *t < 0xf0 ? 3 : 4;
    }
    return false;
}
/* D507: no page's title is parted inside a word, nor cut, nor under a button, on any page, in every language, size and variation. A
 * title that would go on one line of the largest type in less than any heading has cannot be, and is not drawn. On the PC
 * alone. */
static void parity_titles(void (*capture)(const char *)) {
    int faults = 0, drawn = 0, easy = 0;
    char file[120];
    if (parity_sizes() == 1)
        return;
    settings_world_begin();
    for (int p = 0; p < SETTINGS_PLAYERS; p++) {
        for (int v = 0; v < 8; v++) {
            settings_as(p);
            settings_more(); /* the radios on, whose marks take from a title's room on the V1, as the time does */
            oasis.status_time = true;
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (int l = -1; l < WORD_LANGUAGE_COUNT; l++) {
                const char *code = l < 0 ? "en" : WORD_LANGUAGES[l].code;
                words_use(l < 0 ? "" : code);
                parity_at(SETTINGS, -1); /* the type of this variation */
                for (size_t i = 0; i < sizeof(PASS_PAGES) / sizeof(PASS_PAGES[0]); i++) {
                    int page = PASS_PAGES[i].page, id = PASS_PAGES[i].id == -2 ? lib->at(LIST_PLAYLISTS, -1, 0) : PASS_PAGES[i].id;
                    if (page == HOME || page == PLAYER || (page == PLAYLIST && POCKET) || (page == LOGO_PAGE && oasis_device()->no_boot_logo) || (page == SERVICE_PAGE && !oasis_services) ||
                        ((page == WIFI_PAGE || page == WIFI_NETWORK) && !oasis_wifi) || ((page == BT_PAGE || page == BT_DEVICE || page == BT_RECEIVER) && !oasis_bt))
                        continue;
                    drop_open = DROP_NONE;
                    route = (Route){page, id, 0, 0, 0};
                    char head[200];
                    snprintf(head, sizeof(head), "%s", heading());
                    if (text_width(head, title_font) <= (POCKET ? 48 : 290 - SW)) {
                        easy++;
                        continue;
                    }
                    parity_at(page, id);
                    lv_obj_t *t = label_just(heading_box, head);
                    lv_area_t at, box;
                    const char *fault = !t ? "cut" : parted(t) ? "parted" : NULL; /* cut, it has dots in it */
                    if (!fault) { /* and clear of what the heading has beside it */
                        lv_obj_get_coords(t, &at);
                        for (uint32_t c = 0; !fault && c < lv_obj_get_child_count(heading_box); c++) {
                            lv_obj_t *o = lv_obj_get_child(heading_box, (int32_t)c);
                            lv_obj_get_coords(o, &box);
                            if (lv_obj_check_type(o, &lv_button_class) && !lv_obj_is_hidden(o) && lv_area_get_width(&box) <= 60 && box.y1 < HEAD_H && box.x1 <= at.x2 && box.x2 >= at.x1 && box.y1 <= at.y2 && box.y2 >= at.y1)
                                fault = "under a button";
                        }
                        if (at.y1 < 0 || at.y2 > HEAD_H)
                            fault = "out of the heading";
                    }
                    drawn++;
                    if (!fault)
                        continue;
                    faults++;
                    if (v < 4)
                        printf("OASIS_TITLE %s %s variation %d %s: %s \"%s\"\n", SETTINGS_ON[p].file, code, v, PASS_PAGES[i].name, fault, head);
                }
            }
        }
        words_use("ru"); /* for the pictures: the longest */
        for (int v = 0; v < 2; v++) {
            oasis.large_text = v;
            static const int LOOK[] = {ARTISTS, PLAYLISTS, SETTINGS, RECENTLY_ADDED, SCAN_LIST_PAGE};
            for (int k = 0; k < 5; k++) {
                parity_at(LOOK[k], -1);
                snprintf(file, sizeof(file), "parity-%s-title-ru-%d%s.ppm", SETTINGS_ON[p].file, k, v ? "-larger" : "");
                capture(file);
            }
        }
    }
    words_use("");
    settings_world_end();
    printf("OASIS_TITLES drawn=%d easy=%d faults=%d\n", drawn, easy, faults);
    assert(!faults);
    puts("OASIS_TITLES_OK");
}
/* D510: what a notice with Undo says is whole beside it: no word parted, every line inside the card and clear of Undo, which
 * is whole too, on every size of screen, in every language and variation. */
static void parity_undo_words(void (*capture)(const char *)) {
    int faults = 0;
    char file[96];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int v = 0; v < (parity_sizes() > 1 ? 8 : 1); v++) {
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (int l = -1; l < WORD_LANGUAGE_COUNT; l++) {
                const char *code = l < 0 ? "en" : WORD_LANGUAGES[l].code;
                if (parity_sizes() == 1 && l >= 0 && strcmp(code, "zh") && strcmp(code, "ru"))
                    continue; /* on a player, as for the counts */
                words_use(l < 0 ? "" : code);
                parity_at(QUEUE, -1);
                tell_with(T("Removed from Up next"), NULL, IC_TRASH);
                undo.on = true;
                render();
                lv_obj_update_layout(root);
                lv_obj_t *words = toast ? label_just(toast, notice) : NULL, *back = toast ? label_just(toast, T("Undo")) : NULL;
                const char *fault = !words ? "cut" : !back ? "no Undo" : parted(words) || parted(back) ? "parted" : NULL;
                if (!fault) {
                    lv_area_t card, w, u;
                    lv_point_t size;
                    lv_obj_get_coords(toast, &card);
                    lv_obj_get_coords(words, &w);
                    lv_obj_get_coords(back, &u);
                    const lv_font_t *f = lv_obj_get_style_text_font(words, 0), *bf = lv_obj_get_style_text_font(back, 0);
                    lv_text_get_size(&size, notice, f, 0, 0, lv_obj_get_width(words), LV_TEXT_FLAG_NONE);
                    int undo_left = u.x1 + (lv_obj_get_width(back) - text_width(T("Undo"), bf)) / 2;
                    if (size.y > lv_obj_get_height(words) || w.y1 < card.y1 + 4 || w.y2 > card.y2 - 4)
                        fault = "lines lost";
                    else if (w.x1 + size.x > undo_left - 4 && w.y1 + size.y > u.y1)
                        fault = "on Undo";
                    else if (text_width(T("Undo"), bf) > lv_obj_get_width(back) || u.x2 > card.x2)
                        fault = "Undo cut";
                }
                if (fault && ++faults && v < 4)
                    printf("OASIS_UNDO %s %s variation %d: %s \"%s\" \"%s\"\n", PARITY_ON[d].name, code, v, fault, T("Removed from Up next"), T("Undo"));
                if ((l < 0 || !strcmp(code, "ru") || !strcmp(code, "de") || !strcmp(code, "fr")) && (!v || v == 2)) {
                    snprintf(file, sizeof(file), "parity-%s-undo-%s%s.ppm", PARITY_ON[d].name, l < 0 ? "en" : code, v ? "-larger" : "");
                    capture(file);
                }
                undo.on = false;
                notice[0] = 0;
            }
        }
    }
    words_use("");
    printf("OASIS_UNDO_WORDS faults=%d\n", faults);
    assert(!faults);
    puts("OASIS_UNDO_WORDS_OK");
}
/* D511: over Up next, how many tracks it has and Clear upcoming are each whole, on one line, and clear of each other, on every
 * size of screen, in every language and variation, for a short queue and a long one. */
static void parity_queue_line(void (*capture)(const char *)) {
    extern int demo_queue_says;
    static const int MANY[] = {0, 1204};
    int faults = 0;
    char file[96], info[80];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int v = 0; v < (parity_sizes() > 1 ? 8 : 1); v++) {
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (int l = -1; l < WORD_LANGUAGE_COUNT; l++) {
                const char *code = l < 0 ? "en" : WORD_LANGUAGES[l].code;
                if (parity_sizes() == 1 && l >= 0 && strcmp(code, "zh") && strcmp(code, "ru"))
                    continue; /* on a player, as for the counts */
                words_use(l < 0 ? "" : code);
                for (int k = 0; k < 2; k++) {
                    demo_queue_says = MANY[k];
                    parity_at(QUEUE, -1);
                    lv_obj_t *clear = find_action(body, A_CLEAR_UPCOMING), *does = clear ? lv_obj_get_child(clear, 0) : NULL;
                    say(info, sizeof(info), T("%d tracks"), lib->queue_count());
                    lv_obj_t *count = label_just(body, info);
                    const char *fault = !does ? "no Clear upcoming" : !count ? "the count cut" : NULL;
                    int ends = 0, starts = 0;
                    if (!fault) {
                        lv_area_t a, b;
                        lv_point_t cs, ds;
                        lv_obj_get_coords(count, &a);
                        lv_obj_get_coords(does, &b);
                        lv_text_get_size(&cs, info, lv_obj_get_style_text_font(count, 0), lv_obj_get_style_text_letter_space(count, 0), 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                        lv_text_get_size(&ds, T("Clear upcoming"), lv_obj_get_style_text_font(does, 0), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                        ends = a.x1 + cs.x;
                        int w = lv_obj_get_width(does), align = lv_obj_get_style_text_align(does, 0);
                        starts = align == LV_TEXT_ALIGN_RIGHT ? b.x2 + 1 - ds.x : align == LV_TEXT_ALIGN_CENTER ? b.x1 + (w - ds.x) / 2 : b.x1;
                        if (strcmp(lv_label_get_text(does), T("Clear upcoming")) || ds.x > w)
                            fault = "Clear upcoming cut";
                        else if (starts + ds.x > SCREEN_W - 4)
                            fault = "past the edge";
                        else if (ends + 6 > starts)
                            fault = "on each other";
                        else if (LV_ABS((a.y1 + a.y2) - (b.y1 + b.y2)) > 8) /* twice the middles' distance */
                            fault = "not on one line";
                    }
                    if (fault && ++faults && v < 4)
                        printf("OASIS_QUEUE_LINE %s %s variation %d: %s, \"%s\" to %d, \"%s\" from %d\n", PARITY_ON[d].name, code, v, fault, info, ends, T("Clear upcoming"), starts);
                    if ((l < 0 || !strcmp(code, "ru") || !strcmp(code, "de")) && (!v || v == 2)) {
                        snprintf(file, sizeof(file), "parity-%s-queue-line-%s%s%s.ppm", PARITY_ON[d].name, code, k ? "-many" : "", v ? "-larger" : "");
                        capture(file);
                    }
                }
            }
        }
    }
    demo_queue_says = 0;
    words_use("");
    printf("OASIS_QUEUE_LINES faults=%d\n", faults);
    assert(!faults);
    puts("OASIS_QUEUE_LINES_OK");
}
/* D512: with Long names on Wrap, a row's name that is one word, or ends in one, is not cut to a letter and the word's end:
 * every name of the test library is whole in its row, its words too, on every size of screen and in every variation. */
static void parity_row_names(void (*capture)(const char *)) {
    static const int PAGES[] = {QUEUE, TRACKS, ALBUMS, ARTISTS, RECENTLY_ADDED};
    int faults = 0, seen = 0, kept = oasis.long_names;
    char file[96], flat[NAME_BYTES];
    oasis.long_names = NAMES_WRAP;
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int v = 0; v < (parity_sizes() > 1 ? 8 : 1); v++) {
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (size_t p = 0; p < sizeof(PAGES) / sizeof(PAGES[0]); p++) {
                parity_at(PAGES[p], -1);
                for (int s = 0; rows.on && s < rows.pool; s++) {
                    if (rows.bound[s] < 0 || rows.bound[s] >= rows.count)
                        continue;
                    Item item = row_item(rows.bound[s]);
                    if (item.id < 0)
                        continue;
                    snprintf(flat, sizeof(flat), "%s", lv_label_get_text(rows.title[s]));
                    for (char *c = flat; *c; c++)
                        if (*c == '\n')
                            *c = ' ';
                    seen++;
                    if (strcmp(flat, item_name(item)) && ++faults && v < 4)
                        printf("OASIS_ROW_NAME %s variation %d page %d: \"%s\" as \"%s\"\n", PARITY_ON[d].name, v, PAGES[p], item_name(item), flat);
                }
                if (!p && (!v || v == 2)) {
                    snprintf(file, sizeof(file), "parity-%s-row-names%s.ppm", PARITY_ON[d].name, v ? "-larger" : "");
                    capture(file);
                }
            }
        }
    }
    oasis.long_names = kept;
    printf("OASIS_ROW_NAMES seen=%d faults=%d\n", seen, faults);
    assert(seen && !faults);
    puts("OASIS_ROW_NAMES_OK");
}
/* D517: on the two pages of folders a row's name is whole, on one line or two, with no word parted, and inside its row: the
 * music folder's, which is Oasis's own words, in every language, and the card's folders, on every size and in every variation. */
static void parity_folder_rows(void (*capture)(const char *)) {
    static const struct {
        int page, tick;
    } ON[] = {{SCAN_LIST_PAGE, A_SCAN_LIST_TICK}, {FOLDERS_PAGE, A_FOLDER_TICK}};
    int faults = 0, seen = 0;
    char file[96];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int v = 0; v < (parity_sizes() > 1 ? 8 : 1); v++) {
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (int l = -1; l < WORD_LANGUAGE_COUNT; l++) {
                const char *code = l < 0 ? "en" : WORD_LANGUAGES[l].code;
                if (parity_sizes() == 1 && l >= 0 && strcmp(code, "zh") && strcmp(code, "ru"))
                    continue; /* on a player, as for the counts */
                words_use(l < 0 ? "" : code);
                for (int p = 0; p < 2; p++) {
                    parity_at(ON[p].page, 0);
                    for (int i = ON[p].page == SCAN_LIST_PAGE ? -1 : 0; i < folder_count; i++) {
                        const char *name = i < 0 ? T("Music folder (default)") : folder_names[i], *fault = NULL;
                        lv_obj_t *words = label_just(body, name), *row = words ? lv_obj_get_parent(words) : NULL;
                        seen++;
                        if (!words || find_action(row, ON[p].tick) != row)
                            fault = "cut";
                        else {
                            const lv_font_t *f = lv_obj_get_style_text_font(words, 0);
                            int w = lv_obj_get_width(words), lh = lv_font_get_line_height(f), y = lv_obj_get_y(words), h = lv_obj_get_height(words);
                            lv_point_t size;
                            lv_text_get_size(&size, name, f, 0, 0, w, LV_TEXT_FLAG_NONE);
                            if (size.y > h || (h > lh && !folds(name, f, w)))
                                fault = "a word parted, or more than its lines hold";
                            else if (y < 0 || y + h > lv_obj_get_height(row) || lv_obj_get_x(words) + w > lv_obj_get_width(row))
                                fault = "out of its row";
                        }
                        if (fault && ++faults)
                            printf("OASIS_FOLDER_ROW %s %s variation %d page %d: %s \"%s\"\n", PARITY_ON[d].name, code, v, p, fault, name);
                    }
                    if (!p && (!v || v == 2)) {
                        snprintf(file, sizeof(file), "parity-%s-folder-rows-%s%s.ppm", PARITY_ON[d].name, code, v ? "-larger" : "");
                        capture(file);
                    }
                }
            }
        }
    }
    words_use("");
    printf("OASIS_FOLDER_ROWS seen=%d faults=%d\n", seen, faults);
    assert(seen && !faults);
    puts("OASIS_FOLDER_ROWS_OK");
}
/* D518: on Statistics nothing Oasis says is cut, in every language, on every size and in every variation, with files missing
 * from the card, which is when its longest sentence shows. */
static void parity_statistics(void (*capture)(const char *)) {
    static const char *const LONGEST = "Moved, renamed or deleted since the last scan. Look for changes takes them out of the library.";
    int faults = 0, seen = 0, said = 0, most = 0;
    char where[96], file[96];
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        for (int v = 0; v < (parity_sizes() > 1 ? 8 : 1); v++) {
            oasis.large_controls = v & 1;
            oasis.large_text = v & 2;
            oasis.immersive = v & 4;
            for (int l = -1; l < WORD_LANGUAGE_COUNT; l++) {
                const char *code = l < 0 ? "en" : WORD_LANGUAGES[l].code;
                if (parity_sizes() == 1 && l >= 0 && strcmp(code, "zh") && strcmp(code, "ru"))
                    continue; /* on a player, as for the counts */
                words_use(l < 0 ? "" : code);
                parity_at(STATS_PAGE, 0);
                parity_wait(400, 40); /* every file looked for */
                snprintf(where, sizeof(where), "statistics %s %s variation %d", PARITY_ON[d].name, code, v);
                faults += cut_labels(root, where) + narrow_overflow_in(lv_screen_active(), where, 0) + low_overflow(where);
                lv_obj_t *words = label_just(body, T(LONGEST));
                if (words) {
                    said++;
                    most = LV_MAX(most, lv_obj_get_height(words) / lv_font_get_line_height(lv_obj_get_style_text_font(words, 0)));
                }
                seen++;
                if (!v || v == 2) {
                    lv_obj_scroll_to_y(body, LV_COORD_MAX / 4, LV_ANIM_OFF);
                    snprintf(file, sizeof(file), "parity-%s-statistics-%s%s.ppm", PARITY_ON[d].name, code, v ? "-larger" : "");
                    capture(file);
                }
            }
        }
    }
    words_use("");
    printf("OASIS_STATISTICS seen=%d faults=%d the longest sentence whole=%d, on %d lines at most\n", seen, faults, said, most);
    assert(seen && !faults && (parity_sizes() == 1 || said == seen));
    puts("OASIS_STATISTICS_OK");
}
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
    {"counts", parity_counts},
    {"list-news", parity_list_news},
    {"plurals", parity_plurals},
    {"tile-names", parity_tile_names},
    {"details", parity_details},
    {"about", parity_about},
    {"titles", parity_titles},
    {"notice-edges", parity_notice_edges},
    {"undo-words", parity_undo_words},
    {"queue-line", parity_queue_line},
    {"row-names", parity_row_names},
    {"folder-rows", parity_folder_rows}, {"statistics", parity_statistics},
    {"keys", parity_keys},
    {"kana", parity_kana},
    {"kanapad", parity_kanapad},
    {"kept", parity_kept},
    {"restore", restore_said},
    {"settings", settings_checks},
    {"variations", variation_checks},
};
/* Whether a list, its names with commas between, has this one. */
static bool parity_listed(const char *list, const char *name) {
    for (size_t n = strlen(name); list && *list; list += strcspn(list, ","), list += *list == ',')
        if (strcspn(list, ",") == n && !strncmp(list, name, n))
            return true;
    return false;
}
/* All of them, or with OASIS_PARITY_ONLY the ones it names. Those in OASIS_PARITY_APART run in processes of their own beside
 * this one (tools/asan-check.sh, D506): each is said here, for the script to see that it ran there. A player has neither. */
static void parity_checks(void (*capture)(const char *)) {
    setvbuf(stdout, NULL, _IOLBF, 0); /* a check that stops says how far it came */
    static Model kept, start;
    Route kept_route = route;
    int kept_depth = depth, kept_modal = modal;
    const char *device = oasis_device()->product, *only = getenv("OASIS_PARITY_ONLY"), *apart = getenv("OASIS_PARITY_APART");
    kept = oasis;
    bool kept_itself = oasis_by_itself;
    oasis_by_itself = true; /* as a player shows it from its image */
    oasis.reduced_motion = oasis.large_text = oasis.large_controls = false;
    start = oasis;
    for (size_t i = 0; i < sizeof(PARITY_CHECKS) / sizeof(PARITY_CHECKS[0]); i++) {
        if (only && strcmp(only, "1") && !strstr(only, PARITY_CHECKS[i].name))
            continue;
        if (parity_listed(apart, PARITY_CHECKS[i].name)) {
            printf("OASIS_PARITY_APART %s\n", PARITY_CHECKS[i].name);
            continue;
        }
        PARITY_CHECKS[i].check(capture);
        printf("OASIS_PARITY_DONE %s\n", PARITY_CHECKS[i].name);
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
