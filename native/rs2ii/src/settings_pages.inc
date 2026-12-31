/* ---- Settings' pages (D455 to D457) ----
 * Included by ui.c. What each page holds and says is in settings_map.c and settings_words.c; here it is drawn. */
/* The "i" beside a section's heading: what its settings do, behind it (rule 4 of the words). The page's own are kept as
 * it is drawn, so a tap knows which it was; the one open has a copy, as the page under it may be drawn again. */
#define ABOUTS 8
#define ABOUT_ITEMS 16
typedef struct {
    const char *title;
    SetAbout items[ABOUT_ITEMS];
    int count;
} About;
static About abouts[ABOUTS], about_shown;
static int about_count, about_from;
static lv_obj_t *about_words_box; /* the words of the sheet, which scroll under its title */
static int about_at;              /* how far down they are, for when the sheet is drawn again */
static void about_reset(void) { about_count = 0; }
/* Which "i" of its page this is, or -1. */
static int about_place(lv_obj_t *o) {
    for (uint32_t i = 0; i < lv_obj_get_event_count(o); i++) {
        lv_event_dsc_t *d = lv_obj_get_event_dsc(o, i);
        uintptr_t u = (uintptr_t)lv_event_dsc_get_user_data(d);
        int v = (int)(u & 0xffffff) - 1;
        if (lv_event_dsc_get_cb(d) == event && (int)(u >> 24) == A_SERVICE_PAGE && v >= SE_ABOUT && v < SE_ABOUT + ABOUTS)
            return v - SE_ABOUT;
    }
    return -1;
}
/* A section's heading, with its "i" where there is something to explain; where the card under it starts. The mark is in
 * the heading's color, right after its last letter; what a finger hits is the heading and the mark, from the gap over
 * it down to the card. A page's first heading with one starts lower, for the room over it. */
static int about_heading(lv_obj_t *p, const char *caps, const char *title, int y, const SetAbout *a, int n) {
    int over = oasis.large_controls ? 20 : 12;
    if (n > 0 && y < over)
        y = over;
    const char *words = T(caps);
    ROWS_SECTION(words);
    int room = 432 - WD - 4 - (n > 0 ? 6 + 20 + 6 : 0), space = 1, line_h = lv_font_get_line_height(tiny), lines = 1;
    lv_point_t size;
    lv_text_get_size(&size, words, tiny, 1, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (size.x > room) {
        space = 0;
        lv_text_get_size(&size, words, tiny, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (size.x > room) { /* two lines or three, the mark after the longest; the card as much lower */
            lv_text_get_size(&size, words, tiny, 0, 0, room, LV_TEXT_FLAG_NONE);
            lines = (size.y + line_h / 2) / line_h;
        }
    }
    lv_obj_t *l;
    int foot = y + 28 + (lines - 1) * line_h, wide = 4 + size.x + 6 + 20 + 10;
    if (wide < 48)
        wide = 48;
    if (wide > 432 - WD)
        wide = 432 - WD;
    if (n <= 0) {
        l = label(p, words, 4, y, lines > 1 ? room : 428 - WD, tiny, muted);
        find_head(words, l);
        lv_obj_set_style_text_letter_space(l, space, 0);
        if (lines > 1)
            lv_obj_set_height(l, lines * line_h);
        return foot;
    }
    int place = about_count < ABOUTS ? about_count : ABOUTS - 1;
    if (!drawing_preview) { /* a page out of sight has none to tap */
        About *here = &abouts[place];
        here->title = title;
        here->count = n < ABOUT_ITEMS ? n : ABOUT_ITEMS;
        memcpy(here->items, a, (size_t)here->count * sizeof(SetAbout));
        about_count = place + 1;
    }
    lv_obj_t *b = quiet(button(p, "", 0, y - over, wide, foot - y + over, A_SERVICE_PAGE, SE_ABOUT + place));
    find_head(words, b);
    lv_obj_set_style_radius(b, R_SMALL, 0);
    char name[160];
    snprintf(name, sizeof(name), T("About %s"), T(title));
    lv_obj_set_hidden(label(b, name, 0, 0, (400 - WD), small, muted), true);
    l = label(b, words, 4, over, lines > 1 ? room : size.x + 2, tiny, muted);
    lv_obj_set_style_text_letter_space(l, space, 0);
    if (lines > 1)
        lv_obj_set_height(l, lines * line_h);
    lv_obj_t *mark = small_icon(b, IC_INFO, 4 + size.x + 6 - 2, over + (lines * line_h - 24) / 2, muted);
    lv_image_set_scale(mark, 256 * 20 / 24);
    return foot;
}
static void about_open(const char *title, const SetAbout *a, int n) {
    about_shown.title = title;
    about_shown.count = n < ABOUT_ITEMS ? n : ABOUT_ITEMS;
    memcpy(about_shown.items, a, (size_t)about_shown.count * sizeof(SetAbout));
    about_at = 0;
    modal = ABOUT_SHEET;
}
#define ABOUT_TOP 88 /* under the sheet's title and its x */
#define ABOUT_W (416 - SW)
static int about_line(lv_obj_t *p, const char *words, int y, lv_font_t *f, uint32_t color) {
    lv_point_t size;
    lv_text_get_size(&size, words, f, 0, 0, ABOUT_W, LV_TEXT_FLAG_NONE);
    if (p) {
        lv_obj_t *l = label(p, words, 24, y, ABOUT_W, f, color);
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_height(l, size.y);
    }
    return y + size.y;
}
/* Each setting's name and what there is to say of it, in the page's order; how tall they are. A first one with the
 * section's own name has it as the sheet's title already. */
static int about_words(lv_obj_t *p) {
    int y = 0;
    for (int i = 0; i < about_shown.count; i++) {
        const SetAbout *a = &about_shown.items[i];
        if (i)
            y += 18;
        if (i || strcmp(a->name, about_shown.title))
            y = about_line(p, T(a->name), y, caption, ink) + 4;
        for (int k = 0; k < SET_ABOUT_TEXTS && a->text[k]; k++)
            y = about_line(p, T(a->text[k]), y + (k ? 8 : 0), small, muted);
    }
    return y;
}
static int about_height(void) {
    int h = ABOUT_TOP + about_words(NULL) + 24;
    return h > SCREEN_H - 40 ? SCREEN_H - 40 : h;
}
static void about_scrolled(lv_event_t *e) { about_at = lv_obj_get_scroll_y(lv_event_get_target_obj(e)); }
static void about_sheet(int height) {
    about_words_box = box(sheet, 0, ABOUT_TOP, (464 - SW), height - ABOUT_TOP - 12, surface);
    lv_obj_set_style_bg_opa(about_words_box, LV_OPA_TRANSP, 0); /* the sheet's edge stays whole beside it */
    lv_obj_set_scrollable(about_words_box, true);
    lv_obj_set_scroll_dir(about_words_box, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(about_words_box, LV_SCROLLBAR_MODE_AUTO);
    about_words(about_words_box);
    if (about_at) {
        lv_obj_update_layout(about_words_box);
        lv_obj_scroll_to_y(about_words_box, about_at, LV_ANIM_OFF);
    }
    lv_obj_add_event_cb(about_words_box, about_scrolled, LV_EVENT_SCROLL, NULL);
}
/* Settings' search: every setting there is, and the places in it of what the words typed mean, the best first. */
#define FIND_SHOWN 30
#define FIND_TYPING 8
static Findable find_every[FIND_MAX];
static int find_count, find_places[FIND_SHOWN], find_n;
static void find_open(const Findable *f);
static void keys_start(bool capital, bool numbers);
static lv_obj_t *search_field(int fh, bool typing, int a, int v);
static void search_field_show(void);
/* Settings' own actions, A_SERVICE_PAGE's values from SE_ACT on. */
static void settings_action(int v) {
    if (v > SE_PAGE && v < SE_PAGE + SP_COUNT)
        navigate(SET_PAGE, v - SE_PAGE);
    else if (v >= SE_FIND && v <= SE_FIND_CLEAR) {
        if (v != SE_FIND_FIELD)
            find_text_now[0] = 0; /* asked afresh each time it is opened */
        find_typing = true;
        keys_start(false, false); /* letters, small */
        if (v == SE_FIND)
            navigate(SET_FIND, 0);
    } else if (v >= SE_FOUND && v < SE_FOUND + find_n)
        find_open(&find_every[find_places[v - SE_FOUND]]);
    else if (v >= SE_ABOUT && v < SE_ABOUT + ABOUTS) {
        int i = v - SE_ABOUT;
        if (i < about_count) {
            about_from = i;
            about_open(abouts[i].title, abouts[i].items, abouts[i].count);
        }
    }
}
/* ---- The pages ---- */
static bool clock_automatic(void);
static OasisClock clock_draft;
static bool clock_draft_live;
static int picture_count; /* the Bootlogo folder's, as its page last read it */
/* This player, its engine and what is chosen, as the map and the words need them. */
static void set_facts(SetFacts *f) {
    const OasisDevice *d = oasis_device();
    DarwinState darwin;
    DacState dac = {0};
    memset(f, 0, sizeof(*f));
    f->darwin = lib->darwin(&darwin);
    f->dac = dac_board() && lib->dac(&dac);
    f->dsd_fixed = f->dac && dac.es9018k2m; /* D277: Sonix always sends its DSD as PCM */
    f->no_lineout = d->no_lineout;
    f->digital_out = lib->play_setting(PLAY_DIGITAL_OUT) >= 0;
    f->mseb = d->hiby_os;
    f->shuffle_albums = lib->play_setting(PLAY_SHUFFLE_ALBUMS) >= 0;
    f->next_in_order = lib->play_setting(PLAY_NEXT_IN_ORDER) >= 0;
    f->wifi = oasis_wifi != NULL;
    f->bluetooth = oasis_bt != NULL;
    f->wifi_rests = f->wifi && d->wifi_rests_receiving;
    OasisService s;
    f->airplay = oasis_services && oasis_services->get(SERVICE_AIRPLAY, &s);
    f->dlna = oasis_services && oasis_services->get(SERVICE_DLNA, &s);
    f->transfer = oasis_services && oasis_services->get(SERVICE_TRANSFER, &s);
    f->wifi_sync = oasis_wifisync != NULL;
    f->last_sync = oasis_last_sync != NULL;
    f->picks = oasis_shared && oasis_wifisync;
    f->dac_mode = !d->no_dac_mode;
    f->dac_charge = f->dac_mode && oasis_dac_charge_control; /* D513 */
    f->pocket = POCKET;
    f->alone = oasis_alone;
    f->clock = oasis_clock_get != NULL;
    f->backups = oasis_backups_list != NULL;
    f->card_check = oasis_card_check_look != NULL;
    f->card_format = oasis_card_format_look != NULL;
    f->detailed = oasis.detailed;
    f->bottom_player = oasis.bottom_player;
    f->home_player = oasis.home_player;
    f->next_bar = oasis.next_bar;
    f->reduced_motion = oasis.reduced_motion;
    f->guest = oasis_session && !oasis_alone;
    f->demo = !oasis_session && !oasis_alone;
    f->volume_buttons = d->volume_buttons;
    f->fn_slider = d->fn_slider;
    f->fn_screen = oasis.fn_action == FN_SCREEN;
    f->clock_24h = !oasis_clock_12h;
    f->clock_unset = oasis_clock_unset;
    f->network_time = oasis_clock_auto_get != NULL;
    f->clock_auto = f->network_time && clock_automatic();
    if (oasis_clock_get) {
        OasisClock now = {0};
        if (route.page == SET_CLOCK && clock_draft_live) /* what its page shows, not set yet */
            now = clock_draft;
        else
            oasis_clock_get(&now);
        f->clock_place = now.zone[0] != 0;
    }
    f->charge_controls = oasis_charge_controls;
    f->limit_only = oasis_charge_limit_only;
    f->charge_slow = !oasis_charge_limit_only || oasis_charge_slow_driver;
    f->led = oasis_led_control;
    f->led_plain = d->status_light == STATUS_LIGHT_PLAIN;
    f->home_wall = home_view() == 0;
    f->nos = dac.has_nos;
    f->dre = lib->play_setting(PLAY_DRE) >= 0;
    f->rg_files = oasis.rg_files;
    f->screen_off = oasis.screen_off > 0;
    f->screen_off_minutes = oasis.screen_off_minutes;
    f->boot_pictures = picture_count > 0;
    if (oasis_wifisync) {
        WifiSyncComputer one[1];
        WifiSyncState now;
        f->picks_ready = oasis.wifi_sync && oasis_wifisync->computers(one, 1) > 0;
        oasis_wifisync->state(&now);
        f->syncing = now.syncing;
    }
    LastSyncOther other;
    bool reading = false, unread = false;
    f->sync_other = oasis_last_sync && oasis_last_sync(&other, &reading, &unread) && !reading;
    f->headphone_remote = lib->play_setting(PLAY_REMOTE) >= 0;
    f->skip_keys = POCKET;
    f->bt_receive = f->bluetooth && !d->bt_output_only; /* D278 */
    f->prev_button = d->prev_button;
    f->boot_logo = !d->no_boot_logo;
    f->dsd_gain = dac.has_dsd_gain;
    f->converter = !f->dac             ? SET_CONV_NONE
                   : dac.cs43198       ? SET_CONV_CS43198
                   : dac.es9018k2m     ? SET_CONV_ES9018K2M
                   : dac.filters == 8  ? SET_CONV_ES9069Q
                   : dac.filters == DAC_FILTERS ? SET_CONV_CS43131
                                       : SET_CONV_ES9219C;
}
/* A section's heading on a page that makes its own rows, with the "i" settings_words.c has for it ("page/Title"), and
 * the line under one of its rows. The facts are the page's: its first section reads them. */
static SetFacts own_facts;
static int own_section(const char *section, const char *caps, const char *title, int y) {
    SetAbout a[ABOUT_ITEMS];
    set_facts(&own_facts);
    return about_heading(body, caps, title, y, a, set_about(section, &own_facts, a, ABOUT_ITEMS));
}
static const char *own_line(const char *key) {
    const char *words = set_line(key, &own_facts);
    return words ? T(words) : NULL;
}
/* A row that opens something, how it stands at its right, or under its name where it has no room there (D247). */
static void way(Group *g, int icon, const char *title, const char *value, int a, int v) {
    grow(g, icon, title, NULL, value && value[0] ? END_VALUE : END_CHEVRON, false, value, a, v);
}
static void set_switch(Group *g, int icon, const char *title, const char *key, const SetFacts *f, bool on, int a, int v) {
    const char *words = set_line(key, f);
    grow(g, icon, title, words ? T(words) : NULL, END_SWITCH, on, NULL, a, v);
}
/* What the USB port is doing, as each of its two rows says it. */
static void usb_dac_words(char *out, size_t size) {
    OasisDac dac = {0};
    snprintf(out, size, "%s", T("Off"));
    if (oasis_dac_get)
        oasis_dac_get(&dac);
    if (!oasis_dac_get)
        snprintf(out, size, "%s", T("On the player only"));
    else if (dac.streaming) {
        char rate[32];
        dac_words(&dac, rate, sizeof(rate));
        snprintf(out, size, T("On, playing %s"), rate);
    } else if (dac.active || dac.starting)
        snprintf(out, size, "%s", T("On, waiting"));
}
static const char *usb_transfer_words(void) {
    return oasis_card_lent ? (oasis_card_syncing ? T("Syncing with Oasis") : T("Shared with your computer"))
           : oasis_no_card && !oasis_card_problem ? T("No card in the player")
           : oasis_computer && oasis_card_held ? T("Computer connected, the card in use") /* D209 */
           : oasis_computer ? T("Computer connected") : T("Not connected");
}
/* The day of the newest backup, at the row's right. */
static void backup_words(char *out, size_t size) {
    static const char *const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    OasisBackup newest;
    int by = 0, bmo = 0, bd = 0;
    if (oasis_backups_list(&newest, 1, false) != 1)
        snprintf(out, size, "%s", T("No backups yet"));
    else if (sscanf(newest.made, "%d-%d-%d", &by, &bmo, &bd) == 3 && bmo >= 1 && bmo <= 12)
        snprintf(out, size, "%s %d", T(MONTHS[bmo - 1]), bd);
    else
        backup_when(&newest, out, size);
}
static void power_words(char *out, size_t size) {
    if (oasis_charge_controls || oasis_led_control)
        snprintf(out, size, "%s", oasis_charge_controls ? oasis.charge_limit ? T("Stops at 80%") : T("Charges to full")
                 : oasis.led_mode == LED_ON ? T("light on") : oasis.led_mode == LED_OFF ? T("light off") : T("light off when dark"));
    else
        snprintf(out, size, "%s", oasis.standby ? T("Standby on") : T("Standby off"));
}
/* A row of Settings' first page that opens another page. */
static void set_way(Group *g, const char *key) {
    char text[96] = "";
    SetPage page = set_page_of(key);
    if (page != SP_COUNT) {
        static const int ICONS[SP_COUNT] = {[SP_OUTPUT] = IC_WAVE, [SP_EQUALIZERS] = IC_EQ, [SP_VOLUME] = IC_VOLUME, [SP_PLAYING] = IC_PLAY,
                                            [SP_SPEECH] = IC_BOOK, [SP_NOW_PLAYING] = IC_PLAYBACK, [SP_MUSIC_PAGE] = IC_MUSIC,
                                            [SP_BROWSING] = IC_GRID, [SP_ALBUMS] = IC_ALBUM, [SP_ARTISTS] = IC_ARTIST, [SP_SLEEVES] = IC_FLOW,
                                            [SP_SYNC] = IC_LINK, [SP_RECEIVER] = IC_SPEAKER, [SP_USB] = IC_CARD, [SP_CARD] = IC_CARD};
        DarwinState d;
        DacState dac;
        int icon = ICONS[page];
        if (page == SP_OUTPUT && lib->darwin(&d)) {
            icon = TILE_DARWIN;
            snprintf(text, sizeof(text), T("%s gain"), T(GAIN_NAMES[d.gain]));
        } else if (page == SP_OUTPUT && dac_board() && lib->dac(&dac))
            snprintf(text, sizeof(text), T("%s gain"), T(GAIN_NAMES[dac.high_gain ? 2 : 0]));
        else if (page == SP_EQUALIZERS) {
            static const char *const NAMES[SOUND_KINDS] = {[SOUND_EQ] = "Equalizer", [SOUND_MSEB] = "MSEB", [SOUND_PARAM] = "Parametric EQ"};
            const char *on = NULL;
            for (int i = 0; i < SOUND_KINDS; i++) {
                SoundState s;
                if ((i != SOUND_MSEB || oasis_device()->hiby_os) && lib->sound(i, &s) && s.enabled)
                    on = on ? T("On") : T(NAMES[i]); /* more than one */
            }
            snprintf(text, sizeof(text), "%s", on ? on : T("Off"));
        } else if (page == SP_MUSIC_PAGE)
            snprintf(text, sizeof(text), "%s", oasis.music_tiles ? T("Tiles") : T("List"));
        else if (page == SP_ALBUMS)
            snprintf(text, sizeof(text), "%s", T(album_orders[oasis.album_order]));
        else if (page == SP_SYNC) { /* each asked in its own words, which the page follows as they change */
            OasisService s = {0};
            char each[96];
            if (oasis_wifisync)
                wifisync_words(each, sizeof(each));
            if (oasis_shared && oasis_wifisync)
                picks_words(each, sizeof(each));
            if (oasis_services && oasis_services->get(SERVICE_TRANSFER, &s))
                service_words(SERVICE_TRANSFER, each, sizeof(each));
            snprintf(text, sizeof(text), "%s", oasis.wifi_sync || s.on ? T("On") : T("Off"));
        } else if (page == SP_RECEIVER) {
            OasisService a = {0}, b = {0};
            char each[96];
            if (oasis_services->get(SERVICE_AIRPLAY, &a))
                service_words(SERVICE_AIRPLAY, each, sizeof(each));
            if (oasis_services->get(SERVICE_DLNA, &b))
                service_words(SERVICE_DLNA, each, sizeof(each));
            snprintf(text, sizeof(text), "%s", a.on || b.on ? T("On") : T("Off"));
        } else if (page == SP_USB) {
            OasisDac dac_now = {0};
            if (oasis_dac_get)
                oasis_dac_get(&dac_now);
            if (dac_now.streaming || dac_now.active || dac_now.starting)
                usb_dac_words(text, sizeof(text));
            else
                snprintf(text, sizeof(text), "%s", usb_transfer_words());
        }
        way(g, icon, T(set_page_title(page)), text, A_SERVICE_PAGE, SE_PAGE + page);
    } else if (!strcmp(key, "p-library")) {
        scan_words(text, sizeof(text));
        if (!text[0]) /* the covers after a scan (D281) */
            art_words_fit(text, sizeof(text), 196); /* as a share where all of it has no room at the right */
        way(g, IC_SCAN, T("Scan and folders"), text, A_PAGE, LIBRARY_PAGE);
    } else if (!strcmp(key, "p-organize")) {
        organize_words(text, sizeof(text));
        way(g, IC_ARTIST, T("Organize"), text, A_ORGANIZE_OPEN, 0);
    } else if (!strcmp(key, "p-display"))
        way(g, IC_SCREEN, T("Display"), oasis.theme_auto ? T("Automatic") : T(THEME_NAMES[theme_now()]), A_PAGE, SET_DISPLAY);
    else if (!strcmp(key, "p-home"))
        way(g, IC_HOME, T("Home"), T(HOME_VIEW_NAMES[home_view()]), A_CUSTOM_HOME, 0);
    else if (!strcmp(key, "p-controls"))
        way(g, IC_SWITCH_KEY, T("Buttons"), NULL, A_PAGE, SET_CONTROLS);
    else if (!strcmp(key, "quick"))
        way(g, IC_DOWN, T("Quick controls"), NULL, A_PAGE, SET_QUICK);
    else if (!strcmp(key, "wifi")) {
        wifi_words(text, sizeof(text));
        way(g, IC_WIFI, T("Wi-Fi"), text, A_WIFI_PAGE, 0);
    } else if (!strcmp(key, "bluetooth")) {
        bt_words(text, sizeof(text));
        way(g, IC_BLUETOOTH, T("Bluetooth"), text, A_BT_PAGE, 0);
    } else if (!strcmp(key, "power")) {
        power_words(text, sizeof(text));
        way(g, IC_BOLT, T("Battery and power"), text, A_PAGE, SET_POWER);
    } else if (!strcmp(key, "language"))
        way(g, IC_GLOBE, T("Language"), word_language ? word_language->name : "English", A_LANGUAGE_PAGE, 0);
    else if (!strcmp(key, "keyboard")) {
        /* A Japanese layout's name is two words, and under "Keyboard" at 240 wide a line has not the room for both.
         * LVGL breaks kana and kanji after any character, which left 字 alone on a second line: there the name is
         * broken where its space is (D514). The room is what grow() leaves a line under a name beside its chevron. */
        char name[48];
        lv_point_t size;
        snprintf(name, sizeof(name), "%s", keyboard_name());
        lv_text_get_size(&size, name, small, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if ((unsigned char)name[0] >= 0xe3 && strchr(name, ' ') && size.x > 424 - WD - 62 - 52)
            *strchr(name, ' ') = '\n';
        way(g, IC_KEYBOARD, T("Keyboard"), name, A_KEYBOARD_PAGE, 0);
    }
    else if (!strcmp(key, "clock")) {
        OasisClock now;
        oasis_clock_get(&now);
        clock_when(&now, text, sizeof(text));
        way(g, IC_CALENDAR, T("Date and time"), text, A_PAGE, SET_CLOCK);
    } else if (!strcmp(key, "p-backup")) { /* D153 */
        backup_words(text, sizeof(text));
        way(g, IC_ARCHIVE, T("Backup and restore"), text, A_PAGE, BACKUP_PAGE);
    } else if (!strcmp(key, "p-update")) {
        update_words(text, sizeof(text));
        way(g, IC_ARROW_DOWN, T("Software update"), text, A_UPDATE_ASK, 0);
    } else if (!strcmp(key, "about"))
        way(g, IC_INFO, T("About"), oasis_alone ? "Oasis Core" : oasis_session ? T("Dev session · Sonix backend") : T("UI test · demo library"),
            A_PAGE, SET_ABOUT);
    else
        assert(!"a row of the map that nothing draws");
}
static void reset_row(Group *g) { grow(g, IC_RESTART, T("Reset all settings"), own_line("reset"), END_NONE, false, NULL, A_ASK_RESET, 0); }
static int book_choice(int seconds, int otherwise) {
    return seconds == 10 ? 0 : seconds == 15 ? 1 : seconds == 30 ? 2 : seconds == 60 ? 3 : otherwise;
}
/* The row of a key of settings_map.c, as it is now. */
static void set_row(Group *g, const char *key, const SetFacts *f) {
    char text[128], part[48];
#define IS(k) (!strcmp(key, k))
#define SWITCH(icon, title, on, a, v) set_switch(g, icon, T(title), key, f, on, a, v)
    if (IS("darwin")) {
        DarwinState d;
        lib->darwin(&d);
        filter_parts(d.filter, part, sizeof(part));
        snprintf(text, sizeof(text), T("%s · %s gain"), part, T(GAIN_NAMES[d.gain]));
        way(g, TILE_DARWIN, T("Darwin"), text, A_DARWIN, 0);
    } else if (IS("dac")) {
        DacState d;
        lib->dac(&d);
        snprintf(text, sizeof(text), T("%s · %s gain"), dac_filter_name(&d, d.filter), T(GAIN_NAMES[d.high_gain ? 2 : 0]));
        way(g, IC_WAVE, T("DAC"), text, A_DARWIN, 0);
    } else if (IS("dsd") && f->dsd_fixed) /* said, with nothing to choose (D262, D277) */
        grow(g, IC_DISC, T("DSD output"), T(set_why(key, f)), END_NONE, false, NULL, 0, 0);
    else if (IS("dsd")) /* D170: DoP, the converter's own DSD, or PCM; Bluetooth always has PCM */
        dropdown(g, IC_DISC, T("DSD output"), DSD_OUTPUTS, 2, lib->play_setting(PLAY_DSD_PCM) ? 1 : 0, DROP_DSD_OUTPUT, A_PLAY_CHOICE);
    else if (IS("eq")) {
        sound_words(SOUND_EQ, text, sizeof(text));
        way(g, IC_EQ, T("Equalizer"), text, A_SOUND_PAGE, SOUND_EQ);
    } else if (IS("peq")) {
        sound_words(SOUND_PARAM, text, sizeof(text));
        way(g, IC_PEQ, T("Parametric EQ"), text, A_SOUND_PAGE, SOUND_PARAM);
    } else if (IS("mseb")) {
        sound_words(SOUND_MSEB, text, sizeof(text));
        way(g, IC_MSEB, T("MSEB"), text, A_SOUND_PAGE, SOUND_MSEB);
    } else if (IS("volume-limit")) {
        bool on;
        int limits[LIB_OUTPUTS];
        lib->volume_limit(&on, limits);
        way(g, IC_GAUGE, T("Volume limit"), on ? T("On") : T("Off"), A_PAGE, VOLUME_LIMIT_PAGE);
    } else if (IS("volume-start")) {
        int at = start_choices_make(lib->play_setting(PLAY_START_VOLUME));
        dropdown(g, IC_VOLUME, T("Volume at start"), start_choice_words, start_choice_count, at, DROP_START_VOLUME, A_PLAY_CHOICE);
    } else if (IS("balance")) {
        bool on;
        int at;
        lib->balance(&on, &at);
        balance_words(text, sizeof(text), at);
        way(g, IC_SLIDERS, T("Channel balance"), on ? text : T("Off"), A_PAGE, BALANCE_PAGE);
    } else if (IS("lineout")) /* D193: asked about before it goes on */
        SWITCH(IC_SPEAKER, "Line out", lib->play_setting(PLAY_LINEOUT) == 1, A_PLAY_SWITCH, PLAY_LINEOUT);
    else if (IS("digital-out")) /* D494: at once, as Shanling's own switch */
        SWITCH(IC_WAVE, "Digital output", lib->play_setting(PLAY_DIGITAL_OUT) == 1, A_PLAY_SWITCH, PLAY_DIGITAL_OUT);
    else if (IS("rg"))
        way(g, IC_LEVELS, T("Replay gain"), T(REPLAY_GAINS[lib->replay_gain()]), A_PAGE, REPLAY_GAIN_PAGE);
    else if (IS("gapless"))
        SWITCH(IC_LINK, "Gapless playback", lib->play_setting(PLAY_GAPLESS), A_PLAY_SWITCH, PLAY_GAPLESS);
    else if (IS("crossfade"))
        dropdown(g, IC_BLEND, T("Crossfade"), CROSSFADES, 7, nearest_choice(CROSSFADE_SECONDS, 7, lib->play_setting(PLAY_CROSSFADE)),
                 DROP_CROSSFADE, A_PLAY_CHOICE);
    else if (IS("albums-in-order"))
        SWITCH(IC_SHUFFLE, "Albums play in order", oasis.album_unshuffles, A_ALBUM_UNSHUFFLES, 0);
    else if (IS("shuffle-albums")) /* D407: the engine's, where it has it */
        SWITCH(IC_SHUFFLE, "Shuffle albums", lib->play_setting(PLAY_SHUFFLE_ALBUMS) == 1, A_PLAY_SWITCH, PLAY_SHUFFLE_ALBUMS);
    else if (IS("next-album-in-order")) /* D450: the same, and never on with it */
        SWITCH(IC_ALBUM, "Next album in order", lib->play_setting(PLAY_NEXT_IN_ORDER) == 1, A_PLAY_SWITCH, PLAY_NEXT_IN_ORDER);
    else if (IS("resume"))
        SWITCH(IC_BOOKMARK, "Resume where you left off", lib->play_setting(PLAY_RESUME), A_PLAY_SWITCH, PLAY_RESUME);
    else if (IS("skip-paused"))
        SWITCH(IC_PAUSE, "Stay paused when skipping", oasis.skip_stays_paused, A_SKIP_STAYS_PAUSED, 0);
    else if (IS("book-back"))
        dropdown(g, IC_SKIP_BACK, T("Skip back"), skip_words, 4, book_choice(oasis.book_back, 2), DROP_BOOK_BACK, A_BOOK_BACK);
    else if (IS("book-ahead"))
        dropdown(g, IC_SKIP_AHEAD, T("Skip ahead"), skip_words, 4, book_choice(oasis.book_ahead, 2), DROP_BOOK_AHEAD, A_BOOK_AHEAD);
    else if (IS("book-rewind"))
        dropdown(g, IC_PLAY, T("Rewind after a pause"), REWINDS, 4, nearest_choice(REWIND_SECONDS, 4, oasis.book_rewind), DROP_BOOK_REWIND, A_BOOK_REWIND);
    else if (IS("pod-back")) /* set apart from books': a sponsor skipped is not a sentence missed (D68) */
        dropdown(g, IC_SKIP_BACK, T("Skip back"), skip_words, 4, book_choice(oasis.episode_back, 1), DROP_EPISODE_BACK, A_EPISODE_BACK);
    else if (IS("pod-ahead"))
        dropdown(g, IC_SKIP_AHEAD, T("Skip ahead"), skip_words, 4, book_choice(oasis.episode_ahead, 2), DROP_EPISODE_AHEAD, A_EPISODE_AHEAD);
    else if (IS("pod-rewind"))
        dropdown(g, IC_PLAY, T("Rewind after a pause"), REWINDS, 4, nearest_choice(REWIND_SECONDS, 4, oasis.episode_rewind), DROP_EPISODE_REWIND,
                 A_EPISODE_REWIND);
    else if (IS("bar"))
        SWITCH(IC_PLAY, "Bottom player bar", oasis.bottom_player, A_BOTTOM_PLAYER, 0);
    else if (IS("next-bar"))
        SWITCH(IC_QUEUE, "Next track on Now Playing", oasis.next_bar, A_NEXT_BAR, 0);
    else if (IS("track-opens-np")) /* D443 */
        SWITCH(IC_PLAY, "Track opens Now Playing", oasis.track_opens, A_SKIP_STAYS_PAUSED, SWITCH_TRACK_OPENS);
    else if (IS("immersive")) /* D174 */
        SWITCH(IC_PICTURE, "Immersive Now Playing", oasis.immersive, A_NEXT_BAR, NOW_IMMERSIVE);
    else if (IS("categories")) {
        snprintf(text, sizeof(text), T("%d shown, in your order"), oasis.music_count);
        way(g, IC_MUSIC, T("Categories"), text, A_CUSTOM_MUSIC, 0);
    } else if (IS("music-counts"))
        SWITCH(IC_PAGE, "Show category counts", oasis.music_counts, A_MUSIC_COUNTS, 0);
    else if (IS("playlist-order"))
        way(g, IC_SORT, T("Playlist order"), T(playlist_orders[oasis.playlist_order]), A_PAGE, PLAYLIST_ORDER_PAGE);
    else if (IS("track-lengths")) /* D429 */
        SWITCH(IC_TIMER, "Show track lengths", oasis.track_lengths, A_TRACK_NUMBERS, ROWS_SET_LENGTHS);
    else if (IS("queue-numbers"))
        SWITCH(IC_LIST, "Show numbers in Up next", oasis.queue_numbers, A_TRACK_NUMBERS, ROWS_SET_QUEUE_NUMBERS);
    else if (IS("files-own")) /* D371 */
        SWITCH(IC_FOLDER, "Oasis's folders in Files", oasis.files_own, A_PLAYLIST_FILES, FILES_OWN);
    else if (IS("files-extras")) /* D406 */
        SWITCH(IC_PICTURE, "Lyrics and pictures in Files", oasis.files_extras, A_PLAYLIST_FILES, FILES_EXTRAS);
    else if (IS("album-order"))
        dropdown(g, IC_ORDER, T("Album order"), album_orders, ALBUM_ORDERS, oasis.album_order, DROP_ALBUM_ORDER, A_ALBUM_ORDER);
    else if (IS("albums")) /* D446 */
        dropdown(g, IC_ALBUM, T("Albums"), LIST_LOOKS, 2, oasis.albums_covers, DROP_ALBUMS_AS, A_PLAY_CHOICE);
    else if (IS("album-columns"))
        dropdown(g, IC_GRID, T("Columns of covers"), COLUMN_NAMES, POCKET ? 3 : 4, oasis.cover_columns ? cover_columns() - 1 : 0, DROP_COLUMNS,
                 A_PLAY_CHOICE);
    else if (IS("album-year"))
        SWITCH(IC_CALENDAR, "Show year", oasis.album_year, A_ALBUM_YEAR, 0);
    else if (IS("album-detailed"))
        SWITCH(IC_ALBUM, "Detailed album pages", oasis.detailed, A_DETAIL, 0);
    else if (IS("album-genre"))
        SWITCH(IC_TAG, "Show genre", oasis.album_genre, A_ALBUM_GENRE, 0);
    else if (IS("track-numbers"))
        SWITCH(IC_LIST, "Show track numbers", oasis.track_numbers, A_TRACK_NUMBERS, 0);
    else if (IS("discs"))
        dropdown(g, IC_DISC, T("Multi-disc albums"), disc_views, DISC_VIEWS, oasis.disc_view, DROP_DISCS, A_DISC_VIEW);
    else if (IS("artists-list")) /* D269 */
        dropdown(g, IC_ARTIST, T("Artists page"), artist_pages, 2, oasis.artists_all, DROP_ARTISTS_PAGE, A_PLAY_CHOICE);
    else if (IS("artists-style")) /* D446: the page's button too */
        dropdown(g, IC_GRID, T("Show artists as"), LIST_LOOKS, 2, oasis.artists_covers, DROP_ARTISTS_AS, A_PLAY_CHOICE);
    else if (IS("artist-counts"))
        SWITCH(IC_ARTIST, "Album counts for artists", oasis.artist_counts, A_ARTIST_COUNTS, 0);
    else if (IS("artist-head")) /* D447 */
        SWITCH(IC_ARTIST, "Artist page header", oasis.artist_head, A_SKIP_STAYS_PAUSED, SWITCH_ARTIST_HEAD);
    else if (IS("artist-albums"))
        dropdown(g, IC_ALBUM, T("Albums on artist pages"), ARTIST_LOOK_NAMES, ARTIST_LOOKS, artist_look(), DROP_ARTIST_ALBUMS, A_FLOW_ARTIST);
    else if (IS("artist-choice"))
        SWITCH(IC_SLIDERS, "Show this choice on artist pages", oasis.artist_choice, A_SKIP_STAYS_PAUSED, SWITCH_ARTIST_CHOICE);
    else if (IS("flow-immersive")) /* D190, D192, D259 */
        SWITCH(IC_FLOW, "Immersive " FLOW_LABEL, oasis.flow_immersive, A_FLOW, FLOW_IMMERSIVE_SWITCH);
    else if (IS("flow-slider")) /* D413 */
        SWITCH(IC_SLIDERS, FLOW_LABEL " slider", oasis.flow_slider, A_FLOW, FLOW_SLIDER_SWITCH);
    else if (IS("flow-own-shape")) /* D449 */
        SWITCH(IC_PICTURE, "Covers keep their shape", oasis.flow_own_shape, A_SKIP_STAYS_PAUSED, SWITCH_OWN_SHAPE);
    else if (IS("wifisync")) { /* D297 */
        wifisync_words(text, sizeof(text));
        way(g, IC_LINK, T("Wi-Fi sync"), text, A_SERVICE_PAGE, WS_OPEN);
    } else if (IS("picks")) { /* D327 */
        picks_words(text, sizeof(text));
        way(g, IC_BOX_CHECK, T("Pick music"), text, A_SERVICE_PAGE, PK_OPEN);
    } else if (IS("transfer") || IS("airplay") || IS("dlna")) {
        int which = IS("transfer") ? SERVICE_TRANSFER : IS("airplay") ? SERVICE_AIRPLAY : SERVICE_DLNA;
        service_words(which, text, sizeof(text));
        way(g, service_icon(which), T(SERVICE_TITLES[which]), text, A_SERVICE_PAGE, which);
    } else if (IS("usb-dac")) {
        usb_dac_words(text, sizeof(text));
        way(g, IC_WAVE, T("USB DAC"), text, A_PAGE, SET_DAC);
    } else if (IS("usb-transfer"))
        way(g, IC_CARD, T("USB transfer"), usb_transfer_words(), A_USB_TRANSFER, 0);
    else if (IS("sync-details")) /* D462 */
        way(g, IC_INFO, T("Sync details"), NULL, A_SERVICE_PAGE, WS_DETAILS);
    else if (IS("check-card"))
        grow(g, IC_CARD, T("Check card"), NULL, END_NONE, false, NULL, A_ASK_RESET, CHECK_OPEN);
    else if (IS("format-card")) /* D292 */
        grow(g, IC_CARD, T("Format card"), NULL, END_NONE, false, NULL, A_ASK_RESET, FORMAT_OPEN);
    else if (IS("reset"))
        reset_row(g);
    else
        set_way(g, key);
#undef SWITCH
#undef IS
}
/* One page of the map: a heading for each section where there are two or more, or one with something to explain. */
static void set_page(SetPage page) {
    SetFacts f;
    SetSection s[12];
    set_facts(&f);
    int n = set_sections(page, &f, s, 12), y = 0;
    for (int i = 0; i < n; i++) {
        SetAbout a[ABOUT_ITEMS];
        char section[80];
        snprintf(section, sizeof(section), "%s/%s", set_page_name(page), s[i].title);
        int about = set_about(section, &f, a, ABOUT_ITEMS), from = 0;
        if (n > 1 || about)
            y = about_heading(body, s[i].caps, s[i].title, y, a, about);
        if (!strcmp(s[i].rows[0], "music-view")) {
            segmented(body, y, T("Tiles"), T("List"), A_MUSIC_VIEW, !oasis.music_tiles);
            find_here(T("Music page"), body, 0, y, 432 - WD, 52);
            y += 68;
            from = 1;
        }
        Group g = group(body, y);
        for (int k = from; k < s[i].count; k++)
            set_row(&g, s[i].rows[k], &f);
        y = group_end(&g);
    }
}
/* Settings, or a page of it, drawn as things change under it. */
static bool settings_showing(void) { return route.page == SETTINGS || route.page == SET_PAGE; }
/* The page that has this setting, Settings itself for one that is none of the map's pages'. */
static Route setting_route(const char *key) {
    SetFacts f;
    set_facts(&f);
    for (int page = SP_FIRST; page < SP_COUNT; page++) {
        SetSection s[12];
        int n = set_sections((SetPage)page, &f, s, 12);
        for (int i = 0; i < n; i++)
            for (int k = 0; k < s[i].count; k++)
                if (!strcmp(s[i].rows[k], key))
                    return page == SP_FIRST ? (Route){SETTINGS, -1, 0, 0, 0} : (Route){SET_PAGE, page, 0, 0, 0};
    }
    return (Route){SETTINGS, -1, 0, 0, 0};
}
static void open_setting(const char *key) {
    Route to = setting_route(key);
    navigate(to.page, to.id);
}
/* ---- The search ---- */
/* What opens each page that makes its own rows, as the row that leads to it does. */
static void find_go(int page) {
    static const struct {
        int a, v;
    } OPENS[FIND_PAGES - SP_COUNT] = {
        [FIND_LIBRARY - SP_COUNT] = {A_PAGE, LIBRARY_PAGE}, [FIND_ORGANIZE - SP_COUNT] = {A_ORGANIZE_OPEN, 0},
        [FIND_DISPLAY - SP_COUNT] = {A_PAGE, SET_DISPLAY}, [FIND_HOME - SP_COUNT] = {A_CUSTOM_HOME, 0},
        [FIND_CONTROLS - SP_COUNT] = {A_PAGE, SET_CONTROLS}, [FIND_QUICK - SP_COUNT] = {A_PAGE, SET_QUICK},
        [FIND_WIFI - SP_COUNT] = {A_WIFI_PAGE, 0}, [FIND_BLUETOOTH - SP_COUNT] = {A_BT_PAGE, 0},
        [FIND_POWER - SP_COUNT] = {A_PAGE, SET_POWER}, [FIND_LANGUAGE - SP_COUNT] = {A_LANGUAGE_PAGE, 0},
        [FIND_KEYBOARD - SP_COUNT] = {A_KEYBOARD_PAGE, 0}, [FIND_CLOCK - SP_COUNT] = {A_PAGE, SET_CLOCK},
        [FIND_BACKUP - SP_COUNT] = {A_PAGE, BACKUP_PAGE}, [FIND_ABOUT - SP_COUNT] = {A_PAGE, SET_ABOUT},
        [FIND_DAC - SP_COUNT] = {A_DARWIN, 0}, [FIND_DARWIN - SP_COUNT] = {A_DARWIN, 0},
        [FIND_EQ - SP_COUNT] = {A_SOUND_PAGE, SOUND_EQ}, [FIND_PEQ - SP_COUNT] = {A_SOUND_PAGE, SOUND_PARAM},
        [FIND_MSEB - SP_COUNT] = {A_SOUND_PAGE, SOUND_MSEB}, [FIND_LIMIT - SP_COUNT] = {A_PAGE, VOLUME_LIMIT_PAGE},
        [FIND_BALANCE - SP_COUNT] = {A_PAGE, BALANCE_PAGE}, [FIND_REPLAY_GAIN - SP_COUNT] = {A_PAGE, REPLAY_GAIN_PAGE},
        [FIND_CATEGORIES - SP_COUNT] = {A_CUSTOM_MUSIC, 0}, [FIND_PLAYLIST_ORDER - SP_COUNT] = {A_PAGE, PLAYLIST_ORDER_PAGE},
        [FIND_WIFI_SYNC - SP_COUNT] = {A_SERVICE_PAGE, WS_OPEN}, [FIND_PICKS - SP_COUNT] = {A_SERVICE_PAGE, PK_OPEN},
        [FIND_TRANSFER - SP_COUNT] = {A_SERVICE_PAGE, SERVICE_TRANSFER}, [FIND_AIRPLAY - SP_COUNT] = {A_SERVICE_PAGE, SERVICE_AIRPLAY},
        [FIND_DLNA - SP_COUNT] = {A_SERVICE_PAGE, SERVICE_DLNA}, [FIND_USB_DAC - SP_COUNT] = {A_PAGE, SET_DAC},
        [FIND_SCREEN_OFF - SP_COUNT] = {A_SCREEN_OFF, 0}, [FIND_SAVER - SP_COUNT] = {A_SAVER_PAGE, 0},
        [FIND_LOGO - SP_COUNT] = {A_LOGO_PAGE, 0}, [FIND_DOUBLE - SP_COUNT] = {A_DOUBLE_PAGE, 0},
        [FIND_LICENSES - SP_COUNT] = {A_PAGE, SET_LICENSES}, [FIND_STATISTICS - SP_COUNT] = {A_PAGE, STATS_PAGE},
        [FIND_DUPLICATES - SP_COUNT] = {A_PAGE, DUPLICATES_PAGE},
    };
    if (page == SP_FIRST)
        navigate(SETTINGS, -1);
    else if (page < SP_COUNT)
        navigate(SET_PAGE, page);
    else
        action(OPENS[page - SP_COUNT].a, OPENS[page - SP_COUNT].v);
}
/* One that was found: a page it only leads to, or the page it is on, where it is lit. Nothing is changed by it. */
static void find_open(const Findable *f) {
    Findable it = *f;
    find_typing = false;
    find_go(it.opens >= 0 ? it.opens : it.page);
    if (it.opens >= 0 || route.page == SET_FIND)
        return;
    memset(&sought, 0, sizeof(sought));
    sought.on = sought.fresh = true;
    sought.page = route.page, sought.id = route.id;
    sought.own = (Sought){.caps = it.caps, .section = it.section, .title = it.title};
    for (int i = 0; i < find_count && it.needs; i++)
        if (find_every[i].page == it.page && !strcmp(find_every[i].key, it.needs))
            sought.with = (Sought){.caps = find_every[i].caps, .section = find_every[i].section, .title = find_every[i].title};
}
/* A page about to be drawn: whether what was found is on it, and every row to say its name again. */
static void sought_begin(void) {
    sought.light = NULL; /* it goes with the page it was on */
    if (sought.on && (route.page != sought.page || route.id != sought.id || (sought.since && lv_tick_elaps(sought.since) >= SOUGHT_MS)))
        sought.on = false;
    sought.drawing = sought.on;
    Sought *both[] = {&sought.own, &sought.with};
    for (int i = 0; i < 2; i++)
        both[i]->under = true, both[i]->named = false, both[i]->o = both[i]->head = NULL;
}
/* Drawn: the row in the middle of the page, or as near as the page goes, and the light over it, as the V1's selection
 * looks. Drawn again meanwhile, the page stays where it is. */
static void sought_show(void) {
    sought.drawing = false;
    if (!sought.on)
        return;
    const Sought *t = sought.own.o ? &sought.own : sought.with.o ? &sought.with : &sought.own;
    lv_obj_t *o = t->o ? t->o : t->head;
    if (!o)
        return;
    bool part = t->o && t->part.x2 > 0;
    sought.light = box(o, part ? t->part.x1 : 0, part ? t->part.y1 : 0, part ? lv_area_get_width(&t->part) : lv_obj_get_width(o),
                       part ? lv_area_get_height(&t->part) : lv_obj_get_height(o), accent);
    lv_obj_set_style_radius(sought.light, part ? R_CONTROL : lv_obj_get_style_radius(o, 0), 0);
    lv_obj_set_style_bg_opa(sought.light, 36, 0);
    lv_obj_set_clickable(sought.light, false);
    if (!sought.fresh)
        return;
    sought.fresh = false;
    sought.since = lv_tick_get();
    lv_obj_update_layout(body);
    lv_area_t a, b;
    lv_obj_get_coords(sought.light, &a);
    lv_obj_get_coords(body, &b);
    int tall = lv_area_get_height(&a), seen = lv_area_get_height(&b), at = a.y1 - b.y1 + lv_obj_get_scroll_y(body);
    int to = tall > seen ? at - 28 : at - (seen - tall) / 2, most = lv_obj_get_scroll_y(body) + lv_obj_get_scroll_bottom(body);
    lv_obj_scroll_to_y(body, LV_MAX(LV_MIN(to, most), 0), LV_ANIM_OFF);
}
/* The light, 1.2 s and then away over a moment, or at once with Reduced motion. */
static bool sought_tick(void) {
    int past = (int)lv_tick_elaps(sought.since) - SOUGHT_MS;
    if (past < 0)
        return false;
    if (oasis.reduced_motion || past >= SOUGHT_FADE_MS) {
        lv_obj_delete(sought.light);
        sought.light = NULL;
        sought.on = false;
    } else
        lv_obj_set_style_bg_opa(sought.light, (lv_opa_t)(36 * (SOUGHT_FADE_MS - past) / SOUGHT_FADE_MS), 0);
    return true;
}
static int find_icons[FIND_MAX]; /* each found so far, UNDER_ICON for one not asked for yet */
/* The icon of a setting's own row, or for one on a page that makes its own rows, of the row that leads there. */
static int find_icon_of(int i, const SetFacts *f) {
    const Findable *it = &find_every[i];
    if (find_icons[i] != UNDER_ICON)
        return find_icons[i];
    if (it->page < SP_COUNT && strcmp(it->key, "music-view")) {
        Group none = {0};
        int icon = NO_ICON, open = drop_open;
        icon_wanted = &icon;
        drop_open = DROP_NONE;
        set_row(&none, it->key, f);
        drop_open = open;
        icon_wanted = NULL;
        return find_icons[i] = icon;
    }
    for (int k = 0; k < find_count; k++)
        if (find_every[k].opens == it->page)
            return find_icons[i] = find_icon_of(k, f);
    return NO_ICON;
}
static const char *find_words(const char *english) { return T(english); }
/* Shorter where the keyboard leaves little over it: two results show on every player. */
#define FIND_FIELD_H (POCKET ? 32 : SCREEN_H < 640 ? 48 : 56)
/* One of what was found: its icon, its name, and where it is; each on as many lines as it needs. */
static void found_row(Group *g, int place, const SetFacts *f) {
    const Findable *it = &find_every[find_places[place]];
    bool tight = SCREEN_H < 640;
    int icon = find_icon_of(find_places[place], f), tx = POCKET ? 40 : 62, w = 424 - WD - tx - 12, pad = POCKET ? 2 : tight ? 3 : COMPACT ? 8 : 12;
    lv_font_t *name_font = POCKET ? small : normal, *where_font = POCKET ? tiny : small;
    char where[200];
    find_where(find_every, find_count, it, find_words, where, sizeof(where));
    lv_point_t name, under = {0, 0};
    lv_text_get_size(&name, T(it->title), name_font, 0, 0, w, LV_TEXT_FLAG_NONE);
    if (where[0])
        lv_text_get_size(&under, where, where_font, 0, 0, w, LV_TEXT_FLAG_NONE);
    int least = POCKET ? 40 : tight ? 48 : 64, h = LV_MAX(name.y + under.y + 2 * pad, least), top = (h - name.y - under.y) / 2;
    if (g->y > 4)
        lv_obj_set_clickable(box(g->card, tx + 4, g->y, 424 - WD - tx - 4, 1, line), false);
    lv_obj_t *row = quiet(button(g->card, "", 4, g->y, 424 - WD, h, A_SERVICE_PAGE, SE_FOUND + place));
    lv_obj_set_style_radius(row, R_CONTROL, 0);
    if (POCKET && icon != TILE_DARWIN && icon != NO_ICON)
        small_icon(row, icon, 8, (h - 24) / 2, accent);
    else if (icon != NO_ICON) {
        lv_obj_t *tile = icon_tile(row, icon, POCKET ? 0 : 12, (h - 40) / 2);
        if (POCKET)
            lv_image_set_scale(tile, 256 * 24 / 40);
    }
    lv_obj_set_height(label(row, T(it->title), tx, top, w, name_font, ink), name.y);
    if (where[0])
        lv_obj_set_height(label(row, where, tx, top + name.y, w, where_font, muted), under.y);
    g->y += h;
}
static void find_fill(void) {
    SetFacts f;
    set_facts(&f);
    find_n = find_settings(find_every, find_count, find_text_now, find_words, find_places, FIND_SHOWN);
    lv_obj_set_hidden(find_clear, !find_text_now[0]);
    const char *t = find_text_now;
    while (*t == ' ')
        t++;
    lv_obj_t *page = body;
    body = find_list; /* group and note draw into body */
    int y = 0;
    if (find_n) {
        /* with the keyboard up, twice what shows over it at most: drawn again with each letter, where a row is 6 ms */
        int rows_now = find_typing && find_n > FIND_TYPING ? FIND_TYPING : find_n;
        Group g = group(body, 0);
        for (int i = 0; i < rows_now; i++)
            found_row(&g, i, &f);
        y = group_end(&g);
    } else if (*t) {
        char none[200];
        snprintf(none, sizeof(none), T("No setting for “%s”."), t);
        y = note(none, 0);
    }
    lv_obj_set_height(find_list, y + 8);
    body = page;
}
/* The field and what it finds, as it is typed; the keyboard sits under them until Done. */
static void find_page(void) {
    SetFacts f;
    set_facts(&f);
    find_count = find_all(&f, find_every, FIND_MAX);
    for (int i = 0; i < find_count; i++)
        find_icons[i] = UNDER_ICON;
    int fw = 432 - WD, fh = FIND_FIELD_H, words_x = POCKET ? 38 : 52, clear = POCKET ? fh : 48;
    lv_obj_t *field = search_field(fh, find_typing, A_SERVICE_PAGE, SE_FIND_FIELD);
    search_field_text = label(field, "", words_x, (fh - lv_font_get_line_height(normal)) / 2, fw - words_x - clear, normal, ink);
    search_field_show();
    find_clear = icon_button(field, IC_CLOSE, fw - clear, (fh - clear) / 2, clear, clear, A_SERVICE_PAGE, SE_FIND_CLEAR, muted);
    find_list = box(body, 0, fh + (POCKET ? 4 : 8), fw, 8, bg);
    lv_obj_set_style_bg_opa(find_list, LV_OPA_TRANSP, 0);
    find_fill();
}
static void find_edited(void) {
    if (!find_list) {
        pending = true;
        return;
    }
    search_field_show();
    lv_obj_clean(find_list);
    label_building = root; /* its labels wait for the whole of it (D246) */
    find_fill();
    label_building = NULL;
    if (label_refresh_cb)
        label_release(find_list, lv_display_get_default());
    lv_obj_update_layout(body);
    lv_obj_scroll_to_y(body, 0, LV_ANIM_OFF);
    hint_changed = true;
}
