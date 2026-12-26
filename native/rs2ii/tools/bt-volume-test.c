/* The headphones' own volume while the music is on a USB-C DAC (D487): Sonix's own btvolume.c on a made-up bus, with a
 * made-up player that has one level for the DAC and one for headphones. What they say of their level is theirs, and never
 * the DAC's; and what is written to them is their level, not the DAC's. Built and run by tools/asan-check.sh. */
#include "src/system/bluetooth/btvolume.c"

#include <assert.h>
#include <unistd.h>

/* --- the player --- */
static pthread_mutex_t bench = PTHREAD_MUTEX_INITIALIZER;
static bool on_headphones;
static int level[2] = {40, 80}; /* the DAC's, the headphones' */
static int shown;               /* how often the volume was shown over the page */
static int get(int *of) { pthread_mutex_lock(&bench); int v = *of; pthread_mutex_unlock(&bench); return v; }
static void set(int *of, int v) { pthread_mutex_lock(&bench); *of = v; pthread_mutex_unlock(&bench); }
bool volume_profile_is_bluetooth(void) { pthread_mutex_lock(&bench); bool b = on_headphones; pthread_mutex_unlock(&bench); return b; }
int get_volume_percent(void) { return get(&level[volume_profile_is_bluetooth()]); }
void set_volume_percent(int percent) { set(&level[volume_profile_is_bluetooth()], percent); }
int volume_profile_level(bool bluetooth) { return get(&level[bluetooth]); }
void gui_notify_volume(int percent) { (void)percent; pthread_mutex_lock(&bench); shown++; pthread_mutex_unlock(&bench); }
void thread_be_background(const char *name) { (void)name; }
void deadline_in_ms(struct timespec *out, unsigned int ms) {
    clock_gettime(CLOCK_REALTIME, out);
    out->tv_sec += ms / 1000, out->tv_nsec += ms % 1000 * 1000000L;
    if (out->tv_nsec >= 1000000000L)
        out->tv_sec++, out->tv_nsec -= 1000000000L;
}
static void goes_to(bool headphones) { /* as alsa-controls.c moves the volume with the output */
    pthread_mutex_lock(&bench);
    on_headphones = headphones;
    pthread_mutex_unlock(&bench);
    if (headphones)
        btvolume_notify_local(get(&level[1]));
}

/* --- the bus: one stream, whose volume is 0 to 127 --- */
#define MAC "00:11:22:33:44:55"
#define STREAM "/org/bluealsa/hci0/dev_00_11_22_33_44_55/a2dpsrc/sink"
static int stream = 127, writes; /* bluealsa starts it at the most */
static dbus_signal_cb hears;
static char property[32];
static int value;
static __thread int step, said; /* where the reader is, and what it reads */
dbus_conn_t *dbus_connect_system(const char *a, dbus_method_cb c, void *u) { (void)a, (void)c, (void)u; return (dbus_conn_t *)&stream; }
void dbus_set_signal_handler(dbus_conn_t *c, dbus_signal_cb cb, void *u) { (void)c, (void)u; hears = cb; }
bool dbus_add_match(dbus_conn_t *c, const char *rule) { (void)c, (void)rule; return true; }
void dbus_disconnect(dbus_conn_t *c) { (void)c; }
bool dbus_alive(const dbus_conn_t *c) { return c != NULL; }
dbus_writer_t *dbus_call_begin(dbus_conn_t *c, const char *d, const char *path, const char *i, const char *m, const char *s) {
    (void)c, (void)d, (void)i, (void)s;
    assert(!strcmp(path, STREAM));
    value = !strcmp(m, "Get") ? -1 : 0;
    return NULL;
}
void dbus_w_string(dbus_writer_t *w, const char *v) { (void)w; snprintf(property, sizeof(property), "%s", v); }
void dbus_w_variant_bool(dbus_writer_t *w, bool v) { (void)w, (void)v; }
void dbus_w_variant_u16(dbus_writer_t *w, uint16_t v) { (void)w; value = v >> 8; }
bool dbus_call_send(dbus_conn_t *c, int ms, char *err, size_t size) {
    (void)c, (void)ms, (void)err, (void)size;
    if (!strcmp(property, "Volume") && value >= 0) {
        set(&stream, value);
        pthread_mutex_lock(&bench);
        writes++;
        pthread_mutex_unlock(&bench);
    }
    return true;
}
void dbus_reply_reader(dbus_conn_t *c, dbus_reader_t *r) { (void)c, (void)r; said = get(&stream); }
void dbus_reader_init(dbus_reader_t *r, const dbus_msg_t *m) { (void)r, (void)m; step = 0; }
bool dbus_r_string(dbus_reader_t *r, char *out, size_t size) {
    (void)r;
    snprintf(out, size, "%s", step++ ? "Volume" : PCM_INTERFACE);
    return true;
}
bool dbus_r_signature(dbus_reader_t *r, char *out, size_t size) { (void)r; snprintf(out, size, "q"); return true; }
bool dbus_r_u16(dbus_reader_t *r, uint16_t *out) { (void)r; *out = (uint16_t)(said << 8 | said); return true; }
bool dbus_r_bool(dbus_reader_t *r, bool *out) { (void)r, (void)out; return false; }
bool dbus_r_array_begin(dbus_reader_t *r, const char *s, dbus_array_iter_t *it) { (void)r, (void)s, (void)it; return true; }
bool dbus_r_array_more(dbus_reader_t *r, dbus_array_iter_t *it) { (void)r, (void)it; return step == 1; }
bool dbus_r_skip(dbus_reader_t *r, const char *s) { (void)r, (void)s; return true; }
static void they_say(int volume) { /* the headphones' own buttons, or their level as they connect */
    static dbus_msg_t m = {.path = STREAM, .member = "PropertiesChanged"};
    set(&stream, volume);
    said = volume;
    hears((dbus_conn_t *)&stream, &m, NULL);
    usleep(600000);
}

static int wrong;
static void are(const char *what, int dac, int headphones, int of_stream) {
    int d = get(&level[0]), h = get(&level[1]), s = get(&stream);
    bool ok = d == dac && h == headphones && s == of_stream;
    printf("%s %s: the DAC at %d (%d), the headphones at %d (%d), their stream at %d (%d)\n", ok ? "ok  " : "FAIL", what, d, dac, h,
           headphones, s, of_stream);
    wrong += !ok;
}
static void is(const char *what, bool ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what), wrong += !ok; }

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    btvolume_init();
    goes_to(true);
    btvolume_set_device(MAC);
    usleep(600000);
    they_say(64);
    are("on the headphones: the player follows them", 40, 50, 64);
    is("shown", get(&shown) == 1);

    goes_to(false); /* a DAC put in */
    they_say(120);
    are("on the DAC: their buttons leave it alone", 40, 50, 120);
    is("not shown", get(&shown) == 1);
    int before = get(&writes);
    goes_to(true);
    usleep(600000);
    are("back on them, where they were put meanwhile", 40, 94, 120);
    is("nothing to write", get(&writes) == before);

    btvolume_set_device(NULL);
    goes_to(false);
    usleep(900000);
    set(&stream, 127);
    btvolume_set_device(MAC); /* connected while the DAC plays */
    usleep(600000);
    they_say(32);
    are("connected while the DAC plays: it is left alone", 40, 94, 32);
    goes_to(true);
    usleep(600000);
    are("the DAC gone: at the level they had said", 40, 25, 32);

    goes_to(false);
    usleep(600000);
    goes_to(true);
    usleep(3200000); /* past the wait for a level, which they do not say */
    are("a DAC in and out, and they say nothing: where they were", 40, 25, 32);
    goes_to(false);
    they_say(100);
    set(&stream, 127); /* a new stream, which starts at the most: not what they said */
    goes_to(true);
    usleep(3200000);
    are("their stream begun anew meanwhile: at the player's level for them, not at the most", 40, 25, 32);

    set(&level[0], 100), set(&level[1], 30); /* the two volumes separate: the stream is turned down here */
    goes_to(false);
    btvolume_set_sync(false);
    usleep(600000);
    are("separate, on the DAC at 100: their stream at their level", 100, 30, 38);
    btvolume_stop();
    printf("%s wrong=%d\n", wrong ? "FAIL" : "OASIS_BT_VOLUME_OK", wrong);
    return wrong != 0;
}
