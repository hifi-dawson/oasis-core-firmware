/* Bluetooth's pages (R1 port, November 2026): headphones and speakers. Part of
 * ui.c, included after wireless_pages.inc; what they read and drive is
 * wireless.h's oasis_bt. The list page looks for devices, and lets other
 * devices find this one, only while it is open, as SonixOS's does. */

static OasisBt bt_shown;
static OasisBtDevice bt_paired_list[OASIS_BT_DEVICES], bt_found_list[OASIS_BT_DEVICES];
static int bt_paired_count, bt_found_count;
static char bt_target_mac[OASIS_BT_MAC], bt_target_name[OASIS_BT_NAME]; /* the device page's */
static bool bt_looking;                                                   /* the page asked for a scan */
enum { BT_ASKED_NONE, BT_ASKED_PAIR, BT_ASKED_CONNECT, BT_ASKED_DISCONNECT, BT_ASKED_FORGET };
static int bt_asked;
static char bt_codec_list[OASIS_BT_CODECS][OASIS_BT_CODEC];
static int bt_codec_count;

/* Settings' line under Bluetooth. */
static void bt_words(char *out, size_t size) {
    OasisBt b;
    oasis_bt->get(&b);
    if (b.busy)
        snprintf(out, size, "%s", b.on ? T("Turning on") : T("Turning off"));
    else if (!b.on)
        snprintf(out, size, "%s", T("Off"));
    else if (b.state == BT_CONNECTED)
        snprintf(out, size, T("Connected to %s"), b.name);
    else
        snprintf(out, size, "%s", T("Not connected"));
}
static void bt_rate_words(const OasisBt *b, char *out, size_t size) {
    if (!b->codec[0])
        snprintf(out, size, "%s", T("Not known yet"));
    else if (!b->rate)
        snprintf(out, size, "%s", b->codec);
    else if (b->rate % 1000)
        snprintf(out, size, "%s · %.1f kHz", b->codec, b->rate / 1000.0);
    else
        snprintf(out, size, "%s · %u kHz", b->codec, b->rate / 1000);
}
static void bt_page(void) {
    OasisBt b;
    oasis_bt->get(&b);
    bt_shown = b;
    Group g = group(body, 0);
    grow(&g, IC_BLUETOOTH, T("Bluetooth"),
         b.busy ? (b.on ? T("Turning on, a few seconds the first time") : T("Turning off")) : NULL, END_SWITCH, b.on, NULL,
         A_BT_SWITCH, 0);
    int y = group_end(&g);
    bt_paired_count = bt_found_count = 0;
    if (!b.on || b.busy) {
        note(T("Bluetooth sends the music to headphones and speakers. It goes off by itself while the screen is dark "
               "and nothing is connected, to save the battery."),
             y);
        return;
    }
    bt_paired_count = oasis_bt->paired(bt_paired_list, OASIS_BT_DEVICES);
    bt_found_count = oasis_bt->found(bt_found_list, OASIS_BT_DEVICES);
    section(body, T("MY DEVICES"), y);
    g = group(body, y + 28);
    for (int i = 0; i < bt_paired_count; i++)
        grow(&g, IC_BLUETOOTH, bt_paired_list[i].name, bt_paired_list[i].connected ? T("Connected") : T("Not connected"),
             END_CHEVRON, false, NULL, A_BT_PAIRED, i);
    if (!bt_paired_count)
        grow(&g, NO_ICON, T("No devices yet"), NULL, END_NONE, false, NULL, 0, 0);
    y = group_end(&g);
    section(body, T("OTHER DEVICES"), y);
    g = group(body, y + 28);
    for (int i = 0; i < bt_found_count; i++)
        grow(&g, IC_BLUETOOTH, bt_found_list[i].name, NULL, END_NONE, false, NULL, A_BT_FOUND, i);
    if (!bt_found_count)
        grow(&g, NO_ICON, b.scanning ? T("Looking for devices") : T("No other devices found"), NULL, END_NONE, false,
             NULL, 0, 0);
    y = group_end(&g);
    lv_obj_t *again = button(body, b.scanning ? T("Looking") : T("Look again"), 0, y, (432 - WD), 56, A_BT_SCAN, 0);
    if (b.scanning)
        lv_obj_add_state(again, LV_STATE_DISABLED);
    y += 72;
    if (!oasis_device()->bt_output_only) { /* D278 */
        g = group(body, y);
        grow(&g, IC_VOLUME, T("Shared volume"), T("The headphones' buttons and this player's move one level"),
             END_SWITCH, b.volume_sync, NULL, A_BT_SYNC, 0);
        grow(&g, IC_WAVE, T("Receive from a phone"), T("This player as headphones for a phone or computer"), END_CHEVRON,
             false, NULL, A_BT_RECEIVER, 0);
        y = group_end(&g);
    }
    char visible[160];
    snprintf(visible, sizeof(visible), T("While this page is open, other devices can find this player as %s."),
             b.local_name);
    note(visible, y);
}
/* AirPods, connected (airpods.h): each part's battery, the noise control, and what holding a stem
 * moves between. On the device's own page, under its codec. */
static OasisAirPods pods_shown;
static const int NOISE_MODES[] = {AIRPODS_OFF, AIRPODS_CANCELLATION, AIRPODS_TRANSPARENCY, AIRPODS_ADAPTIVE};
static const char *const NOISE_NAMES[] = {"Off", "Noise cancellation", "Transparency", "Adaptive"};
static const int CYCLE_BITS[] = {OASIS_AIRPODS_CYCLE_CANCELLATION, OASIS_AIRPODS_CYCLE_TRANSPARENCY, OASIS_AIRPODS_CYCLE_ADAPTIVE};
static void pods_level(char *out, size_t size, const OasisAirPodsLevel *l) {
    if (l->charging)
        snprintf(out, size, T("%d%%, charging"), l->percent);
    else
        snprintf(out, size, "%d%%", l->percent);
}
static int airpods_part(const OasisAirPods *p, int y) {
    pods_shown = *p;
    section(body, p->name[0] ? p->name : "AirPods", y);
    LibDetail lines[4];
    int n = 0;
    const struct {
        const char *name;
        const OasisAirPodsLevel *l;
    } POD_PARTS[] = {{"Left", &p->left}, {"Right", &p->right}, {"Headphones", &p->single}, {"Case", &p->charging_case}};
    for (int i = 0; i < 4; i++)
        if (POD_PARTS[i].l->known) {
            snprintf(lines[n].name, sizeof(lines[n].name), "%s", T(POD_PARTS[i].name));
            pods_level(lines[n].value, sizeof(lines[n].value), POD_PARTS[i].l);
            n++;
        }
    if (!n) {
        snprintf(lines[n].name, sizeof(lines[n].name), "%s", T("Battery"));
        snprintf(lines[n++].value, sizeof(lines[0].value), "%s", T("Not known yet"));
    }
    y = detail_card(lines, n, y + 28) + 16;
    if (p->has_noise) {
        section(body, T("NOISE CONTROL"), y);
        Group g = group(body, y + 28);
        for (int i = 0; i < 4; i++)
            if (NOISE_MODES[i] != AIRPODS_ADAPTIVE || p->has_adaptive)
                grow(&g, NO_ICON, T(NOISE_NAMES[i]), NULL, p->noise == NOISE_MODES[i] ? END_CHECK : END_NONE, false, NULL,
                     A_AIRPODS_NOISE, NOISE_MODES[i]);
        y = group_end(&g);
    }
    if (p->has_press_hold) {
        section(body, T("PRESS AND HOLD"), y);
        Group g = group(body, y + 28);
        for (int i = 0; i < 3; i++)
            if (CYCLE_BITS[i] != OASIS_AIRPODS_CYCLE_ADAPTIVE || p->has_adaptive)
                grow(&g, NO_ICON, T(NOISE_NAMES[i + 1]), NULL, p->cycle & CYCLE_BITS[i] ? END_CHECK : END_NONE, false,
                     NULL, A_AIRPODS_CYCLE, CYCLE_BITS[i]);
        y = note(T("Holding a stem moves between the modes checked, two or more."), group_end(&g)) + 8;
    }
    return y;
}
/* Whether the device page's is a phone or a computer, on a player that can take what one sends. */
static bool bt_target_sends(void) {
    OasisBtDevice paired[OASIS_BT_DEVICES];
    int n = oasis_device()->bt_output_only ? 0 : oasis_bt->paired(paired, OASIS_BT_DEVICES);
    for (int i = 0; i < n; i++)
        if (!strcmp(paired[i].mac, bt_target_mac))
            return paired[i].sends;
    return false;
}
/* A paired device: connected or not, the codec of the link and a choice of it, connecting and forgetting. */
static void bt_device_page(void) {
    OasisBt b;
    oasis_bt->get(&b);
    bt_shown = b;
    bool here = b.state == BT_CONNECTED && !strcmp(b.mac, bt_target_mac);
    LibDetail lines[2];
    int n = 0;
    snprintf(lines[n].name, sizeof(lines[n].name), "%s", T("Status"));
    snprintf(lines[n++].value, sizeof(lines[0].value), "%s",
             here ? (b.audio ? T("Connected, playing here") : T("Connected")) : T("Not connected"));
    if (here) {
        snprintf(lines[n].name, sizeof(lines[n].name), "%s", T("Codec"));
        bt_rate_words(&b, lines[n++].value, sizeof(lines[0].value));
    }
    int y = detail_card(lines, n, 0) + 16;
    OasisAirPods pods; /* AirPods' batteries and modes first: more use than the codec */
    if (here && oasis_bt->airpods(&pods))
        y = airpods_part(&pods, y);
    bt_codec_count = here ? oasis_bt->codecs(bt_codec_list, OASIS_BT_CODECS) : 0;
    if (bt_codec_count > 1) { /* a choice for this link only: the next one starts from the best again */
        section(body, T("CODEC"), y);
        Group g = group(body, y + 28);
        for (int i = 0; i < bt_codec_count; i++)
            grow(&g, NO_ICON, bt_codec_list[i], NULL, strcmp(bt_codec_list[i], b.codec) ? END_NONE : END_CHECK, false, NULL,
                 A_BT_CODEC, i);
        y = note(T("For this connection. The next one starts from the best both ends have."), group_end(&g)) + 8;
    }
    /* A phone plays to this player; a Connect from here, as headphones get, can only fail (D376). */
    bool sends = bt_target_sends();
    if (sends) {
        y = note(T("A phone or computer plays to this player: open Receive from a phone, then choose this player on it."), y) + 8;
        button(body, T("Receive from a phone"), 0, y, (432 - WD), 56, A_BT_RECEIVER, 0);
        y += here ? 72 : 0;
    }
    if (!sends || here)
        button(body, here ? T("Disconnect") : T("Connect"), 0, y, (432 - WD), 56, here ? A_BT_DISCONNECT : A_BT_CONNECT, 0);
    lv_obj_t *forget = button(body, T("Forget this device"), 0, y + 72, (432 - WD), 56, A_BT_FORGET, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(forget, 0), lv_color_hex(danger), 0); /* cannot be undone */
}
/* The receiver (btreceiver.h): this player as headphones for a phone or a computer, while the page
 * is open. Leaving it ends the stream, as SonixOS's does. Until the player can take a stream it says it is getting
 * ready, is not found by other devices, and asks nobody to choose it (D375). */
typedef struct { /* what the page shows: drawn again when any of it changes, and for nothing else */
    OasisBtReceiver r;
    bool on; /* Bluetooth itself */
    char local_name[OASIS_BT_NAME];
    char codecs[OASIS_BT_CODECS][OASIS_BT_CODEC];
    int codec_count;
    OasisBtDevice phones[OASIS_BT_DEVICES]; /* paired phones and computers, to ask one to play here */
    int phone_count;
} RxLook;
static RxLook rx_shown;
static unsigned rx_drawn; /* how often it was drawn, for the test */
static void rx_look(RxLook *l) {
    memset(l, 0, sizeof(*l));
    OasisBt b;
    oasis_bt->get(&b);
    l->on = b.on;
    snprintf(l->local_name, sizeof(l->local_name), "%s", b.local_name);
    oasis_bt->receiver(&l->r);
    if (l->r.active)
        l->codec_count = oasis_bt->receiver_codecs(l->codecs, OASIS_BT_CODECS);
    else if (b.on && l->r.ready == BT_RX_READY && !l->r.sender[0]) {
        OasisBtDevice paired[OASIS_BT_DEVICES];
        int n = oasis_bt->paired(paired, OASIS_BT_DEVICES);
        for (int i = 0; i < n; i++)
            if (paired[i].sends)
                l->phones[l->phone_count++] = paired[i];
    }
}
static bool rx_same(const RxLook *a, const RxLook *b) {
    const OasisBtReceiver *p = &a->r, *q = &b->r;
    if (a->on != b->on || strcmp(a->local_name, b->local_name) || a->codec_count != b->codec_count ||
        a->phone_count != b->phone_count || p->ready != q->ready || p->active != q->active || p->streaming != q->streaming ||
        p->playing != q->playing || p->rate != q->rate || p->wifi_rests != q->wifi_rests || strcmp(p->sender, q->sender) || strcmp(p->codec, q->codec) ||
        strcmp(p->error, q->error) || strcmp(p->title, q->title) || strcmp(p->artist, q->artist) || strcmp(p->album, q->album))
        return false;
    for (int i = 0; i < a->codec_count; i++)
        if (strcmp(a->codecs[i], b->codecs[i]))
            return false;
    for (int i = 0; i < a->phone_count; i++)
        if (strcmp(a->phones[i].mac, b->phones[i].mac) || strcmp(a->phones[i].name, b->phones[i].name) ||
            a->phones[i].connected != b->phones[i].connected)
            return false;
    return true;
}
static bool bt_receiving; /* the page let phones connect */
static bool bt_visible;   /* other devices were told they can find this player (D369) */
static void bt_receiver_page(void) {
    rx_look(&rx_shown);
    rx_drawn++;
    const OasisBtReceiver r = rx_shown.r;
    bool ready = rx_shown.on && r.ready == BT_RX_READY, failed = rx_shown.on && r.ready == BT_RX_FAILED;
    lv_obj_t *card = box(body, 0, 0, (432 - WD), 10, surface);
    card_shape(card);
    lv_obj_set_clickable(card, false);
    lv_obj_t *mark = box(card, 20, 22, 56, 56, r.streaming ? accent : raised);
    lv_obj_set_style_radius(mark, 16, 0);
    icon_at(mark, IC_WAVE, 12, 12, r.streaming ? on_accent : accent);
    const char *title = r.active || r.sender[0] ? r.sender
                        : ready                 ? T("Waiting for a phone or computer")
                        : failed                ? T("Receiving did not start")
                        : rx_shown.on           ? T("Getting ready")
                                                : T("Bluetooth is off");
    /* A size down where it has no room, and on two lines where that is not enough (D184), at any width: waiting was cut at 480. */
    lv_font_t *title_f = fitting_any(title, bold, caption, 320 - WD);
    bool title_two = fitting_any(title, caption, NULL, 320 - WD) == NULL;
    lv_obj_t *title_l = label(card, title, 92, title_two ? 18 : 26 + (lv_font_get_line_height(bold) - lv_font_get_line_height(title_f)) / 2,
                              (320 - WD), title_f, ink);
    int y = 64, title_lines = 2;
    if (title_two && WD > 120) { /* a third line at the M1 Plus's 320 (D201) */
        lv_point_t size;
        lv_text_get_size(&size, title, caption, 0, 0, 320 - WD, LV_TEXT_FLAG_NONE);
        if (size.y > 2 * lv_font_get_line_height(caption))
            title_lines = 3;
    }
    if (title_two) {
        lv_obj_set_height(title_l, title_lines * lv_font_get_line_height(caption));
        y = 18 + title_lines * lv_font_get_line_height(caption) + 8;
    }
    char words[200];
    if (r.error[0]) {
        lv_obj_t *l = label(card, r.error, 92, y, (320 - WD), small, danger);
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_height(l, LV_SIZE_CONTENT);
        y += 48;
    } else if (!r.active) {
        if (r.sender[0])
            snprintf(words, sizeof(words), "%s", T("Connecting"));
        else if (ready)
            snprintf(words, sizeof(words), T("On the phone, choose %s in its Bluetooth settings."), rx_shown.local_name);
        else if (failed)
            snprintf(words, sizeof(words), "%s", T("Switch Bluetooth off and on, then open this page again."));
        else if (rx_shown.on)
            snprintf(words, sizeof(words), "%s", T("A few seconds. Phones can find this player once it is ready."));
        else
            snprintf(words, sizeof(words), "%s", T("Switch it on to receive from a phone."));
        lv_obj_t *l = label(card, words, 92, y, (320 - WD), small, muted);
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_height(l, LV_SIZE_CONTENT);
        lv_obj_update_layout(l);
        y += lv_obj_get_height(l) + 20;
    } else {
        OasisBt as = {.rate = r.rate};
        snprintf(as.codec, sizeof(as.codec), "%s", r.codec);
        bt_rate_words(&as, words, sizeof(words));
        label(card, words, 92, y, (320 - WD), small, accent);
        y += 36;
        if (r.title[0]) {
            label(card, r.title, 20, y, (392 - WD), bold, ink);
            y += 34;
            if (r.artist[0] || r.album[0]) {
                snprintf(words, sizeof(words), "%s%s%s", r.artist, r.artist[0] && r.album[0] ? " · " : "", r.album);
                label(card, words, 20, y, (392 - WD), small, muted);
                y += 30;
            }
        } else {
            label(card, r.streaming ? T("Playing") : T("Paused on the phone"), 20, y, (392 - WD), small, muted);
            y += 30;
        }
        /* The phone's own controls, which is where the music is. Play in the card's middle, 52 across, and the others as far
         * from it either side, closer on Pocket's card (D421): Next alone came in with a narrower screen, and at 360 was
         * drawn between the other two. */
        int middle = (432 - WD) / 2 - 26, apart = WD > 160 ? 68 : 86;
        header_button(card, T("Previous"), IC_PREV, middle - apart, y + 4, A_BT_RX_PREV, 0, true);
        header_button(card, r.playing ? T("Pause") : T("Play"), r.playing ? IC_PAUSE : IC_PLAY, middle, y + 4, A_BT_RX_PLAY, 0, true);
        header_button(card, T("Next"), IC_NEXT, middle + apart, y + 4, A_BT_RX_NEXT, 0, true);
        y += 72;
    }
    lv_obj_set_height(card, y);
    y += 16;
    if (r.wifi_rests) /* D420 */
        y = note(T("Wi-Fi is off while a phone plays here, as it can make the sound break up. It comes back when you leave this page."), y) + 8;
    if (rx_shown.phone_count) { /* one that knows this player, asked to play here: its own Connect can find nothing to do */
        section(body, T("MY PHONES AND COMPUTERS"), y);
        Group g = group(body, y + 28);
        for (int i = 0; i < rx_shown.phone_count; i++)
            grow(&g, IC_BLUETOOTH, rx_shown.phones[i].name, T("Tap to connect it"), END_NONE, false, NULL, A_BT_CONNECT, i);
        y = group_end(&g);
    }
    if (rx_shown.codec_count > 1) {
        section(body, T("CODEC"), y);
        Group g = group(body, y + 28);
        for (int i = 0; i < rx_shown.codec_count; i++)
            grow(&g, NO_ICON, rx_shown.codecs[i], NULL, strcmp(rx_shown.codecs[i], r.codec) ? END_NONE : END_CHECK, false, NULL,
                 A_BT_RX_CODEC, i);
        y = group_end(&g);
    }
    note(T("The music plays out of this player's own DAC, and its buttons control the phone. Leaving this page ends it."), y);
}
/* Play, next and previous while receiving are the phone's, from the buttons, the Fn slider or the screen. */
static bool bt_route_key(int a) {
    return oasis_bt && oasis_bt->receiver_key(a == A_TOGGLE_PLAY ? 0 : a == A_NEXT ? 1 : 2);
}
static void bt_ask(int what, const char *mac, const char *name) {
    bt_asked = what;
    /* Often the device page's own target already: a copy onto itself is undefined, and emptied it. */
    if (mac != bt_target_mac)
        snprintf(bt_target_mac, sizeof(bt_target_mac), "%s", mac);
    if (name != bt_target_name)
        snprintf(bt_target_name, sizeof(bt_target_name), "%s", name);
}
static void bt_action(int a, int v) {
    OasisBt b;
    oasis_bt->get(&b);
    switch (a) {
    case A_BT_PAGE:
        navigate(BT_PAGE, 0);
        if (b.on && !b.busy) {
            oasis_bt->scan(true);
            bt_looking = true;
        }
        break;
    case A_BT_SWITCH:
        if (b.busy) /* the stack is still coming up or going down */
            break;
        oasis_bt->set_on(!b.on);
        bt_looking = false;
        pending = true;
        break;
    case A_BT_SCAN:
        oasis_bt->scan(true);
        bt_looking = true;
        pending = true;
        break;
    case A_BT_PAIRED:
        if (v < 0 || v >= bt_paired_count)
            break;
        snprintf(bt_target_mac, sizeof(bt_target_mac), "%s", bt_paired_list[v].mac);
        snprintf(bt_target_name, sizeof(bt_target_name), "%s", bt_paired_list[v].name);
        navigate(BT_DEVICE, 0);
        break;
    case A_BT_FOUND:
        if (v < 0 || v >= bt_found_count)
            break;
        bt_ask(BT_ASKED_PAIR, bt_found_list[v].mac, bt_found_list[v].name);
        oasis_bt->pair(bt_target_mac);
        tell(T("Pairing"));
        break;
    case A_BT_CONNECT: /* the device page's, or a phone of the receiver's page (v) */
        if (route.page == BT_RECEIVER) {
            if (v < 0 || v >= rx_shown.phone_count)
                break;
            bt_ask(BT_ASKED_CONNECT, rx_shown.phones[v].mac, rx_shown.phones[v].name);
        } else
            bt_ask(BT_ASKED_CONNECT, bt_target_mac, bt_target_name);
        oasis_bt->connect(bt_target_mac);
        tell(T("Connecting"));
        break;
    case A_BT_DISCONNECT:
        bt_ask(BT_ASKED_DISCONNECT, bt_target_mac, bt_target_name);
        oasis_bt->disconnect(bt_target_mac);
        break;
    case A_BT_FORGET:
        bt_ask(BT_ASKED_FORGET, bt_target_mac, bt_target_name);
        oasis_bt->forget(bt_target_mac);
        if (route.page == BT_DEVICE)
            action(A_BACK, 0);
        break;
    case A_BT_CODEC:
        if (v >= 0 && v < bt_codec_count)
            oasis_bt->set_codec(bt_codec_list[v]);
        pending = true;
        break;
    case A_BT_SYNC:
        oasis_bt->set_volume_sync(!b.volume_sync);
        pending = true;
        break;
    case A_BT_RECEIVER:
        navigate(BT_RECEIVER, 0);
        oasis_bt->receive(true);
        bt_receiving = true;
        break;
    case A_BT_RX_PLAY:
    case A_BT_RX_NEXT:
    case A_BT_RX_PREV: {
        OasisBtReceiver r;
        oasis_bt->receiver(&r);
        oasis_bt->receiver_command(a == A_BT_RX_NEXT ? "Next" : a == A_BT_RX_PREV ? "Previous" : r.playing ? "Pause" : "Play");
        pending = true;
        break;
    }
    case A_BT_RX_CODEC:
        if (v >= 0 && v < rx_shown.codec_count)
            oasis_bt->receiver_set_codec(rx_shown.codecs[v]);
        pending = true;
        break;
    case A_AIRPODS_NOISE:
        oasis_bt->airpods_noise(v);
        pending = true;
        break;
    case A_AIRPODS_CYCLE: {
        OasisAirPods p;
        if (!oasis_bt->airpods(&p))
            break;
        int cycle = p.cycle ^ v;
        if (__builtin_popcount((unsigned)cycle) < 2) /* the headphones insist on two or more */
            tell(T("Holding a stem needs two modes or more"));
        else
            oasis_bt->airpods_cycle(cycle);
        pending = true;
        break;
    }
    }
}
/* Once a frame: the pages follow the radio, leaving the list page stops the looking, and what came
 * of a pairing or a connection is said once. */
static void bt_poll(void) {
    if (!oasis_bt)
        return;
    OasisBt b;
    oasis_bt->get(&b);
    if (bt_looking && route.page != BT_PAGE) { /* left the page: no more looking */
        oasis_bt->scan(false);
        bt_looking = false;
    }
    if (bt_receiving && route.page != BT_RECEIVER) { /* left the receiver: the stream ends, as SonixOS's does */
        oasis_bt->receive(false);
        bt_receiving = false;
    }
    /* Found by other devices while either page is open, and on no other, as SonixOS has it: one answer, here, where
     * looking and receiving each gave their own, and leaving the Bluetooth page for the receiver's took back what the
     * receiver had just asked for (D369). On the receiver's only once it can take a stream (D375): a phone that pairs
     * before finds nothing here to play to. */
    RxLook look;
    if (route.page == BT_RECEIVER) {
        oasis_bt->receive_tick(); /* a phone that has connected meanwhile starts playing here */
        rx_look(&look);
        if (!rx_same(&look, &rx_shown)) {
            rx_shown = look;
            pending = true;
        }
    }
    bool visible = b.on && (route.page == BT_PAGE || (route.page == BT_RECEIVER && look.r.ready == BT_RX_READY));
    if (visible != bt_visible) {
        oasis_bt->visible(visible);
        bt_visible = visible;
    }
    if (route.page == BT_DEVICE) { /* AirPods report as they like: a battery, a mode changed on the stem */
        OasisAirPods p;
        bool have = oasis_bt->airpods(&p);
        if (have != (pods_shown.serial != 0 || pods_shown.name[0]) || (have && p.serial != pods_shown.serial)) {
            pods_shown = have ? p : (OasisAirPods){0};
            pending = true;
        }
    }
    bool showing = route.page == BT_PAGE || route.page == BT_DEVICE || route.page == SETTINGS;
    if (showing && (b.on != bt_shown.on || b.busy != bt_shown.busy || b.scanning != bt_shown.scanning ||
                    b.state != bt_shown.state || b.serial != bt_shown.serial || b.audio != bt_shown.audio ||
                    b.rate != bt_shown.rate || b.volume_sync != bt_shown.volume_sync || strcmp(b.codec, bt_shown.codec) ||
                    strcmp(b.name, bt_shown.name))) {
        bt_shown = b;
        pending = true;
    }
    if (route.page == BT_PAGE && b.on && !b.busy && !bt_looking) { /* came up while the page was open */
        oasis_bt->scan(true);
        bt_looking = true;
    }
    static char said[160];
    char name[OASIS_BT_NAME] = "";
    int done = oasis_bt->done(name, sizeof(name));
    if (!done)
        return;
    const char *who = name[0] ? name : bt_target_name;
    if (done == BT_DONE_OK)
        snprintf(said, sizeof(said),
                 bt_asked == BT_ASKED_DISCONNECT                    ? T("Disconnected from %s")
                 : bt_asked == BT_ASKED_FORGET                      ? T("Forgot %s")
                 : bt_asked == BT_ASKED_PAIR && bt_target_sends()   ? T("Paired with %s") /* it plays to this player (D376) */
                                                                    : T("Connected to %s"),
                 who);
    else
        snprintf(said, sizeof(said), bt_asked == BT_ASKED_PAIR ? T("Could not pair with %s") : T("Could not connect to %s"),
                 who);
    tell(said);
    bt_asked = BT_ASKED_NONE;
}
