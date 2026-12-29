/* The player's radios through Sonix's own code (wireless.h): src/system/net/wifi.c,
 * compiled in unchanged, the way SonixOS drives the R1's radio. Sonix build only. */
#ifdef OASIS_SONIX
#include "wireless.h"
#include "update_online_sonix.h"
#include "bt_radio.h"
#include "wifi_rest.h"
#include "wifi_sync.h"
#include "fds.h"
#include "device.h"
#include "phone_cover.h"
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>
#include "src/system/bluetooth/airpods.h"
#include "src/system/bluetooth/bluetooth.h"
#include "src/system/bluetooth/btlog.h"
#include "src/system/bluetooth/btplayer.h"
#include "src/system/bluetooth/btreceiver.h"
#include "src/system/device/sysinfo.h"
#include "src/system/net/wifi.h"
#include "src/system/net/wifitransfer.h"
#include "src/system/remote/airplay.h"
#include "src/system/remote/dlna.h"
#include "src/system/audio/alsa-controls.h"
#include "src/system/audio/audio.h"
#include "src/system/audio/usbaudio.h"
#include "src/system/playback/device_state.h"
#include "src/gui/shell/gui.h"

const OasisWifiOps *oasis_wifi;
const OasisBtOps *oasis_bt;

static void get(OasisWifi *out) {
    wifi_status_t s;
    wifi_get_status(&s);
    *out = (OasisWifi){.on = wifi_get_enabled(), .busy = wifi_busy(), .scanning = wifi_scan_running(),
                       .state = s.state == WIFI_STATE_CONNECTED    ? WIFI_CONNECTED
                                : s.state == WIFI_STATE_CONNECTING ? WIFI_CONNECTING
                                : s.state == WIFI_STATE_ON         ? WIFI_ON
                                                                   : WIFI_OFF,
                       .bars = s.bars, .serial = wifi_networks_serial()};
    snprintf(out->ssid, sizeof(out->ssid), "%s", s.ssid);
    snprintf(out->ip, sizeof(out->ip), "%s", s.ip);
    snprintf(out->mac, sizeof(out->mac), "%s", s.mac);
}
static int networks(OasisWifiNet *out, int max) {
    wifi_network_t found[WIFI_MAX_NETWORKS];
    int n = wifi_get_networks(found, max < WIFI_MAX_NETWORKS ? max : WIFI_MAX_NETWORKS);
    for (int i = 0; i < n; i++) {
        snprintf(out[i].ssid, sizeof(out[i].ssid), "%s", found[i].ssid);
        out[i].bars = found[i].bars;
        out[i].secured = found[i].secured;
        out[i].saved = found[i].saved;
        out[i].current = found[i].current;
    }
    return n;
}
/* The chip powered again before Wi-Fi's bring-up (D332). On the R1 and the R3 Pro II one rfkill switch powers the
 * combined Wi-Fi and Bluetooth chip, and Bluetooth's rest (D296) blocks it whenever Bluetooth is off; while it is
 * blocked bcm_wlbt_power refuses to power Wi-Fi, so wifi_on.sh's wlbt-wifi up fails and wlan0 never appears. Every
 * path that brings Wi-Fi up comes through here first: the user's switch, and standby's own on the way back. */
static void wifi_radio_wake(void) {
    const char *why = NULL;
    int r = bt_radio_wake(&bt_radio_places, &why);
    if (r == BT_RADIO_ON)
        puts("OASIS_WIRELESS the radio's switch unblocked for Wi-Fi");
    else if (r == BT_RADIO_FAILED)
        printf("OASIS_WIRELESS the radio's switch left blocked for Wi-Fi: %s\n", why);
}
static bool receiving;     /* the receiver's page is open (bt_receive) */
static WifiRest wifi_rest; /* Wi-Fi down while a phone plays here (D420) */
/* Each switch on starts daemons that outlive Oasis: nothing of its files goes with them (D160). */
static void set_on(bool on) {
    wifi_rest_chosen(&wifi_rest, receiving);
    fds_kept_from_children();
    if (on)
        wifi_radio_wake();
    wifi_set_enabled(on);
}
static void scan(void) { wifi_scan_start(); }
static void join(const char *ssid, const char *password) { wifi_connect(ssid, password); }
static void leave(void) { wifi_disconnect(); }
static void forget(const char *ssid) { wifi_forget(ssid); }
static int done(char *ssid, int size) {
    wifi_op_t op = wifi_take_op_result(ssid, size);
    if (op != WIFI_OP_OK && op != WIFI_OP_FAILED)
        return WIFI_DONE_NONE;
    wifi_opkind_t kind = wifi_last_op_kind();
    if (op == WIFI_OP_OK)
        return kind == WIFI_OPKIND_DISCONNECT ? WIFI_DONE_LEFT : kind == WIFI_OPKIND_FORGET ? WIFI_DONE_FORGOTTEN : WIFI_DONE_JOINED;
    return kind == WIFI_OPKIND_CONNECT && wifi_last_failure() == WIFI_FAIL_WRONG_KEY ? WIFI_DONE_WRONG_KEY : WIFI_DONE_FAILED;
}
static const OasisWifiOps sonix_wifi = {get, networks, set_on, scan, join, leave, forget, done};

/* Bluetooth through bluetooth.h, which brings up and takes down bluez, bluealsa and the pairing
 * agent itself, and moves the music to the headphones and back by itself, unless a USB-C DAC is in (usbaudio.h). */
static void bt_get(OasisBt *out) {
    bt_device_t d;
    bool connected = bluetooth_connected_device(&d);
    char codecs[BT_MAX_CODECS][BT_CODEC_MAX], selected[BT_CODEC_MAX] = "";
    if (connected)
        bluetooth_get_codecs(codecs, BT_MAX_CODECS, selected, sizeof(selected));
    *out = (OasisBt){.on = bluetooth_get_enabled(), .busy = bluetooth_busy(), .scanning = bluetooth_scan_running(),
                     .state = connected ? BT_CONNECTED : bluetooth_get_state() == BT_STATE_OFF ? BT_OFF : BT_ON,
                     .rate = bluetooth_sink_rate(), .audio = bluetooth_audio_active() && !usbaudio_active(), /* D487 */
                     .volume_sync = bluetooth_volume_sync(), .serial = bluetooth_devices_serial()};
    if (connected) {
        snprintf(out->name, sizeof(out->name), "%s", d.name[0] ? d.name : d.mac);
        snprintf(out->mac, sizeof(out->mac), "%s", d.mac);
        snprintf(out->codec, sizeof(out->codec), "%s", selected);
    }
    snprintf(out->local_name, sizeof(out->local_name), "%s", bluetooth_local_name());
}
static int bt_list(OasisBtDevice *out, int max, bool paired) {
    bt_device_t found[BT_MAX_DEVICES];
    int n = paired ? bluetooth_get_paired(found, max < BT_MAX_DEVICES ? max : BT_MAX_DEVICES)
                   : bluetooth_get_found(found, max < BT_MAX_DEVICES ? max : BT_MAX_DEVICES);
    for (int i = 0; i < n; i++) {
        snprintf(out[i].mac, sizeof(out[i].mac), "%s", found[i].mac);
        snprintf(out[i].name, sizeof(out[i].name), "%s", found[i].name[0] ? found[i].name : found[i].mac);
        out[i].paired = found[i].paired;
        out[i].connected = found[i].connected;
#ifdef BLUETOOTH_HAS_RECEIVER_STATE /* the fork's bt-receiver-ready; without it, as on the F28, none is told apart */
        out[i].sends = found[i].sends;
#else
        out[i].sends = false;
#endif
    }
    return n;
}
static int bt_paired(OasisBtDevice *out, int max) { return bt_list(out, max, true); }
static int bt_found(OasisBtDevice *out, int max) { return bt_list(out, max, false); }
static void bt_set_on(bool on) {
    fds_kept_from_children(); /* D160 */
    bluetooth_set_enabled(on);
}
static void bt_scan(bool on) {
    if (on)
        bluetooth_scan_start();
    else
        bluetooth_scan_stop();
}
static int bt_codecs(char out[][OASIS_BT_CODEC], int max) {
    char codecs[BT_MAX_CODECS][BT_CODEC_MAX], selected[BT_CODEC_MAX];
    int n = bluetooth_get_codecs(codecs, BT_MAX_CODECS, selected, sizeof(selected));
    for (int i = 0; i < n && i < max; i++)
        snprintf(out[i], OASIS_BT_CODEC, "%s", codecs[i]);
    return n < max ? n : max;
}
static int bt_done(char *name, int size) {
    bt_op_t op = bluetooth_take_op_result(name, size);
    return op == BT_OP_OK ? BT_DONE_OK : op == BT_OP_FAILED ? BT_DONE_FAILED : BT_DONE_NONE;
}
/* The receiver, as SonixOS's receiver page drives it (btreceiverpage.c): the sink profile only while it is open; the stream started when a sender has connected, and not again for
 * the same one after an error, or a failing stream would restart every half second. */
static char started_for[OASIS_BT_MAC];
/* Wi-Fi down while a phone plays here, where the player's row asks for it, and back as the page is left (D420). As
 * standby takes it down, not as the user's choice: a restart in between finds it on. */
static WifiRestNow wifi_rest_now(void) {
    return (WifiRestNow){.receiving = receiving, .active = btreceiver_is_active(), .on = wifi_get_enabled(), .busy = wifi_busy(),
                         .held = wifi_sync_holds()};
}
static void wifi_rest_tick(void) {
    if (!oasis_wifi || !oasis_device()->wifi_rests_receiving)
        return;
    WifiRestNow now = wifi_rest_now();
    int what = wifi_rest_step(&wifi_rest, &now);
    if (what == WIFI_REST_LEAVE)
        return;
    printf("OASIS_WIRELESS Wi-Fi %s\n", what == WIFI_REST_DOWN ? "rests: a phone plays here" : "back: the receiver is closed");
    if (what == WIFI_REST_UP) {
        fds_kept_from_children(); /* D160 */
        wifi_radio_wake();
    }
    wifi_set_enabled_transient(what == WIFI_REST_UP);
}
static void bt_receive(bool on) {
    if (on == receiving)
        return;
    receiving = on;
    started_for[0] = 0;
    if (!on)
        btreceiver_stop();
    bluetooth_set_receiver_profile(on);
    wifi_rest_tick();
}
static void bt_receive_tick(void) {
    wifi_rest_tick();
    if (!receiving || btreceiver_is_active())
        return;
    char mac[OASIS_BT_MAC];
    if (!bluetooth_receiver_device(mac, sizeof(mac), NULL, 0)) {
        started_for[0] = 0;
        return;
    }
    btreceiver_state_t st;
    btreceiver_get_state(&st);
    if (st.error[0] && !strcmp(mac, started_for))
        return;
    snprintf(started_for, sizeof(started_for), "%s", mac);
    btreceiver_start();
}
static int bt_receiver_ready(void) {
#ifdef BLUETOOTH_HAS_RECEIVER_STATE
    switch (bluetooth_receiver_state()) {
    case BT_RECEIVER_OFF:
        return BT_RX_OFF;
    case BT_RECEIVER_STARTING:
        return BT_RX_STARTING;
    case BT_RECEIVER_READY:
        return BT_RX_READY;
    case BT_RECEIVER_FAILED:
        return BT_RX_FAILED;
    }
#endif
    return receiving ? BT_RX_READY : BT_RX_OFF;
}
static void bt_receiver(OasisBtReceiver *out) {
    btreceiver_state_t st;
    btreceiver_get_state(&st);
    *out = (OasisBtReceiver){.on = receiving, .ready = bt_receiver_ready(), .active = st.active, .streaming = st.streaming,
                             .playing = bluetooth_receiver_playing(), .rate = st.sample_rate, .bits = st.bits,
                             .wifi_rests = wifi_rest.resting,
                             .serial = btreceiver_serial() + bluetooth_devices_serial() + bluetooth_receiver_stream_serial()};
    snprintf(out->codec, sizeof(out->codec), "%s", st.codec);
    snprintf(out->error, sizeof(out->error), "%s", st.error);
    if (st.active)
        snprintf(out->sender, sizeof(out->sender), "%s", st.device);
    else /* asked now: with nothing streaming, the name the mode last ran with is a phone that has gone */
        bluetooth_receiver_device(NULL, 0, out->sender, sizeof(out->sender));
    bt_track_t track;
    if (st.streaming && bluetooth_receiver_track(&track)) {
        snprintf(out->title, sizeof(out->title), "%s", track.title);
        snprintf(out->artist, sizeof(out->artist), "%s", track.artist);
        snprintf(out->album, sizeof(out->album), "%s", track.album);
    }
}
static int bt_receiver_codecs(char out[][OASIS_BT_CODEC], int max) {
    char codecs[BT_MAX_CODECS][BT_CODEC_MAX], selected[BT_CODEC_MAX];
    int n = bluetooth_receiver_codecs(codecs, BT_MAX_CODECS, selected, sizeof(selected));
    for (int i = 0; i < n && i < max; i++)
        snprintf(out[i], OASIS_BT_CODEC, "%s", codecs[i]);
    return n < max ? n : max;
}
static void level(OasisAirPodsLevel *to, const airpods_level_t *from) {
    *to = (OasisAirPodsLevel){from->known, from->charge == AIRPODS_CHARGE_CHARGING, from->percent};
}
static bool bt_airpods(OasisAirPods *out) {
    airpods_state_t s;
    if (!airpods_get(&s))
        return false;
    *out = (OasisAirPods){.have_battery = s.have_battery, .has_noise = s.has_noise_control, .has_adaptive = s.has_adaptive,
                          .has_press_hold = s.has_press_hold, .cycle_known = s.cycle_known, .cycle = s.noise_cycle,
                          .noise = s.noise == AIRPODS_NOISE_OFF            ? AIRPODS_OFF
                                   : s.noise == AIRPODS_NOISE_CANCELLATION ? AIRPODS_CANCELLATION
                                   : s.noise == AIRPODS_NOISE_TRANSPARENCY ? AIRPODS_TRANSPARENCY
                                   : s.noise == AIRPODS_NOISE_ADAPTIVE     ? AIRPODS_ADAPTIVE
                                                                           : AIRPODS_UNKNOWN,
                          .serial = s.serial};
    snprintf(out->name, sizeof(out->name), "%s", s.name);
    level(&out->left, &s.left);
    level(&out->right, &s.right);
    level(&out->single, &s.single);
    level(&out->charging_case, &s.charging_case);
    return true;
}
static void bt_airpods_noise(int mode) {
    airpods_set_noise(mode == AIRPODS_OFF            ? AIRPODS_NOISE_OFF
                      : mode == AIRPODS_CANCELLATION ? AIRPODS_NOISE_CANCELLATION
                      : mode == AIRPODS_TRANSPARENCY ? AIRPODS_NOISE_TRANSPARENCY
                                                     : AIRPODS_NOISE_ADAPTIVE);
}
static void bt_airpods_cycle(int modes) { airpods_set_noise_cycle((uint8_t)modes); }
/* While receiving, play, next and previous are the phone's (btreceiver.h): false when the mode is off. */
static bool bt_receiver_key(int key) {
    return btreceiver_key(key == 0 ? BTRECEIVER_PLAY_PAUSE : key == 1 ? BTRECEIVER_NEXT : BTRECEIVER_PREV);
}
static const OasisBtOps sonix_bt = {bt_get, bt_paired, bt_found, bt_set_on, bt_scan, bluetooth_set_discoverable, bluetooth_pair, bluetooth_connect,
                                    bluetooth_disconnect, bluetooth_forget, bt_codecs, bluetooth_set_codec,
                                    bluetooth_set_volume_sync, bt_done,
                                    bt_receive, bt_receive_tick, bt_receiver, bluetooth_receiver_command,
                                    bt_receiver_codecs, bluetooth_receiver_set_codec, bt_receiver_key,
                                    bt_airpods, bt_airpods_noise, bt_airpods_cycle};

/* AirPlay and Wi-Fi transfer, as SonixOS's pages drive them (gui/wireless/airplay.c, wifitransfer.c):
 * AirPlay stays on once switched on, and stops what plays here itself when a phone's first bytes
 * arrive; the transfer's server is looked after by a watchdog while it is up. */
const OasisServicesOps *oasis_services;
static bool services_get(int which, OasisService *out) {
    *out = (OasisService){0};
    switch (which) {
    case SERVICE_AIRPLAY: {
        if (!airplay_available())
            return false;
        airplay_state_t s;
        airplay_get_state(&s);
        *out = (OasisService){.on = airplay_get_enabled(), .running = airplay_running(), .connected = s.connected,
                              .playing = s.playing, .serial = airplay_serial()};
        snprintf(out->title, sizeof(out->title), "%s", s.title);
        snprintf(out->artist, sizeof(out->artist), "%s", s.artist);
        snprintf(out->album, sizeof(out->album), "%s", s.album);
        snprintf(out->name, sizeof(out->name), "%s", airplay_name());
#ifdef AIRPLAY_COVER_PATH /* D496 */
        out->cover = s.cover;
        out->serial += phone_cover_serial(); /* and once it can be drawn */
#endif
        return true;
    }
    case SERVICE_TRANSFER: {
        /* Asked once a frame, to end the transfer when its page is left (services_poll). Whether the image has the
         * server is the same all session. Whether it runs, and at what address, is asked only while it is on, which
         * is all the page shows it for: Sonix answers the first by walking /proc, a file opened and read for every
         * process, once a second, and the second with a socket each time. Off, as it is anywhere but its own page,
         * that walk was half of what Oasis asked of the system with the screen dark, on every player with Wi-Fi
         * (D254). */
        static int there = -1;
        if (there < 0)
            there = wifitransfer_available();
        if (!there)
            return false;
        out->on = wifitransfer_get_enabled();
        if (out->on) {
            out->running = wifitransfer_running();
            wifitransfer_url(out->url, sizeof(out->url));
            wifitransfer_address(out->address, sizeof(out->address));
        }
        out->serial = out->on * 2 + out->running;
        return true;
    }
    case SERVICE_DLNA: {
        if (!dlna_available())
            return false;
        dlna_state_t s;
        dlna_get_state(&s);
        *out = (OasisService){.on = dlna_get_enabled(), .running = dlna_running(), .connected = s.connected,
                              .playing = dlna_owns_playback(), .busy = s.fetching, .serial = dlna_serial()};
        snprintf(out->title, sizeof(out->title), "%s", s.title);
        snprintf(out->artist, sizeof(out->artist), "%s", s.artist);
        snprintf(out->album, sizeof(out->album), "%s", s.album);
        snprintf(out->error, sizeof(out->error), "%s", s.error);
        snprintf(out->name, sizeof(out->name), "%s", dlna_name());
        return true;
    }
    }
    return false;
}
/* Wi-Fi transfer's programs read and write the card at /data/mnt/sd_0, which on these players is another folder
 * than /mnt/sd_0, where the card is mounted, on the player's own storage. Sonix's wifitransfer.c binds the one
 * onto the other from the card root its storage code found as it mounted the card; Oasis mounts the card itself,
 * so that root is never set, and the page showed an empty card and would have put what was sent into the
 * player's own storage. The same bind, here, while the transfer is on, and only over a card that is there
 * (found on the R1, November 5, 2026). */
#define TRANSFER_CARD (oasis_card_root()) /* D200 */
#define TRANSFER_CGI_CARD "/data/mnt/sd_0"
static bool transfer_bound;
static void transfer_card(bool on) {
    struct stat card, mnt, cgi;
    /* Not where the firmware mounts the card itself (the M1 Plus's /mnt/mmc): its own programs use that mount, and
     * Sonix's page and lister name it there (D227). /data cannot even be made on its read-only root. */
    if (oasis_device()->card)
        return;
    if (on && !transfer_bound) {
        if (stat(TRANSFER_CARD, &card) || stat("/mnt", &mnt) || card.st_dev == mnt.st_dev) {
            printf("OASIS_TRANSFER_CARD none: no card mounted on %s\n", TRANSFER_CARD);
            return;
        }
        if (!stat(TRANSFER_CGI_CARD, &cgi) && cgi.st_dev == card.st_dev && cgi.st_ino == card.st_ino)
            return; /* one and the same already */
        mkdir("/data", 0755);
        mkdir("/data/mnt", 0755);
        mkdir(TRANSFER_CGI_CARD, 0755);
        if (!mount(TRANSFER_CARD, TRANSFER_CGI_CARD, NULL, MS_BIND, NULL)) {
            transfer_bound = true;
            printf("OASIS_TRANSFER_CARD bound %s onto %s\n", TRANSFER_CARD, TRANSFER_CGI_CARD);
        } else
            printf("OASIS_TRANSFER_CARD cannot bind %s onto %s: %s\n", TRANSFER_CARD, TRANSFER_CGI_CARD, strerror(errno));
    } else if (!on && transfer_bound) {
        if (umount(TRANSFER_CGI_CARD) && umount2(TRANSFER_CGI_CARD, MNT_DETACH))
            printf("OASIS_TRANSFER_CARD cannot unbind %s: %s\n", TRANSFER_CGI_CARD, strerror(errno));
        else
            printf("OASIS_TRANSFER_CARD unbound %s\n", TRANSFER_CGI_CARD);
        transfer_bound = false;
    }
}
static void services_set(int which, bool on) {
    fds_kept_from_children(); /* each a server that may outlive Oasis (D160) */
    if (which == SERVICE_AIRPLAY)
        airplay_set_enabled(on);
    else if (which == SERVICE_TRANSFER) {
        if (on)
            transfer_card(true); /* before the server, which reads the card as it starts */
#ifdef WIFITRANSFER_HAS_CARD_ROOT /* D480: where cut-off uploads left their files; the bind is gone before the server */
        wifitransfer_set_card_root(oasis_card_root());
#endif
        wifitransfer_set_enabled(on);
        if (!on)
            transfer_card(false);
        wifi_set_status_poll_slow(on); /* every status poll is a fork of the whole player, out of the files' throughput */
    } else if (which == SERVICE_DLNA)
        dlna_set_enabled(on);
}
/* The cover a phone sent (D496), where Sonix's code keeps it. */
static const void *services_cover(int which, int side) {
#ifdef AIRPLAY_COVER_PATH
    if (which == SERVICE_AIRPLAY) {
        airplay_state_t s;
        airplay_get_state(&s);
        return phone_cover(s.cover, AIRPLAY_COVER_PATH, side);
    }
#endif
    (void)which, (void)side;
    return NULL;
}
static void services_tick(int which) {
    if (which == SERVICE_AIRPLAY)
        phone_cover_rest(); /* the page has been drawn since the one before was replaced */
    if (which == SERVICE_TRANSFER && wifitransfer_get_enabled())
        wifitransfer_watchdog();
    /* DLNA: where the track is, for the controller's own bar, as SonixOS's pump does (gui/wireless/dlna.c);
     * once something else has the player, nothing is left to report and the controller learns it. */
    if (which == SERVICE_DLNA && dlna_get_enabled() && dlna_owns_playback()) {
        char current[512];
        audio_get_current_file(current, sizeof(current));
        if (!dlna_owns_path(current))
            dlna_report_stopped();
        else {
            double position = 0, duration = 0;
            audio_get_progress(&position, &duration);
            dlna_report_progress((int)position, (int)duration, get_volume_percent());
        }
    }
}
static void services_accent(unsigned rgb) { wifitransfer_set_accent(rgb); }
/* DLNA's commands, in turn: the volume set here, as SonixOS sets it; the rest for the interface to carry out. */
static bool services_command(int which, OasisRemote *out) {
    if (which != SERVICE_DLNA || !dlna_get_enabled())
        return false;
    dlna_command_t c;
    while (dlna_take_command(&c)) {
        *out = (OasisRemote){REMOTE_NONE, "", 0};
        switch (c.kind) {
        case DLNA_CMD_VOLUME:
            set_volume_percent(c.volume);
            gui_notify_volume(get_volume_percent());
            continue;
        case DLNA_CMD_PLAY:
            out->kind = REMOTE_PLAY;
            snprintf(out->path, sizeof(out->path), "%s", c.path);
            out->seconds = c.position > 0.5 ? (int)c.position : 0;
            dlna_report_playing(c.path);
            return true;
        case DLNA_CMD_PAUSE:
            out->kind = REMOTE_PAUSE;
            return true;
        case DLNA_CMD_RESUME:
            out->kind = REMOTE_RESUME;
            return true;
        case DLNA_CMD_STOP:
            out->kind = REMOTE_STOP;
            dlna_report_stopped();
            return true;
        case DLNA_CMD_SEEK:
            out->kind = REMOTE_SEEK;
            out->seconds = (int)c.position;
            return true;
        default:
            continue;
        }
    }
    return false;
}
/* On a controller's track, next and previous are its questions, as in SonixOS's player.c: previous goes
 * back to the start within the first three seconds' grace, as everywhere else. */
static bool services_key(int which, int key) {
    if (which != SERVICE_DLNA || !dlna_get_enabled() || !dlna_owns_playback())
        return false;
    if (key == 1)
        dlna_request_next();
    else {
        double position = 0, duration = 0;
        audio_get_progress(&position, &duration);
        if (position > 3.0)
            device_state_seek(0);
        else
            dlna_request_prev();
    }
    return true;
}
static const OasisServicesOps sonix_services = {services_get, services_set, services_tick, services_accent,
                                                services_command, services_key, services_cover, phone_cover_release};
bool oasis_wireless_track_ended(void) {
    if (!oasis_services || !dlna_available() || !dlna_owns_playback())
        return false;
    dlna_notify_finished(); /* the queue is the controller's: it sends the next track */
    return true;
}
/* What holds the Wi-Fi radio up through a dark screen: a service on, as Sonix's power.c counts them. */
static bool wifi_in_use(void) {
    return (airplay_available() && airplay_get_enabled()) || (wifitransfer_available() && wifitransfer_get_enabled()) ||
           (dlna_available() && dlna_get_enabled());
}

/* The radios as the player's own system left them, where it is still there behind Oasis: the AP80 Pro
 * Max's HiBy OS (D183). Oasis's switches say off, so they are off: Bluetooth's daemons, which its boot
 * (bt_init) starts whatever HiBy's switch says, taken down as SonixOS's main.c takes them down, and a
 * Wi-Fi HiBy had on switched off with HiBy's own script. Either would otherwise hold standby off for the
 * whole session while Oasis showed them off. Off the interface thread: three daemons are waited for.
 * A restart gives HiBy its own back (D185).
 *
 * At power-on, from the AP80's image (D186), HiBy's bt_init is still bringing Bluetooth up in the background as Oasis
 * starts, and goes on starting its daemons after anything taken down before it is done: it is waited for, by the
 * file it leaves at its end (/tmp/bt_init_ok), for as long as it takes, at most 30 s.
 *
 * With Bluetooth on in Oasis it is waited for too (D372): the last thing bt_init does is switch the adapter off, some
 * seconds after Oasis has switched it on, and it starts its own pairing agent on the way. So once it is done the
 * bring-up is run again, as after a sleep: every step finds what is there and puts right what is not. */
#define BT_INIT_OK "/tmp/bt_init_ok"
static bool stock_wifi_down, stock_bluetooth_down, stock_bluetooth_late;
static void *stock_radios_down(void *unused) {
    (void)unused;
    if (stock_bluetooth_down || stock_bluetooth_late) {
        int waited = 0;
        for (; access(BT_INIT_OK, F_OK) && waited < 300; waited++)
            usleep(100000);
        if (waited)
            printf("OASIS_WIRELESS waited %d ms for the player's own Bluetooth start%s\n", waited * 100,
                   access(BT_INIT_OK, F_OK) ? ", which did not end" : "");
        if (bluetooth_get_enabled()) /* as it is now: the switch may have been turned meanwhile */
            bluetooth_notify_resume();
        else
            bluetooth_power_down_stack();
    }
    FILE *f = fopen("/sys/class/net/wlan0/flags", "r");
    unsigned flags = 0;
    bool up = f && fscanf(f, "%x", &flags) == 1 && (flags & 1);
    if (f)
        fclose(f);
    if (stock_wifi_down && up) {
        int rc = system("/usr/bin/wifi_off.sh > /dev/null 2>&1 < /dev/null");
        printf("OASIS_WIRELESS Wi-Fi left on by the player's own system switched off (rc=%d)\n", rc);
    }
    return NULL;
}
/* After the backend is up, as SonixOS starts its radios (its main.c): only where the player
 * has one, and Wi-Fi's switch read from Oasis's own settings. */
void oasis_wireless_start(void) {
    const sysinfo_model_t *model = sysinfo_model();
    if (!model || model->no_wireless) {
        puts("OASIS_WIRELESS none on this player");
        return;
    }
    /* The track put back at the start is open by now: kept from the daemons the radios start, which
     * held it and with it the card (D160). */
    fds_kept_from_children();
    if (!oasis_device()->no_wifi && wifi_available()) { /* the F28: Bluetooth only (D271) */
        oasis_online_certificates(); /* before Wi-Fi first comes up: Sonix's TLS loads its list once (D337) */
        wifi_init();
        oasis_wifi = &sonix_wifi;
        oasis_services = &sonix_services; /* AirPlay and the rest ride on the Wi-Fi */
        dlna_set_root(oasis_card_root());        /* where DLNA puts what it fetches */
    }
    if (bluetooth_available()) {
        btlog_init(); /* before the radio, so a bring-up that fails is in its log from the first line */
        bluetooth_init();
        btplayer_init(); /* the media player the headphones' buttons reach, after the interface */
        oasis_bt = &sonix_bt;
    }
    stock_wifi_down = model->stock_name && oasis_wifi && !wifi_get_enabled();
    stock_bluetooth_down = model->stock_name && oasis_bt && !bluetooth_get_enabled();
    stock_bluetooth_late = model->stock_name && oasis_bt && bluetooth_get_enabled() && access(BT_INIT_OK, F_OK);
    pthread_t t;
    if ((stock_wifi_down || stock_bluetooth_down || stock_bluetooth_late) && !pthread_create(&t, NULL, stock_radios_down, NULL))
        pthread_detach(t);
    printf("OASIS_WIRELESS wifi=%d on=%d bluetooth=%d on=%d\n", oasis_wifi != NULL, oasis_wifi ? wifi_get_enabled() : 0,
           oasis_bt != NULL, oasis_bt ? bluetooth_get_enabled() : 0);
    if (!model->stock_name) /* where a stock system is behind, stock_radios_down has it, and its bring-up may still run */
        oasis_bluetooth_rest("at the start");
}

/* Bluetooth's chip unpowered while Bluetooth is off (D296). The kernel's switch powers it as its driver loads; the
 * R1's and the R3 Pro II's images start nothing on it, and Sonix's power-down (bluetooth_power_down_stack) takes
 * down only what was started, so with the switch off the chip stayed powered, with no firmware and so no low-power
 * mode, all day and through every sleep. HiBy's own player powers it off before each sleep (bt_suspend). Sonix's
 * bring-up powers it again first thing (ensure_transport). On the interface's thread, as the switch is: it cannot
 * be turned on in between. Not while Sonix's worker is busy, nor on a Realtek H5 controller, whose switch Sonix
 * never writes. */
void oasis_bluetooth_rest(const char *when) {
    const sysinfo_model_t *model = sysinfo_model();
    if (!oasis_bt || bluetooth_get_enabled() || bluetooth_busy() || (model && model->bt_rtk_h5))
        return;
    /* Not under a live Wi-Fi link: one switch powers both radios on these players, so resting it for Bluetooth
     * would take the Wi-Fi down with it, which is what it did from D296 until D332. Standby still rests it,
     * because the park above has switched Wi-Fi off by then, and the wake puts it back on the way out. */
    if (oasis_wifi && (wifi_get_enabled() || wifi_in_use()))
        return;
    static bool failure_told;
    const char *why = NULL;
    int r = bt_radio_rest(&bt_radio_places, &why);
    if (r == BT_RADIO_OFF)
        printf("OASIS_WIRELESS Bluetooth's radio powered down %s: on with Bluetooth off\n", when);
    else if (r == BT_RADIO_FAILED && !failure_told) {
        failure_told = true;
        printf("OASIS_WIRELESS Bluetooth's radio left on %s: %s\n", when, why);
    }
}
void oasis_wireless_resumed(void) {
    if (oasis_bt)
        bluetooth_notify_resume();
}

/* Standby: Sonix's power.c parks the radios the same way, without recording it as the user's
 * choice. Bluetooth only when nothing is on the other end or being looked for: headphones
 * connected keep the player awake, as in SonixOS. */
static bool wifi_parked, bt_parked;
const OasisWifiSyncOps *oasis_wifisync; /* the session's, alone on a player with Wi-Fi (D297) */
const OasisSharedOps *oasis_shared;     /* and picking music from a shared library (D327) */
bool oasis_wifi_keep_up;
void oasis_wireless_park(bool parked) {
    if (!parked)
        fds_kept_from_children(); /* the radios back, their daemons started again (D160) */
    /* Not under a phone playing here, where its row rests Wi-Fi for that: joining again breaks its sound up (D420). */
    bool rests = oasis_device()->wifi_rests_receiving;
    WifiRestNow now = rests ? wifi_rest_now() : (WifiRestNow){0};
    if (oasis_wifi && parked && !oasis_wifi_keep_up && wifi_get_enabled() && !wifi_busy() && !wifi_scan_running() && !wifi_in_use() &&
        (!rests || wifi_rest_may_park(&now))) {
        wifi_set_enabled_transient(false);
        wifi_parked = true;
    } else if (oasis_wifi && !parked && wifi_parked) {
        wifi_parked = false;
        if (!rests || wifi_rest_unpark(&wifi_rest, &now)) {
            wifi_radio_wake(); /* the sleep rested the chip with Wi-Fi off: unblock before it is powered again (D332) */
            wifi_set_enabled_transient(true);
        }
    }
    if (oasis_bt && parked && bluetooth_get_enabled() && !bluetooth_busy() && !bluetooth_scan_running() &&
        !bluetooth_audio_active() && !bluetooth_connected_device(NULL)) {
        bluetooth_set_enabled_transient(false);
        bt_parked = true;
    } else if (oasis_bt && !parked && bt_parked) {
        bt_parked = false;
        bluetooth_set_enabled_transient(true);
    }
}
#endif
