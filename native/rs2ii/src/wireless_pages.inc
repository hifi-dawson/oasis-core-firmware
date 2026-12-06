/* The radios' pages (R1 port, November 2026): Wi-Fi now, Bluetooth and the rest
 * after it. Part of ui.c, included there, so the pages are built from its own
 * rows and cards; what they read and drive is wireless.h. None of this shows
 * where oasis_wifi is NULL: the RS2 II, a guest session, the plain demo. */

static OasisWifi wifi_shown;                 /* what the page was last built from */
static OasisWifiNet wifi_nets[OASIS_WIFI_NETS]; /* the list as drawn: a row's v is its place */
static int wifi_net_count;
static char wifi_target[OASIS_SSID_MAX];     /* the network a password or the details page is for */
static uint32_t wifi_scanned_at;
#define WIFI_RESCAN_MS 20000 /* the page looks again this often while it is open, as SonixOS's does */

static int wifi_icon(int bars) {
    return bars >= 3 ? IC_WIFI : bars == 2 ? IC_WIFI_2 : bars == 1 ? IC_WIFI_1 : IC_WIFI_0;
}
/* Settings' line under Wi-Fi. */
static void wifi_words(char *out, size_t size) {
    OasisWifi w;
    oasis_wifi->get(&w);
    if (w.busy)
        snprintf(out, size, "%s", w.on ? T("Turning on") : T("Turning off"));
    else if (!w.on)
        snprintf(out, size, "%s", T("Off"));
    else if (w.state == WIFI_CONNECTED)
        snprintf(out, size, "%s", w.ssid);
    else if (w.state == WIFI_CONNECTING)
        snprintf(out, size, T("Joining %s"), w.ssid);
    else
        snprintf(out, size, "%s", T("Not connected"));
}
static void wifi_page(void) {
    OasisWifi w;
    oasis_wifi->get(&w);
    wifi_shown = w;
    Group g = group(body, 0);
    grow(&g, IC_WIFI, T("Wi-Fi"), w.busy ? (w.on ? T("Turning on") : T("Turning off")) : NULL, END_SWITCH, w.on, NULL,
         A_WIFI_SWITCH, 0);
    int y = group_end(&g);
    wifi_net_count = 0;
    if (!w.on || w.busy) {
        note(T("Wi-Fi joins a network for AirPlay, Wi-Fi transfer and the clock. It goes off by itself while the "
               "screen is dark and nothing is using it, to save the battery."),
             y);
        return;
    }
    wifi_net_count = oasis_wifi->networks(wifi_nets, OASIS_WIFI_NETS);
    int current = -1;
    for (int i = 0; i < wifi_net_count; i++)
        if (wifi_nets[i].current)
            current = i;
    if (current >= 0) {
        g = group(body, y);
        grow(&g, wifi_icon(wifi_nets[current].bars), wifi_nets[current].ssid,
             w.state == WIFI_CONNECTED ? T("Connected") : T("Joining"), END_CHEVRON, false, NULL, A_WIFI_NET, current);
        y = group_end(&g);
    }
    section(body, T("NETWORKS"), y);
    g = group(body, y + 28);
    int shown = 0;
    for (int i = 0; i < wifi_net_count; i++) {
        if (i == current)
            continue;
        const OasisWifiNet *n = &wifi_nets[i];
        lv_obj_t *row = grow(&g, wifi_icon(n->bars), n->ssid, n->saved ? T("Saved") : !n->secured ? T("No password") : NULL,
                             END_NONE, false, NULL, A_WIFI_NET, i);
        if (n->secured) /* a password: the lock where a chevron would be */
            small_icon(row, IC_LOCK, (388 - WD), (lv_obj_get_style_height(row, 0) - 24) / 2, faint);
        shown++;
    }
    if (!shown)
        grow(&g, NO_ICON, w.scanning ? T("Looking for networks") : T("No other networks found"), NULL, END_NONE, false,
             NULL, 0, 0);
    y = group_end(&g);
    lv_obj_t *again = button(body, w.scanning ? T("Looking") : T("Look again"), 0, y, (432 - WD), 56, A_WIFI_SCAN, 0);
    if (w.scanning)
        lv_obj_add_state(again, LV_STATE_DISABLED);
}
/* The network joined: what it gave this player, and leaving or forgetting it. */
static void wifi_network_page(void) {
    OasisWifi w;
    oasis_wifi->get(&w);
    wifi_shown = w;
    bool here = w.state >= WIFI_CONNECTING && !strcmp(w.ssid, wifi_target);
    static const char *const STRENGTH[] = {"Weak", "Fair", "Good", "Strong"};
    /* Facts, not controls: the card About uses for the player's details. */
    LibDetail lines[4];
    int n = 0;
    snprintf(lines[n].name, sizeof(lines[n].name), "%s", T("Status"));
    snprintf(lines[n++].value, sizeof(lines[0].value), "%s",
             !here ? T("Not connected") : w.state == WIFI_CONNECTED ? T("Connected") : T("Joining"));
    if (here && w.state == WIFI_CONNECTED) {
        snprintf(lines[n].name, sizeof(lines[n].name), "%s", T("Signal"));
        snprintf(lines[n++].value, sizeof(lines[0].value), "%s", T(STRENGTH[w.bars < 0 ? 0 : w.bars > 3 ? 3 : w.bars]));
        snprintf(lines[n].name, sizeof(lines[n].name), "%s", T("IP address"));
        snprintf(lines[n++].value, sizeof(lines[0].value), "%s", w.ip[0] ? w.ip : T("None yet"));
    }
    if (w.mac[0]) {
        snprintf(lines[n].name, sizeof(lines[n].name), "%s", T("Wi-Fi address"));
        snprintf(lines[n++].value, sizeof(lines[0].value), "%s", w.mac);
    }
    int y = detail_card(lines, n, 0) + 16;
    if (here) {
        button(body, T("Leave this network"), 0, y, (432 - WD), 56, A_WIFI_LEAVE, 0);
        y += 72;
    }
    lv_obj_t *forget = button(body, T("Forget this network"), 0, y, (432 - WD), 56, A_WIFI_FORGET, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(forget, 0), lv_color_hex(danger), 0); /* cannot be undone */
    note(T("Forgotten, it asks for its password again next time."), y + 72);
}
/* Typing a network's password: the playlist naming page, its keyboard and all (D40). */
static void wifi_ask_password(const char *ssid) {
    snprintf(naming_wifi, sizeof(naming_wifi), "%s", ssid);
    naming_shown = false; /* the password as dots again, each time it is asked for (D221) */
    naming_item = (Item){ITEM_TRACK, -1};
    naming_rename = -1;
    naming_sound = -1;
    naming_unsplit = false;
    naming_text[0] = 0;
    naming_shift = false;
    navigate(NAME_PLAYLIST, 0);
}
static void wifi_action(int a, int v) {
    OasisWifi w;
    oasis_wifi->get(&w);
    switch (a) {
    case A_WIFI_PAGE:
        navigate(WIFI_PAGE, 0);
        if (w.on && !w.busy) {
            oasis_wifi->scan();
            wifi_scanned_at = lv_tick_get();
        }
        break;
    case A_WIFI_SWITCH:
        if (w.busy) /* the radio is still coming up or going down */
            break;
        oasis_wifi->set_on(!w.on);
        wifi_scanned_at = 0; /* a scan as soon as it is up */
        pending = true;
        break;
    case A_WIFI_SCAN:
        oasis_wifi->scan();
        wifi_scanned_at = lv_tick_get();
        pending = true;
        break;
    case A_WIFI_NET: {
        if (v < 0 || v >= wifi_net_count)
            break;
        const OasisWifiNet *n = &wifi_nets[v];
        snprintf(wifi_target, sizeof(wifi_target), "%s", n->ssid);
        if (n->current)
            navigate(WIFI_NETWORK, 0);
        else if (n->secured && !n->saved)
            wifi_ask_password(n->ssid);
        else {
            oasis_wifi->join(n->ssid, NULL);
            pending = true;
        }
        break;
    }
    case A_WIFI_LEAVE:
        oasis_wifi->leave();
        action(A_BACK, 0);
        break;
    case A_WIFI_FORGET:
        oasis_wifi->forget(wifi_target);
        if (route.page == WIFI_NETWORK)
            action(A_BACK, 0);
        break;
    case A_WIFI_JOIN: /* the password page's button and the keyboard's Done */
        if (!naming_text[0]) {
            tell(T("Type the password first"));
            break;
        }
        oasis_wifi->join(naming_wifi, naming_text);
        memset(naming_text, 0, sizeof(naming_text)); /* not kept once it has gone to the radio */
        naming_wifi[0] = 0;
        action(A_BACK, 0);
        break;
    }
}
/* Once a frame: a page showing the radio follows it, and what came of a join is said once. */
static void wifi_poll(void) {
    if (!oasis_wifi)
        return;
    OasisWifi w;
    oasis_wifi->get(&w);
    bool showing = route.page == WIFI_PAGE || route.page == WIFI_NETWORK || route.page == SETTINGS;
    if (showing && (w.on != wifi_shown.on || w.busy != wifi_shown.busy || w.scanning != wifi_shown.scanning ||
                    w.state != wifi_shown.state || w.serial != wifi_shown.serial || w.bars != wifi_shown.bars ||
                    strcmp(w.ssid, wifi_shown.ssid) || strcmp(w.ip, wifi_shown.ip))) {
        wifi_shown = w;
        pending = true;
    }
    if (route.page == WIFI_PAGE && w.on && !w.busy && !w.scanning &&
        (!wifi_scanned_at || lv_tick_get() - wifi_scanned_at >= WIFI_RESCAN_MS)) {
        oasis_wifi->scan();
        wifi_scanned_at = lv_tick_get();
    }
    static char said[160];
    char ssid[OASIS_SSID_MAX] = "";
    switch (oasis_wifi->done(ssid, sizeof(ssid))) {
    case WIFI_DONE_JOINED:
        snprintf(said, sizeof(said), T("Joined %s"), ssid);
        tell(said);
        break;
    case WIFI_DONE_WRONG_KEY: /* asked again, on the network's own page for it */
        snprintf(said, sizeof(said), T("Wrong password for %s"), ssid);
        tell(said);
        if (route.page == WIFI_PAGE)
            wifi_ask_password(ssid);
        break;
    case WIFI_DONE_FAILED:
        snprintf(said, sizeof(said), T("Could not join %s"), ssid);
        tell(said);
        break;
    case WIFI_DONE_LEFT:
        snprintf(said, sizeof(said), T("Left %s"), ssid);
        tell(said);
        break;
    case WIFI_DONE_FORGOTTEN:
        snprintf(said, sizeof(said), T("Forgot %s"), ssid);
        tell(said);
        break;
    }
}
