/* The M1 Plus's backlight PWM from the PC over ADB, for finding out how to turn it fully off (D210): Ingenic's
 * /dev/jz_pwm (soc_pwm.ko) as Sonix's pwmbacklight.c and the stock player drive it, its channels the module's own,
 * kept whatever process asked for them, so this can act on the one Oasis or Sonix holds.
 *
 *   jzpwm level ID N        the channel's level, 0 to its levels less one (pwm_set_level)
 *   jzpwm release ID        the channel let go of (pwm_release)
 *   jzpwm request PIN [IDLE] [LEVELS] [HZ]   asked for and configured as the stock player does: idle 0, 101, 10 kHz
 *
 * What it showed: a second request for PC00 is granted, but the configure is refused while the channel runs
 * ("Cannot configure at working"), so a player that started after another one in the same boot lost the backlight
 * (D210). Level 0 stops the channel and puts the pin out as a plain low output; level 100 of 101 still runs the PWM.
 *
 * Built for the X2000 with the Codescape toolchain (tools/m1remote.sh's flags). */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define PWM_REQUEST 0x8001500Bu
#define PWM_CONFIG 0x80185021u
#define PWM_SET_LEVEL 0xC004502Cu
#define PWM_RELEASE 0x80045016u

struct pwm_config {
    int shutdown_mode, idle_level, accuracy_priority, freq, levels, id;
};

int main(int argc, char **argv) {
    if (argc < 3) {
        fputs("usage: jzpwm level ID N | release ID | request PIN [IDLE] [LEVELS] [HZ]\n", stderr);
        return 2;
    }
    int fd = open("/dev/jz_pwm", O_RDWR);
    if (fd < 0) {
        perror("jzpwm: /dev/jz_pwm");
        return 1;
    }
    int rc = 0;
    if (!strcmp(argv[1], "level") && argc == 4) {
        struct {
            int id, level;
        } arg = {atoi(argv[2]), atoi(argv[3])};
        rc = ioctl(fd, PWM_SET_LEVEL, &arg);
        printf("level %d on channel %d: %s\n", arg.level, arg.id, rc < 0 ? "refused" : "set");
    } else if (!strcmp(argv[1], "release")) {
        int id = atoi(argv[2]);
        rc = ioctl(fd, PWM_RELEASE, (unsigned long)id); /* by value: the module reads the argument as the id */
        printf("channel %d: %s\n", id, rc < 0 ? "not released" : "released");
    } else if (!strcmp(argv[1], "request")) {
        char name[12] = {0};
        snprintf(name, sizeof(name), "%s", argv[2]);
        int id = ioctl(fd, PWM_REQUEST, name);
        if (id < 0) {
            perror("jzpwm: request");
            return 1;
        }
        struct pwm_config cfg = {1, argc > 3 ? atoi(argv[3]) : 0, 0, argc > 5 ? atoi(argv[5]) : 10000,
                                 argc > 4 ? atoi(argv[4]) : 101, id};
        rc = ioctl(fd, PWM_CONFIG, &cfg);
        printf("%s is channel %d, idle %d, %d levels, %d Hz: %s\n", name, id, cfg.idle_level, cfg.levels, cfg.freq,
               rc < 0 ? "not configured" : "configured");
    } else {
        fputs("jzpwm: unknown command\n", stderr);
        rc = -1;
    }
    close(fd);
    return rc < 0 ? 1 : 0;
}
