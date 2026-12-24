#ifndef OASIS_SESSION_H
#define OASIS_SESSION_H
#include <linux/input.h>
#include <stdbool.h>
#include <sys/types.h>
/* A dev session on the card's library (Sonix build). `splash` is the first
 * frame shown while the library opens. Returns the lease's result. */
int oasis_session_run(pid_t stock_pid, int touch_fd, struct input_absinfo *x, struct input_absinfo *y,
                      const unsigned char *splash);
/* The session ended because the card came or went (D72): start over. */
extern bool oasis_restart;
/* The session ended to switch the player off (D76). With the lease over, begin;
 * then, in the same program started again, so that nothing of the card is open,
 * the rest, which does not return. */
extern bool oasis_power_off_wanted;
void oasis_power_off_begin(void);
void oasis_power_off(void);
/* Recovery next, which installs the firmware on the card (D109). */
extern bool oasis_firmware_wanted;
void oasis_firmware_restart(void);
/* All settings back to how they came, after the session (D115). */
extern bool oasis_reset_wanted;
void oasis_reset_settings(void);
void oasis_charge_screen(bool ask); /* D83 */
void oasis_charger_tick(void); /* D464: the charging screen's loop calls it (Makefile.sonix) */
/* The battery's level, 0 to 100, or -1 when there is none: the gauge's, or on a row with battery_from_voltage the
 * level worked out from the voltage (D365). */
int oasis_battery_level(void);
/* The frame the UI last drew, for the lease to show. */
const unsigned char *oasis_pixels(void);
void lib_sonix_close(void);
#endif
