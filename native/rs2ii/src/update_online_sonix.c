/* The player's update over Wi-Fi on the player (D336 to D339, docs/FIRMWARE-UPDATES-ONLINE.md Tasks 4 and 5): the host
 * update_online.c runs against. The network is Sonix's own HTTPS client (net/http.c over net/tls.c, the image's OpenSSL
 * 1.1.1 opened with dlopen), with the certificate list Oasis carries (D337); the clock is Sonix's (device/clock.c,
 * ntpdate); Wi-Fi, the card and the battery are what the session sees, handed over each pass, as the thread may not
 * ask the radios or the card itself. Sonix build only. */
#ifdef OASIS_SONIX
#include "update_online_sonix.h"
#include "update_online.h"
#include "data_root.h"
#include "version.h"
#include "wireless.h"
#include "src/system/core/config.h"
#include "src/system/device/clock.h"
#include "update_online_http.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#if __has_include("oasis_built.h")
#include "oasis_built.h" /* Makefile.sonix's: OASIS_BUILT, the commit's time, or the build's where git can't say */
#endif
#ifndef OASIS_BUILT
#define OASIS_BUILT 1796083200LL /* 2026-12-01: no build is older than this design */
#endif
#include "cacert.inc"

#define HOME OASIS_DATA_ROOT "/oasis"
#define CACERT HOME "/cacert.pem"

const OasisOnlineOps *oasis_online;

void oasis_online_certificates(void) {
    const size_t n = sizeof(oasis_cacert) - 1;
    struct stat st;
    bool same = false;
    if (!stat(CACERT, &st) && (size_t)st.st_size == n) {
        char *had = malloc(n);
        FILE *f = had ? fopen(CACERT, "rb") : NULL;
        same = f && fread(had, 1, n, f) == n && !memcmp(had, oasis_cacert, n);
        if (f)
            fclose(f);
        free(had);
    }
    if (!same) {
        int fd = open(CACERT ".new", O_CREAT | O_WRONLY | O_TRUNC, 0644);
        bool wrote = fd >= 0 && write(fd, oasis_cacert, n) == (ssize_t)n && !fsync(fd);
        if (fd >= 0)
            close(fd);
        if (!wrote || rename(CACERT ".new", CACERT)) {
            printf("OASIS_UPDATE_ONLINE the certificate list could not be written: HTTPS uses the image's, if any\n");
            unlink(CACERT ".new");
            return;
        }
        printf("OASIS_UPDATE_ONLINE the certificate list written to " CACERT "\n");
    }
    config_set("network", "ca_bundle", CACERT);
}

/* What the session saw at its last pass: the thread reads these and nothing of the radios or the card. */
static int joined, card_ok, level = 100, on_cable;
static bool h_joined(void) { return __atomic_load_n(&joined, __ATOMIC_SEQ_CST); }
static bool h_card_free(void) { return __atomic_load_n(&card_ok, __ATOMIC_SEQ_CST); }
static int h_battery(bool *charging) {
    *charging = __atomic_load_n(&on_cable, __ATOMIC_SEQ_CST);
    return __atomic_load_n(&level, __ATOMIC_SEQ_CST);
}
static long long h_now(void) { return (long long)time(NULL); }
static long long h_uptime(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec;
}
/* The network's time asked for now, and waited for. */
static bool h_clock_sync(int wait_s) {
    bool running = false, ok = false;
    unsigned before = clock_network_sync_result(NULL, NULL);
    if (!clock_network_sync_now()) {
        clock_network_sync_result(&running, NULL);
        if (!running)
            return false; /* no ntpdate on this image */
    }
    for (int i = 0; i < wait_s * 10; i++) {
        if (clock_network_sync_result(&running, &ok) != before && !running)
            return ok;
        usleep(100 * 1000);
    }
    return false;
}
static bool o_check(void) { return update_online_check(true); }
static const OasisOnlineOps ops = {update_online_get, o_check, update_online_download, update_online_stop,
                                   update_online_set_auto, update_online_auto};

static OasisOnlineHost host;
static char card_root[300], address[600];
void oasis_online_begin(const char *card, int automatic) {
    snprintf(card_root, sizeof(card_root), "%s", card);
    update_online_address(HOME, OASIS_RELEASE, address, sizeof(address));
    char shown[600];
    update_mask_address(address, shown, sizeof(shown));
    host = (OasisOnlineHost){.card = card_root, .home = HOME, .address = address, .built = OASIS_BUILT,
                             .release = OASIS_RELEASE, .wifi_joined = h_joined, .card_free = h_card_free,
                             .battery = h_battery, .now = h_now, .uptime = h_uptime, .clock_sync = h_clock_sync,
                             .get_small = update_online_http_small, .get_range = update_online_http_range, .free_bytes = NULL};
    update_online_start(&host, automatic);
    oasis_online = &ops;
    printf("OASIS_UPDATE_ONLINE ready: %s, over Wi-Fi %d, built %lld\n", shown, automatic, (long long)OASIS_BUILT);
}
void oasis_online_poll(bool card_free, int battery, bool charging) {
    if (!oasis_online || !oasis_wifi)
        return;
    OasisWifi w;
    oasis_wifi->get(&w);
    __atomic_store_n(&joined, w.state == WIFI_CONNECTED, __ATOMIC_SEQ_CST);
    __atomic_store_n(&card_ok, card_free, __ATOMIC_SEQ_CST);
    __atomic_store_n(&level, battery < 0 ? 100 : battery, __ATOMIC_SEQ_CST); /* a level it can't read: not held back by it */
    __atomic_store_n(&on_cable, charging, __ATOMIC_SEQ_CST);
    update_online_tick();
}
void oasis_online_end(void) {
    if (oasis_online)
        update_online_release_card();
}
#endif
