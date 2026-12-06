/* Wi-Fi sync's pages (D297): Oasis Core on a Mac or a PC syncs this player's card over the network, as it does a card
 * in a reader. Part of ui.c, included after services_pages.inc; what they read and drive is wireless.h's
 * oasis_wifisync, and the setting wifi_sync, by which the session starts and stops the service.
 *
 *   Settings, Connections   Wi-Fi sync, its state at the row's right
 *   its page                the switch; what it is doing (waiting, connected, syncing and how far); Sync now; the
 *                           computers paired, each with a page of its own: Disconnect or Reconnect, and Forget
 *   a sheet over any page   a computer asking to pair: its name, the six digits, Pair and Don't pair
 *
 * The actions enum is full (A_EXIT), so Wi-Fi sync's actions are A_SERVICE_PAGE's values from WS_ACT on (ui.c). */

static WifiSyncState ws_shown;
static WifiSyncComputer ws_list_shown[WIFI_SYNC_COMPUTERS];
static int ws_list_count;
static char ws_target_id[64], ws_target_name[WIFI_SYNC_NAME];
static char ws_settings_words[64]; /* what Settings' row said, so Settings follows it */
static char ws_pair_code_shown[8];

static bool wifisync_on(void) { return oasis.wifi_sync; }
/* "Nov 21", for when a computer was paired. */
static void ws_day(long long t, char *out, size_t size) {
    static const char *const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    time_t when = (time_t)t;
    struct tm tm;
    if (t <= 0 || !localtime_r(&when, &tm))
        snprintf(out, size, "%s", "");
    else
        snprintf(out, size, "%s %d", T(MONTHS[tm.tm_mon]), tm.tm_mday);
}
/* Settings' words at the row's right (D247). */
static void wifisync_words(char *out, size_t size) {
    WifiSyncState s;
    oasis_wifisync->state(&s);
    char problem[160] = "";
    oasis_wifisync->problem(problem, sizeof(problem));
    if (!wifisync_on())
        snprintf(out, size, "%s", T("Off"));
    else if (s.syncing)
        snprintf(out, size, "%s", T("Syncing"));
    else if (!s.running || problem[0])
        snprintf(out, size, "%s", wifi_joined() ? T("Not running") : T("Waiting for Wi-Fi"));
    else if (s.connected)
        snprintf(out, size, "%s", T("Connected"));
    else
        snprintf(out, size, "%s", T("On"));
    snprintf(ws_settings_words, sizeof(ws_settings_words), "%s", out);
}
static const char *ws_away_words(const WifiSyncComputer *c) {
    return c->connected                            ? T("Connected")
           : c->away == WIFI_SYNC_AWAY_COMPUTER ? T("Disconnected on the computer")
           : c->away == WIFI_SYNC_AWAY_PLAYER   ? T("Disconnected here")
                                                : NULL;
}
/* The card at the page's top: what the service is doing. */
static int wifisync_card(const WifiSyncState *s, int y) {
    char problem[160] = "", title[160], line1[200] = "", line2[200] = "", name[96];
    oasis_wifisync->problem(problem, sizeof(problem));
    oasis_wifisync->name(name, sizeof(name));
    bool lit = s->running && !problem[0] && (s->syncing || s->connected);
    uint32_t line1_color = muted;
    if (problem[0] || !s->running) {
        snprintf(title, sizeof(title), "%s", T("Not running"));
        snprintf(line1, sizeof(line1), "%s", problem[0] ? problem : s->error[0] ? s->error : T("Starting"));
        line1_color = problem[0] || s->error[0] ? danger : muted;
    } else if (s->syncing) {
        snprintf(title, sizeof(title), T("Syncing with %s"), s->computer);
        int done = s->progress.written + s->progress.replaced;
        char got[32], of[32];
        card_size_words(s->progress.bytes, got, sizeof(got));
        if (s->progress.plan_files > 0) {
            card_size_words(s->progress.plan_bytes, of, sizeof(of));
            say(line1, sizeof(line1), T("%d of %d tracks · %s of %s"), done < s->progress.plan_files ? done : s->progress.plan_files,
                     s->progress.plan_files, got, of);
        } else if (s->progress.plan_files == 0)
            snprintf(line1, sizeof(line1), "%s", T("Nothing to copy"));
        else
            say(line1, sizeof(line1), T("%d tracks so far"), done);
        line1_color = accent;
        /* The folder being written, from inside the music folder, its parts as Oasis shows an artist and an album:
         * "Music/Massive Attack/Mezzanine" says "Massive Attack · Mezzanine". */
        const char *at = strchr(s->progress.now, '/');
        const char *from = at && at[1] ? at + 1 : s->progress.now;
        size_t o = 0;
        for (const char *p = from; *p && o + 4 < sizeof(line2); p++) {
            if (*p == '/') {
                memcpy(line2 + o, " \xc2\xb7 ", 4);
                o += 4;
            } else
                line2[o++] = *p;
        }
        line2[o] = 0;
    } else if (s->connected) {
        snprintf(title, sizeof(title), T("Connected to %s"), s->computer);
        snprintf(line1, sizeof(line1), "%s", T("It reads the card, and copies when it syncs."));
    } else {
        snprintf(title, sizeof(title), "%s", T("Waiting for a computer"));
        snprintf(line1, sizeof(line1), T("Computers on this network see %s."), name);
        if (s->address[0])
            snprintf(line2, sizeof(line2), "%s", s->address);
    }
    lv_obj_t *card = box(body, 0, y, (432 - WD), 10, surface);
    card_shape(card);
    lv_obj_set_clickable(card, false);
    lv_obj_t *mark = box(card, 20, 22, 56, 56, lit ? accent : raised);
    lv_obj_set_style_radius(mark, 16, 0);
    icon_at(mark, IC_LINK, 12, 12, lit ? on_accent : accent);
    lv_font_t *title_f = fitting(title, bold, caption, 320 - WD);
    lv_obj_t *t = label(card, title, 92, 26, (320 - WD), title_f, ink);
    lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
    lv_obj_set_height(t, LV_SIZE_CONTENT);
    lv_obj_update_layout(t);
    int cy = 26 + lv_obj_get_height(t) + 8;
    lv_obj_t *l = label(card, line1, 92, cy, (320 - WD), small, line1_color);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_height(l, LV_SIZE_CONTENT);
    lv_obj_update_layout(l);
    cy += lv_obj_get_height(l) + 6;
    if (line2[0]) {
        lv_obj_t *l2 = label(card, line2, 92, cy, (320 - WD), small, s->syncing ? muted : accent);
        lv_label_set_long_mode(l2, LV_LABEL_LONG_WRAP); /* a long folder on two lines, never cut */
        lv_obj_set_height(l2, LV_SIZE_CONTENT);
        lv_obj_update_layout(l2);
        cy += lv_obj_get_height(l2) + 6;
    }
    cy = cy + 16 > 100 ? cy + 16 : 100;
    lv_obj_set_height(card, cy);
    return y + cy + 16;
}
static void wifisync_page(void) {
    WifiSyncState s;
    oasis_wifisync->state(&s);
    ws_shown = s;
    Group g = group(body, 0);
    grow(&g, IC_LINK, T("Wi-Fi sync"), NULL, END_SWITCH, wifisync_on(), NULL, A_SERVICE_PAGE, WS_SWITCH);
    int y = group_end(&g);
    if (!wifi_joined()) {
        char wifi_text[96];
        wifi_words(wifi_text, sizeof(wifi_text));
        g = group(body, y);
        grow(&g, IC_WIFI, T("Wi-Fi"), wifi_text, END_CHEVRON, false, NULL, A_WIFI_PAGE, 0);
        y = note(T("This needs a Wi-Fi network joined."), group_end(&g)) + 8;
    } else if (wifisync_on()) {
        y = wifisync_card(&s, y);
    }
    ws_list_count = oasis_wifisync->computers(ws_list_shown, WIFI_SYNC_COMPUTERS);
    if (wifisync_on() && s.running && ws_list_count && !s.syncing) {
        lv_obj_t *now = button(body, s.want[0] ? T("Asked: waiting for a computer") : T("Sync now"), 0, y, (432 - WD), 56,
                               A_SERVICE_PAGE, WS_NOW);
        if (s.want[0])
            lv_obj_add_state(now, LV_STATE_DISABLED);
        y += 72;
    }
    section(body, T("COMPUTERS"), y);
    g = group(body, y + 28);
    for (int i = 0; i < ws_list_count; i++) {
        char paired[48], day[24];
        ws_day(ws_list_shown[i].paired, day, sizeof(day));
        snprintf(paired, sizeof(paired), T("Paired %s"), day);
        const char *sub = ws_away_words(&ws_list_shown[i]);
        grow(&g, IC_LINK, ws_list_shown[i].name, sub ? sub : paired, END_CHEVRON, false, NULL, A_SERVICE_PAGE, WS_COMPUTER + i);
    }
    if (!ws_list_count)
        grow(&g, NO_ICON, T("No computers yet"), NULL, END_NONE, false, NULL, 0, 0);
    y = group_end(&g);
    note(T("Oasis Core on a Mac or a PC on the same network syncs this player's card as it does a card in a reader. "
           "Pair once, from the player's page in its Devices. Music here plays on: the computer waits while it plays. "
           "Wi-Fi rests with the screen dark, as ever, unless a sync is under way or the player is charging."),
         y);
}
/* A paired computer: how it stands, and Disconnect or Reconnect, and Forget. */
static void wifisync_computer_page(void) {
    WifiSyncState s;
    oasis_wifisync->state(&s);
    ws_shown = s;
    ws_list_count = oasis_wifisync->computers(ws_list_shown, WIFI_SYNC_COMPUTERS);
    const WifiSyncComputer *c = NULL;
    for (int i = 0; i < ws_list_count && !c; i++)
        if (!strcmp(ws_list_shown[i].id, ws_target_id))
            c = &ws_list_shown[i];
    if (!c) {
        note(T("This computer is no longer paired."), 0);
        return;
    }
    LibDetail lines[2];
    const char *away = ws_away_words(c);
    snprintf(lines[0].name, sizeof(lines[0].name), "%s", T("Status"));
    snprintf(lines[0].value, sizeof(lines[0].value), "%s", away ? away : T("Not connected"));
    snprintf(lines[1].name, sizeof(lines[1].name), "%s", T("Paired"));
    ws_day(c->paired, lines[1].value, sizeof(lines[1].value));
    int y = detail_card(lines, 2, 0) + 16;
    bool held = c->away != WIFI_SYNC_HERE;
    button(body, held ? T("Reconnect") : T("Disconnect"), 0, y, (432 - WD), 56, A_SERVICE_PAGE, held ? WS_RECONNECT : WS_DISCONNECT);
    lv_obj_t *forget = button(body, T("Forget this computer"), 0, y + 72, (432 - WD), 56, A_SERVICE_PAGE, WS_FORGET);
    lv_obj_set_style_text_color(lv_obj_get_child(forget, 0), lv_color_hex(danger), 0);
    note(T("Disconnected, it doesn't sync this player until Reconnect, here or on the computer. Forgotten, it pairs "
           "again with a new code."),
         y + 144);
}
/* The sheet: a computer asks to pair. Its heading is the computer's name, "Asks to pair" under it (modal_ui). */
static const char *wifisync_pair_heading(void) { return ws_shown.pair_computer[0] ? ws_shown.pair_computer : T("A computer"); }
static int wifisync_pair_height(void) { return 326; }
static void wifisync_pair_sheet(void) {
    lv_obj_t *words = label(sheet, T("Check that the computer shows the same six digits."), 24, 100, (416 - SW), small, muted);
    int e = wrapped(words); /* a second line, at any width: the code and the choices below it, the sheet taller */
    if (e > sheet_grow)
        sheet_grow = e;
    char code[16];
    const char *c = ws_shown.pair_code;
    snprintf(code, sizeof(code), "%.3s %.3s", c, strlen(c) > 3 ? c + 3 : "");
    label(sheet, code, 24, 132 + e, (416 - SW), title_font, accent);
    menu_item(T("Pair"), IC_CHECK, 196 + e, A_SERVICE_PAGE, WS_PAIR_YES);
    menu_item(T("Don't pair"), IC_CLOSE, 254 + e, A_SERVICE_PAGE, WS_PAIR_NO);
}
static void wifisync_action(int v) {
    switch (v) {
    case WS_OPEN:
        navigate(WIFI_SYNC_PAGE, 0);
        break;
    case WS_SWITCH:
        if (!wifisync_on() && !wifi_joined()) {
            tell(T("Join a Wi-Fi network first"));
            break;
        }
        oasis.wifi_sync = !oasis.wifi_sync;
        pending = true;
        break;
    case WS_NOW:
        tell(oasis_wifisync->sync_now() ? T("A computer syncs it when it next looks") : T("The request couldn't be written to the card"));
        pending = true;
        break;
    case WS_PAIR_YES:
    case WS_PAIR_NO:
        oasis_wifisync->pair_answer(v == WS_PAIR_YES);
        if (modal == WIFI_SYNC_PAIR)
            modal = NONE;
        pending = true;
        break;
    case WS_DISCONNECT:
        oasis_wifisync->disconnect(ws_target_id);
        pending = true;
        break;
    case WS_RECONNECT:
        oasis_wifisync->reconnect(ws_target_id);
        pending = true;
        break;
    case WS_FORGET:
        oasis_wifisync->forget(ws_target_id);
        tell(T("Forgotten"));
        action(A_BACK, 0);
        break;
    default:
        if (v >= WS_COMPUTER && v - WS_COMPUTER < ws_list_count) {
            snprintf(ws_target_id, sizeof(ws_target_id), "%s", ws_list_shown[v - WS_COMPUTER].id);
            snprintf(ws_target_name, sizeof(ws_target_name), "%s", ws_list_shown[v - WS_COMPUTER].name);
            navigate(WIFI_SYNC_COMPUTER, 0);
        }
        break;
    }
}
/* Once a frame: a pairing asked for brings its sheet over whatever is showing, and takes it away once answered or
 * gone; the pages and Settings follow what they show. */
static void wifisync_poll(void) {
    if (!oasis_wifisync)
        return;
    WifiSyncState s;
    oasis_wifisync->state(&s);
    if (s.pairing && (modal != WIFI_SYNC_PAIR || strcmp(ws_pair_code_shown, s.pair_code))) {
        ws_shown = s;
        snprintf(ws_pair_code_shown, sizeof(ws_pair_code_shown), "%s", s.pair_code);
        modal = WIFI_SYNC_PAIR;
        pending = true;
    } else if (!s.pairing && modal == WIFI_SYNC_PAIR) {
        modal = NONE;
        ws_pair_code_shown[0] = 0;
        pending = true;
    }
    if ((route.page == WIFI_SYNC_PAGE || route.page == WIFI_SYNC_COMPUTER) && s.serial != ws_shown.serial) {
        ws_shown = s;
        pending = true;
    }
    if (route.page == SETTINGS && s.serial != ws_shown.serial) {
        char words[64], was[64];
        snprintf(was, sizeof(was), "%s", ws_settings_words);
        wifisync_words(words, sizeof(words));
        snprintf(ws_settings_words, sizeof(ws_settings_words), "%s", was);
        ws_shown = s;
        if (strcmp(words, was))
            pending = true;
    }
}
