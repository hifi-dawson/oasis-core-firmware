/* A stand-in radio for the offscreen tests (wireless.h): a few networks of its
 * own, joined at once, the same every run so the captures can be compared. It
 * never touches a radio. The demo build has no other, so it also holds the
 * pointer the pages read, NULL until a test sets it. */
#include "wireless.h"
#include "device.h"
#include "wifi_rest.h"
#include "lib.h"
#include <stdio.h>
#include <string.h>

#ifndef OASIS_SONIX
const OasisWifiOps *oasis_wifi;
const OasisBtOps *oasis_bt;
const OasisServicesOps *oasis_services;
const OasisWifiSyncOps *oasis_wifisync;
const OasisSharedOps *oasis_shared;
const OasisOnlineOps *oasis_online;
void oasis_wireless_start(void) {}
void oasis_wireless_park(bool parked) { (void)parked; }
void oasis_bluetooth_rest(const char *when) { (void)when; }
void oasis_wireless_resumed(void) {}
#endif

static const OasisWifiNet NETS[] = {
    {"Home", 3, true, true, false},
    {"Lakeside 5G", 2, true, false, false},
    {"Corner Cafe", 2, false, false, false},
    {"Neighbor's Wi-Fi", 1, true, false, false},
};
#define NET_COUNT ((int)(sizeof(NETS) / sizeof(NETS[0])))
static OasisWifi now;
static bool saved[NET_COUNT];
static int result;
static char result_ssid[OASIS_SSID_MAX];

void oasis_wifi_demo_reset(void) {
    now = (OasisWifi){.on = false, .state = WIFI_OFF, .serial = 1};
    snprintf(now.mac, sizeof(now.mac), "d0:31:10:00:00:01");
    for (int i = 0; i < NET_COUNT; i++)
        saved[i] = NETS[i].saved;
    result = WIFI_DONE_NONE;
}
static void get(OasisWifi *out) { *out = now; }
static int networks(OasisWifiNet *out, int max) {
    if (!now.on)
        return 0;
    int n = 0;
    for (int i = 0; i < NET_COUNT && n < max; i++) {
        out[n] = NETS[i];
        out[n].saved = saved[i];
        out[n].current = now.state >= WIFI_CONNECTING && !strcmp(now.ssid, NETS[i].ssid);
        n++;
    }
    return n;
}
static WifiRest rest; /* as wireless_sonix.c has it (D420) */
static OasisBtReceiver rx;
static void radio_on(bool on) {
    now.on = on;
    now.state = on ? WIFI_ON : WIFI_OFF;
    now.ssid[0] = now.ip[0] = 0;
    now.serial++;
}
static void set_on(bool on) {
    wifi_rest_chosen(&rest, rx.on);
    radio_on(on);
}
static void rest_tick(void) {
    if (!oasis_wifi || !oasis_device()->wifi_rests_receiving)
        return;
    int what = wifi_rest_step(&rest, &(WifiRestNow){.receiving = rx.on, .active = rx.active, .on = now.on});
    if (what != WIFI_REST_LEAVE)
        radio_on(what == WIFI_REST_UP);
}
static void scan(void) { now.serial++; }
static void join(const char *ssid, const char *password) {
    int i = 0;
    while (i < NET_COUNT && strcmp(NETS[i].ssid, ssid))
        i++;
    snprintf(result_ssid, sizeof(result_ssid), "%s", ssid);
    /* A password of "wrong" is refused, for the tests of asking again. */
    if (i == NET_COUNT || (NETS[i].secured && !saved[i] && (!password || !strcmp(password, "wrong")))) {
        result = i < NET_COUNT && NETS[i].secured ? WIFI_DONE_WRONG_KEY : WIFI_DONE_FAILED;
        return;
    }
    saved[i] = true;
    now.state = WIFI_CONNECTED;
    now.bars = NETS[i].bars;
    snprintf(now.ssid, sizeof(now.ssid), "%s", ssid);
    snprintf(now.ip, sizeof(now.ip), "192.168.1.%d", 20 + i);
    now.serial++;
    result = WIFI_DONE_JOINED;
}
static void leave(void) {
    snprintf(result_ssid, sizeof(result_ssid), "%s", now.ssid);
    now.state = WIFI_ON;
    now.ssid[0] = now.ip[0] = 0;
    now.serial++;
    result = WIFI_DONE_LEFT;
}
static void forget(const char *ssid) {
    for (int i = 0; i < NET_COUNT; i++)
        if (!strcmp(NETS[i].ssid, ssid))
            saved[i] = false;
    if (!strcmp(now.ssid, ssid)) {
        now.state = WIFI_ON;
        now.ssid[0] = now.ip[0] = 0;
    }
    snprintf(result_ssid, sizeof(result_ssid), "%s", ssid);
    now.serial++;
    result = WIFI_DONE_FORGOTTEN;
}
static int done(char *ssid, int size) {
    int r = result;
    result = WIFI_DONE_NONE;
    if (r)
        snprintf(ssid, (size_t)size, "%s", result_ssid);
    return r;
}
const OasisWifiOps oasis_wifi_demo = {get, networks, set_on, scan, join, leave, forget, done};

/* Bluetooth's stand-in: two paired, two to be found, connected at once; and a phone, which plays to the player (D376). */
static OasisBtDevice bt_devices[] = {
    {"00:1B:66:00:00:01", "Sennheiser Momentum 4", true, false, false},
    {"00:1B:66:00:00:02", "Car Stereo", true, false, false},
    {"00:1B:66:00:00:05", "AirPods Pro", true, false, false},
    {"00:1B:66:00:00:03", "WH-1000XM5", false, false, false},
    {"00:1B:66:00:00:04", "Kitchen Speaker", false, false, false},
    {"00:1B:66:00:00:06", "Pixel 9 Pro", true, false, true},
    {"00:1B:66:00:00:07", "Galaxy S26", false, false, true},
};
#define BT_DEVICE_COUNT ((int)(sizeof(bt_devices) / sizeof(bt_devices[0])))
static void rx_reset(void);
static bool rx_ready(void);
static OasisBt bt_now;
static int bt_result;
static char bt_result_name[OASIS_BT_NAME];
static const char *const BT_CODECS[] = {"SBC", "AAC", "LDAC"};

bool oasis_bt_demo_visible;
void oasis_bt_demo_reset(void) {
    oasis_bt_demo_visible = false;
    bt_now = (OasisBt){.on = false, .state = BT_OFF, .volume_sync = true, .serial = 1};
    snprintf(bt_now.local_name, sizeof(bt_now.local_name), "HiBy R1");
    bt_devices[0].paired = bt_devices[1].paired = bt_devices[2].paired = bt_devices[5].paired = true;
    bt_devices[3].paired = bt_devices[4].paired = bt_devices[6].paired = false;
    for (int i = 0; i < BT_DEVICE_COUNT; i++)
        bt_devices[i].connected = false;
    bt_result = BT_DONE_NONE;
    rx_reset();
}
static void bt_get(OasisBt *out) { *out = bt_now; }
static int bt_list(OasisBtDevice *out, int max, bool paired) {
    int n = 0;
    for (int i = 0; bt_now.on && i < BT_DEVICE_COUNT && n < max; i++)
        if (bt_devices[i].paired == paired && (paired || bt_now.scanning))
            out[n++] = bt_devices[i];
    return n;
}
static int bt_paired(OasisBtDevice *out, int max) { return bt_list(out, max, true); }
static int bt_found(OasisBtDevice *out, int max) { return bt_list(out, max, false); }
static void bt_set_on(bool on) {
    bt_now.on = on;
    bt_now.state = on ? BT_ON : BT_OFF;
    bt_now.scanning = false;
    if (!on)
        for (int i = 0; i < BT_DEVICE_COUNT; i++)
            bt_devices[i].connected = false;
    bt_now.name[0] = bt_now.codec[0] = 0;
    bt_now.audio = false;
    bt_now.serial++;
}
static void bt_visible_set(bool on) { oasis_bt_demo_visible = on; }
static void bt_scan(bool on) {
    bt_now.scanning = on && bt_now.on;
    bt_now.serial++;
}
static OasisBtDevice *bt_find(const char *mac) {
    for (int i = 0; i < BT_DEVICE_COUNT; i++)
        if (!strcmp(bt_devices[i].mac, mac))
            return &bt_devices[i];
    return NULL;
}
static void bt_link(OasisBtDevice *d) {
    for (int i = 0; i < BT_DEVICE_COUNT; i++)
        bt_devices[i].connected = false;
    d->paired = d->connected = true;
    bt_now.state = BT_CONNECTED;
    bt_now.audio = true;
    bt_now.rate = 44100;
    snprintf(bt_now.name, sizeof(bt_now.name), "%s", d->name);
    snprintf(bt_now.mac, sizeof(bt_now.mac), "%s", d->mac);
    snprintf(bt_now.codec, sizeof(bt_now.codec), "AAC");
    bt_now.serial++;
}
static void bt_told(int result, const char *name) {
    bt_result = result;
    snprintf(bt_result_name, sizeof(bt_result_name), "%s", name);
}
static void rx_from(const char *name);
static void bt_pair(const char *mac) {
    OasisBtDevice *d = bt_find(mac);
    if (d && d->sends) { /* paired, and asked to play here where the receiver can take it */
        bool was = d->paired;
        d->paired = true;
        bt_now.serial++;
        if (rx_ready())
            rx_from(d->name);
        bt_told(rx_ready() || !was ? BT_DONE_OK : BT_DONE_FAILED, d->name);
        return;
    }
    if (d && !strcmp(d->name, "Kitchen Speaker")) /* refuses, for the test of a failure */
        bt_told(BT_DONE_FAILED, d->name);
    else if (d) {
        bt_link(d);
        bt_told(BT_DONE_OK, d->name);
    }
}
static void bt_connect(const char *mac) { bt_pair(mac); }
static void bt_disconnect(const char *mac) {
    OasisBtDevice *d = bt_find(mac);
    if (!d)
        return;
    d->connected = false;
    bt_now.state = BT_ON;
    bt_now.audio = false;
    bt_now.name[0] = bt_now.codec[0] = 0;
    bt_now.serial++;
    bt_told(BT_DONE_OK, d->name);
}
static void bt_forget(const char *mac) {
    OasisBtDevice *d = bt_find(mac);
    if (!d)
        return;
    if (d->connected)
        bt_disconnect(mac);
    d->paired = false;
    bt_now.serial++;
    bt_told(BT_DONE_OK, d->name);
}
static int bt_codecs(char out[][OASIS_BT_CODEC], int max) {
    int n = 0;
    for (; bt_now.state == BT_CONNECTED && n < 3 && n < max; n++)
        snprintf(out[n], OASIS_BT_CODEC, "%s", BT_CODECS[n]);
    return n;
}
static void bt_set_codec(const char *codec) {
    snprintf(bt_now.codec, sizeof(bt_now.codec), "%s", codec);
    bt_now.rate = !strcmp(codec, "LDAC") ? 96000 : 44100;
}
static void bt_set_volume_sync(bool on) { bt_now.volume_sync = on; }
static int bt_done(char *name, int size) {
    int r = bt_result;
    bt_result = BT_DONE_NONE;
    if (r)
        snprintf(name, (size_t)size, "%s", bt_result_name);
    return r;
}
/* The receiver's stand-in: a phone that connects as soon as the page lets it, and plays. */
static int rx_says = BT_RX_READY;
static bool rx_phone = true;
static void rx_reset(void) {
    rest = (WifiRest){0};
    rx = (OasisBtReceiver){0};
    rx_says = BT_RX_READY;
    rx_phone = true;
}
static bool rx_ready(void) { return rx.on && rx.ready == BT_RX_READY; }
void oasis_bt_demo_receiver(int ready, bool phone) {
    rx_says = ready;
    rx_phone = phone;
    if (rx.on)
        rx.ready = ready;
    rx.serial++;
}
void oasis_bt_demo_again(void) {
    rx.serial++;
    bt_now.serial++;
}
/* What the phone says now (D409), as Sonix's receiver gives it: a title and artist only while its frames arrive, so a
 * dropout or a pause blanks them; a phone that has gone is no longer active, and does not come back by itself. */
void oasis_bt_demo_receiver_track(bool active, bool streaming, const char *title, const char *artist) {
    rx.active = active;
    rx.streaming = rx.playing = active && streaming;
    if (!active)
        rx_phone = false;
    snprintf(rx.title, sizeof(rx.title), "%s", title);
    snprintf(rx.artist, sizeof(rx.artist), "%s", artist);
    if (!title[0])
        rx.album[0] = 0;
    rx.serial++;
}
static void rx_receive(bool on) {
    rx = (OasisBtReceiver){.on = on, .ready = on ? rx_says : BT_RX_OFF, .serial = rx.serial + 1};
    rest_tick();
}
static void rx_tick(void) {
    rest_tick();
    if (rx_ready() && rx_phone && !rx.active)
        rx_from("iPhone");
}
static void rx_from(const char *name) {
    rx.active = rx.streaming = rx.playing = true;
    snprintf(rx.sender, sizeof(rx.sender), "%s", name);
    snprintf(rx.codec, sizeof(rx.codec), "AAC");
    rx.rate = 44100;
    rx.bits = 16;
    snprintf(rx.title, sizeof(rx.title), "Teardrop");
    snprintf(rx.artist, sizeof(rx.artist), "Massive Attack");
    snprintf(rx.album, sizeof(rx.album), "Mezzanine");
    rx.serial++;
}
static void rx_get(OasisBtReceiver *out) {
    *out = rx;
    out->wifi_rests = rest.resting;
}
static void rx_command(const char *member) {
    if (!strcmp(member, "Play") || !strcmp(member, "Pause"))
        rx.playing = rx.streaming = !strcmp(member, "Play");
    else if (!strcmp(member, "Next"))
        snprintf(rx.title, sizeof(rx.title), "Inertia Creeps");
    rx.serial++;
}
static int rx_codecs(char out[][OASIS_BT_CODEC], int max) {
    static const char *const OFFERED[] = {"SBC", "AAC"};
    int n = 0;
    for (; rx.active && n < 2 && n < max; n++)
        snprintf(out[n], OASIS_BT_CODEC, "%s", OFFERED[n]);
    return n;
}
static void rx_set_codec(const char *codec) {
    snprintf(rx.codec, sizeof(rx.codec), "%s", codec);
    rx.serial++;
}
static bool rx_key(int key) {
    if (!rx.active)
        return false;
    rx_command(key == 0 ? (rx.playing ? "Pause" : "Play") : key == 1 ? "Next" : "Previous");
    return true;
}
/* AirPods' stand-in: the AirPods Pro, once connected, say this of themselves. */
static OasisAirPods pods = {.name = "AirPods Pro 2", .have_battery = true, .has_noise = true, .has_adaptive = true,
                            .has_press_hold = true, .cycle_known = true, .noise = AIRPODS_CANCELLATION,
                            .cycle = OASIS_AIRPODS_CYCLE_CANCELLATION | OASIS_AIRPODS_CYCLE_TRANSPARENCY,
                            .left = {true, false, 80}, .right = {true, false, 75}, .charging_case = {true, true, 40}};
static bool pods_get(OasisAirPods *out) {
    if (bt_now.state != BT_CONNECTED || strncmp(bt_now.name, "AirPods", 7))
        return false;
    *out = pods;
    return true;
}
static void pods_noise(int mode) {
    pods.noise = mode;
    pods.serial++;
}
static void pods_cycle(int modes) {
    if (__builtin_popcount((unsigned)modes) >= 2) /* the headphones take two or more */
        pods.cycle = modes;
    pods.serial++;
}
/* The services' stand-ins: AirPlay with a phone playing as soon as it is on, the transfer's server up at once. */
static OasisService services[SERVICES];
static unsigned services_accent_rgb;
static int sv_queued, sv_asked_next, sv_asked_prev;
void oasis_services_demo_reset(void) {
    memset(services, 0, sizeof(services));
    services_accent_rgb = 0;
    sv_queued = sv_asked_next = sv_asked_prev = 0;
}
void oasis_services_demo_say(int which, const OasisService *s) {
    int serial = services[which].serial + 1;
    services[which] = *s;
    services[which].serial = serial;
}
static bool sv_get(int which, OasisService *out) {
    if (which < 0 || which >= SERVICES)
        return false;
    *out = services[which];
    snprintf(out->name, sizeof(out->name), "HiBy R1");
    return true;
}
static void sv_set(int which, bool on) {
    OasisService *s = &services[which];
    *s = (OasisService){.on = on, .running = on, .serial = s->serial + 1};
    if (on && which == SERVICE_AIRPLAY) {
        s->connected = s->playing = true;
        snprintf(s->title, sizeof(s->title), "Angel");
        snprintf(s->artist, sizeof(s->artist), "Massive Attack");
        snprintf(s->album, sizeof(s->album), "Mezzanine");
        s->cover = 1;
    }
    if (on && which == SERVICE_TRANSFER) {
        snprintf(s->url, sizeof(s->url), "http://hiby-r1.local");
        snprintf(s->address, sizeof(s->address), "http://192.168.1.20");
    }
}
static void sv_tick(int which) { (void)which; }
static void sv_accent(unsigned rgb) { services_accent_rgb = rgb; }
/* A controller's commands, as the tests hand them over; and its next and previous, counted. */
static OasisRemote sv_queue[8];
void oasis_services_demo_command(const OasisRemote *c) {
    if (sv_queued < 8)
        sv_queue[sv_queued++] = *c;
}
int oasis_services_demo_asked(int key) { return key == 1 ? sv_asked_next : sv_asked_prev; }
static bool sv_command(int which, OasisRemote *out) {
    if (which != SERVICE_DLNA || !services[SERVICE_DLNA].on || !sv_queued)
        return false;
    *out = sv_queue[0];
    memmove(sv_queue, sv_queue + 1, sizeof(sv_queue[0]) * (size_t)--sv_queued);
    if (out->kind == REMOTE_PLAY) {
        services[SERVICE_DLNA].playing = true;
        snprintf(services[SERVICE_DLNA].title, sizeof(services[0].title), "Dissolved Girl");
    }
    return true;
}
static bool sv_key(int which, int key) {
    if (which != SERVICE_DLNA || !services[SERVICE_DLNA].playing)
        return false;
    if (key == 1)
        sv_asked_next++;
    else
        sv_asked_prev++;
    return true;
}
bool oasis_services_demo_cover_late;
int oasis_services_demo_covers;
static const void *sv_cover(int which, int side) {
    if (!services[which].cover || oasis_services_demo_cover_late)
        return NULL;
    oasis_services_demo_covers = 1;
    return lib_demo.cover((int)services[which].cover % 4, side);
}
static void sv_cover_release(void) { oasis_services_demo_covers = 0; }
const OasisServicesOps oasis_services_demo = {sv_get, sv_set, sv_tick, sv_accent, sv_command, sv_key, sv_cover, sv_cover_release};

const OasisBtOps oasis_bt_demo = {bt_get, bt_paired, bt_found, bt_set_on, bt_scan, bt_visible_set, bt_pair, bt_connect,
                                  bt_disconnect, bt_forget, bt_codecs, bt_set_codec, bt_set_volume_sync, bt_done,
                                  rx_receive, rx_tick, rx_get, rx_command, rx_codecs, rx_set_codec, rx_key,
                                  pods_get, pods_noise, pods_cycle};

/* Wi-Fi sync's stand-in (D297): two computers paired, one of them away, a pairing and a sync made to happen by the
 * tests. Nothing is listened on. */
static WifiSyncState ws_now;
static WifiSyncComputer ws_list[4];
static int ws_count, ws_answer = -1;
void oasis_wifisync_demo_reset(void) {
    ws_now = (WifiSyncState){.port = 51843, .serial = 1, .progress = {.plan_files = -1, .plan_removing = -1}};
    snprintf(ws_now.address, sizeof(ws_now.address), "192.168.1.20");
    ws_count = 2;
    ws_list[0] = (WifiSyncComputer){.id = "7d2f0e1a-studio", .name = "Studio Mac", .paired = 1763650000};
    ws_list[1] = (WifiSyncComputer){.id = "3b9c44d0-desk", .name = "DESK-PC", .paired = 1763730000, .away = WIFI_SYNC_AWAY_COMPUTER};
    ws_answer = -1;
}
void oasis_wifisync_demo_running(bool on) {
    ws_now.running = on;
    ws_now.serial++;
}
void oasis_wifisync_demo_pair(const char *computer, int code) {
    ws_now.pairing = computer != NULL;
    snprintf(ws_now.pair_computer, sizeof(ws_now.pair_computer), "%s", computer ? computer : "");
    snprintf(ws_now.pair_code, sizeof(ws_now.pair_code), "%06d", code);
    ws_now.serial++;
}
void oasis_wifisync_demo_sync(const char *computer, int written, int of) {
    ws_now.syncing = of >= 0;
    ws_now.connected = of >= 0;
    snprintf(ws_now.computer, sizeof(ws_now.computer), "%s", computer ? computer : "");
    ws_now.progress = (WifiSyncProgress){.plan_files = of, .plan_bytes = of > 0 ? (long long)of * 31000000 : -1, .written = written,
                                         .bytes = (long long)written * 31000000, .plan_removing = of >= 0 ? 2 : -1};
    snprintf(ws_now.progress.now, sizeof(ws_now.progress.now), "Music/Massive Attack/Mezzanine");
    for (int i = 0; i < ws_count; i++)
        ws_list[i].connected = of >= 0 && !strcmp(ws_list[i].name, ws_now.computer);
    ws_now.serial++;
}
int oasis_wifisync_demo_answered(void) { return ws_answer; }
void oasis_wifisync_demo_progress(const WifiSyncProgress *p) {
    ws_now.progress = *p;
    ws_now.serial++;
}
static WifiSyncLast ws_last_sync;
void oasis_wifisync_demo_last(const WifiSyncLast *l) { ws_last_sync = l ? *l : (WifiSyncLast){0}; }
static bool ws_last(WifiSyncLast *out) {
    *out = ws_last_sync;
    return out->computer[0] != 0;
}
static void ws_state(WifiSyncState *out) { *out = ws_now; }
static int ws_computers(WifiSyncComputer *out, int max) {
    int n = ws_count < max ? ws_count : max;
    memcpy(out, ws_list, sizeof(ws_list[0]) * (size_t)n);
    return n;
}
static void ws_pair_answer(bool yes) {
    if (!ws_now.pairing)
        return;
    ws_answer = yes;
    if (yes && ws_count < 4)
        ws_list[ws_count++] = (WifiSyncComputer){.id = "new", .paired = 1763740000};
    if (yes)
        snprintf(ws_list[ws_count - 1].name, sizeof(ws_list[0].name), "%s", ws_now.pair_computer);
    oasis_wifisync_demo_pair(NULL, 0);
}
static int ws_find(const char *id) {
    for (int i = 0; i < ws_count; i++)
        if (!strcmp(ws_list[i].id, id))
            return i;
    return -1;
}
static void ws_forget(const char *id) {
    int i = ws_find(id);
    if (i >= 0) {
        memmove(&ws_list[i], &ws_list[i + 1], sizeof(ws_list[0]) * (size_t)(ws_count - i - 1));
        ws_count--;
        ws_now.serial++;
    }
}
static void ws_disconnect(const char *id) {
    int i = ws_find(id);
    if (i >= 0) {
        ws_list[i].away = WIFI_SYNC_AWAY_PLAYER;
        ws_list[i].connected = false;
        ws_now.serial++;
    }
}
static void ws_reconnect(const char *id) {
    int i = ws_find(id);
    if (i >= 0) {
        ws_list[i].away = WIFI_SYNC_HERE;
        ws_now.serial++;
    }
}
static bool ws_sync_now(void) {
    snprintf(ws_now.want, sizeof(ws_now.want), "2026-11-21T12:00:00.000Z");
    ws_now.serial++;
    return true;
}
static void ws_problem(char *out, size_t size) { snprintf(out, size, "%s", ""); }
static void ws_name(char *out, size_t size) { snprintf(out, size, "%s", "HiBy R1"); }
const OasisWifiSyncOps oasis_wifisync_demo = {ws_state, ws_computers, ws_pair_answer, ws_forget, ws_disconnect,
                                              ws_reconnect, ws_sync_now, ws_problem, ws_name, ws_last};

/* A shared library's stand-in (D327): a made-up library of 240 artists, two computers on the network, one of them paired,
 * and a made-up card in /tmp for what is picked. Nothing is sent or listened for. */
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#define SD_CARD "/tmp/oasis-picks-demo"
#define SD_ARTISTS 240
static SharedState sd_now;
static SharedLibrary sd_list[4];
static int sd_count, sd_stage, sd_asked;
static char sd_of[SHARED_VIEWS][SHARED_ID];
static int sd_kind[SHARED_VIEWS];
static unsigned sd_next;
static bool sd_collected;
static Picks *sd_picks;
static void sd_write(const char *name, const char *text) {
    char path[160];
    mkdir(SD_CARD, 0755);
    mkdir(SD_CARD "/.oasis-sync", 0755);
    snprintf(path, sizeof(path), SD_CARD "/%s", name);
    FILE *f = fopen(path, "w");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}
void oasis_shared_demo_reset(void) {
    sd_now = (SharedState){.ready = true, .serial = sd_now.serial + 1, .rows = sd_now.rows + 1, .pair_ended = sd_now.pair_ended};
    sd_list[0] = (SharedLibrary){.id = "lib-studio", .name = "Studio Mac", .app = "mac", .edition = "stable", .tracks = 12170, .paired = true,
                                 .here = true, .when = 1764600000};
    sd_list[1] = (SharedLibrary){.id = "lib-desk", .name = "DESK-PC", .app = "windows", .edition = "beta", .tracks = 803, .here = true};
    sd_count = 2;
    sd_asked = 0;
    sd_stage = DEMO_SHARED_OPEN;
    sd_next = 0;
    memset(sd_of, 0, sizeof(sd_of));
    sd_collected = false;
    picks_free(sd_picks);
    sd_picks = NULL;
    unlink(SD_CARD "/.oasis/sync/R1-0123456789-picks.json");
    sd_write(".oasis-sync/card.json",
             "{\"format\":1,\"cardID\":\"C0DE0000-0000-4000-8000-0000000000F1\",\"choices\":{\"everything\":false,\"artists\":[\"Artist 2\"],"
             "\"albums\":[\"Artist 3|Album 7\"],\"genres\":[],\"playlists\":[],\"tracks\":[]},\"options\":{\"playerPicks\":true}}\n");
    sd_write(".oasis-sync/sync.json",
             "{\"library\":{\"id\":\"demo-library\"},\"files\":[{\"track\":\"0A5E0000-0000-4000-8000-000000000073\"}]}\n");
}
static void sd_info(void) {
    SlInfo *i = &sd_now.info;
    *i = (SlInfo){.tracks = 12170, .browse = true, .search = true, .art = true, .pick = sd_stage != DEMO_SHARED_NO_PRO,
                  .estimate = sd_stage != DEMO_SHARED_NO_PRO && sd_stage != DEMO_SHARED_NO_ESTIMATE};
    snprintf(i->name, sizeof(i->name), "Studio Mac");
    snprintf(i->library_id, sizeof(i->library_id), "demo-library");
    if (sd_stage == DEMO_SHARED_NO_PRO) {
        snprintf(i->no_pick, sizeof(i->no_pick), "pro");
        snprintf(i->no_pick_why, sizeof(i->no_pick_why), "Choosing a player's music on the player is part of Oasis Core Player Pro, on Studio Mac.");
    }
}
void oasis_shared_demo_stage(int stage) {
    sd_stage = stage;
    sd_now.phase = stage == DEMO_SHARED_CONNECTING ? SHARED_CONNECTING : stage == DEMO_SHARED_LOST ? SHARED_LOST : SHARED_OPEN;
    sd_now.error = stage == DEMO_SHARED_LOST ? SL_UNREACHABLE : SL_OK;
    snprintf(sd_now.why, sizeof(sd_now.why), "%s", stage == DEMO_SHARED_LOST ? "The computer doesn't answer" : "");
    sd_now.estimate = SHARED_EST_NONE;
    sd_info();
    sd_now.serial++;
    sd_now.rows++;
}
void oasis_shared_demo_pair(int stage, int code) {
    bool was = sd_now.pairing != SHARED_PAIR_NONE;
    sd_now.pairing = stage;
    snprintf(sd_now.pair_name, sizeof(sd_now.pair_name), "DESK-PC");
    snprintf(sd_now.pair_code, sizeof(sd_now.pair_code), "%06d", code);
    if (stage == SHARED_PAIR_NONE && was) {
        sd_now.pair_ended++;
        sd_now.pair_result = SL_OK;
        sd_list[1].paired = true;
    }
    sd_now.serial++;
}
int oasis_shared_demo_asked(void) { return sd_asked; }
static void sd_state(SharedState *out) { *out = sd_now; }
static bool sd_awake(void) { return true; }
static void sd_find(bool on) { sd_now.finding = on; }
static int sd_libraries(SharedLibrary *out, int max) {
    int n = sd_stage == DEMO_SHARED_EMPTY ? 0 : sd_count < max ? sd_count : max;
    memcpy(out, sd_list, sizeof(sd_list[0]) * (size_t)n);
    return n;
}
static void sd_pair_found(const char *id) {
    (void)id;
    oasis_shared_demo_pair(SHARED_PAIR_ASKING, 0);
}
static bool sd_pair_address(const char *text) {
    if (!strchr(text, ':'))
        return false;
    oasis_shared_demo_pair(SHARED_PAIR_ASKING, 0);
    return true;
}
static void sd_pair_cancel(void) {
    if (sd_now.pairing == SHARED_PAIR_NONE)
        return;
    sd_now.pairing = SHARED_PAIR_NONE;
    sd_now.pair_ended++;
    sd_now.pair_result = SL_STOPPED;
    sd_now.serial++;
}
static void sd_forget(const char *id) {
    for (int i = 0; i < sd_count; i++)
        if (!strcmp(sd_list[i].id, id)) {
            memmove(&sd_list[i], &sd_list[i + 1], sizeof(sd_list[0]) * (size_t)(sd_count - i - 1));
            sd_count--;
            sd_now.serial++;
        }
}
static void sd_open(const char *id) {
    snprintf(sd_now.id, sizeof(sd_now.id), "%s", id);
    snprintf(sd_now.name, sizeof(sd_now.name), "%s", "Studio Mac");
    oasis_shared_demo_stage(sd_stage == DEMO_SHARED_LOST ? DEMO_SHARED_OPEN : sd_stage);
}
static void sd_leave(void) {
    sd_now.phase = SHARED_CLOSED;
    sd_now.serial++;
}
static void sd_info_again(void) {}
static unsigned sd_view(int kind, const char *of) {
    for (unsigned i = 0; i < SHARED_VIEWS; i++)
        if (i < sd_next && sd_kind[i] == kind && !strcmp(sd_of[i], of ? of : ""))
            return i + 1;
    unsigned at = sd_next < SHARED_VIEWS ? sd_next++ : SHARED_VIEWS - 1;
    sd_kind[at] = kind;
    snprintf(sd_of[at], sizeof(sd_of[at]), "%s", of ? of : "");
    return at + 1;
}
static int sd_total(unsigned view, char *title, size_t title_size, char *why, size_t why_size) {
    if (title && title_size)
        snprintf(title, title_size, "%s", "");
    if (why && why_size)
        snprintf(why, why_size, "%s", "");
    if (!view || view > SHARED_VIEWS)
        return -1;
    switch (sd_kind[view - 1]) {
    case SHARED_HOME: return 6;
    case SHARED_ARTISTS: return SD_ARTISTS;
    case SHARED_ALBUMS: return 2 * SD_ARTISTS;
    case SHARED_GENRES: return 9;
    case SHARED_PLAYLISTS: return 3;
    case SHARED_ARTIST: return 2;
    case SHARED_GENRE: return 40;
    case SHARED_ALBUM: case SHARED_PLAYLIST: return 10;
    case SHARED_BOOK: return 24;
    case SHARED_SHOW: return 60;
    case SHARED_SEARCH:
        if (strcmp(sd_of[view - 1], "fails"))
            return strcmp(sd_of[view - 1], "nothing") ? 8 : 0;
        if (why && why_size)
            snprintf(why, why_size, "%s", "The library is being read");
        return -2;
    default: return 4;
    }
}
static bool sd_row(unsigned view, int index, SharedRow *r) {
    int total = sd_total(view, NULL, 0, NULL, 0);
    if (index < 0 || index >= total || sd_stage == DEMO_SHARED_WAITING)
        return false;
    static const char *const PLACES[] = {"albums", "artists", "genres", "playlists", "books", "podcasts"};
    const char *of = sd_of[view - 1], *number = strrchr(of, ' ');
    int kind = sd_kind[view - 1], n = number ? atoi(number) : 0;
    *r = (SharedRow){.count = -1, .duration = -1};
    if (kind == SHARED_SEARCH) /* two artists, two albums, a playlist, three tracks */
        kind = index < 2 ? SHARED_ARTISTS : index < 4 ? SHARED_ALBUMS : index == 4 ? SHARED_PLAYLISTS : SHARED_ALBUM;
    int at = kind == SHARED_ARTIST ? 2 * n + index : index;
    switch (kind) {
    case SHARED_HOME:
        r->type = ROW_PLACE;
        snprintf(r->id, sizeof(r->id), "%s", PLACES[index]);
        break;
    case SHARED_ARTISTS:
        r->type = ROW_ARTIST;
        r->count = 2;
        snprintf(r->id, sizeof(r->id), "Artist %d", index);
        snprintf(r->title, sizeof(r->title), "%.60s", r->id);
        snprintf(r->subtitle, sizeof(r->subtitle), "2 albums");
        break;
    case SHARED_ALBUMS: case SHARED_ARTIST: case SHARED_GENRE:
        r->type = ROW_ALBUM;
        r->count = 10;
        snprintf(r->id, sizeof(r->id), "Artist %d|Album %d", at / 2, at);
        snprintf(r->title, sizeof(r->title), at % 5 == 4 ? "Album %d, the one whose name is much longer than its row" : "Album %d", at);
        snprintf(r->subtitle, sizeof(r->subtitle), "Artist %d", at / 2);
        break;
    case SHARED_GENRES:
        r->type = ROW_GENRE;
        r->count = 40;
        snprintf(r->id, sizeof(r->id), "Genre %d", index);
        snprintf(r->title, sizeof(r->title), "%.60s", r->id);
        break;
    case SHARED_PLAYLISTS:
        r->type = ROW_PLAYLIST;
        r->count = 10;
        snprintf(r->id, sizeof(r->id), "B0A70000-0000-4000-8000-%012X", 0xA1 + index);
        snprintf(r->title, sizeof(r->title), "Playlist %d", index);
        break;
    case SHARED_BOOKS: case SHARED_PODCASTS:
        r->type = kind == SHARED_BOOKS ? ROW_BOOK : ROW_SHOW;
        r->count = kind == SHARED_BOOKS ? 24 : 60;
        snprintf(r->id, sizeof(r->id), "%s %d", kind == SHARED_BOOKS ? "Book" : "Show", index);
        snprintf(r->title, sizeof(r->title), "%.60s", r->id);
        break;
    default:
        r->type = ROW_TRACK;
        r->duration = 241 + index;
        snprintf(r->id, sizeof(r->id), "0A5E0000-0000-4000-8000-%012X", n * 16 + index);
        snprintf(r->title, sizeof(r->title), "Track %d", index + 1);
        snprintf(r->subtitle, sizeof(r->subtitle), "Artist %d \xe2\x80\x94 Album %d", n / 2, n);
    }
    return true;
}
static void sd_again(unsigned view) { (void)view; }
static void sd_collect(int kind, const char *of, int max) {
    (void)kind, (void)of, (void)max;
    sd_collected = true;
    sd_now.serial++;
}
static bool sd_collect_take(char **ids, int *count, char *why, size_t size) {
    if (!sd_collected)
        return false;
    sd_collected = false;
    snprintf(why, size, "%s", "");
    *count = 24;
    *ids = malloc(24 * 37);
    for (int i = 0; *ids && i < 24; i++)
        snprintf(*ids + i * 37, 37, "0A5E0000-0000-4000-8000-%012X", 0xB00 + i);
    return true;
}
static void sd_estimate(const char *card, const char *changes, size_t n) {
    (void)card, (void)changes, (void)n;
    int added = 0, removed = 0;
    if (sd_picks)
        picks_changes(sd_picks, &added, &removed);
    bool over = sd_stage == DEMO_SHARED_SHORT;
    sd_now.estimate = SHARED_EST_GOT;
    sd_now.room = (SlEstimate){.tracks = 20 + 10 * added, .copy = 10 * added, .remove = 10 * removed, .bytes = 310000000LL * added, .free = 64000000000LL,
                               .room = 63000000000LL, .fits = !over, .short_by = over ? 4200000000LL : 0};
    sd_now.serial++;
}
static void sd_estimate_clear(void) { sd_now.estimate = SHARED_EST_NONE; }
static void sd_picks_want(const char *library) {
    if (!sd_picks)
        sd_picks = picks_open(SD_CARD, "R1-0123456789", library);
}
static Picks *sd_picks_get(void) { return sd_picks; }
static void sd_picks_drop(void) {
    picks_free(sd_picks);
    sd_picks = NULL;
}
static int sd_send(void) {
    if (!sd_picks || !picks_write(sd_picks, 1764687845000LL + sd_asked))
        return SHARED_SEND_FAILED;
    sd_asked++;
    return SHARED_SEND_ASKED;
}
const OasisSharedOps oasis_shared_demo = {sd_state, sd_awake, sd_find, sd_libraries, sd_pair_found, sd_pair_address, sd_pair_cancel,
                                          sd_forget, sd_open, sd_leave, sd_info_again, sd_view, sd_total, sd_row, sd_again, sd_collect,
                                          sd_collect_take, sd_estimate, sd_estimate_clear, sd_picks_want, sd_picks_get, sd_picks_drop, sd_send};

/* The player's own update over Wi-Fi (D336): a stand-in that says what a test tells it to, and counts what was asked. */
static OasisOnline od_now;
static int od_how, od_asked[3];
void oasis_online_demo_reset(void) {
    memset(&od_now, 0, sizeof(od_now));
    od_how = ONLINE_AUTO_DOWNLOAD;
    memset(od_asked, 0, sizeof(od_asked));
}
void oasis_online_demo_set(const OasisOnline *o) {
    od_now = *o;
    od_now.serial++;
}
int oasis_online_demo_asked(int what) { return what >= 0 && what < 3 ? od_asked[what] : 0; }
static void od_get(OasisOnline *out) { *out = od_now; }
static bool od_check(void) {
    od_asked[0]++;
    od_now.state = ONLINE_CHECKING;
    od_now.running = true;
    od_now.serial++;
    return true;
}
static bool od_download(void) {
    od_asked[1]++;
    od_now.state = ONLINE_DOWNLOADING;
    od_now.running = true;
    od_now.got = 0;
    od_now.serial++;
    return true;
}
static void od_stop(void) { od_asked[2]++; }
static void od_set_auto(int how) { od_how = how; }
static int od_auto(void) { return od_how; }
const OasisOnlineOps oasis_online_demo = {od_get, od_check, od_download, od_stop, od_set_auto, od_auto};
