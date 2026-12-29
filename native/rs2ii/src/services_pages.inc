/* What runs over Wi-Fi (R1 port, November 2026): AirPlay, Wi-Fi transfer and
 * DLNA, on one page each, the same shape: the switch,
 * what it is doing, and what it needs. Part of ui.c, included after the Wi-Fi
 * and Bluetooth pages; what they read and drive is wireless.h's oasis_services. */

static const char *const SERVICE_TITLES[SERVICES] = {"AirPlay", "Wi-Fi transfer", "DLNA"};
static OasisService service_shown, services_listed[SERVICES]; /* what the page, and Settings, were built from */
static uint32_t service_ticked_at;
static lv_obj_t *service_art; /* the cover on the page, or NULL */
#define SERVICE_TICK_MS 1000

static int service_icon(int which) {
    return which == SERVICE_AIRPLAY ? IC_AIRPLAY : which == SERVICE_TRANSFER ? IC_UPLOAD : IC_CAST;
}
static bool wifi_joined(void) {
    OasisWifi w;
    if (!oasis_wifi)
        return false;
    oasis_wifi->get(&w);
    return w.state == WIFI_CONNECTED;
}
/* Settings' line under each. */
static void service_words(int which, char *out, size_t size) {
    OasisService s;
    oasis_services->get(which, &s);
    services_listed[which] = s;
    if (!s.on)
        snprintf(out, size, "%s", T("Off"));
    else if (which == SERVICE_TRANSFER)
        snprintf(out, size, "%s", s.running && s.address[0] ? s.address : T("Starting"));
    else if (s.playing)
        snprintf(out, size, "%s", T("Playing"));
    else if (s.connected)
        snprintf(out, size, "%s", T("Connected"));
    else
        snprintf(out, size, "%s", T("On, waiting"));
}
/* A service's own words beside its icon, on as many lines as they need (a narrow player has 80 to 200 px for them), one
 * line in its place as ever: what the lines past the first take. */
static int service_says(lv_obj_t *card, const char *words, int y, lv_font_t *f, uint32_t color) {
    return wrapped(label(card, words, 92, y, (320 - WD), f, color));
}
/* An address, which is no use cut short: in the largest type that has room for the whole of it. */
static int service_address(lv_obj_t *card, const char *address, int x, int y, int w, lv_font_t *f, uint32_t color) {
    lv_font_t *fits = fitting_any(address, f, fitting_any(address, normal, fitting_any(address, small, tiny, w), w), w);
    label(card, address, x, y, w, fits, color);
    return lv_font_get_line_height(fits);
}
/* What a phone plays, with the cover it sent (D496): the picture as wide as the card has room for, or as leaves the words
 * under it on the screen without a scroll. Where that is less than 120 (the V1's 240x320) it takes the icon's place, the
 * words beside it as ever. False where the card is still to be written. */
#define SERVICE_ART_MIN 120
static bool service_art_at(lv_obj_t *card, int x, int y, int side) {
    const void *picture = oasis_services->cover(route.id, side);
    if (!picture)
        return false;
    service_art = lv_image_create(card);
    lv_image_set_src(service_art, picture);
    lv_obj_set_size(service_art, side, side);
    lv_obj_set_pos(service_art, x, y);
    lv_obj_set_clickable(service_art, false);
    return true;
}
static bool service_cover_card(lv_obj_t *card, int card_y, const OasisService *s, const char *line, int *height) {
    int title_h = lv_font_get_line_height(bold), line_h = line[0] ? 6 + lv_font_get_line_height(small) : 0;
    lv_obj_update_layout(body);
    int side = lv_obj_get_height(body) - card_y - 20 - 16 - title_h - line_h - 20;
    side = LV_MIN(side, 392 - WD);
    if (side < SERVICE_ART_MIN) {
        service_art_at(card, 20, 22, 56);
        return false;
    }
    if (!service_art_at(card, (432 - WD - side) / 2, 20, side))
        return false;
    int y = 20 + side + 16;
    const char *title = s->title[0] ? s->title : s->playing ? T("Playing") : T("Connected");
    label(card, title, 20, y, (392 - WD), bold, ink);
    y += title_h;
    if (line[0])
        label(card, line, 20, y + 6, (392 - WD), small, muted);
    *height = y + line_h + 20;
    return true;
}
static void service_page(void) {
    int which = route.id;
    OasisService s;
    service_art = NULL;
    if (which < 0 || which >= SERVICES || !oasis_services->get(which, &s))
        return;
    service_shown = s;
    static const struct {
        const char *section, *caps;
    } ABOUT[SERVICES] = {[SERVICE_AIRPLAY] = {"airplay/AirPlay", "AIRPLAY"},
                         [SERVICE_DLNA] = {"dlna/DLNA", "DLNA"},
                         [SERVICE_TRANSFER] = {"transfer/Wi-Fi transfer", "WI-FI TRANSFER"}};
    Group g = group(body, own_section(ABOUT[which].section, ABOUT[which].caps, SERVICE_TITLES[which], 0));
    grow(&g, service_icon(which), T(SERVICE_TITLES[which]), NULL, END_SWITCH, s.on, NULL, A_SERVICE_SWITCH, which);
    int y = group_end(&g);
    if (!wifi_joined()) {
        char wifi_text[96];
        wifi_words(wifi_text, sizeof(wifi_text));
        g = group(body, y);
        grow(&g, IC_WIFI, T("Wi-Fi"), wifi_text, END_CHEVRON, false, NULL, A_WIFI_PAGE, 0);
        note(T("This needs a Wi-Fi network joined."), group_end(&g));
        return;
    }
    if (s.on) {
        lv_obj_t *card = box(body, 0, y, (432 - WD), 10, surface);
        card_shape(card);
        lv_obj_set_clickable(card, false);
        int cy = 26;
        char words[280] = "";
        if (s.connected && (s.artist[0] || s.album[0]))
            snprintf(words, sizeof(words), "%s%s%s", s.artist, s.artist[0] && s.album[0] ? " · " : "", s.album);
        bool art = s.connected && s.cover && !s.busy && service_cover_card(card, y, &s, words, &cy);
        if (!service_art) {
            lv_obj_t *mark = box(card, 20, 22, 56, 56, s.connected || s.running ? accent : raised);
            lv_obj_set_style_radius(mark, 16, 0);
            icon_at(mark, service_icon(which), 12, 12, s.connected || s.running ? on_accent : accent);
        }
        if (art) {
        } else if (which == SERVICE_TRANSFER) {
            const char *says = s.running ? T("Open in a browser") : T("Starting");
            bool named = s.url[0] && strcmp(s.url, s.address);
            if (!WD) {
                service_says(card, says, cy, small, muted);
                if (s.running) {
                    service_address(card, s.address, 92, cy + 30, 320, bold, ink);
                    if (named) {
                        service_address(card, s.url, 92, cy + 66, 320, small, accent);
                        cy += 36;
                    }
                    cy += 40;
                }
                cy += 48;
            } else { /* the words beside the icon, level with it, and the addresses under it in the card's whole width (D482) */
                int line_h = lv_font_get_line_height(small);
                lv_obj_t *l = label(card, says, 92, 0, (320 - WD), small, muted);
                lv_obj_set_y(l, 22 + (56 - line_h - wrapped(l)) / 2);
                cy = 78;
                if (s.running) {
                    cy += 12 + service_address(card, s.address, 20, cy + 12, (392 - WD), bold, ink);
                    if (named)
                        cy += 6 + service_address(card, s.url, 20, cy + 6, (392 - WD), small, accent);
                }
                cy += 20;
            }
        } else if (s.busy) {
            cy += service_says(card, T("Getting the track"), cy, bold, ink);
            if (s.title[0])
                label(card, s.title, 92, cy + 36, (320 - WD), small, muted);
            cy += 76;
        } else if (s.connected) {
            label(card, s.title[0] ? s.title : s.playing ? T("Playing") : T("Connected"), 92, cy, (320 - WD), bold, ink);
            if (words[0])
                label(card, words, 92, cy + 36, (320 - WD), small, muted);
            cy += 76;
        } else {
            label(card, T("Waiting"), 92, cy, (320 - WD), bold, ink);
            snprintf(words, sizeof(words), T("Phones and computers on this network see %s."), s.name);
            lv_obj_t *l = label(card, words, 92, cy + 36, (320 - WD), small, muted);
            lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
            lv_obj_set_height(l, LV_SIZE_CONTENT);
            lv_obj_update_layout(l);
            cy += 56 + lv_obj_get_height(l);
        }
        if (s.error[0]) {
            lv_obj_t *l = label(card, s.error, 20, cy, (392 - WD), small, danger);
            lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
            lv_obj_set_height(l, LV_SIZE_CONTENT);
            lv_obj_update_layout(l);
            cy += lv_obj_get_height(l) + 16;
        }
        cy = LV_MAX(cy, 100); /* the icon whole, with what is over it under it */
        lv_obj_set_height(card, cy);
        y += cy + 16;
    }
    note(which == SERVICE_AIRPLAY
             ? T("A phone or a computer on the same network plays out of this player's own DAC. It stays on until switched "
                 "off, and what plays here stops when a phone starts.")
         : which == SERVICE_TRANSFER
             ? T("On a computer on the same network, open the address in a browser to add music and files to the card. "
                 "Music here stops while it is on, and leaving this page stops it.")
         : which == SERVICE_DLNA
             ? T("A controller app on a phone or computer on the same network plays its music here, out of this player's "
                 "own DAC. The queue stays on the controller: next and previous are its.")
             : "",
         y);
}
/* What a controller asked, carried out through the player's own playback (wireless.h): the file
 * played as a folder of one, which ends the queue there and lets the controller send the next. */
static void remote_apply(const OasisRemote *c) {
    switch (c->kind) {
    case REMOTE_PLAY: {
        char folder[512];
        snprintf(folder, sizeof(folder), "%s", c->path);
        char *slash = strrchr(folder, '/');
        if (!slash)
            break;
        *slash = 0;
        const char *one[1] = {slash + 1};
        if (lib->file_play(folder, one, 1, 0)) {
            if (c->seconds > 0)
                lib->seek(c->seconds);
            if (route.page != PLAYER) /* it came from outside: the player shows that something is happening */
                navigate(PLAYER, 0);
        }
        break;
    }
    case REMOTE_PAUSE:
        if (lib->playing())
            lib->toggle();
        break;
    case REMOTE_RESUME:
        if (!lib->playing())
            lib->toggle();
        break;
    case REMOTE_STOP:
        if (lib->playing())
            lib->toggle();
        break;
    case REMOTE_SEEK:
        lib->seek(c->seconds);
        break;
    }
    pending = true;
}
/* Play, next and previous, however asked (the buttons, the Fn slider, the screen): the phone's while
 * receiving over Bluetooth; next and previous a controller's while it owns what plays. */
static bool remote_route_key(int a) {
    if (bt_route_key(a))
        return true;
    if (!oasis_services || a == A_TOGGLE_PLAY)
        return false;
    for (int i = 0; i < SERVICES; i++)
        if (oasis_services->key(i, a == A_NEXT ? 1 : 2))
            return true;
    return false;
}
static void service_action(int a, int v) {
    if (v < 0 || v >= SERVICES)
        return;
    OasisService s;
    if (!oasis_services->get(v, &s))
        return;
    switch (a) {
    case A_SERVICE_PAGE:
        navigate(SERVICE_PAGE, v);
        service_ticked_at = 0;
        break;
    case A_SERVICE_SWITCH:
        if (!s.on && !wifi_joined()) {
            tell(T("Join a Wi-Fi network first"));
            break;
        }
        if (!s.on && v == SERVICE_TRANSFER) {
            oasis_services->accent(accent); /* the page in the browser in this player's colour */
            if (lib->playing()) {           /* the card is the browser's while the server is up */
                action(A_TOGGLE_PLAY, 0);
                tell(T("Music stops while Wi-Fi transfer is on"));
            }
        }
        oasis_services->set(v, !s.on);
        if (s.on && v == SERVICE_TRANSFER) /* what the browser changed, looked for as a card back from a computer */
            lib->scan(SCAN_CHANGES, NULL, 0);
        pending = true;
        break;
    }
}
/* Once a frame: the transfer ends when its page is left; the page open gets its tick and follows
 * what it shows; Settings follows the lines it shows. */
static void services_poll(void) {
    if (!oasis_services)
        return;
    OasisService s;
    if (oasis_services->get(SERVICE_TRANSFER, &s) && s.on && !(route.page == SERVICE_PAGE && route.id == SERVICE_TRANSFER)) {
        oasis_services->set(SERVICE_TRANSFER, false);
        lib->scan(SCAN_CHANGES, NULL, 0);
    }
    /* A controller's commands work with its page closed too: that is when they are sent. */
    OasisRemote c;
    for (int i = 0; i < SERVICES; i++)
        while (oasis_services->command(i, &c))
            remote_apply(&c);
    static uint32_t progress_at;
    if (lv_tick_get() - progress_at >= SERVICE_TICK_MS) { /* where the track is, for a controller's own bar */
        progress_at = lv_tick_get();
        if (oasis_services->get(SERVICE_DLNA, &s) && s.on && !(route.page == SERVICE_PAGE && route.id == SERVICE_DLNA))
            oasis_services->tick(SERVICE_DLNA);
    }
    if (route.page == SERVICE_PAGE && oasis_services->get(route.id, &s)) {
        if (!service_ticked_at || lv_tick_get() - service_ticked_at >= SERVICE_TICK_MS) {
            oasis_services->tick(route.id);
            service_ticked_at = lv_tick_get();
        }
        if (s.on != service_shown.on || s.running != service_shown.running || s.connected != service_shown.connected ||
            s.playing != service_shown.playing || s.serial != service_shown.serial || strcmp(s.title, service_shown.title) ||
            strcmp(s.address, service_shown.address) || strcmp(s.error, service_shown.error)) {
            service_shown = s;
            pending = true;
        }
    }
    if (settings_showing())
        for (int i = 0; i < SERVICES; i++)
            if (oasis_services->get(i, &s) && (s.on != services_listed[i].on || s.running != services_listed[i].running ||
                                               s.playing != services_listed[i].playing ||
                                               s.connected != services_listed[i].connected)) {
                services_listed[i] = s;
                pending = true;
            }
}

/* The radios in the status line, after the volume: Wi-Fi with its bars while joined, Bluetooth while it
 * is on, in the ink once something is connected (D169), in Wi-Fi's place when Wi-Fi is not there.
 * Changed in place, and only when what they say changes, so a frame is not redrawn for nothing. Only
 * on a player with a radio. */
static lv_obj_t *status_wifi, *status_bt;
static int status_wifi_shown = -2, status_bt_shown = -2; /* bars or 0 on 1 connected, -1 hidden; -2 not yet drawn */
static int status_radios_x, status_radios_end; /* where they start, and what they stop before: the time */
static void radio_status_show(void) {
    int wifi_now = -1, bt_now = -1;
    if (oasis_wifi) {
        OasisWifi w;
        oasis_wifi->get(&w);
        if (w.state == WIFI_CONNECTED)
            wifi_now = w.bars;
    }
    if (status_radios_x + 24 > status_radios_end) /* no room after a tag on a narrow screen: the pull-down has it (D494) */
        wifi_now = -1;
    if (oasis_bt) {
        OasisBt b;
        oasis_bt->get(&b);
        if (b.on || b.state != BT_OFF)
            bt_now = b.state == BT_CONNECTED;
    }
    if (status_radios_x + (wifi_now >= 0 ? 26 : 0) + 24 > status_radios_end)
        bt_now = -1;
    bool wifi_moved = (wifi_now < 0) != (status_wifi_shown < 0);
    if (status_wifi && wifi_now != status_wifi_shown) {
        lv_obj_set_hidden(status_wifi, wifi_now < 0);
        if (wifi_now >= 0)
            lv_image_set_src(status_wifi, &icon_small_images[wifi_icon(wifi_now)]);
        status_wifi_shown = wifi_now;
    }
    if (status_bt && (bt_now != status_bt_shown || wifi_moved)) {
        lv_obj_set_hidden(status_bt, bt_now < 0);
        lv_obj_set_x(status_bt, status_radios_x + (status_wifi_shown >= 0 ? 26 : 0));
        lv_obj_set_style_image_recolor(status_bt, lv_color_hex(bt_now > 0 ? ink : muted), 0);
        status_bt_shown = bt_now;
    }
}
static void radio_status_build(lv_obj_t *status, int x, int end) { /* x: where they start, after the volume and any tag; end: what they stop before */
    status_wifi = status_bt = NULL;
    if (!oasis_wifi && !oasis_bt)
        return;
    status_wifi = small_icon(status, IC_WIFI, x, 5, muted);
    status_bt = small_icon(status, IC_BLUETOOTH, x + 26, 5, muted);
    status_radios_x = x;
    status_radios_end = end;
    status_wifi_shown = status_bt_shown = -2;
    radio_status_show();
}
