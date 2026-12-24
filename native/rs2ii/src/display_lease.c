/* Display lease. A separate guardian owns the deadline, framebuffer backup,
 * input grabs and stock-process resume. The parent has the same shared backup
 * and retries cleanup if the guardian crashes. A bounded trial (at most 40 s)
 * makes no sound or flash writes. A dev session may run for hours: the UI then
 * bumps a heartbeat, and a UI that stops bumping it is killed (which closes
 * its audio device) before the guardian restores the stock player. The
 * session also hands back the backlight level it found.
 * With no stock player at all (pid 0, D70) there is nothing to pause, back up
 * or hand back, and no deadline: the lease lasts until the UI ends.
 * --self-test uses an anonymous buffer and only a child created by this tool. */
#define _GNU_SOURCE
#include "display_lease.h"
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* The screen is 16-bit, with a second page below the first: 480x800, 480x720 on the R3 Pro II (D171), 360x640 on
 * the AP80 Pro Max (D175), as main.c says before any lease. A framebuffer line can be wider than the screen, as the
 * AP80's 480 for its 360: the screen's image then goes into each line from the first column the glass shows. The
 * Shanling M1 Plus's framebuffer is 32-bit, XRGB8888 at 320x480 (D200): the image stays RGB565, as Oasis draws it,
 * and each pixel is widened as it is copied. Room is kept for the largest (the M1 Plus's two pages are 1,228,800). */
#define LEASE_FB_MAX (480 * 1600 * 2)
static int lease_width = 480, lease_height = 800, lease_fb_width = 480, lease_fb_x = 0, lease_fb_bytes = 2;
/* One page shown, and the lease drawing in place on it (D276, lease_on_device()): the F28's driver. */
static bool lease_in_place;
#define IMAGE_BYTES ((size_t)lease_width * (size_t)lease_height * 2) /* the screen's image, as the UI draws it */
#define LINE_BYTES ((size_t)lease_fb_width * (size_t)lease_fb_bytes)
#define PAGE_BYTES (LINE_BYTES * (size_t)lease_height) /* one of the framebuffer's two pages */
#define FB_BYTES (2 * PAGE_BYTES)
void rs2ii_display_lease_set_geometry(int width, int height, int fb_width, int fb_x, int fb_bpp) {
    bool known = (fb_bpp == 16 && width == 480 && (height == 800 || height == 720) && fb_width == 480 && fb_x == 0) ||
                 (fb_bpp == 16 && width == 360 && height == 640 && fb_width >= 360 && fb_width <= 480 && fb_x >= 0 &&
                  fb_x + 360 <= fb_width) ||
                 (fb_bpp == 32 && width == 320 && height == 480 && fb_width == 320 && fb_x == 0);
    if (!known) /* as before D175: anything else is taken for the RS2 II's, which a framebuffer of another size fails */
        width = 480, height = 800, fb_width = 480, fb_x = 0, fb_bpp = 16;
    lease_width = width, lease_height = height, lease_fb_width = fb_width, lease_fb_x = fb_x, lease_fb_bytes = fb_bpp / 8;
}
/* RGB565 to XRGB8888, each channel's top bits repeated into its bottom ones, so white stays 0xffffff. Opaque: the
 * M1 Plus's layer mixer could read the top byte as alpha. */
static inline uint32_t widen(uint16_t p) {
    uint32_t r = p >> 11 & 31, g = p >> 5 & 63, b = p & 31;
    return 0xff000000u | (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}
/* The screen's image into a page of the framebuffer: whole, or a line at a time where a line is wider (D175), or a
 * pixel at a time where the framebuffer is 32-bit (D200). */
/* A 32-bit framebuffer that carries RGB565 in each pixel's low half, nothing above it (D276): the F28's, whose driver
 * says XRGB8888 and whose smart-LCD controller sends the panel the low 16 bits; its stock player fills it so. */
static bool lease_565_in_32;
void rs2ii_display_lease_set_565_in_32(bool on) { lease_565_in_32 = on; }
static void copy_image(unsigned char *page, const unsigned char *image) {
    if (lease_fb_bytes == 4) {
        for (int y = 0; y < lease_height; y++) {
            uint32_t *out = (uint32_t *)(void *)(page + (size_t)y * LINE_BYTES) + lease_fb_x;
            const uint16_t *in = (const uint16_t *)(const void *)(image + (size_t)y * lease_width * 2);
            if (lease_565_in_32)
                for (int x = 0; x < lease_width; x++)
                    out[x] = in[x];
            else
                for (int x = 0; x < lease_width; x++)
                    out[x] = widen(in[x]);
        }
        return;
    }
    if (lease_width == lease_fb_width) {
        memcpy(page, image, IMAGE_BYTES);
        return;
    }
    for (int y = 0; y < lease_height; y++)
        memcpy(page + (size_t)y * LINE_BYTES + (size_t)lease_fb_x * 2, image + (size_t)y * lease_width * 2,
               (size_t)lease_width * 2);
}
#define INPUT_MAX 7 /* the touch panel and session.c's KEY_SLOTS (D276) */
#define STEPS_MAX 10 /* two of them mixers at most; the RS2 II can queue eight without the charger's two (D464) */
#define PAN_RETRY_MS 1000 /* how long a refused flip is tried again (D74), and how often */
#define PAN_RETRY_EVERY_MS 50
#define GUARDIAN_IDLE_MS 100 /* the guardian's longest sleep with no frame rung for (D234) */
#define ALONE_BOUND_MS 30000 /* with no deadline: for it to come up, and to end (its two mixers at 3 s each) */
/* A value to put back before the stock player resumes: a sysfs attribute, or
 * an ALSA control set through the system's amixer, so that it works even when
 * the UI process is gone. */
typedef struct {
    int mixer;      /* 0: write `value` to the file at `target`; 1: amixer cset */
    char target[160], value[192];
} restore_step_t;
/* The backlight's level, saved at the start and put back at the end: the HiBys' backlight_pwm0 unless the player's
 * row names another (D276). */
static char backlight_path[112] = "/sys/class/backlight/backlight_pwm0/brightness";
#define BACKLIGHT backlight_path
void rs2ii_display_lease_set_backlight(const char *dir) {
    if (dir && dir[0])
        snprintf(backlight_path, sizeof(backlight_path), "%sbrightness", dir);
}
struct lease {
    volatile sig_atomic_t stop_attempted, backup_ready, painted, restored, resumed, error;
    volatile sig_atomic_t grab_attempted, input_released, stalled;
    volatile sig_atomic_t backlight_saved, backlight_restored, flip;
    int inputs[INPUT_MAX], input_count, stall_ms, fb_fd;
    size_t home_offset, shown_offset; /* the page the stock player showed, and the one on screen */
    long long pan_retry_until, pan_retry_at; /* a flip refused, its frame waiting in the hidden page */
    char backlight[16];
    restore_step_t steps[STEPS_MAX];
    volatile sig_atomic_t step_count, steps_done;
    unsigned char backup[LEASE_FB_MAX];
    rs2ii_preview_surface_t surface;
};
static volatile sig_atomic_t interrupted;
static struct lease *active; /* the lease in progress, for restore steps added by the UI */
static void interrupt_handler(int sig) { (void)sig; interrupted = 1; }
bool rs2ii_display_lease_interrupted(void) { return interrupted; }
static long long milliseconds(void) {
    struct timespec t;
    assert(!clock_gettime(CLOCK_MONOTONIC, &t));
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static bool identity(pid_t pid, unsigned long long *start, char *state) {
    char path[80], data[4096];
    snprintf(path, sizeof(path), "/proc/%ld/stat", (long)pid);
    FILE *f = fopen(path, "r");
    if (!f) return false;
    bool ok = fgets(data, sizeof(data), f) != NULL;
    fclose(f);
    if (!ok) return false;
    char *end = strrchr(data, ')'), *save = NULL;
    if (!end) return false;
    char *token = strtok_r(end + 1, " ", &save);
    for (int field = 3; token; ++field, token = strtok_r(NULL, " ", &save)) {
        if (field == 3) *state = *token;
        if (field == 22) { *start = strtoull(token, NULL, 10); return *start != 0; }
    }
    return false;
}
static bool same_process(pid_t pid, unsigned long long start) {
    unsigned long long current;
    char state;
    return identity(pid, &current, &state) && current == start && state != 'Z' && state != 'X';
}
static bool all_threads_stopped(pid_t pid) {
    char path[96];
    snprintf(path, sizeof(path), "/proc/%ld/task", (long)pid);
    DIR *dir = opendir(path);
    if (!dir) return false;
    bool stopped = true;
    unsigned count = 0;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (entry->d_name[0] < '0' || entry->d_name[0] > '9') continue;
        unsigned long long start;
        char state;
        ++count;
        if (!identity((pid_t)strtol(entry->d_name, NULL, 10), &start, &state) || state != 'T') stopped = false;
    }
    closedir(dir);
    return stopped && count;
}
/* An active stream or USB/audio endpoint must be closed before a display
 * lease. Check again after the entire stock thread group is stopped. */
static bool no_audio_fd(pid_t pid) {
    char directory[80], path[400], target[512];
    snprintf(directory, sizeof(directory), "/proc/%ld/fd", (long)pid);
    DIR *dir = opendir(directory);
    if (!dir) return false;
    bool clear = true;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (entry->d_name[0] == '.') continue;
        snprintf(path, sizeof(path), "%s/%s", directory, entry->d_name);
        ssize_t n = readlink(path, target, sizeof(target) - 1);
        if (n < 0) { clear = false; break; }
        target[n] = 0;
        if (strstr(target, "/dev/snd/pcm") || strstr(target, "/dev/dsp") || strstr(target, "/dev/watchdog")) {
            clear = false; break;
        }
    }
    closedir(dir);
    return clear;
}
bool rs2ii_preview_present(rs2ii_preview_surface_t *s, const unsigned char *pixels) {
    if (!__sync_bool_compare_and_swap(&s->locked, 0, 1)) return false;
    memcpy(s->pixels, pixels, IMAGE_BYTES);
    ++s->sequence;
    __sync_synchronize();
    __sync_lock_release(&s->locked);
    if (s->doorbell >= 0) { /* never waits: a full pipe already says there is a frame */
        char ring = 'F';
        if (write(s->doorbell, &ring, 1) < 0 && errno != EAGAIN) s->doorbell = -1;
    }
    return true;
}
static void backlight_save(struct lease *s) {
    int fd = open(BACKLIGHT, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    ssize_t n = read(fd, s->backlight, sizeof(s->backlight) - 1);
    close(fd);
    if (n > 0) { s->backlight[n] = 0; s->backlight_saved = 1; }
}
static bool backlight_restore(struct lease *s) {
    if (!s->backlight_saved || s->backlight_restored) return true;
    int fd = open(BACKLIGHT, O_WRONLY | O_CLOEXEC);
    ssize_t want = (ssize_t)strlen(s->backlight);
    bool ok = fd >= 0 && write(fd, s->backlight, (size_t)want) == want;
    if (fd >= 0) close(fd);
    if (ok) s->backlight_restored = 1;
    return ok;
}
static int test_pan_refusals = -1; /* the self-test's panel: this many flips refused, then taken */
/* Pans the display to the page at `offset`; false when the driver refuses. */
bool rs2ii_display_restart_lcd(void) {
    int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    struct fb_var_screeninfo v;
    bool ok = fd >= 0 && !ioctl(fd, FBIOGET_VSCREENINFO, &v);
    if (ok) {
        v.activate = FB_ACTIVATE_NOW | FB_ACTIVATE_FORCE;
        ok = !ioctl(fd, FBIOPUT_VSCREENINFO, &v);
    }
    if (fd >= 0)
        close(fd);
    return ok;
}
static bool pan(int fb_fd, size_t offset) {
    if (test_pan_refusals >= 0) {
        if (!test_pan_refusals)
            return true;
        test_pan_refusals--;
        errno = EBUSY;
        return false;
    }
    struct fb_var_screeninfo v;
    if (fb_fd < 0 || ioctl(fb_fd, FBIOGET_VSCREENINFO, &v)) return false;
    v.xoffset = 0;
    v.yoffset = (unsigned)(offset / LINE_BYTES);
    return ioctl(fb_fd, FBIOPAN_DISPLAY, &v) == 0;
}
/* A session's frame goes to the page that is not on screen, which is then
 * panned in: copying into the page being scanned out tears during scrolls.
 * A bounded trial, or a driver that will not pan, draws in place as before.
 * Busy is not "will not" (D74): the panel refuses a flip while it goes dark or
 * comes back, and it shows nothing after a wake until the next flip, so giving
 * up there leaves it black at every wake from then on. */
/* In two halves (D232): the copy, which reads the UI's image and so is done under the surface's lock, and the flip,
 * which is not. On the M1 Plus a pan blocks until the frame has gone, about 15 ms, and with it under the lock the
 * UI's next frame waited for it: about 43 frames a second at most. */
static size_t copy_frame(struct lease *s, unsigned char *fb) {
    size_t to = s->flip ? (s->shown_offset ? 0 : PAGE_BYTES) : s->shown_offset;
    copy_image(fb + to, s->surface.pixels);
    __sync_synchronize();
    return to;
}
static void show_frame(struct lease *s, unsigned char *fb, size_t page) {
    if (s->flip) {
        if (pan(s->fb_fd, page)) {
            s->shown_offset = page;
            s->pan_retry_until = 0;
            s->surface.panned++;
            return;
        }
        int refused = errno;
        printf("DISPLAY_LEASE_PAN_REFUSED errno=%d to=%zu shown=%zu\n", refused, page, s->shown_offset);
        if (refused == EBUSY) {
            s->pan_retry_until = milliseconds() + PAN_RETRY_MS;
            s->pan_retry_at = milliseconds() + PAN_RETRY_EVERY_MS;
            return;
        }
        s->flip = 0;
        /* Drawn in place from here: this frame from the page it went to, not from the UI's image, not held now. */
        memcpy(fb + s->shown_offset, fb + page, PAGE_BYTES);
    } else if (lease_in_place && s->fb_fd >= 0) {
        /* One page, in place (D276): the F28's ST7796S on the X1000's smart-LCD controller keeps its own picture and
         * is sent a frame only when the driver is panned, so the page is panned to where it already is. Without it
         * the panel kept the stock player's last picture under every frame Oasis drew. */
        static int told;
        if (!pan(s->fb_fd, s->shown_offset) && !told++)
            printf("DISPLAY_LEASE_SEND_REFUSED errno=%d\n", errno);
    }
    s->surface.panned++;
}
static void present_frame(struct lease *s, unsigned char *fb) { show_frame(s, fb, copy_frame(s, fb)); }
/* The frame a busy panel refused, if no newer one has come. Not for long: with
 * the screen dark there is nothing to show, and waking it draws a frame anyway. */
static void retry_pan(struct lease *s) {
    long long now = milliseconds();
    if (!s->pan_retry_until || now < s->pan_retry_at)
        return;
    size_t hidden = s->shown_offset ? 0 : PAGE_BYTES;
    if (pan(s->fb_fd, hidden)) {
        s->shown_offset = hidden;
        s->pan_retry_until = 0;
        s->surface.panned++;
    } else if (now >= s->pan_retry_until)
        s->pan_retry_until = 0;
    else
        s->pan_retry_at = now + PAN_RETRY_EVERY_MS;
}
/* Whether the file already reads as the value, trailing newlines aside. */
static bool holds(const char *path, const char *value) {
    char now[sizeof(((restore_step_t *)0)->value)];
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    ssize_t n = read(fd, now, sizeof(now) - 1);
    close(fd);
    size_t want = strlen(value);
    while (n > 0 && now[n - 1] == '\n') n--;
    while (want > 0 && value[want - 1] == '\n') want--;
    return n >= 0 && (size_t)n == want && !memcmp(now, value, want);
}
static bool run_steps(struct lease *s) {
    if (s->steps_done) return true;
    bool ok = true;
    for (int i = 0; i < s->step_count; i++) {
        restore_step_t *step = &s->steps[i];
        if (!step->mixer) {
            int fd = open(step->target, O_WRONLY | O_CLOEXEC);
            ssize_t n = (ssize_t)strlen(step->value);
            /* A refused write is done when the file already holds the value: a
             * USB gadget's UDC refuses to be unbound or bound twice, and DAC
             * mode left in the session has already put both back (D56). */
            if ((fd < 0 || write(fd, step->value, (size_t)n) != n) && !holds(step->target, step->value)) ok = false;
            if (fd >= 0) close(fd);
            continue;
        }
        char name[200];
        snprintf(name, sizeof(name), "name=%s", step->target);
        pid_t child = fork();
        if (child == 0) {
            int null = open("/dev/null", O_WRONLY);
            if (null >= 0) { dup2(null, 1); dup2(null, 2); }
            execl("/usr/bin/amixer", "amixer", "-q", "cset", name, step->value, (char *)NULL);
            _exit(127);
        }
        int status = 0;
        long long until = milliseconds() + 3000;
        pid_t done = 0;
        while (child > 0 && (done = waitpid(child, &status, WNOHANG)) == 0 && milliseconds() < until) usleep(10000);
        if (child > 0 && done == 0) { kill(child, SIGKILL); waitpid(child, &status, 0); }
        if (child < 0 || done != child || !WIFEXITED(status) || WEXITSTATUS(status)) ok = false;
    }
    if (ok) s->steps_done = 1;
    return ok;
}
bool rs2ii_lease_restore_file(const char *path, const char *value) {
    struct lease *s = active;
    if (!s || s->step_count >= STEPS_MAX || strlen(path) >= sizeof(s->steps[0].target) ||
        strlen(value) >= sizeof(s->steps[0].value)) return false;
    restore_step_t *step = &s->steps[s->step_count];
    step->mixer = 0;
    snprintf(step->target, sizeof(step->target), "%s", path);
    snprintf(step->value, sizeof(step->value), "%s", value);
    __sync_synchronize();
    s->step_count++;
    return true;
}
bool rs2ii_lease_restore_mixer(const char *control, int value) {
    struct lease *s = active;
    if (!s || s->step_count >= STEPS_MAX || strlen(control) >= sizeof(s->steps[0].target)) return false;
    restore_step_t *step = &s->steps[s->step_count];
    step->mixer = 1;
    snprintf(step->target, sizeof(step->target), "%s", control);
    snprintf(step->value, sizeof(step->value), "%d", value);
    __sync_synchronize();
    s->step_count++;
    return true;
}
static bool restore(struct lease *s, unsigned char *fb, pid_t pid, unsigned long long start) {
    /* Framebuffer first, SIGCONT second. Idempotent for parent fallback. */
    if (s->backup_ready && !s->restored) {
        memcpy(fb, s->backup, FB_BYTES);
        __sync_synchronize();
        /* Both pages are as they were; show the one the stock player showed. */
        if (s->shown_offset != s->home_offset && pan(s->fb_fd, s->home_offset))
            s->shown_offset = s->home_offset;
        s->restored = 1;
    }
    bool input_ok = backlight_restore(s);
    if (s->grab_attempted && !s->input_released) {
        bool released = true;
        for (int i = 0; i < s->input_count; i++)
            if (ioctl(s->inputs[i], EVIOCGRAB, 0)) released = false;
        if (released) s->input_released = 1;
        input_ok = input_ok && released;
    }
    if (!run_steps(s)) input_ok = false;
    if (s->stop_attempted && !s->resumed) {
        if (!same_process(pid, start) || kill(pid, SIGCONT)) return false;
        s->resumed = 1;
    }
    return input_ok;
}
static void guardian(struct lease *s, unsigned char *fb, const unsigned char *image,
                     size_t offset, pid_t pid, unsigned long long start,
                     int heartbeat, int ready, int duration_ms, int fb_fd, int fault) {
    pid_t ui = getppid();
    setsid();
    signal(SIGHUP, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, interrupt_handler);
    signal(SIGINT, interrupt_handler);
    long long deadline = pid ? milliseconds() + duration_ms : LLONG_MAX;
    if (pid) {
        if (!same_process(pid, start)) goto fail;
        s->stop_attempted = 1;
        __sync_synchronize();
        if (kill(pid, SIGSTOP)) goto fail;
        while (!all_threads_stopped(pid)) {
            if (interrupted || milliseconds() >= deadline) goto fail;
            usleep(10000);
        }
    }
    if (fault == 3 && fb_fd < 0) _exit(99); /* Dummy-process test only. */
    if (fb_fd >= 0) {
        struct fb_var_screeninfo v;
        if ((pid && !no_audio_fd(pid)) || ioctl(fb_fd, FBIOGET_VSCREENINFO, &v) ||
            v.xres != (unsigned)lease_fb_width || v.yres != (unsigned)lease_height || v.xres_virtual != (unsigned)lease_fb_width ||
            v.yres_virtual != (lease_in_place ? 1u : 2u) * (unsigned)lease_height ||
            v.bits_per_pixel != (unsigned)lease_fb_bytes * 8u || v.xoffset ||
            (size_t)v.yoffset * LINE_BYTES != offset) goto fail;
    }
    if (s->input_count) {
        s->grab_attempted = 1;
        __sync_synchronize();
        /* While grabbed, the paused player's own descriptors receive nothing, so
         * no touch, key or wheel turn from the lease reaches it when it resumes. */
        for (int i = 0; i < s->input_count; i++) {
            if (ioctl(s->inputs[i], EVIOCGRAB, 1)) goto fail;
            /* Discard events from before the lease. The caller has not started its
             * read loop yet; all descriptors refer to this same evdev client. */
            struct input_event events[32];
            ssize_t n;
            unsigned batches = 0;
            while ((n = read(s->inputs[i], events, sizeof(events))) > 0) {
                if (++batches > 128 || milliseconds() >= deadline) goto fail;
            }
            if (n < 0 && errno != EAGAIN) goto fail;
        }
        /* The first input is the touchscreen: the lease must not start mid-touch.
         * With no stock player to go back to, a thumb on the glass must not stop it. */
        unsigned char keys[(KEY_MAX + 8) / 8] = {0};
        if (pid && (ioctl(s->inputs[0], EVIOCGKEY(sizeof(keys)), keys) < 0 ||
                    (keys[BTN_TOUCH / 8] & (1u << (BTN_TOUCH % 8))))) goto fail;
    }
    if (fb_fd >= 0 && s->stall_ms) backlight_save(s);
    if (pid) {
        memcpy(s->backup, fb, FB_BYTES);
        __sync_synchronize();
        s->backup_ready = 1;
    }
    if (fault == 4 && fb_fd < 0) _exit(99);
    copy_image(fb + offset, image);
    __sync_synchronize();
    if (lease_in_place && fb_fd >= 0) /* a panel that keeps its own picture: sent (D276, show_frame()) */
        pan(fb_fd, offset);
    s->painted = 1;
    if (write(ready, "R", 1) != 1) goto fail;
    unsigned beat = s->surface.heartbeat;
    long long beat_at = milliseconds();
    while (!interrupted && milliseconds() < deadline) {
        if (s->stall_ms) {
            if (s->surface.heartbeat != beat) {
                beat = s->surface.heartbeat;
                beat_at = milliseconds();
            } else if (milliseconds() - beat_at > s->stall_ms) {
                /* A hung UI may hold the audio device: end it before resuming. */
                s->stalled = 1;
                kill(ui, SIGKILL);
                break;
            }
        }
        struct pollfd event = {.fd = heartbeat, .events = POLLIN | POLLHUP};
        /* The UI rings for each frame it posts (D234): until then the guardian sleeps, up to GUARDIAN_IDLE_MS for its
         * own checks (the stall, the deadline), where it looked every 4 ms, 250 wakes a second with the screen dark
         * too. A frame left waiting, posted during the last flip or with the lock held, is looked at after 1 ms
         * (D232), and a refused flip at its retry. Restoration and parent-loss handling keep their own deadline. */
        bool waiting = s->surface.sequence != s->surface.displayed_sequence;
        int result = poll(&event, 1, waiting ? 1 : s->pan_retry_until ? PAN_RETRY_EVERY_MS : GUARDIAN_IDLE_MS);
        if (result < 0 && errno != EINTR) break;
        if (result > 0 && (event.revents & POLLIN)) {
            char rings[64];
            if (read(heartbeat, rings, sizeof(rings)) == 0) break; /* Parent exits, crashes or closes pipe. */
        } else if (result > 0 && event.revents) break;
        if (s->surface.sequence != s->surface.displayed_sequence &&
            __sync_bool_compare_and_swap(&s->surface.locked, 0, 1)) {
            unsigned sequence = s->surface.sequence;
            size_t page = copy_frame(s, fb);
            s->surface.displayed_sequence = sequence;
            __sync_synchronize();
            __sync_lock_release(&s->surface.locked);
            show_frame(s, fb, page); /* the UI free to post its next frame meanwhile */
        }
        retry_pan(s);
    }
    if (s->stalled) { s->error = 1; restore(s, fb, pid, start); _exit(1); }
    if (!restore(s, fb, pid, start)) goto fail;
    _exit(0);
fail:
    s->error = 1;
    restore(s, fb, pid, start);
    _exit(1);
}
/* Test cases: normal deadline, parent pipe disappearing, guardian SIGKILL.
 * Also cover guardian exits before/after backup but before drawing.
 * Shared backup survives a dead guardian, so the parent can restore too. */
static int lease(unsigned char *fb, const unsigned char *image, size_t offset,
                 pid_t pid, unsigned long long start, int duration, int fault, int fb_fd,
                 const int *inputs, int input_count, int stall_ms, rs2ii_preview_loop_t loop,
                 void *context) {
    struct lease *s = mmap(NULL, sizeof(*s), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    assert(s != MAP_FAILED);
    memset(s, 0, sizeof(*s));
    for (int i = 0; i < input_count && i < INPUT_MAX; i++) s->inputs[s->input_count++] = inputs[i];
    s->stall_ms = stall_ms;
    s->fb_fd = fb_fd;
    s->home_offset = s->shown_offset = offset;
    s->flip = stall_ms > 0 && fb_fd >= 0 && !lease_in_place; /* one page shown (D276): in place from the start */
    active = s;
    int bound = pid ? duration : ALONE_BOUND_MS;
    int heartbeat[2], ready[2];
    /* Closed on exec (D156): a program the UI starts, as the R1's Bluetooth daemons, would otherwise keep the
     * heartbeat's end open after the UI has let go of it, and the guardian kill the UI as hung 20 s later. The
     * guardian is a fork with no exec, and keeps its own ends. */
    assert(!pipe2(heartbeat, O_CLOEXEC) && !pipe2(ready, O_CLOEXEC));
    s->surface.doorbell = -1;
    fflush(NULL);
    pid_t guard = fork();
    assert(guard >= 0);
    if (!guard) {
        close(heartbeat[1]); close(ready[0]);
        guardian(s, fb, image, offset, pid, start, heartbeat[0], ready[1], duration, fb_fd, fault);
    }
    close(heartbeat[0]); close(ready[1]);
    /* The frames' doorbell (D234): the UI's end never blocks it, as the guardian may be busy with a flip. */
    if (fcntl(heartbeat[1], F_SETFL, fcntl(heartbeat[1], F_GETFL) | O_NONBLOCK) == 0) s->surface.doorbell = heartbeat[1];
    signal(SIGHUP, interrupt_handler);
    signal(SIGINT, interrupt_handler);
    signal(SIGTERM, interrupt_handler);
    char marker = 0;
    struct pollfd event = {.fd = ready[0], .events = POLLIN | POLLHUP};
    if (poll(&event, 1, bound + 1000) > 0) read(ready[0], &marker, 1);
    if (marker == 'R') {
        printf("DISPLAY_LEASE_VISIBLE duration_ms=%d\n", duration);
        fflush(stdout);
    }
    if (marker == 'R' && loop) {
        if (loop(&s->surface, ready[0], context) < 0) s->error = 1;
        s->surface.doorbell = -1;
        close(heartbeat[1]); heartbeat[1] = -1;
    }
    close(ready[0]);
    if ((fault == 1 || interrupted) && heartbeat[1] >= 0) { close(heartbeat[1]); heartbeat[1] = -1; }
    if (fault == 2) assert(!kill(guard, SIGKILL));
    int status;
    long long parent_deadline = milliseconds() + bound + 1500;
    for (;;) {
        pid_t done = waitpid(guard, &status, WNOHANG);
        if (done == guard) break;
        if (done < 0 && errno != EINTR) { s->error = 1; break; }
        if (interrupted && heartbeat[1] >= 0) { close(heartbeat[1]); heartbeat[1] = -1; }
        if (milliseconds() > parent_deadline) {
            kill(guard, SIGKILL);
            waitpid(guard, &status, 0);
            s->error = 1;
            break;
        }
        usleep(10000);
    }
    if (heartbeat[1] >= 0) close(heartbeat[1]);
    bool recovered = restore(s, fb, pid, start);
    int rc = marker == 'R' && recovered && s->painted && (!pid || (s->restored && s->resumed)) && !s->error ? 0 : 1;
    printf("DISPLAY_LEASE_RESTORED backup=%d resume=%d error=%d\n", s->restored, s->resumed, s->error);
    if (s->input_count) printf("DISPLAY_LEASE_INPUT_RELEASED %d\n", s->input_released);
    if (s->backlight_saved) printf("DISPLAY_LEASE_BACKLIGHT_RESTORED %d\n", s->backlight_restored);
    if (s->stalled) printf("DISPLAY_LEASE_UI_STALLED killed=1\n");
    if (s->step_count) printf("DISPLAY_LEASE_STEPS_RESTORED %d/%d\n", s->steps_done ? s->step_count : 0, s->step_count);
    active = NULL;
    munmap(s, sizeof(*s));
    return rc;
}
static int frame_loop_test(rs2ii_preview_surface_t *surface, int guard_pipe, void *context) {
    unsigned char *fb = context;
    unsigned char *frame = malloc(IMAGE_BYTES);
    assert(frame);
    memset(frame, 0x33, IMAGE_BYTES);
    assert(rs2ii_preview_present(surface, frame));
    long long deadline = milliseconds() + 800;
    while (surface->displayed_sequence == 0 && milliseconds() < deadline) {
        struct pollfd p = {.fd = guard_pipe, .events = POLLHUP};
        assert(poll(&p, 1, 5) == 0);
    }
    assert(surface->displayed_sequence == 1);
    for (size_t i = 0; i < IMAGE_BYTES; ++i) assert(fb[IMAGE_BYTES + i] == 0x33);
    free(frame);
    return 0; /* Exercise early UI exit and restore after an actual update. */
}
/* A program the UI starts that outlives the session, as the R1's Bluetooth daemons do (D156): it must not keep a
 * copy of the guardian's pipes, or the guardian never sees the UI end, takes it for hung and kills it. */
static pid_t test_daemon = -1;
static int daemon_loop_test(rs2ii_preview_surface_t *surface, int guard_pipe, void *context) {
    (void)guard_pipe;
    (void)context;
    surface->heartbeat++;
    fflush(NULL);
    test_daemon = fork();
    assert(test_daemon >= 0);
    if (!test_daemon) {
        execlp("sleep", "sleep", "30", (char *)NULL);
        _exit(127);
    }
    return 0;
}
int rs2ii_display_lease_self_test(void) {
    int kept[5] = {lease_width, lease_height, lease_fb_width, lease_fb_x, lease_fb_bytes * 8};
    rs2ii_display_lease_set_geometry(480, 800, 480, 0, 16); /* the cases below are the RS2 II's, where a page is the image */
    unsigned char *fb = mmap(NULL, FB_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    unsigned char *image = malloc(IMAGE_BYTES);
    assert(fb != MAP_FAILED && image);
    memset(image, 0xa5, IMAGE_BYTES);
    for (int fault = 0; fault < 6; ++fault) {
        memset(fb, 0x5a, FB_BYTES);
        pid_t target = fork();
        assert(target >= 0);
        if (!target) { signal(SIGTERM, SIG_DFL); for (;;) pause(); }
        unsigned long long start;
        char state;
        assert(identity(target, &start, &state));
        int rc = lease(fb, image, IMAGE_BYTES, target, start, fault == 5 ? 1000 : 250,
                       fault, -1, NULL, 0, 0, fault == 5 ? frame_loop_test : NULL, fb);
        bool resumed = false;
        for (int tries = 0; tries < 50; ++tries) {
            assert(identity(target, &start, &state));
            if (state != 'T') { resumed = true; break; }
            usleep(10000);
        }
        kill(target, SIGKILL); waitpid(target, NULL, 0);
        assert((fault == 3 || fault == 4 ? rc == 1 : rc == 0) && resumed);
        for (size_t i = 0; i < FB_BYTES; ++i) assert(fb[i] == 0x5a);
        printf("DISPLAY_LEASE_SELFTEST case=%d passed\n", fault);
    }
    /* With no stock player: nothing paused or backed up, the frame drawn, and over when the UI ends. */
    memset(fb, 0x5a, FB_BYTES);
    assert(!lease(fb, image, IMAGE_BYTES, 0, 0, 0, 0, -1, NULL, 0, 0, frame_loop_test, fb));
    for (size_t i = 0; i < IMAGE_BYTES; ++i) assert(fb[i] == 0x5a);
    puts("DISPLAY_LEASE_SELFTEST case=alone passed");
    /* And with a program left running that the UI started: over as soon as the UI ends, not killed as hung. */
    memset(fb, 0x5a, FB_BYTES);
    long long daemon_from = milliseconds();
    assert(!lease(fb, image, IMAGE_BYTES, 0, 0, 0, 0, -1, NULL, 0, 3000, daemon_loop_test, fb));
    long long daemon_ms = milliseconds() - daemon_from;
    assert(test_daemon > 0);
    kill(test_daemon, SIGKILL);
    waitpid(test_daemon, NULL, 0);
    assert(daemon_ms < 1500);
    printf("DISPLAY_LEASE_SELFTEST case=alone_daemon passed ms=%lld\n", daemon_ms);
    /* A flip refused by a busy panel (D74): the frame waits, flipping stays on, and it goes in. */
    struct lease *busy = calloc(1, sizeof(*busy));
    assert(busy);
    busy->flip = 1;
    busy->shown_offset = IMAGE_BYTES;
    memset(busy->surface.pixels, 0x77, IMAGE_BYTES);
    test_pan_refusals = 2;
    present_frame(busy, fb);
    assert(busy->flip && busy->shown_offset == IMAGE_BYTES && busy->pan_retry_until && fb[0] == 0x77);
    busy->pan_retry_at = 0;
    retry_pan(busy);
    assert(busy->shown_offset == IMAGE_BYTES && busy->pan_retry_until);
    busy->pan_retry_at = 0;
    retry_pan(busy);
    assert(busy->shown_offset == 0 && !busy->pan_retry_until);
    /* And one that stays busy is left alone, until the next frame's flip. */
    test_pan_refusals = 1000;
    memset(busy->surface.pixels, 0x66, IMAGE_BYTES);
    present_frame(busy, fb);
    assert(busy->flip && busy->shown_offset == 0 && fb[IMAGE_BYTES] == 0x66);
    busy->pan_retry_at = 0;
    busy->pan_retry_until = 1;
    retry_pan(busy);
    assert(!busy->pan_retry_until);
    test_pan_refusals = 0;
    present_frame(busy, fb);
    assert(busy->shown_offset == IMAGE_BYTES);
    test_pan_refusals = -1;
    free(busy);
    puts("DISPLAY_LEASE_SELFTEST case=busy_panel passed");
    munmap(fb, FB_BYTES); free(image);
    /* A screen narrower than the framebuffer's line (D175): each of its lines from the glass's first column, the
     * columns either side as they were, and the line after where the next begins. */
    rs2ii_display_lease_set_geometry(360, 640, 480, 60, 16);
    assert(IMAGE_BYTES == 360u * 640 * 2 && PAGE_BYTES == 480u * 640 * 2 && LINE_BYTES == 960);
    fb = mmap(NULL, FB_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    image = malloc(IMAGE_BYTES);
    assert(fb != MAP_FAILED && image);
    memset(fb, 0x5a, FB_BYTES);
    memset(image, 0xa5, IMAGE_BYTES);
    copy_image(fb + PAGE_BYTES, image);
    for (size_t i = 0; i < FB_BYTES; ++i) {
        size_t column = i % LINE_BYTES / 2;
        assert(fb[i] == (i >= PAGE_BYTES && column >= 60 && column < 420 ? 0xa5 : 0x5a));
    }
    munmap(fb, FB_BYTES); free(image);
    puts("DISPLAY_LEASE_SELFTEST case=narrow_screen passed");
    /* A 32-bit framebuffer (D200): every pixel widened, white still white, black still black, each channel's top bits
     * where XRGB8888 keeps them, opaque, and nothing written outside the page. */
    rs2ii_display_lease_set_geometry(320, 480, 320, 0, 32);
    assert(IMAGE_BYTES == 320u * 480 * 2 && PAGE_BYTES == 320u * 480 * 4 && LINE_BYTES == 1280);
    fb = mmap(NULL, FB_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    image = malloc(IMAGE_BYTES);
    assert(fb != MAP_FAILED && image);
    memset(fb, 0x5a, FB_BYTES);
    static const uint16_t SAMPLES[] = {0xffff, 0x0000, 0xf800, 0x07e0, 0x001f, 0x8410};
    static const uint32_t WIDE[] = {0xffffffffu, 0xff000000u, 0xffff0000u, 0xff00ff00u, 0xff0000ffu, 0xff848284u};
    uint16_t *in = (uint16_t *)(void *)image;
    for (size_t i = 0; i < IMAGE_BYTES / 2; i++)
        in[i] = SAMPLES[i % 6];
    copy_image(fb + PAGE_BYTES, image);
    const uint32_t *out = (const uint32_t *)(const void *)(fb + PAGE_BYTES);
    for (size_t i = 0; i < PAGE_BYTES / 4; i++)
        assert(out[i] == WIDE[i % 6]);
    for (size_t i = 0; i < PAGE_BYTES; i++)
        assert(fb[i] == 0x5a);
    /* The F28's (D276): the same 32-bit page, RGB565 in each pixel's low half and nothing above it, as its stock player
     * fills it; its smart-LCD controller sends the low half on. */
    rs2ii_display_lease_set_565_in_32(true);
    copy_image(fb + PAGE_BYTES, image);
    for (size_t i = 0; i < PAGE_BYTES / 4; i++)
        assert(out[i] == SAMPLES[i % 6]);
    rs2ii_display_lease_set_565_in_32(false);
    for (size_t i = 0; i < PAGE_BYTES; i++)
        assert(fb[i] == 0x5a);
    munmap(fb, FB_BYTES); free(image);
    puts("DISPLAY_LEASE_SELFTEST case=xrgb8888 passed");
    puts("DISPLAY_LEASE_SELFTEST case=rgb565_in_32 passed");
    rs2ii_display_lease_set_geometry(kept[0], kept[1], kept[2], kept[3], kept[4]);
    puts("DISPLAY_LEASE_SELFTEST_OK no_hardware_access");
    return 0;
}
/* The framebuffer as it was found, one page shown, where the lease asked for a second (D276): the picture left on the
 * first, where the stock player draws. Nothing where it had its two. */
static void one_page_back(int fd, unsigned height) {
    struct fb_var_screeninfo v;
    if (!height || ioctl(fd, FBIOGET_VSCREENINFO, &v))
        return;
    v.yres_virtual = height;
    v.yoffset = 0;
    printf("OASIS_FB one page again: %s\n", ioctl(fd, FBIOPUT_VSCREENINFO, &v) ? "refused" : "done");
}
static int lease_on_device(pid_t pid, const unsigned char *image, const int *inputs, int input_count,
                           int seconds, int stall_ms, rs2ii_preview_loop_t loop, void *context) {
    interrupted = 0;
    unsigned long long start = 0;
    if (pid) {
        char path[80], target[256], state;
        snprintf(path, sizeof(path), "/proc/%ld/exe", (long)pid);
        ssize_t n = readlink(path, target, sizeof(target) - 1);
        if (n < 0) return 78;
        target[n] = 0;
        if ((strcmp(target, "/usr/bin/hiby_player") && strcmp(target, "/usr/bin/sonix_player")) || !identity(pid, &start, &state) ||
            state == 'T' || !no_audio_fd(pid)) return 78;
    }
    int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo fix;
    if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &fix)) return 78;
    /* The Surfans F28's driver keeps two pages' memory and shows one (D276). The second is asked for, as Sonix's charging
     * screen asks for it, and the one page given back when the lease is over; the F28's driver says yes and changes
     * nothing, so it counts only once the driver reads back two. Where it will not, the lease draws in place on the one
     * page, as a driver that will not pan has it drawn (show_frame()), its two pages' memory mapped as on the others.
     * Only where one page is shown: every other player's framebuffer already has its two. */
    unsigned one_page = 0;
    bool in_place = false;
    if (v.yres == (unsigned)lease_height && v.yres_virtual == (unsigned)lease_height && fix.smem_len >= FB_BYTES) {
        struct fb_var_screeninfo two = v;
        two.yres_virtual = 2u * (unsigned)lease_height;
        two.yoffset = 0;
        bool asked = !ioctl(fd, FBIOPUT_VSCREENINFO, &two);
        if (ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &fix)) {
            close(fd);
            return 78;
        }
        if (v.yres_virtual == 2u * (unsigned)lease_height)
            one_page = (unsigned)lease_height;
        else
            in_place = v.yres_virtual == (unsigned)lease_height && !v.yoffset;
        printf("OASIS_FB second page %s: virtual %ux%u%s\n", one_page ? "taken" : asked ? "said yes, not given" : "refused",
               v.xres_virtual, v.yres_virtual, in_place ? ": drawn in place on the one" : "");
    }
    /* RGB565 at exactly two pages on the HiBys; XRGB8888 on the M1 Plus (D200), whose driver may keep more memory
     * than the two pages it shows. */
    bool rgb565 = lease_fb_bytes == 2 && v.bits_per_pixel == 16 && fix.smem_len == FB_BYTES && v.red.offset == 11 &&
                  v.red.length == 5 && v.green.offset == 5 && v.green.length == 6 && !v.blue.offset && v.blue.length == 5;
    bool xrgb8888 = lease_fb_bytes == 4 && v.bits_per_pixel == 32 && fix.smem_len >= FB_BYTES && v.red.offset == 16 &&
                    v.red.length == 8 && v.green.offset == 8 && v.green.length == 8 && !v.blue.offset && v.blue.length == 8;
    if (v.xres != (unsigned)lease_fb_width || v.yres != (unsigned)lease_height || v.xres_virtual != (unsigned)lease_fb_width ||
        v.yres_virtual != (in_place ? 1u : 2u) * (unsigned)lease_height || !(rgb565 || xrgb8888) || fix.line_length != LINE_BYTES ||
        v.xoffset || (v.yoffset != 0 && v.yoffset != (unsigned)lease_height) ||
        v.red.msb_right || v.green.msb_right || v.blue.msb_right) {
        /* Said, for a player whose only way out is a log on its card (the M1 Plus). */
        printf("OASIS_FB refused %ux%u virtual %ux%u+%u+%u bpp %u line %u mem %u red %u/%u green %u/%u blue %u/%u\n",
               v.xres, v.yres, v.xres_virtual, v.yres_virtual, v.xoffset, v.yoffset, v.bits_per_pixel, fix.line_length,
               fix.smem_len, v.red.offset, v.red.length, v.green.offset, v.green.length, v.blue.offset, v.blue.length);
        one_page_back(fd, one_page);
        close(fd);
        return 78;
    }
    unsigned char *fb = mmap(NULL, FB_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) {
        one_page_back(fd, one_page);
        close(fd);
        return 78;
    }
    lease_in_place = in_place; /* read by lease() and its guardian, a fork of this process */
    int rc = lease(fb, image, (size_t)v.yoffset * LINE_BYTES, pid, start, seconds * 1000,
                   0, fd, inputs, input_count, stall_ms, loop, context);
    lease_in_place = false;
    munmap(fb, FB_BYTES);
    one_page_back(fd, one_page);
    close(fd);
    return rc;
}
int rs2ii_display_lease_run(pid_t pid, const unsigned char *image, int touch_fd,
                          int seconds, rs2ii_preview_loop_t loop, void *context) {
    if (pid <= 1 || pid > 4194304 || !image || seconds < 1 || seconds > 40) return 64;
    return lease_on_device(pid, image, &touch_fd, touch_fd >= 0, seconds, 0, loop, context);
}
int rs2ii_display_lease_session(pid_t pid, const unsigned char *image, const int *inputs, int input_count,
                                int seconds, int stall_ms, rs2ii_preview_loop_t loop, void *context) {
    if (pid <= 1 || pid > 4194304 || !image || !inputs || input_count < 1 || input_count > INPUT_MAX ||
        seconds < 1 || seconds > 8 * 3600 || stall_ms < 1000)
        return 64;
    return lease_on_device(pid, image, inputs, input_count, seconds, stall_ms, loop, context);
}
int rs2ii_display_lease_alone(const unsigned char *image, const int *inputs, int input_count, int stall_ms,
                              rs2ii_preview_loop_t loop, void *context) {
    if (!image || !inputs || input_count < 1 || input_count > INPUT_MAX || stall_ms < 1000)
        return 64;
    return lease_on_device(0, image, inputs, input_count, 0, stall_ms, loop, context);
}
#ifndef RS2II_DISPLAY_LEASE_LIBRARY
int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--self-test")) return rs2ii_display_lease_self_test();
    if (argc != 4 || strcmp(argv[1], "--show")) {
        fprintf(stderr, "Usage: display-lease --self-test | --show STOCK_PID IMAGE.rgb565\n");
        return 64;
    }
    char *end;
    long number = strtol(argv[2], &end, 10);
    if (*end || number <= 1 || number > 4194304) return 64;
    unsigned char *image = malloc(IMAGE_BYTES);
    FILE *f = fopen(argv[3], "rb");
    if (!image || !f) return 78;
    size_t count = fread(image, 1, IMAGE_BYTES, f);
    int extra = fgetc(f); fclose(f);
    if (count != IMAGE_BYTES || extra != EOF) return 78;
    int rc = rs2ii_display_lease_run((pid_t)number, image, -1, 8, NULL, NULL);
    free(image);
    return rc;
}
#endif
