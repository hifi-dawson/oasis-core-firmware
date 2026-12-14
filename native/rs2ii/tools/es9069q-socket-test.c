/* The M1 Plus's two sockets (D388): Sonix's own es9069q.c against a made-up driver that does what Shanling's
 * codec_es9069q.ko does with each command, read from its code (V2.1, sha256 27eadad9...). On 2026-12-14 the 4.4 mm
 * socket had no sound: es9069q.c sent 0x06 for it, which is the digital output and powers the converter down, where
 * 0x1C is the socket. Built and run by tools/asan-check.sh:
 *
 *   gcc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I $SONIX tools/es9069q-socket-test.c \
 *       $SONIX/src/system/audio/es9069q.c -lpthread -Wl,--wrap=open -Wl,--wrap=ioctl -Wl,--wrap=fopen -o es9069q-socket-test
 *   ./es9069q-socket-test
 *
 * Each case runs in a child of its own, as es9069q.c keeps what it has sent; the driver's state can be carried into one,
 * as the module stays when Oasis starts again. */
#include "src/system/audio/es9069q.h"
#include "src/system/device/sysinfo.h"
#include <assert.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* --- The made-up driver ------------------------------------------------------------------------------------------- */

static struct {
    int power, digital, headset, muted, volume, gain, filter; /* what the module keeps */
    int supply, pdn, bal_en, po_on, bal_on;                   /* its pins: the DAC's supply and power-down, the 4.4 mm
                                                               * amplifier, and each output let through */
    int fpga, inits;                                          /* the bitstream in; the DAC's registers written, times */
    int dac_volume, dac_gain, dac_filter;                     /* what the DAC itself has: lost with its supply */
} drv;
static void dac_pwr(int how) {
    if (how == 1) {
        drv.po_on = drv.bal_on = 0;
        drv.supply = drv.pdn = 1;
    } else if (how == 2 && drv.digital) { /* the digital output: the converter is put out */
        drv.supply = drv.pdn = drv.bal_en = 0;
        drv.dac_volume = drv.dac_gain = drv.dac_filter = -1;
    } else if (how == 2) {
        drv.pdn = 1;
        if (drv.supply && drv.fpga) {
            drv.inits++;
            drv.dac_volume = drv.volume, drv.dac_gain = drv.gain, drv.dac_filter = drv.filter;
        }
        drv.bal_en = drv.headset;
        if (!drv.muted) {
            drv.po_on = 1;
            drv.bal_on = drv.bal_on || drv.headset;
        }
    } else {
        drv.po_on = drv.bal_on = drv.bal_en = drv.pdn = drv.supply = drv.fpga = 0;
        drv.dac_volume = drv.dac_gain = drv.dac_filter = -1;
    }
}
static void mute(int on) {
    drv.muted = on;
    drv.po_on = !on;
    drv.bal_on = on ? 0 : drv.bal_on || drv.headset;
}
static void driver(unsigned nr, int v) {
    switch (nr) {
    case 0x00: drv.volume = drv.dac_volume = v; break;
    case 0x06:
        drv.digital = v;
        if (drv.power) {
            dac_pwr(1);
            dac_pwr(2);
            if (!drv.digital && !drv.muted)
                mute(0);
        }
        break;
    case 0x0D: drv.gain = drv.dac_gain = v; break;
    case 0x19: drv.filter = drv.dac_filter = v; break;
    case 0x1A:
        if (v == 1 && !drv.power)
            dac_pwr(1);
        else if (v == 2 && !drv.power) {
            drv.power = 1;
            dac_pwr(2);
        } else if (v == 100 && drv.power) {
            drv.po_on = drv.bal_on = 0;
            dac_pwr(2);
        } else if (v == 0 && drv.power) {
            dac_pwr(0);
            drv.power = 0;
        }
        break;
    case 0x1C: drv.headset = v; break; /* kept, and nothing more until the next power 2 */
    case 0x1F: mute(v); break;
    default: assert(!"a command this test does not know");
    }
}

static int dac_fd = -1, fpga_fd = -1;
int __real_open(const char *path, int flags, ...);
int __real_ioctl(int fd, unsigned long request, ...);
FILE *__real_fopen(const char *path, const char *mode);
int __wrap_open(const char *path, int flags, ...) {
    if (!strcmp(path, "/dev/shanling_dac"))
        return dac_fd = __real_open("/dev/null", O_RDWR);
    if (!strcmp(path, "/dev/shanling_fpga"))
        return fpga_fd = __real_open("/dev/null", O_WRONLY);
    return __real_open(path, flags);
}
int __wrap_ioctl(int fd, unsigned long request, ...) {
    va_list ap;
    va_start(ap, request);
    void *arg = va_arg(ap, void *);
    va_end(ap);
    if (fd == fpga_fd && request == 1)
        return drv.fpga = 1;
    assert(fd == dac_fd && (request & 0xffffff00u) == 0xC0044D00u);
    driver(request & 0xff, *(int *)arg);
    return 0;
}
FILE *__wrap_fopen(const char *path, const char *mode) {
    return __real_fopen(strcmp(path, "/usr/data/shanlingmcu") ? path : "/etc/passwd", mode); /* any text */
}
static sysinfo_model_t model = {.name = "Shanling M1 Plus", .es9069q = true};
const sysinfo_model_t *sysinfo_model(void) { return &model; }

/* --- The cases ---------------------------------------------------------------------------------------------------- */

static bool converter_on(void) { return drv.power && drv.supply && drv.pdn && drv.fpga && drv.inits && !drv.digital; }
static bool sounds_35(void) { return converter_on() && drv.po_on && !drv.bal_en && !drv.bal_on; }
static bool sounds_44(void) { return converter_on() && drv.bal_en && drv.bal_on; }
static bool as_asked(void) {
    return drv.dac_volume == (40 << 8 | 40) && drv.dac_gain == 1 && drv.dac_filter == 2;
}
static void asked(void) {
    es9069q_set_filter(2);
    es9069q_set_gain(true);
    es9069q_set_volume(40);
}

/* A start with a plug in the 3.5 mm socket, as it has always worked. */
static void start_35(void) {
    asked();
    es9069q_set_balanced(false);
    es9069q_set_mute(false);
    assert(sounds_35() && as_asked());
}
/* A start with one in the 4.4 mm socket. */
static void start_44(void) {
    asked();
    es9069q_set_balanced(true);
    es9069q_set_mute(false);
    assert(sounds_44() && as_asked());
}
/* The plug moved from one socket to the other and back, with what was asked for kept. */
static void moved(void) {
    start_35();
    es9069q_set_balanced(true);
    assert(sounds_44() && as_asked());
    es9069q_set_balanced(false);
    assert(sounds_35() && as_asked());
}
/* Moved while muted: not let through until the unmute. */
static void moved_muted(void) {
    start_35();
    es9069q_set_mute(true);
    es9069q_set_balanced(true);
    assert(converter_on() && !drv.po_on && !drv.bal_on);
    es9069q_set_mute(false);
    assert(sounds_44() && as_asked());
}
/* The board powered down and up again (D361), the plug still in the 4.4 mm socket. */
static void powered_again(void) {
    start_44();
    es9069q_power_down();
    assert(!drv.supply && !drv.bal_en);
    assert(es9069q_power_up());
    assert(sounds_44() && as_asked());
}
/* The same socket said again changes nothing: the converter is not started again under a track. */
static void said_again(void) {
    start_44();
    int inits = drv.inits;
    es9069q_set_balanced(true);
    assert(drv.inits == inits && sounds_44());
}
/* Oasis started again in the same start of the player, as an update does, after a build that had sent the digital
 * output for the 4.4 mm socket: the module still holds it. */
static void after_old_build(void) {
    drv.power = drv.digital = 1;
    start_44();
}
static void after_old_build_35(void) {
    drv.power = drv.digital = drv.headset = 1;
    start_35();
}

static int run(const char *name, void (*body)(void)) {
    fflush(NULL);
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        drv.muted = 1; /* as the module loads */
        drv.dac_volume = drv.dac_gain = drv.dac_filter = -1;
        body();
        fflush(NULL);
        _exit(0);
    }
    int status;
    assert(waitpid(pid, &status, 0) == pid);
    bool ok = WIFEXITED(status) && !WEXITSTATUS(status);
    printf("%s: %s\n", name, ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}
int main(void) {
    int bad = 0;
    bad += run("start_35", start_35);
    bad += run("start_44", start_44);
    bad += run("moved", moved);
    bad += run("moved_muted", moved_muted);
    bad += run("powered_again", powered_again);
    bad += run("said_again", said_again);
    bad += run("after_old_build", after_old_build);
    bad += run("after_old_build_35", after_old_build_35);
    if (bad)
        return 1;
    puts("OASIS_ES9069Q_SOCKET_TEST_OK");
    return 0;
}
