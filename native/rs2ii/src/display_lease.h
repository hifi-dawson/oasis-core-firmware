#ifndef RS2II_DISPLAY_LEASE_H
#define RS2II_DISPLAY_LEASE_H
#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>
#define RS2II_PREVIEW_IMAGE_BYTES (480 * 800 * 2)
typedef struct {
    volatile int locked;
    volatile unsigned sequence, displayed_sequence;
    volatile unsigned heartbeat; /* bumped by a session UI that is still running */
    /* Frames that reached the screen, bumped by the guardian at each flip the driver took and each frame drawn in
     * place: a frame displayed is not yet one shown while the driver refuses its flip (D74, D211). */
    volatile unsigned panned;
    /* The UI's end of the heartbeat's pipe, -1 for none: a byte down it for each frame posted wakes the guardian,
     * which otherwise sleeps (D234). */
    volatile int doorbell;
    unsigned char pixels[RS2II_PREVIEW_IMAGE_BYTES];
} rs2ii_preview_surface_t;
/* The UI only writes this RAM surface. The guardian alone writes fb0. A
 * dropped frame can be retried; a dead writer never blocks restoration. */
bool rs2ii_preview_present(rs2ii_preview_surface_t *surface, const unsigned char *pixels);
/* guard_pipe becomes hung up when the guardian exits; the UI must then stop.
 * Returning normally ends the lease early. Negative return marks an error. */
typedef int (*rs2ii_preview_loop_t)(rs2ii_preview_surface_t *, int guard_pipe, void *context);
int rs2ii_display_lease_run(pid_t stock_pid, const unsigned char *image, int touch_fd,
                          int seconds, rs2ii_preview_loop_t loop, void *context);
/* A dev session: inputs[0] is the touchscreen, the rest are key devices, all
 * grabbed for the lease. The UI must bump surface->heartbeat at least every
 * stall_ms or it is killed and the stock player restored. */
int rs2ii_display_lease_session(pid_t stock_pid, const unsigned char *image, const int *inputs,
                                int input_count, int seconds, int stall_ms, rs2ii_preview_loop_t loop,
                                void *context);
/* The same with no stock player running (D70): nothing is paused or handed
 * back, the lease has no time limit, and it lasts until the UI ends. The UI
 * must still bump the heartbeat, or it is killed. */
int rs2ii_display_lease_alone(const unsigned char *image, const int *inputs, int input_count, int stall_ms,
                              rs2ii_preview_loop_t loop, void *context);
/* During a lease: a value the guardian puts back before the stock player
 * resumes, on every exit including a crash of the UI. Add them before
 * changing anything. A sysfs attribute, or an ALSA control (via amixer). */
bool rs2ii_lease_restore_file(const char *path, const char *value);
bool rs2ii_lease_restore_mixer(const char *control, int value);
/* SIGTERM, SIGINT or SIGHUP reached the UI during a lease: it should end. */
bool rs2ii_display_lease_interrupted(void);
int rs2ii_display_lease_self_test(void);
/* The screen before any lease: 480x800, 480x720 on the R3 Pro II (D171), 360x640 on the AP80 Pro Max (D175), and the
 * framebuffer's line in pixels and the first column the glass shows (480 and 0 where they are the screen's). A
 * framebuffer of any other size is refused, as before. And its bits per pixel: 16, or 32 on the M1 Plus's 320x480
 * (D200), where the RGB565 image is widened to XRGB8888 as it is copied. */
void rs2ii_display_lease_set_geometry(int width, int height, int fb_width, int fb_x, int fb_bpp);
/* The backlight's folder, with its slash, whose brightness the lease saves and puts back: backlight_pwm0's until set
 * (D276). */
void rs2ii_display_lease_set_backlight(const char *dir);
/* A 32-bit framebuffer that carries RGB565 in each pixel's low half (the F28's, D276) rather than XRGB8888: each pixel
 * copied into it as it is, not widened. Off until set. */
void rs2ii_display_lease_set_565_in_32(bool on);
/* The framebuffer's mode set again as it stands, which starts a stopped smart-LCD controller sending frames (D264). */
bool rs2ii_display_restart_lcd(void);
#endif
