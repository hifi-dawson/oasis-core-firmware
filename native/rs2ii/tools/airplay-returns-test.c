/* AirPlay over a network that comes and goes, and the cover a phone sends (D495, D496): Sonix's own airplay.c and
 * sysserver.c against a made-up sys_server and a made-up shairport, on the real sockets' wire. The shairport here does
 * what HiBy's was seen to do under emulation: it connects its audio socket once as it starts, says each thing on a
 * connection of its own, deletes every /tmp/ *.jpg before it writes the next cover, goes at once where there is no network,
 * and says nothing at all for a song with no picture. Asked to go, it takes the half second it was timed at on an AP80
 * Pro Max, its port its own until then: its audio socket closes, and SERVER_CLOSE is the last it says. Built and run by
 * tools/asan-check.sh:
 *
 *   airplay-returns-test DIR network|cover
 *
 * /var/run and /tmp are DIR here. The waits are the real ones: 5 s before a receiver that went by itself is started
 * again, 3 s before a new album with no picture gives the old one up. */
#define _GNU_SOURCE 1
#include <arpa/inet.h>
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

/* --- the player's paths, in the test's directory --- */
static char root[200];
static const char *here(const char *path, char out[400]) {
    const char *leaf = !strncmp(path, "/var/run/", 9) ? path + 9 : !strncmp(path, "/tmp/", 5) ? path + 5 : NULL;
    if (!leaf)
        return path;
    snprintf(out, 400, "%s/%s", root, leaf);
    return out;
}
static struct sockaddr_un moved(const struct sockaddr *a) {
    struct sockaddr_un u = *(const struct sockaddr_un *)(const void *)a;
    char to[400];
    const char *p = here(u.sun_path, to);
    assert(strlen(p) < sizeof(u.sun_path));
    memmove(u.sun_path, p, strlen(p) + 1);
    return u;
}
static int t_bind(int fd, const struct sockaddr *a, socklen_t n) { struct sockaddr_un u = moved(a); (void)n; return bind(fd, (struct sockaddr *)&u, sizeof(u)); }
static int t_connect(int fd, const struct sockaddr *a, socklen_t n) { struct sockaddr_un u = moved(a); (void)n; return connect(fd, (struct sockaddr *)&u, sizeof(u)); }
static int t_unlink(const char *p) { char to[400]; return unlink(here(p, to)); }
static int t_chmod(const char *p, mode_t m) { char to[400]; return chmod(here(p, to), m); }
static int t_rename(const char *a, const char *b) { char x[400], y[400]; return rename(here(a, x), here(b, y)); }
static int t_stat(const char *p, struct stat *s) { char to[400]; return stat(here(p, to), s); }
#define bind t_bind
#define connect t_connect
#define unlink t_unlink
#define chmod t_chmod
#define rename t_rename
#define stat(p, s) t_stat(p, s)
#include "src/system/device/sysserver.c"
#include "src/system/remote/airplay.c"
#undef bind
#undef connect
#undef unlink
#undef chmod
#undef rename
#undef stat

/* --- the rest of the player --- */
static pthread_mutex_t bench = PTHREAD_MUTEX_INITIALIZER;
static char net_address[64];
static void net(const char *address) { pthread_mutex_lock(&bench); snprintf(net_address, sizeof(net_address), "%s", address); pthread_mutex_unlock(&bench); }
bool wifi_interface_address(char *out, size_t size) {
    pthread_mutex_lock(&bench);
    if (out && size)
        snprintf(out, size, "%s", net_address);
    bool have = net_address[0] != 0;
    pthread_mutex_unlock(&bench);
    return have;
}
static bool card_open;
audio_status_t audio_get_status(void) { return AUDIO_STATUS_STOPPED; }
void audio_pause(void) {}
bool audio_external_begin_latency(int r, int c, int b, int ms) { (void)r, (void)c, (void)b, (void)ms; return card_open = true; }
int audio_external_write(const void *d, int frames) { (void)d; usleep((useconds_t)(frames * 1000000LL / 44100)); return frames; }
void audio_external_end(void) { card_open = false; }
void audio_set_external_release_cb(bool (*cb)(void)) { (void)cb; }
long config_get_int(const char *s, const char *k, long d) { (void)s, (void)k; return d; }
void thread_be_realtime(const char *n, int p) { (void)n, (void)p; }
void thread_be_background(const char *n) { (void)n; }

static long now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static void rest(int ms) { usleep((useconds_t)ms * 1000); }
static int checks;
#define CHECK(what)                                                                                                    \
    do {                                                                                                               \
        __atomic_add_fetch(&checks, 1, __ATOMIC_RELAXED);                                                             \
        if (!(what)) {                                                                                                 \
            printf("airplay-returns-test: line %d: %s\n", __LINE__, #what);                                            \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)
#define UNTIL(what, ms)                                                                                                \
    do {                                                                                                               \
        long end_ = now() + (ms);                                                                                      \
        while (!(what) && now() < end_)                                                                                \
            rest(10);                                                                                                  \
        __atomic_add_fetch(&checks, 1, __ATOMIC_RELAXED);                                                             \
        if (!(what)) {                                                                                                 \
            printf("airplay-returns-test: line %d: not within %d ms: %s\n", __LINE__, (int)(ms), #what);               \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

/* --- shairport --- */
static int to_socket(const char *name) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    snprintf(a.sun_path, sizeof(a.sun_path), "/var/run/%s", name);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (t_connect(fd, (struct sockaddr *)&a, sizeof(a))) {
        close(fd);
        return -1;
    }
    return fd;
}
static void says(const char *fmt, ...) {
    char m[384];
    va_list v;
    va_start(v, fmt);
    vsnprintf(m, sizeof(m), fmt, v);
    va_end(v);
    int fd = to_socket("airplay_meta_server");
    if (fd >= 0) {
        CHECK(send(fd, m, strlen(m), MSG_NOSIGNAL) == (ssize_t)strlen(m));
        close(fd);
    }
}
static void text(const char *what, const char *value) { says("AIRPLAY:%s:%zu:%s", what, strlen(value), value); }
#define LEAVES_MS 520
static int receiver = -1, starts, stops; /* its audio socket; how often it was started and stopped */
static int leaving;                      /* asked to go, and not gone yet */
static char advertised[64];              /* the address it had when it started, which it goes on giving out */
static long started_at;
static int count(int *n) { pthread_mutex_lock(&bench); int v = *n; pthread_mutex_unlock(&bench); return v; }
static bool runs(void) { return count(&receiver) >= 0; }
static void receiver_goes(bool with_a_word) {
    if (!runs())
        return;
    if (with_a_word)
        says("AIRPLAY:SERVER_CLOSE");
    pthread_mutex_lock(&bench);
    close(receiver);
    receiver = -1;
    pthread_mutex_unlock(&bench);
}
static void *receiver_leaves(void *audio) {
    rest(LEAVES_MS);
    close((int)(intptr_t)audio);
    says("AIRPLAY:SERVER_CLOSE");
    pthread_mutex_lock(&bench);
    leaving--;
    pthread_mutex_unlock(&bench);
    return NULL;
}
static void receiver_asked_to_go(void) {
    pthread_mutex_lock(&bench);
    int fd = receiver;
    receiver = -1;
    leaving += fd >= 0;
    pthread_mutex_unlock(&bench);
    pthread_t t;
    if (fd >= 0) {
        CHECK(!pthread_create(&t, NULL, receiver_leaves, (void *)(intptr_t)fd));
        pthread_detach(t);
    }
}
static void receiver_starts(void) {
    int fd = to_socket("airplay_socket_server");
    pthread_mutex_lock(&bench);
    starts++;
    if (leaving) { /* the port is still the last one's: it cannot listen, and goes */
        pthread_mutex_unlock(&bench);
        close(fd);
        return;
    }
    started_at = now();
    receiver = fd;
    snprintf(advertised, sizeof(advertised), "%s", net_address);
    bool alone = !net_address[0];
    pthread_mutex_unlock(&bench);
    if (alone) /* FATAL: Could not establish mDNS advertisement! */
        receiver_goes(true);
}
static bool reachable(void) { /* a phone finds it where it says it is */
    pthread_mutex_lock(&bench);
    bool yes = receiver >= 0 && net_address[0] && !strcmp(advertised, net_address);
    pthread_mutex_unlock(&bench);
    return yes;
}

/* --- sys_server --- */
static void *daemon_runs(void *arg) {
    int fd = *(int *)arg;
    for (;;) {
        int c = accept(fd, NULL, NULL);
        char m[256] = "";
        ssize_t n = recv(c, m, sizeof(m) - 1, 0);
        if (n > 0) {
            if (!strncmp(m, "SHAIRPORT:TURN_ON:", 18))
                receiver_starts();
            else if (!strcmp(m, "SHAIRPORT:TURN_OFF")) {
                pthread_mutex_lock(&bench);
                stops++;
                pthread_mutex_unlock(&bench);
                receiver_asked_to_go();
            }
            CHECK(send(c, "OK", 3, MSG_NOSIGNAL) == 3);
        }
        close(c);
    }
    return NULL;
}
static void notice(const char *m) { /* as sys_server pushes one */
    int fd = to_socket("sys_client");
    CHECK(fd >= 0);
    CHECK(send(fd, m, strlen(m) + 1, MSG_NOSIGNAL) == (ssize_t)strlen(m) + 1);
    char answer[2];
    CHECK(recv(fd, answer, 2, 0) == 2); /* so it has been heard */
    close(fd);
}
#define DROPPED "WIFI:STATUS:DISCONNECTED:aa:bb:cc:dd:ee:ff:reason=3"
#define JOINED "WIFI:STATUS:COMPLETED:aa:bb:cc:dd:ee:ff"
static int others;
static void other_listener(const char *m) { (void)m; pthread_mutex_lock(&bench); others++; pthread_mutex_unlock(&bench); }

static void network(void) {
    /* On, on a network: started once, and left alone. */
    net("10.0.0.2");
    airplay_set_enabled(true);
    UNTIL(airplay_running() && reachable(), 1000);
    rest(1500);
    CHECK(count(&starts) == 1 && count(&stops) == 0);

    /* Other listeners go on hearing theirs. */
    int before = count(&others);
    notice("BT:CODEC AA:AA:AA:00:00:01 Playback AAC");
    CHECK(count(&others) == before + 1 && airplay_running());

    /* The network goes: stopped, the switch as it was. It comes back, at the same address: there again. */
    notice(DROPPED);
    UNTIL(!runs() && !airplay_running(), 1000);
    CHECK(airplay_get_enabled() && count(&stops) == 1);
    rest(1300);
    CHECK(count(&starts) == 1); /* the address is still there, the link is not */
    notice(JOINED);
    UNTIL(airplay_running() && reachable(), 1000);
    CHECK(count(&starts) == 2);

    /* Another network, whose address is another. */
    notice(DROPPED);
    net("");
    UNTIL(!runs(), 1000);
    net("10.0.9.9");
    notice(JOINED);
    UNTIL(reachable(), 1000);

    /* A new address nobody spoke of: one start, once the last one is out of the way, and it is let be. */
    rest(1000);
    int had = count(&starts);
    net("10.0.9.12");
    UNTIL(airplay_running() && reachable(), 3500);
    rest(1500);
    CHECK(count(&starts) == had + 1 && airplay_running() && reachable());

    /* Switched off and straight on again: the same. */
    airplay_set_enabled(false);
    UNTIL(!runs(), 1000);
    airplay_set_enabled(true);
    UNTIL(airplay_running() && reachable(), 2500);
    rest(1500);
    CHECK(count(&starts) == had + 2 && airplay_running() && reachable());

    /* The address gone with no word either, and back. */
    net("");
    UNTIL(!runs() && !airplay_running(), 2500);
    int n = count(&starts);
    rest(1500);
    CHECK(count(&starts) == n); /* it would only have gone again */
    net("10.0.9.12");
    UNTIL(airplay_running() && reachable(), 2500);

    /* It goes by itself, with a word and without: said to be down at once, and started again after 5 s. */
    for (int word = 1; word >= 0; word--) {
        n = count(&starts);
        text("TITLE", "Angel");
        long gone = now();
        receiver_goes(word);
        UNTIL(!airplay_running(), 500);
        UNTIL(airplay_running() && reachable(), 7000);
        CHECK(count(&starts) == n + 1);
        CHECK(started_at - gone >= 4900 && started_at - gone < 6500);
        airplay_state_t s;
        airplay_get_state(&s);
        CHECK(!s.title[0] && !s.connected);
    }

    /* Gone, and the network joined afresh before the 5 s: no reason to wait. */
    receiver_goes(true);
    UNTIL(!airplay_running(), 500);
    notice(JOINED);
    UNTIL(airplay_running() && reachable(), 1000);

    /* Switched off: off, and nothing brings it back. */
    receiver_goes(true);
    airplay_set_enabled(false);
    UNTIL(!runs() && !airplay_running() && !airplay_get_enabled(), 1000);
    n = count(&starts);
    notice(DROPPED);
    notice(JOINED);
    rest(5500);
    CHECK(count(&starts) == n);

    /* Switched on with no network, after a drop: it waits for one. */
    notice(DROPPED);
    net("");
    airplay_set_enabled(true);
    rest(1200);
    CHECK(count(&starts) == n && !airplay_running() && airplay_get_enabled());
    net("10.0.0.2");
    notice(JOINED);
    UNTIL(airplay_running() && reachable(), 1000);

    /* A drop whose end was never heard of: the switch, off and on, looks for itself. */
    notice(DROPPED);
    UNTIL(!runs(), 1000);
    airplay_set_enabled(false);
    airplay_set_enabled(true);
    UNTIL(airplay_running() && reachable(), 1500);
}

/* --- covers --- */
static void writes(const char *name, const char *ending, const char *what) { /* one cover, as shairport writes it */
    char command[600], path[400];
    snprintf(command, sizeof(command), "rm -rf '%s'/*.%s", root, ending);
    CHECK(system(command) == 0);
    snprintf(path, sizeof(path), "%s/cover-%s.%s", root, name, ending);
    FILE *f = fopen(path, "w");
    fputs(what, f);
    fclose(f);
    says("AIRPLAY:COVER:/tmp/cover-%s.%s", name, ending);
}
static unsigned cover(void) { airplay_state_t s; airplay_get_state(&s); return s.cover; }
static bool cover_is(const char *what) { /* the picture there is to read */
    char path[400], got[64] = "";
    FILE *f = fopen(here(AIRPLAY_COVER_PATH, path), "r");
    if (!f)
        return !what;
    size_t n = fread(got, 1, sizeof(got) - 1, f);
    fclose(f);
    return what && n == strlen(what) && !strcmp(got, what);
}
static bool title_is(const char *t) { airplay_state_t s; airplay_get_state(&s); return !strcmp(s.title, t); }
static void covers(void) {
    net("10.0.0.2");
    airplay_set_enabled(true);
    UNTIL(airplay_running() && runs(), 1000);
    CHECK(!cover() && cover_is(NULL));

    /* The first song's. */
    says("AIRPLAY:CONNECT");
    text("ALBUM", "Mezzanine"), text("ARTIST", "Massive Attack"), text("TITLE", "Angel");
    unsigned serial = airplay_serial();
    writes("aa", "jpg", "one");
    UNTIL(cover(), 500);
    CHECK(cover_is("one") && airplay_serial() != serial);
    unsigned first = cover();

    /* The next one's: another picture, another number; the first was deleted under it. */
    text("ALBUM", "Protection"), text("TITLE", "Karmacoma");
    writes("bb", "jpg", "two");
    UNTIL(cover() != first, 500);
    CHECK(cover() && cover_is("two"));
    writes("cc", "png", "three");
    UNTIL(cover_is("three"), 500);
    unsigned third = cover();
    rest(3400);
    CHECK(cover() == third); /* its album came before it, and it stays */

    /* Another song of the same album, with no picture of its own: the album's stays. */
    text("TITLE", "Protection");
    rest(3400);
    CHECK(cover() == third && cover_is("three") && title_is("Protection"));

    /* The picture before the words, which some send. */
    writes("dd", "jpg", "four");
    text("ALBUM", "Blue Lines"), text("TITLE", "Safe from Harm");
    rest(3500);
    CHECK(cover() && cover_is("four"));

    /* An album with no picture: shairport says nothing, and the old one is not left up. */
    text("ALBUM", "Heligoland"), text("TITLE", "Splitting the Atom");
    CHECK(cover());
    UNTIL(!cover(), 4000);
    CHECK(cover_is(NULL) && title_is("Splitting the Atom"));

    /* The same an instant after a cover that was another album's: that one is spoken for. */
    text("ALBUM", "100th Window"), text("TITLE", "Future Proof");
    writes("dd", "jpg", "four again");
    text("ALBUM", "Heligoland"), text("TITLE", "Splitting the Atom");
    UNTIL(cover(), 500);
    UNTIL(!cover(), 4000);

    /* A file with nothing in it, one that is not there, and one that is not shairport's. */
    writes("ee", "jpg", "");
    says("AIRPLAY:COVER:/tmp/cover-ff.jpg");
    char other[400];
    FILE *f = fopen(here("/tmp/other.jpg", other), "w");
    fputs("mine", f), fclose(f);
    says("AIRPLAY:COVER:/tmp/other.jpg");
    says("AIRPLAY:COVER:/tmp/cover-/../other.jpg");
    text("TITLE", "Babel");
    UNTIL(title_is("Babel"), 500);
    CHECK(!cover() && cover_is(NULL) && access(other, F_OK) == 0);

    /* It says itself that there is none, and that the song has ended. */
    writes("gg", "jpg", "five");
    UNTIL(cover_is("five") && cover(), 500);
    says("AIRPLAY:NO_COVER");
    UNTIL(!cover(), 500);
    CHECK(cover_is(NULL) && title_is("Babel"));
    writes("hh", "jpg", "six");
    UNTIL(cover(), 500);
    says("AIRPLAY:OT_CLOSE");
    UNTIL(!cover() && title_is(""), 500);
    CHECK(cover_is(NULL));

    /* The receiver switched off takes it along. */
    text("TITLE", "Teardrop");
    writes("ii", "jpg", "seven");
    UNTIL(cover(), 500);
    airplay_set_enabled(false);
    UNTIL(!cover() && !runs(), 1500);
    CHECK(cover_is(NULL) && title_is(""));
}

int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    setvbuf(stdout, NULL, _IOLBF, 0);
    snprintf(root, sizeof(root), "%s", argv[1]);
    mkdir(root, 0755);
    struct sockaddr_un a = {.sun_family = AF_UNIX, .sun_path = "/var/run/sys_server"};
    static int fd;
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    t_unlink("/var/run/sys_server");
    CHECK(!t_bind(fd, (struct sockaddr *)&a, sizeof(a)) && !listen(fd, 8));
    pthread_t t;
    CHECK(!pthread_create(&t, NULL, daemon_runs, &fd));
    sysserver_listen(other_listener); /* bluetooth.c's, there first */
    if (!strcmp(argv[2], "network"))
        network();
    else
        covers();
    printf("airplay-returns-test: %s: %d checks passed\n", argv[2], checks);
    return 0;
}
