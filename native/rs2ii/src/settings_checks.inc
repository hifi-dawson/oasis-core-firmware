/* ---- Settings' checks (D455 to D457 on the players) ----
 * Every setting there is, listed from the pages as they are drawn, for each player; and what the new layout must keep
 * of the list made before it (tools/settings-before). Included by parity_checks.inc, whose "settings" entry runs them:
 * OASIS_PARITY_ONLY=settings alone. OASIS_SETTINGS_DUMP=<folder> writes the lists. */
#define SETTINGS_PLAYERS 7
static const struct {
    const char *device, *file;
    bool *as; /* the demo's converter */
} SETTINGS_ON[SETTINGS_PLAYERS] = {{"RS2 II", "rs2ii", NULL}, {"R1", "r1", &demo_as_r1}, {"R3 Pro II", "r3proii", &demo_as_r3p2},
                                   {"AP80 Pro Max", "ap80promax", &demo_as_ap80}, {"M1 Plus", "m1plus", &demo_as_m1plus},
                                   {"F28", "f28", &demo_as_f28}, {"V1", "v1", NULL}};
/* What the checks change of the program, put back by settings_world_end(). */
typedef struct {
    Model model;
    const OasisWifiOps *wifi;
    const OasisBtOps *bt;
    const OasisServicesOps *services;
    const OasisWifiSyncOps *wifisync;
    const OasisSharedOps *shared;
    void (*clock)(OasisClock *);
    int (*backups)(OasisBackup *, int, bool);
    bool (*check)(OasisCardCheckLook *, int), (*format)(OasisCardFormatLook *);
    void (*dac)(OasisDac *);
    bool alone, itself, charge, limit_only, slow, led, dac_charge;
    bool r1, r3p2, ap80, m1plus, f28;
    bool (*last_sync)(LastSyncOther *, bool *, bool *);
    bool (*dac_set)(bool);
    OasisDac dac_was;
} SettingsWorld;
static SettingsWorld settings_kept;
/* The model and the clock as the test found them: the lists are of a player as it comes, whatever ran before. */
static Model settings_first;
static OasisClock settings_first_clock, settings_kept_clock;
static void settings_remember_first(void) {
    settings_first = oasis;
    settings_first.large_controls = false; /* a demo's own start; off on every player as it comes */
    settings_first_clock = test_clock;
}
/* A card no computer has synced, with a record to look for (D462). */
static bool settings_last_sync(LastSyncOther *out, bool *reading, bool *unread) {
    (void)out;
    return *reading = *unread = false;
}
static void settings_world_begin(void) {
    settings_kept = (SettingsWorld){oasis, oasis_wifi, oasis_bt, oasis_services, oasis_wifisync, oasis_shared, oasis_clock_get,
                                    oasis_backups_list, oasis_card_check_look, oasis_card_format_look, oasis_dac_get, oasis_alone,
                                    oasis_by_itself, oasis_charge_controls, oasis_charge_limit_only, oasis_charge_slow_driver,
                                    oasis_led_control, oasis_dac_charge_control, demo_as_r1, demo_as_r3p2, demo_as_ap80, demo_as_m1plus, demo_as_f28,
                                    oasis_last_sync, oasis_dac_set, fake_dac};
    settings_kept_clock = test_clock;
    oasis = settings_first;
    test_clock = settings_first_clock;
}
static void settings_as_demo(bool r1, bool r3p2, bool ap80, bool m1plus, bool f28) {
    demo_as_r1 = r1;
    demo_as_r3p2 = r3p2;
    demo_as_ap80 = ap80;
    demo_as_m1plus = m1plus;
    demo_as_f28 = f28;
}
/* DAC mode as a session has it, and off: the USB DAC page with its card, its button and its switch for charging (D513),
 * which the demo has only a line for. For the checks of what a page looks like and where a setting is found; the
 * lists compared with the settings of before are of the demo's page. Put back by settings_world_end(). */
static void settings_with_dac(void) {
    oasis_dac_set = fake_dac_set;
    oasis_dac_get = fake_dac_get;
    fake_dac = (OasisDac){0};
}
static void settings_world_end(void) {
    SettingsWorld *k = &settings_kept;
    oasis = k->model;
    test_clock = settings_kept_clock;
    oasis_wifi = k->wifi;
    oasis_bt = k->bt;
    oasis_services = k->services;
    oasis_wifisync = k->wifisync;
    oasis_shared = k->shared;
    oasis_clock_get = k->clock;
    oasis_backups_list = k->backups;
    oasis_card_check_look = k->check;
    oasis_card_format_look = k->format;
    oasis_dac_get = k->dac;
    oasis_dac_set = k->dac_set;
    fake_dac = k->dac_was;
    oasis_alone = k->alone;
    oasis_by_itself = k->itself;
    oasis_charge_controls = k->charge;
    oasis_charge_limit_only = k->limit_only;
    oasis_charge_slow_driver = k->slow;
    oasis_led_control = k->led;
    oasis_dac_charge_control = k->dac_charge;
    oasis_last_sync = k->last_sync;
    settings_as_demo(k->r1, k->r3p2, k->ap80, k->m1plus, k->f28);
}
/* One player as its session sets it up, with everything it has there and each setting that shows others on. */
static void settings_as(int player) {
    const char *name = SETTINGS_ON[player].device;
    test_device(name);
    settings_as_demo(false, false, false, false, false);
    if (SETTINGS_ON[player].as)
        *SETTINGS_ON[player].as = true;
    else if (!strcmp(name, "V1")) /* a CS43198, as the R3 Pro II's (D260) */
        demo_as_r3p2 = true;
    const OasisDevice *d = oasis_device();
    bool radios = strcmp(name, "RS2 II") != 0, wifi = radios && !d->no_wifi;
    oasis_wifi_demo_reset();
    oasis_bt_demo_reset();
    oasis_services_demo_reset();
    oasis_wifisync_demo_reset();
    oasis_shared_demo_reset();
    oasis_wifi = wifi ? &oasis_wifi_demo : NULL;
    oasis_bt = radios ? &oasis_bt_demo : NULL;
    oasis_services = wifi ? &oasis_services_demo : NULL;
    oasis_wifisync = wifi ? &oasis_wifisync_demo : NULL;
    oasis_last_sync = settings_last_sync;
    oasis_shared = wifi ? &oasis_shared_demo : NULL;
    oasis_clock_get = test_clock_get;
    oasis_backups_list = demo_backups_list;
    oasis_card_check_look = test_check_look;
    oasis_card_format_look = test_format_look;
    test_check_card = TEST_CHECK_CARD;
    test_format_card = TEST_FORMAT_CARD;
    oasis_alone = oasis_by_itself = true;
    oasis_charge_controls = !d->no_charge_controls;
    oasis_charge_limit_only = !strcmp(name, "R3 Pro II");
    oasis_charge_slow_driver = false;
    oasis_led_control = d->status_light != 0;
    /* Charging in DAC mode's switch (D513), where the session sets the charger: charger_can_hold() there. */
    oasis_dac_charge_control = !d->no_dac_mode && (d->charge_wall_ma > 0 || d->charge_by_level);
    oasis.detailed = oasis.standby = oasis.dark_lock = oasis.backup_daily = oasis.saver = true;
    oasis.reduced_motion = false;
    oasis.screen_off = 60;
    oasis.language[0] = 0;
    drop_open = DROP_NONE;
    modal = NONE;
}
/* And with what is switched off at first switched on, for the rows and notes that brings. */
static void settings_more(void) {
    if (oasis_wifi) {
        oasis_wifi->set_on(true);
        oasis_wifi->join("Home", NULL);
    }
    if (oasis_bt) {
        OasisBtDevice d[4];
        oasis_bt->set_on(true);
        if (oasis_bt->paired(d, 4) > 0)
            oasis_bt->connect(d[0].mac);
    }
    for (int i = 0; oasis_services && i < SERVICES; i++)
        oasis_services->set(i, true);
    oasis.wifi_sync = oasis_wifisync != NULL;
    oasis_wifisync_demo_running(oasis.wifi_sync);
    for (int i = 0; i < 5; i++) /* the radios come up */
        parity_wait(1000, 250);
    lib->organize_set(LIB_ORG_SPLIT_ARTISTS, true);
    lib->organize_set(LIB_ORG_SPLIT_GENRES, true);
    oasis.bottom_player = oasis.next_bar = false;
    oasis.reduced_motion = true;
    oasis.keys_select = true;
}
static void settings_less(void) {
    lib->organize_set(LIB_ORG_SPLIT_ARTISTS, false);
    lib->organize_set(LIB_ORG_SPLIT_GENRES, false);
    oasis_wifisync_demo_running(false);
}
/* Pages that are not settings, though a setting's page leads to them. */
static bool settings_leaves(int page) {
    static const int NOT[] = {HOME, MUSIC, ALBUMS, ARTISTS, ALBUM, PLAYLISTS, PLAYLIST, TRACKS, FAVORITES, PLAYER, QUEUE, LYRICS, FILES,
                              FILE_WORDS, FILE_PICTURE, SEARCH, SEARCH_ALL, ALL_ARTISTS, GENRES, GENRE, MOST_PLAYED, HISTORY, TRACK_DETAILS,
                              AUDIOBOOKS, BOOK, BOOK_SHELF, PODCASTS, SHOW, COVER_FLOW_PAGE, RECENTLY_ADDED, NAME_PLAYLIST,
                              /* and the tools whose own pages the new layout leaves as they are */
                              BAND_PAGE, PARAM_VALUE_PAGE, SOUND_PRESETS, STATS_PAGE, DUPLICATES_PAGE, SET_LICENSES};
    for (size_t i = 0; i < sizeof(NOT) / sizeof(NOT[0]); i++)
        if (page == NOT[i])
            return true;
    return false;
}
typedef struct {
    int action, value, y;
    bool answers, chevron, slider;
    char on; /* 'y', 'n' or '-' */
    char words[4][200];
    int count;
} SettingSeen;
static void settings_words_of(lv_obj_t *o, SettingSeen *s) {
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *c = lv_obj_get_child(o, (int32_t)i);
        if (lv_obj_check_type(c, &lv_label_class) && !lv_obj_is_hidden(c) && s->count < 4 && lv_label_get_text(c)[0])
            snprintf(s->words[s->count++], sizeof(s->words[0]), "%s", lv_label_get_text(c));
        else if (lv_obj_check_type(c, &lv_image_class) && lv_image_get_src(c) == &icon_small_images[IC_CHEVRON])
            s->chevron = true;
        else if (lv_obj_get_width(c) == 52 && lv_obj_get_height(c) == 32 && lv_obj_get_child_count(c) == 1)
            s->on = lv_obj_get_x(lv_obj_get_child(c, 0)) > 12 ? 'y' : 'n';
        else
            settings_words_of(c, s);
    }
}
static bool settings_bound(lv_obj_t *o, SettingSeen *s) {
    for (uint32_t i = 0; i < lv_obj_get_event_count(o); i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(o, i);
        if (lv_event_dsc_get_cb(d) == event) {
            uintptr_t u = (uintptr_t)lv_event_dsc_get_user_data(d);
            s->action = (int)(u >> 24);
            s->value = (int)(u & 0xffffff) - 1;
            return true;
        }
    }
    return false;
}
#define SETTINGS_SEEN 120
static SettingSeen settings_seen[SETTINGS_SEEN];
static int settings_seen_count;
/* What answers a tap in the page, top to bottom; a paragraph and a heading as they come. */
static void settings_look(lv_obj_t *o, int depth_now) {
    for (uint32_t i = 0; i < lv_obj_get_child_count(o) && settings_seen_count < SETTINGS_SEEN; i++) {
        lv_obj_t *c = lv_obj_get_child(o, (int32_t)i);
        if (lv_obj_is_hidden(c))
            continue;
        SettingSeen s = {.on = '-'};
        lv_area_t a;
        lv_obj_get_coords(c, &a);
        s.y = a.y1;
        s.slider = lv_obj_check_type(c, &lv_slider_class);
        s.answers = settings_bound(c, &s);
        if (lv_obj_check_type(c, &lv_label_class)) {
            if (lv_label_get_text(c)[0])
                snprintf(s.words[s.count++], sizeof(s.words[0]), "%s", lv_label_get_text(c));
        } else if (s.answers)
            settings_words_of(c, &s);
        if (s.answers || s.slider || s.count)
            settings_seen[settings_seen_count++] = s;
        if (!s.answers && !s.slider && depth_now < 6)
            settings_look(c, depth_now + 1);
    }
}
static void settings_page_seen(int page, int id) {
    settings_seen_count = 0;
    parity_at(page, id);
    settings_look(body, 0);
}
/* Every settings page of the player as it stands, from Settings down, each once. */
#define SETTINGS_ROUTES 160
static int settings_dump(FILE *out) {
    static struct {
        int page, id, from;
        char by[80];
    } todo[SETTINGS_ROUTES];
    int count = 1, lines = 0;
    todo[0].page = SETTINGS;
    todo[0].id = -1;
    todo[0].from = -1;
    snprintf(todo[0].by, sizeof(todo[0].by), "Settings");
    for (int at = 0; at < count; at++) {
        static Model before;
        static SettingSeen rows[SETTINGS_SEEN];
        before = oasis;
        settings_page_seen(todo[at].page, todo[at].id);
        int n = settings_seen_count;
        memcpy(rows, settings_seen, sizeof(rows));
        for (int i = 0; i < n; i++) {
            const SettingSeen *r = &rows[i];
            if (!r->answers && !r->slider)
                fprintf(out, "%s\t%s\t%s\n", todo[at].by, "words", r->words[0]);
            else {
                /* a choice with no room beside its name is over the line under it: the two as where it has the room */
                const char *under = strchr(r->words[1], '\n');
                int choice = under ? (int)(under - r->words[1]) : 0;
                fprintf(out, "%s\t%s\t%s\t%s\t%.*s\t%c\t%d\t%d\n", todo[at].by, r->slider ? "slider" : "row", r->words[0], under ? under + 1 : r->words[1],
                        under ? choice : (int)sizeof(r->words[2]), under ? r->words[1] : r->words[2], r->on, r->action, r->value);
            }
            lines++;
            if (!r->answers || !r->chevron || !r->count)
                continue;
            parity_at(todo[at].page, todo[at].id);
            action(r->action, r->value);
            Route to = route;
            bool sheet_up = modal != NONE;
            oasis = before;
            modal = NONE;
            pending = false;
            if (sheet_up || settings_leaves(to.page) || (to.page == todo[at].page && to.id == todo[at].id))
                continue;
            bool there = false;
            for (int k = 0; k < count && !there; k++)
                there = todo[k].page == to.page && todo[k].id == to.id;
            if (there || count == SETTINGS_ROUTES)
                continue;
            todo[count].page = to.page;
            todo[count].id = to.id;
            todo[count].from = at;
            snprintf(todo[count++].by, sizeof(todo[0].by), "%s", r->words[0]);
        }
    }
    return lines;
}
static void settings_dump_all(const char *folder) {
    settings_world_begin();
    for (int p = 0; p < SETTINGS_PLAYERS; p++) {
        char path[300];
        snprintf(path, sizeof(path), "%s/%s.txt", folder, SETTINGS_ON[p].file);
        FILE *f = fopen(path, "w");
        assert(f);
        settings_as(p);
        int lines = settings_dump(f);
        fputs("== with more of it on\n", f);
        settings_more();
        lines += settings_dump(f);
        settings_less();
        fclose(f);
        printf("OASIS_SETTINGS_DUMP %s %d\n", SETTINGS_ON[p].file, lines);
        settings_world_end();
    }
}
static char *settings_dumped(void) { /* freed by the caller; fmemopen is newer than the F28's glibc */
    char *text = NULL;
    size_t size = 0;
    FILE *f = open_memstream(&text, &size);
    assert(f);
    settings_dump(f);
    fclose(f);
    return text;
}
/* The list itself: what every player's must hold, or it is the list that is wrong. */
static void settings_dump_check(void) {
    static const char *const MUST[] = {"Gapless playback", "Sleeves slider", "Lyrics and pictures in Files", "Stop at about 80%", "Lock buttons when dark", "Reset all settings", "Log to the card",
                                       "Skip back", "Rewind after a pause"};
    settings_world_begin();
    settings_as(1); /* the R1 */
    char *text = settings_dumped();
    for (size_t i = 0; i < sizeof(MUST) / sizeof(MUST[0]); i++) {
        char row[80];
        int found = 0, times = i >= 7 ? 2 : 1; /* a book's and an episode's */
        snprintf(row, sizeof(row), "\trow\t%s\t", MUST[i]);
        for (const char *at = text; (at = strstr(at, row)); at++)
            found++;
        if (found != times)
            printf("OASIS_SETTINGS_LIST %s: %d times\n", MUST[i], found);
        assert(found == times);
    }
    free(text);
    settings_world_end();
    puts("OASIS_SETTINGS_LIST_OK");
}
/* ---- Nothing is lost: each setting of tools/settings-before is there still, once, as it stood ---- */
#define LISTED 800
typedef struct {
    char by[80], name[120], value[200];
    int action, number;
    char on;
    bool taken;
} SettingListed;
typedef struct {
    SettingListed row[LISTED];
    int count;
} SettingList;
/* One tab-separated field; an empty one is a field too. */
static char *list_field(char **at) {
    char *field = *at, *tab = field ? strchr(field, '\t') : NULL;
    if (tab)
        *tab = 0;
    *at = tab ? tab + 1 : NULL;
    return field ? field : (char *)"";
}
static void settings_read(const char *from, SettingList *l) {
    char text[900];
    l->count = 0;
    while (*from) {
        size_t length = strcspn(from, "\n");
        assert(length < sizeof(text));
        memcpy(text, from, length);
        text[length] = 0;
        from += length + (from[length] == '\n');
        text[strcspn(text, "\r")] = 0;
        char *at = text, *by = list_field(&at), *kind = list_field(&at);
        if (strcmp(kind, "row") && strcmp(kind, "slider"))
            continue;
        assert(l->count < LISTED);
        SettingListed *r = &l->row[l->count++];
        memset(r, 0, sizeof(*r));
        snprintf(r->by, sizeof(r->by), "%s", by);
        snprintf(r->name, sizeof(r->name), "%s", list_field(&at));
        snprintf(r->value, sizeof(r->value), "%s", list_field(&at));
        const char *more = list_field(&at);
        r->on = list_field(&at)[0];
        r->action = atoi(list_field(&at));
        if (r->action == A_DROPDOWN && more[0]) /* with a line under its name: the choice after it */
            snprintf(r->value, sizeof(r->value), "%s", more);
        r->number = atoi(list_field(&at));
    }
}
/* What the new layout does to a name: gone, or another's. */
static const char *settings_named(const SettingListed *r) {
    if (r->action == A_PAGE && !strcmp(r->name, "Library scan"))
        return "Scan and folders";
    if (r->action == A_PAGE && !strcmp(r->name, "Controls"))
        return "Buttons";
    if ((r->action == A_PAGE || r->action == A_SERVICE_PAGE) && (!strcmp(r->name, "Music settings") || !strcmp(r->name, "Audiobooks") || !strcmp(r->name, "Podcasts")))
        return NULL;
    if (r->action == A_SHORTCUT && r->number == NAV_MUSIC_SETTINGS) /* Customize Home's row, gone with the page */
        return NULL;
    return r->name;
}
/* A row opening one of the new pages: Now Playing's and Albums' names were a page's before. */
static bool settings_new_page(const SettingListed *r) { return r->action == A_SERVICE_PAGE && r->number >= SE_ACT; }
static int settings_compare(const char *file, SettingList *was, SettingList *now, bool whole) {
    static const struct {
        const char *name, *page;
    } WANTED[] = {{"Gapless playback", "Music playback"}, {"DSD output", "Output and DAC"}, {"Equalizer", "Equalizers"}, {"Volume limit", "Volume and replay gain"},
                  {"Resume where you left off", "Music playback"}, {"Track opens Now Playing", "Now Playing"}, {"Show category counts", "Music page"},
                  {"Show track lengths", "Albums and artists"}, {"Album order", "Albums"}, {"Artist page header", "Artists"}, {"Sleeves slider", "Sleeves"},
                  {"AirPlay", "Play from other apps"}, {"Pick music", "Sync"}, {"Format card", "Card"}, {"Lock buttons when dark", "Buttons"}};
    int wrong_ones = 0;
    for (int i = 0; i < was->count; i++) {
        SettingListed *w = &was->row[i];
        const char *name = settings_named(w);
        if (!name)
            continue;
        SettingListed *got = NULL;
        for (int k = 0; k < now->count && !got; k++) {
            SettingListed *n = &now->row[k];
            /* a page's row has the page's number, which moves, and one of a new page an action of its own */
            bool same = !strcmp(n->name, name) && n->on == w->on && !n->taken &&
                        ((n->action == w->action && (n->number == w->number || w->action == A_PAGE)) || (w->action == A_PAGE && settings_new_page(n)));
            if (same)
                got = n;
        }
        if (!got || (w->action == A_DROPDOWN && strcmp(got->value, w->value))) {
            printf("OASIS_SETTING_LOST %s %s: %s, %s %c %d %d%s%s\n", file, w->name, w->by, w->value, w->on, w->action, w->number, got ? ", now " : "", got ? got->value : "");
            wrong_ones++;
        } else
            got->taken = true;
    }
    for (int k = 0; k < now->count; k++) {
        SettingListed *n = &now->row[k];
        if (whole && !n->taken && !settings_new_page(n)) {
            printf("OASIS_SETTING_TWICE %s %s: %s, %d %d\n", file, n->name, n->by, n->action, n->number);
            wrong_ones++;
        }
        for (size_t i = 0; i < sizeof(WANTED) / sizeof(WANTED[0]); i++)
            if (!strcmp(n->name, WANTED[i].name) && strcmp(n->by, WANTED[i].page) && strcmp(n->by, n->name) && strcmp(n->by, "Quick controls") && strcmp(n->by, "Home") && strcmp(n->by, "Categories")) {
                printf("OASIS_SETTING_PLACE %s %s: %s, wanted %s\n", file, n->name, n->by, WANTED[i].page);
                wrong_ones++;
            }
    }
    return wrong_ones;
}
static void settings_nothing_lost(void) {
    static SettingList was, now;
    static char text[1 << 18];
    int wrong_ones = 0;
    char folder[400];
    const char *given = getenv("OASIS_SETTINGS_BEFORE"), *here = __FILE__, *slash = strrchr(here, '/');
    snprintf(folder, sizeof(folder), "%.*s/../tools/settings-before", slash ? (int)(slash - here) : 1, slash ? here : ".");
    if (given)
        snprintf(folder, sizeof(folder), "%s", given);
    for (int p = 0; p < SETTINGS_PLAYERS; p++) {
        char path[500];
        snprintf(path, sizeof(path), "%s/%s.txt", folder, SETTINGS_ON[p].file);
        FILE *f = fopen(path, "r");
        if (!f) { /* on a player, or built elsewhere: said, not passed over */
            printf("OASIS_SETTINGS_BEFORE_NOT_HERE %s\n", path);
            return;
        }
        size_t size = fread(text, 1, sizeof(text) - 1, f);
        fclose(f);
        text[size] = 0;
        char *more = strstr(text, "== with more of it on\n");
        assert(more);
        *more = 0;
        more += strlen("== with more of it on\n");
        settings_world_begin();
        settings_as(p);
        for (int part = 0; part < 2; part++) {
            if (part)
                settings_more();
            char *half = settings_dumped();
            settings_read(part ? more : text, &was);
            settings_read(half, &now);
            free(half);
            assert(was.count > (part ? 20 : 300)); /* the second part has only what the first had not */
            wrong_ones += settings_compare(SETTINGS_ON[p].file, &was, &now, !part);
        }
        settings_less();
        settings_world_end();
    }
    assert(!wrong_ones);
    puts("OASIS_SETTINGS_NOTHING_LOST");
}
/* Covers being made while Settings is open: Scan and folders' row says so at every size, comes and goes by itself with the
 * place on the page kept, and a page with a drop-down open is left alone. */
static void settings_covers_under_way(void) {
    extern int demo_art_done, demo_art_total;
    extern bool demo_art_making;
    int cut = 0;
    for (int d = 0; d < parity_sizes(); d++) {
        test_device(PARITY_ON[d].device);
        oasis_update(38);
        parity_at(SETTINGS, -1);
        lv_obj_scroll_to_y(body, 90, LV_ANIM_OFF);
        demo_art_done = 312, demo_art_total = 848, demo_art_making = true;
        parity_wait(1100, 100);
        lv_obj_t *words = find_text(body, "Making covers, 312 of 848");
        if (!words)
            words = find_text(body, "Covers: 36%");
        assert(words && find_text(lv_obj_get_parent(words), "Scan and folders") && lv_obj_get_scroll_y(body) == 90);
        cut += cut_labels(body, PARITY_ON[d].name) + narrow_overflow_in(lv_screen_active(), PARITY_ON[d].name, 0);
        demo_art_done = 848;
        parity_wait(1100, 100);
        demo_art_making = false;
        parity_wait(1100, 100);
        assert(!find_part(body, "covers") && !find_part(body, "Covers") && lv_obj_get_scroll_y(body) == 90);
        demo_art_total = demo_art_done = 0;
        drop_open = DROP_CROSSFADE;
        parity_at(SET_PAGE, SP_PLAYING);
        lv_obj_scroll_to_y(body, 120, LV_ANIM_OFF);
        lv_obj_t *page = root;
        demo_art_done = 312, demo_art_total = 848, demo_art_making = true;
        parity_wait(1100, 100);
        demo_art_total = demo_art_done = 0, demo_art_making = false;
        parity_wait(1100, 100);
        assert(root == page && drop_open == DROP_CROSSFADE && lv_obj_get_scroll_y(body) == 120 && find_text(body, "12 seconds"));
        drop_open = DROP_NONE;
    }
    assert(!cut);
    puts("OASIS_SETTINGS_COVERS_OK");
}
/* ---- The "i" beside a heading, its sheet, and the V1's keys in it ---- */
static const SetAbout ABOUT_TEST[] = {
    {"volume-limit", "Volume limit", {"The volume can't be raised past these, from the buttons or the screen."}},
    {"balance", "Channel balance", {"Leaning one way turns the other side down, so nothing clips."}},
    {"lineout", "Line out", {"The jack at a fixed full level, for an amplifier"}},
};
static const SetAbout ABOUT_LONG[] = {
    {"a", "Volume", {"Added to every track's replay gain, before its peak keeps it from clipping. Tracks without replay gain are left as they are.",
                     "A rescan starts at once, on battery too, and waits for a charge under 20%. It takes time: measuring everything takes about a day for 10,000 tracks."}},
    {"b", "Channel balance", {"Shown when the screen wakes, with the time and what is playing. Swipe up or tap to carry on. Pictures come from a folder called Screensaver at the top of the card, JPEG or PNG, one at random each time."}},
    {"c", "Line out", {"Kept beside the library and used as the tags would be. Your music files are not changed.",
                       "Backups are in the Oasis Backups folder on the card. Copy one to a computer or another card to keep it safe from this one."}},
    {"d", "Volume limit", {"Key lock on the Fn slider turns the other buttons off until the slider is moved again. Holding power still opens the power menu."}},
};
static lv_obj_t *about_test_card, *about_test_row;
/* A page of three sections, the first two with an i, drawn in Settings' place. */
static void about_test_page(const char *caps, const char *title, const SetAbout *a, int n) {
    parity_at(SETTINGS, -1);
    select_clear();
    lv_obj_clean(body);
    about_count = 0;
    int y = about_heading(body, caps, title, 0, a, n);
    Group g = group(body, y);
    about_test_card = g.card;
    about_test_row = grow(&g, IC_VOLUME, T("Volume limit"), NULL, END_CHEVRON, false, NULL, A_PAGE, VOLUME_LIMIT_PAGE);
    grow(&g, IC_VOLUME, T("Channel balance"), NULL, END_CHEVRON, false, NULL, A_PAGE, BALANCE_PAGE);
    y = about_heading(body, caps, title, group_end(&g), a, n);
    g = group(body, y);
    grow(&g, IC_VOLUME, T("Replay gain"), NULL, END_CHEVRON, false, NULL, A_PAGE, REPLAY_GAIN_PAGE);
    y = about_heading(body, caps, title, group_end(&g), NULL, 0);
    g = group(body, y);
    grow(&g, IC_VOLUME, T("Crossfade"), NULL, END_CHEVRON, false, NULL, A_PAGE, SET_ABOUT);
    group_end(&g);
    lv_obj_update_layout(root);
}
/* The i's of the page, in order. */
static int about_buttons(lv_obj_t *o, lv_obj_t **out, int n, int max) {
    if (about_place(o) >= 0 && n < max)
        out[n++] = o;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
        n = about_buttons(lv_obj_get_child(o, (int32_t)i), out, n, max);
    return n;
}
static void check_about_target(void) {
    for (int d = 0; d < parity_sizes(); d++)
        for (int large = 0; large < 4; large++) {
            test_device(PARITY_ON[d].device);
            oasis.large_text = large & 1;
            oasis.large_controls = large & 2;
            about_test_page("VOLUME", "Volume", ABOUT_TEST, 3);
            lv_obj_t *b[4];
            int n = about_buttons(body, b, 0, 4), side = oasis.large_controls ? 48 : 40;
            assert(n == 2);
            lv_area_t a, card, page, row;
            lv_obj_get_coords(body, &page);
            for (int i = 0; i < n; i++) {
                lv_obj_get_coords(b[i], &a);
                assert(a.x2 - a.x1 + 1 >= side && a.y2 - a.y1 + 1 >= side && a.y1 >= page.y1 && a.x2 <= page.x2);
                assert(find_text(b[i], "About Volume") && lv_obj_is_hidden(find_text(b[i], "About Volume")));
            }
            lv_obj_get_coords(b[0], &a);
            lv_obj_get_coords(about_test_card, &card);
            assert(a.y2 < card.y1);
            lv_obj_get_coords(b[1], &a); /* clear of the last row of the card over it */
            lv_obj_get_coords(lv_obj_get_child(about_test_card, -1), &row);
            assert(a.y1 > row.y2 && find_text(body, "VOLUME"));
        }
    oasis.large_text = oasis.large_controls = false;
}
static void check_about_fits(void (*capture)(const char *)) {
    static const struct {
        const char *caps, *title;
    } HEADS[] = {{"TRACKS WITHOUT REPLAY GAIN", "Replay gain"}, {"LOCKED WITH THE SCREEN OFF", "Replay gain"}, {"DSD GAIN COMPENSATION", "Gain"},
                 {"AUDIOBOOKS AND PODCASTS", "Replay gain"}};
    int cut = 0;
    char where[80];
    for (int d = 0; d < parity_sizes(); d++)
        for (int l = -1; l < WORD_LANGUAGE_COUNT; l++)
            for (int large = 0; large < 2; large++)
                for (size_t h = 0; h < sizeof(HEADS) / sizeof(HEADS[0]); h++) {
                    test_device(PARITY_ON[d].device);
                    word_language = l < 0 ? NULL : &WORD_LANGUAGES[l];
                    oasis.large_text = oasis.large_controls = large;
                    about_test_page(HEADS[h].caps, HEADS[h].title, ABOUT_TEST, 3);
                    snprintf(where, sizeof(where), "about %s %s large=%d", PARITY_ON[d].name, l < 0 ? "en" : WORD_LANGUAGES[l].code, large);
                    cut += cut_labels(body, where) + narrow_overflow_in(lv_screen_active(), where, 0);
                    lv_obj_t *b[4], *words = find_text(body, T(HEADS[h].caps));
                    assert(about_buttons(body, b, 0, 4) == 2 && words);
                    lv_area_t t, page, i, w;
                    lv_obj_get_coords(b[0], &t);
                    lv_obj_get_coords(body, &page);
                    lv_obj_get_coords(lv_obj_get_child(b[0], -1), &i);
                    lv_obj_get_coords(words, &w);
                    lv_point_t size;
                    lv_text_get_size(&size, lv_label_get_text(words), tiny, lv_obj_get_style_text_letter_space(words, 0), 0, lv_obj_get_width(words),
                                     LV_TEXT_FLAG_NONE);
                    if (t.x2 > page.x2 || i.x1 < w.x1 + size.x || size.y > lv_obj_get_height(words)) {
                        printf("OASIS_CUT %s: %s under its i\n", where, lv_label_get_text(words));
                        cut++;
                    }
                }
    word_language = NULL;
    oasis.large_text = oasis.large_controls = false;
    assert(!cut);
    test_device("V1");
    about_test_page("VOLUME", "Volume", ABOUT_TEST, 3);
    lv_refr_now(NULL);
    capture("settings-v1-heading.ppm");
}
static void check_about_sheet(void (*capture)(const char *)) {
    char where[80];
    int cut = 0;
    for (int d = 0; d < parity_sizes(); d++)
        for (int large = 0; large < 2; large++)
            for (int longer = 0; longer < 2; longer++) {
                test_device(PARITY_ON[d].device);
                oasis.large_text = oasis.large_controls = large;
                about_test_page("VOLUME", "Volume", longer ? ABOUT_LONG : ABOUT_TEST, longer ? 4 : 3);
                lv_obj_t *b[4];
                about_buttons(body, b, 0, 4);
                lv_obj_send_event(b[0], LV_EVENT_SHORT_CLICKED, NULL);
                oasis_update(38);
                lv_anim_delete(sheet, sheet_y);
                lv_obj_set_y(sheet, sheet_top_now);
                assert(modal == ABOUT_SHEET && sheet && find_text(sheet, "Volume") && about_words_box);
                lv_obj_update_layout(sheet);
                lv_area_t s, x, w;
                lv_obj_get_coords(sheet, &s);
                assert(s.y1 >= 32 && s.y2 <= SCREEN_H - 8 && lv_obj_get_height(sheet) <= SCREEN_H - 40);
                lv_obj_t *one = find_text(sheet, longer ? "Channel balance" : "Volume limit"), *two = find_text(sheet, longer ? "Line out" : "Channel balance"),
                         *three = find_text(sheet, longer ? "Volume limit" : "Line out");
                assert(one && two && three && lv_obj_get_style_text_font(one, 0) == caption);
                assert(lv_obj_get_y(one) < lv_obj_get_y(two) && lv_obj_get_y(two) < lv_obj_get_y(three));
                assert(find_part(sheet, longer ? "about a day for 10,000 tracks." : "so nothing clips."));
                if (longer) /* the section's own name is the sheet's title: not said twice */
                    assert(!find_text(about_words_box, "Volume"));
                lv_obj_t *close = find_action(sheet, A_CLOSE);
                lv_obj_get_coords(close, &x);
                lv_obj_get_coords(about_words_box, &w);
                assert(x.y2 < w.y1 && w.y2 <= s.y2);
                int room = lv_obj_get_scroll_bottom(about_words_box);
                if (longer && SCREEN_H <= 480) {
                    assert(room > 0);
                    lv_obj_scroll_by_bounded(about_words_box, 0, -10000, LV_ANIM_OFF);
                    lv_obj_update_layout(sheet);
                    lv_area_t again;
                    lv_obj_get_coords(close, &again);
                    assert(again.y1 == x.y1 && lv_obj_get_scroll_bottom(about_words_box) <= 0);
                    lv_obj_scroll_to_y(about_words_box, 0, LV_ANIM_OFF);
                } else if (!longer) /* the V1's 320 has no room for even these */
                    assert(room <= 0 || SCREEN_H == 320);
                snprintf(where, sizeof(where), "about-sheet %s large=%d long=%d", PARITY_ON[d].name, large, longer);
                cut += cut_labels(sheet, where) + narrow_overflow_in(lv_screen_active(), where, 0);
                if (!large) {
                    snprintf(where, sizeof(where), "settings-%s-about%s.ppm", PARITY_ON[d].name, longer ? "-long" : "");
                    lv_refr_now(NULL);
                    capture(where);
                }
                action(A_CLOSE, 0);
                oasis_update(38);
            }
    oasis.large_text = oasis.large_controls = false;
    assert(!cut);
}
static bool about_lit(lv_obj_t *o) {
    lv_area_t a;
    lv_obj_update_layout(lv_layer_top());
    lv_obj_get_coords(o, &a);
    return select_shown && !select_back && select_mark && lv_obj_get_y(select_mark) == a.y1;
}
static void check_about_keys(void) {
    test_device("V1");
    oasis.keys_select = true;
    about_test_page("VOLUME", "Volume", ABOUT_LONG, 4);
    lv_obj_t *b[4];
    about_buttons(body, b, 0, 4);
    oasis_key(OASIS_KEY_NEXT);
    assert(about_lit(about_test_row));
    oasis_key(OASIS_KEY_PREV);
    assert(about_lit(b[0]));
    assert(oasis_selecting());
    int track = lib->now_track();
    oasis_key(OASIS_KEY_PLAY);
    oasis_update(38);
    assert(modal == ABOUT_SHEET && oasis_selecting());
    lv_obj_update_layout(sheet);
    int step = lv_obj_get_height(about_words_box) * 3 / 4;
    oasis_key(OASIS_KEY_PREV); /* at its start already */
    assert(lv_obj_get_scroll_y(about_words_box) == 0);
    oasis_key(OASIS_KEY_NEXT);
    assert(lv_obj_get_scroll_y(about_words_box) == step);
    for (int i = 0; i < 30; i++)
        oasis_key(OASIS_KEY_NEXT);
    assert(lv_obj_get_scroll_bottom(about_words_box) == 0 && modal == ABOUT_SHEET);
    oasis_key(OASIS_KEY_PREV);
    assert(lv_obj_get_scroll_bottom(about_words_box) == step);
    assert(lib->now_track() == track);
    oasis_key_remote = true;
    assert(!oasis_selecting());
    oasis_key(OASIS_KEY_NEXT);
    oasis_key_remote = false;
    assert(lib->now_track() != track && modal == ABOUT_SHEET && lv_obj_get_scroll_bottom(about_words_box) == step);
    pending = false; /* the page stays the test's */
    bool playing = lib->playing();
    oasis_key(OASIS_KEY_PLAY);
    assert(modal == NONE && lib->playing() == playing);
    pending = false;
    oasis_update(38);
    about_buttons(body, b, 0, 4);
    assert(!sheet && about_lit(b[0]));
    oasis_key(OASIS_KEY_PLAY); /* and Play held closes it, too: nothing of the page behind answers */
    oasis_update(38);
    assert(modal == ABOUT_SHEET);
    oasis_select_hold();
    assert(modal == NONE && route.page == SETTINGS);
    select_clear();
    oasis.keys_select = false;
    action(A_SERVICE_PAGE, SE_ABOUT);
    assert(modal == ABOUT_SHEET && !oasis_selecting()); /* the trial off: the keys are the track's */
    oasis_update(38); /* something behind it changes: it is drawn again where it was */
    lv_obj_update_layout(sheet);
    lv_obj_scroll_to_y(about_words_box, 30, LV_ANIM_OFF);
    int was_at = lv_obj_get_scroll_y(about_words_box);
    lv_obj_t *was = sheet;
    pending = true;
    oasis_update(38);
    lv_obj_update_layout(sheet);
    assert(was_at > 0 && sheet != was && modal == ABOUT_SHEET && lv_obj_get_scroll_y(about_words_box) == was_at);
    action(A_CLOSE, 0);
}
static void check_about_closes(void) {
    test_device("RS2 II");
    for (int how = 0; how < 3; how++) {
        oasis.reduced_motion = how == 2;
        about_test_page("VOLUME", "Volume", ABOUT_TEST, 3);
        lv_obj_t *page = root;
        action(A_SERVICE_PAGE, SE_ABOUT + 1);
        oasis_update(38);
        assert(modal == ABOUT_SHEET && sheet && root == page); /* the page under it is not drawn again */
        assert((lv_anim_get(sheet, sheet_y) != NULL) == (how != 2));
        if (how == 0)
            lv_obj_send_event(find_action(sheet, A_CLOSE), LV_EVENT_SHORT_CLICKED, NULL);
        else if (how == 1)
            lv_obj_send_event(backdrop, LV_EVENT_SHORT_CLICKED, NULL);
        else
            action(A_BACK, 0);
        oasis_update(38);
        assert(modal == NONE && !sheet && route.page == SETTINGS && root == page);
    }
    oasis.reduced_motion = false;
}
static void check_about(void (*capture)(const char *)) {
    settings_world_begin();
    settings_as(0);
    check_about_target();
    check_about_fits(capture);
    check_about_sheet(capture);
    check_about_keys();
    check_about_closes();
    settings_world_end();
    test_device("RS2 II");
    parity_at(HOME, -1);
    puts("OASIS_SETTINGS_ABOUT_OK target fits sheet keys closes");
}
/* On the V1 a setting is its name alone: what the line under it says on the others is the first of its words in the "i". Only what keeps a setting from working is said on the row. */
static void settings_v1_one_line(void) {
    SetFacts f, wide;
    settings_world_begin();
    settings_as(6);
    set_facts(&f);
    wide = f;
    wide.pocket = false; /* the words the others have */
    int lines = 0;
    for (int page = SP_FIRST; page < SP_COUNT; page++) {
        SetSection s[12];
        int n = set_sections((SetPage)page, &f, s, 12);
        parity_at(page == SP_FIRST ? SETTINGS : SET_PAGE, page == SP_FIRST ? -1 : page);
        for (int i = 0; i < n; i++)
            for (int k = 0; k < s[i].count; k++) {
                const char *why = set_why(s[i].rows[k], &f), *line = set_line(s[i].rows[k], &wide);
                assert(!why || find_text(body, why));
                if (line && !why) {
                    lines++;
                    assert(!find_text(body, line));
                }
            }
    }
    assert(lines > 15);
    settings_world_end();
    puts("OASIS_SETTINGS_V1_OK");
}
/* ---- No paragraph on a settings page (rule 1): outside the "i" and a drop-down, words of more than 40 characters are only
 * what keeps a setting from working, what is under way, what an empty page needs, or what is asked before it is done ---- */
#define NOTE_LONG 40
static int utf8_length(const char *s) {
    int n = 0;
    for (; *s; s++)
        n += (*s & 0xC0) != 0x80;
    return n;
}
static const char *const NOTES_KEPT[] = {
    "Last run: ",                        /* a scan's, as things are */
    "The demo cannot be a USB DAC",      /* in place of the page */
    "A music-first interface for the ",  /* what Oasis Core is */
    "Minimum phase slow roll-off low ",  /* a filter's name */
};
static int long_notes(lv_obj_t *o, const char *where) {
    int found = 0;
    for (uint32_t i = 0; o && i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *c = lv_obj_get_child(o, (int32_t)i);
        if (lv_obj_is_hidden(c))
            continue;
        if (lv_obj_check_type(c, &lv_label_class)) {
            const char *t = lv_label_get_text(c);
            bool kept = utf8_length(t) <= NOTE_LONG || strstr(t, " · "); /* how a row stands, a part after a part */
            for (size_t k = 0; !kept && k < sizeof(NOTES_KEPT) / sizeof(NOTES_KEPT[0]); k++)
                kept = !strncmp(t, NOTES_KEPT[k], strlen(NOTES_KEPT[k]));
            if (!kept)
                printf("OASIS_NOTE %s: %s\n", where, t), found++;
        }
        found += long_notes(c, where);
    }
    return found;
}
/* What the pages with rows of their own have to say (settings_words.c), and which of it a page's "i" has said so far. */
static struct {
    const char *section;
    bool said;
} own_said[SET_WORDS];
static int own_said_count;
static void own_words_seen(bool pocket) {
    static SetWord w[SET_WORDS];
    SetFacts f, wide;
    set_facts(&f);
    wide = f;
    wide.pocket = false;
    int n = set_words(&wide, w, SET_WORDS);
    for (int i = 0; i < n; i++) {
        SetAbout a[ABOUT_ITEMS];
        char page[40];
        snprintf(page, sizeof(page), "p-%.*s", (int)strcspn(w[i].section, "/"), w[i].section);
        if (set_page_of(page) != SP_COUNT)
            continue;
        if (pocket && w[i].line && !set_why(w[i].key, &f)) /* the V1's rows are one line on these too */
            assert(!find_text(body, w[i].line));
        if (!set_about(w[i].section, &f, a, ABOUT_ITEMS))
            continue;
        int at = 0;
        while (at < own_said_count && strcmp(own_said[at].section, w[i].section))
            at++;
        if (at == own_said_count)
            own_said[own_said_count++].section = w[i].section;
        for (int k = 0; k < about_count; k++)
            if (!strcmp(abouts[k].title, w[i].title) && !strcmp(abouts[k].items[0].text[0], a[0].text[0]))
                own_said[at].said = true;
    }
}
/* The pages that make their own rows, after the map's. */
static const struct {
    int page;
    const char *name;
    int id; /* past one: 0 is none */
} SETTINGS_OWN[] = {{SERVICE_PAGE, "airplay", SERVICE_AIRPLAY + 1}, {SERVICE_PAGE, "dlna", SERVICE_DLNA + 1}, {SERVICE_PAGE, "transfer", SERVICE_TRANSFER + 1},
           {SET_DISPLAY, "display"}, {SET_CONTROLS, "buttons"}, {SET_POWER, "power"}, {LIBRARY_PAGE, "scan"}, {BACKUP_PAGE, "backup"},
           {ORGANIZE_PAGE, "organize"}, {SET_CLOCK, "clock"}, {SET_QUICK, "quick"}, {CUSTOM_HOME, "home"}, {REPLAY_GAIN_PAGE, "rg"},
           {VOLUME_LIMIT_PAGE, "limit"}, {BALANCE_PAGE, "balance"}, {CONVERTER_PAGE, "dac"}, {DARWIN, "darwin"}, {SET_DAC, "usbdac"},
           {WIFI_PAGE, "wifi"}, {BT_PAGE, "bt"}, {WIFI_SYNC_PAGE, "wifi-sync"}, {PICK_PAGE, "pick"}, {SET_ABOUT, "about"}, {KEYBOARD_PAGE, "keyboard"},
           {SAVER_PAGE, "saver"}, {LOGO_PAGE, "logo"}, {FILTERS, "filters"}, {SEPARATORS_PAGE, "genre-marks"}, {SEPARATORS_PAGE, "artist-marks", 1}, {UNSPLIT_PAGE, "unsplit"},
           {BT_RECEIVER, "bt-receiver"}, {SCREEN_OFF_PAGE, "screen-off"}, {DOUBLE_PAGE, "double"}, {LANGUAGE_PAGE, "language"}, {PLAYLIST_ORDER_PAGE, "playlist-order"},
           {STATS_PAGE, "statistics"}, {SCAN_LIST_PAGE, "scan-list"}, {FOLDERS_PAGE, "folders", 1}};
/* The last three, Statistics and the pages of folders, say something in a paragraph: only what looks for cut words opens them (D517, D518). */
#define SETTINGS_FIT_PAGES (SP_COUNT + (int)(sizeof(SETTINGS_OWN) / sizeof(SETTINGS_OWN[0])))
#define SETTINGS_PAGES (SETTINGS_FIT_PAGES - 3)
/* One of them, as the player has it now: its name, NULL where the player hasn't got it. */
static const char *settings_page_at(int i) {
    SetFacts f;
    SetSection s[12];
    set_facts(&f);
    if (i < SP_COUNT && !set_sections((SetPage)i, &f, s, 12))
        return NULL;
    const char *name = i < SP_COUNT ? set_page_name((SetPage)i) : SETTINGS_OWN[i - SP_COUNT].name;
    parity_at(i >= SP_COUNT ? SETTINGS_OWN[i - SP_COUNT].page : i == SP_FIRST ? SETTINGS : SET_PAGE,
              i >= SP_COUNT ? SETTINGS_OWN[i - SP_COUNT].id - 1 : i == SP_FIRST ? -1 : i);
    lv_obj_update_layout(root);
    return name[0] ? name : "first";
}
/* Every page of the map on every player, and those that make their own rows: for the eye with OASIS_SETTINGS_LOOK=1, and else for its paragraphs. */
static void settings_each_page(void (*capture)(const char *)) {
    int notes = 0;
    char name[80];
    settings_world_begin();
    for (int p = 0; p < SETTINGS_PLAYERS; p++) {
        SetFacts f;
        settings_as(p);
        set_facts(&f);
        for (int i = 0; i < SETTINGS_PAGES; i++) {
            const char *what = settings_page_at(i);
            if (!what)
                continue;
            if (!capture) {
                snprintf(name, sizeof(name), "%s %s", SETTINGS_ON[p].file, what);
                notes += long_notes(body, name);
                own_words_seen(f.pocket);
                continue;
            }
            int deep = lv_obj_get_scroll_bottom(body), seen = lv_obj_get_height(body);
            for (int part = 0; part < 6; part++) {
                lv_refr_now(NULL);
                snprintf(name, sizeof(name), "look-%s-%s-%d.ppm", SETTINGS_ON[p].file, what, part);
                capture(name);
                if ((part + 1) * seen >= deep + seen)
                    break;
                lv_obj_scroll_to_y(body, (part + 1) * seen, LV_ANIM_OFF);
            }
        }
    }
    settings_world_end();
    assert(!notes);
    if (capture)
        return;
    int unsaid = 0;
    for (int i = 0; i < own_said_count; i++) {
        /* these need a device, a computer, a sync under way or a real USB port: their own tests open them */
        static const char *const ELSEWHERE[] = {"btdevice/", "computer/", "syncdetails/", "picksend/", "usbdac/"};
        bool elsewhere = false;
        for (size_t k = 0; k < sizeof(ELSEWHERE) / sizeof(ELSEWHERE[0]); k++)
            elsewhere = elsewhere || !strncmp(own_said[i].section, ELSEWHERE[k], strlen(ELSEWHERE[k]));
        if (!own_said[i].said && !elsewhere)
            printf("OASIS_UNSAID %s\n", own_said[i].section), unsaid++;
    }
    assert(own_said_count > 25 && !unsaid);
    puts("OASIS_SETTINGS_NO_PARAGRAPHS");
}
/* Each "i" of the page shown, opened and closed: how many there are; seen() is called with each one open. */
static int settings_each_about(void (*seen)(const char *where, int which), const char *where) {
    lv_obj_t *b[16];
    int n = about_buttons(body, b, 0, 16);
    assert(n < 16);
    for (int k = 0; k < n; k++) {
        assert(about_buttons(body, b, 0, 16) == n); /* found again: closing may have drawn the page again */
        lv_obj_send_event(b[k], LV_EVENT_SHORT_CLICKED, NULL);
        oasis_update(38);
        assert(modal == ABOUT_SHEET && sheet);
        lv_anim_delete(sheet, sheet_y);
        lv_obj_set_y(sheet, sheet_top_now);
        lv_obj_update_layout(sheet);
        if (seen)
            seen(where, k);
        action(A_CLOSE, 0);
        oasis_update(38);
        assert(modal == NONE);
    }
    return n;
}
/* Settings all off their first values, as a settings file would have them: each switch turned, each number one on. A line
 * the reading refuses or puts right stays as it reads it. */
static void settings_all_changed(void) {
    static char first[PREFS_MAX], other[PREFS_MAX];
    assert(prefs_write(&oasis, first, sizeof(first)) > 0);
    size_t at = 0;
    for (const char *l = first; *l;) {
        size_t n = strcspn(l, "\n"), name = strcspn(l, "=");
        char *end = NULL;
        long v = name < n ? strtol(l + name + 1, &end, 10) : 0;
        bool number = end && end == l + n && end > l + name + 1, version = !strncmp(l, "version=", 8);
        if (number && !version)
            at += (size_t)snprintf(other + at, sizeof(other) - at, "%.*s=%ld\n", (int)name, l, v == 1 ? 0 : v + 1);
        else
            at += (size_t)snprintf(other + at, sizeof(other) - at, "%.*s\n", (int)n, l);
        assert(at < sizeof(other));
        l += n + (l[n] != 0);
    }
    prefs_read(&oasis, other);
    int changed = 0;
    assert(prefs_write(&oasis, other, sizeof(other)) > 0);
    for (const char *a = first, *b = other; *a && *b;) {
        size_t la = strcspn(a, "\n"), lb = strcspn(b, "\n");
        changed += la != lb || strncmp(a, b, la) != 0;
        a += la + (a[la] != 0), b += lb + (b[lb] != 0);
    }
    assert(changed > 60); /* most of them took it */
}
static void find_type(const char *letters);
static void find_begin(void);
/* Looking changes nothing: every page, every "i" and the search, with settings off their first values, and what is
 * written before and after is the same to the byte. */
static void settings_untouched(void) {
    static char before[PREFS_MAX], after[PREFS_MAX];
    int abouts = 0, pages = 0;
    settings_world_begin();
    for (int p = 0; p < SETTINGS_PLAYERS; p++) {
        settings_as(p);
        settings_all_changed();
        oasis.language[0] = 0;
        int play[PLAY_SETTINGS];
        for (int k = 0; k < PLAY_SETTINGS; k++)
            play[k] = lib->play_setting(k);
        assert(prefs_write(&oasis, before, sizeof(before)) > 0);
        for (int i = 0; i < SETTINGS_PAGES; i++) {
            const char *what = settings_page_at(i);
            if (!what)
                continue;
            pages++;
            abouts += settings_each_about(NULL, what);
        }
        find_begin();
        find_type("s");
        action(A_BACK, 0);
        parity_wait(400, 40);
        assert(prefs_write(&oasis, after, sizeof(after)) > 0);
        if (strcmp(before, after))
            for (const char *a = before, *b = after; *a && *b;) {
                size_t la = strcspn(a, "\n"), lb = strcspn(b, "\n");
                if (la != lb || strncmp(a, b, la))
                    printf("OASIS_TOUCHED %s: %.*s, was %.*s\n", SETTINGS_ON[p].file, (int)lb, b, (int)la, a);
                a += la + (a[la] != 0), b += lb + (b[lb] != 0);
            }
        assert(!strcmp(before, after));
        for (int k = 0; k < PLAY_SETTINGS; k++)
            assert(play[k] == lib->play_setting(k));
    }
    settings_world_end();
    assert(pages > 200 && abouts > 100);
    printf("OASIS_SETTINGS_UNTOUCHED %d pages, %d i's\n", pages, abouts);
}
/* Nothing cut, past the right edge or under the foot: every page of every player and each "i" on it with its own words,
 * plain, with Larger text and with Larger controls. OASIS_SETTINGS_FIT=<a language's code, or en>: one process for each
 * language, side by side (tools/asan-check.sh leaves it out; docs/BUILD-AND-TEST.md). */
static int settings_fit_cut;
static void settings_fit_about(const char *where, int which) {
    char name[96];
    snprintf(name, sizeof(name), "%s i%d", where, which);
    settings_fit_cut += cut_labels(sheet, name) + narrow_overflow_in(lv_screen_active(), name, 0) + narrow_overflow_in(lv_layer_top(), name, 0) + low_overflow(name);
}
static void settings_fit(const char *code) {
    int pages = 0, abouts = 0;
    char where[80];
    settings_fit_cut = 0;
    settings_world_begin();
    settings_with_dac();
    for (int p = 0; p < SETTINGS_PLAYERS; p++)
        for (int look = 0; look < 3; look++) {
            word_language = NULL;
            settings_as(p);
            oasis.large_text = look == 1;
            oasis.large_controls = look == 2;
            for (int l = 0; l < WORD_LANGUAGE_COUNT; l++)
                if (!strcmp(code, WORD_LANGUAGES[l].code))
                    word_language = &WORD_LANGUAGES[l];
            assert(word_language || !strcmp(code, "en"));
            for (int i = 0; i < SETTINGS_FIT_PAGES; i++) {
                const char *what = settings_page_at(i);
                if (!what || (route.page == DARWIN && !darwin_board())) /* which no other player leads to */
                    continue;
                snprintf(where, sizeof(where), "fit %s %s %s %s", SETTINGS_ON[p].file, code, look == 1 ? "large-text" : look ? "large-controls" : "plain", what);
                settings_fit_cut += cut_labels(root, where) + narrow_overflow_in(lv_screen_active(), where, 0) + low_overflow(where);
                abouts += settings_each_about(settings_fit_about, where);
                pages++;
            }
        }
    word_language = NULL;
    settings_world_end();
    printf("OASIS_SETTINGS_FIT %s %d pages, %d i's, %d cut\n", code, pages, abouts, settings_fit_cut);
    assert(!settings_fit_cut);
}
/* Home's Music settings row, which has no page any more: gone where Settings is on Home, Settings where it isn't. */
static void settings_home_row(void) {
    static const struct {
        const char *was;
        int n, now[NAV_COUNT];
    } HOMES[] = {
        {"home=0,9,14,7", 3, {NAV_MUSIC, NAV_FILES, NAV_SETTINGS}},
        {"home=0,9,14", 3, {NAV_MUSIC, NAV_SETTINGS, NAV_FILES}},
        {"home=7,0,9", 2, {NAV_SETTINGS, NAV_MUSIC}},
        {"home=9", 1, {NAV_SETTINGS}},
        {"home=0,14", 2, {NAV_MUSIC, NAV_FILES}}, /* neither, as chosen */
        {"version=2\nhome=0,8,7", 6, {NAV_MUSIC, NAV_DARWIN, NAV_AUDIOBOOKS, NAV_PODCASTS, NAV_FILES, NAV_SETTINGS}},
    };
    static char before[PREFS_MAX], after[PREFS_MAX];
    static Model m;
    for (size_t i = 0; i < sizeof(HOMES) / sizeof(HOMES[0]); i++) {
        char text[200];
        model_init(&m);
        snprintf(text, sizeof(text), "%s%s\nmusic=4,1,2\n", strncmp(HOMES[i].was, "version", 7) ? "version=13\n" : "", HOMES[i].was);
        prefs_read(&m, text);
        assert(prefs_write(&m, before, sizeof(before)) > 0);
        for (int twice = 0; twice < 2; twice++) {
            home_music_settings_go(&m);
            assert(m.home_count == HOMES[i].n);
            for (int k = 0; k < m.home_count; k++)
                assert(m.home[k] == HOMES[i].now[k]);
        }
        assert(prefs_write(&m, after, sizeof(after)) > 0);
        const char *a = before, *b = after; /* pins, music= and the rest as they were: only home= may differ */
        while (*a && *b) {
            size_t la = strcspn(a, "\n"), lb = strcspn(b, "\n");
            assert((la == lb && !strncmp(a, b, la)) || (!strncmp(a, "home=", 5) && !strncmp(b, "home=", 5)));
            a += la + (a[la] != 0), b += lb + (b[lb] != 0);
        }
        assert(!*a && !*b);
    }
    model_init(&m); /* a new player's Home has never had it, and Customize Home doesn't offer it */
    for (int k = 0; k < m.home_count; k++)
        assert(m.home[k] != NAV_MUSIC_SETTINGS);
    settings_world_begin();
    settings_as(0);
    parity_at(CUSTOM_HOME, -1);
    assert(find_text(body, "SECTIONS") && find_text(body, "HIDDEN") && !find_text(body, "Music settings"));
    /* The start's own tidy does it, whatever the settings file had. */
    oasis.home[0] = NAV_MUSIC_SETTINGS;
    oasis.home_count = 1;
    features_tidy();
    assert(oasis.home_count == 1 && oasis.home[0] == NAV_SETTINGS);
    /* The Music page's button, at every size: its page, and Back to Music. */
    for (int p = 0; p < SETTINGS_PLAYERS; p++) {
        settings_as(p);
        parity_at(MUSIC, -1);
        assert(find_text(root, "Music page")); /* the button's name, said and not shown */
        lv_obj_send_event(lv_obj_get_parent(find_text(root, "Music page")), LV_EVENT_SHORT_CLICKED, NULL);
        parity_wait(400, 40);
        assert(route.page == SET_PAGE && route.id == SP_MUSIC_PAGE);
        action(A_BACK, 0);
        parity_wait(400, 40);
        assert(route.page == MUSIC);
    }
    settings_world_end();
    puts("OASIS_SETTINGS_HOME_OK");
}
/* ---- Settings' search ---- */
static void find_type(const char *letters) {
    for (; *letters; letters++) {
        char key[2] = {*letters, 0};
        naming_key(*letters == ' ' ? "Space" : key);
    }
    parity_wait(80, 40);
}
/* From Settings by its button, as a finger opens it. */
static void find_begin(void) {
    depth = 0;
    parity_at(SETTINGS, -1);
    lv_obj_t *name = find_text(heading_box, "Search settings");
    assert(name && lv_obj_is_hidden(name));
    lv_obj_send_event(lv_obj_get_parent(name), LV_EVENT_SHORT_CLICKED, NULL);
    parity_wait(400, 40);
    assert(route.page == SET_FIND);
}
static bool inside(lv_obj_t *o, lv_obj_t *of) {
    lv_area_t a, b;
    lv_obj_get_coords(o, &a);
    lv_obj_get_coords(of, &b);
    return a.y1 >= b.y1 && a.y2 <= b.y2 && a.x1 >= b.x1 && a.x2 <= b.x2;
}
static int found_whole(void) {
    int whole = 0;
    lv_obj_update_layout(body);
    lv_obj_t *card = lv_obj_get_child(find_list, 0);
    for (uint32_t i = 0; i < lv_obj_get_child_count(card); i++) {
        lv_obj_t *row = lv_obj_get_child(card, (int32_t)i);
        whole += find_action(row, A_SERVICE_PAGE) == row && inside(row, body);
    }
    return whole;
}
/* The button at the top right of Settings; the keyboard up; what is typed key by key found over it. */
static void check_find_page(void (*capture)(const char *)) {
    char where[80];
    int cut = 0;
    for (int p = 0; p < SETTINGS_PLAYERS; p++) {
        settings_as(p);
        depth = 0;
        parity_at(SETTINGS, -1);
        lv_obj_t *b = lv_obj_get_parent(find_text(heading_box, "Search settings"));
        lv_area_t a;
        lv_obj_get_coords(b, &a);
        assert(a.x2 <= SCREEN_W - 1 && a.x2 > SCREEN_W / 2 && a.y1 >= 0);
        find_begin();
        assert(keyboard_up() && naming_keys && !naming_shift && find_text(body, "Search settings") && !find_n);
        find_type("gap");
        assert(!strcmp(find_text_now, "gap") && find_text(body, "gap") && find_n);
        lv_obj_t *row = find_text(body, "Gapless playback");
        assert(row && find_text(body, "Music playback") && inside(row, body));
        find_type(" zzz");
        assert(!find_n && find_text(body, "No setting for “gap zzz”."));
        action(A_SERVICE_PAGE, SE_FIND_CLEAR); /* the x */
        parity_wait(80, 40);
        assert(!find_text_now[0] && !find_n && keyboard_up() && find_text(body, "Search settings"));
        find_type("volume");
        assert(find_n >= 4 && found_whole() >= 2); /* two whole results over the keyboard on the smallest screen too */
        action(A_SERVICE_PAGE, SE_FIND_CLEAR);
        parity_wait(80, 40);
        find_type("skip"); /* and where the place takes a line more, one at least */
        assert(find_n >= 4 && found_whole() >= 1);
        snprintf(where, sizeof(where), "find %s", SETTINGS_ON[p].file);
        cut += cut_labels(root, where) + narrow_overflow_in(lv_screen_active(), where, 0);
        lv_refr_now(NULL);
        snprintf(where, sizeof(where), "settings-find-%s.ppm", SETTINGS_ON[p].file);
        capture(where);
        int over = lv_obj_get_height(body);
        naming_key("Done");
        parity_wait(400, 40);
        assert(!keyboard_up() && !naming_keys && lv_obj_get_height(body) > over && find_n >= 4);
        lv_refr_now(NULL);
        snprintf(where, sizeof(where), "settings-found-%s.ppm", SETTINGS_ON[p].file);
        capture(where);
        action(A_SERVICE_PAGE, SE_FIND_FIELD); /* the field again */
        parity_wait(80, 40);
        assert(keyboard_up() && !strcmp(find_text_now, "skip"));
        action(A_SERVICE_PAGE, SE_FIND_CLEAR);
        find_type("a"); /* no more than it may show, and with the keyboard up the first of them */
        assert(find_n == FIND_SHOWN && find_list && lv_obj_get_child_count(lv_obj_get_child(find_list, 0)) == 2 * FIND_TYPING - 1);
        naming_key("Done");
        parity_wait(400, 40);
        assert(find_n == FIND_SHOWN && lv_obj_get_child_count(lv_obj_get_child(find_list, 0)) == 2 * FIND_SHOWN - 1);
    }
    assert(!cut);
}
/* Where the light is, as it should be: whole on the page, in its middle or as near as the page goes. */
static bool find_in_place(const char *who, const Findable *f) {
    lv_area_t a, b;
    if (!sought.light) {
        printf("OASIS_FIND_UNLIT %s %s %s\n", who, f->section, f->title);
        return false;
    }
    lv_obj_update_layout(body);
    lv_obj_get_coords(sought.light, &a);
    lv_obj_get_coords(body, &b);
    int off = (a.y1 + a.y2) / 2 - (b.y1 + b.y2) / 2, tall = a.y2 - a.y1 > b.y2 - b.y1;
    bool top = lv_obj_get_scroll_y(body) <= 0, bottom = lv_obj_get_scroll_bottom(body) <= 0;
    bool right = tall ? a.y1 >= b.y1 && a.y1 < b.y1 + 40 : abs(off) <= 2 || (off < 0 && top) || (off > 0 && bottom);
    /* the whole row, and to be seen */
    bool whole = lv_area_get_width(&a) >= 160 && lv_area_get_height(&a) >= 36 && lv_obj_is_visible(sought.light);
    if (!right || !whole || lv_obj_get_style_bg_opa(sought.light, 0) != 36)
        printf("OASIS_FIND_PLACE %s %s %s off=%d %dx%d\n", who, f->section, f->title, off, (int)lv_area_get_width(&a), (int)lv_area_get_height(&a));
    return right && whole && lv_obj_get_style_bg_opa(sought.light, 0) == 36;
}
static void check_find_opens(void (*capture)(const char *)) {
    static Findable all[FIND_MAX];
    static Model before;
    int wrong = 0, lit = 0, by_need = 0;
    void (*kept_place)(const char *, const char *) = oasis_clock_place;
    bool (*kept_dac_set)(bool) = oasis_dac_set;
    void (*kept_dac_get)(OasisDac *) = oasis_dac_get;
    OasisDac kept_dac = fake_dac;
    oasis_clock_place = test_clock_place; /* as every session has it */
    settings_with_dac(); /* and its USB DAC page, where the switch for charging is found (D513) */
    for (int p = 0; p < SETTINGS_PLAYERS; p++) {
        settings_as(p);
        settings_more();
        oasis.home_wall = p % 2; /* each of Home's two looks has rows of its own */
        if (oasis.pin_count == 0)
            toggle_pin(&oasis, (Item){ITEM_ALBUM, 0});
        SetFacts f;
        set_facts(&f);
        int n = find_all(&f, all, FIND_MAX);
        for (int i = 0; i < n; i++) {
            depth = 0;
            route = (Route){SET_FIND, 0, 0};
            find_typing = false;
            before = oasis;
            find_open(&all[i]);
            parity_wait(40, 40);
            assert(route.page != SET_FIND && depth == 1 && modal == NONE);
            assert(!memcmp(&before, &oasis, sizeof(before))); /* it changes nothing */
            if (all[i].opens >= 0) {
                assert(!sought.light);
                continue;
            }
            wrong += !find_in_place(SETTINGS_ON[p].file, &all[i]);
            if (!strcmp(all[i].key, "bars-hide") || !strcmp(all[i].key, "theme")) {
                char where[80];
                snprintf(where, sizeof(where), "settings-lit-%s-%s.ppm", all[i].key, SETTINGS_ON[p].file);
                sought.since += 2000; /* the capture lets two seconds go by */
                capture(where);
            }
            lit++;
            if (sought.light && !sought.own.o) {
                by_need++;
                if (!all[i].needs || !sought.with.o)
                    printf("OASIS_FIND_NO_ROW %s %d %s > %s\n", SETTINGS_ON[p].file, all[i].page, all[i].section, all[i].title), wrong++;
                else if (strcmp(all[i].key, "sync-now") && all[i].page != FIND_HOME && all[i].page != FIND_CLOCK) /* no computer there; the other look; set by itself */
                    printf("OASIS_FIND_BY_NEED %s %s\n", SETTINGS_ON[p].file, all[i].title), wrong++;
            }
        }
        settings_less();
    }
    oasis_clock_place = kept_place;
    oasis_dac_set = kept_dac_set;
    oasis_dac_get = kept_dac_get;
    fake_dac = kept_dac;
    printf("OASIS_FIND_LIT %d, %d by what they need\n", lit, by_need);
    assert(!wrong && lit > 700);
}
static const Findable *find_named(const char *key) {
    for (int i = 0; i < find_count; i++)
        if (!strcmp(find_every[i].key, key))
            return &find_every[i];
    return NULL;
}
static bool lit_is(const char *title) { return sought.light && find_text(lv_obj_get_parent(sought.light), title); }
/* What shows only while a switch is on leads to the switch while it is off; and the light goes by itself. */
static void check_find_needs(void) {
    settings_as(1);
    settings_less();
    static const struct {
        const char *key, *lights;
    } NEED[] = {{"album-genre", "Detailed album pages"}, {"artist-marks", "Split artists"}, {"genre-marks", "Split genres"},
                {"no-split", "Split artists"}, {"lock-next", "Lock buttons when dark"}};
    for (int there = 0; there < 2; there++) {
        oasis.detailed = oasis.dark_lock = there;
        lib->organize_set(LIB_ORG_SPLIT_ARTISTS, there);
        lib->organize_set(LIB_ORG_SPLIT_GENRES, there);
        for (size_t i = 0; i < sizeof(NEED) / sizeof(NEED[0]); i++) {
            find_begin();
            const Findable *f = find_named(NEED[i].key);
            assert(f);
            const char *title = f->title;
            find_open(f);
            parity_wait(40, 40);
            assert(lit_is(there ? title : NEED[i].lights));
        }
    }
    for (int still = 0; still < 2; still++) { /* 1.2 s, then away at once or over a moment */
        oasis.reduced_motion = still;
        find_begin();
        find_open(find_named("status-time"));
        parity_wait(40, 40);
        assert(lit_is("Time in the status bar") && !lv_obj_is_clickable(sought.light));
        parity_wait(1000, 40);
        assert(sought.light && lv_obj_get_style_bg_opa(sought.light, 0) == 36);
        pending = true; /* drawn again meanwhile, it is still lit, and the page hasn't moved */
        int at = lv_obj_get_scroll_y(body);
        parity_wait(40, 40);
        assert(sought.light && lv_obj_get_scroll_y(body) == at);
        parity_wait(200, 40);
        assert(still ? !sought.light : sought.light && lv_obj_get_style_bg_opa(sought.light, 0) < 36);
        parity_wait(400, 40);
        assert(!sought.light);
        pending = true;
        parity_wait(40, 40);
        assert(!sought.light);
    }
    oasis.reduced_motion = false;
    find_begin(); /* what a sheet opens is only shown */
    find_open(find_named("p-update"));
    parity_wait(40, 40);
    assert(route.page == SETTINGS && lit_is("Software update") && modal == NONE);
    depth = 0;
}
/* What was found is a card with nothing in it, which its page takes away: the heading is lit. */
static void check_find_empty(void) {
    settings_as(1);
    int home = oasis.home_count;
    oasis.home_count = 0;
    find_begin();
    find_open(find_named("home-sections"));
    parity_wait(80, 40);
    assert(route.page != SET_FIND && lit_is("SECTIONS"));
    oasis.home_count = home;
    depth = 0;
}
/* What a row of the first pages says of itself. */
static void check_rows_say(void) {
    settings_as(1);
    lib->organize_set(LIB_ORG_SPLIT_ARTISTS, false);
    lib->organize_set(LIB_ORG_SPLIT_GENRES, false);
    parity_at(SETTINGS, -1);
    assert(find_text(body, "Organize") && find_text(body, "As tagged"));
    parity_at(BACKUP_PAGE, -1);
    assert(find_text(body, "Reset all settings") && find_text(body, "Your library and playlists stay"));
}
static void check_find_back(void) {
    settings_as(1);
    find_begin();
    find_type("show");
    naming_key("Done");
    parity_wait(400, 40);
    int n = find_n;
    lv_obj_scroll_to_y(body, 60, LV_ANIM_OFF);
    parity_wait(40, 40);
    int at = lv_obj_get_scroll_y(body);
    assert(n > 5 && at > 0);
    action(A_SERVICE_PAGE, SE_FOUND + 3);
    parity_wait(400, 40);
    assert(route.page != SET_FIND && sought.light);
    parity_wait(1800, 40);
    action(A_BACK, 0);
    parity_wait(400, 40);
    assert(route.page == SET_FIND && !strcmp(find_text_now, "show") && find_n == n && !keyboard_up() && lv_obj_get_scroll_y(body) == at);
    action(A_BACK, 0);
    parity_wait(400, 40);
    assert(route.page == SETTINGS);
    find_begin();
    assert(!find_text_now[0] && !find_n && keyboard_up());
    action(A_HOME, 0);
    parity_wait(400, 40);
}
static bool key_lit(lv_obj_t *o) {
    lv_area_t a;
    lv_obj_update_layout(lv_layer_top());
    lv_obj_get_coords(o, &a);
    return select_shown && select_mark && lv_obj_get_y(select_mark) == a.y1 && lv_obj_get_x(select_mark) <= a.x1 &&
           lv_obj_get_x(select_mark) + lv_obj_get_width(select_mark) > a.x2;
}
static void check_find_keys(void) {
    settings_as(6);
    oasis.keys_select = true;
    depth = 0;
    parity_at(SETTINGS, -1);
    lv_obj_t *search = lv_obj_get_parent(find_text(heading_box, "Search settings"));
    oasis_key(OASIS_KEY_NEXT);
    assert(select_shown && !key_lit(search));
    oasis_key(OASIS_KEY_PREV); /* the first of the page, then the button, then Back, and the same way down */
    assert(key_lit(search) && !select_back);
    oasis_key(OASIS_KEY_PREV);
    assert(select_back);
    oasis_key(OASIS_KEY_NEXT);
    assert(key_lit(search) && !select_back);
    oasis_key(OASIS_KEY_NEXT);
    assert(!key_lit(search) && !select_back);
    oasis_key(OASIS_KEY_PREV);
    oasis_key(OASIS_KEY_PLAY);
    parity_wait(400, 40);
    assert(route.page == SET_FIND && keyboard_up() && !oasis_selecting());
    find_type("skip b");
    naming_key("Done");
    parity_wait(400, 40);
    assert(find_n >= 2);
    oasis_key(OASIS_KEY_NEXT); /* the field, then the results */
    oasis_key(OASIS_KEY_NEXT);
    if (key_lit(find_action(lv_obj_get_child(body, 0), A_SERVICE_PAGE)))
        oasis_key(OASIS_KEY_NEXT);
    oasis_key(OASIS_KEY_PLAY);
    parity_wait(400, 40);
    assert(route.page == SET_PAGE && route.id == SP_SPEECH && sought.light);
    select_clear();
    oasis.keys_select = false;
}
/* Neither search has anything of the other's. */
static void check_find_apart(void) {
    settings_as(0);
    depth = 0;
    parity_at(HOME, -1);
    snprintf(search_text, sizeof(search_text), "blue");
    find_begin();
    find_type("gapless");
    assert(!strcmp(search_text, "blue") && !search_due && !strcmp(find_text_now, "gapless") && !find_text(body, "Blue in Green"));
    action(A_SERVICE_PAGE, SE_FIND_CLEAR);
    parity_wait(80, 40);
    assert(!strcmp(search_text, "blue"));
    search_text[0] = 0;
    find_type("theme");
    action(A_SEARCH, 0);
    parity_wait(400, 40);
    assert(route.page == SEARCH && !search_text[0]);
    find_type("gapless");
    parity_wait(800, 40);
    assert(!strcmp(find_text_now, "theme") && !find_text(body, "Gapless playback"));
    action(A_SEARCH_CLEAR, 0);
    search_typing = false;
    action(A_HOME, 0);
    parity_wait(400, 40);
}
/* Every language's names, results and the page's own words have room. */
static void check_find_fits(void) {
    static const char *const TYPED[] = {"a", "s", "show", "zzz"};
    int cut = 0;
    char where[80];
    for (int p = 0; p < SETTINGS_PLAYERS; p++)
        for (int l = -1; l < WORD_LANGUAGE_COUNT; l++)
            for (int k = 0; k < 4; k++) {
                settings_as(p);
                oasis.large_text = k == 1;
                word_language = l < 0 ? NULL : &WORD_LANGUAGES[l];
                if (!k)
                    parity_at(SETTINGS, -1), cut += cut_labels(heading_box, "Settings' heading");
                depth = 0;
                snprintf(find_text_now, sizeof(find_text_now), "%s", TYPED[k]);
                find_typing = false;
                parity_at(SET_FIND, 0);
                snprintf(where, sizeof(where), "find %s %s %s", SETTINGS_ON[p].file, l < 0 ? "en" : WORD_LANGUAGES[l].code, TYPED[k]);
                cut += cut_labels(root, where) + narrow_overflow_in(lv_screen_active(), where, 0);
            }
    /* The V1's heading holds the word whole beside its search, by either clock; a dev session's Exit takes the room (D257). The time goes only where the word needs its place. */
    bool kept = oasis_by_itself, twelve = oasis_clock_12h;
    settings_as(6);
    oasis_by_itself = true;
    for (int l = -1; l < WORD_LANGUAGE_COUNT; l++)
        for (int h = 0; h < 2; h++) {
            word_language = l < 0 ? NULL : &WORD_LANGUAGES[l];
            oasis_clock_12h = h;
            parity_at(SETTINGS, -1);
            lv_obj_t *head = NULL;
            for (uint32_t i = 0; i < lv_obj_get_child_count(heading_box); i++)
                if (lv_obj_check_type(lv_obj_get_child(heading_box, (int32_t)i), &lv_label_class) && lv_obj_get_x(lv_obj_get_child(heading_box, (int32_t)i)) == 40)
                    head = lv_obj_get_child(heading_box, (int32_t)i);
            bool one = head && lv_obj_get_height(head) < 2 * lv_font_get_line_height(caption);
            if (!one)
                printf("OASIS_FIND_HEAD %s 12h=%d %d high in %d, %d wide in %d\n", l < 0 ? "en" : WORD_LANGUAGES[l].code, h, head ? (int)lv_obj_get_height(head) : -1,
                       (int)lv_font_get_line_height(caption), (int)text_width(T("Settings"), caption), head ? (int)lv_obj_get_width(head) : -1);
            cut += !one || (l < 0 && !h && lv_obj_is_hidden(countdown));
        }
    oasis_by_itself = kept, oasis_clock_12h = twelve;
    word_language = NULL;
    oasis.large_text = false;
    find_text_now[0] = 0;
    assert(!cut);
}
static void check_find(void (*capture)(const char *), bool whole) {
    settings_world_begin();
    check_find_page(capture);
    if (whole)
        check_find_opens(capture);
    check_find_needs();
    check_find_empty();
    check_rows_say();
    check_find_back();
    check_find_keys();
    if (whole) {
        check_find_apart();
        check_find_fits();
    }
    settings_world_end();
    test_device("RS2 II");
    depth = 0;
    parity_at(HOME, -1);
    puts(whole ? "OASIS_SETTINGS_FIND_OK page opens needs back keys apart fits" : "OASIS_SETTINGS_FIND_OK page needs back keys");
}
static void settings_checks(void (*capture)(const char *)) {
    if (getenv("OASIS_SETTINGS_LOOK")) { /* 1, or a language's code */
        for (int l = 0; l < WORD_LANGUAGE_COUNT; l++)
            if (!strcmp(getenv("OASIS_SETTINGS_LOOK"), WORD_LANGUAGES[l].code))
                word_language = &WORD_LANGUAGES[l];
        settings_each_page(capture);
        word_language = NULL;
        return;
    }
    if (getenv("OASIS_SETTINGS_FIT")) {
        settings_fit(getenv("OASIS_SETTINGS_FIT"));
        return;
    }
    if (getenv("OASIS_SETTINGS_DUMP")) {
        settings_dump_all(getenv("OASIS_SETTINGS_DUMP"));
        return;
    }
    /* Each page of each player and each setting found: the PC's alone (asan-check.sh, or OASIS_PARITY_ONLY=settings). A
     * player has 360 s for the whole test, and these took the M1 Plus nearly a minute more. */
    bool whole = getenv("OASIS_TEST_ALL_WORDS") || getenv("OASIS_PARITY_ONLY");
    if (whole) {
        settings_dump_check();
        settings_nothing_lost();
        settings_v1_one_line();
        settings_each_page(NULL);
        settings_untouched();
    }
    settings_covers_under_way();
    settings_home_row();
    check_about(capture);
    check_find(capture, whole);
}
