/* A made-up USB DAC for the tests of the volume over USB-C (D483): its card in /sys/class/sound, which is a tmpfs in a
 * mount namespace of the test's own, and its mixer, an ALSA control plugin, so that Sonix's usbaudio.c finds, reads and
 * writes it through alsa-lib as it does a real one. Link with -Wl,--wrap=snd_ctl_open. */
#ifndef USB_DAC_FAKE_H
#define USB_DAC_FAKE_H
#include <alsa/asoundlib.h>
#include <alsa/control_external.h>
#include <math.h>
#include <sched.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    const char *name;
    bool control;            /* it has a volume control */
    bool scale;              /* and says what its steps are in dB */
    bool stuck;              /* it takes what is written and stays at its top */
    long top;                /* 0 to this */
    long min_db100, max_db100;
} FakeDac;

static const FakeDac *fake_dac;     /* the one plugged in */
static volatile long fake_dac_at;   /* where its control is */
static volatile long fake_dac_most;  /* the highest it has been put to since this was last set */
static double (*fake_dac_samples_at_write)(void) __attribute__((unused)); /* asked as the control is written, and ... */
static double fake_dac_samples_were __attribute__((unused));              /* ... what it said */

static double fake_dac_db(void) { /* what the DAC does to all it plays, said in its scale or not */
    const FakeDac *d = fake_dac;
    if (!d || !d->control || d->stuck)
        return 0;
    return (d->min_db100 + (double)(d->max_db100 - d->min_db100) * (double)fake_dac_at / (double)d->top) / 100.0;
}

/* --- Its mixer ----------------------------------------------------------------------------------------------------- */

static int fd_count(snd_ctl_ext_t *e) { (void)e; return fake_dac && fake_dac->control ? 1 : 0; }
static int fd_list(snd_ctl_ext_t *e, unsigned int at, snd_ctl_elem_id_t *id) {
    (void)e, (void)at;
    snd_ctl_elem_id_set_interface(id, SND_CTL_ELEM_IFACE_MIXER);
    snd_ctl_elem_id_set_name(id, "PCM Playback Volume");
    return 0;
}
static snd_ctl_ext_key_t fd_find(snd_ctl_ext_t *e, const snd_ctl_elem_id_t *id) {
    (void)e;
    return fake_dac && fake_dac->control && !strcmp(snd_ctl_elem_id_get_name(id), "PCM Playback Volume") ? 0 : SND_CTL_EXT_KEY_NOT_FOUND;
}
static int fd_attribute(snd_ctl_ext_t *e, snd_ctl_ext_key_t key, int *type, unsigned int *access, unsigned int *count) {
    (void)e, (void)key;
    *type = SND_CTL_ELEM_TYPE_INTEGER;
    *access = SND_CTL_EXT_ACCESS_READWRITE | (fake_dac->scale ? SND_CTL_EXT_ACCESS_TLV_READ : 0);
    *count = 2;
    return 0;
}
static int fd_range(snd_ctl_ext_t *e, snd_ctl_ext_key_t key, long *min, long *max, long *step) {
    (void)e, (void)key;
    *min = 0, *max = fake_dac->top, *step = 1;
    return 0;
}
static int fd_read(snd_ctl_ext_t *e, snd_ctl_ext_key_t key, long *value) {
    (void)e, (void)key;
    value[0] = value[1] = fake_dac->stuck ? fake_dac->top : fake_dac_at;
    return 0;
}
static int fd_write(snd_ctl_ext_t *e, snd_ctl_ext_key_t key, long *value) {
    (void)e, (void)key;
    if (fake_dac_samples_at_write)
        fake_dac_samples_were = fake_dac_samples_at_write();
    fake_dac_at = value[0];
    if (value[0] > fake_dac_most)
        fake_dac_most = value[0];
    return 1;
}
static void fd_close(snd_ctl_ext_t *e) { free(e); }
static const snd_ctl_ext_callback_t FAKE_DAC_MIXER = {.close = fd_close, .elem_count = fd_count, .elem_list = fd_list, .find_elem = fd_find,
                                                      .get_attribute = fd_attribute, .get_integer_info = fd_range,
                                                      .read_integer = fd_read, .write_integer = fd_write};

/* The player's own card has no mixer here; the DAC is card 1. */
int __wrap_snd_ctl_open(snd_ctl_t **c, const char *name, int mode) {
    static unsigned int tlv[4];
    if (strcmp(name, "hw:1") || !fake_dac)
        return -ENOENT;
    snd_ctl_ext_t *e = calloc(1, sizeof(*e));
    e->version = SND_CTL_EXT_VERSION;
    e->card_idx = 1;
    snprintf(e->name, sizeof(e->name), "made-up DAC");
    e->poll_fd = -1;
    e->callback = &FAKE_DAC_MIXER;
    tlv[0] = SND_CTL_TLVT_DB_MINMAX, tlv[1] = 8;
    tlv[2] = (unsigned int)fake_dac->min_db100, tlv[3] = (unsigned int)fake_dac->max_db100;
    e->tlv.p = tlv;
    int err = snd_ctl_ext_create(e, name, mode);
    if (err >= 0)
        *c = e->handle;
    return err;
}

/* --- Its card ------------------------------------------------------------------------------------------------------ */

static void fd_or_die(int err, const char *what) {
    if (err) {
        perror(what);
        _exit(2);
    }
}
static void fake_dac_world(void) { /* before any thread: a /sys/class that is only this test's */
    fd_or_die(unshare(CLONE_NEWNS), "unshare (this test needs root)");
    fd_or_die(mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL), "mount private");
    fd_or_die(mount("tmpfs", "/sys/class", "tmpfs", 0, NULL), "mount /sys/class");
    fd_or_die(mkdir("/sys/class/sound", 0755), "mkdir");
    fd_or_die(mkdir("/sys/class/usb1", 0755), "mkdir");
}
static void fake_dac_plug(const FakeDac *d) { /* its control at the top of its range, as a DAC fresh off the bus */
    fake_dac = d;
    fake_dac_at = d->top;
    fd_or_die(mkdir("/sys/class/sound/card1", 0755), "mkdir card1");
    fd_or_die(symlink("/sys/class/usb1", "/sys/class/sound/card1/device"), "symlink");
}
static void __attribute__((unused)) fake_dac_again(void) { fake_dac_at = fake_dac->top; } /* out and in again under the same number, unseen */
static void fake_dac_pull(void) {
    fd_or_die(unlink("/sys/class/sound/card1/device"), "unlink");
    fd_or_die(rmdir("/sys/class/sound/card1"), "rmdir");
    fake_dac = NULL;
}
#endif
