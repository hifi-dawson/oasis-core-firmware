/* What Sonix's backend (src/system) expects from a user interface, supplied by
 * Oasis. Sonix build only. Threads in the backend never touch LVGL: they hand
 * a callback to gui_post(), and the Oasis main loop runs it on the UI thread. */
#ifdef OASIS_SONIX
#include "sonix_glue.h"
#include "device.h"
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "src/gui/shell/gui.h"
#include "src/gui/nowplaying/cover.h"
#include "src/gui/settings/screensaver.h"
#include "src/gui/library/browser.h"
#include "src/system/core/panel.h"
#include "src/system/device/power.h"

#define POST_MAX 64
static struct {
    void (*cb)(void *);
    void *user;
} posts[POST_MAX];
static int post_head, post_count;
static int wake[2] = {-1, -1};
static pthread_mutex_t post_lock = PTHREAD_MUTEX_INITIALIZER;
static oasis_key_cb key_handler;
static oasis_text_cb popup_handler;
static oasis_volume_cb volume_handler;

bool oasis_glue_init(void) {
    if (wake[0] >= 0)
        return true;
    if (pipe(wake))
        return false;
    for (int i = 0; i < 2; i++)
        fcntl(wake[i], F_SETFL, fcntl(wake[i], F_GETFL) | O_NONBLOCK);
    return true;
}
void oasis_glue_handlers(oasis_key_cb key, oasis_text_cb popup, oasis_volume_cb volume) {
    key_handler = key;
    popup_handler = popup;
    volume_handler = volume;
}
int oasis_post_fd(void) { return wake[0]; }

bool gui_post(void (*cb)(void *), void *user) {
    pthread_mutex_lock(&post_lock);
    bool ok = post_count < POST_MAX;
    if (ok) {
        int at = (post_head + post_count++) % POST_MAX;
        posts[at].cb = cb;
        posts[at].user = user;
    }
    pthread_mutex_unlock(&post_lock);
    if (ok && wake[1] >= 0) {
        char c = 1;
        (void)!write(wake[1], &c, 1);
    } else if (!ok)
        fprintf(stderr, "oasis: gui_post queue full, a backend callback was dropped\n");
    return ok;
}
int gui_post_wake_fd(void) { return wake[0]; }
void gui_post_service(void) {
    char drain[32];
    while (wake[0] >= 0 && read(wake[0], drain, sizeof(drain)) > 0) {
    }
    for (;;) {
        pthread_mutex_lock(&post_lock);
        if (!post_count) {
            pthread_mutex_unlock(&post_lock);
            return;
        }
        void (*cb)(void *) = posts[post_head].cb;
        void *user = posts[post_head].user;
        post_head = (post_head + 1) % POST_MAX;
        post_count--;
        pthread_mutex_unlock(&post_lock);
        cb(user);
    }
}

/* Run on the UI thread, so the handlers may use LVGL. */
static void key_async(void *user) {
    if (key_handler)
        key_handler((int)(intptr_t)user);
}
void gui_notify_key(gui_key_t key) { gui_post(key_async, (void *)(intptr_t)key); }
static void popup_async(void *user) {
    if (popup_handler)
        popup_handler((const char *)user);
}
void gui_notify_popup(const char *text) {
    /* The backend passes string literals or long-lived buffers; copy anyway,
     * into a small ring, so a reused buffer cannot change under the toast. */
    static char ring[4][96];
    static unsigned next;
    char *slot = ring[__sync_fetch_and_add(&next, 1) % 4];
    snprintf(slot, sizeof(ring[0]), "%s", text ? text : "");
    gui_post(popup_async, slot);
}
static void volume_async(void *user) {
    if (volume_handler)
        volume_handler((int)(intptr_t)user);
}
void gui_notify_volume(int percent) { gui_post(volume_async, (void *)(intptr_t)percent); }
void gui_notify_power_menu(void) {}

/* Oasis has no Sonix browser, screensaver or framebuffer pan; these stay quiet. */
void browser_refresh(void) {}
void screensaver_set_card_root(const char *root) { (void)root; }
void display_wake_begin(lv_display_t *disp) { (void)disp; }
void display_wake_end(lv_display_t *disp) { (void)disp; }
uint16_t *display_capture_frame(int *out_w, int *out_h) {
    if (out_w)
        *out_w = 0;
    if (out_h)
        *out_h = 0;
    return NULL;
}
/* The node main.c found the panel on (device.h): event4 on the RS2 II, event1 on the R1. */
const char *panel_touch_device(void) { return oasis_touch_node(); }
#ifndef OASIS_SONIX_COVERS
void cover_set_cache_dir(const char *sd_root) { (void)sd_root; }
void cover_cache_reopen_if_replaced(void) {}
#endif
#endif
