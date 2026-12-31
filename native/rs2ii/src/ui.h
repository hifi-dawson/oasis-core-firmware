#ifndef OASIS_UI_H
#define OASIS_UI_H
#include "lvgl/lvgl.h"
#include "model.h"
#include "clock_zone.h"
#include "firmware_file.h"
#include "backup.h"
extern bool oasis_done, oasis_dirty;
extern unsigned oasis_frames_shown; /* frames the session has put on the screen, for the timed runs (D190) */
extern bool oasis_bench_awake; /* a timed run going: the screen stays on, as under a finger (D190) */
int oasis_frame_wait_ms(void); /* the session loop's longest wait for input: a moving row's next frame (D190) */
extern Model oasis;
/* Set before oasis_init() for a dev session on the card's library. */
extern bool oasis_session;
extern bool oasis_alone; /* with no SonixOS behind it (D70) */
extern bool oasis_no_card; /* alone, with no card in: an empty library in memory (D72) */
/* Alone, a card Oasis cannot keep its files on (D106): with no library there, oasis_no_card
 * too, and this says why; with one, it plays and changes are not saved. */
enum { CARD_FINE, CARD_FULL, CARD_READ_ONLY, CARD_NO_USE };
extern int oasis_card_problem;
/* Oasis updated from a file on the card (D107, D315), alone only. */
#include "update_state.h"
extern OasisUpdateState oasis_update_state;
extern void (*oasis_update_relook)(void);
/* A download the update over Wi-Fi brought was looked at while Software update was open, and seen there: its notice is
 * not said after (D336). The session clears it once it has noted the file as told. */
extern bool oasis_update_news_seen;
extern bool (*oasis_update_install)(char *why, size_t size);
extern bool (*oasis_update_back)(char *why, size_t size);
/* Firmware from the card (D109). The name it goes by, and whether it is there; the check, asked
 * for once and read as it goes; and leaving for recovery, or why not. */
/* A word in the language chosen, for what the session says (D119). */
const char *oasis_words(const char *english);
/* The screensaver: raised as the screen goes dark, so the frame it wakes to is the saver's (D118). */
void oasis_saver_raise(void);
/* A picture of the screen, on the card, and all settings back to how they came (D115). */
extern bool (*oasis_screenshot)(void);
extern void (*oasis_reset_settings_asked)(void);
/* Backups (D153), alone: the session's, which the Backup and restore page lists and asks for. A backup is
 * made in its own thread; restoring is staged, and Oasis starts again to do it. */
extern int (*oasis_backups_list)(OasisBackup *out, int max, bool keep_named); /* keep_named: backup_list_named */
extern bool (*oasis_backup_now)(void); /* false while one is being made */
extern volatile int oasis_backup_busy, oasis_backup_ended; /* ended counts those done; _ok says how the last went */
extern volatile bool oasis_backup_ok;
extern bool (*oasis_backup_restore)(const char *name, bool library);
extern bool (*oasis_backup_delete)(const char *name);
bool oasis_offer_backup(void); /* a fresh start: the newest backup offered; true once it is, or there is none */
extern char oasis_firmware_file[40];
extern bool oasis_firmware_there;
extern void (*oasis_firmware_begin)(void);
extern int (*oasis_firmware_state)(int *percent);
extern bool (*oasis_firmware_install)(char *why, size_t size);
void oasis_card_problem_notice(void);
/* Format card (D292), alone: what its confirmation shows, looked at as the sheet opens, and the session's answer
 * (NULL: not offered). The answer is CARD_FORMAT_OK (card_format.h) when Oasis starts again to format it, the card
 * gone from under everything, else why not. */
typedef struct {
    int refused;         /* CARD_FORMAT_OK, or why it can't be */
    char label[48];      /* the card's name as it is, "" for none */
    char maker[24], product[16];
    long long bytes;     /* the whole card */
    long long used;      /* -1 when it isn't mounted */
    int fs_default;      /* CARD_FS_EXFAT or CARD_FS_FAT32: offered first */
    bool exfat, fat32;   /* what this player's kernel mounts, and so what is offered */
    int backups;         /* Oasis's own backups on it */
    char firmware[160];  /* the firmware and update files at its top, "rs2ii.upt, r1.upt" */
    char recovery[40];   /* among them, the one this player's recovery key installs, "" for none */
    bool other_oasis;    /* the Shanling M1 Plus's Oasis, its oasis folder */
    bool own_oasis;      /* that one is this player's, which starts its own after the format (D333) */
    bool set_up;         /* set up by Oasis Core on a computer: that is kept */
} OasisCardFormatLook;
extern bool (*oasis_card_format_look)(OasisCardFormatLook *out);
extern int (*oasis_card_format)(int fs);
/* The words for a refusal, in the language chosen. */
const char *oasis_card_format_words(int refused);
/* Check card, alone: the card as its sheet shows it, looked at as the sheet opens for a look or a repair
 * (CARD_CHECK_LOOK, CARD_CHECK_REPAIR, card_check.h), and the session's answer (NULL: not offered): CARD_FORMAT_OK when
 * Oasis starts again to check or repair it, else why not (CARD_FORMAT_* or CARD_CHECK_*). */
typedef struct {
    int refused;         /* CARD_FORMAT_OK, or why it can't be */
    char label[48];      /* the card's name as it is, "" for none */
    char maker[24], product[16];
    long long bytes;
    int fs;              /* CARD_FS_EXFAT or CARD_FS_FAT32, -1 when not read */
    bool locked;         /* the card refuses writes: looked at, never repaired */
} OasisCardCheckLook;
extern bool (*oasis_card_check_look)(OasisCardCheckLook *out, int mode);
extern int (*oasis_card_check)(int mode);
/* What the last start's check or repair found (CHECKED_*), said once the session is up: `refused` instead when it was
 * refused at the top of the start (CHECKED_OUTCOMES then), `rescued` pieces were kept, of a card of `fs`. */
void oasis_card_check_told(int outcome, int refused, bool rescued, int fs);
/* The card in use turned read-only (Check card's watch, card_check_ro_watch): the offer to check it, or for a card
 * that refuses writes itself (`locked`) a notice. False when it can't be shown now (the screen dark, or a sheet up): ask again later. */
bool oasis_card_turned_read_only(bool locked);
/* The words for a refusal of Check card, in the language chosen. */
const char *oasis_card_check_words(int refused);
/* The screen-off delay before preferences say otherwise: Sonix's own, in a session. */
extern int oasis_screen_off_default;
extern bool oasis_screen_dark; /* set by the session: nothing moves for no one (D121) */
/* Standby (D51): whether it is on before preferences say otherwise, and the
 * wait with the screen dark, both Sonix's own in a session. */
extern bool oasis_standby_default;
extern int oasis_standby_seconds;
/* Power (D54): whether this player has the charge controls and the status
 * light, and Sonix's own settings to begin from, in a session. */
extern bool oasis_charge_controls, oasis_led_control, oasis_charge_limit_only, oasis_charge_slow_driver;
extern bool oasis_charge_limit_default, oasis_charge_slow_default;
extern bool oasis_dac_charge_control; /* D513 */
extern int oasis_led_default;
/* The backlight, when a session has one to drive: a percentage, -1 unknown. */
extern int (*oasis_brightness_get)(void);
extern bool (*oasis_brightness_set)(int percent);
/* The case's buttons, already told apart by the session's input loop. */
typedef enum { OASIS_KEY_PLAY, OASIS_KEY_NEXT, OASIS_KEY_PREV, OASIS_KEY_FN } OasisKey;
void oasis_key(OasisKey key);
/* Set by the session around the headphone remote's presses: they are always the track's, never Pocket's selection (D258). */
extern bool oasis_key_remote;
/* Pocket's selection showing (D258): a held skip key moves it, and Play waits to open it at its release or, held, to open
 * the row's menu (oasis_select_hold). */
bool oasis_selecting(void);
void oasis_select_hold(void);
/* What the Fn key was set to do (FnAction), for the actions the interface
 * carries out; key lock and the screen are the session's own. */
void oasis_fn_run(int action);
/* Told when the picture is turned over (oasis.flipped), so the touch can follow. */
extern void (*oasis_flip_hook)(bool flipped);
/* A volume change already applied to the output: shows the level briefly, beside the wheel. */
void oasis_volume(int percent);
/* The level as the status line says it (D146), whenever it changes, without the volume bar. */
void oasis_volume_level(int shown);
extern int oasis_volume_top; /* the most the number can say: 50 on the RS2 II with HiBy 1.2's card, as stock */
extern int oasis_volume_limit_least; /* the lowest a volume limit goes: 5 on the RS2 II with HiBy 1.3's card (D357) */
/* The bar moved by a finger, this many steps of the number: what the output is now really at. */
extern int (*oasis_volume_nudge)(int delta);
/* A message from the backend, shown as a toast. */
void oasis_notice(const char *text);
/* The note just told waits for any sheet to go before its time starts (D108). */
void oasis_notice_wait(void);
/* Nothing is being told, and no sheet or screensaver shows: what is told now is read, and replaces nothing (D330). */
bool oasis_notice_free(void);
/* What a Sync with Oasis did (D224), told as the card comes back, with time to be read: the computer's name ("" when
 * not said) and the counts from its record (0 or -1 left out). */
void oasis_sync_done(const char *computer, int copied, int replaced, int removed, int playlists, int plays, int favorites);
/* The battery (D53): the level, -1 when unknown, and the charge: 0 no cable,
 * 1 a cable with nothing going in (full, or held at the limit), 2 charging. */
void oasis_battery(int percent, int charge);
/* What the music plays through (D55): "" for the player's own outputs, else
 * the name of the USB DAC or headphones on the port. */
void oasis_output(const char *name);
/* The player as a USB DAC for a computer (D56), when the session can be one. */
typedef struct {
    bool starting, active, streaming, dsd;
    int rate; /* the computer's choice */
    char error[128];
} OasisDac;
extern bool (*oasis_dac_set)(bool on);
extern void (*oasis_dac_get)(OasisDac *out);
/* The buttons were just locked or unlocked by the Fn slider. */
void oasis_lock_notice(bool locked);
bool oasis_init(void);
/* Where preferences live between sessions; set before oasis_init(). */
void oasis_prefs_path(const char *path);
void oasis_pins_path(const char *path); /* the pins apart from the settings; "" for not at all (D72) */
/* USB transfer (D73): the card is with a computer, a computer is on the cable, and
 * the session's answers (NULL: not offered). The offer is refused with a sheet up. */
extern bool oasis_card_lent, oasis_computer;
extern bool oasis_card_held; /* another program has a file open on the card, so it cannot be shared (D209) */
extern void (*oasis_card_lend)(void);
extern void (*oasis_card_lend_second)(void); /* the second slot's card, with one in (D411) */
extern void (*oasis_card_take_back)(void);
bool oasis_offer_card(void);
/* Sync with Oasis (D224): offered first when Oasis Core on a computer has set the card up (its .oasis-sync/card.json);
 * the session's answer (NULL: not offered); while lent, the card was lent for it. */
extern bool oasis_card_set_up, oasis_card_syncing;
extern void (*oasis_card_sync)(void);
/* The date and time (D77). The page and its row need the two hooks, which only
 * Oasis alone sets: in a dev session SonixOS keeps the clock. */
typedef struct {
    bool set; /* a time has been set, here or by SonixOS */
    int year, month, day, hour, minute;
    int offset_minutes; /* the zone, without daylight saving */
    bool dst, use_24h;
    char zone[CLOCK_ZONE_NAME], place[CLOCK_PLACE_NAME]; /* a place chosen by hand, "America/New_York" and "Boston"; empty for a fixed offset */
} OasisClock;
extern void (*oasis_clock_get)(OasisClock *out);
extern bool (*oasis_clock_set)(const OasisClock *in);
extern void (*oasis_clock_hours)(bool use_24h); /* the 24-hour clock alone, at once (D393) */
extern void (*oasis_clock_place)(const char *zone, const char *name); /* a place, or "" for a fixed offset: at once, the moment kept (D410) */
/* Set automatically (D393): the time and the zone from the network, on a player with Wi-Fi (NULL on one without). */
typedef struct {
    bool on;
    char zone[64]; /* the zone the network placed the player in, "America/New_York"; "" until one is found */
} OasisClockAuto;
extern void (*oasis_clock_auto_get)(OasisClockAuto *out);
extern void (*oasis_clock_auto_set)(bool on);
void oasis_clock_changed(void); /* the time or the zone came from the network */
extern bool oasis_clock_unset, oasis_clock_12h; /* how the status bar writes it */
/* The power menu (D76): false with another sheet up, which it closes; the session's answer. */
bool oasis_offer_power_menu(void);
void oasis_close_power_menu(void);
bool oasis_power_menu_up(void);
enum { OASIS_POWER_RESTART, OASIS_POWER_OFF, OASIS_POWER_SONIXOS };
extern void (*oasis_power_choice)(int how);
extern bool oasis_sonixos_there; /* the power menu can offer it (D83) */
extern bool oasis_stock_os;      /* and it is the player's own HiBy OS, the AP80 Pro Max's image (D186) */
extern bool oasis_by_itself;     /* the player's own system, not a session on top of SonixOS (D97) */
/* The side buttons locked, from the pull-down as from the Fn slider (D84). */
extern void (*oasis_lock_toggle)(void);
extern bool (*oasis_lock_state)(void);
/* Writes them now if anything changed (the end of a session). */
void oasis_prefs_flush(void);
/* Loads the fonts; oasis_init() does too. Needed before drawing anything else. */
bool oasis_fonts(void);
bool oasis_update(unsigned seconds_left);
void oasis_pointer(lv_event_t *e);
void oasis_offscreen_test(void (*capture)(const char *));
void oasis_slide_check(void (*service)(void)); /* Sleeves' slider timed on the card's library, alone (D418) */
#ifndef OASIS_SONIX
#include <stdio.h>
/* The guides' list of Settings rows (settings_list.inc): the player by its key in the list ("rs2ii", "r1", "r3proii",
 * "ap80", "m1plus"), chosen before anything is drawn, false for none; then every Settings page in every state, its rows
 * written to out. False when a page some row leads to is not in its table. */
bool oasis_settings_player(const char *key);
bool oasis_settings_list(FILE *out);
#endif
/* Sonix build: the card's library, offscreen, with `service` running backend callbacks. */
void oasis_backend_test(void (*capture)(const char *), void (*service)(void));
#endif
