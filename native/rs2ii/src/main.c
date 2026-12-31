#include "ui.h"
#include "display_lease.h"
#include "device.h"
#include "touch_pressure.h"
#include "version.h"
#ifdef OASIS_SONIX
#include "update.h"
#include "firmware_file.h"
#include <time.h>
#include "lib.h"
#include "session.h"
#ifdef OASIS_SONIX
#include "screenshot_file.h"
#include <pthread.h>
#endif
#include "card.h"
#include "card_check.h"
#include "sonix_glue.h"
#include "rg_oasis.h"
#include "src/system/net/webcgi.h"
#endif
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
/* The largest screen's worth (480x800); a smaller one uses its start, its own width to a line (D171, D175). */
static unsigned char pixels[480 * 800 * 2] __attribute__((aligned(4)));
const unsigned char *oasis_pixels(void) { return pixels; }
/* A quarter of the screen at a time: a list's frame in four passes, not twenty (D49). */
static unsigned char draw[480 * 200 * 2] __attribute__((aligned(8)));
static uint32_t tick(void) {
    struct timespec t;
    assert(!clock_gettime(CLOCK_MONOTONIC, &t));
    return (uint32_t)((uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
static uint32_t live_origin, lvgl_origin;
static uint32_t live_tick(void) {
    return lvgl_origin + tick() - live_origin;
}
struct live_input {
    int fd;
    lv_indev_t *input;
};
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *map) {
    int h = lv_display_get_vertical_resolution(d), w = lv_display_get_horizontal_resolution(d);
    assert(h <= 800 && w <= 480 && a->x1 >= 0 && a->y1 >= 0 && a->x2 < w && a->y2 < h);
    int size = (a->x2 - a->x1 + 1) * 2;
    for (int y = a->y1; y <= a->y2; y++) {
        if (oasis.flipped) { /* turned through 180 degrees: the last pixel first */
            const uint16_t *from = (const uint16_t *)map;
            uint16_t *to = (uint16_t *)pixels + (h - 1 - y) * w + (w - 1 - a->x1);
            for (int x = a->x1; x <= a->x2; x++)
                *to-- = *from++;
        } else
            memcpy(pixels + (y * w + a->x1) * 2, map, size);
        map += size;
    }
    lv_display_flush_ready(d);
    oasis_dirty = true;
}
static void capture(const char *name) {
    lv_tick_inc(2000);
    oasis_update(38);
    oasis_update(38);
    lv_timer_handler();
    oasis_update(38);
    lv_refr_now(NULL);
    FILE *f = fopen(name, "wb");
    assert(f);
    int h = lv_display_get_vertical_resolution(NULL), w = lv_display_get_horizontal_resolution(NULL);
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = 0; y < h; y++) {
        unsigned char row[480 * 3];
        for (int x = 0; x < w; x++) {
            unsigned p = pixels[(y * w + x) * 2] | pixels[(y * w + x) * 2 + 1] << 8;
            row[x * 3] = (p >> 11) * 255 / 31;
            row[x * 3 + 1] = ((p >> 5) & 63) * 255 / 63;
            row[x * 3 + 2] = (p & 31) * 255 / 31;
        }
        assert(fwrite(row, 1, (size_t)w * 3, f) == (size_t)w * 3);
    }
    assert(!fclose(f));
    printf("CAPTURE %s\n", name);
}
/* The session's first frame, shown while the library opens. Needs the fonts. */
static void splash(void) {
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x101b22), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_t *text = lv_label_create(screen);
    lv_label_set_text(text, "oasis CORE\n\nOpening your library...");
    lv_obj_set_style_text_color(text, lv_color_hex(0xf0f4ef), 0);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(text);
    lv_refr_now(NULL);
}
/* The player's touch panel, by its name, wherever it probed (device.h): event4 on the RS2 II,
 * event1 on the R1. A range other than the one known for the player is refused. */
static int touch_open(struct input_absinfo *x, struct input_absinfo *y) {
    const OasisDevice *dev = oasis_device();
    for (int i = 0; i < 8; i++) {
        char node[32], name[96] = {0};
        snprintf(node, sizeof(node), "/dev/input/event%d", i);
        int fd = open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0)
            continue;
        if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) < 0 || strcmp(name, dev->touch)) {
            close(fd);
            continue;
        }
        /* Multi-touch positions where the panel has them; the M1 Plus's Goodix-CTP sends ABS_X and ABS_Y alone (D200). */
        bool mt = !ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), x) && !ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), y) &&
                  x->maximum > 0 && y->maximum > 0;
        if (!mt && (ioctl(fd, EVIOCGABS(ABS_X), x) || ioctl(fd, EVIOCGABS(ABS_Y), y)))
            memset(x, 0, sizeof(*x)), memset(y, 0, sizeof(*y));
        bool fits = x->minimum == 0 && y->minimum == 0 && x->maximum > 0 && y->maximum > 0 &&
                    (!dev->touch_max_x || x->maximum == dev->touch_max_x) &&
                    (!dev->touch_max_y || y->maximum == dev->touch_max_y);
        printf("TOUCH_INFO name=%s node=%s x=%d..%d y=%d..%d%s%s\n", name, node, x->minimum, x->maximum, y->minimum,
               y->maximum, mt ? "" : " single", fits ? "" : " refused");
        if (!fits) {
            close(fd);
            return -1;
        }
        if (dev->touch_real_x && dev->touch_real_y) { /* what it really reports, for every calibration after */
            x->maximum = dev->touch_real_x;
            y->maximum = dev->touch_real_y;
            printf("TOUCH_INFO positions x=0..%d y=0..%d\n", x->maximum, y->maximum);
        }
        oasis_touch_node_set(node);
        return fd;
    }
    return -1;
}
static int loop(rs2ii_preview_surface_t *s, int pipe, void *ctx) {
    struct live_input *touch = ctx;
    uint32_t start = tick();
    uint64_t work_ms = 0;
    unsigned iterations = 0, frames = 0, max_ms = 0;
    live_origin = start;
    lvgl_origin = lv_tick_get();
    lv_tick_set_cb(live_tick);
    while (!oasis_done && tick() - start < 38000) {
        struct pollfd p[2] = {{.fd = pipe, .events = POLLHUP | POLLERR},
                              {.fd = touch->fd, .events = POLLIN}};
        int rc = poll(p, 2, 4);
        if (rc > 0 && p[0].revents)
            break;
        if (rc < 0 && errno != EINTR)
            return -1;
        uint32_t now = tick();
        if (now - start >= 38000)
            break;
        if (p[1].revents & (POLLHUP | POLLERR | POLLNVAL))
            return -1;
        if (p[1].revents & POLLIN)
            lv_indev_read(touch->input);
        unsigned left = 38 - (now - start) / 1000;
        bool updated = oasis_update(left);
        lv_timer_handler();
        updated |= oasis_update(left);
        if (updated)
            lv_refr_now(NULL);
        if (oasis_dirty && rs2ii_preview_present(s, pixels)) {
            oasis_dirty = false;
            frames++;
            oasis_frames_shown++;
        }
        unsigned elapsed = tick() - now;
        work_ms += elapsed;
        if (elapsed > max_ms)
            max_ms = elapsed;
        iterations++;
    }
    printf("OASIS_LOOP iterations=%u frames_submitted=%u mean_work_us=%llu max_work_ms=%u\n",
           iterations, frames, (unsigned long long)(iterations ? work_ms * 1000 / iterations : 0),
           max_ms);
    return 0;
}
#ifdef __mips__
/* A crash on the player leaves where it was in the log: the address, the thread,
 * and what on the stack looks like a way back into the program, for addr2line
 * against oasis-ui-debug. Returning from here faults again, this time for good. */
extern char __executable_start, etext;
static void crash_report(int sig, siginfo_t *info, void *context) {
    const ucontext_t *u = context;
    char thread[17] = "", text[160];
    prctl(PR_GET_NAME, thread);
    uintptr_t sp = (uintptr_t)u->uc_mcontext.gregs[29];
    fprintf(stderr, "OASIS_CRASH signal=%d addr=%p pc=0x%lx ra=0x%lx sp=0x%lx thread=%s\n", sig, info->si_addr,
            (unsigned long)u->uc_mcontext.pc, (unsigned long)u->uc_mcontext.gregs[31], (unsigned long)sp, thread);
    fflush(stderr);
    int size = 0;
    for (int i = 0; i < 256 && size < (int)sizeof(text) - 12; i++) {
        uintptr_t word = ((const uintptr_t *)sp)[i];
        if (word >= (uintptr_t)&__executable_start && word < (uintptr_t)&etext)
            size += snprintf(text + size, sizeof(text) - (size_t)size, " 0x%lx", (unsigned long)word);
    }
    fprintf(stderr, "OASIS_CRASH_STACK%s\n", text);
    fflush(stderr);
}
static void crash_report_install(void) {
    static char other_stack[16384]; /* a stack run out on the main thread still reports */
    stack_t stack = {.ss_sp = other_stack, .ss_size = sizeof(other_stack)};
    sigaltstack(&stack, NULL);
    struct sigaction act = {.sa_sigaction = crash_report, .sa_flags = SA_SIGINFO | SA_RESETHAND | SA_ONSTACK};
    sigemptyset(&act.sa_mask);
    sigaction(SIGSEGV, &act, NULL);
    sigaction(SIGBUS, &act, NULL);
    sigaction(SIGILL, &act, NULL);
    sigaction(SIGFPE, &act, NULL);
    sigaction(SIGABRT, &act, NULL);
}
#else
static void crash_report_install(void) {}
#endif
int main(int argc, char **argv) {
#ifdef OASIS_SONIX
    /* Before anything at all, as in Sonix's own main(): Wi-Fi transfer's page lists folders through a link to this
     * binary named sonix-list, run by thttpd as a CGI program, and in that part it prints JSON and exits. Without
     * this the player's usage came back instead, an empty answer the page could not read (D227). */
    if (webcgi_should_run(argc, argv))
        return webcgi_main();
#endif
    setvbuf(stdout, NULL, _IOLBF, 0);
    crash_report_install();
    if (argc == 2 && !strcmp(argv[1], "--abi-check")) {
        /* And which it is, which an update checks against its file before it is installed (D315). This is the one
         * line the PC's tools/update_file.py reads out of the program, kept in it by being used here. */
        static const char id[] = OASIS_PROGRAM_ID;
        printf("OASIS_ABI_OK no_hardware_access %s\n", id + strlen("OASIS-PROGRAM-ID "));
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--self-test"))
        return rs2ii_display_lease_self_test();
#ifdef OASIS_SONIX
    if (argc >= 2 && !strcmp(argv[1], "--charge-screen")) { /* D83, from the boot script */
        oasis_charge_screen(argc == 3 && !strcmp(argv[2], "ask"));
        return 0;
    }
    /* A card Oasis has never scanned, scanned with nothing on screen and no output, for the check (D275): it leaves a
     * library with tracks as it is. Up to the seconds given, 1800 by default: a scan of a full card takes minutes. */
    if ((argc == 2 || argc == 3) && !strcmp(argv[1], "--library-scan")) {
        char data[48];
        snprintf(data, sizeof(data), "%s/.oasis", oasis_card_root());
        unsigned seconds = argc == 3 ? (unsigned)strtoul(argv[2], NULL, 10) : 1800;
        if (getenv("OASIS_CHECK_SECOND")) /* D411: the PC's made-up second card, by any name (tools/pc-timing) */
            lib_sonix_second(getenv("OASIS_CHECK_SECOND"), false);
        if (!seconds || !lib_sonix_probe(oasis_card_root(), data)) {
            puts("OASIS_BACKEND_FAILED library");
            return 78;
        }
        bool made = lib_sonix_scan_card_now(seconds);
        sync(); /* not lib_sonix_close(): that ends a session's output, and this has none, as the backend check */
        printf("OASIS_LIBRARY_SCAN_OK %d\n", made);
        return made ? 0 : 1;
    }
    /* With no SonixOS to mount it (image 9), for the boot script when nothing is to start. */
    if (argc == 2 && !strcmp(argv[1], "--card-up")) {
        bool up = card_bring_up(oasis_card_root());
        printf("OASIS_CARD_UP %d\n", up);
        return up ? 0 : 1;
    }
    /* Check card's child (card_check.c): exfatprogs' fsck or fsck.fat run as its own program, at the top of a start. */
    if (argc == 5 && !strcmp(argv[1], "--card-check"))
        return card_check_child_main(argc, argv);
    /* Replay gain measured as the pass does it (D148), for the PC: the figures, what the tags say, and the speed. */
    if (argc >= 3 && !strcmp(argv[1], "--rg-measure"))
        return rg_measure_command(argc - 2, argv + 2);
    /* Writing the figures into copies, checked by Sonix's reader and by measuring again (D149). */
    if (argc >= 3 && !strcmp(argv[1], "--rg-tag-test"))
        return rg_tag_test_command(argc - 2, argv + 2);
    /* Updating from the card, as the Software update sheet does it, for the PC (D107). */
    if (argc == 2 && !strcmp(argv[1], "--update-look")) {
        OasisUpdateState u;
        update_look(oasis_card_root(), &u);
        printf("OASIS_UPDATE_STATE file=%d build=%s running=%s previous=%s version=%s this=%s\n", u.state, u.build, u.running,
               u.previous, u.version, u.this_version);
        return 0;
    }
    if (argc == 2 && (!strcmp(argv[1], "--update-install") || !strcmp(argv[1], "--update-back"))) {
        char why[80] = "";
        bool done = argv[1][9] == 'i' ? update_install(oasis_card_root(), why, sizeof(why)) : update_back(why, sizeof(why));
        printf("OASIS_UPDATE_RESULT %s %s\n", done ? "done" : "refused", why);
        return done ? 0 : 1;
    }
    /* What the firmware page would make of a file, for the PC (D109). Looks, and changes nothing. */
    if (argc == 3 && !strcmp(argv[1], "--firmware-look")) {
        struct timespec a, b;
        clock_gettime(CLOCK_MONOTONIC, &a);
        int state = firmware_file_check(argv[2], NULL);
        clock_gettime(CLOCK_MONOTONIC, &b);
        printf("OASIS_FIRMWARE_LOOK state=%d ms=%ld file=%s\n", state, (b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000, argv[2]);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "--screen-png")) { /* for tests: what is showing, as a file (D115) */
#ifdef OASIS_SONIX
        if (!screenshot_file_take(argv[2]))
            return 1;
        pthread_exit(NULL); /* the writer's thread goes on to the end */
#else
        return 2;
#endif
    }
    if (argc == 2 && !strcmp(argv[1], "--reset-settings")) { /* the same: only from a session that was asked */
        if (!getenv("OASIS_RESET_GO")) {
            puts("OASIS_RESET only from a session");
            return 2;
        }
        oasis_reset_settings();
        return 1;
    }
    /* Only from a session that was asked, and never by a stray command: recovery writes what is there. */
    if (argc == 2 && !strcmp(argv[1], "--firmware-restart")) {
        if (!getenv("OASIS_FIRMWARE_GO")) {
            puts("OASIS_FIRMWARE only from a session");
            return 2;
        }
        oasis_firmware_restart();
        return 1;
    }
    if (argc == 2 && !strcmp(argv[1], "--power-off")) { /* D76, from a session */
        oasis_power_off();
        return 1;
    }
#endif
    bool info = argc == 2 && !strcmp(argv[1], "--touch-info"),
         offscreen = argc == 2 && !strcmp(argv[1], "--offscreen-test");
    bool live = argc == 3 && !strcmp(argv[1], "--interactive");
    bool session = false, alone = false, backend = false, splash_only = false, list = false;
#ifndef OASIS_SONIX
    /* Every Settings row of one player, for the guides (settings_list.inc): its key, and the file the rows go to. */
    list = argc == 4 && !strcmp(argv[1], "--settings-list");
    if (list && !oasis_settings_player(argv[2])) {
        fprintf(stderr, "No player %s in the settings list\n", argv[2]);
        return 64;
    }
#endif
#ifdef OASIS_SONIX
    alone = argc == 2 && !strcmp(argv[1], "--standalone"); /* no SonixOS behind it (D70) */
    session = alone || (argc == 3 && !strcmp(argv[1], "--session"));
    backend = argc == 2 && !strcmp(argv[1], "--backend-check");
    splash_only = argc == 2 && !strcmp(argv[1], "--splash-test");
    backend |= splash_only;
    live |= session;
#endif
    if (!info && !offscreen && !live && !backend && !list) {
        fputs("Use --abi-check, --self-test, --touch-info, --offscreen-test, --interactive "
              "STOCK_PID"
#ifdef OASIS_SONIX
              ", --splash-test, --backend-check, --standalone, or --session STOCK_PID"
#else
              ", or --settings-list PLAYER OUT"
#endif
              "\n",
              stderr);
        return 64;
    }
    int fd = -1;
    struct input_absinfo x, y;
    long pid = 0;
    if (info || live) {
        fd = touch_open(&x, &y);
        if (fd < 0) {
            fprintf(stderr, "Expected %s touchscreen (%s) not available\n", oasis_device()->product,
                    oasis_device()->touch);
            return 78;
        }
    }
    if (info) {
        close(fd);
        puts("TOUCH_INFO_OK read_only");
        return 0;
    }
    if (live && !alone) {
        char *end;
        pid = strtol(argv[2], &end, 10);
        if (*end || pid <= 1 || pid > 4194304) {
            close(fd);
            return 64;
        }
    }
    if (!session) /* the backend check reads the card's library and scans it (D60): longer */
        alarm(backend ? 170 : 360); /* the offscreen pages: 150 s until D403 and D404, 210 s until D429 (the RS2 II took about 213), 270 s until D450 (the R1, its 711 captures written to a slow FAT32 card) */
    lv_init();
    lv_display_t *d = lv_display_create(SCREEN_W, SCREEN_H);
    rs2ii_display_lease_set_geometry(SCREEN_W, SCREEN_H, oasis_device()->fb_width, oasis_device()->fb_x, oasis_fb_bpp());
    rs2ii_display_lease_set_backlight(oasis_backlight_dir());
    rs2ii_display_lease_set_565_in_32(oasis_device()->fb_565_in_32);
    assert(d);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
#ifdef OASIS_SONIX
    if (splash_only) {
        /* What a session draws before it takes the screen, offscreen. */
        if (!oasis_fonts())
            return 78;
        splash();
        capture("splash.ppm");
        puts("OASIS_SPLASH_OK");
        return 0;
    }
    if (backend) {
        /* The card's library beside the running player: no output, no screen. */
        char data[48];
        snprintf(data, sizeof(data), "%s/.oasis", oasis_card_root());
        if (getenv("OASIS_CHECK_SECOND"))
            lib_sonix_second(getenv("OASIS_CHECK_SECOND"), false);
#ifndef __mips__
        if (getenv("OASIS_CHECK_COVERS")) /* D468: covers against what the card has now, on tools/pc-timing/covers-test.py's cards */
            lib_sonix_covers_check_begin(data);
#endif
        if (!lib_sonix_probe(oasis_card_root(), data)) {
            puts("OASIS_BACKEND_FAILED library");
            return 78;
        }
        oasis_session = true;
        if (!oasis_init()) {
            fputs("Cannot load packaged fonts\n", stderr);
            return 78;
        }
#ifndef __mips__
        if (getenv("OASIS_CHECK_COVERS")) {
            lib_sonix_covers_check(getenv("OASIS_CHECK_COVERS"), gui_post_service);
            return 0;
        }
#endif
        printf("OASIS_CARD slot=%d readable=%d\n", card_in_slot(), card_readable(oasis_card_root()));
        printf("OASIS_QUEUE_FILE_OK %d\n", lib_sonix_queue_selftest("/tmp/oasis-queue-selftest.txt"));
        printf("OASIS_PLAYLIST_OK %d\n", lib_sonix_playlist_selftest());
        bool ahead = lib_sonix_ahead_selftest(); /* D312 */
        printf("OASIS_AHEAD_OK %d\n", ahead);
        if (!ahead)
            return 1;
        if (getenv("OASIS_CHECK_SLIDE")) { /* D418: the slider's times on this card, and nothing else */
            oasis_slide_check(gui_post_service);
            return 0;
        }
        if (getenv("OASIS_CHECK_SHAPES")) { /* D449: Sleeves' covers whole and square on the made-up card, and nothing else */
            bool shapes = lib_sonix_shapes_selftest(gui_post_service);
            printf("OASIS_SHAPES_OK %d\n", shapes);
            return !shapes;
        }
        oasis_backend_test(capture, gui_post_service);
        if (getenv("OASIS_CHECK_SHUFFLE")) { /* D407: the PC's made-up card alone, as it moves the queue (tools/pc-timing) */
            bool shuffle = lib_sonix_shuffle_selftest();
            printf("OASIS_SHUFFLE_OK %d\n", shuffle);
            if (!shuffle)
                return 1;
        }
        if (getenv("OASIS_CHECK_IN_ORDER")) { /* D450: the same, for Next album in order */
            bool in_order = lib_sonix_in_order_selftest();
            printf("OASIS_IN_ORDER_OK %d\n", in_order);
            if (!in_order)
                return 1;
        }
        if (getenv("OASIS_CHECK_QUEUE")) { /* D422: the same, for Play next and Add to queue */
            bool enqueue = lib_sonix_enqueue_selftest();
            printf("OASIS_ENQUEUE_OK %d\n", enqueue);
            if (!enqueue)
                return 1;
        }
        if (getenv("OASIS_CHECK_PINYIN")) { /* D498: the same card, made with Chinese songs on it too */
            bool pinyin = lib_sonix_pinyin_selftest();
            printf("OASIS_PINYIN_OK %d\n", pinyin);
            if (!pinyin)
                return 1;
        }
        if (getenv("OASIS_CHECK_LENGTHS")) { /* D429: each track's length, as it writes its store on the card */
            bool lengths = lib_sonix_lengths_selftest(data);
            printf("OASIS_LENGTHS_OK %d\n", lengths);
            if (!lengths)
                return 1;
        }
        if (getenv("OASIS_CHECK_PREVIOUS")) { /* D426: the same card alone, as it moves the queue */
            bool previous = lib_sonix_previous_selftest();
            printf("OASIS_PREVIOUS_OK %d\n", previous);
            if (!previous)
                return 1;
        }
        bool books = lib_sonix_books_selftest(data);
        printf("OASIS_BOOKS_OK %d\n", books);
        bool podcasts = lib_sonix_podcasts_selftest(data);
        printf("OASIS_PODCASTS_OK %d\n", podcasts);
        struct rusage u;
        if (!getrusage(RUSAGE_SELF, &u))
            printf("OASIS_PEAK_RSS_KIB %ld\n", u.ru_maxrss);
        return books && podcasts ? 0 : 1;
    }
    if (session) {
        if (!oasis_fonts()) {
            fputs("Cannot load packaged fonts\n", stderr);
            return 78;
        }
        splash();
        oasis_alone = alone;
        int rc = oasis_session_run((pid_t)pid, fd, &x, &y, pixels);
        close(fd);
        puts("OASIS_SESSION_DONE");
        struct rusage u;
        if (!getrusage(RUSAGE_SELF, &u))
            printf("OASIS_PEAK_RSS_KIB %ld\n", u.ru_maxrss);
        bool ending = oasis_power_off_wanted || oasis_firmware_wanted || oasis_reset_wanted;
        if (ending)
            oasis_power_off_begin();
        if (oasis_restart || ending) { /* the same program from the top (D72, D76, D109, D115) */
            static char power_off[] = "--power-off", firmware[] = "--firmware-restart", reset[] = "--reset-settings";
            char *off[] = {argv[0], oasis_firmware_wanted ? firmware : oasis_reset_wanted ? reset : power_off, NULL};
            if (oasis_firmware_wanted)
                setenv("OASIS_FIRMWARE_GO", "1", 1);
            if (oasis_reset_wanted)
                setenv("OASIS_RESET_GO", "1", 1);
            fflush(NULL);
            for (int i = 3; i < 256; i++) /* nothing of the card held open */
                close(i);
            execv("/proc/self/exe", ending ? off : argv);
            perror("oasis: cannot start again");
            if (oasis_power_off_wanted)
                oasis_power_off();
            return 1;
        }
        return rc;
    }
#endif
    if (!oasis_init()) {
        fputs("Cannot load packaged fonts/art\n", stderr);
        return 78;
    }
    int rc = 0;
    if (offscreen) {
        oasis_offscreen_test(capture);
#ifndef OASIS_SONIX
    } else if (list) {
        FILE *out = fopen(argv[3], "w");
        if (!out) {
            fprintf(stderr, "Cannot write the settings list to %s\n", argv[3]);
            return 73;
        }
        rc = oasis_settings_list(out) ? 0 : 1;
        if (fclose(out))
            rc = 1;
#endif
    } else {
        int dupfd = dup(fd);
        assert(dupfd >= 0);
        lv_indev_t *in = touch_pressure_wanted(dupfd) ? touch_pressure_create(dupfd)
                                                     : lv_evdev_create_fd(LV_INDEV_TYPE_POINTER, dupfd); /* D200 */
        if (!in) {
            close(fd);
            return 78;
        }
        lv_indev_set_display(in, d);
        oasis_touch_calibrate(in, x.minimum, y.minimum, x.maximum, y.maximum);
        lv_indev_set_scroll_limit(in, 16);
        lv_indev_set_long_press_time(in, 550);
        lv_timer_set_period(lv_indev_get_read_timer(in), 8);
        lv_indev_add_event_cb(in, oasis_pointer, LV_EVENT_ALL, NULL);
        lv_tick_inc(100);
        lv_timer_handler();
        lv_refr_now(NULL);
        struct live_input touch = {.fd = fd, .input = in};
        rc = rs2ii_display_lease_run((pid_t)pid, pixels, fd, 40, loop, &touch);
        lv_indev_delete(in);
        close(fd);
        puts("OASIS_LIVE_NO_AUDIO_OR_SETTINGS_WRITES");
    }
    struct rusage u;
    if (!getrusage(RUSAGE_SELF, &u))
        printf("OASIS_PEAK_RSS_KIB %ld\n", u.ru_maxrss);
    return rc;
}
