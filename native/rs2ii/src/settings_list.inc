/* Every Settings row each player draws, for the guides' settings tables (docs/BUILD-AND-TEST.md, "The settings list on
 * the host"). Part of ui.c, included at its end in the demo build only: tools/settings-list.sh runs
 * `--settings-list PLAYER OUT` once for each player, and each run draws every page reached from Settings in every state
 * that opens more rows, on the offscreen test's stand-ins, writing what grow(), dropdown() and the choices are given.
 * Nothing here is in a player's build. */

/* What only the player can say: what its own system has, which Oasis asks at run time and a PC cannot. One line a
 * player, each cell with where it was read. The rest (its screen, buttons, Fn slider, MSEB, boot logo, DAC mode) is its
 * row in device.c, chosen by name. */
typedef struct {
    const char *key, *product;
    bool *converter; /* lib_demo.c's stand-in for its converter; NULL for the demo's own Darwin */
    int filter;      /* the converter's filter at first: lib_sonix.c:7548 to 7569, or Sonix's darwin.c:123 */
    bool radios;     /* Wi-Fi and Bluetooth (wireless_sonix.c, oasis_wireless_start) */
    bool services[SERVICES]; /* AirPlay, Wi-Fi transfer, DLNA (wireless_sonix.c, services_get) */
    bool charge;      /* oasis_charge_controls: axpcharge_applies(), or the MP2731's driver (session.c) */
    bool limit_only;  /* oasis_charge_limit_only: the MP2731's limit, power_charge_limit_supported() (D238) */
    bool slow_driver; /* oasis_charge_slow_driver: its charge current can be written (D243) */
    bool light;       /* oasis_led_control: status_light_drivable() */
    bool remote;      /* PLAY_REMOTE at 0 or more: Sonix's headset_supported() (D390) */
    bool dre;         /* PLAY_DRE at 0 or more: the converter's DRE (D170, D236); lib_demo.c says it from the converter */
    bool dac_charge;  /* oasis_dac_charge_control: a DAC mode, and a charger the session sets, charger_can_hold() (D513) */
} SlPlayer;
/* Read at 0.9.0-beta.22: docs/ as the tag has it; Sonix, the fork's sonix-player at its pin, 947b232; "the image", what
 * the player's own beta.22 image holds, read from the images the release was made of. A service is there where its
 * programs are (Sonix's airplay_available, dlna_available and wifitransfer_available): AirPlay's shairport with its
 * shairport_on.sh and shairport_off.sh, DLNA's dmrd with sys_server, Wi-Fi transfer's thttpd with its page. */
static const SlPlayer SL_PLAYERS[] = {
    {"rs2ii", "RS2 II",
     NULL, 0,               /* Darwin: Sonix src/system/device/sysinfo.c:67 (.darwin), docs/PLAYERS.md:48 */
     false,                 /* no radio: Sonix sysinfo.c:72 (.no_wireless), docs/PLAYERS.md:50 */
     {false, false, false}, /* nothing rides on a radio it has not, whatever its image holds: docs/parity/firmware.md:306 */
     true,                  /* the AXP2101 charges it: Sonix sysinfo.c:65 (.pmic_charger), D54 */
     false, false,          /* not the MP2731's: Sonix sysinfo.c:65 */
     true,                  /* the SGM31324: D279, leds_sgm31324_add.ko in the image */
     true,                  /* sa_earpods_adc.ko in the image: D390, docs/AP80-PORT.md:25 */
     false,                 /* Darwin has no DRE: Sonix src/system/audio/alsa-controls.c:158 and 692 */
     true},                 /* the AXP2101, which charger.c sets: device.c's charge_wall_ma, D464 */
    {"r1", "R1",
     &demo_as_r1, 0,        /* the CS43131: docs/PLAYERS.md:138 */
     true,                  /* Broadcom Wi-Fi and Bluetooth: docs/PLAYERS.md:140 */
     {true, true, true},    /* all three's programs in the image, and image-r1/make-image.sh takes none of them out */
     true,                  /* the AXP2101: Sonix sysinfo.c:49 (.pmic_charger), D341 */
     false, false,
     true,                  /* red and blue PWM LEDs: docs/PLAYERS.md:143, D279 */
     true,                  /* sa_earpods_adc.ko in the image; read over ADB: docs/TEST-HISTORY.md:413 */
     true,                  /* the CS43131's DRE: D170, docs/PLAYERS.md:138 */
     true},                 /* the AXP2101, which charger.c sets: device.c's charge_wall_ma, D464 */
    {"r3proii", "R3 Pro II",
     &demo_as_r3p2, 0,      /* two CS43198: docs/PLAYERS.md:178, D236 */
     true,                  /* Broadcom Wi-Fi and Bluetooth: docs/PLAYERS.md:180 */
     {true, true, true},    /* all three's programs in the image; on the unit shairport and dmrd up when switched on, and
                             * the transfer's page used: docs/TEST-HISTORY.md:1073 and the row above it */
     true,                  /* its MP2731's driver keeps the limit: Sonix sysinfo.c:36 (no .pmic_charger), D238 */
     true, true,            /* the limit alone (D238), and its charge current written (D243) */
     true,                  /* leds_sgm31324_add.ko in the image; read over ADB: docs/TEST-HISTORY.md:632 */
     true,                  /* sa_earpods_adc.ko in the image; read over ADB: docs/TEST-HISTORY.md:632 */
     true,                  /* the CS43198's DRE_EN: D236, docs/parity/firmware.md:184 */
     true},                 /* the MP2731, whose limit mp2731_charge.c holds once the guardian has its 2 A back: D467 */
    {"ap80", "AP80 Pro Max",
     &demo_as_ap80, 0,      /* the ES9219C: docs/PLAYERS.md:232, D180 */
     true,                  /* Cypress CYW43438: docs/PLAYERS.md:234 */
     {true, true, true},    /* all three's programs in the image, and image-ap80/make-image.sh takes out HiBy's player, its
                             * interface and its fonts alone (D340) */
     true,                  /* the AXP2101: Sonix sysinfo.c:130 (.pmic_charger), D341 */
     false, false,
     true,                  /* leds_sgm31324_add.ko in the image; on the unit: docs/AP80-PORT.md:32 and :80 */
     true,                  /* sa_earpods_adc.ko in the image; on the unit: docs/AP80-PORT.md:25 and :76 */
     false,                 /* no DRE in its driver: D180, docs/PLAYERS.md:232 */
     true},                 /* the AXP2101, which charger.c sets: device.c's charge_wall_ma, D464 */
    {"m1plus", "M1 Plus",
     &demo_as_m1plus, 3,    /* the ES9069Q: docs/PLAYERS.md:325, D208 */
     true,                  /* Realtek RTL8733BS: docs/PLAYERS.md:327 */
     {false, true, false},  /* its image has shairport without either script, and no dmrd or sys_server: D306,
                             * docs/parity/firmware.md:310; thttpd and its page are there, and used: D227, D343 */
     true,                  /* the AXP2101: Sonix sysinfo.c:89 (.pmic_charger), D341 */
     false, false,
     true,                  /* the KTD2026, led_ktd2026.ko in the image: D305 */
     false,                 /* no sa_earpods_adc.ko in the image: Sonix M1PLUS.md:152 */
     false,                 /* no DRE in Shanling's driver: D208, docs/parity/firmware.md:184 */
     false},                /* no DAC mode: D226 */
};
#define SL_PLAYER_COUNT ((int)(sizeof(SL_PLAYERS) / sizeof(SL_PLAYERS[0])))
static const SlPlayer *sl_player;
static int sl_no_backups(OasisBackup *out, int max, bool keep_named) {
    (void)out;
    (void)max;
    (void)keep_named;
    return 0;
}

/* What the engine gives a player with no settings yet, and one after Reset all settings, where the demo's library and
 * clock have something else: the first values are a new setup's. What the model holds is so already (model_init(), then
 * player_defaults() with no settings read), and so is the rest of what the engine keeps, each read beside the demo's;
 * tools/test_settings_list.py has them all. */
void organize_start(void) __attribute__((weak)); /* linked by tools/settings-list.sh alone, with settings-list-start.c */
static void sl_new_setup(void) {
    if (organize_start) /* D431; lib_sonix.c:7317, session.c:1654 */
        organize_start();
    DacState dac;
    if (lib->dac(&dac)) {
        dac.filter = sl_player->filter;
        lib->set_dac(&dac);
    }
    test_clock.dst = false;                                      /* Sonix clock.c:613 */
    test_clock_auto = (OasisClockAuto){.on = sl_player->radios}; /* on: Sonix clock.c:615; asked only where there is Wi-Fi */
}

bool oasis_settings_player(const char *key) {
    for (int i = 0; i < SL_PLAYER_COUNT; i++)
        if (!strcmp(key, SL_PLAYERS[i].key)) {
            sl_player = &SL_PLAYERS[i];
            oasis_device_choose(sl_player->product); /* before the display is made at its size */
            /* What the session gives Oasis alone on this player before oasis_init() (session.c, from oasis_dac_set
             * on), on the offscreen test's stand-ins; and its converter, which Home's first sections are tidied by. */
            oasis_alone = oasis_by_itself = true;
            oasis_clock_get = test_clock_get;
            oasis_clock_set = test_clock_set;
            oasis_clock_hours = test_clock_hours;
            oasis_clock_place = test_clock_place;
            if (!oasis_device()->no_dac_mode) {
                oasis_dac_set = fake_dac_set;
                oasis_dac_get = fake_dac_get;
            }
            oasis_card_format_look = test_format_look;
            oasis_card_check_look = test_check_look;
            test_format_card = TEST_FORMAT_CARD;
            test_check_card = TEST_CHECK_CARD;
            oasis_backups_list = sl_no_backups;
            oasis_power_choice = test_power_choice;
            oasis_lock_toggle = test_lock_toggle_now;
            oasis_lock_state = test_lock_state_now;
            oasis_charge_controls = sl_player->charge;
            oasis_charge_limit_only = sl_player->limit_only;
            oasis_charge_slow_driver = sl_player->slow_driver;
            oasis_led_control = sl_player->light;
            oasis_dac_charge_control = sl_player->dac_charge;
            if (sl_player->converter)
                *sl_player->converter = true;
            sl_new_setup();
            return !strcmp(oasis_device()->product, sl_player->product);
        }
    return false;
}

/* The states the pages are drawn in, each set on top of the player at rest and put back after: the model by the whole
 * of it as it was at rest, then the stand-ins and the demo library by sl_state(state, false). */
enum {
    SL_REST,
    SL_DARK_LOCK,     /* Buttons: those locked with the screen off */
    SL_DOUBLE,        /* Double click: a button chosen, its second press */
    SL_CLOCK_HAND,    /* Date and time: Set automatically off, by a fixed offset */
    SL_CLOCK_PLACE,   /* and by a place (D410) */
    SL_HOME_LIST,     /* Home as a list, not the wall: its cards and pins */
    SL_NO_PLAYERS,    /* both players off: Quick controls offers Now Playing and Up next */
    SL_MANUAL_ORDER,  /* Playlist order: your own, and Arrange playlists */
    SL_WIFI_ON,       /* Wi-Fi on, no network joined */
    SL_WIFI_JOINED,   /* a network joined */
    SL_BT_EMPTY,      /* Bluetooth on, nothing paired */
    SL_BT_PAIRED,     /* devices paired, headphones connected, others found */
    SL_AIRPODS,       /* AirPods connected */
    SL_RECEIVING,     /* Receive from a phone open, waiting for one */
    SL_RECEIVED,      /* and a phone playing */
    SL_WS_NONE,       /* Wi-Fi sync with no computer paired */
    SL_WS_ON,         /* Wi-Fi sync on, a network joined, computers paired */
    SL_BACKUPS,       /* backups on the card, one with a name (D458) */
    SL_SYNC_READING,  /* Sync details: the card's record still being read (D462) */
    SL_SYNC_UNREAD,   /* and one that couldn't be */
    SL_RG_RESCAN,     /* Replay gain: a rescan under way */
    SL_TOOLS_WORKING, /* Statistics and Duplicates: still looking */
    SL_TOOLS_FAILED,  /* Statistics: the card could not be looked at */
    SL_TOOLS_CLEAN,   /* no file missing, no duplicates */
    SL_LIBRARY_EMPTY, /* Statistics: an empty library, and one still being counted */
    SL_LIBRARY_COUNTING,
    SL_BACKING_UP,    /* Backup and restore: a backup being made */
    SL_LISTS_EMPTY,   /* Wi-Fi on and Bluetooth on, nothing else found, not looking; no library to pick from */
    SL_LISTS_LOOKING, /* the same while looking: Wi-Fi and Bluetooth scanning, a network joined for Pick music */
};
static bool sl_service_get(int which, OasisService *out) {
    return which >= 0 && which < SERVICES && sl_player->services[which] && oasis_services_demo.get(which, out);
}
static OasisServicesOps sl_services;
/* The stand-ins' lists empty, which their own never are: no network but the one joined, no device found, no library to
 * pick from; Wi-Fi said to be looking. Each passes the stand-in's own through otherwise. */
static bool sl_lists_empty, sl_wifi_looking;
static OasisWifiOps sl_wifi;
static OasisBtOps sl_bt;
static OasisSharedOps sl_shared;
static void sl_wifi_get(OasisWifi *out) {
    oasis_wifi_demo.get(out);
    out->scanning = out->scanning || sl_wifi_looking;
}
static int sl_wifi_networks(OasisWifiNet *out, int max) { return sl_lists_empty ? 0 : oasis_wifi_demo.networks(out, max); }
static int sl_bt_found(OasisBtDevice *out, int max) { return sl_lists_empty ? 0 : oasis_bt_demo.found(out, max); }
static int sl_shared_libraries(SharedLibrary *out, int max) { return sl_lists_empty ? 0 : oasis_shared_demo.libraries(out, max); }
/* The demo library as Statistics would find another: every file where it should be (its own has one not on the card),
 * or no tracks at all, counted or still being counted. */
enum { SL_STATS_DEMO, SL_STATS_CLEAN, SL_STATS_EMPTY, SL_STATS_COUNTING };
static int sl_stats_as;
static void sl_stats(LibStats *out) {
    lib_demo.stats(out);
    if (sl_stats_as == SL_STATS_CLEAN)
        out->stats.missing = 0;
    if (sl_stats_as == SL_STATS_EMPTY || sl_stats_as == SL_STATS_COUNTING) {
        memset(&out->stats, 0, sizeof(out->stats));
        out->state = sl_stats_as == SL_STATS_COUNTING ? LIB_TOOLS_WORKING : LIB_TOOLS_DONE;
    }
}
static LibBackend sl_lib;
#define SL_PLACE "New York" /* the place the clock is by, in SL_CLOCK_PLACE */
static void sl_bt_link(const char *name) {
    OasisBtDevice paired[OASIS_BT_DEVICES];
    int n = oasis_bt->paired(paired, OASIS_BT_DEVICES);
    for (int i = 0; i < n; i++)
        if (!strcmp(paired[i].name, name)) {
            oasis_bt->connect(paired[i].mac);
            snprintf(bt_target_mac, sizeof(bt_target_mac), "%.*s", (int)sizeof(bt_target_mac) - 1, paired[i].mac);
            snprintf(bt_target_name, sizeof(bt_target_name), "%.*s", (int)sizeof(bt_target_name) - 1, paired[i].name);
        }
}
static void sl_wifi_join(void) {
    char said[OASIS_SSID_MAX];
    oasis_wifi->set_on(true);
    oasis_wifi->join("Home", NULL);
    oasis_wifi->done(said, sizeof(said));
}
static void sl_state(int state, bool on) {
    switch (state) {
    case SL_DARK_LOCK: /* the model's alone: put back with the rest of it */
        oasis.dark_lock = on ? true : oasis.dark_lock;
        break;
    case SL_DOUBLE:
        if (on) {
            oasis.double_button = BTN_PLAY;
            oasis.double_action = FN_NOW_PLAYING;
        }
        break;
    case SL_CLOCK_HAND:
        test_clock_auto.on = !on && sl_player->radios;
        break;
    case SL_CLOCK_PLACE: {
        static OasisClock rest;
        test_clock_auto.on = !on && sl_player->radios;
        if (on) {
            rest = test_clock;
            test_clock_place("America/New_York", SL_PLACE);
        } else
            test_clock = rest;
        break;
    }
    case SL_HOME_LIST:
        oasis.home_wall = on ? false : oasis.home_wall;
        break;
    case SL_NO_PLAYERS:
        if (on)
            oasis.bottom_player = oasis.home_player = false;
        break;
    case SL_MANUAL_ORDER:
        oasis.playlist_order = on ? PLAYLIST_ORDER_MANUAL : oasis.playlist_order;
        lib->playlist_order(oasis.playlist_order);
        break;
    case SL_WIFI_ON:
    case SL_WIFI_JOINED:
        if (!oasis_wifi)
            break;
        oasis_wifi_demo_reset();
        if (on && state == SL_WIFI_ON)
            oasis_wifi->set_on(true);
        if (on && state == SL_WIFI_JOINED)
            sl_wifi_join();
        break;
    case SL_BT_EMPTY:
    case SL_BT_PAIRED:
    case SL_AIRPODS:
    case SL_RECEIVING:
    case SL_RECEIVED:
        if (!oasis_bt)
            break;
        if (!on && (state == SL_RECEIVING || state == SL_RECEIVED))
            oasis_bt->receive(false);
        oasis_bt_demo_reset();
        if (!on)
            break;
        oasis_bt->set_on(true);
        oasis_bt->scan(state != SL_BT_PAIRED); /* not looking with headphones connected: no other devices found */
        if (state == SL_BT_EMPTY) {
            OasisBtDevice paired[OASIS_BT_DEVICES];
            int n = oasis_bt->paired(paired, OASIS_BT_DEVICES);
            for (int i = 0; i < n; i++)
                oasis_bt->forget(paired[i].mac);
        }
        if (state == SL_BT_PAIRED)
            sl_bt_link("Sennheiser Momentum 4");
        if (state == SL_AIRPODS)
            sl_bt_link("AirPods Pro");
        if (state == SL_RECEIVING || state == SL_RECEIVED)
            oasis_bt->receive(true);
        if (state == SL_RECEIVED)
            oasis_bt->receive_tick();
        break;
    case SL_WS_NONE:
    case SL_WS_ON:
        if (!oasis_wifisync)
            break;
        oasis_wifisync_demo_reset();
        oasis_wifi_demo_reset();
        if (on && state == SL_WS_NONE) {
            WifiSyncComputer list[WIFI_SYNC_COMPUTERS];
            int n = oasis_wifisync->computers(list, WIFI_SYNC_COMPUTERS);
            for (int i = 0; i < n; i++)
                oasis_wifisync->forget(list[i].id);
        }
        if (on && state == SL_WS_ON) {
            sl_wifi_join();
            oasis.wifi_sync = true;
            oasis_wifisync_demo_running(true);
            snprintf(ws_target_id, sizeof(ws_target_id), "%s", "7d2f0e1a-studio");
            snprintf(ws_target_name, sizeof(ws_target_name), "%s", "Studio Mac");
        }
        break;
    case SL_BACKUPS:
        oasis_backups_list = on ? demo_backups_list : sl_no_backups;
        break;
    case SL_SYNC_READING:
    case SL_SYNC_UNREAD:
        parity_other = (typeof(parity_other)){.reading = on && state == SL_SYNC_READING, .unread = on && state == SL_SYNC_UNREAD};
        break;
    case SL_RG_RESCAN:
        lib->rg_rescan(on ? LIB_RG_MISSING : LIB_RG_NONE);
        break;
    case SL_TOOLS_WORKING:
    case SL_TOOLS_FAILED:
        demo_tools_state = !on ? LIB_TOOLS_DONE : state == SL_TOOLS_WORKING ? LIB_TOOLS_WORKING : LIB_TOOLS_FAILED;
        break;
    case SL_TOOLS_CLEAN:
    case SL_LIBRARY_EMPTY:
    case SL_LIBRARY_COUNTING:
        sl_lib = lib_demo;
        sl_lib.stats = sl_stats;
        sl_stats_as = !on ? SL_STATS_DEMO : state == SL_TOOLS_CLEAN ? SL_STATS_CLEAN : state == SL_LIBRARY_EMPTY ? SL_STATS_EMPTY
                                                                                                         : SL_STATS_COUNTING;
        lib = on ? &sl_lib : &lib_demo;
        demo_no_duplicates = on && state == SL_TOOLS_CLEAN;
        break;
    case SL_BACKING_UP:
        oasis_backup_busy = on;
        break;
    case SL_LISTS_EMPTY:
    case SL_LISTS_LOOKING:
        if (!oasis_wifi)
            break;
        sl_lists_empty = on;
        sl_wifi_looking = on && state == SL_LISTS_LOOKING;
        oasis_wifi_demo_reset();
        oasis_bt_demo_reset();
        if (!on)
            break;
        if (state == SL_LISTS_LOOKING) /* Pick music looks for libraries on a network */
            sl_wifi_join();
        else
            oasis_wifi->set_on(true);
        oasis_bt->set_on(true);
        oasis_bt->scan(state == SL_LISTS_LOOKING);
        break;
    }
}

/* The pages, each in the states that change its rows; a page is drawn only once a row drawn before it leads there, so
 * each player gets the pages it has. Each page at rest before its other states: a row drawn in several states is
 * written once, as first drawn. */
static const struct {
    int page, id, state;
} SL_PAGES[] = {
    {SETTINGS, 0, SL_REST},
    /* Sound */
    {SET_PAGE, SP_OUTPUT, SL_REST},
    {DARWIN, 0, SL_REST},
    {FILTERS, 0, SL_REST},
    {CONVERTER_PAGE, 0, SL_REST},
    {SET_PAGE, SP_EQUALIZERS, SL_REST},
    {SOUND_PAGE, SOUND_EQ, SL_REST},
    {SOUND_PAGE, SOUND_PARAM, SL_REST},
    {SOUND_PAGE, SOUND_MSEB, SL_REST},
    {SOUND_PRESETS, SOUND_EQ, SL_REST},
    {SOUND_PRESETS, SOUND_PARAM, SL_REST},
    {SOUND_PRESETS, SOUND_MSEB, SL_REST},
    {BAND_PAGE, 0, SL_REST},
    {SET_PAGE, SP_VOLUME, SL_REST},
    {VOLUME_LIMIT_PAGE, 0, SL_REST},
    {BALANCE_PAGE, 0, SL_REST},
    {REPLAY_GAIN_PAGE, 0, SL_REST},
    {REPLAY_GAIN_PAGE, 0, SL_RG_RESCAN},
    /* Playback */
    {SET_PAGE, SP_PLAYING, SL_REST},
    {SET_PAGE, SP_SPEECH, SL_REST},
    /* Library */
    {LIBRARY_PAGE, 0, SL_REST},
    {FOLDERS_PAGE, 0, SL_REST},
    {SCAN_LIST_PAGE, 0, SL_REST},
    {STATS_PAGE, 0, SL_REST},
    {STATS_PAGE, 0, SL_TOOLS_WORKING},
    {STATS_PAGE, 0, SL_TOOLS_FAILED},
    {STATS_PAGE, 0, SL_TOOLS_CLEAN},
    {STATS_PAGE, 0, SL_LIBRARY_EMPTY},
    {STATS_PAGE, 0, SL_LIBRARY_COUNTING},
    {DUPLICATES_PAGE, 0, SL_REST},
    {DUPLICATES_PAGE, 0, SL_TOOLS_WORKING},
    {DUPLICATES_PAGE, 0, SL_TOOLS_CLEAN},
    {ORGANIZE_PAGE, 0, SL_REST},
    {SEPARATORS_PAGE, 0, SL_REST},
    {SEPARATORS_PAGE, 1, SL_REST},
    {UNSPLIT_PAGE, 0, SL_REST},
    /* Appearance */
    {SET_DISPLAY, 0, SL_REST},
    {SCREEN_OFF_PAGE, 0, SL_REST},
    {SAVER_PAGE, 0, SL_REST},
    {LOGO_PAGE, 0, SL_REST},
    {SET_PAGE, SP_NOW_PLAYING, SL_REST},
    {CUSTOM_HOME, 0, SL_REST},
    {CUSTOM_HOME, 0, SL_HOME_LIST},
    {SET_PAGE, SP_MUSIC_PAGE, SL_REST},
    {CUSTOM_MUSIC, 0, SL_REST},
    {SET_PAGE, SP_BROWSING, SL_REST},
    {SET_PAGE, SP_ALBUMS, SL_REST},
    {SET_PAGE, SP_ARTISTS, SL_REST},
    {SET_PAGE, SP_SLEEVES, SL_REST},
    {PLAYLIST_ORDER_PAGE, 0, SL_REST},
    {PLAYLIST_ORDER_PAGE, 0, SL_MANUAL_ORDER},
    {REORDER_PLAYLISTS, 0, SL_MANUAL_ORDER},
    /* Controls */
    {SET_CONTROLS, 0, SL_REST},
    {SET_CONTROLS, 0, SL_DARK_LOCK},
    {FN_CHOICE, FN_FOR_SLIDE, SL_REST},
    {FN_CHOICE, FN_FOR_HELD, SL_REST},
    {FN_CHOICE, FN_FOR_BUTTON + BTN_PREV, SL_REST},
    {FN_CHOICE, FN_FOR_BUTTON + BTN_PLAY, SL_REST},
    {FN_CHOICE, FN_FOR_BUTTON + BTN_NEXT, SL_REST},
    {FN_CHOICE, FN_FOR_BUTTON + BTN_VOL_UP, SL_REST},
    {FN_CHOICE, FN_FOR_BUTTON + BTN_VOL_DOWN, SL_REST},
    {DOUBLE_PAGE, 0, SL_REST},
    {DOUBLE_PAGE, 0, SL_DOUBLE},
    {FN_CHOICE, FN_FOR_DOUBLE, SL_DOUBLE},
    {SET_QUICK, 0, SL_REST},
    {SET_QUICK, 0, SL_NO_PLAYERS},
    /* Connections; Sync details after USB, which leads to it where there is no Wi-Fi sync */
    {WIFI_PAGE, 0, SL_REST},
    {WIFI_PAGE, 0, SL_WIFI_ON},
    {WIFI_PAGE, 0, SL_WIFI_JOINED},
    {WIFI_PAGE, 0, SL_LISTS_EMPTY},
    {WIFI_PAGE, 0, SL_LISTS_LOOKING},
    {BT_PAGE, 0, SL_REST},
    {BT_PAGE, 0, SL_BT_EMPTY},
    {BT_PAGE, 0, SL_BT_PAIRED},
    {BT_PAGE, 0, SL_LISTS_LOOKING},
    {BT_DEVICE, 0, SL_BT_PAIRED},
    {BT_DEVICE, 0, SL_AIRPODS},
    {BT_RECEIVER, 0, SL_RECEIVING},
    {BT_RECEIVER, 0, SL_RECEIVED},
    {SET_PAGE, SP_SYNC, SL_REST},
    {WIFI_SYNC_PAGE, 0, SL_REST},
    {WIFI_SYNC_PAGE, 0, SL_WS_NONE},
    {WIFI_SYNC_PAGE, 0, SL_WS_ON},
    {WIFI_SYNC_COMPUTER, 0, SL_WS_ON},
    {PICK_PAGE, 0, SL_REST},
    {PICK_PAGE, 0, SL_WIFI_JOINED},
    {PICK_PAGE, 0, SL_LISTS_EMPTY},
    {PICK_PAGE, 0, SL_LISTS_LOOKING},
    {SERVICE_PAGE, SERVICE_TRANSFER, SL_REST},
    {SERVICE_PAGE, SERVICE_TRANSFER, SL_WIFI_JOINED},
    {SET_PAGE, SP_RECEIVER, SL_REST},
    {SERVICE_PAGE, SERVICE_AIRPLAY, SL_REST},
    {SERVICE_PAGE, SERVICE_AIRPLAY, SL_WIFI_JOINED},
    {SERVICE_PAGE, SERVICE_DLNA, SL_REST},
    {SERVICE_PAGE, SERVICE_DLNA, SL_WIFI_JOINED},
    {SET_PAGE, SP_USB, SL_REST},
    {SET_DAC, 0, SL_REST},
    {WIFI_SYNC_DETAILS, 0, SL_REST},
    {WIFI_SYNC_DETAILS, 0, SL_SYNC_READING},
    {WIFI_SYNC_DETAILS, 0, SL_SYNC_UNREAD},
    /* System */
    {SET_POWER, 0, SL_REST},
    {LANGUAGE_PAGE, 0, SL_REST},
    {KEYBOARD_PAGE, 0, SL_REST},
    {SET_CLOCK, 0, SL_REST},
    {SET_CLOCK, 0, SL_CLOCK_HAND},
    {SET_CLOCK, 0, SL_CLOCK_PLACE},
    {CLOCK_PLACE_PAGE, 0, SL_CLOCK_HAND},
    {BACKUP_PAGE, 0, SL_REST},
    {BACKUP_PAGE, 0, SL_BACKUPS},
    {BACKUP_PAGE, 0, SL_BACKING_UP},
    {SET_PAGE, SP_CARD, SL_REST},
    {SET_ABOUT, 0, SL_REST},
    {SET_LICENSES, 0, SL_REST},
};
#define SL_PAGE_COUNT ((int)(sizeof(SL_PAGES) / sizeof(SL_PAGES[0])))

/* The page a row's action opens, as action() opens it; false for an action that opens none, or opens a sheet, the
 * keypad, a network's or a library's own page, which are not Settings rows. */
static bool sl_target(int a, int v, int *page, int *id) {
    *id = 0;
    switch (a) {
    case A_PAGE:
        *page = v;
        return true;
    case A_CUSTOM_HOME:
        *page = CUSTOM_HOME;
        return true;
    case A_CUSTOM_MUSIC:
        *page = CUSTOM_MUSIC;
        return true;
    case A_FN_PAGE:
        *page = FN_CHOICE;
        *id = v;
        return true;
    case A_LANGUAGE_PAGE:
        *page = LANGUAGE_PAGE;
        return true;
    case A_KEYBOARD_PAGE:
        *page = KEYBOARD_PAGE;
        return true;
    case A_SAVER_PAGE:
        *page = SAVER_PAGE;
        return true;
    case A_LOGO_PAGE:
        *page = LOGO_PAGE;
        return true;
    case A_DOUBLE_PAGE:
        *page = DOUBLE_PAGE;
        return true;
    case A_SCREEN_OFF:
        *page = SCREEN_OFF_PAGE;
        return true;
    case A_DARWIN:
        *page = darwin_board() || !dac_board() ? DARWIN : CONVERTER_PAGE;
        return true;
    case A_FILTERS:
        *page = FILTERS;
        return true;
    case A_SOUND_PAGE:
        *page = SOUND_PAGE;
        *id = v;
        return true;
    case A_SOUND_PRESETS:
        *page = SOUND_PRESETS;
        *id = v;
        return true;
    case A_PARAM_BAND: /* a band's page, each the first's with its own number; from PARAM_KEYPAD on, the keypad */
        *page = BAND_PAGE;
        return v < PARAM_KEYPAD;
    case A_ORGANIZE_OPEN:
        *page = ORGANIZE_PAGE;
        return true;
    case A_SEPARATORS_OPEN:
        *page = SEPARATORS_PAGE;
        *id = v;
        return true;
    case A_UNSPLIT_OPEN:
        *page = UNSPLIT_PAGE;
        return true;
    case A_SCAN_LIST_OPEN:
        *page = SCAN_LIST_PAGE;
        return true;
    case A_FOLDER_OPEN:
        *page = FOLDERS_PAGE;
        return v < 0;
    case A_WIFI_PAGE:
        *page = WIFI_PAGE;
        return true;
    case A_BT_PAGE:
        *page = BT_PAGE;
        return true;
    case A_BT_PAIRED:
        *page = BT_DEVICE;
        return true;
    case A_BT_RECEIVER:
        *page = BT_RECEIVER;
        return true;
    case A_SERVICE_PAGE:
        if (v >= 0 && v < SERVICES) {
            *page = SERVICE_PAGE;
            *id = v;
            return true;
        }
        if (v > SE_PAGE && v < SE_PAGE + SP_COUNT) { /* one of settings_map.c's (D456) */
            *page = SET_PAGE;
            *id = v - SE_PAGE;
            return true;
        }
        *page = v == WS_OPEN                     ? WIFI_SYNC_PAGE
                : v == WS_DETAILS                ? WIFI_SYNC_DETAILS
                : v >= WS_COMPUTER && v < PK_ACT ? WIFI_SYNC_COMPUTER
                : v == PK_OPEN                   ? PICK_PAGE
                                                 : -1;
        return *page >= 0;
    default:
        return false;
    }
}
/* The few actions of a row with a chevron or a value that open no page of the list: a sheet, a keypad or the keyboard, a
 * page with no rows (a network's), or a library's own pages, which are a computer's music. */
static bool sl_elsewhere(int a, int v) {
    return a == A_UPDATE_ASK || a == A_USB_TRANSFER || a == A_BACKUP_OPEN || a == A_WIFI_NET || (a == A_PARAM_BAND && v >= PARAM_KEYPAD) ||
           (a == A_SERVICE_PAGE && (v == PK_ADDRESS || v >= PK_LIB));
}
#define SL_REACHED_MAX 128
static struct {
    int page, id;
} sl_reached[SL_REACHED_MAX];
static int sl_reached_count;
static bool sl_is_reached(int page, int id) {
    for (int i = 0; i < sl_reached_count; i++)
        if (sl_reached[i].page == page && sl_reached[i].id == id)
            return true;
    return false;
}

/* What the stand-ins hold rather than Oasis's own words (their networks, devices, computers, backups, files, pictures,
 * pins, playlists and presets), written as the kind of thing they are, "<Wi-Fi network>", on the page that shows them:
 * a guide names the kind, never the stand-in's example. Read from the stand-ins themselves, before anything is drawn. */
#define SL_DATA_MAX 256
static struct {
    int page;
    char text[160];
    const char *kind;
} sl_data[SL_DATA_MAX];
static int sl_data_count;
static bool sl_broken; /* a limit below met, or a drop-down's choice out of its range: the list is not whole */
static void sl_data_add(int page, const char *text, const char *kind) {
    if (!text || !text[0])
        return;
    if (sl_data_count == SL_DATA_MAX) {
        fprintf(stderr, "OASIS_SETTINGS_LIST more stand-in words than SL_DATA_MAX\n");
        sl_broken = true;
        return;
    }
    sl_data[sl_data_count].page = page;
    snprintf(sl_data[sl_data_count].text, sizeof(sl_data[0].text), "%s", text);
    sl_data[sl_data_count++].kind = kind;
}
static const char *sl_word(const char *s) {
    for (int i = 0; s && i < sl_data_count; i++)
        if (sl_data[i].page == route.page && !strcmp(sl_data[i].text, s))
            return sl_data[i].kind;
    return s;
}
static void sl_data_read(void) {
    char text[200];
    if (oasis_wifi) {
        OasisWifiNet nets[OASIS_WIFI_NETS];
        oasis_wifi->set_on(true);
        int n = oasis_wifi->networks(nets, OASIS_WIFI_NETS);
        for (int i = 0; i < n; i++)
            sl_data_add(WIFI_PAGE, nets[i].ssid, "<Wi-Fi network>");
        oasis_wifi_demo_reset();
    }
    if (oasis_bt) { /* every device, paired or found, its page headed by its name; and the codecs of a link */
        static const int BT_PAGES[] = {BT_PAGE, BT_DEVICE, BT_RECEIVER};
        OasisBtDevice devices[2 * OASIS_BT_DEVICES];
        char codecs[OASIS_BT_CODECS][OASIS_BT_CODEC];
        oasis_bt->set_on(true);
        oasis_bt->scan(true);
        int n = oasis_bt->paired(devices, OASIS_BT_DEVICES);
        n += oasis_bt->found(devices + n, OASIS_BT_DEVICES);
        for (int i = 0; i < n; i++)
            for (int k = 0; k < 3; k++)
                sl_data_add(BT_PAGES[k], devices[i].name, "<Bluetooth device>");
        for (int i = 0; i < n; i++)
            if (devices[i].paired && !devices[i].sends) {
                oasis_bt->connect(devices[i].mac);
                break;
            }
        int c = oasis_bt->codecs(codecs, OASIS_BT_CODECS);
        for (int i = 0; i < c; i++)
            sl_data_add(BT_DEVICE, codecs[i], "<codec>");
        oasis_bt->receive(true);
        oasis_bt->receive_tick(); /* a phone playing, which has codecs */
        c = oasis_bt->receiver_codecs(codecs, OASIS_BT_CODECS);
        for (int i = 0; i < c; i++)
            sl_data_add(BT_RECEIVER, codecs[i], "<codec>");
        oasis_bt->receive(false);
        oasis_bt_demo_reset();
    }
    if (oasis_wifisync) {
        WifiSyncComputer list[WIFI_SYNC_COMPUTERS];
        int n = oasis_wifisync->computers(list, WIFI_SYNC_COMPUTERS);
        for (int i = 0; i < n; i++) {
            sl_data_add(WIFI_SYNC_PAGE, list[i].name, "<computer>");
            sl_data_add(WIFI_SYNC_COMPUTER, list[i].name, "<computer>");
        }
    }
    if (oasis_shared) {
        SharedLibrary libs[SHARED_FOUND];
        int n = oasis_shared->libraries(libs, SHARED_FOUND);
        for (int i = 0; i < n; i++)
            sl_data_add(PICK_PAGE, libs[i].name, "<computer>");
    }
    OasisBackup backups[8];
    int n = demo_backups_list(backups, 8, true);
    for (int i = 0; i < n; i++) { /* by its name where it has one, as its row has it (D458) */
        if (backups[i].label[0])
            backup_title(backups[i].label, text, sizeof(text));
        else
            backup_when(&backups[i], text, sizeof(text));
        sl_data_add(BACKUP_PAGE, text, "<backup>");
    }
    sl_data_add(SET_CLOCK, SL_PLACE, "<place>");
    LibCopy copies[8];
    char title[200], artist[200];
    for (int group = 0; (n = lib->duplicate_group(group, title, sizeof(title), artist, sizeof(artist), copies, 8)); group++)
        for (int k = 0; k < n; k++)
            sl_data_add(DUPLICATES_PAGE, copies[k].where, "<file>");
    static char pictures[PICTURES_MAX][LIB_FOLDER_NAME];
    n = lib->card_pictures("Bootlogo", pictures, PICTURES_MAX);
    for (int i = 0; i < n; i++)
        sl_data_add(LOGO_PAGE, pictures[i], "<picture>");
    for (int i = 0; i < oasis.pin_count; i++)
        sl_data_add(CUSTOM_HOME, item_name(oasis.pins[i]), "<Home pin>");
    n = lib->count(LIST_PLAYLISTS, -1);
    for (int i = 0; i < n; i++)
        sl_data_add(REORDER_PLAYLISTS, item_name((Item){ITEM_PLAYLIST, lib->at(LIST_PLAYLISTS, -1, i)}), "<playlist>");
    const char *curve;
    for (int i = 0; (curve = lib->sound_builtin(i)); i++)
        sl_data_add(SOUND_PRESETS, curve, "<built-in curve>");
    static char presets[SOUND_PRESETS_MAX][SOUND_PRESET_NAME];
    for (int kind = 0; kind < SOUND_KINDS; kind++) {
        n = lib->sound_presets(kind, presets, SOUND_PRESETS_MAX);
        for (int i = 0; i < n; i++)
            sl_data_add(SOUND_PRESETS, presets[i], "<preset>");
    }
}

/* The writer: a row a line, each written once, as first drawn. */
#define SL_ROWS_MAX 4096
static char *sl_written[SL_ROWS_MAX];
static int sl_written_count;
static char sl_section[96];
static const char *const SL_ENDS[] = {"none", "chevron", "switch", "value", "check", "two", "three", "drop", "grip"};
static void sl_field(const char *s, bool last) {
    for (; s && *s; s++)
        fputc(*s == '\t' || *s == '\n' || *s == '\r' ? ' ' : *s, rows_out);
    fputc(last ? '\n' : '\t', rows_out);
}
static void rows_row(const char *end, const char *name, const char *under, const char *first, const char *choices) {
    if (!rows_out || drawing_preview)
        return;
    const char *page = sl_word(heading());
    char section[160] = ""; /* a count in a heading, "4 OF 6", is the player's own: "<count> OF <count>" */
    for (const char *s = sl_section; *s && strlen(section) < sizeof(section) - 8;) {
        size_t at = strlen(section);
        if (isdigit((unsigned char)*s)) {
            snprintf(section + at, sizeof(section) - at, "<count>");
            while (isdigit((unsigned char)*s))
                s++;
        } else
            section[at] = *s++, section[at + 1] = 0;
    }
    name = sl_word(name);
    char key[512];
    snprintf(key, sizeof(key), "%s\t%s\t%s", page, section, name);
    for (int i = 0; i < sl_written_count; i++)
        if (!strcmp(sl_written[i], key))
            return;
    if (sl_written_count == SL_ROWS_MAX) {
        fprintf(stderr, "OASIS_SETTINGS_LIST more rows than SL_ROWS_MAX\n");
        sl_broken = true;
        return;
    }
    sl_written[sl_written_count++] = strdup(key);
    sl_field(sl_player->key, false);
    sl_field(page, false);
    sl_field(section, false);
    sl_field(end, false);
    sl_field(name, false);
    sl_field(sl_word(under), false);
    sl_field(sl_word(first), false);
    sl_field(choices, true);
}
static void rows_grow(const char *title, const char *sub, int end, bool on, const char *value, int a, int v) {
    int page, id;
    if (!rows_out || drawing_preview)
        return;
    bool leads = sl_target(a, v, &page, &id);
    if (!leads && (end == END_CHEVRON || end == END_VALUE) && !sl_elsewhere(a, v)) {
        fprintf(stderr, "OASIS_SETTINGS_LIST %s: '%s' on '%s' does something the list does not know: action %d, %d\n", sl_player->key,
                title, heading(), a, v);
        sl_broken = true;
    }
    if (leads && !sl_is_reached(page, id)) {
        if (sl_reached_count == SL_REACHED_MAX) {
            fprintf(stderr, "OASIS_SETTINGS_LIST more pages led to than SL_REACHED_MAX\n");
            sl_broken = true;
        } else
            sl_reached[sl_reached_count++] = (__typeof__(sl_reached[0])){page, id};
    }
    rows_row(SL_ENDS[end], title, sub, end == END_SWITCH ? (on ? "on" : "off") : value, "");
}
static void rows_drop(const char *title, const char *said, const char *const *options, int n, int chosen) {
    char choices[1024] = "";
    if (chosen < 0 || chosen >= n) {
        fprintf(stderr, "OASIS_SETTINGS_LIST %s: choice %d of %d\n", title, chosen, n);
        sl_broken = true;
        return;
    }
    for (int i = 0; i < n; i++) {
        size_t at = strlen(choices);
        if (snprintf(choices + at, sizeof(choices) - at, "%s%s", i ? "|" : "", T(options[i])) >= (int)(sizeof(choices) - at)) {
            fprintf(stderr, "OASIS_SETTINGS_LIST %s: its choices longer than the room for them\n", title);
            sl_broken = true;
            return;
        }
    }
    rows_row("drop", title, said, T(options[chosen]), choices);
}
static void rows_text(const char *name, const char *first) { rows_row("text", name, NULL, first, ""); }
static void rows_section(const char *s) { snprintf(sl_section, sizeof(sl_section), "%s", s); }
/* Whether a row's place in the source is reported: as a row is written, never for a page kept as a picture. */
static bool rows_seen(void) { return rows_out && !drawing_preview; }

/* The other side of the list: every setting Settings' own search knows of on this player (settings_find.c), by the facts
 * the interface makes for it, as they are now. On stderr, once each time the facts have changed, for
 * tools/settings-list.sh to hold the list to: "KNOWN", its page's heading, the heading over it ("" for none, or one
 * that changes), its name and its key. */
static char sl_find_page[FIND_PAGES][64];
static void sl_known(void) {
    static Findable all[FIND_MAX];
    static SetFacts f, was;
    static bool said;
    set_facts(&f);
    if (said && !memcmp(&f, &was, sizeof(f)))
        return;
    said = true;
    was = f;
    int n = find_all(&f, all, FIND_MAX);
    if (n == FIND_MAX) {
        fprintf(stderr, "OASIS_SETTINGS_LIST more settings known than FIND_MAX\n");
        sl_broken = true;
    }
    for (int i = 0; i < n; i++) {
        char *page = sl_find_page[all[i].page];
        if (!page[0]) { /* as the search opens it */
            Route here = route;
            find_go(all[i].page);
            snprintf(page, sizeof(sl_find_page[0]), "%s", heading());
            route = here;
            depth = 0;
            pending = false;
        }
        fprintf(stderr, "KNOWN\t%s\t%s\t%s\t%s\n", page, all[i].caps, all[i].title, all[i].key);
    }
}

bool oasis_settings_list(FILE *out) {
    const SlPlayer *p = sl_player;
    if (!p)
        return false;
    if (!organize_start) {
        fputs("OASIS_SETTINGS_LIST not built by tools/settings-list.sh: a new setup's Organize is not in it\n", stderr);
        return false;
    }
    lib->play_setting_set(PLAY_REMOTE, p->remote ? 1 : -1);
    if ((lib->play_setting(PLAY_DRE) >= 0) != p->dre) {
        fprintf(stderr, "OASIS_SETTINGS_LIST %s: the demo's converter %s DRE, the table says otherwise\n", p->key,
                p->dre ? "has no" : "has");
        return false;
    }
    oasis_last_sync = parity_last_sync; /* every player alone (session.c, ls_start); no sync yet at rest */
    if (p->radios) { /* after oasis_init(): wireless_sonix.c's oasis_wireless_start, and session.c after it */
        oasis_wifi_demo_reset();
        oasis_bt_demo_reset();
        oasis_services_demo_reset();
        oasis_wifisync_demo_reset();
        oasis_shared_demo_reset();
        sl_services = oasis_services_demo;
        sl_services.get = sl_service_get;
        sl_wifi = oasis_wifi_demo;
        sl_wifi.get = sl_wifi_get;
        sl_wifi.networks = sl_wifi_networks;
        sl_bt = oasis_bt_demo;
        sl_bt.found = sl_bt_found;
        sl_shared = oasis_shared_demo;
        sl_shared.libraries = sl_shared_libraries;
        oasis_wifi = &sl_wifi;
        oasis_bt = &sl_bt;
        oasis_services = &sl_services;
        oasis_clock_auto_get = test_clock_auto_get;
        oasis_clock_auto_set = test_clock_auto_set;
        oasis_wifisync = &oasis_wifisync_demo;
        oasis_shared = &sl_shared;
    }
    sl_data_read();
    Model rest = oasis;
    rows_out = out;
    int drawn = 0;
    for (int i = 0; i < SL_PAGE_COUNT; i++) {
        if (SL_PAGES[i].page != SETTINGS && !sl_is_reached(SL_PAGES[i].page, SL_PAGES[i].id)) {
            fprintf(stderr, "UNREACHED\t%d\tpage %d id %d\n", i, SL_PAGES[i].page, SL_PAGES[i].id); /* fails it if by all five */
            continue;
        }
        sl_state(SL_PAGES[i].state, true);
        depth = 0;
        route = (Route){SL_PAGES[i].page, SL_PAGES[i].id, 0, 0, 0};
        modal = NONE;
        drop_open = DROP_NONE;
        notice[0] = 0;
        clock_draft_live = false;
        sl_section[0] = 0;
        render();
        drawn++;
        sl_known();
        oasis = rest;
        sl_state(SL_PAGES[i].state, false);
    }
    rows_out = NULL;
    bool listed = !sl_broken;
    for (int r = 0; r < sl_reached_count; r++) {
        bool found = false;
        for (int i = 0; i < SL_PAGE_COUNT; i++)
            found = found || (SL_PAGES[i].page == sl_reached[r].page && SL_PAGES[i].id == sl_reached[r].id);
        if (!found) {
            fprintf(stderr, "OASIS_SETTINGS_LIST %s: a row leads to page %d id %d, which is not in SL_PAGES\n", p->key,
                    sl_reached[r].page, sl_reached[r].id);
            listed = false;
        }
    }
    printf("OASIS_SETTINGS_LIST %s pages=%d rows=%d\n", p->key, drawn, sl_written_count);
    return listed;
}
