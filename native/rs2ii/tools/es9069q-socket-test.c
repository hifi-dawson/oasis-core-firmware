/* The M1 Plus's two sockets (D388) and its digital output (D494): Sonix's own es9069q.c against a made-up driver that does what Shanling's
 * codec_es9069q.ko does with each command, read from its code (V2.1, sha256 27eadad9...). On 2026-12-14 the 4.4 mm
 * socket had no sound: es9069q.c sent 0x06 for it, which is the digital output and powers the converter down, where
 * 0x1C is the socket. The digital output is that same 0x06, now sent when it is asked for: the FPGA then sends the sound
 * out of the 3.5 mm socket as S/PDIF, and the converter is off. Built and run by tools/asan-check.sh:
 *
 *   gcc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I $SONIX tools/es9069q-socket-test.c \
 *       $SONIX/src/system/audio/es9069q.c -lpthread -Wl,--wrap=open,--wrap=ioctl,--wrap=fopen,--wrap=opendir \
 *       -o es9069q-socket-test
 *   ./es9069q-socket-test
 *
 * Each case runs in a child of its own, as es9069q.c keeps what it has sent; the driver's state can be carried into one,
 * as the module stays when Oasis starts again. */
#include "src/system/audio/es9069q.h"
#include "src/system/device/sysinfo.h"
#include <assert.h>
#include <dirent.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/* --- The made-up driver ------------------------------------------------------------------------------------------- */

static struct {
    int power, digital, headset, muted, volume, gain, filter; /* what the module keeps */
    int supply, pdn, bal_en, po_on, bal_on;                   /* its pins: the DAC's supply and power-down, the 4.4 mm
                                                               * amplifier, and each output let through */
    int fpga, inits;                                          /* the bitstream in; the DAC's registers written, times */
    int dac_volume, dac_gain, dac_filter;                     /* what the DAC itself has: lost with its supply */
    int fpga_power, fpga_digital;                             /* the FPGA's supply; what it was told since its bitstream
                                                               * went in: 1 the digital output, 0 the converter, -1 nothing */
    int coax_pin;                                             /* PC08, the 3.5 mm socket's switch to the FPGA */
    int silent;                                               /* neither chip acknowledges, as after some sleeps (D361) */
} drv;
static void dac_pwr(int how) {
    if (how == 1) {
        drv.po_on = drv.bal_on = 0;
        drv.supply = drv.pdn = drv.fpga_power = 1;
    } else if (how == 2 && drv.digital) { /* the digital output: the converter is put out */
        drv.supply = drv.pdn = drv.bal_en = 0;
        drv.dac_volume = drv.dac_gain = drv.dac_filter = -1;
        if (drv.fpga)
            drv.fpga_digital = 1;
    } else if (how == 2) {
        drv.pdn = 1;
        if (drv.fpga)
            drv.fpga_digital = 0;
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
        drv.po_on = drv.bal_on = drv.bal_en = drv.pdn = drv.supply = drv.fpga = drv.fpga_power = drv.silent = 0;
        drv.fpga_digital = -1;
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
    /* The module keeps each value, and leaves the converter alone while it is off (es9069q_i2c_write). */
    case 0x00:
        drv.volume = v;
        if (drv.supply)
            drv.dac_volume = v;
        break;
    case 0x06:
        drv.digital = drv.coax_pin = v;
        if (drv.power) {
            dac_pwr(1);
            dac_pwr(2);
            if (!drv.digital && !drv.muted)
                mute(0);
        }
        break;
    case 0x0D:
        drv.gain = v;
        if (drv.supply)
            drv.dac_gain = v;
        break;
    case 0x19:
        drv.filter = v;
        if (drv.supply)
            drv.dac_filter = v;
        break;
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

static int dac_fd = -1, fpga_fd = -1, bus_fd = -1, ups; /* ups: the FPGA loaded, times */
static char devices[64]; /* the drivers' devices in sysfs, made up: 1-0048, named es9069q */
int __real_open(const char *path, int flags, ...);
int __real_ioctl(int fd, unsigned long request, ...);
FILE *__real_fopen(const char *path, const char *mode);
DIR *__real_opendir(const char *path);
int __wrap_open(const char *path, int flags, ...) {
    if (!strcmp(path, "/dev/i2c-1"))
        return bus_fd = __real_open("/dev/null", O_RDWR);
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
    if (fd == bus_fd && request == I2C_SLAVE_FORCE) {
        /* The next read is one byte from this chip: from /dev/zero where it acknowledges its address, and nothing, from
         * /dev/null, where it does not. The converter does not without its supply. */
        long chip = (long)arg;
        bool there = !drv.silent && (chip == 0x48 ? drv.supply && drv.pdn : chip == 0x0f && drv.fpga_power && drv.fpga);
        int from = __real_open(there ? "/dev/zero" : "/dev/null", O_RDWR);
        assert(from >= 0 && dup2(from, fd) == fd && !close(from));
        return 0;
    }
    if (fd == fpga_fd && request == 1) { /* loaded afresh: it has been told nothing yet */
        ups++;
        drv.fpga_digital = -1;
        return drv.fpga = 1;
    }
    assert(fd == dac_fd && (request & 0xffffff00u) == 0xC0044D00u);
    driver(request & 0xff, *(int *)arg);
    return 0;
}
FILE *__wrap_fopen(const char *path, const char *mode) {
    static const char sys[] = "/sys/bus/i2c/devices/";
    char at[sizeof(devices) + 64];
    if (!strncmp(path, sys, sizeof(sys) - 1)) {
        snprintf(at, sizeof(at), "%s/%.60s", devices, path + sizeof(sys) - 1);
        return __real_fopen(at, mode);
    }
    return __real_fopen(strcmp(path, "/usr/data/shanlingmcu") ? path : "/etc/passwd", mode); /* any text */
}
DIR *__wrap_opendir(const char *path) { return __real_opendir(strcmp(path, "/sys/bus/i2c/devices") ? path : devices); }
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
/* The board silent on its bus after a sleep (D361) is powered up again at the next play; one that answers is not. */
static void silent_board(void) {
    start_44();
    int before = ups;
    assert(es9069q_board_answers() == 1 && !es9069q_revive_if_silent() && ups == before);
    drv.silent = 1;
    assert(es9069q_board_answers() == 0 && es9069q_revive_if_silent() && ups == before + 1);
    assert(es9069q_board_answers() == 1 && sounds_44() && as_asked());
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

#ifdef ES9069Q_HAS_DIGITAL_OUT
/* --- The digital output (D494) --- */

/* The sound out of the 3.5 mm socket as S/PDIF: the FPGA told so since its bitstream went in, and the converter off, so
 * neither socket has any sound of its own. */
static bool coax(void) {
    return drv.power && drv.fpga_power && drv.fpga && drv.fpga_digital == 1 && drv.coax_pin && !drv.supply && !drv.pdn &&
           !drv.bal_en;
}
/* On and off again with a plug in each socket: the sound back where it was, as it was asked for. */
static void digital_35(void) {
    start_35();
    es9069q_set_digital(true);
    assert(coax());
    es9069q_set_digital(false);
    assert(!drv.coax_pin && sounds_35() && as_asked());
}
static void digital_44(void) {
    start_44();
    es9069q_set_digital(true);
    assert(coax());
    es9069q_set_digital(false);
    assert(!drv.coax_pin && sounds_44() && as_asked());
}
/* The plug moved while it is on, either way: it stays on, and the sound comes back at the socket the plug is in. */
static void digital_moved(void) {
    start_35();
    es9069q_set_digital(true);
    es9069q_set_balanced(true);
    assert(coax());
    es9069q_set_digital(false);
    assert(sounds_44() && as_asked());
    es9069q_set_digital(true);
    es9069q_set_balanced(false);
    assert(coax());
    es9069q_set_digital(false);
    assert(sounds_35() && as_asked());
}
/* What is asked for while it is on is there when it goes off. */
static void digital_kept(void) {
    es9069q_set_filter(5);
    es9069q_set_gain(false);
    es9069q_set_volume(10);
    es9069q_set_balanced(false);
    es9069q_set_mute(false);
    es9069q_set_digital(true);
    asked();
    assert(coax());
    es9069q_set_digital(false);
    assert(sounds_35() && as_asked());
}
/* Muted, as between tracks: on and off again lets nothing through until the unmute. */
static void digital_muted(void) {
    start_44();
    es9069q_set_mute(true);
    es9069q_set_digital(true);
    es9069q_set_digital(false);
    assert(converter_on() && !drv.po_on && !drv.bal_on);
    es9069q_set_digital(true);
    es9069q_set_mute(false);
    assert(coax());
    es9069q_set_digital(false);
    assert(sounds_44() && as_asked());
}
/* The board powered down and up again while it is on; and turned off while the board is down. */
static void digital_powered_again(void) {
    start_44();
    es9069q_set_digital(true);
    es9069q_power_down();
    assert(!coax() && es9069q_power_up() && coax());
    es9069q_power_down();
    int before = ups;
    es9069q_set_digital(false);
    assert(ups == before); /* noted, as the module notes it: the board is not powered up for it */
    assert(es9069q_power_up());
    assert(sounds_44() && as_asked());
}
/* The converter does not answer while it is on, having no supply: the board is not taken for silent (D361), which would
 * power it down and up again before every track. One that is silent still is. */
static void digital_silent_board(void) {
    start_35();
    es9069q_set_digital(true);
    int before = ups;
    assert(es9069q_board_answers() == 1 && !es9069q_revive_if_silent() && ups == before);
    drv.silent = 1;
    assert(es9069q_board_answers() == 0 && es9069q_revive_if_silent() && ups == before + 1);
    assert(es9069q_board_answers() == 1 && coax());
    es9069q_set_digital(false);
    assert(es9069q_board_answers() == 1 && sounds_35() && as_asked());
}
/* The same said again changes nothing: the board is not worked over under a track. */
static void digital_said_again(void) {
    start_35();
    int inits = drv.inits;
    es9069q_set_digital(false);
    assert(drv.inits == inits && sounds_35());
    es9069q_set_digital(true);
    drv.fpga_digital = 7; /* any write to the module would tell the FPGA again */
    es9069q_set_digital(true);
    assert(drv.fpga_digital == 7);
}
/* A start with it left on: said before the board is powered, as the stock player says it, so the converter is never
 * brought up at all. */
static void digital_start(void) {
    es9069q_set_digital(true);
    assert(!ups && !drv.power);
    asked();
    es9069q_set_balanced(false);
    es9069q_set_mute(false);
    assert(coax() && !drv.inits);
    es9069q_set_digital(false);
    assert(sounds_35() && as_asked());
}
/* Oasis started again in the same start of the player, the module still powered: with it left on, and with it off in
 * Oasis though the module holds it. Loading the FPGA again has made it forget what it was told. */
static void digital_restart(void) {
    drv.power = drv.digital = drv.coax_pin = drv.fpga = drv.fpga_power = drv.fpga_digital = 1;
    drv.muted = 0;
    es9069q_set_digital(true);
    asked();
    es9069q_set_balanced(true);
    es9069q_set_mute(false);
    assert(coax());
    es9069q_set_digital(false);
    assert(sounds_44() && as_asked());
}
static void digital_restart_off(void) {
    drv.power = drv.digital = drv.coax_pin = drv.fpga = drv.fpga_power = drv.fpga_digital = 1;
    es9069q_set_digital(false);
    start_35();
    assert(!drv.coax_pin);
}
/* And the other way: the module powered with it off, and Oasis started with it on. */
static void digital_restart_on(void) {
    drv.power = drv.supply = drv.pdn = drv.fpga = drv.fpga_power = 1;
    es9069q_set_digital(true);
    asked();
    es9069q_set_mute(false);
    assert(coax());
}
#endif

static int run(const char *name, void (*body)(void)) {
    fflush(NULL);
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        drv.muted = 1; /* as the module loads */
        drv.dac_volume = drv.dac_gain = drv.dac_filter = drv.fpga_digital = -1;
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
    char at[sizeof(devices) + 32];
    snprintf(devices, sizeof(devices), "/tmp/es9069q-XXXXXX");
    assert(mkdtemp(devices));
    snprintf(at, sizeof(at), "%s/1-0048", devices);
    assert(!mkdir(at, 0700));
    snprintf(at, sizeof(at), "%s/1-0048/name", devices);
    FILE *f = __real_fopen(at, "w");
    assert(f && fputs("es9069q\n", f) >= 0 && !fclose(f));
    bad += run("start_35", start_35);
    bad += run("start_44", start_44);
    bad += run("moved", moved);
    bad += run("moved_muted", moved_muted);
    bad += run("powered_again", powered_again);
    bad += run("silent_board", silent_board);
    bad += run("said_again", said_again);
    bad += run("after_old_build", after_old_build);
    bad += run("after_old_build_35", after_old_build_35);
#ifdef ES9069Q_HAS_DIGITAL_OUT
    bad += run("digital_35", digital_35);
    bad += run("digital_44", digital_44);
    bad += run("digital_moved", digital_moved);
    bad += run("digital_kept", digital_kept);
    bad += run("digital_muted", digital_muted);
    bad += run("digital_powered_again", digital_powered_again);
    bad += run("digital_silent_board", digital_silent_board);
    bad += run("digital_said_again", digital_said_again);
    bad += run("digital_start", digital_start);
    bad += run("digital_restart", digital_restart);
    bad += run("digital_restart_off", digital_restart_off);
    bad += run("digital_restart_on", digital_restart_on);
#else
    puts("the digital output's cases: skipped, this Sonix has none (D494)");
#endif
    remove(at);
    *strrchr(at, '/') = 0;
    remove(at);
    remove(devices);
    if (bad)
        return 1;
    puts("OASIS_ES9069Q_SOCKET_TEST_OK");
    return 0;
}
