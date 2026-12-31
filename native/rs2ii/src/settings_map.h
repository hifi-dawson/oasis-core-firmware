#ifndef OASIS_SETTINGS_MAP_H
#define OASIS_SETTINGS_MAP_H
#include <stdbool.h>
/* Which settings are on which page, in order (docs/superpowers/specs/2026-12-22-settings-redesign-design.md): the same
 * groups and pages in every Oasis Core, with a row's key the same as Android's where the setting is. Plain data, so
 * tools/settings-map-test.c reads it for every player; settings_pages.inc draws it. The pages not here make their own
 * rows: Scan and folders, Organize, Display, Home, Quick controls, Buttons, Battery and power, About and the rest. */
typedef enum {
    SP_FIRST, SP_OUTPUT, SP_EQUALIZERS, SP_VOLUME, SP_PLAYING, SP_SPEECH, SP_NOW_PLAYING, SP_MUSIC_PAGE, SP_BROWSING,
    SP_ALBUMS, SP_ARTISTS, SP_SLEEVES, SP_SYNC, SP_RECEIVER, SP_USB, SP_CARD, SP_COUNT
} SetPage;
/* What the pages change with: the player and its engine, what Oasis alone has, and settings that others depend on. */
typedef struct {
    bool darwin, dac, dsd_fixed, no_lineout, digital_out, mseb, shuffle_albums, next_in_order;
    bool wifi, bluetooth, airplay, dlna, transfer, wifi_sync, last_sync, picks, dac_mode, pocket;
    bool alone, clock, backups, card_check, card_format;
    bool detailed, bottom_player, home_player, next_bar, reduced_motion, guest, demo;
    /* for the words alone */
    bool volume_buttons, fn_slider, fn_screen, clock_24h, clock_unset, network_time, clock_auto, clock_place, limit_only, led_plain, home_wall;
    bool charge_controls, charge_slow, led, nos, dre, rg_files, screen_off, screen_off_minutes, boot_pictures, picks_ready, syncing, sync_other;
    bool headphone_remote, skip_keys;
    bool dac_charge; /* the switch for charging in DAC mode (D513) */
    bool bt_receive, wifi_rests; /* Receive from a phone, and Wi-Fi off while one plays (D420) */
    bool prev_button, boot_logo, dsd_gain; /* for the search alone */
    enum { SET_CONV_NONE, SET_CONV_CS43131, SET_CONV_CS43198, SET_CONV_ES9018K2M, SET_CONV_ES9069Q, SET_CONV_ES9219C } converter;
} SetFacts;
#define SET_ROWS 10
typedef struct {
    const char *caps, *title; /* the heading, and the name its "i" has */
    const char *rows[SET_ROWS];
    int count;
} SetSection;
/* A page's sections with something in them. */
int set_sections(SetPage page, const SetFacts *f, SetSection *out, int max);
const char *set_page_title(SetPage page);
/* What the words call it: its row's key without the "p-". */
const char *set_page_name(SetPage page);
/* The page a row opens; SP_COUNT for one that opens a page of its own, or a sheet, or is a switch. */
SetPage set_page_of(const char *key);
#endif
