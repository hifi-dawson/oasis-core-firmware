/* A dev session on the RS2 II: Oasis with the card's music, real playback, the
 * case's buttons and the volume wheel, for as long as the user wants it.
 * Sonix build only.
 *
 * The installed player is paused, not stopped (stopping it makes sonix_launch
 * reboot the unit). The display lease grabs the touchscreen and every button
 * device, so nothing done here reaches the paused player when it resumes, and
 * its guardian hands everything back on Exit, on a three-second hold of the
 * power key, when this process hangs or dies, or at the session's limit. */
#ifdef OASIS_SONIX
#include "session.h"
#include "data_root.h"
#include "charger.h"
#include "card.h"
#include "fds.h"
#include "wireless.h"
#include "touch_pressure.h"
#include "device.h"
#include "pd_watch.h"
#include "update.h"
#include "update_online_sonix.h"
#include "version.h"
#include "settings_copy.h"
#include "organize_start.h"
#include "firmware_file.h"
#include "screenshot_file.h"
#include "backup.h"
#include "card_format.h"
#include "card_check.h"
#include "card_tidy.h"
#include "oasis_sync.h"
#include "prefs.h"
#include "status_light.h"
#include "log_card.h"
#include "volume_output.h"
#include "output_follow.h"
#include "look_owed.h"
#include "last_sync.h"
#include "clock_ask.h"
#include "clock_place.h"
#include "usb_release.h"
#include "battery_voltage.h"
#include "power_hold.h"
#include "button_press.h"
#include "power_reason.h"
#include <pthread.h>
#include <sys/sysinfo.h>
#include "display_lease.h"
#include "lib.h"
#include "sonix_glue.h"
#include "ui.h"
#include <sys/statvfs.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <linux/fs.h>
#include <sys/ioctl.h>
#include <sys/reboot.h>
#include <dirent.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "src/gui/shell/gui.h"
#include "src/system/audio/alsa-controls.h"
#include "src/system/audio/audio.h"
#include "src/system/audio/headset.h"
#include "src/system/audio/usbaudio.h"
#include "src/system/audio/usbdac.h"
#include "src/system/core/config.h"
#include "src/system/device/axpcharge.h"
#include "src/system/device/chargescreen.h"
#include "src/system/device/clock.h"
#include "src/system/device/firmware.h"
#include "src/system/device/led.h"
#include "src/system/device/power.h"
#include "src/system/device/pwmbacklight.h"
#include "src/system/device/sysinfo.h"
#include "src/system/device/system.h"
#include "src/system/device/usb.h"
#include "src/system/playback/device_state.h"
/* D357: the RS2 II's volume law, in a Sonix that has it. The F28's (f28-oasis) has not: its limit's floor stays
 * VOLUME_LIMIT_MIN, which is LIB_LIMIT_LEAST, as on every player but the RS2 II with HiBy 1.3's card. */
#if __has_include("src/system/audio/darwinvol.h")
#define OASIS_SONIX_DARWINVOL 1
#endif

/* The card and Oasis's folder on it: /mnt/sd_0 on the HiBys, /mnt/mmc on the M1 Plus (device.h, D200). */
#define CARD (oasis_card_root())
static const char *data_dir(void) {
    static char dir[48];
    if (!dir[0])
        snprintf(dir, sizeof(dir), "%s/.oasis", CARD);
    return dir;
}
#define DATA (data_dir())
/* A path under one of them, for a call that copies it or is done with it at once: four kept in turn. */
static const char *under(const char *root, const char *tail) {
    static char paths[4][160];
    static unsigned next;
    char *out = paths[next++ % 4];
    snprintf(out, sizeof(paths[0]), "%s%s", root, tail);
    return out;
}
/* Alone (D72): what is Oasis's own on the player, what belongs to the card on
 * it, and with no card that in memory. */
#define ALONE_HOME OASIS_DATA_ROOT "/oasis" /* /data/oasis on the F28 (D276) */
#define NO_CARD_DATA "/tmp/oasis-nocard"
#define CARD_CHECK_MS 1000
#define CARD_GONE_MS 4000 /* the card lent: how long the computer must be gone before it comes back (D223) */
#define CARD_READ_EVERY 4 /* checks, as Sonix's supervisor reads it every 4 s */
#define CARD_TRIES 5      /* a second apart: mdev is still making the node on the first */
/* USB transfer (D73), across a start again: to lend the card at the top, it has
 * just come back, and the computer on this cable has been asked about. */
#define LEND_ENV "OASIS_LEND_CARD"
#define LEND_SECOND "2" /* its value for the second slot's card (D411) */
#define RETURNED_ENV "OASIS_CARD_RETURNED"
#define ASKED_ENV "OASIS_CARD_ASKED"
/* Sync with Oasis (D224): the request's "written", from the start that lends the card to the one it comes back to. */
#define SYNC_ENV "OASIS_SYNC_REQUEST"
/* Format card (D292): what to make and the card confirmed, for the start that formats it. */
#define FORMAT_ENV "OASIS_FORMAT_CARD"
#define SYNC_FOLDERS_MAX 64 /* as many as a folder scan takes (lib_sonix.c); more, and the whole look */
/* A look for changes cut short as the card went to the computer, or not yet begun: owed, whole, when it comes back,
 * whatever a sync says it changed (D224). */
#define LOOK_ENV "OASIS_LOOK_OWED"
#define SYNC_QUIET_MAX 8 /* folders a sync changed, read again quietly; more, and covers are made ahead */
static bool look_waiting; /* the loop has one due that has not started */
static bool look_kept;    /* the card's mark that one is owed (D325) is this start's to take away, once it is read */
static void look_owed_note(void) {
    LibScan run;
    lib->scan_state(&run);
    if (look_waiting || (run.running && run.kind != SCAN_BOOKS)) {
        setenv(LOOK_ENV, "1", 1);
        puts("OASIS_SYNC a look for changes is cut short: owed when the card comes back");
    }
}
/* The card about to be lent: owed on the card itself, for a player that restarts before what came is read (D325). What
 * is kept in the environment for that goes with the restart, and so did the whole look. */
static void look_owed_keep(void) {
    if (!oasis_no_card && !oasis_card_problem)
        printf("OASIS_LOOK owed on the card: %d\n", look_owed_mark(DATA));
}
#define BOOKS_FOLDER (under(CARD, "/Audiobooks")) /* AUDIOBOOKDB_FOLDER */
static char queue_file[64]; /* DATA/queue.txt, set as a session starts */
bool oasis_restart;
bool oasis_power_off_wanted;
static bool settings_back; /* came back from the card at this start (D108) */
static char restored_from[32]; /* a backup restored at this start, when it was made (D153) */
static bool backup_offer_due;  /* a fresh start, with a backup on the card to offer */
static uint32_t plays_counted_at; /* as SonixOS's interface did, or Most played stops growing (D113) */
bool oasis_firmware_wanted;
bool oasis_reset_wanted;
static char firmware_path[600];
#define FIRMWARE_FAILED ALONE_HOME "/firmware-failed"
#define CARD_FORMATTED ALONE_HOME "/card-formatted" /* what a format made, told after the restart that ends it (D333) */
/* The backlight's files, in the folder the player's row names (D276): backlight_pwm0 on the HiBys. */
static const char *backlight_file(const char *name) {
    static char path[112];
    snprintf(path, sizeof(path), "%s%s", oasis_backlight_dir(), name);
    return path;
}
/* The panel's power, as Sonix drives it (power.c): 4 powers the panel and the
 * touch controller down, 0 brings them back, and the backlight follows. */
#define FB_BLANK "/sys/class/graphics/fb0/blank"
#define SCREEN_ON_SETTLE_US 60000 /* Sonix's: a brightness written while the panel re-inits can be lost */
#define LIGHT_WAIT_MS 500 /* a woken panel that keeps its own picture is lit then, flip or not (D211) */
#define IDLE_WAIT_MS 50 /* the session loop's longest wait with the screen lit and nothing moving (D234) */
#define IDLE_AFTER_MS 150 /* nothing drawn, touched or pressed for this long: still */
#define SESSION_SECONDS (8 * 3600)
#define STALL_MS 20000
#define POWER_HOLD_EXIT_MS 3000
#define CLOCK_CHECK_MS 60000
#define BATTERY_TEST_FILE "/tmp/oasis-test-battery" /* "percent millivolts", to try the empty battery */
/* The Fn slider: a slide that springs back reports a press and a release
 * this close together, and counts once; one that stays where it was put
 * counts once when it gets there and once when it is slid back. */
#define FN_SETTLE_MS 350
#define FN_HELD_MS 800      /* with an action for the held slider: as SonixOS */
/* A skip key held is a seek, as in Sonix (system.c): after half a second, five
 * seconds every quarter second, moving a scrub position the screen follows;
 * the one real seek happens on the release. Let go sooner, it skips. The keys
 * send no autorepeat, so the steps are timed here. */
#define SEEK_HOLD_MS 500
#define SEEK_REPEAT_MS 250
#define SELECT_HOLD_MS 550 /* Play held on Pocket's selection: the row's menu, after as long as a finger's hold (D258) */
#define SEEK_STEP_SECONDS 5.0
/* Standby (D51), as Sonix does it (power.c): suspend to RAM once the screen has
 * been dark this long with nothing playing ([power] standby_mem_seconds, 60
 * unless set, never under 15). Not with a cable in, nor with Wi-Fi or
 * Bluetooth up: Sonix parks those itself, and it is paused. An attempt that
 * fails, or a sleep that keeps ending at once, is not tried again until the
 * screen has been on. The power key wakes it, and its press turns the screen
 * on; the headphone remote is not listened to for a moment after. */
#define STANDBY_MIN_SECONDS 15
#define STANDBY_RETRY_MS 30000
#define STANDBY_INSTANT_WAKES 3
#define REMOTE_SETTLE_MS 1500
/* The battery (D53), as Sonix reads and answers it (topbar.c, lowbattery.c):
 * a poll four times a second, a new charge reading acted on once it has come
 * back the same three polls running (the PMIC's readings wobble as the panel
 * powers up); a notice at 5 %, again only after a charge past 10 %; and when
 * it is empty -- 1 % or under, the cell under 3.6 V, three readings five
 * seconds apart -- a ten-second countdown, the screen on, then the session
 * ends, so Sonix switches the player off its own way. A cable in calls it off.
 * Sonix is paused, so the session also drives the status LED and keeps its
 * charge limit asserted; the LED goes back as it was when the session ends.
 * Which LED, and how it stood, is status_light.c's (D279). */
#define BATTERY_POLL_MS 250
#define CHARGE_SETTLE_POLLS 3
#define LOW_CHECK_MS 5000
#define LOW_WARN_PERCENT 5
#define LOW_WARN_AGAIN_PERCENT 10
#define EMPTY_PERCENT 1
#define EMPTY_READINGS 3
#define EMPTY_MAX_MV 3600
#define EMPTY_COUNTDOWN_S 10
/* The USB-C port's two audio roles (D55, D56). Out: a DAC or USB-C headphones
 * on the port, the player their host, playback following them as Sonix's
 * once-a-second poll has it (usbaudio.h); and, as in Sonix, what plays is
 * paused when the output carrying it is unplugged, the jacks included. In:
 * DAC mode, the player a sound card for a computer (usbdac.h). Its gadget
 * takes the one controller from ADB's, so leaving it binds ADB's back, and
 * the guardian does the same on any other way out. */
#define ADB_UDC "/sys/kernel/config/usb_gadget/adb_demo/UDC"
#define DAC_GADGET "/sys/kernel/config/usb_gadget/android0"
#define DAC_UDC DAC_GADGET "/UDC"
#define DAC_OUTPUT_MS 40

/* md-rotary-knob is the M1 Plus's wheel, volume up and down a detent (D200); absent on the HiBys. */
static const char *const KEY_DEVICES[] = {"md-gpio-keys", "jz adc keyboard", "sa-ring-keys", "earpods_adc", "md-rotary-knob"};
#define KEY_DEVICE_COUNT 5
/* And the row's own, where it names one: the F28's gpio-keys (D276). */
#define KEY_SLOTS (KEY_DEVICE_COUNT + 1)

typedef struct {
    int touch, keys[KEY_SLOTS], key_count;
    lv_indev_t *pointer;
    bool screen_off, power_down, leaving;
    bool power_woke; /* the power key's press lit the screen: its letting go does nothing more (D234) */
    uint32_t power_pressed; /* that press, for how long the screen took to light from it */
    bool fn_pending, locked; /* a slide not yet acted on; the buttons locked */
    bool fn_held_done;       /* the slider held did its own thing: letting go does nothing */
    DoubleClick twice;       /* a first press of the double-click button, waiting for a second (button_press.h) */
    int skip_key;            /* the button a skip or seek began on: skip says which way */
    int volume_key, volume_direction; /* a button set to the volume: its hold repeats */
    uint32_t volume_at, volume_step_at; /* when it went down, and its last step: timed repeats, on the R1 */
    int lock_logged; /* the locked buttons already logged this dark spell (D52) */
    uint32_t power_at, active_at; /* the last touch, key or wheel turn */
    uint32_t fn_at;
    int skip; /* the skip key held, or 0 */
    bool seeked; /* and it has moved the scrub position */
    bool skip_remote; /* that skip came from the headphone remote: the track's, never Pocket's selection (D258) */
    bool skip_moved;  /* held with a selection showing, it moved the selection rather than seeking (D258) */
    int play_select_key;     /* Play pressed with a selection showing: opened at its release, its menu if held (D258) */
    uint32_t play_select_at; /* when it counts as held */
    uint32_t seek_at; /* when it next steps */
    int lit; /* raw backlight while the screen is on */
    int remote; /* the headphone remote among keys, or -1 */
    uint32_t played_at; /* the last pass with music playing */
    uint32_t standby_ms, standby_tried_at, remote_quiet_until;
    bool standby_blocked, standby_off; /* for this dark spell; for the session */
    bool alarm_woke;                   /* the last sleep ended at its own alarm, nothing since (D296) */
    int instant_wakes;
    const char *standby_why; /* the reason last logged for not sleeping */
    const char *standby_busy; /* the card being written, which holds standby off (D63) */
    uint32_t shown_wait;      /* the screen lit at, until its first frame is out (D63) */
    rs2ii_preview_surface_t *surface; /* the lease's, while the loop runs */
    bool light_wait;                  /* a woken panel that keeps its own picture: lit at its second flip (D211, D219) */
    bool light_second_asked;          /* the frame for that second flip asked for */
    unsigned light_panned;            /* the guardian's flips when it woke */
    uint32_t light_due;               /* lit then even with no flip */
    uint32_t battery_at, playback_led_at, low_at, empty_at;
    int charge_candidate, charge_polls, charge_settled, percent_shown; /* -1 until read */
    int volume_level; /* as the status line last said it, -1 before (D146) */
    bool low_warned;
    uint32_t card_at;
    int card_checks, card_tries; /* to read it; to mount the one just put in */
    uint32_t second_at;
    int second_checks, second_tries; /* the same for the second slot's (D411) */
    bool card_back; /* Take the card back was pressed (D73) */
    uint32_t cable_gone_at; /* the card lent: when the computer was first seen gone, 0 while it is there (D223) */
    PowerHold power_hold; /* the power menu and the hold that brings it up (D76, D385) */
    uint32_t clock_at;
    uint32_t began_at;  /* D83 */
    bool boot_proven;
    uint32_t idle_from, idle_active_seen; /* on the boot clock, for the auto power-off (D114) */
    int low_readings, empty_left; /* seconds of the countdown left, 0 none */
    int charge_applied, light_applied; /* the Power settings as last written, -1 not yet (D54) */
    int usb_was, jack_was; /* the outputs a second ago, -1 before the first look (D55) */
} Session;

static uint32_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
/* The same clock whole: now_ms() comes round again after 49 days. */
static long long mono_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static int read_number(const char *path) {
    FILE *f = fopen(path, "r");
    int v = -1;
    if (f) {
        if (fscanf(f, "%d", &v) != 1)
            v = -1;
        fclose(f);
    }
    return v;
}
static bool write_text(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (!f)
        return false;
    bool ok = fputs(text, f) >= 0;
    return !fclose(f) && ok; /* a sysfs write's answer comes at the close */
}
static bool write_number(const char *path, int v) {
    FILE *f = fopen(path, "w");
    if (!f)
        return false;
    bool ok = fprintf(f, "%d", v) > 0;
    return !fclose(f) && ok;
}

/* The backlight: HiBy's backlight class, or where the kernel has none, the Shanling M1 Plus, the PWM channel Sonix's
 * pwmbacklight.c drives (0..100), which has nothing to read back: the level last set is kept, -1 before (D202). */
static int pwm_level = -1;
static int backlight_max(void) {
    return pwmbacklight_applies() ? (int)pwmbacklight_max() : read_number(backlight_file("max_brightness"));
}
static int backlight_now(void) { return pwmbacklight_applies() ? pwm_level : read_number(backlight_file("brightness")); }
static bool backlight_set(int raw) {
    if (!pwmbacklight_applies())
        return write_number(backlight_file("brightness"), raw);
    pwmbacklight_set(raw);
    pwm_level = raw;
    return true;
}
/* The highest level Oasis sets: the driver's own, or one below it where the player's row keeps the
 * backlight pulsed (D165). */
static int backlight_top(void) {
    int max = backlight_max();
    return max > 1 && oasis_device()->backlight_pulsed ? max - 1 : max;
}
static int backlight_level(int raw) {
    int top = backlight_top();
    return top > 0 && raw > top ? top : raw;
}
/* The backlight as a percentage of its range, read back from the driver. */
static Session *live;
static bool brightness_unsaved; /* with no SonixOS to keep it, Oasis does (D86) */
static int brightness_get(void) {
    int max = backlight_top(), raw = backlight_now();
    if (max <= 0 || raw < 0)
        return -1;
    return raw >= max ? 100 : (raw * 100 + max / 2) / max;
}
static bool brightness_set(int percent) {
    int max = backlight_top();
    if (max <= 0)
        return false;
    if (percent < 5)
        percent = 5;
    if (percent > 100)
        percent = 100;
    int raw = (max * percent + 50) / 100;
    if (raw < 1)
        raw = 1;
    if (!backlight_set(raw) || backlight_now() != raw)
        return false;
    if (live) {
        live->lit = raw;
        brightness_unsaved = true;
    }
    return true;
}
/* Not at every step of a slider, which would be a write of the settings file each. */
static void brightness_save(void) {
    if (!oasis_alone || !brightness_unsaved)
        return;
    brightness_unsaved = false;
    config_set_int("screen", "brightness", live->lit);
    config_save();
    printf("OASIS_BRIGHTNESS kept %d\n", live->lit);
}
/* Alone, what the user last set is what the next start comes back to (D86, D89). The
 * volume only writes when a level has moved; SonixOS calls it from its status bar's poll. */
static void levels_save(void) {
    brightness_save();
    if (oasis_alone)
        volume_profile_persist();
}
/* Alone, with a card that can take it (D108). */
static void settings_keep(void) {
    if (oasis_alone && !oasis_no_card && !oasis_card_problem)
        settings_copy_keep(DATA);
}
/* Backups (D153): alone, with a card that can take them, into "Oasis Backups" at its top. */
static BackupPlaces backup_places(void) {
    return (BackupPlaces){ALONE_HOME, OASIS_DATA_ROOT "/device_config.ini", CARD, oasis_device()->product, oasis_update_state.running};
}
static bool backup_allowed(void) { return oasis_alone && !oasis_no_card && !oasis_card_problem && !oasis_card_lent; }
/* One thing at a time in Oasis Backups, whoever asks (D460): the interface's thread for a backup, or a computer's connection
 * for one to be taken in. oasis_backup_busy says so, taken only by backup_hold and let go only by backup_release. A take-in
 * looks at all the computer staged, as many files as it likes, and has the card flushed, so none waits for one to end but
 * the backup before an update or a firmware, and that wait_ms at most: the interface's thread is the one waiting. */
static pthread_mutex_t backup_mu = PTHREAD_MUTEX_INITIALIZER;
static bool backup_taking; /* held for a take-in */
#define BACKUP_BEFORE_WAIT_MS 2000
static bool backup_hold(bool take_in, uint32_t wait_ms) {
    for (uint32_t from = now_ms();; usleep(20000)) {
        pthread_mutex_lock(&backup_mu);
        bool ours = !oasis_backup_busy, taking = backup_taking;
        if (ours) {
            oasis_backup_busy = 1;
            backup_taking = take_in;
        }
        pthread_mutex_unlock(&backup_mu);
        if (ours || !taking || now_ms() - from >= wait_ms)
            return ours;
    }
}
static void backup_release(void) {
    pthread_mutex_lock(&backup_mu);
    oasis_backup_busy = 0;
    backup_taking = false;
    pthread_mutex_unlock(&backup_mu);
}
static void *backup_thread(void *arg) {
    int kind = (int)(intptr_t)arg;
    setpriority(PRIO_PROCESS, 0, 10);
    BackupPlaces p = backup_places();
    bool ok = backup_make(&p, kind, oasis.backup_library, time(NULL), NULL, 0);
    if (ok && kind == BACKUP_DAILY)
        backup_prune(&p, BACKUP_DAILY, 7);
    oasis_backup_ok = ok;
    oasis_backup_ended++;
    backup_release();
    return NULL;
}
static bool backup_start(int kind) {
    if (!backup_allowed() || !backup_hold(false, 0))
        return false;
    pthread_t t;
    if (pthread_create(&t, NULL, backup_thread, (void *)(intptr_t)kind)) {
        backup_release();
        return false;
    }
    pthread_detach(t);
    return true;
}
static bool backup_now_asked(void) { return backup_start(BACKUP_MANUAL); }
/* Once a day, the first time the clock says a new one, out of a scan's way; the last 7 kept. */
static void backup_daily_poll(void) {
    static int done_day = -1;
    LibScan scan;
    if (!oasis.backup_daily || oasis_backup_busy || !backup_allowed())
        return;
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    if (t.tm_year + 1900 < 2025 || t.tm_yday == done_day) /* a clock not set says nothing of days */
        return;
    lib->scan_state(&scan);
    if (scan.running)
        return;
    BackupPlaces p = backup_places();
    if (backup_made_today(&p, now) || backup_start(BACKUP_DAILY))
        done_day = t.tm_yday;
}
/* Before an update or a firmware flash, in place: what comes next may not keep them. The last 3 kept. None while another is
 * being made, or a take-in goes on past its wait. */
static void backup_before(int kind) {
    if (!backup_allowed() || !backup_hold(false, BACKUP_BEFORE_WAIT_MS))
        return;
    BackupPlaces p = backup_places();
    if (backup_make(&p, kind, oasis.backup_library, time(NULL), NULL, 0))
        backup_prune(&p, kind, 3);
    backup_release();
}
/* A computer's, over Wi-Fi sync (D460), on its connection's thread: moved from .oasis-sync/backups into Oasis Backups. */
static bool backup_take_asked(const char *name, char *why, size_t size) {
    if (!backup_hold(true, 0)) {
        snprintf(why, size, "%s", BACKUP_MAKING);
        return false;
    }
    bool ok = false;
    if (backup_allowed()) {
        BackupPlaces p = backup_places();
        ok = backup_take_in(&p, name, why, size);
    } else
        snprintf(why, size, "%s", BACKUP_NOT_NOW);
    backup_release();
    return ok;
}
static int backups_listed(OasisBackup *out, int max, bool keep_named) {
    if (oasis_no_card)
        return 0;
    BackupPlaces p = backup_places();
    return keep_named ? backup_list_named(&p, out, max) : backup_list(&p, out, max);
}
static bool backup_delete_asked(const char *name) {
    BackupPlaces p = backup_places();
    return backup_allowed() && backup_delete(&p, name);
}
/* The end of the log on the card too, while that is asked for (D115): the one in Oasis's own
 * folder goes with the settings partition if that is ever erased. */
static void log_keep(void) {
    static off_t kept_size = -1;
    struct stat st;
    if (!oasis_alone || !oasis.log_to_card || oasis_no_card || oasis_card_problem)
        return;
    /* The last start's log kept beside this one, once a start (D299): a player forced off by its power key
     * leaves no other trace, and this one would be written over it within 30 s. */
    static bool rotated;
    if (!rotated) {
        rotated = true;
        int r = log_card_rotate(DATA, LOG_CARD_ROTATED);
        if (r)
            printf(r > 0 ? "OASIS_LOG the last start's is kept as %s\n" : "OASIS_LOG the last start's could not be kept as %s\n",
                   LOG_CARD_PREVIOUS);
    }
    fflush(NULL);
    /* Only when there is more to keep, and out of the card's cache at once: a freeze gives no warning. */
    if (fstat(STDOUT_FILENO, &st) || st.st_size == kept_size)
        return;
    kept_size = st.st_size;
    char keep[256];
    snprintf(keep, sizeof(keep), "tail -c 200000 /tmp/oasis.log > %s/oasis-log.txt.part && mv -f %s/oasis-log.txt.part "
             "%s/oasis-log.txt && sync", DATA, DATA, DATA);
    if (system(keep))
        puts("OASIS_LOG could not be kept on the card");
}
static int battery_level(void);
/* Why the player last went off and what started it, as the power chip has it (D386): what a forced power-off or a start
 * that hung leaves behind, when no log of Oasis's could. Read only; a player whose chip cannot be asked (the F28) says so. */
static void power_reason_note(void) {
    uint8_t reg;
    int off_reg = axpcharge_reg_read(POWER_REASON_OFF_REG, &reg) ? reg : -1;
    int on_reg = axpcharge_reg_read(POWER_REASON_ON_REG, &reg) ? reg : -1;
    char off[200], on[200];
    printf("OASIS_POWER_LAST off=%s; on=%s\n", power_reason_off(off, sizeof(off), off_reg), power_reason_on(on, sizeof(on), on_reg));
}
/* A line every five minutes, so that the log says how long the player went on and how it was doing,
 * which a freeze cannot say for itself (D120). Called every 30 seconds. */
static void alive_note(Session *s) {
    static int passes;
    struct sysinfo info;
    if (++passes % 10 || sysinfo(&info))
        return;
    printf("OASIS_ALIVE up_s=%ld dark=%d playing=%d free_kb=%lu battery=%d\n", (long)info.uptime, s->screen_off, lib->playing(),
           (unsigned long)(info.freeram * info.mem_unit / 1024), battery_level());
}
static void screen(Session *s, bool on) {
    if (on == !s->screen_off)
        return;
    if (!on) {
        oasis_saver_raise();
        int raw = backlight_now();
        if (raw > 0)
            s->lit = raw;
    }
    /* What the panel and the backlight answered, and how long they took: looked
     * into while a screen lit with no picture during a scan is (D63). */
    uint32_t t0 = now_ms();
    bool panel, light;
    s->light_wait = false;
    if (on) {
        panel = write_number(FB_BLANK, 0);
        /* The F28's: unblanked, its controller sends nothing more, and every pan still says yes (D264). */
        if (oasis_device()->lcd_restart_on_wake)
            printf("OASIS_LCD_RESTART ok=%d\n", rs2ii_display_restart_lcd());
        /* Sonix's wait for a brightness written as the panel comes up; none where it is lit only after the panel's
         * first frames, below (D234). */
        if (!(oasis_device()->panel_keeps_picture && s->surface))
            usleep(SCREEN_ON_SETTLE_US);
        /* The M1 Plus's panel keeps its own picture and is sent each frame: powered up, it shows noise until the
         * first one reaches it, a flash of static under a backlight lit now (D211). It is lit at the guardian's
         * second flip instead (light_after_frame, D219), the frame asked for below bringing the first. With no loop left to see
         * that flip (the session ending), it is lit now, as elsewhere. */
        if (oasis_device()->panel_keeps_picture && s->surface) {
            s->light_wait = true;
            s->light_second_asked = false;
            s->light_panned = s->surface->panned;
            s->light_due = now_ms() + LIGHT_WAIT_MS;
            light = true;
        } else
            light = backlight_set(backlight_level(s->lit > 0 ? s->lit : 40));
    } else {
        light = backlight_set(0);
        panel = write_number(FB_BLANK, 4);
    }
    s->screen_off = !on;
    oasis_screen_dark = !on;
    s->active_at = now_ms();
    s->shown_wait = on ? s->active_at : 0; /* the first frame after it is logged */
    s->standby_busy = NULL;                 /* what holds standby off is told once a dark spell */
    printf("OASIS_SCREEN_WRITE %s panel=%d light=%d ms=%u\n", on ? "on" : "off", panel, light, now_ms() - t0);
    if (on) {
        oasis_wireless_park(false); /* the radios standby took down come back with the screen */
        oasis_dirty = true; /* the guardian shows the frame drawn since */
        lv_obj_invalidate(lv_screen_active());
        s->standby_blocked = false; /* a fresh dark spell may try again */
        s->alarm_woke = false;
        s->lock_logged = 0;
        s->instant_wakes = 0;
        s->standby_why = NULL;
    }
    printf("OASIS_SCREEN %s backlight=%d%s\n", on ? "on" : "off", backlight_now(), s->light_wait ? " lit_at_second_flip" : "");
}
/* A woken panel that keeps its own picture (D211): lit once the guardian has flipped to two frames since, or after
 * LIGHT_WAIT_MS without, so that a refused flip cannot leave it dark. Lit at the first, a flash of the panel's noise
 * was still seen on the unit (November 12): the frame for a second flip is asked for as the first is out (D219). */
static void light_after_frame(Session *s) {
    if (!s->light_wait)
        return;
    unsigned flips = s->surface ? s->surface->panned - s->light_panned : 0;
    if (flips == 1 && !s->light_second_asked) {
        s->light_second_asked = true;
        oasis_dirty = true;
        lv_obj_invalidate(lv_screen_active());
    }
    bool flipped = flips >= 2;
    if (!flipped && (int32_t)(now_ms() - s->light_due) < 0)
        return;
    s->light_wait = false;
    backlight_set(backlight_level(s->lit > 0 ? s->lit : 40));
    printf("OASIS_SCREEN_LIT backlight=%d ms=%u from_key_ms=%u%s\n", backlight_now(), now_ms() - s->active_at,
           s->power_pressed ? now_ms() - s->power_pressed : 0, flipped ? "" : " no_flip");
    s->power_pressed = 0;
}

/* Whether a process of this name is running (Bluetooth's daemon). */
static bool running(const char *name) {
    DIR *d = opendir("/proc");
    bool found = false;
    for (struct dirent *e; d && !found && (e = readdir(d));) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9')
            continue;
        char path[300], comm[32] = "";
        snprintf(path, sizeof(path), "/proc/%s/comm", e->d_name);
        FILE *f = fopen(path, "r");
        if (f) {
            found = fgets(comm, sizeof(comm), f) && !strncmp(comm, name, strlen(name));
            fclose(f);
        }
    }
    if (d)
        closedir(d);
    return found;
}
/* Whether Wi-Fi's interface is up. On the R1 it is there only while Wi-Fi is on; the AP80 Pro Max's
 * cywdhd keeps it from boot, down while Wi-Fi is off (D183), so its flags are asked, not its being there. */
static bool wifi_up(void) {
    FILE *f = fopen("/sys/class/net/wlan0/flags", "r");
    unsigned flags = 0;
    bool up = f && fscanf(f, "%x", &flags) == 1 && (flags & 1); /* IFF_UP */
    if (f)
        fclose(f);
    return up;
}
/* Whether a computer holds the USB port: a controller a host has configured. The M1 Plus's power supplies never say
 * a cable is in, and its PMIC sees no power from a computer's port (D316), so there this is the only sign of one. */
static bool usb_host_configured(void) {
    DIR *d = opendir("/sys/class/udc");
    bool found = false;
    for (struct dirent *e; d && !found && (e = readdir(d));) {
        if (e->d_name[0] == '.')
            continue;
        char path[300], state[32] = "";
        snprintf(path, sizeof(path), "/sys/class/udc/%s/state", e->d_name);
        FILE *f = fopen(path, "r");
        if (f) {
            found = fgets(state, sizeof(state), f) && !strncmp(state, "configured", 10);
            fclose(f);
        }
    }
    if (d)
        closedir(d);
    return found;
}
/* Why the player may not sleep now, or NULL: Sonix's conditions (power.c), and a computer on the port (D316). */
static bool ws_up; /* Wi-Fi sync's, below */
static const char *standby_refused(void) {
    if (usb_vbus_present())
        return "a USB cable is plugged in";
    if (usb_host_configured())
        return "a computer is on the USB port";
    if (wifi_up())
        return "Wi-Fi is on";
    if (running("bluetoothd"))
        return "Bluetooth is on";
    return NULL;
}
/* The boot clock counts the time asleep, as the one the rest of this file goes by does not. */
static uint32_t boot_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_BOOTTIME, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
static void wake_alarm(long seconds) {
    FILE *f = fopen("/sys/class/rtc/rtc0/wakealarm", "w");
    if (!f)
        return;
    fputs("0", f); /* the kernel will not take a new one over one pending */
    fclose(f);
    if (seconds <= 0 || !(f = fopen("/sys/class/rtc/rtc0/wakealarm", "w")))
        return;
    fprintf(f, "+%ld", seconds);
    fclose(f);
}
/* Asleep, nothing else would be awake to do these: to switch off when the time is up, and to look
 * at the battery, or a flat cell only resets (D114, the times as power.c has them). */
static long standby_wake_after(Session *s) {
    long best = 0;
    if (oasis_alone && oasis.auto_off_minutes > 0) {
        uint32_t idle = boot_ms() - s->idle_from, limit = (uint32_t)oasis.auto_off_minutes * 60000u;
        best = idle < limit ? (long)((limit - idle) / 1000) + 5 : 5;
    }
    int percent = battery_level();
    if (percent >= 0 && !usb_vbus_present()) {
        long check = percent <= 5 ? 20 * 60 : percent <= 15 ? 60 * 60 : 4 * 60 * 60;
        if (!best || check < best)
            best = check;
    }
    return best;
}
/* Suspend to RAM, Sonix's sequence step for step (power.c suspend_to_ram): a
 * real stop of the audio, waited for (a paused track comes back where it was);
 * the output parked and the remote's bias off, so nothing is heard as the
 * power goes; the clock and the card's files safe, as the card loses power;
 * then `mem`, which returns at the wake. */
static void standby(Session *s) {
    uint32_t dark_s = (now_ms() - s->active_at) / 1000;
    s->standby_tried_at = now_ms();
    s->alarm_woke = false;
    /* The battery as each sleep begins, so that a night's log says what each sleep cost (D296). */
    sync_battery_from_sysfs();
    printf("OASIS_STANDBY start dark_s=%u battery=%d mv=%d\n", dark_s, battery_level(), read_battery_millivolts());
    lib_sonix_save_queue(queue_file);
    oasis_prefs_flush();
    if (!audio_suspend_freeze(3000)) {
        puts("OASIS_STANDBY skipped: the audio did not stop");
        return;
    }
    if (oasis_device()->converter_on_while_asleep) {
        /* The M1 Plus's board muted and left powered, not powered down as the park would (D316): that power cycle
         * with the panel blanked froze it within a few wakes (D350). Otherwise as the park: the last wake's re-init
         * waited for, and the re-init begun, so the next wake's unmutes the board. */
        alsa_wait_output_reinit();
        alsa_suspend_mute();
        puts("OASIS_STANDBY converter kept powered, muted");
        alsa_output_reinit_begin();
    } else {
        audio_park_output_before_suspend();
    }
    headset_suspend_prepare();
    clock_remember();
    long wake_after = standby_wake_after(s);
    wake_alarm(wake_after);
    if (wake_after)
        printf("OASIS_STANDBY wakes itself in %ld s\n", wake_after);
    /* The log on the card as the player goes to sleep (D299): one that never wakes then says so itself. */
    log_keep();
    sync();
    struct timespec before, after;
    clock_gettime(CLOCK_BOOTTIME, &before);
    FILE *f = fopen("/sys/power/state", "w");
    int rc = -1, err = errno;
    if (f) {
        fputs("mem", f);
        rc = fclose(f);
        err = errno;
    }
    /* --- awake from here, or never asleep --- */
    clock_gettime(CLOCK_BOOTTIME, &after);
    wake_alarm(0);
    headset_suspend_finish();
    audio_start_output_reinit_after_resume(); /* before any play: the first after a sleep needs it */
    clock_resync();
    clock_place_keep();
    s->remote_quiet_until = now_ms() + REMOTE_SETTLE_MS;
    s->active_at = s->standby_tried_at = now_ms(); /* a full wait before the next */
    s->idle_active_seen = s->active_at; /* waking is not being used */
    unsigned slept = (unsigned)(after.tv_sec - before.tv_sec);
    if (!f) {
        printf("OASIS_STANDBY off: /sys/power/state will not open (%s)\n", strerror(err));
        s->standby_off = true;
    } else if (rc) {
        printf("OASIS_STANDBY failed (%s): not again while the screen stays dark\n", strerror(err));
        s->standby_blocked = true;
    } else if (slept < 2 && ++s->instant_wakes >= STANDBY_INSTANT_WAKES) {
        printf("OASIS_STANDBY woke at once %d times: not again while the screen stays dark\n", s->instant_wakes);
        s->standby_blocked = true;
    } else {
        /* Woken by its own alarm (to look at the battery, or to switch off), with nobody there: back to sleep
         * after STANDBY_RETRY_MS rather than a full wait (D296). A key, a touch or music since puts the full
         * wait back (standby_if_idle). */
        s->alarm_woke = wake_after > 0 && slept + 2 >= (unsigned long)wake_after;
        printf("OASIS_STANDBY awake after_s=%u%s\n", slept, s->alarm_woke ? " by_alarm" : "");
        if (slept >= 2)
            s->instant_wakes = 0;
    }
}
/* Each pass with the screen dark: sleep once it has been quiet long enough. */
static void standby_if_idle(Session *s) {
    uint32_t now = now_ms();
    /* Music keeps it awake, as in Sonix, and so does the card being written:
     * a scan, or covers being made (D63), or a computer syncing it over Wi-Fi (D297). The wait starts again after
     * any of them. */
    const char *busy = lib_sonix_busy();
    if (!busy && ws_up && wifi_sync_holds())
        busy = "a computer is syncing over Wi-Fi";
    if (lib->playing() || busy)
        s->played_at = now;
    if (busy && busy != s->standby_busy && s->screen_off && oasis.standby)
        printf("OASIS_STANDBY waits: %s\n", busy);
    s->standby_busy = busy;
    if (!s->screen_off || !oasis.standby || s->standby_off || s->standby_blocked)
        return;
    uint32_t quiet_since = (int32_t)(s->played_at - s->active_at) > 0 ? s->played_at : s->active_at;
    /* After a wake by its own alarm, nothing since: only the retry's wait (D296). */
    if (s->alarm_woke && quiet_since != s->standby_tried_at)
        s->alarm_woke = false;
    uint32_t wait = s->alarm_woke ? 0 : s->standby_ms;
    if (now - quiet_since < wait || now - s->standby_tried_at < STANDBY_RETRY_MS)
        return;
    /* Oasis's own radios first, taken down as Sonix's power.c parks them, not as the user's choice:
     * once they are down, the next try finds nothing in the way. Back at the next screen on. And
     * Bluetooth's chip unpowered if it is off and still powered (D296). */
    oasis_wifi_keep_up = ws_up && usb_vbus_present(); /* Wi-Fi sync on the charger: reachable there (D297) */
    oasis_wireless_park(true);
    oasis_bluetooth_rest("for standby");
    const char *why = standby_refused();
    if (why) {
        if (why != s->standby_why) /* each reason once */
            printf("OASIS_STANDBY waits: %s\n", why);
        s->standby_why = why;
        s->standby_tried_at = now;
        return;
    }
    s->standby_why = NULL;
    standby(s);
}

/* Whether the charger says the charge is done: the battery's status "Full" (the M1 Plus's AXP2101 says so). */
static bool battery_says_full(void) {
    char status[24] = "";
    FILE *f = fopen("/sys/class/power_supply/battery/status", "r");
    if (!f)
        return false;
    bool got = fgets(status, sizeof(status), f) != NULL;
    fclose(f);
    return got && !strncmp(status, "Full", 4);
}
/* The battery's level, -1 when there is none. The gauge's, as Sonix reads it; or, on a row whose gauge cannot be
 * believed, the level worked out from the voltage (D365): the M1 Plus's AXP2101 says 100 % from 4.35 V down to about
 * 4.2 V, so a night off the cable still read full. Read many times a second by the battery's poll: the estimate takes
 * a reading every five seconds, on a clock that runs on through a sleep. */
int oasis_battery_level(void) {
    if (oasis_device()->battery_from_voltage) {
        static BatteryVoltage voltage;
        static bool begun;
        if (!begun) {
            battery_voltage_init(&voltage);
            begun = true;
        }
        struct timespec t;
        clock_gettime(CLOCK_BOOTTIME, &t);
        long long now = (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
        if (voltage.at_ms >= 0 && now - voltage.at_ms < BATTERY_VOLTAGE_EVERY_MS)
            return voltage.shown;
        int before = voltage.shown;
        bool supplied = read_battery_charging(), full = supplied && battery_says_full();
        int shown = battery_voltage_feed(&voltage, read_battery_millivolts(), supplied, full, now);
        if (shown != before)
            printf("OASIS_BATTERY_VOLTAGE percent=%d mv=%d smoothed=%d cable=%d full=%d\n", shown, read_battery_millivolts(),
                   (int)voltage.mv, supplied, full);
        return shown;
    }
    const char *text = read_battery_percent();
    return text && text[0] >= '0' && text[0] <= '9' ? atoi(text) : -1;
}
static int battery_level(void) { return oasis_battery_level(); }
/* A low battery warned of, and an empty one handed back to Sonix to switch off. */
static void battery_low(Session *s, int percent, bool supplied) {
    uint32_t now = now_ms();
    int test_percent = -1, test_mv = -1;
    FILE *test = fopen(BATTERY_TEST_FILE, "r");
    if (test) {
        if (fscanf(test, "%d %d", &test_percent, &test_mv) == 2)
            percent = test_percent;
        else
            test_mv = -1;
        fclose(test);
    }
    const char *empty_text = oasis_alone ? "Battery empty: switching off in %d s" : "Battery empty: the session ends in %d s";
    /* A cable in with its charge held, for DAC mode or for heat, is the battery alone too (D513): it runs down, and is
     * warned of and ended at empty like any other. */
    bool on_battery = charger_on_battery(supplied, usb_vbus_present());
    if (s->empty_left) {
        if (!on_battery) {
            puts("OASIS_BATTERY_EMPTY called off: a cable is in");
            oasis_notice("Charging: the session goes on");
            s->empty_left = 0;
            s->low_readings = 0;
        } else if (now - s->empty_at >= 1000) {
            s->empty_at = now;
            if (--s->empty_left == 0) {
                puts(oasis_alone ? "OASIS_BATTERY_EMPTY switching off" : "OASIS_BATTERY_EMPTY ending the session for Sonix to switch off");
                oasis_power_off_wanted = oasis_alone;
                s->leaving = true;
            } else {
                char text[64];
                snprintf(text, sizeof(text), oasis_words(empty_text), s->empty_left);
                oasis_notice(text);
            }
        }
        return;
    }
    if (now - s->low_at < LOW_CHECK_MS)
        return;
    s->low_at = now;
    if (percent >= LOW_WARN_AGAIN_PERCENT)
        s->low_warned = false;
    if (percent < 0 || !on_battery) {
        s->low_readings = 0;
        return;
    }
    if (percent <= EMPTY_PERCENT) {
        int mv = test_mv >= 0 ? test_mv : read_battery_millivolts();
        if (mv >= EMPTY_MAX_MV) { /* not empty, whatever the gauge says */
            s->low_readings = 0;
            return;
        }
        if (++s->low_readings >= EMPTY_READINGS) {
            printf("OASIS_BATTERY_EMPTY percent=%d mv=%d: ending in %d s\n", percent, mv, EMPTY_COUNTDOWN_S);
            s->low_readings = 0;
            s->empty_left = EMPTY_COUNTDOWN_S;
            s->empty_at = now;
            screen(s, true);
            char text[64];
            snprintf(text, sizeof(text), oasis_words(empty_text), s->empty_left);
            oasis_notice(text);
        }
        return;
    }
    s->low_readings = 0;
    if (percent <= LOW_WARN_PERCENT && !s->low_warned) {
        s->low_warned = true;
        printf("OASIS_BATTERY_LOW percent=%d\n", percent);
        char text[48];
        snprintf(text, sizeof(text), oasis_words("Battery low: %d%%"), percent);
        oasis_notice(text);
    }
}
/* The outputs, once a second (D55): a USB DAC come or gone, and what plays
 * paused when the output carrying it goes, as Sonix's routing watcher does
 * (topbar.c): a jack only when it was the one in use. */
static void pause_unplugged(const char *what) {
    if (!lib->playing())
        return;
    printf("OASIS_UNPLUGGED %s: pausing\n", what);
    lib->toggle();
}
/* The USB-C port, a line each time it changes (D150): whether something is on it, the role it is set to, the supply
 * and the controller's state, so a computer's connection that drops can be told from the role being changed under
 * it. Type-C only: usbaudio.c traces the R1's TCS1421 itself. */
static void first_line(const char *path, char *out, size_t size) {
    FILE *f = fopen(path, "r");
    out[0] = 0;
    if (f) {
        if (!fgets(out, (int)size, f))
            out[0] = 0;
        fclose(f);
    }
    out[strcspn(out, "\r\n")] = 0;
}
static void port_trace(void) {
    static const char *const TYPE = "/sys/class/typec/port0/port_type";
    static char said[192];
    if (access(TYPE, F_OK))
        return;
    char type[64], state[32] = "-", line[192];
    first_line(TYPE, type, sizeof(type));
    DIR *d = opendir("/sys/class/udc");
    struct dirent *e;
    while (d && (e = readdir(d)))
        if (e->d_name[0] != '.') {
            char path[320];
            snprintf(path, sizeof(path), "/sys/class/udc/%s/state", e->d_name);
            first_line(path, state, sizeof(state));
            break;
        }
    if (d)
        closedir(d);
    snprintf(line, sizeof(line), "partner=%d type=%s vbus=%d udc=%s", access("/sys/class/typec/port0-partner", F_OK) == 0,
             type, usb_vbus_present(), state);
    if (strcmp(line, said)) {
        snprintf(said, sizeof(said), "%s", line);
        printf("OASIS_USB_PORT %s\n", line);
    }
}
/* The port held as the computer's device while it has the card (D223). Left in dual role, a Mac's port and this one
 * kept trading roles, the cable's power went with each trade, and the card came straight back. */
static void port_hold_sink(void) {
    static const char *const TYPE = "/sys/class/typec/port0/port_type";
    char type[64];
    if (access(TYPE, W_OK))
        return; /* the R1's TCS1421 has no such file; its port did not trade roles */
    first_line(TYPE, type, sizeof(type));
    if (strstr(type, "[sink]"))
        return;
    bool ok = write_text(TYPE, "sink");
    printf("OASIS_USB_PORT held as a device for the computer: %s\n", ok ? "sink" : "REFUSED");
}
/* The share offered only to a computer there this long, unbroken (D272). */
#define PD_STEADY_MS 3000
static void outputs_poll(Session *s) {
    if (!oasis_card_lent) /* the computer's while it has the card: no DAC to look for, no role to change (D223) */
        usbaudio_poll();
    port_trace();
    int usb = usbaudio_active() ? 1 : 0, jack = headphone_jack_state();
    if (s->usb_was == 1 && !usb)
        pause_unplugged("the USB-C DAC");
    else if (s->jack_was > JACK_NONE && jack == JACK_NONE && !usb) {
        char device[160];
        audio_get_output_device(device, sizeof(device));
        if (!device[0] || !strcmp(device, "default"))
            pause_unplugged(s->jack_was == JACK_BALANCED ? "the 4.4 mm jack" : "the 3.5 mm jack");
    }
    if (usb != s->usb_was) {
        char name[64] = "";
        if (usb)
            usbaudio_card_name(name, sizeof(name));
        if (usb && !name[0])
            snprintf(name, sizeof(name), "USB audio");
        oasis_output(name);
        printf("OASIS_USB_AUDIO %s%s\n", usb ? "in: " : "out", name);
        if (s->usb_was >= 0) {
            char text[96];
            snprintf(text, sizeof(text), oasis_words(usb ? "Playing through %s" : "USB audio unplugged"), name);
            oasis_notice(text);
        }
    }
    s->usb_was = usb;
    s->jack_was = jack;
    /* The volume, its limit and its saved level are those of the way out in use: the two sockets, USB-C and Bluetooth
     * each have their own (D389). Bluetooth's is also what lets the engine hand the player's volume to the headphones, or
     * take theirs (D255). What plays moves there with them (D485). */
    if (output_follow()) {
        static const char *const NAMES[VOLUME_OUTPUT_COUNT] = {"3.5 mm", "4.4 mm", "usb-c", "bluetooth"};
        printf("OASIS_VOLUME_PROFILE %s level=%d\n", NAMES[volume_profile_output()], get_volume_percent());
    }
}
/* DAC mode (D56), asked for by the USB DAC page. */
static char adb_udc[64]; /* the controller ADB's gadget was bound to */
static bool dac_set(bool on) {
    if (on && oasis_card_lent) /* the controller is the computer's reader */
        return false;
    if (!on) {
        usbdac_stop();
        if (adb_udc[0]) {
            /* Stopping hands the controller to Sonix's usb.c, which in this
             * process finds ADB "off" and binds its (empty) card reader in the
             * same gadget DAC mode used: off it, for ADB's to go back on. */
            bool freed = write_text(DAC_UDC, "\n");
            char value[80];
            snprintf(value, sizeof(value), "%s\n", adb_udc);
            bool ok = write_text(ADB_UDC, value);
            printf("OASIS_DAC off adb=%s reader_unbound=%d%s\n", adb_udc, freed, ok ? "" : " (not rebound)");
        }
        return true;
    }
    if (usbdac_is_active())
        return true;
    usb_release_take_back("DAC mode"); /* ADB's binding is read next, to be put back after (D317) */
    FILE *f = fopen(ADB_UDC, "r");
    if (f) { /* kept from the first time: ADB's may be unbound by now, and must still come back */
        char bound[64] = "";
        if (!fgets(bound, sizeof(bound), f))
            bound[0] = 0;
        fclose(f);
        bound[strcspn(bound, "\r\n")] = 0;
        if (bound[0])
            snprintf(adb_udc, sizeof(adb_udc), "%s", bound);
    }
    static bool queued; /* however the session ends: the audio gadget off the controller, ADB's back on */
    if (!queued && adb_udc[0]) {
        char value[80];
        snprintf(value, sizeof(value), "%s\n", adb_udc);
        queued = rs2ii_lease_restore_file(DAC_UDC, "\n") && rs2ii_lease_restore_file(ADB_UDC, value);
    }
    printf("OASIS_DAC on adb=%s restore=%d\n", adb_udc, queued);
    /* Sonix's usbdac writes no ids, so the computer met whatever the gadget last
     * held: the card reader's, or 0000:0000 on a new one (D75). The stock
     * firmware's, from its config.json and uac_device_config.sh. */
    mkdir(DAC_GADGET, 0755);
    write_text(DAC_GADGET "/idVendor", "0x32BB\n");
    write_text(DAC_GADGET "/idProduct", "0x0004\n");
    /* Sonix's 80 ms lags video by that much, unseen by the computer. The card will not go
     * below 2048 frames, 42 ms at 48 kHz, whatever is asked (D75). */
    if (oasis_device()->dac_output_ms) /* the player's own, over whatever was kept (D298) */
        config_set_int("usb", "dac_output_ms", oasis_device()->dac_output_ms);
    else if (!config_get_int("usb", "dac_output_ms", 0))
        config_set_int("usb", "dac_output_ms", DAC_OUTPUT_MS);
    return usbdac_start();
}
static void dac_get(OasisDac *out) {
    usbdac_state_t st;
    usbdac_get_state(&st);
    *out = (OasisDac){st.starting, st.active, st.streaming, st.dsd, st.sample_rate, ""};
    snprintf(out->error, sizeof(out->error), "%s", st.error);
}
static void update_relook(void) {
    update_look(CARD, &oasis_update_state);
}
/* An update on the card is told of once (update_news), so only where it is seen: the screen lit, no sheet, and
 * no screensaver, nothing else being told, such as what a sync did, which would take its place (D330). */
static bool update_news_due;
static void update_news_poll(Session *s) {
    if (!update_news_due || s->screen_off || !oasis_notice_free())
        return;
    update_news_due = false;
    update_relook(); /* after a Wi-Fi sync, and never under an open sheet, whose Install takes what was looked at */
    char news[80];
    update_news(&oasis_update_state, CARD, news, sizeof(news));
    if (news[0] && !oasis_update_news_seen) /* not a download already seen on Software update's own sheet (D336) */
        oasis_notice(news);
    oasis_update_news_seen = false;
}
/* The player's own update over Wi-Fi (D336 to D339): what the thread may know of the player, once a second, and what
 * it found told when it can be seen, as update_news is. A download whole is told by update_news itself, after a look. */
static bool online_found_due;
static void online_poll(Session *s) {
    static uint32_t polled;
    if (!oasis_online || now_ms() - polled < 1000)
        return;
    polled = now_ms();
    WifiSyncState ws;
    memset(&ws, 0, sizeof(ws));
    if (ws_up)
        wifi_sync_state(&ws);
    oasis_online_poll(!oasis_no_card && !oasis_card_problem && !oasis_card_lent && !ws.syncing, battery_level(),
                      read_battery_charging());
    int news = update_online_news();
    if (news == ONLINE_NEWS_DOWNLOADED)
        update_news_due = true;
    else if (news == ONLINE_NEWS_FOUND)
        online_found_due = true;
    if (online_found_due && !s->screen_off && oasis_notice_free()) {
        online_found_due = false;
        oasis_notice("An update is online: Settings › Software update");
    }
}
/* The R3 Pro II's charge current (D243): the MP2731 driver's own setting, in microamps. Its load script gives it 3 A;
 * 500 mA is Oasis's slower charge, as on the players whose PMIC charges. The driver may set its own figure again when
 * a cable goes in, so what it holds is read every few seconds and put back if it is not what is wanted. */
#define MP2731_CURRENT "/sys/class/power_supply/mp2731-charger/charge_control_limit"
#define MP2731_FULL_UA 3000000
#define MP2731_SLOW_UA 500000
static void charge_current_keep(bool said) {
    static uint32_t looked_at;
    uint32_t now = now_ms();
    if (!oasis_charge_slow_driver || (!said && now - looked_at < 5000))
        return;
    looked_at = now;
    int want = oasis.charge_slow ? MP2731_SLOW_UA : MP2731_FULL_UA, have = read_number(MP2731_CURRENT);
    if (have == want)
        return;
    bool done = write_number(MP2731_CURRENT, want);
    printf("OASIS_CHARGE_CURRENT %d from %d%s\n", want, have, done ? "" : " refused");
}
/* Oasis's charge switches (D54), written when they change. */
static void charge_apply(Session *s) {
    int want = (oasis.charge_limit ? 1 : 0) | (oasis.charge_slow ? 2 : 0);
    if (!oasis_charge_controls)
        return;
    if (want == s->charge_applied) {
        charge_current_keep(false);
        return;
    }
    s->charge_applied = want;
    if (oasis_charge_limit_only) { /* D238: the driver holds it from the percentage, given once */
        power_set_charge_limit(oasis.charge_limit ? 80 : 100);
        printf("OASIS_CHARGE_LIMIT %d\n", power_get_charge_limit());
        charge_current_keep(true);
        return;
    }
    charger_switches(oasis.charge_limit, oasis.charge_slow);
}
/* The status light (D54): on, off while the screen is dark, or off. Sonix's
 * LED code keeps a charge's red either way: the RS2 II's pattern, the R1's red LED (D279). The M1 Plus's one colour is
 * Oasis's own, with a charge's red in it too (D305); written again only when it changes. */
static void light_apply(Session *s) {
    int kind = oasis_device()->status_light, lit = status_light_lit(oasis.led_mode, s->screen_off);
    int want = kind == STATUS_LIGHT_RGB ? status_light_rgb(oasis.led_mode, s->screen_off, s->charge_settled) : lit;
    if (!oasis_led_control || want == s->light_applied)
        return;
    s->light_applied = want;
    if (kind == STATUS_LIGHT_PLAIN) { /* one plain LED, not Sonix's (D273) */
        write_text(STATUS_LIGHT_PLAIN_NODE, lit ? "1\n" : "0\n");
    } else if (kind == STATUS_LIGHT_RGB) {
        char value[16];
        snprintf(value, sizeof(value), "%d\n", want);
        write_text(STATUS_LIGHT_RGB_NODE, value);
        printf("OASIS_LIGHT %s rgb=%06x\n", want == STATUS_LIGHT_RGB_CHARGING ? "charging" : want ? "on" : "off", want);
        return;
    } else {
        led_set_enabled(lit);
    }
    printf("OASIS_LIGHT %s\n", lit ? "on" : "off");
}
/* The battery as Sonix's top bar polls it, and what follows from it. */
/* The volume in the status line (D146): the player's own level, so it follows the wheel, the buttons, a phone
 * over Bluetooth or AirPlay, and a DLNA controller alike. A read of a number in memory. */
static void volume_poll(Session *s) {
    int level = volume_shown(device_state_get_volume_percent());
    if (level != s->volume_level) {
        s->volume_level = level;
        oasis_volume_level(level);
    }
}
static void battery_poll(Session *s) {
    uint32_t now = now_ms();
    if (now - s->battery_at < BATTERY_POLL_MS)
        return;
    s->battery_at = now;
    sync_battery_from_sysfs();
    int percent = battery_level();
    bool supplied = read_battery_charging(); /* a cable supplying, the charge finished or not */
    /* The two ends of a charge are not one: the battery full, or held at the limit. */
    /* Nor is a charge the charger holds off, for the heat or for DAC mode (D513): a cable in, and no bolt. */
    bool done = supplied && percent >= 0 && (percent >= 100 || power_charging_held() || charger_holding());
    int charge = !supplied ? 0 : done ? 1 : 2;
    if (charge != s->charge_candidate) {
        s->charge_candidate = charge;
        s->charge_polls = 1;
    } else if (s->charge_polls < CHARGE_SETTLE_POLLS)
        s->charge_polls++;
    bool settled_changed = false;
    if (s->charge_settled < 0 || (s->charge_polls >= CHARGE_SETTLE_POLLS && s->charge_settled != charge)) {
        s->charge_settled = charge;
        settled_changed = true;
    }
    if (settled_changed || percent != s->percent_shown) {
        s->percent_shown = percent;
        oasis_battery(percent, s->charge_settled);
        led_set_charging(s->charge_settled == 2);
        led_set_on_charger(s->charge_settled != 0);
        if (settled_changed)
            printf("OASIS_BATTERY percent=%d charge=%d\n", percent, s->charge_settled);
    }
    if (now - s->playback_led_at >= 1000) { /* the colour of what plays: a second is soon enough */
        s->playback_led_at = now;
        outputs_poll(s);
        usbdac_state_t dac;
        usbdac_get_state(&dac);
        led_set_dac(dac.active, dac.streaming, dac.sample_rate);
        device_state_t state;
        device_state_get(&state);
        led_update_playback(state.status == AUDIO_STATUS_PLAYING, state.stream_sample_rate, false,
                            !state.live && audio_get_dsd_multiple() > 0);
    }
    charge_apply(s);
    light_apply(s);
    charger_dac_hold(oasis_dac_charge_control && !oasis.dac_charge && usbdac_is_active()); /* D513 */
    charger_poll(usb_vbus_present(), mono_ms()); /* the charger's figures, and the limit asserted again (D464) */
    battery_low(s, percent, supplied);
}

static int open_named(const char *want) {
    for (int i = 0; i < 8; i++) {
        char node[32], name[96] = {0};
        snprintf(node, sizeof(node), "/dev/input/event%d", i);
        int fd = open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0)
            continue;
        if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) >= 0 && !strcmp(name, want))
            return fd;
        close(fd);
    }
    return -1;
}

/* Sonix's Darwin settings as it saved them ([darwin] in its settings, which
 * it writes on every change and applies at boot), queued with the guardian
 * before Oasis changes anything: the board goes back to them before Sonix
 * resumes, whatever ends the session. The filter files are darwin.c's table. */
#define HM200 "/sys/devices/platform/jz-spi0.0/spi_master/spi0/spi0.0/"
static int sonix_darwin(const char *key) {
    FILE *f = fopen(OASIS_DATA_ROOT "/device_config.ini", "r");
    char line[256];
    bool in = false;
    int value = 0;
    while (f && fgets(line, sizeof(line), f)) {
        if (line[0] == '[')
            in = !strncmp(line, "[darwin]", 8);
        else if (in) {
            char name[64];
            int v;
            if (sscanf(line, " %63[a-z_] = %d", name, &v) == 2 && !strcmp(name, key))
                value = v;
        }
    }
    if (f)
        fclose(f);
    return value;
}
static void queue_darwin_restore(void) {
    static const char *const FILES[DARWIN_FILTERS] = {
        "default.bin", "linear_phase_sharp_rolloff.bin", "linear_phase_sharp_late_rolloff.bin",
        "linear_phase_short_ring.bin", "linear_phase_short_ring_late_rolloff.bin",
        "minimum_phase_sharp_rolloff.bin", "minimum_phase_sharp_late_rolloff.bin",
        "minimum_phase_short_ring.bin", "minimum_phase_short_ring_late_rolloff.bin", "0th_order_hold_nos.bin",
        "darwin_ultra.bin"};
    int filter = sonix_darwin("filter"), gain = sonix_darwin("gain"), dsd = sonix_darwin("dsd_gain");
    bool nos = sonix_darwin("nos") != 0;
    if (filter < 0 || filter >= DARWIN_FILTERS)
        filter = 0;
    char path[200];
    snprintf(path, sizeof(path), "/data/mnt/sd_0/filter/%s", FILES[filter]);
    if (access(path, F_OK))
        snprintf(path, sizeof(path), "/usr/resource/filter/%s", FILES[filter]);
    strcat(path, "\n");
    bool ok = rs2ii_lease_restore_file(HM200 "filter_path", path) &&
              rs2ii_lease_restore_file(HM200 "osr_bypass", nos ? "1\n" : "0\n") &&
              rs2ii_lease_restore_mixer("Gain Mode", gain >= 0 && gain < DARWIN_GAINS ? gain : 0) &&
              rs2ii_lease_restore_mixer("DSD Gain", dsd >= 0 && dsd < DARWIN_DSD_GAINS ? dsd : 0);
    printf("OASIS_DARWIN_RESTORE queued=%d filter=%d nos=%d gain=%d dsd=%d\n", ok, filter, nos, gain, dsd);
}
/* The touch panel's range, and the pointer, so a flip can turn the touch over too. */
static struct input_absinfo touch_x, touch_y;
static lv_indev_t *touch_pointer;
static void flip_touch(bool flipped) {
    if (!touch_pointer)
        return;
    if (flipped)
        oasis_touch_calibrate(touch_pointer, touch_x.maximum, touch_y.maximum, touch_x.minimum, touch_y.minimum);
    else
        oasis_touch_calibrate(touch_pointer, touch_x.minimum, touch_y.minimum, touch_x.maximum, touch_y.maximum);
}
/* The number Sonix shows: 0-50 on the RS2 II with HiBy 1.2's card, as stock; 0-100 with 1.3's (D357), and the
 * limit's floor that goes with it. */
static void volume_show(void) {
    oasis_volume_top = 100 / volume_step_scale();
#ifdef OASIS_SONIX_DARWINVOL
    oasis_volume_limit_least = volume_limit_least();
#endif
    oasis_volume(volume_shown(device_state_get_volume_percent()));
}
static void volume_step(int direction) {
    if (lineout_is_active()) /* the engine holds the line level (D193) */
        oasis_notice("Line out holds the volume");
    device_state_change_volume_percent(direction * volume_step_scale());
    volume_show();
}
/* Through the same call as the wheel, so a limit or line out holds for a finger too. */
static int volume_nudge(int delta) {
    if (lineout_is_active())
        oasis_notice("Line out holds the volume");
    device_state_change_volume_percent(delta * volume_step_scale());
    return volume_shown(device_state_get_volume_percent());
}
static void seek_step(Session *s) {
    device_state_t state;
    device_state_get(&state);
    if (state.live || state.progress_total_secs <= 0) /* nothing to move along */
        return;
    device_state_scrub_by(s->skip == KEY_NEXTSONG ? SEEK_STEP_SECONDS : -SEEK_STEP_SECONDS);
    s->seeked = true;
}
static void skip_release(Session *s) {
    int code = s->skip;
    s->skip = 0;
    s->skip_key = 0;
    if (s->seeked) {
        double at = 0;
        device_state_scrub_active(&at);
        device_state_scrub_commit();
        printf("OASIS_SEEK %s to=%.0f\n", code == KEY_NEXTSONG ? "forward" : "back", at);
    } else if (s->skip_moved) { /* the hold moved the selection, a row a step: nothing more at the release (D258) */
    } else if (!s->locked) {
        oasis_key_remote = s->skip_remote;
        oasis_key(code == KEY_NEXTSONG ? OASIS_KEY_NEXT : OASIS_KEY_PREV);
        oasis_key_remote = false;
    }
    s->seeked = false;
    s->skip_remote = s->skip_moved = false;
}
/* The date and time (D77), through Sonix's clock.c: it holds the zone, the RTC
 * and the time last seen. */
static void clock_read(OasisClock *out) {
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    *out = (OasisClock){clock_is_set(), t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min,
                        clock_utc_offset_minutes(), clock_dst_enabled(), clock_use_24h(), "", ""};
    snprintf(out->zone, sizeof(out->zone), "%s", clock_place_chosen_zone()); /* D410 */
    snprintf(out->place, sizeof(out->place), "%s", clock_place_chosen_name());
}
static bool clock_write(const OasisClock *in) {
    clock_set_auto(false); /* already so with Wi-Fi, where Set is offered only by hand (D393); without, the zone is the one set here */
    if (!in->zone[0]) { /* a place has its own (D410) */
        clock_set_utc_offset_minutes(in->offset_minutes);
        clock_set_dst(in->dst);
    }
    clock_set_use_24h(in->use_24h);
    bool ok = clock_place_set(in->year, in->month, in->day, in->hour, in->minute);
    printf("OASIS_CLOCK set %04d-%02d-%02d %02d:%02d utc%+d dst=%d place=%s ok=%d\n", in->year, in->month, in->day, in->hour,
           in->minute, in->offset_minutes, in->dst, in->zone[0] ? in->zone : "none", ok);
    return ok;
}
static void clock_place_write(const char *zone, const char *name) {
    clock_place_choose(zone, name);
    printf("OASIS_CLOCK place %s (%s)\n", zone[0] ? zone : "none", name);
}
static void clock_hours(bool use_24h) {
    clock_set_use_24h(use_24h);
    printf("OASIS_CLOCK 24-hour=%d\n", use_24h);
}
/* Set automatically (D393): the time and the zone from the network, by Sonix's clock.c. It finds both on a thread of its
 * own and says so through a hook; clock_poll() puts the zone in force, here, as that is not for two threads at once. */
static volatile bool clock_news;
static void clock_heard(void) { clock_news = true; }
static bool clock_online(void) {
    OasisWifi w;
    if (!oasis_wifi)
        return false;
    oasis_wifi->get(&w);
    return w.state == WIFI_CONNECTED && w.ip[0];
}
static void clock_auto_read(OasisClockAuto *out) {
    out->on = clock_auto_enabled();
    snprintf(out->zone, sizeof(out->zone), "%s", clock_zone_name());
}
static void clock_auto_write(bool on) {
    clock_place_auto(on);
    bool asked = on && clock_online() && clock_network_sync_now();
    printf("OASIS_CLOCK automatic=%d asked=%d\n", on, asked);
}
static void clock_auto_poll(void) {
    static ClockAsk ask;
    static uint32_t polled;
    if (clock_news) {
        clock_news = false;
        bool moved = clock_poll();
        clock_place_keep(); /* by Oasis's own table, which may be newer (D410) */
        printf("OASIS_CLOCK from the network: zone=%s moved=%d\n", clock_zone_name(), moved);
        oasis_clock_changed();
    }
    if (!oasis_clock_auto_get || now_ms() - polled < 5000)
        return;
    polled = now_ms();
    bool running = false, ok = false;
    unsigned ended = clock_network_sync_result(&running, &ok);
    ClockAskNow now = {.automatic = clock_auto_enabled(), .online = clock_online(), .running = running,
                       .time_known = ended && ok, .zone_known = clock_zone_automatic()};
    struct timespec up;
    clock_gettime(CLOCK_MONOTONIC, &up);
    if (clock_ask_due(&ask, &now, up.tv_sec))
        printf("OASIS_CLOCK asking the network again (%d): %s\n", ask.tries, clock_network_sync_now() ? "asked" : "could not");
}
/* Suspends lose wall-clock time: put back from the RTC, and the time noted now and then. */
static void clock_tick(Session *s) {
    uint32_t now = now_ms();
    if (now - s->clock_at < CLOCK_CHECK_MS)
        return;
    s->clock_at = now;
    clock_resync();
    clock_place_keep(); /* a rule is written out a year at a time, or a spell of its own has ended (D410) */
    if (oasis_alone)
        clock_remember();
}
/* What the boot script reads (D83, docs/FLASH-PLAN.md). Up a minute, or ended on
 * purpose, this start was not a failed one; and a file asks for SonixOS next time. */
#define BOOT_TRIES ALONE_HOME "/boot-tries"
#define BOOT_SKIP ALONE_HOME "/boot-skip"
#define BOOT_PROVEN_MS 60000
static void boot_proven(Session *s) {
    if (!oasis_alone || s->boot_proven || now_ms() - s->began_at < BOOT_PROVEN_MS)
        return;
    s->boot_proven = true;
    unlink(BOOT_TRIES);
    update_proven(); /* a new version has shown it starts (D107) */
    puts("OASIS_BOOT up a minute");
}
/* The log is in memory and grows for as long as Oasis runs (D83). Opened to append,
 * so emptying it is all it takes; what a crash leaves is always at its end. */
#define LOG_LIMIT (1024 * 1024)
static void log_limit(void) {
    struct stat st;
    if (!oasis_alone || fstat(STDOUT_FILENO, &st) || !S_ISREG(st.st_mode) || st.st_size < LOG_LIMIT)
        return;
    fflush(NULL);
    if (!ftruncate(STDOUT_FILENO, 0))
        printf("OASIS_LOG began again at %lld bytes\n", (long long)st.st_size);
}
/* The power menu (D76): off, or the launcher's restart at the end of the program,
 * asking the boot script for SonixOS first if that was the choice (D83). */
static void power_choice(int how) {
    printf("OASIS_POWER chose %s\n", how == OASIS_POWER_OFF ? "off" : how == OASIS_POWER_SONIXOS ? "SonixOS" : "restart");
    if (how == OASIS_POWER_SONIXOS) {
        int fd = open(BOOT_SKIP, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
        if (fd >= 0)
            close(fd);
        else
            printf("OASIS_POWER could not ask for SonixOS: %s\n", strerror(errno));
    }
    oasis_power_off_wanted = how == OASIS_POWER_OFF;
    live->leaving = true;
}
/* Left alone and silent for the time chosen: off, as from the power menu (D114). */
static void auto_off_poll(Session *s) {
    if (!oasis_alone)
        return;
    uint32_t now = boot_ms();
    LibScan scan;
    lib->scan_state(&scan);
    if (!s->idle_from || s->active_at != s->idle_active_seen || lib->playing() || scan.running || usbdac_is_active() || oasis_card_lent) {
        s->idle_active_seen = s->active_at;
        s->idle_from = now;
        return;
    }
    if (oasis.auto_off_minutes > 0 && now - s->idle_from >= (uint32_t)oasis.auto_off_minutes * 60000u) {
        puts("OASIS_POWER left alone: off");
        power_choice(OASIS_POWER_OFF);
    }
}
/* The charging screen's turn of its loop (Makefile.sonix puts it in after axpcharge_tick): the charger's figures there
 * too (D464). Begun at the first turn, after the screen has given Sonix's part the two switches. */
void oasis_charger_tick(void) {
    static bool begun;
    if (!oasis_device()->charge_wall_ma && !oasis_device()->charge_by_level)
        return;
    if (!begun) {
        begun = true;
        charger_setup("", oasis_device()->charge_wall_ma, oasis_device()->charge_by_heat, oasis_device()->charge_by_level,
                      NULL);
        charger_switches(config_get_bool("power", "charge_limit_80", false), config_get_bool("power", "charge_500ma", false));
    }
    charger_poll(usb_vbus_present(), mono_ms());
}
/* Before anything else has the screen or the keys, as sonix_player does first (D83).
 * The boot script runs this ahead of its count of tries, as a charge is not a failed
 * start. Holding power returns; a pulled cable powers off from inside it. */
void oasis_charge_screen(bool ask) {
    config_init(ALONE_HOME "/config.ini");
    /* The charge's two switches are Oasis's own (prefs.txt), not SonixOS's keys the screen reads: without these lines it
     * took both as off, and a player left charging off on a cable went to full at full current whatever was chosen
     * (D250, seen on the AP80 Pro Max). In memory: what the screen reads, not written back by it. */
    static Model kept;
    model_init(&kept);
    if (prefs_load(&kept, ALONE_HOME "/prefs.txt")) {
        config_set_bool("power", "charge_limit_80", kept.charge_limit);
        config_set_bool("power", "charge_500ma", kept.charge_slow);
        config_set_int("power", "charge_limit", kept.charge_limit ? 80 : 100);
        printf("OASIS_CHARGE switches: stop at 80%% %s, 500 mA %s\n", kept.charge_limit ? "on" : "off",
               kept.charge_slow ? "on" : "off");
    }
    if (ask) /* to try it without switching off */
        chargescreen_mark(CHARGESCREEN_MARK_REQUESTED);
    chargescreen_run_if_wanted();
    chargescreen_mark(CHARGESCREEN_MARK_STARTED);
    puts("OASIS_CHARGE done");
}
static void power_menu_poll(Session *s) {
    uint32_t now = now_ms();
    PowerHoldStep step = power_hold_step(&s->power_hold, now, oasis_alone && s->power_down, s->power_at, oasis_power_menu_up());
    if (step == POWER_HOLD_CLOSE)
        oasis_close_power_menu();
    else if (step == POWER_HOLD_OPEN) {
        screen(s, true);
        s->active_at = now;
        if (oasis_offer_power_menu()) {
            power_hold_opened(&s->power_hold, now, s->power_at);
            puts("OASIS_POWER_MENU up, by a hold");
        }
    }
}
/* Sonix's power_shutdown, less what needs its interface or its services (D76).
 * After the lease, so nothing draws, and with everything of Oasis's saved. */
void oasis_power_off_begin(void) {
    backlight_set(0);
    write_number(FB_BLANK, 4);
    clock_remember();
    clock_shutdown(); /* the time into the RTC */
    power_charging_release(); /* the driver keeps that bit across a shutdown */
    sync();
}
/* The session's threads and databases are gone with its process: the card can go. */
void oasis_power_off(void) {
    unlink(BOOT_TRIES); /* ended on purpose */
    card_second_release();
    card_release(CARD);
    sync();
    /* With the cable in, off is the charging screen, as on the stock player. */
    bool to_charge = usb_vbus_present() && chargescreen_mark(CHARGESCREEN_MARK_REQUESTED);
    if (!to_charge)
        chargescreen_mark(CHARGESCREEN_MARK_NONE);
    printf("OASIS_POWER %s\n", to_charge ? "restarting into the charging screen" : "powering off");
    fflush(NULL);
    if (system("tail -c 200000 /tmp/oasis.log > " ALONE_HOME "/last-session.log; sync")) /* alone.sh will not get to */
        puts("OASIS_POWER the log was not kept");
    /* Through init, for the shutdown hooks: the raw call with a cable in leaves the
     * PMIC to start the player straight back up. */
    if (system(to_charge ? "reboot" : "poweroff"))
        puts("OASIS_POWER init refused");
    fflush(NULL);
    sleep(8);
    reboot(to_charge ? RB_AUTOBOOT : RB_POWER_OFF);
}
/* Everything set, back to how it came, and the copy on the card with it, or that would only bring
 * it all back. The music, the library and what it reads, playlists, favorites and pins stay, and so
 * do SonixOS's own settings: they are not Oasis's to touch (D72, D115). So does what nobody asking
 * for this means by it, how loud the player is and the time: and with a file of settings here
 * the next start does not begin again from SonixOS's. */
void oasis_reset_settings(void) {
    static const struct {
        const char *section, *key;
    } KEEPS[] = {{"player", "volume"}, {"player", "volume_balanced"}, {"player", "volume_usb"},
                  {"audio", "volume_scale"}, /* the scale those are on (D357), or the next start reads them on another */
                  {"clock", "automatic"}, {"clock", "utc_offset_minutes"}, {"clock", "dst"}, {"clock", "last_seen"},
                  {"clock", "zone"}, {"clock", "zone_rule"}, {"clock", "place"}, {"clock", "place_name"}, {"clock", "configured"}}; /* or the time goes unsaid until it is set again (D393) */
    enum { KEEP_COUNT = sizeof(KEEPS) / sizeof(KEEPS[0]) };
    const char *const FILES[] = {ALONE_HOME "/prefs.txt", ALONE_HOME "/config.ini", ALONE_HOME "/artist_exceptions.txt"};
    char kept[KEEP_COUNT][64]; /* a zone's rule is over 32 */
    config_init(ALONE_HOME "/config.ini");
    for (int i = 0; i < KEEP_COUNT; i++)
        snprintf(kept[i], sizeof(kept[i]), "%s", config_get(KEEPS[i].section, KEEPS[i].key, ""));
    for (size_t i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++)
        unlink(FILES[i]);
    settings_copy_folder(oasis_device()->settings_dir); /* this player's own copy (D172, D432) */
    settings_copy_forget(DATA);
    FILE *settings = fopen(ALONE_HOME "/config.ini", "w");
    if (settings) {
        const char *section = "";
        for (int i = 0; i < KEEP_COUNT; i++) {
            if (!kept[i][0])
                continue;
            if (strcmp(section, KEEPS[i].section))
                fprintf(settings, "[%s]\n", section = KEEPS[i].section);
            fprintf(settings, "%s = %s\n", KEEPS[i].key, kept[i]);
        }
        fclose(settings);
    }
    config_init(ALONE_HOME "/config.ini"); /* as a new setup files the library (D431) */
    organize_start();
    unlink(BOOT_TRIES); /* ended on purpose */
    puts("OASIS_RESET settings gone: starting again");
    fflush(NULL);
    card_second_release();
    card_release(CARD);
    if (system("tail -c 200000 /tmp/oasis.log > " ALONE_HOME "/last-session.log; sync"))
        puts("OASIS_RESET the log was not kept");
    if (system("reboot"))
        puts("OASIS_RESET init refused");
    fflush(NULL);
    sleep(8);
    reboot(RB_AUTOBOOT);
}
/* Recovery next, as firmware_update_start does it, after the session and with the card let go, as
 * a power off is. The recovery kernel takes it from here and restarts by itself. */
void oasis_firmware_restart(void) {
    unlink(BOOT_TRIES); /* ended on purpose */
    card_second_release();
    card_release(CARD);
    sync();
    int rc = system("/usr/bin/bootmode.sh Recovery");
    char mark[12] = "";
    FILE *f = fopen("/dev/mtd5", "rb");
    if (f) {
        if (fread(mark, 1, 11, f) != 11)
            mark[0] = 0;
        fclose(f);
    }
    bool armed = !strcmp(mark, "ota:kernel2");
    printf("OASIS_FIRMWARE bootmode rc=%d: %s\n", rc, armed ? "recovery is next" : "it did not take");
    if (armed && !access("/usr/oasis/oasis-ui", X_OK)) {
        /* What is coming has its own Oasis, and an update kept here would go on running in its place,
         * however much older. If the flash comes to nothing the image's copy still runs (D120). */
        static const char *const KEPT[] = {ALONE_HOME "/oasis-ui", ALONE_HOME "/oasis-ui.previous", ALONE_HOME "/update-trial",
                                           ALONE_HOME "/update-failed", ALONE_HOME "/installed.txt", ALONE_HOME "/previous.txt"};
        for (size_t i = 0; i < sizeof(KEPT) / sizeof(KEPT[0]); i++)
            unlink(KEPT[i]);
    }
    fflush(NULL);
    if (!armed) { /* an ordinary start next, and it says so */
        if (system("/usr/bin/bootmode.sh Normal"))
            puts("OASIS_FIRMWARE could not set an ordinary start");
        int fd = open(FIRMWARE_FAILED, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
        if (fd >= 0)
            close(fd);
    }
    if (system("tail -c 200000 /tmp/oasis.log > " ALONE_HOME "/last-session.log; sync"))
        puts("OASIS_FIRMWARE the log was not kept");
    if (system("reboot"))
        puts("OASIS_FIRMWARE init refused");
    fflush(NULL);
    sleep(8);
    reboot(RB_AUTOBOOT);
}
/* The card, with no SonixOS to watch it (D72). It gone, or one come, and Oasis
 * ends and starts again from the top: that is the one way in, and it leaves
 * nothing of the last card open to pin its mount. */
static void card_changed(Session *s, const char *what) {
    printf("OASIS_CARD %s: starting again\n", what);
    oasis_restart = true;
    s->leaving = true;
}
/* Whether Oasis can keep its files on the card, tried rather than guessed (D106). A
 * library has to be made somewhere with room for it; one that is there needs little. */
#define CARD_ROOM_NEW (32ull * 1024 * 1024)
#define CARD_ROOM_LEAST (2ull * 1024 * 1024)
static int card_problem_of(int error) {
    return error == ENOSPC || error == EDQUOT ? CARD_FULL : error == EROFS || error == EACCES ? CARD_READ_ONLY : CARD_NO_USE;
}
static int card_problem(bool *has_library) {
    struct stat st;
    *has_library = !stat(under(DATA, "/library.db"), &st) && st.st_size > 0;
    if (mkdir(DATA, 0755) && errno != EEXIST)
        return card_problem_of(errno);
    struct statvfs room;
    if (!statvfs(CARD, &room)) {
        if (room.f_flag & ST_RDONLY)
            return CARD_READ_ONLY;
        if ((unsigned long long)room.f_bavail * room.f_frsize < (*has_library ? CARD_ROOM_LEAST : CARD_ROOM_NEW))
            return CARD_FULL;
    }
    static const char test[4096];
    int fd = open(under(DATA, "/.write-test"), O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd < 0)
        return card_problem_of(errno);
    int problem = write(fd, test, sizeof(test)) == (ssize_t)sizeof(test) && !fsync(fd) ? CARD_FINE : card_problem_of(errno);
    close(fd);
    unlink(under(DATA, "/.write-test"));
    return problem;
}
/* Share the card was pressed (D73): lent at the top, with nothing of it open. */
/* D107. On the card, or from what is kept, and the launcher's restart brings in the new one:
 * this process goes on being the old program until it ends, so it ends. */
static bool update_install_asked(char *why, size_t size) {
    backup_before(BACKUP_UPDATE);
    return update_install(CARD, why, size);
}
static void firmware_begin(void) {
    firmware_file_begin(firmware_path);
}
/* Enough charge to see a flash through (FLASH-PLAN), and the session ended as for a power off. */
static bool firmware_install_asked(char *why, size_t size) {
    int percent = battery_level();
    bool cable = usb_vbus_present();
    /* The recovery finds the image on a card by itself, and which slot it reads with one in each is not known (D411). */
    if (card_second_in_slot()) {
        snprintf(why, size, "%s", oasis_words("Take the second card out first"));
        return false;
    }
    if (percent >= 0 && percent < 50 && !(cable && percent >= 20)) {
        snprintf(why, size, cable ? "Charge the player to 20%% first" : "Charge the player to 50%% first");
        return false;
    }
    printf("OASIS_FIRMWARE install asked: battery %d, cable %d\n", percent, cable);
    backup_before(BACKUP_FIRMWARE);
    oasis_firmware_wanted = true;
    live->leaving = true;
    return true;
}
static bool screenshot_asked(void) {
    return !oasis_no_card && screenshot_file_take(under(DATA, "/screenshots"));
}
static void reset_asked(void) {
    puts("OASIS_RESET asked");
    oasis_reset_wanted = true;
    live->leaving = true;
}
static bool backup_restore_asked(const char *name, bool library) {
    BackupPlaces p = backup_places();
    if (!backup_allowed() || !backup_stage(&p, name, library))
        return false;
    card_changed(live, "a backup to restore");
    return true;
}
/* D209: the card held open by another program, which a start again would only find held; said, and not lent. For a
 * share and a Sync with Oasis alike. */
static bool card_held_said(void) {
    char who[64];
    if (!card_held_elsewhere(CARD, who, sizeof(who)))
        return false;
    printf("OASIS_CARD not lent: held by %s\n", who);
    oasis_card_held = true;
    oasis_notice("The card is in use");
    return true;
}
static void card_lend_asked(void) {
    if (card_held_said())
        return;
    /* What was played here, written under the card's .oasis for Oasis Core on a computer to take in (D220), while
     * the library is still open: the start that lends the card has nothing of it open. A plain share asks the
     * computer for nothing: a request left from before is taken away (D224). */
    if (!oasis_no_card && !oasis_card_problem) {
        lib_sonix_sync_snapshot(CARD);
        oasis_sync_request_clear(CARD);
    }
    unsetenv(SYNC_ENV);
    look_owed_note();
    look_owed_keep();
    setenv(LEND_ENV, "1", 1);
    card_changed(live, "to the computer");
}
/* The second card shared (D411), alone and as a plain drive: the first stays here, and a sync is never of this one. */
static bool second_ready;  /* mounted by this start, its songs in the library */
static bool second_failed; /* in, and it would not mount: said once */
static bool second_lent;
static void card_lend_second_asked(void) {
    char who[64];
    if (card_second_held_elsewhere(who, sizeof(who))) {
        printf("OASIS_CARD the second not lent: held by %s\n", who);
        oasis_notice("The card is in use");
        return;
    }
    unsetenv(SYNC_ENV);
    look_owed_note();
    look_owed_keep();
    setenv(LEND_ENV, LEND_SECOND, 1);
    card_changed(live, "the second to the computer");
}
/* Sync with Oasis (D224): lent as for a share, after the snapshot and a request for Oasis Core on the computer to
 * sync the card as it is set up there. A request that couldn't be written leaves a plain share. */
static void card_sync_asked(void) {
    if (card_held_said())
        return;
    char written[64] = "";
    if (!oasis_no_card && !oasis_card_problem) {
        lib_sonix_sync_snapshot(CARD);
        lib_sonix_sync_request(CARD, written, sizeof(written));
    }
    if (written[0])
        setenv(SYNC_ENV, written, 1);
    else
        unsetenv(SYNC_ENV);
    look_owed_note();
    look_owed_keep();
    setenv(LEND_ENV, "1", 1);
    card_changed(live, "to the computer");
}
/* Back from a Sync with Oasis (D224): -2 when the computer didn't answer this request (the whole look, as for any
 * share); else what it did is told, and what to read again is the count of folders put in folders (none: nothing),
 * or -1 for the whole look; *books when the books folder changed. */
static int sync_answered(const char *asked, char (*folders)[256], bool *books) {
    OasisSyncAnswer a;
    int n = oasis_sync_answer(CARD, &a, folders, SYNC_FOLDERS_MAX);
    if (n < 0 || strcmp(a.answered, asked)) {
        printf("OASIS_SYNC not answered: asked %s, the record says %s\n", asked,
               n < 0 ? "nothing (no record)" : a.answered[0] ? a.answered : "no request");
        return -2;
    }
    int plan = n > SYNC_FOLDERS_MAX ? -1 : oasis_sync_rescan_plan(folders, n, books);
    printf("OASIS_SYNC answered %s: copied=%d replaced=%d removed=%d playlists=%d playsIn=%d favoritesIn=%d changed=%d "
           "read-again=%d books=%d\n",
           asked, a.copied, a.replaced, a.removed, a.playlists, a.plays_in, a.favorites_in, n, plan, *books);
    oasis_sync_done(a.computer, a.copied, a.replaced, a.removed, a.playlists, a.plays_in, a.favorites_in);
    return plan;
}
static void card_back_asked(void) {
    live->card_back = true;
}

/* ---- Format card (D292) ---- */

/* The card that was looked at and confirmed, for the ask to hold it to. */
static CardFormatCard format_seen;
static bool format_seen_ok;
/* Said once the session is up: the format's outcome (CARD_FORMAT_*, -1 for none asked) and what it made. */
static int format_outcome = -1, format_made = -1;
static CardFormatPlaces format_places(void) {
    static char exe[256];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    exe[n > 0 ? n : 0] = 0;
    return (CardFormatPlaces){"/sys", "/dev", "/proc/self/mountinfo", "/proc/swaps", "/proc/filesystems", oasis_card_host(), CARD,
                              exe[0] ? exe : NULL, oasis_card_lent, oasis_device()->oasis_on_card, "/usr/oasis"};
}
/* A whole file from the card, or NULL: none, or larger than `most` (then not kept). Memory for what it is, not for
 * the most it may be: the R1 has 58 MB. */
static char *card_text(const char *path, size_t most) {
    FILE *f = fopen(path, "rb");
    struct stat st;
    if (!f)
        return NULL;
    char *text = NULL;
    if (!fstat(fileno(f), &st) && S_ISREG(st.st_mode) && (size_t)st.st_size <= most && (text = malloc((size_t)st.st_size + 1))) {
        size_t n = fread(text, 1, (size_t)st.st_size, f);
        text[n] = 0;
    }
    fclose(f);
    return text;
}
static bool format_look(OasisCardFormatLook *out) {
    memset(out, 0, sizeof(*out));
    out->used = -1;
    format_seen_ok = false;
    CardFormatPlaces p = format_places();
    CardFormatCard c;
    char detail[200], who[64];
    out->refused = card_format_check(&p, &c, detail, sizeof(detail));
    if (!out->refused && oasis_backup_busy) {
        snprintf(detail, sizeof(detail), "a backup is being made");
        out->refused = CARD_FORMAT_BUSY;
    }
    if (!out->refused && c.mounted && card_held_elsewhere(CARD, who, sizeof(who))) {
        snprintf(detail, sizeof(detail), "held by %s", who);
        out->refused = CARD_FORMAT_BUSY;
    }
    printf("OASIS_FORMAT looked: %s %s\n", out->refused ? "refused," : "fine,", out->refused ? detail : c.disk);
    if (!c.disk[0] || !c.bytes)
        return true;
    out->bytes = (long long)c.bytes;
    snprintf(out->maker, sizeof(out->maker), "%s", card_format_maker(c.maker));
    snprintf(out->product, sizeof(out->product), "%s", c.name);
    out->exfat = c.exfat;
    out->fat32 = c.fat32;
    int fd = open(c.node, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        uint32_t signature;
        int fs;
        card_format_read(fd, &signature, &fs, out->label, sizeof(out->label));
        close(fd);
    }
    char *card_json = NULL;
    if (c.mounted) {
        struct statvfs room;
        if (!statvfs(CARD, &room))
            out->used = (long long)(room.f_blocks - room.f_bfree) * (long long)room.f_frsize;
        BackupPlaces places = backup_places();
        OasisBackup *all = malloc(200 * sizeof(OasisBackup));
        out->backups = all ? backup_list(&places, all, 200) : 0;
        free(all);
        const char *stem = firmware_update_stem();
        char recovery[40];
        snprintf(recovery, sizeof(recovery), "%s.upt", stem ? stem : "update");
        DIR *d = opendir(CARD);
        size_t at = 0;
        for (struct dirent *e; d && (e = readdir(d));) {
            const char *dot = strrchr(e->d_name, '.');
            if (e->d_name[0] == '.' || !((dot && !strcasecmp(dot, ".upt")) || !strcasecmp(e->d_name, "update.old") ||
                                         !strcasecmp(e->d_name, "oasis-update.bin") ||
                                         (dot && !strcasecmp(dot, ".bin") && !strncasecmp(e->d_name, "Oasis-Core-Firmware", 19)))) /* D344 */
                continue;
            if (!strcasecmp(e->d_name, recovery))
                snprintf(out->recovery, sizeof(out->recovery), "%.39s", e->d_name);
            int w = snprintf(out->firmware + at, sizeof(out->firmware) - at, "%s%s", at ? ", " : "", e->d_name);
            if (w > 0 && at + (size_t)w < sizeof(out->firmware))
                at += (size_t)w;
            else
                out->firmware[at] = 0; /* the rest left out of the list, never cut in a name */
        }
        if (d)
            closedir(d);
        struct stat st;
        out->other_oasis = !stat(under(CARD, "/oasis/oasis-core"), &st) && S_ISDIR(st.st_mode);
        out->own_oasis = out->other_oasis && oasis_device()->oasis_on_card;
        card_json = card_text(under(CARD, "/.oasis-sync/card.json"), 256 * 1024);
        out->set_up = card_json != NULL;
    }
    out->fs_default = card_format_default(card_json, c.bytes, c.exfat);
    free(card_json);
    if (!out->refused) {
        format_seen = c;
        format_seen_ok = true;
    }
    return true;
}
/* Asked, the second step confirmed: everything looked at again, then Oasis starts again from the top, which ends
 * playback, the library, a scan and the radios with this process, and formats the card before anything opens it. */
static int format_asked(int fs) {
    OasisCardFormatLook again;
    CardFormatCard seen = format_seen;
    bool was_seen = format_seen_ok;
    format_look(&again);
    if (again.refused)
        return again.refused;
    if (!was_seen || !format_seen_ok || strcmp(seen.cid, format_seen.cid) || seen.bytes != format_seen.bytes ||
        strcmp(seen.disk, format_seen.disk))
        return CARD_FORMAT_CHANGED;
    if ((fs == CARD_FS_EXFAT && !format_seen.exfat) || (fs == CARD_FS_FAT32 && !format_seen.fat32) ||
        (fs != CARD_FS_EXFAT && fs != CARD_FS_FAT32))
        return CARD_FORMAT_NO_FS;
    char value[256];
    snprintf(value, sizeof(value), "%d %s %u:%u %llu %s %s", fs, seen.disk, seen.major, seen.minor, (unsigned long long)seen.bytes,
             seen.cid, again.label);
    setenv(FORMAT_ENV, value, 1);
    printf("OASIS_FORMAT asked: %s\n", value);
    card_changed(live, "to be formatted");
    return CARD_FORMAT_OK;
}
/* The display lease's guardian ends a UI whose heartbeat stops for STALL_MS: a format, at the top of a start before
 * any frame, beats as it goes (a large card's FAT32 writes half a gigabyte). */
static void format_beat(void) {
    if (live && live->surface)
        live->surface->heartbeat++;
}
static void format_progress(int percent, void *user) {
    (void)user;
    format_beat();
    if (percent % 10 == 0)
        printf("OASIS_FORMAT %d%%\n", percent);
}
/* The card formatted was the one this Oasis was started from (the M1 Plus's, D333): its program, its notes and what
 * Software update would write went with it, and its run script would find nothing to start. The player restarts, and
 * its launcher starts the Oasis in the image. Only returns if it will not. */
static void format_restart(void) {
    card_format_put(CARD_FORMATTED, format_made == CARD_FS_FAT32 ? "FAT32" : "exFAT");
    unlink(BOOT_TRIES); /* ended on purpose */
    puts("OASIS_FORMAT Oasis was on that card: the player restarts, for the one in its image");
    fflush(NULL);
    card_second_release();
    card_release(CARD);
    if (system("tail -c 200000 /tmp/oasis.log > " ALONE_HOME "/last-session.log; sync"))
        puts("OASIS_FORMAT the log was not kept");
    if (system("reboot"))
        puts("OASIS_FORMAT init refused");
    for (int i = 0; i < 80; i++) { /* until init ends it: ended sooner, the launcher would go on to Shanling's player */
        usleep(100 * 1000);
        format_beat();
    }
    reboot(RB_AUTOBOOT);
}
/* At the top of a start, before the library or anything else opens the card: the last checks, then the card made
 * new, mounted again, and set up as Oasis keeps it: this player's settings copy and, where a computer had set it up,
 * its card.json and an empty record (sync-spec, "Formatting a card"). */
static void format_now(const char *asked) {
    CardFormatCard want = {0};
    unsigned long long bytes = 0;
    int fs = -1, n = 0;
    format_outcome = CARD_FORMAT_FAILED;
    if (sscanf(asked, "%d %31s %u:%u %llu %39s %n", &fs, want.disk, &want.major, &want.minor, &bytes, want.cid, &n) < 6 || !n) {
        printf("OASIS_FORMAT not understood: %s\n", asked);
        format_outcome = CARD_FORMAT_UNSURE;
        return;
    }
    want.bytes = bytes;
    const char *label = asked + n;
    /* What a computer set up, kept to be put back: read while the card is as it was. */
    char *card_json = NULL, *sync_json = NULL, *card_kept = NULL, *sync_kept = NULL;
    if (card_bring_up(CARD)) {
        card_json = card_text(under(CARD, "/.oasis-sync/card.json"), 256 * 1024);
        sync_json = card_text(under(CARD, "/.oasis-sync/sync.json"), 32 * 1024 * 1024);
    }
    size_t room = card_json ? strlen(card_json) + 8 : 0;
    if (card_json && (card_kept = malloc(room)) && !card_format_card_json(card_json, card_kept, room)) {
        free(card_kept);
        card_kept = NULL;
    }
    if (card_kept && (sync_kept = malloc(16384)) && !card_format_sync_json(sync_json, card_json, sync_kept, 16384)) {
        free(sync_kept);
        sync_kept = NULL;
    }
    free(card_json);
    free(sync_json);
    char who[64], detail[300], node[80];
    int why = CARD_FORMAT_OK, fd = -1;
    if (card_held_elsewhere(CARD, who, sizeof(who))) {
        snprintf(detail, sizeof(detail), "held by %s", who);
        why = CARD_FORMAT_BUSY;
    } else if (format_beat(), !card_unmount(CARD)) {
        snprintf(detail, sizeof(detail), "%s would not unmount", CARD);
        why = CARD_FORMAT_IN_USE;
    } else {
        CardFormatPlaces p = format_places();
        p.lent = false; /* this start has lent nothing: the gadgets' own files are looked at for that */
        fd = card_format_open(&p, &want, &why, detail, sizeof(detail));
    }
    if (fd < 0) {
        printf("OASIS_FORMAT refused at the last check (%d): %s. Nothing was written.\n", why, detail);
        format_outcome = why;
        free(card_kept);
        free(sync_kept);
        return; /* the start goes on and mounts the card as it was */
    }
    uint32_t signature = 0, serial = (uint32_t)time(NULL) * 2654435761u;
    int old_fs;
    char old_label[64];
    card_format_read(fd, &signature, &old_fs, old_label, sizeof(old_label)); /* the disk signature kept, as Windows does */
    int random = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (random >= 0) {
        uint32_t r = 0;
        if (read(random, &r, sizeof(r)) == (ssize_t)sizeof(r))
            serial ^= r;
        close(random);
    }
    printf("OASIS_FORMAT formatting %s (%llu bytes) as %s, label \"%s\"\n", want.disk, bytes, fs == CARD_FS_FAT32 ? "FAT32" : "exFAT",
           label);
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    bool ok = card_format_write(fd, want.bytes, fs, label, serial, signature, format_progress, NULL);
    ioctl(fd, BLKFLSBUF, 0);
    format_beat();
    bool reread = false; /* the new partition table read by the kernel */
    for (int i = 0; i < 10 && !(reread = !ioctl(fd, BLKRRPART, 0)); i++)
        usleep(200 * 1000);
    close(fd);
    format_beat();
    clock_gettime(CLOCK_MONOTONIC, &b);
    snprintf(node, sizeof(node), "/dev/%sp1", want.disk);
    for (int i = 0; i < 50 && access(node, F_OK); i++)
        usleep(100 * 1000);
    printf("OASIS_FORMAT %s in %ld ms, partition table %s, %s %s\n", ok ? "written" : "FAILED",
           (long)((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000), reread ? "read again" : "not read again", node,
           access(node, F_OK) ? "missing" : "there");
    if (!ok) {
        free(card_kept);
        free(sync_kept);
        return; /* CARD_FORMAT_FAILED: said once the session is up */
    }
    format_made = fs;
    format_beat();
    /* The M1 Plus's firmware answers the new partition table by itself: it unmounts the card's place, then mounts what
     * came there. A mount of Oasis's own in between would be taken away again, so that one is waited for (D333). */
    if (reread && oasis_device()->oasis_on_card)
        for (int i = 0; i < 80 && !card_mounted(CARD); i++) {
            usleep(100 * 1000);
            format_beat();
        }
    if (!card_bring_up(CARD)) {
        puts("OASIS_FORMAT the new card will not mount");
        format_outcome = CARD_FORMAT_UNSURE;
        free(card_kept);
        free(sync_kept);
        return;
    }
    format_outcome = CARD_FORMAT_OK;
    mkdir(DATA, 0755);
    if (card_kept) { /* the same card, its choices and options, its record empty: the next sync copies everything */
        mkdir(under(CARD, "/.oasis-sync"), 0755);
        bool kept = card_format_put(under(CARD, "/.oasis-sync/card.json"), card_kept);
        bool record = sync_kept && card_format_put(under(CARD, "/.oasis-sync/sync.json"), sync_kept);
        printf("OASIS_FORMAT the computer's set-up kept: card.json %d, sync.json %d\n", kept, record);
    }
    free(card_kept);
    free(sync_kept);
    /* This player's settings copy on the new card at once (D108), not only at the next change. */
    settings_copy_folder(oasis_device()->settings_dir);
    settings_copy_keep(DATA);
    sync();
    if (card_format_on_card(getenv("OASIS_PROGRAM_HOME"), CARD))
        format_restart();
}

/* ---- Check card (card_check.c; docs/superpowers/specs/2026-12-16-card-repair-design.md) ---- */

#define CHECK_ENV "OASIS_CHECK_CARD"                     /* what to do, and to which card, for the start that does it */
#define CHECK_MARKER ALONE_HOME "/card-repair"           /* a repair under way: never started again by itself */
#define CHECK_OUTPUT ALONE_HOME "/last-card-check.txt"   /* the checker's own words, the last time */
#define CHECK_RUN_OUTPUT "/tmp/oasis-card-check.txt"
static CardFormatCard check_seen; /* the card looked at as the sheet opened */
static char check_done_cid[40];   /* the card this start's look found damage on: the only one a repair may be asked for */
static bool check_seen_ok;
/* Said once the session is up: CHECKED_*, or -1 for nothing; a refusal at the top of the start; pieces kept; the fs. */
static int check_outcome = -1, check_refused = CARD_FORMAT_OK, check_fs = -1;
static bool check_rescued;
static bool card_rw_at_start; /* mounted to be written when this start began: the watch's starting point */
static bool check_ro_said;    /* the watch has spoken, once a start */
static int check_ro_pending = -1; /* RO_WATCH_* waiting for the screen, -1 none */
static int check_guards(int mode, CardFormatCard *c, int *fs, char *detail, size_t size) {
    CardFormatPlaces p = format_places();
    int why = card_check_guards(&p, c, mode, card_check_free("/proc/meminfo"), battery_level(), usb_vbus_present(), fs, detail,
                                size);
    char who[64];
    if (!why && oasis_backup_busy) {
        snprintf(detail, size, "a backup is being made");
        why = CARD_FORMAT_BUSY;
    }
    if (!why && c->mounted && card_held_elsewhere(CARD, who, sizeof(who))) {
        snprintf(detail, size, "held by %s", who);
        why = CARD_FORMAT_BUSY;
    }
    return why;
}
static bool check_look(OasisCardCheckLook *out, int mode) {
    memset(out, 0, sizeof(*out));
    out->fs = -1;
    check_seen_ok = false;
    CardFormatCard c;
    char detail[200];
    out->refused = check_guards(mode, &c, &out->fs, detail, sizeof(detail));
    printf("OASIS_CARD_CHECK looked (%s): %s %s\n", mode == CARD_CHECK_REPAIR ? "repair" : "look", out->refused ? "refused," : "fine,",
           detail);
    out->locked = c.read_only;
    out->bytes = (long long)c.bytes;
    snprintf(out->maker, sizeof(out->maker), "%s", card_format_maker(c.maker));
    snprintf(out->product, sizeof(out->product), "%s", c.name);
    int fd = c.node[0] ? open(c.node, O_RDONLY | O_CLOEXEC) : -1;
    if (fd >= 0) {
        uint32_t signature;
        int fs;
        card_format_read(fd, &signature, &fs, out->label, sizeof(out->label));
        close(fd);
    }
    if (!out->refused) {
        check_seen = c;
        check_seen_ok = true;
    }
    return true;
}
/* Asked: looked at again, the same card, then Oasis starts again from the top and checks it before anything opens it. */
static int check_asked(int mode) {
    CardFormatCard seen = check_seen;
    bool was_seen = check_seen_ok;
    OasisCardCheckLook again;
    check_look(&again, mode);
    if (again.refused)
        return again.refused;
    if (!was_seen || !check_seen_ok || strcmp(seen.cid, check_seen.cid) || seen.bytes != check_seen.bytes ||
        strcmp(seen.disk, check_seen.disk))
        return CARD_FORMAT_CHANGED;
    if (mode == CARD_CHECK_REPAIR && strcmp(seen.cid, check_done_cid)) {
        printf("OASIS_CARD_CHECK a repair asked for %s, but the look was of %s\n", seen.cid, check_done_cid[0] ? check_done_cid : "none");
        return CARD_FORMAT_CHANGED;
    }
    char value[200];
    snprintf(value, sizeof(value), "%s %s %u:%u %llu %s", mode == CARD_CHECK_REPAIR ? "repair" : "look", seen.disk, seen.major,
             seen.minor, (unsigned long long)seen.bytes, seen.cid);
    setenv(CHECK_ENV, value, 1);
    printf("OASIS_CARD_CHECK asked: %s\n", value);
    card_changed(live, mode == CARD_CHECK_REPAIR ? "to be repaired" : "to be checked");
    return CARD_FORMAT_OK;
}
/* The marker's checker given its process, as soon as it has one: what a later start waits for. */
static CardCheckMarker check_marker;
static bool check_marker_on;
static void check_beat(void *user) {
    int *pid = user;
    format_beat();
    if (check_marker_on && *pid > 0 && check_marker.pid != *pid) {
        check_marker.pid = *pid;
        check_marker.pid_start = card_check_pid_start("/proc", *pid);
        if (!card_check_marker_write(CHECK_MARKER, &check_marker))
            puts("OASIS_CARD_CHECK the marker could not be written again");
    }
}
static int check_run(int fs, int mode, const char *node, uint64_t limit) {
    int pid = 0;
    long peak = 0;
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    int status = card_check_run("/proc/self/exe", fs, mode, node, limit, CHECK_RUN_OUTPUT, &pid, &peak, check_beat, &pid);
    clock_gettime(CLOCK_MONOTONIC, &b);
    char *output = card_check_output(CHECK_RUN_OUTPUT, 256 * 1024); /* its end: what it is told by */
    int outcome = card_check_outcome(fs, status, output ? output : "");
    printf("OASIS_CARD_CHECK %s ran %ld ms, status %d, peak %ld kB, outcome %d\n", mode == CARD_CHECK_REPAIR ? "repair" : "look",
           (long)((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000), status, peak, outcome);
    if (output) { /* its last forty lines in the log, the whole in the player's own storage */
        const char *from = output + strlen(output);
        for (int lines = 0; from > output && lines <= 40; from--)
            lines += from[-1] == '\n';
        printf("OASIS_CARD_CHECK said:\n%s\n", from);
        if (!card_format_put(CHECK_OUTPUT, output))
            puts("OASIS_CARD_CHECK its words were not kept");
        free(output);
    }
    return outcome;
}
/* At the top of every start, before anything mounts the card: a repair's marker from before. Its checker still running
 * (Oasis ended under it), it is waited for; gone, it is this card's to tell once, as a repair that didn't finish. */
static void check_marker_now(void) {
    CardCheckMarker m;
    if (!card_check_marker_read(CHECK_MARKER, &m))
        return;
    for (int waited = 0; card_check_marker_live(&m, "/proc"); waited++) {
        if (waited % 50 == 0)
            printf("OASIS_CARD_CHECK a repair from before is still running (%d): waiting\n", m.pid);
        format_beat();
        usleep(200 * 1000);
    }
    CardFormatPlaces formats = format_places();
    CardFormatPlaces p = card_check_places(&formats, CARD_CHECK_LOOK);
    CardFormatCard c;
    char detail[200];
    card_format_check(&p, &c, detail, sizeof(detail));
    if (!card_check_marker_mine(&m, c.cid)) {
        printf("OASIS_CARD_CHECK a repair's marker for another card (%s): kept for it\n", m.cid);
        return;
    }
    puts("OASIS_CARD_CHECK the last repair of this card didn't finish: said, and not started again");
    unlink(CHECK_MARKER);
    check_outcome = CHECKED_UNFINISHED;
    check_fs = m.fs;
}
static void check_now(const char *asked) {
    CardFormatCard want = {0};
    char mode_word[12];
    unsigned long long bytes = 0;
    if (sscanf(asked, "%11s %31s %u:%u %llu %39s", mode_word, want.disk, &want.major, &want.minor, &bytes, want.cid) != 6) {
        printf("OASIS_CARD_CHECK not understood: %s\n", asked);
        return;
    }
    want.bytes = bytes;
    int mode = !strcmp(mode_word, "repair") ? CARD_CHECK_REPAIR : CARD_CHECK_LOOK;
    CardFormatCard c;
    int fs = -1;
    char detail[300];
    int why = check_guards(mode, &c, &fs, detail, sizeof(detail));
    if (!why && (strcmp(c.disk, want.disk) || c.bytes != want.bytes || strcmp(c.cid, want.cid)))
        why = CARD_FORMAT_CHANGED;
    if (why) {
        printf("OASIS_CARD_CHECK refused at the top (%d): %s. Nothing was run.\n", why, detail);
        check_outcome = card_check_refusal_outcome(why);
        check_refused = check_outcome == CHECKED_OUTCOMES ? why : CARD_FORMAT_OK;
        return;
    }
    check_fs = fs;
    int rescued_before = c.mounted ? card_check_rescued(CARD, fs) : 0;
    if (mode == CARD_CHECK_REPAIR) {
        check_marker = (CardCheckMarker){.fs = fs, .when = (long long)time(NULL)};
        snprintf(check_marker.cid, sizeof(check_marker.cid), "%s", c.cid);
        check_marker_on = card_check_marker_write(CHECK_MARKER, &check_marker);
        if (!check_marker_on) {
            puts("OASIS_CARD_CHECK the marker could not be written: no repair without it");
            check_outcome = CHECKED_BUSY;
            return;
        }
    }
    format_beat();
    CardFormatPlaces formats = format_places();
    CardFormatPlaces p = card_check_places(&formats, mode);
    p.lent = false;
    int fd = -1;
    if (!card_unmount(CARD))
        snprintf(detail, sizeof(detail), "%s would not unmount", CARD), why = CARD_FORMAT_IN_USE;
    else
        fd = card_format_open(&p, &want, &why, detail, sizeof(detail)); /* exclusive: nothing else holds it */
    int disk_fs;
    uint64_t clusters = 0, fat_bytes = 0;
    bool dirty = false;
    if (fd >= 0) {
        if (!card_check_geometry(fd, &disk_fs, &clusters, &fat_bytes) || disk_fs != fs)
            why = CARD_FORMAT_CHANGED, snprintf(detail, sizeof(detail), "not the file system looked at");
        dirty = card_check_dirty(fd);
        close(fd);
    }
    if (why) {
        printf("OASIS_CARD_CHECK refused at the last check (%d): %s. Nothing was run.\n", why, detail);
        check_outcome = card_check_refusal_outcome(why);
        check_refused = check_outcome == CHECKED_OUTCOMES ? why : CARD_FORMAT_OK;
    } else {
        char node[80];
        snprintf(node, sizeof(node), "/dev/%sp1", c.disk);
        if (access(node, F_OK))
            snprintf(node, sizeof(node), "/dev/%s", c.disk);
        /* On top of the child's own size as it starts, which it adds itself (card_check_child.c). */
        uint64_t limit = card_check_estimate(fs, clusters, fat_bytes) + 8ull * 1024 * 1024;
        printf("OASIS_CARD_CHECK %s %s (%s), free %llu kB, limit %llu kB%s\n", mode == CARD_CHECK_REPAIR ? "repairing" : "looking at",
               node, fs == CARD_FS_FAT32 ? "FAT32" : "exFAT", (unsigned long long)(card_check_free("/proc/meminfo") / 1024),
               (unsigned long long)(limit / 1024), dirty ? ", marked not ejected" : "");
        /* What is told is the look after a repair, unless the repair itself could not do its work. */
        int ran = mode == CARD_CHECK_REPAIR ? check_run(fs, CARD_CHECK_REPAIR, node, limit) : -1;
        int look = check_run(fs, CARD_CHECK_LOOK, node, limit);
        check_outcome = mode == CARD_CHECK_REPAIR ? card_check_after_repair(ran, look) : look;
        if (check_outcome == CHECKED_PROBLEMS || check_outcome == CHECKED_LEFT) /* a repair may be asked for this card */
            snprintf(check_done_cid, sizeof(check_done_cid), "%s", c.cid);
    }
    format_beat();
    bool up = card_bring_up(CARD);
    printf("OASIS_CARD_CHECK the card %s\n", up ? "is mounted again" : "will not mount");
    if (check_marker_on) { /* the repair has ended, whatever it found: the marker goes */
        unlink(CHECK_MARKER);
        check_marker_on = false;
    }
    if (up && mode == CARD_CHECK_REPAIR && !why) {
        check_rescued = card_check_rescued(CARD, fs) > rescued_before;
        printf("OASIS_LOOK owed after a repair: %d\n", look_owed_mark(DATA));
    }
}
/* The watch, every few seconds while the card is in use: turned read-only, said once a start, at a lit screen. */
static void check_ro_watch(Session *s) {
    if (check_ro_said || !oasis_card_check_look)
        return;
    if (check_ro_pending < 0) {
        bool ro_now = card_check_mount_ro("/proc/self/mountinfo", CARD) == 1; /* the file system's ro too, not statvfs's */
        int disk_ro = card_disk_ro();
        int watch = card_check_ro_watch(card_rw_at_start, ro_now, disk_ro == 1);
        if (watch == RO_WATCH_NONE)
            return;
        printf("OASIS_CARD turned read-only (disk ro=%d)\n", disk_ro);
        if (system("dmesg 2>/dev/null | grep -iE 'mmc|exfat|fat-fs|i/o error' | tail -8"))
            puts("OASIS_CARD the kernel's lines could not be read");
        if (!oasis_card_problem)
            oasis_card_problem = CARD_READ_ONLY; /* nothing more is written to it */
        check_ro_pending = watch;
    }
    if (!s->screen_off && oasis_card_turned_read_only(check_ro_pending == RO_WATCH_LOCKED)) {
        check_ro_pending = -1;
        check_ro_said = true;
    }
}
static void card_poll(Session *s) {
    uint32_t now = now_ms();
    if (!oasis_alone || s->leaving || now - s->card_at < CARD_CHECK_MS)
        return;
    s->card_at = now;
    fds_kept_from_children(); /* a track opened since: never held by a daemon started later (D160) */
    bool in = oasis_card_lent && second_lent ? card_second_in_slot() : card_in_slot();
    /* The controller is in other hands in those two modes: their state says nothing of a computer. */
    oasis_computer = !usbdac_is_active() && !usbaudio_active() && card_computer_attached();
    bool power = usb_vbus_present(); /* read once a look (D254) */
    pd_watch(now, power, oasis_computer, CARD_GONE_MS); /* a computer that resets the port (D272) */
    /* The share offered only to a computer there for PD_STEADY_MS unbroken, and not while one that reset the port is
     * still making its last tries (D272): offered in the middle of those, the card would go to a port about to drop
     * it. The computer alone, not the power: D223 found the power's reading no proof of a cable. */
    static uint32_t steady_since;
    if (!oasis_computer)
        steady_since = 0;
    else if (!steady_since)
        steady_since = now | 1;
    bool steady = steady_since && now - steady_since >= PD_STEADY_MS && !pd_settle_left(now);
    /* Held by another program, it cannot be shared (D209). Looked at every fifth check, not each: the look opens every
     * process's list of open files and reads each one, 385 opens a second on the AP80 Pro Max, and with a computer on
     * the cable it was most of what Oasis cost the processor lit and still (D254). Sharing looks again at once
     * (card_held_said), and so does a computer just come, ahead of the offer to share. */
    static unsigned held_looks;
    static bool computer_was;
    bool computer_new = oasis_computer && !computer_was;
    computer_was = oasis_computer;
    if (computer_new)
        held_looks = 0;
    if (oasis_computer && !oasis_card_lent && held_looks++ % 5 == 0) {
        char who[64];
        bool held = card_held_elsewhere(CARD, who, sizeof(who));
        if (held != oasis_card_held)
            printf("OASIS_CARD %s%s\n", held ? "held by " : "no longer held", held ? who : "");
        oasis_card_held = held;
    }
    bool cable = oasis_computer || power;
    if (!cable)
        unsetenv(ASKED_ENV);
    if (oasis_card_lent) {
        /* The cable's power can drop for a moment while the two ends settle who is the host (a Mac's did, D223): the
         * card goes back once the computer has been gone for CARD_GONE_MS, not at the first look without it. */
        if (cable)
            s->cable_gone_at = 0;
        else if (!s->cable_gone_at) {
            s->cable_gone_at = now | 1;
            printf("OASIS_CARD the computer is gone for now; waiting\n");
        }
        bool gone = !cable && now - s->cable_gone_at >= CARD_GONE_MS;
        const char *why = !in ? "pulled" : gone ? "unplugged" : card_lent_ejected() ? "ejected"
                          : s->card_back ? "asked for" : NULL;
        if (why) {
            printf("OASIS_CARD %s\n", why);
            card_take_back();
            setenv(RETURNED_ENV, "1", 1);
            card_changed(s, "back");
        }
        return;
    }
    if (!oasis_no_card) {
        if (!in)
            card_changed(s, "gone");
        else if (++s->card_checks % CARD_READ_EVERY == 0 && !card_readable(CARD))
            card_changed(s, "not answering");
        else if (backup_offer_due && oasis_offer_backup()) { /* a fresh start, and a backup to offer (D153) */
            backup_offer_due = false;
            screen(s, true);
            s->active_at = now;
        } else if (steady && !oasis_card_held && !getenv(ASKED_ENV) && oasis_offer_card()) { /* once, for this cable */
            setenv(ASKED_ENV, "1", 1);
            screen(s, true);
            s->active_at = now;
        }
        if (in && !s->leaving && s->card_checks % CARD_READ_EVERY == 0) /* Check card's watch: turned read-only */
            check_ro_watch(s);
    } else if (!in) {
        s->card_tries = 0;
        if (oasis_card_problem) /* taken out, to be seen to: whatever comes next is looked at afresh (D106) */
            card_changed(s, "gone");
    } else if (oasis_card_problem) { /* in, and said to be of no use: it can still be freed from a computer */
        if (steady && !getenv(ASKED_ENV) && oasis_offer_card()) {
            setenv(ASKED_ENV, "1", 1);
            screen(s, true);
            s->active_at = now;
        }
    } else if (s->card_tries < CARD_TRIES) {
        if (card_bring_up(CARD))
            card_changed(s, "come");
        else if (++s->card_tries == CARD_TRIES) {
            puts("OASIS_CARD will not mount");
            oasis_notice("This card can't be read");
            /* Said as a card of no use, which Check card is offered for: a damaged one may not mount at all. */
            oasis_card_problem = CARD_NO_USE;
        }
    }
}
/* The second slot (D411), once a second: its card going or coming starts Oasis again, as the first's does, with its
 * songs set aside or brought back at the top. */
static void second_poll(Session *s) {
    uint32_t now = now_ms();
    if (!oasis_alone || !oasis_device()->second_host || oasis_card_lent || oasis_no_card || s->leaving ||
        now - s->second_at < CARD_CHECK_MS)
        return;
    s->second_at = now;
    bool in = card_second_in_slot();
    if (second_ready) {
        if (!in)
            card_changed(s, "the second gone");
        else if (++s->second_checks % CARD_READ_EVERY == 0 && !card_second_readable())
            card_changed(s, "the second not answering");
    } else if (!in) {
        s->second_tries = 0;
        if (second_failed)
            lib_sonix_second_unreadable(second_failed = false);
    } else if (s->second_tries < CARD_TRIES) {
        if (card_second_bring_up())
            card_changed(s, "the second come");
        else if (++s->second_tries == CARD_TRIES) {
            puts("OASIS_CARD the second will not mount");
            lib_sonix_second_unreadable(second_failed = true);
            oasis_notice("The second card can't be read");
        }
    }
}
static void lock_toggle(void) {
    live->locked = !live->locked;
    oasis_lock_notice(live->locked);
}
static bool lock_state(void) { return live->locked; }
/* A chosen action: key lock, the screen and the volume are done here, the rest by the interface
 * (with the screen woken for them). */
static void action_run(Session *s, int what) {
    printf("OASIS_FN slide %d\n", what);
    if (what == FN_LOCK_KEYS) {
        s->locked = !s->locked;
        oasis_lock_notice(s->locked);
    } else if (what == FN_SCREEN)
        screen(s, s->screen_off);
    else if (what == FN_VOLUME_UP || what == FN_VOLUME_DOWN)
        volume_step(what == FN_VOLUME_UP ? 1 : -1);
    else if (what != FN_NONE) {
        if (s->screen_off)
            screen(s, true);
        oasis_fn_run(what);
    }
}
/* A button pressed, for this action: the transport and the volume never wake the screen, and a
 * skip or a volume goes on while the button is held (D117). */
static void button_press(Session *s, int code, int what) {
    if (what == FN_NEXT || what == FN_PREV) { /* a skip or a seek: the release or the hold decides */
        s->skip = what == FN_NEXT ? KEY_NEXTSONG : KEY_PREVIOUSSONG;
        s->skip_key = code;
        s->skip_remote = oasis_key_remote; /* answered at its release (D258) */
        s->skip_moved = false;
        s->seeked = false;
        s->seek_at = now_ms() + SEEK_HOLD_MS;
    } else if (what == FN_PLAY_PAUSE && !oasis_key_remote && oasis_selecting()) {
        s->play_select_key = code; /* the release or the hold decides (D258) */
        s->play_select_at = now_ms() + SELECT_HOLD_MS;
    } else if (what == FN_PLAY_PAUSE)
        oasis_key(OASIS_KEY_PLAY);
    else if (what == FN_VOLUME_UP || what == FN_VOLUME_DOWN) {
        s->volume_key = code;
        s->volume_at = s->volume_step_at = now_ms();
        s->volume_direction = what == FN_VOLUME_UP ? 1 : -1;
        volume_step(s->volume_direction);
    } else
        action_run(s, what);
}
/* A slide of the Fn slider. */
static void fn(Session *s) {
    action_run(s, oasis.fn_action);
}
/* The screen-off lock's bit for a key (D52), 0 for one it never holds. */
static int dark_lock_bit(int code, bool remote) {
    if (remote)
        return LOCK_REMOTE;
    switch (code) {
    case KEY_VOLUMEUP:
    case KEY_VOLUMEDOWN:
        return LOCK_WHEEL;
    case KEY_PLAYPAUSE:
        return LOCK_PLAY;
    case KEY_PREVIOUSSONG:
        return LOCK_PREV;
    case KEY_NEXTSONG:
        return LOCK_NEXT;
    case KEY_FN:
        return LOCK_FN;
    default:
        return 0;
    }
}
static void key(Session *s, const struct input_event *ev, bool remote) {
    if (ev->type != EV_KEY)
        return;
    s->active_at = now_ms();
    const sysinfo_model_t *model = sysinfo_model();
    int code = ev->code;
    /* Each press and release as the kernel reports it, on a player without the RS2 II's wheel, whose
     * clicks would fill the log: how a new player's buttons are learnt (the R1, November 5, 2026). */
    if ((!model || !model->volume_wheel) && ev->value != 2)
        printf("OASIS_INPUT_KEY code=%d value=%d remote=%d\n", ev->code, ev->value, remote);
    /* The RS2 II's wheel reports clockwise as KEY_RIGHT (RS2II.md). */
    if (model && model->volume_wheel && (code == KEY_RIGHT || code == KEY_LEFT))
        code = code == KEY_RIGHT ? KEY_VOLUMEUP : KEY_VOLUMEDOWN;
    /* The button under the knob reports KEY_NEXTSONG and the lowest KEY_PREVIOUSSONG:
     * HiBy's guide has previous first, so they are read the other way round (D71). The R3 Pro II's
     * two skip keys report the same way (D171). Not the headphone remote, whose clicks mean what
     * they report, and not the R1, whose one skip key reports KEY_NEXTSONG and is next. */
    if (!remote && oasis_device()->skip_keys_swapped && (code == KEY_NEXTSONG || code == KEY_PREVIOUSSONG))
        code = code == KEY_NEXTSONG ? KEY_PREVIOUSSONG : KEY_NEXTSONG;
    if (code == KEY_POWER) {
        /* Each one, while a screen lit by itself in a scan is looked into (D63). */
        printf("OASIS_POWER_KEY value=%d screen_off=%d remote=%d\n", ev->value, s->screen_off, remote);
        if (ev->value == 1) {
            s->power_down = true;
            s->power_at = now_ms();
            /* A dark screen lights at the press, not at letting go (D234): a tap and a hold, which opens the power
             * menu, both end with it lit, and the panel takes 0.4 s to come up on the M1 Plus as it is. */
            if (s->screen_off) {
                s->power_pressed = s->power_at;
                screen(s, true);
                s->power_woke = true;
            }
        } else if (ev->value == 0 && s->power_down) {
            s->power_down = false;
            if (s->power_woke)
                s->power_woke = false;
            else if (now_ms() - s->power_at < POWER_TAP_MS)
                screen(s, s->screen_off);
        } else if (ev->value == 0 && s->screen_off && (int32_t)(now_ms() - s->remote_quiet_until) < 0) {
            screen(s, true); /* the key that woke it, its press lost in the sleep */
        }
        return;
    }
    bool press = ev->value == 1, held = ev->value == 2;
    /* The screen-off lock (D52): with the screen dark, the buttons chosen in
     * Controls do nothing. Power always works; a seek begun before still ends. */
    int lock = dark_lock_bit(code, remote);
    if (lock && s->screen_off && oasis.dark_lock && (oasis.dark_lock_buttons & lock) &&
        !(ev->value == 0 && code == s->skip_key)) {
        if (press && !(s->lock_logged & lock)) { /* once a button, each dark spell */
            s->lock_logged |= lock;
            printf("OASIS_DARK_LOCKED key=%d remote=%d\n", code, remote);
        }
        return;
    }
    if (code == KEY_FN) {
        /* At a wake the kernel reports where the slider is, as a change each way: no slide (D73). */
        if ((int32_t)(now_ms() - s->remote_quiet_until) < 0)
            return;
        printf("OASIS_FN_EVENT value=%d at=%u\n", ev->value, now_ms());
        if (press) {
            s->fn_pending = true;
            s->fn_at = now_ms();
        } else if (ev->value == 0) {
            s->fn_pending = false; /* sprung back (one slide), or slid back (the second) */
            if (s->fn_held_done)
                s->fn_held_done = false; /* that was the hold: this is only letting go */
            else
                fn(s);
        }
        return;
    }
    if (ev->value == 0 && s->play_select_key && code == s->play_select_key) { /* let go before the hold: opened (D258) */
        s->play_select_key = 0;
        oasis_key(OASIS_KEY_PLAY);
        return;
    }
    if (ev->value == 0 && code == s->skip_key) { /* even locked meanwhile: a seek begun is finished */
        skip_release(s);
        return;
    }
    if (ev->value == 0 && code == s->volume_key)
        s->volume_key = 0;
    if (s->locked && (remote || held)) /* power and Fn stay live, and of the buttons the one that unlocks them (D474) */
        return;
    /* The R1's volume buttons are buttons like the others, set in Controls; the wheel and the remote's are the volume. */
    bool volume_button = (code == KEY_VOLUMEUP || code == KEY_VOLUMEDOWN) && !remote && oasis_device()->volume_buttons;
    switch (volume_button ? KEY_PLAYPAUSE : code) {
    case KEY_VOLUMEUP:
    case KEY_VOLUMEDOWN:
        if ((press || held) && !s->locked)
            volume_step(code == KEY_VOLUMEUP ? 1 : -1);
        break;
    case KEY_PLAYPAUSE:
    case KEY_NEXTSONG:
    case KEY_PREVIOUSSONG: {
        int button = code == KEY_VOLUMEUP     ? BTN_VOL_UP
                     : code == KEY_VOLUMEDOWN ? BTN_VOL_DOWN
                     : code == KEY_PLAYPAUSE  ? BTN_PLAY
                     : code == KEY_NEXTSONG   ? BTN_NEXT
                                              : BTN_PREV;
        if (remote) { /* its clicks mean what they report, whatever the buttons are set to */
            if (press) {
                oasis_key_remote = true; /* the track's, never Pocket's selection (D258) */
                button_press(s, code, button == BTN_PLAY ? FN_PLAY_PAUSE : button == BTN_NEXT ? FN_NEXT : FN_PREV);
                oasis_key_remote = false;
            }
            break;
        }
        if (held && code == s->volume_key) { /* the kernel's repeat; the R1's keys send none, and repeat on a timer */
            if (!oasis_device()->volume_buttons)
                volume_step(s->volume_direction);
            break;
        }
        if (press) {
            bool twice;
            int what = button_pressed(&s->twice, &oasis, button, now_ms(), s->locked, &twice);
            if (twice)
                printf("OASIS_BUTTON double %d\n", what);
            if (what != FN_NONE)
                button_press(s, code, what);
        } else if (ev->value == 0)
            button_released(&s->twice, &oasis, button);
        break;
    }
    default:
        break;
    }
}
/* Keys a backend thread reports (a headset remote through Sonix, say). */
static void backend_key(int k) {
    if (live && live->screen_off && oasis.dark_lock && (oasis.dark_lock_buttons & LOCK_REMOTE))
        return; /* the remote locked with the screen off (D52) */
    if (k == GUI_KEY_PLAY_PAUSE)
        oasis_key(OASIS_KEY_PLAY);
    else if (k == GUI_KEY_NEXT)
        oasis_key(OASIS_KEY_NEXT);
    else if (k == GUI_KEY_PREV)
        oasis_key(OASIS_KEY_PREV);
}

/* ---- Wi-Fi sync (D297) ----
 *
 * Oasis Core on a computer syncs this card over the network as a card in a reader (wifi_sync.h). The service runs
 * while its switch is on and the card is Oasis's to serve (not lent, not missing, not refused), and stops with the
 * session. Music plays on: while it plays, the computer is told the card can't be written, and waits (the user's
 * choice, 2026-11-21). What the computer waits for, the snapshot at its hello and the take-in at its done, is done
 * here on the interface thread; what its done changed is read again as a card back from a sync is (D224). */
#define WIFI_SYNC_HOME ALONE_HOME "/wifi-sync"
#define WIFI_SYNC_RETRY_MS 10000
static bool ws_inited, ws_init_failed, ws_pairing_seen; /* ws_up is declared above standby */
static char ws_why[160], ws_name[96], ws_busy_said[80];
static uint32_t ws_tried_at;
static bool ws_scan_owed, ws_scan_books;
static int ws_scan_plan;
static char ws_scan_folders[SYNC_FOLDERS_MAX][256];

/* The card's volume ID and file system, as the computer is told which card this is. */
static void card_identity(char *id, size_t id_size, char *fs, size_t fs_size) {
    id[0] = fs[0] = 0;
    FILE *m = fopen("/proc/mounts", "r");
    char line[512], dev[128], dir[256], type[32];
    while (m && fgets(line, sizeof(line), m)) {
        if (sscanf(line, "%127s %255s %31s", dev, dir, type) != 3 || strcmp(dir, CARD))
            continue;
        snprintf(fs, fs_size, "%s", strstr(type, "exfat") || !strcmp(type, "sdfat") ? "exfat" : strstr(type, "fat") ? "vfat" : type);
        uint8_t sector[512];
        char from_sector[16];
        int fd = open(dev, O_RDONLY | O_CLOEXEC);
        if (fd >= 0 && pread(fd, sector, sizeof(sector), 0) == (ssize_t)sizeof(sector) &&
            wifi_sync_volume(sector, id, id_size, from_sector, sizeof(from_sector)))
            snprintf(fs, fs_size, "%s", from_sector);
        if (fd >= 0)
            close(fd);
        break;
    }
    if (m)
        fclose(m);
}
static void ws_snapshot(void *user) {
    (void)user;
    lib_sonix_sync_snapshot(CARD);
}
static void pk_after_sync(void); /* below: music picked on the player */
/* In two steps, each said on the screen before it runs (D445): the computer's plays, favorites, ratings and places taken
 * in, whose writing holds this thread; then what is to be read again, and the snapshot. */
static bool ws_done(void *user, const char *computer, char (*changed)[256], int n, const WifiSyncProgress *what, int step, WifiSyncTook *took) {
    (void)user;
    static int taken;
    if (step == 0) {
        uint32_t from = now_ms();
        taken = lib_sonix_sync_take_in(CARD);
        *took = (WifiSyncTook){lib_sonix_sync_took.plays, lib_sonix_sync_took.favorites, lib_sonix_sync_took.places};
        printf("OASIS_WIFI_SYNC took in what %s sent in %u ms\n", computer, now_ms() - from);
        return true;
    }
    bool books = false;
    int plan = n < 0 || n > SYNC_FOLDERS_MAX ? -1 : n;
    for (int i = 0; i < plan; i++)
        snprintf(ws_scan_folders[i], sizeof(ws_scan_folders[i]), "%s", changed[i]);
    if (plan > 0)
        plan = oasis_sync_rescan_plan(ws_scan_folders, plan, &books);
    if (plan == 0 && what->playlists > 0) { /* playlists alone, their folder unnamed: a scan of it, for the M3U look after (D154) */
        snprintf(ws_scan_folders[0], sizeof(ws_scan_folders[0]), "%s", "Playlist");
        plan = 1;
    }
    ws_scan_plan = plan;
    ws_scan_books = books || plan < 0; /* the whole card's look never reads the books (D328) */
    ws_scan_owed = true;
    lib_sonix_sync_snapshot(CARD); /* what is current, for the next sync */
    pk_after_sync(); /* what was picked here and taken in (D327) */
    update_news_due |= oasis_alone; /* a firmware file it brought (D330): nothing starts afresh here, as after a lend */
    /* Sync now answered: the request goes, and what the sync did is said as Sync with Oasis says it (D224). */
    WifiSyncState st;
    wifi_sync_state(&st);
    OasisSyncAnswer a;
    char none[1][256];
    bool answered = st.want[0] && oasis_sync_answer(CARD, &a, none, 0) >= 0 && !strcmp(a.answered, st.want);
    if (answered) {
        wifi_sync_want(NULL);
        oasis_sync_request_clear(CARD);
    }
    printf("OASIS_WIFI_SYNC done from %s: took in %d, read again %d%s%s\n", computer, taken, plan, books ? ", books" : "",
           answered ? ", the request answered" : "");
    if (answered)
        oasis_sync_done(computer, a.copied, a.replaced, a.removed, a.playlists, a.plays_in, a.favorites_in);
    else if (what->written + what->replaced + what->removed + what->playlists > 0 || taken > 0)
        oasis_sync_done(computer, what->written, what->replaced, what->removed, what->playlists, 0, 0);
    return false;
}
static bool ws_sync_now(void) {
    char written[64] = "";
    if (!ws_up || oasis_no_card || oasis_card_problem)
        return false;
    lib_sonix_sync_snapshot(CARD);
    if (!lib_sonix_sync_request(CARD, written, sizeof(written)) || !written[0])
        return false;
    wifi_sync_want(written);
    return true;
}
static void ws_problem(char *out, size_t size) {
    if (oasis.wifi_sync && (oasis_no_card || oasis_card_lent))
        snprintf(out, size, "%s", oasis_words(oasis_card_lent ? "The card is shared with the computer" : "No card in the player"));
    else if (oasis.wifi_sync && oasis_card_problem)
        snprintf(out, size, "%s", oasis_words("The card can't be used now"));
    else
        snprintf(out, size, "%s", ws_why);
}
static void ws_name_of(char *out, size_t size) { snprintf(out, size, "%s", ws_name[0] ? ws_name : oasis_device()->product); }
/* Forgetting a computer for Wi-Fi sync takes with it the libraries its offers paired, which rest on that pairing and
 * nothing else (WIFI.md, "Ending it"; the user, 2026-12-03). One paired by code since rests on nothing and stays.
 * A sync pairing replaced at another key, or dropped to make room, counts as forgetting too, so wifi_sync.c calls
 * shared_forget_computer itself then (its setup's computer_unpaired), without forgetting the pairing it is replacing. */
static void ws_forget(const char *id) {
    shared_forget_computer(id);
    wifi_sync_forget(id);
}
static const OasisWifiSyncOps session_wifisync = {wifi_sync_state,     wifi_sync_computers, wifi_sync_pair_answer,
                                                  ws_forget,           wifi_sync_disconnect, wifi_sync_reconnect,
                                                  ws_sync_now,         ws_problem,          ws_name_of,
                                                  wifi_sync_last};
/* ---- The last sync, however it was done (D462, last_sync.h) ---- */

static struct {
    WifiSyncLast wifi; /* as it was at the start: what the card's record is held against */
    bool has_wifi;
    volatile bool reading;
} ls;
static LastSyncWifi ls_of(const WifiSyncLast *l) {
    return (LastSyncWifi){l->computer, l->ended - l->seconds, l->ended, l->outcome == WIFI_SYNC_DONE};
}
static bool ls_wifi(WifiSyncLast *l) { return oasis_wifi && wifi_sync_last(l); }
/* At nice 10: a full card's record is several megabytes, and music may be playing by now. */
static void *ls_thread(void *unused) {
    (void)unused;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    uint32_t from = now_ms();
    LastSyncWifi w = ls_of(&ls.wifi);
    last_sync_read(CARD, ls.has_wifi ? &w : NULL, (long long)time(NULL));
    printf("OASIS_LAST_SYNC read in %u ms\n", now_ms() - from);
    __sync_synchronize();
    ls.reading = false;
    return NULL;
}
static bool ls_ask(LastSyncOther *out, bool *reading, bool *unread) {
    WifiSyncLast l = {0};
    bool wifi = ls_wifi(&l);
    LastSyncWifi w = ls_of(&l);
    *reading = ls.reading;
    *unread = last_sync_unread();
    return last_sync_other(wifi ? &w : NULL, out);
}
/* At each start, once the card is up: it was lent, or out, or neither, and its record says whether a computer synced it. */
static void ls_start(bool returned) {
    char computer[WIFI_SYNC_NAME];
    long long began;
    if (!oasis_alone)
        return;
    last_sync_open(ALONE_HOME "/last-sync.json");
    if (oasis_wifi) {
        wifi_sync_open(WIFI_SYNC_HOME);
        if (last_sync_cut_off(computer, sizeof(computer), &began))
            wifi_sync_last_cut(computer, began);
    }
    oasis_last_sync = ls_ask;
    if (oasis_no_card || oasis_card_problem || !last_sync_look(CARD, returned))
        return;
    ls.has_wifi = ls_wifi(&ls.wifi);
    pthread_t t;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 256 * 1024);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    ls.reading = true;
    if (pthread_create(&t, &a, ls_thread, NULL))
        ls.reading = false;
    pthread_attr_destroy(&a);
}
static void ls_began(const char *computer) { last_sync_wifi_began(computer, (long long)time(NULL)); }
static void ls_left(const char *computer) { last_sync_wifi_left(CARD, computer, (long long)time(NULL)); }
static void ws_start(void) {
    if (!ws_inited && !ws_init_failed) {
        ws_inited = wifi_sync_init(WIFI_SYNC_HOME, ws_why, sizeof(ws_why));
        ws_init_failed = !ws_inited;
        if (ws_init_failed)
            printf("OASIS_WIFI_SYNC can't be set up: %s\n", ws_why);
    }
    if (!ws_inited)
        return;
    char id[96], model[96], firmware[128], storage[16], format[16];
    if (!lib_sonix_sync_who(id, sizeof(id), model, sizeof(model), firmware, sizeof(firmware))) {
        snprintf(ws_why, sizeof(ws_why), "%s", oasis_words("This player has no ID to be known by"));
        return;
    }
    card_identity(storage, sizeof(storage), format, sizeof(format));
    snprintf(ws_name, sizeof(ws_name), "%s", model);
    WifiSyncSetup setup = {.card = CARD, .home = WIFI_SYNC_HOME, .player_id = id, .model = model, .name = ws_name,
                           .firmware = firmware, .version = OASIS_VERSION, .program = OASIS_PROGRAM, .storage = storage, .format = format,
                           .library_offered = shared_offer, .computer_unpaired = shared_forget_computer,
                           .take_backup = backup_take_asked,
                           .sync_began = ls_began, .sync_over = last_sync_wifi_over, .record_left = ls_left};
    ws_up = wifi_sync_start(&setup);
    WifiSyncState st;
    wifi_sync_state(&st);
    snprintf(ws_why, sizeof(ws_why), "%s", ws_up ? "" : st.error);
    printf("OASIS_WIFI_SYNC %s: id=%s storage=%s format=%s\n", ws_up ? "on" : "not started", id, storage[0] ? storage : "?",
           format[0] ? format : "?");
}
/* ---- Music picked on the player (D327) ----
 *
 * A paired computer's shared library browsed on this player and ticked: the network's side is shared_library.c, with a
 * thread of its own; the card's is picks.c, read here on a thread, as sync.json is several megabytes on a full card and the
 * interface can't wait for it. The thread has the Picks while it runs, and the pages none. */
#define SHARED_HOME ALONE_HOME "/shared-library"
enum { PK_OPEN, PK_RELOAD, PK_AFTER };
static struct {
    pthread_t thread;
    bool running, again;
    volatile bool done;
    int job, result;
    char player[96], library[96];
    Picks *p;
} pk;
static bool sh_dark;
static void *pk_thread(void *unused) {
    (void)unused;
    if (pk.job == PK_OPEN)
        pk.p = picks_open(CARD, pk.player, pk.library);
    else if (pk.job == PK_RELOAD)
        picks_reload(pk.p);
    else
        pk.result = picks_after_sync(CARD, pk.player);
    __sync_synchronize();
    pk.done = true;
    return NULL;
}
static bool pk_start(int job) {
    pthread_attr_t a;
    pk.job = job;
    pk.done = false;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 256 * 1024);
    pk.running = !pthread_create(&pk.thread, &a, pk_thread, NULL);
    pthread_attr_destroy(&a);
    return pk.running;
}
static void pk_finish(bool wait) {
    if (!pk.running || (!wait && !pk.done))
        return;
    pthread_join(pk.thread, NULL);
    pk.running = false;
    if (pk.job == PK_AFTER && pk.result != PICKS_NONE)
        printf("OASIS_PICKS %s\n", pk.result == PICKS_TAKEN ? "taken in" : "waiting to be taken in");
    if (pk.again && !wait) {
        pk.again = false;
        pk_after_sync();
    }
}
static bool pk_card(void) {
    char model[96], firmware[128];
    return !oasis_no_card && !oasis_card_problem && !oasis_card_lent &&
           lib_sonix_sync_who(pk.player, sizeof(pk.player), model, sizeof(model), firmware, sizeof(firmware));
}
static void pk_after_sync(void) {
    if (!oasis_shared)
        return;
    if (pk.running)
        pk.again = true;
    else if (pk_card())
        pk_start(pk.p ? PK_RELOAD : PK_AFTER);
}
static void pk_drop(void) {
    pk.again = false;
    pk_finish(true);
    picks_free(pk.p);
    pk.p = NULL;
    pk.library[0] = 0;
}
/* The pages left: what is read of the card goes, unless it is being read now (then it is the next one's to let go). */
static void pk_let_go(void) {
    pk_finish(false);
    if (!pk.running)
        pk_drop();
}
static void pk_want(const char *library) {
    pk_finish(false);
    if (pk.running || (pk.p && !strcmp(pk.library, library)))
        return;
    pk_drop();
    if (!pk_card())
        return;
    snprintf(pk.library, sizeof(pk.library), "%s", library);
    pk_start(PK_OPEN);
}
static Picks *pk_get(void) {
    pk_finish(false);
    return pk.running ? NULL : pk.p;
}
static int pk_send(void) {
    Picks *p = pk_get();
    struct timeval t;
    gettimeofday(&t, NULL);
    if (!p || !picks_write(p, (long long)t.tv_sec * 1000 + t.tv_usec / 1000))
        return SHARED_SEND_FAILED;
    int added, removed, changes = picks_changes(p, &added, &removed);
    static WifiSyncComputer computers[WIFI_SYNC_COMPUTERS];
    /* The file first, then the request, then want (WIFI.md): the last two are Sync now's. */
    bool asked = changes && ws_up && wifi_sync_computers(computers, WIFI_SYNC_COMPUTERS) > 0 && ws_sync_now();
    printf("OASIS_PICKS sent: %d to add, %d to take off%s\n", added, removed, asked ? ", a sync asked for" : "");
    return asked ? SHARED_SEND_ASKED : SHARED_SEND_KEPT;
}
/* The listener's identity, made or read when first wanted. */
static bool sh_ready(void) {
    static bool made; /* once: the pages ask each frame */
    static uint32_t tried;
    if (made)
        return true;
    if (tried && now_ms() - tried < WIFI_SYNC_RETRY_MS)
        return false;
    tried = now_ms() | 1;
    char id[96] = "", model[96] = "", firmware[128];
    lib_sonix_sync_who(id, sizeof(id), model, sizeof(model), firmware, sizeof(firmware));
    made = shared_setup(SHARED_HOME, model[0] ? model : oasis_device()->product, id, NULL, 0);
    return made;
}
static void sh_find(bool on) {
    if (!on || sh_ready())
        shared_find(on);
}
static int sh_libraries(SharedLibrary *out, int max) { return sh_ready() ? shared_libraries(out, max) : 0; }
static void sh_open(const char *id) {
    if (sh_ready())
        shared_open(id);
}
static bool sh_awake(void) { return live && !live->screen_off; }
static const OasisSharedOps session_shared = {
    shared_state, sh_awake, sh_find, sh_libraries, shared_pair_found, shared_pair_address, shared_pair_cancel, shared_forget, sh_open,
    shared_leave, shared_info_again, shared_view, shared_total, shared_row, shared_again, shared_collect, shared_collected,
    shared_estimate, shared_estimate_clear, pk_want, pk_get, pk_let_go, pk_send};
/* Each pass: no connection held with the screen dark (the page makes it again), and nothing of a card that is gone. */
static void shared_poll(Session *s) {
    if (!oasis_shared)
        return;
    if (s->screen_off && !sh_dark) {
        shared_pair_cancel();
        shared_leave();
        shared_find(false);
    }
    sh_dark = s->screen_off;
    SharedState st;
    shared_state(&st);
    if (st.pairing != SHARED_PAIR_NONE) /* its digits stay lit while the listener is at the computer, as Wi-Fi sync's do */
        s->active_at = now_ms();
    pk_finish(false);
    if (pk.p && !pk.running && (oasis_no_card || oasis_card_problem || oasis_card_lent))
        pk_drop();
}

/* Each pass: started and stopped by the switch and the card; what a connection waits for done; music playing said;
 * a computer asking to pair lights the screen, and keeps it lit while its code shows. */
static void wifi_sync_poll(Session *s) {
    if (!oasis_wifisync)
        return;
    bool want = oasis.wifi_sync && !oasis_no_card && !oasis_card_problem && !oasis_card_lent;
    if (want && !ws_up && (!ws_tried_at || now_ms() - ws_tried_at >= WIFI_SYNC_RETRY_MS)) {
        ws_tried_at = now_ms();
        ws_start();
    } else if (!want && ws_up) {
        wifi_sync_stop();
        ws_up = false;
        ws_why[0] = 0;
        ws_tried_at = 0;
        ws_busy_said[0] = 0;
    }
    if (!ws_up)
        return;
    const char *why = "";
    if (lib->playing())
        why = oasis_words("Music is playing from the card");
    if (strcmp(why, ws_busy_said)) {
        snprintf(ws_busy_said, sizeof(ws_busy_said), "%s", why);
        wifi_sync_set_busy(why);
    }
    static const WifiSyncMain main_work = {ws_snapshot, ws_done, NULL};
    wifi_sync_main(&main_work);
    WifiSyncState st;
    wifi_sync_state(&st);
    if (st.pairing && !ws_pairing_seen && s->screen_off)
        screen(s, true);
    if (st.pairing)
        s->active_at = now_ms();
    ws_pairing_seen = st.pairing;
}

static int loop(rs2ii_preview_surface_t *surface, int pipe, void *context) {
    Session *s = context;
    live = s;
    s->surface = surface;
    s->lit = backlight_now();
    /* LVGL's clock: animations, long presses, input and refresh timers run on it. */
    lv_tick_set_cb(now_ms);
    /* The backend starts only now, with the installed player paused: its
     * audio_init() writes the output level, and only one of the two may. */
    uint32_t t0 = now_ms();
    /* Handing back to SonixOS at the end, as it had them. Alone, no one to hand to; and none on a
     * player with no Darwin board, where the writes only fail (seen on the R1). */
    const sysinfo_model_t *board = sysinfo_model();
    if (!oasis_alone && (!board || board->darwin))
        queue_darwin_restore();
    /* However the session ends, Sonix gets its panel back powered. */
    printf("OASIS_BLANK_RESTORE queued=%d\n", rs2ii_lease_restore_file(FB_BLANK, "0\n"));
    const char *data = DATA;
    snprintf(queue_file, sizeof(queue_file), "%s/queue.txt", DATA);
    bool returned = false, lend_failed = false;
    if (oasis_alone) {
        check_marker_now(); /* Check card: a repair from before, still running or cut short, before any mount */
        if (getenv(FORMAT_ENV)) { /* D292: before anything has the card open */
            char asked[256];
            snprintf(asked, sizeof(asked), "%s", getenv(FORMAT_ENV));
            unsetenv(FORMAT_ENV);
            unsetenv(LEND_ENV);
            format_now(asked);
        }
        if (getenv(CHECK_ENV)) { /* Check card: the same, before anything has the card open; asked once, never again */
            char asked[200];
            snprintf(asked, sizeof(asked), "%s", getenv(CHECK_ENV));
            unsetenv(CHECK_ENV);
            unsetenv(LEND_ENV);
            check_now(asked);
        }
        if (getenv(LEND_ENV)) {
            second_lent = !strcmp(getenv(LEND_ENV), LEND_SECOND);
            unsetenv(LEND_ENV);
            /* A computer that reset the port, its last tries not over: the reader waits for them (D272). */
            uint32_t settle = pd_settle_left(now_ms());
            if (settle)
                printf("OASIS_USB_PORT the reader waits %u ms for the computer's last tries\n", (unsigned)settle);
            for (uint32_t waited = 0; waited < settle; waited += 100)
                usleep(100 * 1000);
            port_hold_sink(); /* before the reader is on the controller: the computer finds it once, as a device (D223) */
            oasis_card_lent = second_lent ? card_second_lend() : card_lend(CARD);
            lend_failed = !oasis_card_lent;
            oasis_card_syncing = oasis_card_lent && getenv(SYNC_ENV); /* the request stays for the start it comes back to */
            if (oasis_card_lent && card_adb_controller()[0]) {
                /* However this ends: the reader off the controller, ADB's back on. */
                char value[80];
                snprintf(value, sizeof(value), "%s\n", card_adb_controller());
                rs2ii_lease_restore_file(DAC_UDC, "\n");
                rs2ii_lease_restore_file(ADB_UDC, value);
            }
        }
        returned = getenv(RETURNED_ENV) != NULL;
        unsetenv(RETURNED_ENV);
        oasis_no_card = oasis_card_lent || !card_bring_up(CARD);
        printf("OASIS_CARD %s\n", oasis_no_card ? "none" : "ready");
        /* The second slot's (D411): its songs are kept in the first card's library, so it waits for that one. */
        lib_sonix_second("", false); /* none, and on a player with one slot: another's songs on this card wait */
        if (oasis_device()->second_host && !oasis_no_card) {
            char which[200] = "";
            second_ready = card_second_bring_up();
            /* One the kernel is still finding, as at power-on: waited for a moment, not to start twice over it. */
            for (int i = 0; i < 5 && !second_ready && card_second_in_slot(); i++) {
                usleep(200 * 1000);
                second_ready = card_second_bring_up();
            }
            if (second_ready && !card_second_id(which, sizeof(which)))
                snprintf(which, sizeof(which), "unknown");
            printf("OASIS_CARD the second %s\n", second_ready ? "ready" : card_second_in_slot() ? "not yet" : "none");
            lib_sonix_second(second_ready ? which : "", false);
        }
        /* Set up by Oasis Core on a computer: Sync with Oasis is offered for it (D224). */
        oasis_card_set_up = !oasis_no_card && !access(under(CARD, "/.oasis-sync/card.json"), F_OK);
        if (!oasis_no_card) {
            bool has_library;
            oasis_card_problem = card_problem(&has_library);
            if (oasis_card_problem) {
                printf("OASIS_CARD problem=%d library=%d\n", oasis_card_problem, has_library);
                oasis_no_card = !has_library;
            }
        }
        /* The read-only watch's starting point: mounted to be written, full or not. */
        card_rw_at_start = !oasis_no_card && card_check_mount_ro("/proc/self/mountinfo", CARD) == 0 &&
                           (!oasis_card_problem || oasis_card_problem == CARD_FULL);
        settings_copy_folder(oasis_device()->settings_dir); /* this player's own copy on the card (D172) */
        if (!oasis_no_card && !oasis_card_problem) { /* what a computer's put-back cut short left (D293) */
            int tidied = card_tidy(CARD);
            if (tidied)
                printf("OASIS_CARD_TIDY %d left by a put-back taken away\n", tidied);
        }
        if (!oasis_no_card) {
            bool had_settings = !access(ALONE_HOME "/prefs.txt", F_OK);
            BackupPlaces places = backup_places();
            if (!backup_apply_staged(&places, restored_from, sizeof(restored_from)))
                restored_from[0] = 0;
            settings_back = settings_copy_restore(DATA);
            OasisBackup newest;
            /* nothing came back: a backup is offered, this player's newest, never another's (D172) */
            backup_offer_due = !had_settings && !restored_from[0] && access(ALONE_HOME "/prefs.txt", F_OK) &&
                               backup_newest_here(&places, &newest) == 1;
            /* D431: with a backup of this player's on the card it has been in use, whatever was lost since */
            lib_sonix_new_setup = !restored_from[0] && settings_copy_new_setup(DATA) && backup_newest_here(&places, &newest) != 1;
        } else
            settings_copy_no_card();
        if (oasis_no_card) {
            data = NO_CARD_DATA;
            snprintf(queue_file, sizeof(queue_file), "%s", NO_CARD_DATA "/queue.txt");
        } else
            lib_sonix_fallback_dir = NO_CARD_DATA;
        lib_sonix_kept_config = ALONE_HOME "/config.ini";
    }
    uint32_t start_card = now_ms() - t0; /* D246: where a start's time goes, said with the ready line */
    if (!lib_sonix_open(CARD, data)) {
        puts("OASIS_SESSION_BACKEND_FAILED");
        return -1;
    }
    if (lib_sonix_fell_back) { /* it looked well and would not open: as a card with none (D106) */
        puts("OASIS_CARD the library would not open: none");
        oasis_no_card = true;
        if (!oasis_card_problem)
            oasis_card_problem = CARD_NO_USE;
        data = NO_CARD_DATA;
        snprintf(queue_file, sizeof(queue_file), "%s", NO_CARD_DATA "/queue.txt");
    }
    clock_init(); /* the time zone, for all that follows, and the time if the system's is behind */
    clock_place_start(); /* the place chosen (D410) */
    power_reason_note();
    oasis_clock_unset = !clock_is_set();
    oasis_clock_12h = !clock_use_24h();
    /* Where the last session left off, paused, before the screens are drawn. */
    uint32_t start_library = now_ms() - t0;
    bool resumed = lib_sonix_restore_queue(queue_file);
    uint32_t start_queue = now_ms() - t0;
    oasis_glue_handlers(backend_key, oasis_notice, oasis_volume);
    oasis_brightness_get = brightness_get;
    if (!oasis_device()->no_dac_mode) { /* none where Sonix's cannot start (the M1 Plus, D226) */
        oasis_dac_set = dac_set;
        oasis_dac_get = dac_get;
    }
    if (oasis_alone) {
        oasis_card_lend = card_lend_asked;
        if (second_ready)
            oasis_card_lend_second = card_lend_second_asked; /* D411 */
        oasis_card_sync = card_sync_asked; /* D224 */
        oasis_card_take_back = card_back_asked;
        oasis_card_format_look = format_look; /* D292 */
        oasis_card_format = format_asked;
        oasis_card_check_look = check_look; /* Check card */
        oasis_card_check = check_asked;
        oasis_power_choice = power_choice;
        oasis_sonixos_there = !access("/usr/bin/sonix_player", X_OK);
        /* The AP80 Pro Max's image (D186): HiBy OS beside Oasis, its boot choice read by oasis_boot_key. Not in a
         * session on the stock image, which goes back to HiBy whatever is chosen. */
        if (!oasis_sonixos_there && !access("/usr/bin/oasis_boot_key", X_OK) && !access("/usr/bin/hiby_player", X_OK))
            oasis_sonixos_there = oasis_stock_os = true;
        oasis_update_install = update_install_asked;
        oasis_update_back = update_back;
        oasis_screenshot = screenshot_asked;
        oasis_reset_settings_asked = reset_asked;
        oasis_backups_list = backups_listed; /* D153 */
        oasis_backup_now = backup_now_asked;
        oasis_backup_restore = backup_restore_asked;
        oasis_backup_delete = backup_delete_asked;
        oasis_firmware_begin = firmware_begin;
        oasis_firmware_state = firmware_file_state;
        oasis_firmware_install = firmware_install_asked;
        const char *firmware_stem = firmware_update_stem();
        snprintf(oasis_firmware_file, sizeof(oasis_firmware_file), "%s.upt", firmware_stem ? firmware_stem : "update");
        oasis_firmware_there = !oasis_no_card && firmware_file_find(CARD, firmware_stem, firmware_path, sizeof(firmware_path));
        if (oasis_firmware_there) { /* as the file spells it */
            const char *name = strrchr(firmware_path, '/');
            snprintf(oasis_firmware_file, sizeof(oasis_firmware_file), "%s", name ? name + 1 : firmware_path);
        }
        update_look(CARD, &oasis_update_state);
        oasis_update_relook = update_relook; /* D240 */
        oasis_by_itself = oasis_alone;
        oasis_clock_get = clock_read;
        oasis_clock_set = clock_write;
        oasis_clock_hours = clock_hours;
        oasis_clock_place = clock_place_write;
        clock_set_change_hook(clock_heard); /* before the radios, whose join asks for the time (D393) */
    }
    /* The port allowed to take a DAC (D55); Sonix asks the same at its start. Not while a computer has the card, nor
     * with power on the cable: a Mac's shows no partner, and dual role then took the cable from it (D223). The poll
     * offers dual role once the cable has been gone a while, as before. */
    if (!oasis_card_lent && !usb_vbus_present())
        usbaudio_init();
    /* ADB's gadget off the controller while the port is quiet, where a bound gadget keeps it from being the host end
     * (D317). Done in Sonix's USB audio poll, which Makefile.sonix hooks. */
    if (oasis_device()->usb_out_frees_gadget)
        usb_release_setup("", rs2ii_lease_restore_file);
    oasis_brightness_set = brightness_set;
    /* Sonix's own delay until Oasis's preferences have one of their own. */
    oasis_screen_off_default = (int)config_get_int("power", "screen_off_seconds", 300);
    oasis_standby_default = config_get_int("power", "standby_mem", 1) != 0;
    oasis_lock_toggle = lock_toggle; /* D84 */
    oasis_lock_state = lock_state;
    oasis_charge_controls = axpcharge_applies() && !oasis_device()->no_charge_controls;
    oasis_charge_limit_default = config_get_bool("power", "charge_limit_80", false);
    /* The R3 Pro II's charger is an MP2731, not the PMIC's (D238). SonixOS's open driver for it keeps a limit by
     * itself, given a percentage: stops there, starts again 3 % below, whatever user space is doing. Only where that
     * file is: without it the limit would need Sonix's own tick, which Oasis does not run. Begun from SonixOS's own
     * choice, any limit of its 80 to 95 % as on. */
    if (!oasis_charge_controls && power_charge_limit_supported() &&
        !access("/sys/class/power_supply/mp2731-charger/charge_limit_percent", W_OK)) {
        oasis_charge_controls = oasis_charge_limit_only = true;
        oasis_charge_limit_default = config_get_int("power", "charge_limit", 100) < 100;
        oasis_charge_slow_driver = !access(MP2731_CURRENT, W_OK); /* D243 */
    }
    oasis_charge_slow_default = config_get_bool("power", "charge_500ma", false);
    oasis_led_control = status_light_drivable(oasis_device()->status_light); /* its row in Settings (D279) */
    oasis_led_default = config_get_bool("power", "led_on", true) ? LED_ON : LED_OFF;
    int standby_after = (int)config_get_int("power", "standby_mem_seconds", 60);
    oasis_standby_seconds = standby_after < STANDBY_MIN_SECONDS ? STANDBY_MIN_SECONDS : standby_after;
    s->standby_ms = (uint32_t)oasis_standby_seconds * 1000;
    /* Alone, nothing else brings it back: at a cold start the panel is lit at the
     * level the boot logo's script sets, not the one chosen (D86). */
    int kept = oasis_alone ? (int)config_get_int("screen", "brightness", -1) : -1;
    if (kept >= 5)
        s->lit = kept;
    /* Sonix may have put its own screen out before the session began: it fades
     * to its minimum and powers the panel down. Wake the panel, and take a level
     * someone can see: Sonix's chosen one, as its own wake does (power.c, its
     * floor of 20), or else most of the way up. */
    else if (s->lit < 20) {
        int chosen = (int)config_get_int("screen", "brightness", -1), max = backlight_max();
        s->lit = chosen >= 20 ? chosen : (max > 0 ? max : 100) * 45 / 100;
    }
    write_number(FB_BLANK, 0);
    usleep(SCREEN_ON_SETTLE_US);
    if (backlight_level(s->lit) != s->lit) { /* a top level kept from before D165: saved as the new top */
        s->lit = backlight_level(s->lit);
        brightness_unsaved = true;
    }
    backlight_set(s->lit);
    printf("OASIS_SCREEN start backlight=%d\n", backlight_now());
    uint32_t start_screen = now_ms() - t0;
    oasis_prefs_path(oasis_alone ? ALONE_HOME "/prefs.txt" : under(DATA, "/prefs.txt"));
    if (oasis_alone)
        oasis_pins_path(oasis_no_card ? "" : under(DATA, "/pins.txt"));
    if (!oasis_init()) {
        puts("OASIS_SESSION_UI_FAILED");
        lib_sonix_close();
        return -1;
    }
    /* The radios, alone only: a guest's SonixOS, only paused, still owns them (wireless.h). */
    uint32_t start_page = now_ms() - t0;
    if (oasis_alone)
        oasis_wireless_start();
    if (oasis_alone && oasis_wifi) { /* D393 */
        oasis_clock_auto_get = clock_auto_read;
        oasis_clock_auto_set = clock_auto_write;
    }
    oasis_wifisync = oasis_alone && oasis_wifi ? &session_wifisync : NULL; /* D297 */
    oasis_shared = oasis_wifisync ? &session_shared : NULL;                /* D327 */
    if (oasis_alone && oasis_wifi) /* the player's own update over Wi-Fi (D336): never where there is no radio */
        oasis_online_begin(CARD, oasis.update_online);
    pk_after_sync(); /* the card may be back from a computer that took the picks in */
    ls_start(returned);
    printf("OASIS_START card=%u library=%u queue=%u screen=%u first_page=%u radios=%u\n", start_card, start_library - start_card,
           start_queue - start_library, start_screen - start_queue, start_page - start_screen, now_ms() - t0 - start_page);
    printf("OASIS_SESSION_READY ms=%u volume=%d tracks=%d albums=%d resumed=%d screen_off=%d\n", now_ms() - t0,
           get_volume_percent(), lib->count(LIST_TRACKS, -1), lib->count(LIST_ALBUMS, -1), resumed,
           oasis.screen_off);
    s->active_at = s->remote_quiet_until = now_ms();
    uint32_t queue_saved_at = now_ms();
    s->began_at = queue_saved_at;
    volume_show();
    /* The status LED goes back to Sonix as Sonix left it, whatever the session
     * lights meanwhile: its LED code writes only on a change, so it must find
     * the pattern it last wrote (D53), or on the R1 the red's trigger and the
     * blue's brightness (D279). Queued before anything is lit. */
    StatusLightStep light[STATUS_LIGHT_STEPS];
    int light_steps = status_light_saved(oasis_device()->status_light, light);
    if (light_steps) {
        bool queued = true;
        char said[96] = "";
        for (int i = 0; i < light_steps; i++) {
            queued = queued && rs2ii_lease_restore_file(light[i].path, light[i].value);
            size_t at = strlen(said);
            snprintf(said + at, sizeof(said) - at, " %s=%.*s", light[i].name, (int)strcspn(light[i].value, "\n"),
                     light[i].value);
        }
        printf("OASIS_LED_RESTORE queued=%d%s\n", queued, said);
        int kind = oasis_device()->status_light; /* Sonix's own lights; the F28's and the M1 Plus's are Oasis's */
        if (queued && kind != STATUS_LIGHT_PLAIN && kind != STATUS_LIGHT_RGB)
            led_init();
    }
    /* Before the first charge_apply: what a wall charger may give here, and the driver's own figures put back at the
     * end (D464). */
    charger_setup("", oasis_device()->charge_wall_ma, oasis_device()->charge_by_heat, oasis_device()->charge_by_level,
                  rs2ii_lease_restore_file);
    oasis_dac_charge_control = !oasis_device()->no_dac_mode && charger_can_hold(); /* D513: the USB DAC page's switch */
    /* The charge switches, asserted as Sonix's tick would (axpcharge.h), and
     * the status light: Oasis's Power settings, begun from Sonix's (D54). */
    charge_apply(s);
    light_apply(s);
    /* The library (D60): how a look for changes reads, and, when that is on,
     * one a few seconds in, behind the first screen and the album counts. */
    lib->scan_retagged(oasis.scan_retagged);
    /* Back from a computer (D73), as Sonix does, whatever the setting: it is why the card went. */
    if (lend_failed)
        oasis_notice("The card can't be shared right now");
    if (oasis_card_problem == CARD_READ_ONLY && !oasis_no_card && oasis_card_check_look && card_disk_ro() == 0)
        check_ro_pending = RO_WATCH_OFFER; /* the offer to check it, at the first lit screen (Check card) */
    else if (oasis_card_problem && !oasis_no_card)
        oasis_card_problem_notice();
    update_news_due = oasis_alone; /* once what is told below, and what a sync did, is over */
    if (oasis_alone) {
        char news[80];
        update_outcome(&oasis_update_state, news, sizeof(news));
        if (news[0])
            oasis_notice(news);
        if (restored_from[0]) {
            char text[96];
            snprintf(text, sizeof(text), oasis_words("Restored the backup from %s"), restored_from);
            oasis_notice(text);
        } else if (settings_back)
            oasis_notice("Settings restored from the card");
        if (!access(FIRMWARE_FAILED, F_OK)) {
            unlink(FIRMWARE_FAILED);
            oasis_notice("The firmware update couldn't start");
        }
        if (!access(CARD_FORMATTED, F_OK)) { /* D333: the start after the restart a format ended in */
            char *made = card_text(CARD_FORMATTED, 16);
            unlink(CARD_FORMATTED);
            if (made && format_outcome < 0) {
                format_outcome = CARD_FORMAT_OK;
                format_made = !strncmp(made, "FAT32", 5) ? CARD_FS_FAT32 : CARD_FS_EXFAT;
            }
            free(made);
        }
        if (format_outcome == CARD_FORMAT_OK) /* D292 */
            oasis_notice(format_made == CARD_FS_FAT32 ? "The card is formatted as FAT32" : "The card is formatted as exFAT");
        else if (format_outcome >= 0)
            oasis_notice(oasis_card_format_words(format_outcome));
        if (check_outcome >= 0) /* Check card: what the top of this start found */
            oasis_card_check_told(check_outcome, check_refused, check_rescued, check_fs);
    }
    oasis_notice_wait(); /* the sheet for a computer on the cable comes up over any of these */
    /* Back from the computer: what Oasis Core on it sent (plays, favourites, places) is taken in before the look for
     * changes (D220). The look still reads the whole card, as files may have been copied there by hand as well. */
    if (returned && !oasis_no_card && !oasis_card_problem)
        lib_sonix_sync_take_in(CARD);
    /* Back from a Sync with Oasis (D224): the computer said what it changed, and only that is read again. Answered or
     * not, the request goes, and with a lend that failed too. */
    static char sync_folders[SYNC_FOLDERS_MAX][256];
    int sync_plan = -2;
    bool sync_books = false;
    const char *asked = oasis_alone && !oasis_card_lent ? getenv(SYNC_ENV) : NULL;
    if (asked) {
        if (returned && !oasis_no_card && !oasis_card_problem) {
            sync_plan = sync_answered(asked, sync_folders, &sync_books);
            if (sync_plan != -2)
                oasis_notice_wait(); /* what it did, told once any sheet has gone */
        }
        if (!oasis_no_card)
            oasis_sync_request_clear(CARD);
        unsetenv(SYNC_ENV);
    } else if (oasis_alone && !oasis_no_card && !oasis_card_lent)
        oasis_sync_request_clear(CARD); /* one left on a card pulled out mid-sync: never answered later, uninvited */
    /* A card that cannot take what they would write is not scanned behind the user's back. */
    uint32_t scan_due = (oasis.scan_auto || returned) && !oasis_no_card && !oasis_card_problem ? now_ms() + 5000 : 0;
    bool books_due = returned && !oasis_no_card && !oasis_card_problem && !access(BOOKS_FOLDER, F_OK);
    bool look_owed = getenv(LOOK_ENV) != NULL; /* one cut short by the last lend: whole, whatever was answered */
    if (oasis_alone && !oasis_card_lent)
        unsetenv(LOOK_ENV);
    if (look_owed && !oasis_card_lent && !oasis_no_card && !oasis_card_problem) {
        puts("OASIS_SYNC the look for changes cut short before is owed: the whole card");
        sync_plan = -1;
        scan_due = now_ms() + 5000;
    }
    if (sync_plan >= 0) { /* answered, with the folders to read: none, and nothing is (the setting's look included) */
        scan_due = sync_plan > 0 ? now_ms() + 5000 : 0;
        books_due = sync_books && !access(BOOKS_FOLDER, F_OK);
    }
    /* Owed on the card (D325): by this player before a restart, or by another the card has been in. Back from a lend the
     * look is due above already, as narrow as the answer said; else it is the whole card's, its books too. */
    look_kept = false;
    if (oasis_alone && !oasis_card_lent && !oasis_no_card && !oasis_card_problem) {
        if (returned)
            look_kept = true;
        else if ((look_kept = look_owed_take(DATA))) {
            puts("OASIS_LOOK owed from before a restart: the whole card");
            sync_plan = -1;
            scan_due = now_ms() + 5000;
            books_due = !access(BOOKS_FOLDER, F_OK);
        }
    }
    /* A second card that was not in at the last start: new, or from a computer that may have changed it (D411). */
    if (lib_sonix_second_came() && !oasis_no_card && !oasis_card_problem) {
        sync_plan = -1;
        scan_due = now_ms() + 5000;
    }
    unsigned frames = 0, iterations = 0;
    uint32_t timers_due = now_ms(); /* when LVGL's next timer runs, as its handler said at the last pass */
    uint32_t drawn_at = now_ms();   /* the last frame posted */
    lv_timer_t *reader = lv_indev_get_read_timer(s->pointer);
    bool idle = false; /* and the pointer's reader paused (D234) */
    while (!oasis_done && !s->leaving && !rs2ii_display_lease_interrupted()) {
        surface->heartbeat++;
        struct pollfd p[2 + KEY_SLOTS + 1];
        int n = 0;
        p[n++] = (struct pollfd){.fd = pipe, .events = POLLHUP | POLLERR};
        p[n++] = (struct pollfd){.fd = s->touch, .events = POLLIN};
        for (int i = 0; i < s->key_count; i++)
            p[n++] = (struct pollfd){.fd = s->keys[i], .events = POLLIN};
        p[n++] = (struct pollfd){.fd = oasis_post_fd(), .events = POLLIN};
        int wait = s->screen_off ? 100 : oasis_frame_wait_ms();
        if (!s->screen_off) {
            /* Nothing drawn, touched or pressed for a while, no button held and no finger down: the loop waits up to
             * IDLE_WAIT_MS, not 4, and the pointer's reader, which LVGL runs every 8 ms, is paused until a touch
             * (D234). Input and posted work still wake it at once, LVGL's timers when they are due (the screen's
             * once something has changed, an animation's), and what the update looks at (playback, covers come in,
             * the radios) is seen within IDLE_WAIT_MS: on Home, 20 passes a second where there were 250. */
            uint32_t now = now_ms();
            bool still = now - drawn_at >= IDLE_AFTER_MS && now - s->active_at >= IDLE_AFTER_MS && !oasis_dirty &&
                         wait >= 4 && !s->power_down && !s->skip && !s->volume_key && !s->fn_pending && !s->twice.first &&
                         !s->light_wait && lv_indev_get_state(s->pointer) == LV_INDEV_STATE_RELEASED;
            if (still != idle && reader) {
                if (still)
                    lv_timer_pause(reader);
                else
                    lv_timer_resume(reader);
            }
            idle = still;
            if (idle)
                wait = IDLE_WAIT_MS;
            /* Not past LVGL's next timer, a scrolling list's next frame among them, nor long past a frame the guardian
             * was still copying when it was posted: at the next 4 ms they came 16 to 20 ms apart (D232). */
            int timers = (int)(timers_due - now_ms());
            timers = timers < 1 ? 1 : timers;
            wait = timers < wait ? timers : wait;
            wait = oasis_dirty && wait > 1 ? 1 : wait;
        }
        int rc = poll(p, (nfds_t)n, wait);
        if (rc < 0 && errno != EINTR)
            break;
        if (rc > 0 && p[0].revents)
            break; /* the guardian ended the lease */
        if (p[1].revents & (POLLHUP | POLLERR | POLLNVAL))
            break;
        if (p[1].revents & POLLIN) {
            if (s->screen_off) { /* a dark screen takes no touches */
                struct input_event drop[16];
                while (read(s->touch, drop, sizeof(drop)) > 0) {
                }
            } else {
                if (idle && reader) { /* the reader on again for the touch's hold and its lift */
                    lv_timer_resume(reader);
                    idle = false;
                }
                lv_indev_read(s->pointer);
                s->active_at = now_ms();
            }
        }
        for (int i = 0; i < s->key_count; i++)
            if (p[2 + i].revents & POLLIN) {
                struct input_event ev[16];
                ssize_t got;
                while ((got = read(s->keys[i], ev, sizeof(ev))) > 0)
                    for (size_t j = 0; j < (size_t)got / sizeof(ev[0]); j++)
                        if (i != s->remote || (int32_t)(now_ms() - s->remote_quiet_until) >= 0)
                            key(s, &ev[j], i == s->remote); /* not the remote as it settles after a wake */
            }
        if (p[n - 1].revents & POLLIN)
            gui_post_service();
        /* A quiet spell turns the screen off, as Sonix does; a finger on the glass is not quiet. */
        if (!s->screen_off && (lv_indev_get_state(s->pointer) == LV_INDEV_STATE_PRESSED || oasis_bench_awake))
            s->active_at = now_ms(); /* a timed run (D190) counts as a finger */
        if (!s->screen_off && oasis.screen_off > 0 && now_ms() - s->active_at >= (uint32_t)oasis.screen_off * 1000) {
            puts("OASIS_SCREEN_TIMEOUT");
            screen(s, false);
        }
        boot_proven(s);
        if (now_ms() - plays_counted_at >= 1000) {
            plays_counted_at = now_ms();
            lib_sonix_count_plays();
            auto_off_poll(s);
            if (look_kept && !scan_due && !books_due) { /* what came back has been read, or was nothing (D325) */
                LibScan run;
                lib->scan_state(&run);
                if (!run.running) {
                    look_kept = false;
                    look_owed_done(DATA);
                    puts("OASIS_LOOK read: no longer owed");
                }
            }
        }
        if (now_ms() - queue_saved_at >= 30000) { /* a crash loses at most this much */
            queue_saved_at = now_ms();
            log_limit();
            levels_save();
            lib_sonix_save_queue(queue_file);
            settings_keep();
            backup_daily_poll();
            alive_note(s);
            log_keep();
        }
        look_waiting = scan_due != 0;
        LibScan scanning = {0};
        if (scan_due && now_ms() >= scan_due)
            lib->scan_state(&scanning);
        if (scan_due && now_ms() >= scan_due && scanning.running)
            scan_due = now_ms() + 2000; /* one at a time: after the scan going on (D297) */
        else if (scan_due && now_ms() >= scan_due) {
            scan_due = 0;
            const char *folders[SYNC_FOLDERS_MAX];
            for (int i = 0; i < sync_plan; i++)
                folders[i] = sync_folders[i];
            if (sync_plan > 0 && sync_plan <= SYNC_QUIET_MAX)
                lib_sonix_scan_quiet_next(); /* a few albums: their covers made as they are shown */
            if ((sync_plan <= 0 || !lib->scan(SCAN_FOLDERS, folders, sync_plan)) && /* D224 */
                !lib->scan(SCAN_CHANGES, NULL, 0))
                look_kept = false; /* not begun: owed still, at the next start */
            sync_plan = -2; /* read: a look owed later is the whole card's */
        }
        if (books_due && !scan_due) { /* one scan at a time: after the library's */
            LibScan run;
            lib->scan_state(&run);
            if (!run.running) {
                books_due = false;
                lib->scan(SCAN_BOOKS, NULL, 0);
            }
        }
        if (s->fn_pending && oasis.fn_held != FN_NONE) {
            if (now_ms() - s->fn_at >= FN_HELD_MS) { /* held: its own action, and letting go adds nothing */
                s->fn_pending = false;
                s->fn_held_done = true;
                action_run(s, oasis.fn_held);
            }
        } else if (s->fn_pending && now_ms() - s->fn_at >= FN_SETTLE_MS) {
            s->fn_pending = false; /* it stays there: that was a slide */
            fn(s);
        }
        int button, what;
        if (button_waited(&s->twice, &oasis, now_ms(), s->locked, &button, &what) && what != FN_NONE) {
            /* No second press: the button's own action, late. Still down, a hold can take it on. */
            int code = button == BTN_PLAY       ? KEY_PLAYPAUSE
                       : button == BTN_NEXT     ? KEY_NEXTSONG
                       : button == BTN_VOL_UP   ? KEY_VOLUMEUP
                       : button == BTN_VOL_DOWN ? KEY_VOLUMEDOWN
                                                : KEY_PREVIOUSSONG;
            if (s->twice.down)
                button_press(s, code, what);
            else if (what == FN_NEXT || what == FN_PREV)
                oasis_key(what == FN_NEXT ? OASIS_KEY_NEXT : OASIS_KEY_PREV);
            else {
                button_press(s, code, what);
                s->volume_key = 0; /* it has been let go */
            }
        }
        /* A volume key held, on a player whose keys send no repeat (the R1): Sonix's 400 ms, then 70 (system.c). */
        if (s->volume_key && oasis_device()->volume_buttons && now_ms() - s->volume_at >= 400 &&
            now_ms() - s->volume_step_at >= 70) {
            s->volume_step_at = now_ms();
            volume_step(s->volume_direction);
        }
        if (s->skip && (int32_t)(now_ms() - s->seek_at) >= 0) {
            s->seek_at += SEEK_REPEAT_MS;
            if (!s->skip_remote && !s->seeked && oasis_selecting()) { /* held on Pocket's selection: a row a step (D258) */
                oasis_key(s->skip == KEY_NEXTSONG ? OASIS_KEY_NEXT : OASIS_KEY_PREV);
                s->skip_moved = true;
            } else
                seek_step(s);
        }
        if (s->play_select_key && (int32_t)(now_ms() - s->play_select_at) >= 0) { /* Play held: the row's menu (D258) */
            s->play_select_key = 0;
            oasis_select_hold();
        }
        power_menu_poll(s);
        if (!oasis_alone && s->power_down && now_ms() - s->power_at >= POWER_HOLD_EXIT_MS) {
            puts("OASIS_SESSION_POWER_HOLD");
            s->leaving = true;
        }
        uint32_t t_start = now_ms();
        bool updated = oasis_update(38);
        uint32_t t_update = now_ms();
        uint32_t timers_next = lv_timer_handler(); /* LV_NO_TIMER_READY, none */
        uint32_t t_timers = now_ms();
        timers_due = t_timers + (timers_next > IDLE_WAIT_MS ? IDLE_WAIT_MS : timers_next);
        updated |= oasis_update(38);
        uint32_t t_update2 = now_ms();
        battery_poll(s);
        volume_poll(s);
        card_poll(s);
        second_poll(s);
        clock_tick(s);
        clock_auto_poll();
        standby_if_idle(s);
        wifi_sync_poll(s);
        update_news_poll(s);
        online_poll(s);
        shared_poll(s);
        if (ws_scan_owed) { /* a Wi-Fi sync done: what it changed read again, as a card back from a sync is (D297) */
            ws_scan_owed = false;
            if (scan_due && (sync_plan < 0 || ws_scan_plan < 0 || sync_plan + ws_scan_plan > SYNC_FOLDERS_MAX))
                sync_plan = -1; /* two waiting, too many together: the whole look */
            else if (ws_scan_plan != 0) {
                int at = scan_due && sync_plan > 0 ? sync_plan : 0;
                for (int i = 0; i < ws_scan_plan; i++)
                    snprintf(sync_folders[at + i], sizeof(sync_folders[0]), "%s", ws_scan_folders[i]);
                sync_plan = ws_scan_plan < 0 ? -1 : at + ws_scan_plan;
            }
            if (ws_scan_plan != 0 || scan_due)
                scan_due = now_ms() + 2000;
            if (ws_scan_books && !access(BOOKS_FOLDER, F_OK))
                books_due = true;
            lib->podcasts_look(); /* episodes that came or went (D328) */
        }
        if (s->screen_off)
            continue;
        if (updated)
            lv_refr_now(NULL);
        uint32_t t_refr = now_ms();
        if (oasis_dirty && rs2ii_preview_present(surface, oasis_pixels())) {
            oasis_dirty = false;
            frames++;
            oasis_frames_shown++;
            drawn_at = now_ms();
            if (s->shown_wait) {
                printf("OASIS_SCREEN_FIRST_FRAME ms=%u from_key_ms=%u\n", now_ms() - s->shown_wait,
                       s->power_pressed ? now_ms() - s->power_pressed : 0);
                s->shown_wait = 0;
                if (!s->light_wait) /* lit with the panel: the screen is up */
                    s->power_pressed = 0;
            }
        }
        light_after_frame(s);
        uint32_t t_end = now_ms();
        /* A pass long enough to be felt, and what it spent the time on. */
        if (t_end - t_start >= 40)
            printf("OASIS_SLOW ms=%u update=%u timers=%u update2=%u refresh=%u present=%u at=%u\n", t_end - t_start,
                   t_update - t_start, t_timers - t_update, t_update2 - t_timers, t_refr - t_update2, t_end - t_refr,
                   t_end);
        iterations++;
    }
    if (s->skip && s->seeked) /* ended mid-hold: the music goes where the thumb took it */
        device_state_scrub_commit();
    if (usbdac_is_active()) /* the port back to ADB before the session goes */
        dac_set(false);
    if (oasis_shared) { /* the library browsed, and the card's files being read (D327) */
        shared_stop();
        pk_drop();
    }
    oasis_online_end(); /* the update's download out of the card before it goes, lent or not (D336) */
    if (ws_up) { /* the computers' connections closed before the card and the library go (D297) */
        wifi_sync_stop();
        ws_up = false;
    }
    s->surface = NULL; /* no pass left to see a flip: a screen woken now is lit at once (D211) */
    s->light_due = now_ms(); /* and one still waiting for its flip is lit now */
    light_after_frame(s);
    screen(s, true);
    oasis_prefs_flush();
    card_take_back(); /* Exit or the power key with the computer holding it */
    printf("OASIS_QUEUE_SAVED %d\n", lib_sonix_save_queue(queue_file));
    lib_sonix_close();
    levels_save();
    settings_keep();
    log_keep();
    printf("OASIS_SESSION_END iterations=%u frames=%u exit=%s\n", iterations, frames,
           oasis_done ? "button" : oasis_restart ? "card" : s->leaving ? "power" : "lease");
    return 0;
}

int oasis_session_run(pid_t stock, int touch, struct input_absinfo *x, struct input_absinfo *y,
                      const unsigned char *splash) {
    Session s = {.touch = touch, .remote = -1, .charge_candidate = -1, .charge_settled = -1, .percent_shown = -2, .volume_level = -1,
                 .charge_applied = -1, .light_applied = -1,
                 .usb_was = -1, .jack_was = -1};
    setvbuf(stdout, NULL, _IOLBF, 0); /* the session log, a line at a time */
    int inputs[1 + KEY_SLOTS] = {touch};
    int count = 1;
    for (int i = 0; i < KEY_SLOTS; i++) {
        const char *name = i < KEY_DEVICE_COUNT ? KEY_DEVICES[i] : oasis_device()->key_device;
        if (!name)
            continue;
        int fd = open_named(name);
        if (fd >= 0) {
            if (!strcmp(name, "earpods_adc"))
                s.remote = s.key_count;
            s.keys[s.key_count++] = fd;
            inputs[count++] = fd;
        } else
            printf("OASIS_SESSION_NO_INPUT %s\n", name);
    }
    if (!oasis_glue_init())
        return 78;
    int dupfd = dup(touch);
    /* A panel that says "down" by its pressure alone, the M1 Plus's, through Oasis's own reader (D200). */
    lv_indev_t *in = dupfd < 0                     ? NULL
                     : touch_pressure_wanted(dupfd) ? touch_pressure_create(dupfd)
                                                    : lv_evdev_create_fd(LV_INDEV_TYPE_POINTER, dupfd);
    if (!in)
        return 78;
    lv_indev_set_display(in, lv_display_get_default());
    oasis_touch_calibrate(in, x->minimum, y->minimum, x->maximum, y->maximum);
    touch_x = *x;
    touch_y = *y;
    touch_pointer = in;
    oasis_flip_hook = flip_touch;
    oasis_volume_nudge = volume_nudge;
    lv_indev_set_scroll_limit(in, 16);
    lv_indev_set_long_press_time(in, 550);
    lv_timer_set_period(lv_indev_get_read_timer(in), 8);
    lv_indev_add_event_cb(in, oasis_pointer, LV_EVENT_ALL, NULL);
    s.pointer = in;
    oasis_session = true;
    int rc = stock ? rs2ii_display_lease_session(stock, splash, inputs, count, SESSION_SECONDS, STALL_MS, loop, &s)
                   : rs2ii_display_lease_alone(splash, inputs, count, STALL_MS, loop, &s);
    lv_indev_delete(in);
    touch_pointer = NULL;
    for (int i = 0; i < s.key_count; i++)
        close(s.keys[i]);
    return rc;
}
#endif
