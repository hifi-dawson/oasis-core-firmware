/* Wi-Fi sync's pages (D297): Oasis Core on a Mac or a PC syncs this player's card over the network, as it does a card
 * in a reader. Part of ui.c, included after services_pages.inc; what they read and drive is wireless.h's
 * oasis_wifisync, and the setting wifi_sync, by which the session starts and stops the service.
 *
 *   Settings, Connections   Wi-Fi sync, its state at the row's right
 *   its page                the switch; what it is doing (waiting, connected, syncing and how far); Sync now; the
 *                           computers paired, each with a page of its own: Disconnect or Reconnect, and Forget
 *   Sync details            a sync under way row by row, or what the last one did (D445): over Wi-Fi, by cable or in a
 *                           card reader (D462, last_sync.h). With no Wi-Fi its row is in Settings, under USB transfer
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
/* ---- Sync details (D445) ---- */

static uint32_t ws_details_at; /* when its page was last built: its times and counts move once a second */
/* Where the sync is, in a few words; the steps of Finishing are the player's own. */
static void ws_stage_words(const WifiSyncProgress *p, char *out, size_t size) {
    if (p->stage == WIFI_SYNC_FINISHING)
        snprintf(out, size, T("Finishing, step %d of %d"), p->step + 1, WIFI_SYNC_STEPS);
    else
        snprintf(out, size, "%s",
                 p->stage == WIFI_SYNC_COPYING     ? T("Copying music")
                 : p->stage == WIFI_SYNC_REMOVING  ? T("Taking tracks away")
                 : p->stage == WIFI_SYNC_PLAYLISTS ? T("Writing playlists")
                                                   : T("Getting the card ready"));
}
static const char *ws_step_words(int step) {
    return step == 0 ? T("Taking in plays and favorites") : T("Writing what was played here, for the next sync");
}
/* "45 s", "1 min 05 s", "1 h 02 min". */
static void ws_span(long long s, char *out, size_t size) {
    if (s < 60)
        snprintf(out, size, T("%d s"), (int)(s > 0 ? s : 0));
    else if (s < 3600)
        snprintf(out, size, T("%d min %02d s"), (int)(s / 60), (int)(s % 60));
    else
        snprintf(out, size, T("%d h %02d min"), (int)(s / 3600), (int)(s % 3600 / 60));
}
static void ws_time(long long at, char *out, size_t size) {
    time_t when = (time_t)at;
    struct tm tm;
    if (at > 0 && localtime_r(&when, &tm))
        time_words(tm.tm_hour, tm.tm_min, false, out, size);
    else
        out[0] = 0;
}
/* The folder being written, from inside the music folder, its parts as Oasis shows an artist and an album:
 * "Music/Massive Attack/Mezzanine" says "Massive Attack · Mezzanine". */
static void ws_now_words(const WifiSyncProgress *p, char *out, size_t size) {
    const char *at = strchr(p->now, '/');
    const char *from = at && at[1] ? at + 1 : p->now;
    size_t o = 0;
    for (; *from && o + 4 < size; from++) {
        if (*from == '/') {
            memcpy(out + o, " \xc2\xb7 ", 4);
            o += 4;
        } else
            out[o++] = *from;
    }
    out[o] = 0;
}
/* How far along, 0 to 100: the music's bytes against the computer's plan, else its files; through Finishing, its
 * steps. -1 where nothing says. */
static int ws_percent(const WifiSyncProgress *p) {
    long long done = p->written + p->replaced, of = p->plan_files;
    if (p->stage == WIFI_SYNC_FINISHING)
        done = p->step, of = WIFI_SYNC_STEPS;
    else if (p->plan_bytes > 0)
        done = p->music_bytes, of = p->plan_bytes;
    return of <= 0 ? -1 : done >= of ? 100 : (int)(done * 100 / of);
}
#define WS_ROWS 16
typedef struct {
    LibDetail row[WS_ROWS];
    int n;
} WsRows;
static void ws_row(WsRows *r, const char *name, const char *value) {
    if (r->n == WS_ROWS || !value[0])
        return;
    snprintf(r->row[r->n].name, sizeof(r->row[0].name), "%s", name);
    snprintf(r->row[r->n++].value, sizeof(r->row[0].value), "%s", value);
}
static void ws_count_row(WsRows *r, const char *name, int n, int of) {
    char text[48];
    if (of > 0)
        snprintf(text, sizeof(text), T("%d of %d"), n < of ? n : of, of);
    else
        snprintf(text, sizeof(text), "%d", n);
    ws_row(r, name, text);
}
static void ws_running_rows(const WifiSyncState *s, WsRows *r) {
    const WifiSyncProgress *p = &s->progress;
    char text[200], got[32], of[32];
    bool finishing = p->stage == WIFI_SYNC_FINISHING;
    ws_row(r, "Computer", s->computer);
    ws_row(r, "Syncing", T("The card"));
    ws_stage_words(p, text, sizeof(text));
    ws_row(r, "Stage", text);
    if (finishing)
        ws_row(r, "Now", ws_step_words(p->step));
    else if (p->stage == WIFI_SYNC_COPYING || p->stage == WIFI_SYNC_PLAYLISTS) {
        ws_now_words(p, text, sizeof(text));
        ws_row(r, "Writing", text);
    }
    if (ws_percent(p) >= 0) {
        snprintf(text, sizeof(text), "%d %%", ws_percent(p));
        ws_row(r, "How far", text);
    }
    if (p->checked > 0)
        ws_count_row(r, "Files checked", p->checked, 0);
    ws_count_row(r, "Tracks", p->written + p->replaced, p->plan_files);
    if (p->plan_bytes > 0) {
        card_size_words(p->music_bytes < p->plan_bytes ? p->music_bytes : p->plan_bytes, got, sizeof(got));
        card_size_words(p->plan_bytes, of, sizeof(of));
        snprintf(text, sizeof(text), T("%s of %s"), got, of);
        ws_row(r, "Music", text);
    }
    card_size_words(p->bytes, text, sizeof(text));
    ws_row(r, "Written", text);
    if (p->removed > 0 || p->plan_removing > 0)
        ws_count_row(r, "Taken away", p->removed, p->plan_removing);
    if (p->rate > 0 && p->stage == WIFI_SYNC_COPYING) {
        if (p->rate >= 1000000)
            snprintf(text, sizeof(text), "%lld.%lld MB/s", p->rate / 1000000, p->rate % 1000000 / 100000);
        else
            snprintf(text, sizeof(text), "%lld KB/s", p->rate / 1000);
        ws_row(r, "Speed", text);
        if (p->plan_bytes > p->music_bytes) {
            char left[48];
            ws_span((p->plan_bytes - p->music_bytes) / p->rate, left, sizeof(left));
            snprintf(text, sizeof(text), T("About %s"), left);
            ws_row(r, "Time left", text);
        }
    }
    if (p->started > 0) {
        char at[32], ago[48];
        ws_time(p->started, at, sizeof(at));
        ws_span(p->seconds, ago, sizeof(ago));
        snprintf(text, sizeof(text), T("%s, %s ago"), at, ago);
        ws_row(r, "Started", text);
    }
}
/* "Nov 21, 14:05" */
static void ws_when(long long t, char *out, size_t size) {
    char day[24], at[32];
    ws_day(t, day, sizeof(day));
    ws_time(t, at, sizeof(at));
    snprintf(out, size, "%s%s%s", day, day[0] ? ", " : "", at);
}
/* One that came by cable or in a card reader (D462): what the computer wrote on the card, which has no counts. */
static void ws_other_rows(const LastSyncOther *o, WsRows *r) {
    char text[200];
    ws_row(r, "Computer", o->computer);
    ws_row(r, "How it ended",
           o->state == LAST_SYNC_FINISHED  ? T("Finished")
           : o->state == LAST_SYNC_STOPPED ? T("Stopped on the computer")
                                           : T("Not finished"));
    if (o->ended > 0) {
        ws_when(o->ended, text, sizeof(text));
        ws_row(r, "When", text);
    }
    if (o->how == LAST_SYNC_CABLE || o->how == LAST_SYNC_READER)
        ws_row(r, "How it was synced", o->how == LAST_SYNC_CABLE ? T("Cable") : T("Card reader"));
    ws_row(r, "Synced", T("The card"));
}
static bool ws_other_shown, ws_other_reading; /* what the page was last built with */
static bool ws_other(LastSyncOther *o, bool *reading, bool *unread) {
    *reading = *unread = false;
    return oasis_last_sync && oasis_last_sync(o, reading, unread);
}
static void ws_last_rows(const WifiSyncLast *l, WsRows *r) {
    char text[200], at[32];
    ws_row(r, "Computer", l->computer);
    if (l->outcome == WIFI_SYNC_CUT) { /* the player went off in it: what it had done isn't known, and isn't None */
        ws_row(r, "How it ended", T("Not finished"));
        ws_when(l->ended, text, sizeof(text));
        ws_row(r, "Started", text);
        ws_row(r, "How it was synced", T("Wi-Fi"));
        ws_row(r, "Synced", T("The card"));
        return;
    }
    ws_row(r, "How it ended",
           l->outcome == WIFI_SYNC_STOPPED  ? T("The connection ended first")
           : l->outcome == WIFI_SYNC_BYE    ? T("Disconnected on the computer")
           : l->outcome == WIFI_SYNC_PAUSED ? T("Disconnected here")
                                            : T("Finished"));
    ws_when(l->ended, text, sizeof(text));
    ws_row(r, "When", text);
    ws_span(l->seconds, text, sizeof(text));
    ws_row(r, "Took", text);
    ws_row(r, "How it was synced", T("Wi-Fi"));
    ws_row(r, "Synced", T("The card"));
    if (l->tracks > 0) {
        card_size_words(l->bytes, at, sizeof(at));
        snprintf(text, sizeof(text), "%d, %s", l->tracks, at);
    } else
        snprintf(text, sizeof(text), "%s", T("None"));
    ws_row(r, "Tracks added", text);
    if (l->removed > 0)
        ws_count_row(r, "Tracks taken away", l->removed, 0);
    else
        ws_row(r, "Tracks taken away", T("None"));
    if (l->outcome == WIFI_SYNC_DONE) {
        ws_count_row(r, "Play counts taken in", l->took.plays, 0);
        ws_count_row(r, "Favorites taken in", l->took.favorites, 0);
        if (l->took.places > 0)
            ws_count_row(r, "Places taken in", l->took.places, 0);
    }
}
static void wifisync_details_page(void) {
    static WsRows rows_of; /* 5 KB of words, built and drawn on the interface thread alone */
    WifiSyncState s = {0};
    WifiSyncLast l;
    if (oasis_wifisync)
        oasis_wifisync->state(&s);
    ws_shown = s;
    ws_details_at = lv_tick_get();
    rows_of.n = 0;
    if (s.syncing) {
        int y = own_section("syncdetails/Syncing now", "SYNCING NOW", "Syncing now", 0), percent = ws_percent(&s.progress);
        if (percent >= 0) {
            lv_obj_t *way = box(body, 0, y + 4, (432 - WD), 8, raised);
            lv_obj_set_style_radius(way, 4, 0);
            lv_obj_set_clickable(way, false);
            int w = (432 - WD) * percent / 100;
            if (w >= 8) {
                lv_obj_t *done = box(way, 0, 0, w, 8, accent);
                lv_obj_set_style_radius(done, 4, 0);
                lv_obj_set_clickable(done, false);
            }
            y += 26;
        }
        ws_running_rows(&s, &rows_of);
        detail_card(rows_of.row, rows_of.n, y);
        return;
    }
    int y = own_section("syncdetails/Last sync", "LAST SYNC", "Last sync", 0);
    LastSyncOther o;
    bool unread, other = ws_other(&o, &ws_other_reading, &unread), wifi;
    ws_other_shown = other;
    other = other && !ws_other_reading; /* which one is the last isn't known yet: a few seconds at most */
    wifi = !other && !ws_other_reading && oasis_wifisync && oasis_wifisync->last(&l);
    if (other || wifi) {
        if (other)
            ws_other_rows(&o, &rows_of);
        else
            ws_last_rows(&l, &rows_of);
        y = detail_card(rows_of.row, rows_of.n, y) + 16;
    } else {
        Group g = group(body, y);
        grow(&g, NO_ICON,
             ws_other_reading ? T("Reading the card")
             : unread         ? T("The last sync couldn't be read")
                              : T("No sync yet on this player"),
             NULL, END_NONE, false, NULL, 0, 0);
        y = group_end(&g);
    }
    /* How this one stands stays on the page; what the page is, is behind the i. */
    if ((other || wifi) && unread) /* before the rest: what that record held isn't known */
        note(T("What a computer last wrote on the card couldn't be read, so there may be a newer sync by cable or in a card reader."), y);
    else if (other && o.state == LAST_SYNC_UNFINISHED)
        note(T("This sync was cut off before it ended. Syncing again carries on from there."), y);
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
        if (s->progress.stage == WIFI_SYNC_FINISHING) /* what holds the player now (D445) */
            snprintf(line1, sizeof(line1), "%s", ws_step_words(s->progress.step));
        line1_color = accent;
        if (s->progress.stage != WIFI_SYNC_FINISHING)
            ws_now_words(&s->progress, line2, sizeof(line2));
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
        ROWS_TEXT(T("Sync now"), "");
        find_mark(T("Sync now"), now);
        if (s.want[0])
            lv_obj_add_state(now, LV_STATE_DISABLED);
        y += 72;
    }
    {
        WifiSyncLast l;
        char sub[200] = "";
        if (s.syncing)
            ws_stage_words(&s.progress, sub, sizeof(sub));
        else {
            LastSyncOther o;
            bool reading, unread, other = ws_other(&o, &reading, &unread);
            if (!reading && (other || oasis_wifisync->last(&l))) {
                char day[24];
                const char *who = other ? o.computer : l.computer;
                ws_day(other ? o.ended : l.ended, day, sizeof(day));
                snprintf(sub, sizeof(sub), "%s%s%s", who, who[0] && day[0] ? ", " : "", day);
            }
        }
        g = group(body, y);
        grow(&g, IC_INFO, T("Sync details"), sub[0] ? sub : NULL, END_CHEVRON, false, NULL, A_SERVICE_PAGE, WS_DETAILS); /* D445 */
        y = group_end(&g);
    }
    g = group(body, own_section("wifisync/Computers", "COMPUTERS", "Computers", y));
    for (int i = 0; i < ws_list_count; i++) {
        char paired[48], day[24];
        ws_day(ws_list_shown[i].paired, day, sizeof(day));
        snprintf(paired, sizeof(paired), T("Paired %s"), day);
        const char *sub = ws_away_words(&ws_list_shown[i]);
        grow(&g, IC_LINK, ws_list_shown[i].name, sub ? sub : paired, END_CHEVRON, false, NULL, A_SERVICE_PAGE, WS_COMPUTER + i);
    }
    if (!ws_list_count)
        grow(&g, NO_ICON, T("No computers yet"), NULL, END_NONE, false, NULL, 0, 0);
    group_end(&g);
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
    int y = detail_card(lines, 2, own_section("computer/Computer", "COMPUTER", "Computer", 0)) + 16;
    bool held = c->away != WIFI_SYNC_HERE;
    button(body, held ? T("Reconnect") : T("Disconnect"), 0, y, (432 - WD), 56, A_SERVICE_PAGE, held ? WS_RECONNECT : WS_DISCONNECT);
    lv_obj_t *forget = button(body, T("Forget this computer"), 0, y + 72, (432 - WD), 56, A_SERVICE_PAGE, WS_FORGET);
    lv_obj_set_style_text_color(lv_obj_get_child(forget, 0), lv_color_hex(danger), 0);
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
    case WS_DETAILS:
        navigate(WIFI_SYNC_DETAILS, 0);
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
    if (route.page == WIFI_SYNC_DETAILS) { /* the card's record read meanwhile (D462) */
        LastSyncOther o;
        bool reading, unread, other = ws_other(&o, &reading, &unread);
        if (other != ws_other_shown || reading != ws_other_reading) {
            ws_other_shown = other;
            ws_other_reading = reading;
            pending = true;
        }
    }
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
    /* Its details once a second, its times moving; at once for another stage, a sync begun or one over. */
    if (route.page == WIFI_SYNC_DETAILS &&
        (s.syncing != ws_shown.syncing || s.progress.stage != ws_shown.progress.stage || s.progress.step != ws_shown.progress.step ||
         (s.syncing && lv_tick_get() - ws_details_at >= 1000))) {
        ws_shown = s;
        ws_details_at = lv_tick_get();
        pending = true;
    }
    if (settings_showing() && s.serial != ws_shown.serial) {
        char words[64], was[64];
        snprintf(was, sizeof(was), "%s", ws_settings_words);
        wifisync_words(words, sizeof(words));
        snprintf(ws_settings_words, sizeof(ws_settings_words), "%s", was);
        ws_shown = s;
        if (strcmp(words, was))
            pending = true;
    }
}
