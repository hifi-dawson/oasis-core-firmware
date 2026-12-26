/* Receiving from a phone (D375, D376): Sonix's own bluetooth.c, its worker and all, on a made-up bluez. What a phone
 * finds here depends on the order things happen in, which the interface's stand-in cannot show: the search that held
 * the worker, bluealsa started again with the sink, its endpoints registered after its name, and only then "ready".
 * Built and run by tools/asan-check.sh:
 *
 *   gcc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I $SONIX tools/bt-receiver-test.c \
 *       $SONIX/src/system/bluetooth/bluetooth.c -lpthread -Wl,--wrap=execv,--wrap=kill,--wrap=ioctl,--wrap=fopen \
 *       -Wl,--wrap=mknod,--wrap=mkdir,--wrap=unlink,--wrap=socket,--wrap=bind -o bt-receiver-test
 *   ./bt-receiver-test /tmp/bt-receiver
 *
 * The daemons bluetooth.c starts are real processes, copies of this program under the daemons' names in the test's
 * directory, so it finds, reads and stops them through /proc as on a player. Only those are ever sent a signal.
 * btstack.h is answered here: every call that is a question over D-Bus must come from the worker, whose connection
 * holds one at a time. */
#define _GNU_SOURCE 1
#include "src/system/bluetooth/bluetooth.h"
#include "src/system/bluetooth/btstack.h"
#include "src/system/bluetooth/airpods.h"
#include "src/system/bluetooth/btlog.h"
#include "src/system/bluetooth/btreceiver.h"
#include "src/system/bluetooth/btvolume.h"
#include "src/system/audio/audio.h"
#include "src/system/core/config.h"
#include "src/system/core/logging.h"
#include "src/system/core/utils.h"
#include "src/system/device/power.h"
#include "src/system/device/sysinfo.h"
#include "src/system/device/sysserver.h"
#include "src/system/remote/sonixlink_bt.h"
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define PHONE "AA:AA:AA:00:00:01"
#define LAPTOP "AA:AA:AA:00:00:02"
#define HEADPHONES "BB:BB:BB:00:00:01"
static const char *const DAEMONS[] = {"bluealsa", "bluetoothd", "dbus-daemon", "brcm_patchram_plus"};
static char root[200];
static pid_t daemon_pid(const char *name, bool *sink);

static long now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static void rest(int ms) { usleep((useconds_t)ms * 1000); }
#define UNTIL(what, ms)                                                                                             \
    do {                                                                                                            \
        long end_ = now() + (ms);                                                                                   \
        while (!(what) && now() < end_)                                                                             \
            rest(10);                                                                                               \
        if (!(what)) {                                                                                              \
            printf("bt-receiver-test: line %d: not within %d ms: %s\n", __LINE__, (int)(ms), #what);                \
            exit(1);                                                                                                \
        }                                                                                                           \
    } while (0)

/* --- The player's system, kept off this computer's --------------------------------------------------------------- */

int __real_execv(const char *path, char *const argv[]);
int __real_kill(pid_t pid, int sig);
FILE *__real_fopen(const char *path, const char *mode);
static const char *leaf(const char *path) {
    const char *at = strrchr(path, '/');
    return at ? at + 1 : path;
}
int __wrap_execv(const char *path, char *const argv[]) {
    for (size_t i = 0; i < sizeof(DAEMONS) / sizeof(DAEMONS[0]); i++)
        if (!strcmp(leaf(path), DAEMONS[i])) {
            char stand_in[300];
            snprintf(stand_in, sizeof(stand_in), "%s/%s", root, DAEMONS[i]);
            return __real_execv(stand_in, argv);
        }
    _exit(0); /* modprobe, dbus-uuidgen */
}
static bool ours(pid_t pid) {
    char link[64], exe[400] = "";
    snprintf(link, sizeof(link), "/proc/%d/exe", (int)pid);
    ssize_t n = readlink(link, exe, sizeof(exe) - 1);
    return n > 0 && !strncmp(exe, root, strlen(root));
}
static void stream_cut(void);
int __wrap_kill(pid_t pid, int sig) {
    if (!ours(pid))
        return 0;
    bool sink = false;
    if (daemon_pid("bluealsa", &sink) == pid && sink)
        stream_cut();
    return __real_kill(pid, sig);
}
int __wrap_ioctl(int fd, unsigned long request, ...) { /* hci0 up and down */
    (void)fd;
    (void)request;
    return 0;
}
FILE *__wrap_fopen(const char *path, const char *mode) { return mode[0] == 'r' ? __real_fopen(path, mode) : NULL; }
int __wrap_mknod(const char *path, mode_t mode, dev_t dev) {
    (void)path;
    (void)mode;
    (void)dev;
    errno = EPERM;
    return -1;
}
int __wrap_mkdir(const char *path, mode_t mode) {
    (void)path;
    (void)mode;
    return 0;
}
int __wrap_unlink(const char *path) {
    (void)path;
    return 0;
}

/* The stand-in daemon of this name that is running, 0 with none; `sink` whether it was given the A2DP sink. */
static pid_t daemon_pid(const char *name, bool *sink) {
    pid_t found = 0;
    DIR *proc = opendir("/proc");
    struct dirent *de;
    while (!found && (de = readdir(proc))) {
        pid_t pid = (pid_t)atoi(de->d_name);
        char path[300], comm[64] = "", args[1024];
        if (pid <= 0 || !ours(pid))
            continue;
        snprintf(path, sizeof(path), "/proc/%d/comm", (int)pid);
        FILE *f = __real_fopen(path, "r");
        if (!f)
            continue;
        if (!fgets(comm, sizeof(comm), f))
            comm[0] = 0;
        fclose(f);
        comm[strcspn(comm, "\n")] = 0;
        if (strncmp(comm, name, 15))
            continue;
        found = pid;
        if (sink) {
            *sink = false;
            snprintf(path, sizeof(path), "/proc/%d/cmdline", (int)pid);
            f = __real_fopen(path, "r");
            size_t n = f ? fread(args, 1, sizeof(args) - 1, f) : 0;
            if (f)
                fclose(f);
            args[n] = 0;
            for (size_t at = 0; at < n; at += strlen(args + at) + 1)
                if (!strcmp(args + at, "a2dp-sink"))
                    *sink = true;
        }
    }
    closedir(proc);
    return found;
}
static void daemon_end(const char *name) {
    for (pid_t pid; (pid = daemon_pid(name, NULL));) {
        __real_kill(pid, SIGKILL);
        rest(20);
    }
}

/* However the test ends, its daemons end with it: one left behind would be found running by the next. */
static void daemons_end(void) {
    for (size_t i = 0; i < sizeof(DAEMONS) / sizeof(DAEMONS[0]); i++)
        daemon_end(DAEMONS[i]);
}
static void failed(int sig) {
    daemons_end();
    printf("bt-receiver-test: ended by signal %d\n", sig);
    _exit(1);
}

/* --- What bluez has and what was asked of it ---------------------------------------------------------------------- */

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pid_t worker_tid;
static btstack_device_t devices[8];
static int device_count;
static char streaming[BT_ADDR_MAX]; /* the phone whose stream is here */
static char playing[BT_ADDR_MAX];   /* the headphones' */
static char codec[24] = "LDAC";     /* what the phone's stream is in: its own choice, or aptX where the player asked for it */
static bool held;                   /* bluealsa was taken away under the stream: the phone keeps its codec as in use, and
                                     * tells nobody what else it has, until the link itself is ended (the AP80 Pro Max with
                                     * a Galaxy Z Fold 7, 2026-12-13) */
static int sink_takes_ms = 600;     /* how long bluealsa has been there before bluez has its sink; < 0 never */
static bool refuse_trust;
static volatile int told_visible; /* how often bluez was told whether this player can be found */
static void (*changed)(void);
static char asked[64][64]; /* every question that changes something, in order */
static int nasked;

static void ask(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    pthread_mutex_lock(&mutex);
    if (nasked < 64)
        vsnprintf(asked[nasked++], sizeof(asked[0]), fmt, ap);
    pthread_mutex_unlock(&mutex);
    va_end(ap);
}
static int times(const char *what) {
    int n = 0;
    pthread_mutex_lock(&mutex);
    for (int i = 0; i < nasked; i++)
        n += !strcmp(asked[i], what);
    pthread_mutex_unlock(&mutex);
    return n;
}
static void ask_none(void) {
    pthread_mutex_lock(&mutex);
    nasked = 0;
    pthread_mutex_unlock(&mutex);
}
static void stream_cut(void) {
    pthread_mutex_lock(&mutex);
    held = held || streaming[0];
    streaming[0] = 0;
    pthread_mutex_unlock(&mutex);
}
/* A question over D-Bus: the worker's alone. */
static void over_dbus(const char *what) {
    if ((pid_t)syscall(SYS_gettid) != worker_tid) {
        printf("bt-receiver-test: %s asked over D-Bus off the worker\n", what);
        exit(1);
    }
}
#define DBUS() over_dbus(__func__)

static btstack_device_t *device(const char *mac) {
    for (int i = 0; i < device_count; i++)
        if (!strcasecmp(devices[i].address, mac))
            return &devices[i];
    return NULL;
}
static void device_is(const char *mac, unsigned cod, bool sink, bool source, bool paired, bool connected) {
    pthread_mutex_lock(&mutex);
    btstack_device_t *d = device(mac);
    if (!d)
        d = &devices[device_count++];
    *d = (btstack_device_t){.paired = paired, .connected = connected, .audio_sink = sink, .audio_source = source, .cod = cod};
    snprintf(d->address, sizeof(d->address), "%s", mac);
    snprintf(d->name, sizeof(d->name), "%s", !strcmp(mac, PHONE) ? "Pixel" : !strcmp(mac, LAPTOP) ? "Laptop" : "Momentum");
    pthread_mutex_unlock(&mutex);
    if (changed)
        changed();
}
static void stream_is(const char *mac, const char *in) {
    pthread_mutex_lock(&mutex);
    snprintf(streaming, sizeof(streaming), "%s", mac);
    snprintf(codec, sizeof(codec), "%s", in);
    pthread_mutex_unlock(&mutex);
}
static void stream_from(const char *mac) {
    stream_is(mac, "LDAC");
    changed();
}
static bool copied(const char *from, char *out, size_t size) {
    pthread_mutex_lock(&mutex);
    bool any = from[0];
    if (out && size)
        snprintf(out, size, "%s", from);
    pthread_mutex_unlock(&mutex);
    return any;
}

bool btstack_open(void) { return true; }
void btstack_close(void) {}
bool btstack_service_ready(const char *name) {
    DBUS();
    return daemon_pid(!strcmp(name, "org.bluealsa") ? "bluealsa" : "bluetoothd", NULL) != 0;
}
bool btstack_wait_service(const char *name, int timeout_ms) {
    DBUS();
    rest(150); /* a daemon takes a moment to claim its name, and things are asked meanwhile */
    for (long end = now() + timeout_ms; now() < end; rest(20))
        if (btstack_service_ready(name))
            return true;
    return false;
}
bool btstack_register_agent(void) { return true; }
bool btstack_alive(void) { return true; }
void btstack_set_change_cb(void (*cb)(void)) { changed = cb; }
bool btstack_adapter_ready(void) {
    DBUS();
    return daemon_pid("bluetoothd", NULL) != 0;
}
bool btstack_wait_adapter(int timeout_ms) {
    (void)timeout_ms;
    return btstack_adapter_ready();
}
static volatile bool low_energy, kernel_busy;
bool btstack_set_powered(bool on) {
    DBUS();
    ask("powered %d", on);
    if (on)
        low_energy = true; /* bluetoothd's doing, as it finishes starting (the R3 Pro II, 2026-12-13) */
    return true;
}
/* The kernel's own Bluetooth socket: the management channel, asked whether Low Energy is on and to switch it, answering
 * as 4.4 does, with something else it had to say first. */
static void *kernel(void *arg) {
    int s = (int)(intptr_t)arg;
    uint8_t in[64];
    ssize_t n;
    while ((n = read(s, in, sizeof(in))) >= 6) {
        uint8_t news[10] = {0x06, 0, 0, 0, 4, 0};
        assert(!in[1] && !in[2] && !in[3] && in[4] == n - 6 && !in[5]);
        assert(write(s, news, sizeof(news)) == sizeof(news));
        if (in[0] == 0x04 && n == 6) { /* read the controller's information: what it can, then what is on */
            uint8_t info[9 + 280] = {0x01, 0, 0, 0, 3 + 280 - 256, 1, 0x04};
            info[9 + 9] = 0xff, info[9 + 10] = 0xbf;
            info[9 + 13] = 0xdf, info[9 + 14] = low_energy ? 0x0a : 0x08;
            assert(write(s, info, sizeof(info)) == sizeof(info));
        } else if (in[0] == 0x0d && n == 7 && kernel_busy) {
            uint8_t busy[9] = {0x02, 0, 0, 0, 3, 0, 0x0d, 0, 0x0a};
            kernel_busy = false;
            assert(write(s, busy, sizeof(busy)) == sizeof(busy));
        } else if (in[0] == 0x0d && n == 7) {
            uint8_t done[13] = {0x01, 0, 0, 0, 7, 0, 0x0d};
            low_energy = in[6];
            ask("low energy %d", in[6]);
            assert(write(s, done, sizeof(done)) == sizeof(done));
        } else
            assert(0);
    }
    close(s);
    return NULL;
}
int __wrap_socket(int domain, int type, int protocol) {
    (void)domain;
    (void)type;
    (void)protocol;
    int pair[2];
    pthread_t t;
    assert(!socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair));
    assert(!pthread_create(&t, NULL, kernel, (void *)(intptr_t)pair[1]) && !pthread_detach(t));
    return pair[0];
}
int __wrap_bind(int fd, const struct sockaddr *to, socklen_t size) {
    const uint16_t *a = (const uint16_t *)to; /* family, device, channel */
    (void)fd;
    assert(size == 6 && a[0] == 31 && a[1] == 0xffff && a[2] == 3);
    return 0;
}
static int when(const char *what) { /* its place among what was asked, -1 if it was not */
    int at = -1;
    pthread_mutex_lock(&mutex);
    for (int i = 0; i < nasked && at < 0; i++)
        if (!strcmp(asked[i], what))
            at = i;
    pthread_mutex_unlock(&mutex);
    return at;
}
bool btstack_sink_registered(void) {
    DBUS();
    static pid_t seen;
    static long since;
    bool sink = false;
    pid_t pid = daemon_pid("bluealsa", &sink);
    if (!pid || !sink || sink_takes_ms < 0)
        return false;
    if (pid != seen) {
        seen = pid;
        since = now();
    }
    return now() - since >= sink_takes_ms;
}
bool btstack_set_discoverable(bool on) {
    DBUS();
    ask("discoverable %d", on);
    told_visible++;
    return true;
}
bool btstack_set_discoverable_timeout(unsigned seconds) {
    (void)seconds;
    return true;
}
bool btstack_set_pairable(bool on) { return on; }
bool btstack_set_alias(const char *alias) { return alias != NULL; }
bool btstack_discovery(bool on) {
    DBUS();
    ask("discovery %d", on);
    return true;
}
int btstack_devices(btstack_device_t *out, int max) {
    DBUS();
    pthread_mutex_lock(&mutex);
    int n = device_count < max ? device_count : max;
    memcpy(out, devices, sizeof(devices[0]) * (size_t)n);
    pthread_mutex_unlock(&mutex);
    return n;
}
bool btstack_pair(const char *address, int timeout_ms) {
    (void)timeout_ms;
    DBUS();
    ask("pair %s", address);
    device(address)->paired = true;
    return true;
}
bool btstack_connect(const char *address, int timeout_ms, char *err_out, size_t err_size) {
    (void)timeout_ms;
    DBUS();
    ask("connect %s", address);
    if (err_size)
        err_out[0] = 0;
    device(address)->connected = true;
    if (device(address)->audio_sink) {
        pthread_mutex_lock(&mutex);
        snprintf(playing, sizeof(playing), "%s", address);
        pthread_mutex_unlock(&mutex);
    }
    return true;
}
bool btstack_connect_a2dp(const char *address, int timeout_ms) {
    (void)timeout_ms;
    ask("sink of %s", address);
    return true;
}
/* What bluetoothd keeps of a device between connections, under BT_STORAGE_DIR, which is in the test's own folder. */
static const char *remembered(const char *address) {
    static char text[600];
    char path[300];
    snprintf(path, sizeof(path), BT_STORAGE_DIR "/00:00:00:00:00:01/cache/%s", address);
    FILE *f = __real_fopen(path, "r");
    text[f ? fread(text, 1, sizeof(text) - 1, f) : 0] = 0;
    if (f)
        fclose(f);
    return text;
}
static void remember(const char *address, const char *text) {
    char path[300];
    assert(!system("mkdir -p " BT_STORAGE_DIR "/00:00:00:00:00:01/cache"));
    snprintf(path, sizeof(path), BT_STORAGE_DIR "/00:00:00:00:00:01/cache/%s", address);
    FILE *f = __real_fopen(path, "w");
    assert(f && fputs(text, f) >= 0 && !fclose(f));
}
bool btstack_connect_a2dp_source(const char *address, int timeout_ms) {
    (void)timeout_ms;
    DBUS();
    ask("source of %s", address);
    if (strstr(remembered(address), "\n0f="))
        return false; /* an endpoint it no longer has: "Bad Acceptor SEID" */
    device(address)->connected = true;
    stream_is(address, "aptX");
    changed();
    return true;
}
bool btstack_disconnect(const char *address) {
    bool sink = false;
    daemon_pid("bluealsa", &sink);
    ask(sink ? "disconnect %s" : "late disconnect %s", address);
    device(address)->connected = false;
    pthread_mutex_lock(&mutex);
    if (!strcasecmp(streaming, address))
        streaming[0] = 0;
    held = false;
    if (!strcasecmp(playing, address))
        playing[0] = 0;
    pthread_mutex_unlock(&mutex);
    return true;
}
bool btstack_trust(const char *address, bool on) {
    DBUS();
    ask("trust %s", address);
    if (!refuse_trust)
        device(address)->trusted = on;
    return !refuse_trust;
}
bool btstack_remove(const char *address) { return address != NULL; }
bool btstack_set_device_alias(const char *address, const char *alias) { return address && alias; }
bool btstack_audio_sink(char *out, size_t size) { return copied(playing, out, size); }
bool btstack_audio_source(char *out, size_t size) { return copied(streaming, out, size); }
int btstack_transport_sending(const char *address, unsigned *serial_out) {
    if (serial_out)
        *serial_out = 0;
    return address ? 1 : -1;
}
bool btstack_stream_info(const char *address, bool receiving, btstack_stream_t *out) {
    (void)address;
    DBUS();
    *out = (btstack_stream_t){.rate = 96000, .channels = 2, .bits = 16};
    snprintf(out->codec, sizeof(out->codec), "%s", receiving ? codec : "SBC");
    return true;
}
bool btstack_media_command(const char *address, const char *member) { return address && member; }
bool btstack_media_status(char *out, size_t size) {
    snprintf(out, size, "playing");
    return true;
}
bool btstack_media_track(btstack_track_t *out) {
    memset(out, 0, sizeof(*out));
    return false;
}
unsigned btstack_media_serial(void) { return 0; }
void btstack_refresh_media_status(const char *address) { (void)address; }
void btstack_forget_media(void) {}
void btstack_note_media_status(const char *status) { (void)status; }
void btstack_refresh_audio(void) { DBUS(); }
int btstack_codecs(const char *address, char out[][BT_CODEC_NAME_MAX], int max, char *selected, size_t size) {
    return btstack_codecs_dir(address, false, out, max, selected, size);
}
int btstack_codecs_dir(const char *address, bool receiving, char out[][BT_CODEC_NAME_MAX], int max, char *selected,
                       size_t size) {
    static const char *const NAMES[] = {"SBC", "AAC", "aptX", "LDAC"};
    (void)address;
    DBUS();
    if (receiving)
        ask("the sender's codecs");
    if (selected && size)
        snprintf(selected, size, "%s", receiving ? codec : "SBC");
    int n = 0;
    for (; !(receiving && held) && n < 4 && n < max; n++)
        snprintf(out[n], BT_CODEC_NAME_MAX, "%s", NAMES[n]);
    return n;
}
bool btstack_select_codec_dir(const char *address, bool receiving, const char *name) {
    DBUS();
    if (!receiving)
        return address && name;
    ask("codec %s", name);
    if (held)
        return false;
    stream_is(address, name);
    return true;
}
bool btstack_pcm_volume_get(const char *address, bool receiving, int *out) {
    (void)address;
    (void)receiving;
    *out = 64;
    return true;
}
bool btstack_pcm_volume_set(const char *address, bool receiving, int volume) {
    (void)receiving;
    (void)volume;
    return address != NULL;
}
bool btstack_select_codec(const char *address, const char *codec) { return address && codec; }
bool btstack_audio_info(const char *address, char *out, size_t size) {
    (void)address;
    (void)out;
    (void)size;
    return false;
}
bool btstack_bluealsa_version(char *out, size_t size) {
    snprintf(out, size, "4.1.1");
    return true;
}
bool btstack_a2dp_streams(const char *address, char *out, size_t size) {
    (void)address;
    (void)out;
    (void)size;
    return false;
}

/* --- The rest of Sonix that bluetooth.c leans on ------------------------------------------------------------------ */

static char last_device[BT_MAC_MAX];
const char *config_get(const char *section, const char *key, const char *fallback) {
    (void)section;
    return !strcmp(key, "bt_last_device") ? last_device : fallback;
}
long config_get_int(const char *section, const char *key, long fallback) {
    (void)section;
    (void)key;
    return fallback;
}
void config_set(const char *section, const char *key, const char *value) {
    (void)section;
    if (!strcmp(key, "bt_last_device"))
        snprintf(last_device, sizeof(last_device), "%s", value);
}
void config_set_int(const char *section, const char *key, long value) {
    (void)section;
    (void)key;
    (void)value;
}
bool config_save(void) { return true; }
void logging_child_stdio(void) {}
bool btlog_enabled(void) { return false; }
void btvolume_init(void) {}
void btvolume_set_sync(bool on) { (void)on; }
void btvolume_set_device(const char *mac) { (void)mac; }
void btvolume_notify_local(int percent) { (void)percent; }
bool btvolume_available(void) { return false; }
void airpods_init(void) {}
void airpods_set_device(const char *mac, const char *name) {
    (void)mac;
    (void)name;
}
bool btreceiver_is_active(void) { return false; }
void audio_set_output_device(const char *name) { (void)name; }
void usbaudio_route_output(void) {} /* where the sound goes: usb-volume-test.c */
void audio_get_output_device(char *out, size_t size) { snprintf(out, size, "default"); }
bool audio_suspend_quiesce(int timeout_ms) { return timeout_ms > 0; }
bool power_screen_is_on(void) { return true; }
bool sonixlink_bt_is_peer(const char *mac) { return mac == NULL; }
void sysserver_listen(void (*cb)(const char *message)) { (void)cb; }
const sysinfo_model_t *sysinfo_model(void) {
    static const sysinfo_model_t MODEL = {.name = "Hidizs AP80 Pro Max"};
    return &MODEL;
}
void thread_be_background(const char *name) { /* as utils.c's */
    struct sched_param param = {0};
    pthread_setschedparam(pthread_self(), SCHED_IDLE, &param);
    if (!strcmp(name, "bluetooth"))
        worker_tid = (pid_t)syscall(SYS_gettid);
}
void deadline_in_ms(struct timespec *out, unsigned int ms) {
    clock_gettime(CLOCK_REALTIME, out);
    out->tv_sec += ms / 1000;
    out->tv_nsec += (long)(ms % 1000) * 1000000;
    if (out->tv_nsec >= 1000000000) {
        out->tv_sec++;
        out->tv_nsec -= 1000000000;
    }
}

/* --- The checks --------------------------------------------------------------------------------------------------- */

static bt_op_t op_result(void) {
    for (long end = now() + 12000; now() < end; rest(10)) { /* told once: taken, not looked at twice */
        bt_op_t r = bluetooth_take_op_result(NULL, 0);
        if (r == BT_OP_OK || r == BT_OP_FAILED)
            return r;
    }
    return BT_OP_BUSY;
}
static void bluetooth_on(bool on) {
    bluetooth_set_enabled(on);
    UNTIL(!bluetooth_busy(), 15000);
}
static void worker_done(void) { /* with everything asked of it so far */
    int before = told_visible;
    bluetooth_set_discoverable(false); /* a job of its own each time, done after all before it */
    UNTIL(told_visible != before, 20000);
}
static void receiver(bool on) {
    bool sink = !on;
    bluetooth_set_receiver_profile(on);
    if (on)
        UNTIL(bluetooth_receiver_state() == BT_RECEIVER_READY, 12000);
    worker_done();
    assert(daemon_pid("bluealsa", &sink) && sink == on);
}

int main(int argc, char **argv) {
    if (!strcmp(leaf(argv[0]), "bluealsa") && argc > 1 && !strcmp(argv[1], "-h")) {
        puts("Available BT audio codecs:\n  a2dp-source:\tSBC, AAC, aptX, LDAC\n  a2dp-sink:\tSBC, AAC, aptX, LDAC\n");
        return 0;
    }
    for (size_t i = 0; i < sizeof(DAEMONS) / sizeof(DAEMONS[0]); i++)
        if (!strcmp(leaf(argv[0]), DAEMONS[i])) {
            alarm(180); /* left behind by a test that failed */
            for (;;)
                pause();
        }
    char *where = argc > 1 ? realpath(argv[1], NULL) : NULL;
    assert(where && strlen(where) < sizeof(root));
    strcpy(root, where);
    free(where);
    assert(!chdir(root) && !system("rm -rf " BT_STORAGE_DIR)); /* a relative path */
    setvbuf(stdout, NULL, _IONBF, 0);
    atexit(daemons_end);
    signal(SIGABRT, failed);
    signal(SIGALRM, failed);
    alarm(150);
    daemons_end();
    for (size_t i = 0; i < sizeof(DAEMONS) / sizeof(DAEMONS[0]); i++) {
        char cp[900], self[300] = "";
        ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
        assert(n > 0);
        snprintf(cp, sizeof(cp), "cp -f '%s' '%s/%s'", self, root, DAEMONS[i]);
        assert(!system(cp));
    }
    bool sink = true;
    bluetooth_init();
    bluetooth_on(true);
    UNTIL(daemon_pid("bluealsa", &sink), 100);
    assert(!sink && bluetooth_receiver_state() == BT_RECEIVER_OFF);

    /* No Low Energy: a phone that sees it asks for a key of that kind too as it pairs, which is never answered here, and
     * forgets the whole pairing if the link ends meanwhile (D381). bluetoothd switches it on as it starts, after the
     * adapter is there to be asked, so it has to be off once that is over, and not only to have been switched off. */
    assert(!low_energy && when("powered 1") >= 0);

    /* The daemons run as any program does, not at the worker's own idle priority, which a fork and an exec keep. */
    for (size_t i = 0; i < sizeof(DAEMONS) / sizeof(DAEMONS[0]); i++) {
        pid_t pid = daemon_pid(DAEMONS[i], NULL);
        if (pid && sched_getscheduler(pid) != SCHED_OTHER) {
            printf("bt-receiver-test: %s runs at policy %d\n", DAEMONS[i], sched_getscheduler(pid));
            return 1;
        }
    }

    /* The receiver opened while the search runs: the search ends for it, and it is ready only once bluez has the
     * sink, a while after bluealsa is back. Before, the search held it up for its whole ten seconds. */
    ask_none();
    bluetooth_scan_start();
    UNTIL(times("discovery 1"), 1000);
    long began = now();
    bluetooth_scan_stop();
    bluetooth_set_receiver_profile(true);
    assert(!bluetooth_scan_running() && bluetooth_receiver_state() == BT_RECEIVER_STARTING);
    UNTIL(times("discovery 0"), 3000); /* the search itself is ten seconds */
    UNTIL(daemon_pid("bluealsa", &sink) && sink, 8000);
    rest(sink_takes_ms / 2);
    assert(bluetooth_receiver_state() == BT_RECEIVER_STARTING); /* bluealsa is there, its sink not yet */
    UNTIL(bluetooth_receiver_state() == BT_RECEIVER_READY, 8000);
    printf("bt-receiver-test: ready %ld ms after it was opened during a search\n", now() - began);
    receiver(false);
    assert(bluetooth_receiver_state() == BT_RECEIVER_OFF);

    /* On again for whatever reason, it is off by the time the receiver is ready. */
    low_energy = true;
    receiver(true);
    assert(!low_energy);
    receiver(false);

    /* The kernel busy the once does not end it: the next time asks again. */
    low_energy = kernel_busy = true;
    receiver(true);
    receiver(false);
    receiver(true);
    assert(!kernel_busy && !low_energy);
    receiver(false);

    /* A search called off and another asked for at once: the first ends, the second is the one that runs. */
    ask_none();
    bluetooth_scan_start();
    UNTIL(times("discovery 1") == 1, 1000);
    bluetooth_scan_stop();
    bluetooth_scan_start();
    UNTIL(times("discovery 1") == 2 && times("discovery 0") == 1, 4000);
    rest(1500);
    assert(bluetooth_scan_running() && times("discovery 0") == 1);
    bluetooth_scan_stop();
    UNTIL(times("discovery 0") == 2, 3000);

    /* Phones and computers that pair from their own side while the receiver is open are trusted, headphones are not,
     * and a refusal is not asked for again. With it closed, none is. */
    device_is(PHONE, 0x5a020c, false, true, true, true);
    rest(200);
    ask_none();
    receiver(true);
    UNTIL(times("trust " PHONE) == 1, 1000);
    device_is(HEADPHONES, 0x240418, true, false, true, true);
    refuse_trust = true;
    device_is(LAPTOP, 0x2a010c, false, false, true, true); /* known by its class alone */
    UNTIL(times("trust " LAPTOP) == 1, 1000);
    device_is(LAPTOP, 0x2a010c, false, false, true, true);
    rest(300);
    assert(times("trust " LAPTOP) == 1 && times("trust " PHONE) == 1 && !times("trust " HEADPHONES));
    refuse_trust = false;
    receiver(false);
    ask_none();
    device_is(LAPTOP, 0x2a010c, false, false, true, true);
    rest(300);
    assert(!times("trust " LAPTOP));
    bt_device_t rows[8];
    int n = bluetooth_get_paired(rows, 8);
    for (int i = 0; i < n; i++)
        assert(rows[i].sends == (strcmp(rows[i].mac, HEADPHONES) != 0));
    assert(n == 3);

    /* What it receives: the codecs are the worker's to ask for, once for a stream, and a reading that finds nothing
     * new moves its own number alone, so a page is not drawn again for it. */
    device_is(LAPTOP, 0x2a010c, false, false, true, false);
    device_is(HEADPHONES, 0x240418, true, false, true, false);
    receiver(true);
    stream_from(""); /* the phone, let go for the restart, was asked to stream as it opened */
    bluetooth_refresh_receiver();
    worker_done();
    ask_none();
    stream_from(PHONE);
    bluetooth_refresh_receiver();
    char codecs[BT_MAX_CODECS][BT_CODEC_MAX], selected[BT_CODEC_MAX];
    UNTIL(bluetooth_receiver_codecs(codecs, BT_MAX_CODECS, selected, sizeof(selected)) == 4, 1000);
    UNTIL(!strcmp(selected, "LDAC") || !bluetooth_receiver_codecs(codecs, BT_MAX_CODECS, selected, sizeof(selected)), 500);
    assert(!strcmp(codecs[3], "LDAC") && bluetooth_receiver_device(NULL, 0, NULL, 0));
    rest(200);
    uint32_t drawn = bluetooth_devices_serial();
    for (int i = 0; i < 5; i++) {
        unsigned reading = bluetooth_receiver_stream_serial();
        bluetooth_refresh_receiver();
        UNTIL(bluetooth_receiver_stream_serial() != reading, 500);
    }
    assert(bluetooth_devices_serial() == drawn && times("the sender's codecs") == 1);
    assert(!times("codec LDAC") && !times("codec aptX")); /* the phone's own choice stands */

    /* Leaving the receiver ends the phone's link while bluealsa is still there to end its stream, or the phone keeps
     * LDAC as in use and offers it to nobody. Coming back, the phone that was here is asked again, and moved from what
     * the player gets by asking to the best they both have. */
    ask_none();
    receiver(false);
    assert(times("disconnect " PHONE) == 1 && !times("late disconnect " PHONE) && !held && !device(PHONE)->connected);
    ask_none();
    receiver(true);
    worker_done();
    assert(times("source of " PHONE) == 1 && times("codec LDAC") == 1 && !strcmp(codec, "LDAC"));
    bt_stream_t stream;
    assert(bluetooth_receiver_stream(&stream) && !strcmp(stream.codec, "LDAC"));
    assert(bluetooth_take_op_result(NULL, 0) != BT_OP_OK); /* nobody asked for it: nothing to tell */
    /* bluetoothd keeps the numbers of a phone's endpoints, adds to them and never drops one, and asks for the first that
     * fits: one the phone no longer has is refused, each time. So they are dropped before a phone is asked, and nothing
     * else it keeps, nor anything of headphones (D382). */
    const char *kept = "[General]\nName=Phone\n\n[Endpoints]\n0f=00:ff:4f000000010022\n03=00:ff:4f000000010022\n"
                       "LastUsed=03:04\n\n[ServiceRecords]\n0x00010001=3601\n";
    receiver(false);
    remember(PHONE, kept);
    remember(HEADPHONES, kept);
    ask_none();
    receiver(true);
    worker_done();
    assert(times("source of " PHONE) == 1 && device(PHONE)->connected && times("codec LDAC") == 1);
    assert(!strcmp(remembered(PHONE), "[General]\nName=Phone\n\n[ServiceRecords]\n0x00010001=3601\n"));
    assert(!strcmp(remembered(HEADPHONES), kept));
    /* Forgotten meanwhile, there is nobody to ask. */
    receiver(false);
    bluetooth_forget(PHONE);
    op_result();
    ask_none();
    receiver(true);
    worker_done();
    assert(!times("source of " PHONE));
    /* Long after, the phone may be playing to something else: it is not pulled back. */
    device_is(PHONE, 0x5a020c, false, true, true, true);
    stream_from(PHONE);
    receiver(false);
    rest(ASK_BACK_MS + 300);
    ask_none();
    receiver(true);
    worker_done();
    assert(!times("source of " PHONE) && !device(PHONE)->connected);
    stream_from("");

    /* Connecting a phone asks it to stream here, only while the receiver is there to take it, and never makes it the
     * headphones to go back to. Headphones are connected as they were. */
    device_is(PHONE, 0x5a020c, false, true, true, false);
    ask_none();
    bluetooth_connect(PHONE);
    assert(op_result() == BT_OP_OK && times("source of " PHONE) == 1 && !times("connect " PHONE) && !last_device[0]);
    assert(times("codec LDAC") == 1);
    stream_from("");
    receiver(false);
    device_is(PHONE, 0x5a020c, false, true, true, false);
    ask_none();
    began = now();
    bluetooth_connect(PHONE);
    assert(op_result() == BT_OP_FAILED && now() - began < 1000 && !times("source of " PHONE) && !times("connect " PHONE));
    bluetooth_connect(HEADPHONES);
    assert(op_result() == BT_OP_OK && times("connect " HEADPHONES) == 1 && !strcmp(last_device, HEADPHONES));
    bluetooth_disconnect(HEADPHONES);
    op_result();
    /* Paired from here with the receiver closed: paired and trusted, and no connection tried. */
    device_is(PHONE, 0x5a020c, false, true, false, false);
    ask_none();
    bluetooth_pair(PHONE);
    assert(op_result() == BT_OP_OK && times("pair " PHONE) == 1 && times("trust " PHONE) == 1 && !times("connect " PHONE) &&
           !times("source of " PHONE) && !strcmp(last_device, HEADPHONES));

    /* Closed, and opened again while bluealsa is coming back without the sink for the closing: that one has no sink to
     * wait for, and the next is started at once. It had waited five seconds for it, and said the receiver failed. */
    receiver(true);
    bluetooth_set_receiver_profile(false);
    UNTIL(daemon_pid("bluealsa", &sink) && !sink, 3000);
    bluetooth_set_receiver_profile(true);
    began = now();
    while (bluetooth_receiver_state() == BT_RECEIVER_STARTING && now() - began < 15000)
        rest(10);
    assert(bluetooth_receiver_state() == BT_RECEIVER_READY);
    receiver(false);

    /* A bluealsa that has died is started again, by opening the receiver and by closing it. */
    daemon_end("bluealsa");
    receiver(true);
    daemon_end("bluealsa");
    receiver(false);

    /* A sink that never comes is said to have failed, not waited for for ever; opened again, it can still come. */
    sink_takes_ms = -1;
    bluetooth_set_receiver_profile(true);
    UNTIL(bluetooth_receiver_state() == BT_RECEIVER_FAILED, 9000);
    sink_takes_ms = 100;
    receiver(false);
    receiver(true);
    /* And Bluetooth switched off and on with the receiver open: not ready meanwhile, ready again after. */
    bluetooth_on(false);
    assert(bluetooth_receiver_state() == BT_RECEIVER_OFF);
    /* A phone that an earlier version wrote down as the last headphones is not gone back to, and is written off. */
    snprintf(last_device, sizeof(last_device), PHONE);
    ask_none();
    bluetooth_on(true);
    UNTIL(bluetooth_receiver_state() == BT_RECEIVER_READY, 5000);
    UNTIL(!last_device[0], 3000);
    assert(!times("connect " PHONE) && !times("source of " PHONE));

    bluetooth_on(false);
    daemons_end();
    puts("OASIS_BT_RECEIVER_TEST_OK");
    _exit(0);
}
