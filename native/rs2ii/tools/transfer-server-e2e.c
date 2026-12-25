/* Sonix's own wifitransfer.c, started and stopped on the PC (D480, D481). Built and run by transfer-server-e2e.sh, which gives
 * it a namespace of its own with the player's thttpd at /usr/bin/thttpd. What it would run is not run: execv is
 * e2e_execv, which notes which server was asked for and whether its 30-second limit is in it, and stands in for it with
 * a process of the same name. */
#include "src/system/net/wifitransfer.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "src/system/device/sysinfo.h"

static char work[256], card[300];
static int failed;
#define CHECK(what, ok) do { int good = (ok); printf("%s %s\n", good ? "ok  " : "FAIL", what); failed |= !good; } while (0)

/* What wifitransfer.c asks of the rest of Sonix. Oasis mounts the card itself, so Sonix's storage names none. */
const char *storage_sd_root(void) { return ""; }
const sysinfo_model_t *sysinfo_model(void) { return NULL; }
void logging_child_stdio(void) {}
const char *tr(const char *s) { return s; }
const char *lang_current(void) { return "test"; }
bool mdns_start(const char *name, int port) { return name && port; }
void mdns_stop(void) {}
bool mdns_running(void) { return false; }
void mdns_hostname(char *out, int size) { if (size) *out = 0; }
bool wifi_interface_address(char *out, int size) { if (size) *out = 0; return false; }

static char *in_work(const char *name) {
    static char path[4][600];
    static int n;
    n = (n + 1) % 4;
    snprintf(path[n], sizeof(path[n]), "%s/%s", work, name);
    return path[n];
}
static int same(const char *a, const char *b) {
    FILE *x = fopen(a, "rb"), *y = fopen(b, "rb");
    int p = 0, q = 0;
    while (x && y && p == q && p != EOF)
        p = fgetc(x), q = fgetc(y);
    int is = x && y && p == q;
    if (x) fclose(x);
    if (y) fclose(y);
    return is;
}
static pid_t stand_in(const char *name, void (*body)(void)) { /* back once it goes by that name, as a real one does at once */
    int named[2];
    if (pipe(named))
        exit(2);
    pid_t pid = fork();
    if (!pid) {
        prctl(PR_SET_NAME, name);
        close(named[0]);
        close(named[1]);
        if (body)
            body();
        else
            sleep(40);
        _exit(0);
    }
    char none;
    close(named[1]);
    if (read(named[0], &none, 1)) /* the end of it: the child has closed its own */
        exit(2);
    close(named[0]);
    return pid;
}
int e2e_execv(const char *path, char *const argv[]) {
    const char *name = strrchr(path, '/') + 1;
    if (!strcmp(name, "thttpd")) {
        FILE *f = fopen(in_work("servers"), "a");
        fprintf(f, "%s %s\n", path, same(path, "/usr/bin/thttpd") ? "limited" : "unlimited");
        fclose(f);
        pid_t pid = stand_in("thttpd", NULL);
        f = fopen(in_work("pids"), "a");
        fprintf(f, "%d\n", (int)pid);
        fclose(f);
        _exit(0);
    }
    if (!strcmp(name, "killall")) {
        FILE *f = strcmp(argv[1], "thttpd") ? NULL : fopen(in_work("pids"), "r");
        for (int pid; f && fscanf(f, "%d", &pid) == 1;)
            kill(pid, SIGTERM);
        if (f)
            unlink(in_work("pids"));
        _exit(0);
    }
    extern char **environ;
    return execve(path, argv, environ);
}

static void leave(const char *name) {
    char path[600];
    snprintf(path, sizeof(path), "%s/%s", card, name);
    FILE *f = fopen(path, "w");
    fputs("x", f);
    fclose(f);
}
static int there(const char *name) {
    char path[600];
    snprintf(path, sizeof(path), "%s/%s", card, name);
    return !access(path, F_OK);
}
static pid_t servers[2];
static void reap_servers(void) { /* ended ones would else still be found by their name */
    for (int i = 0; i < 2; i++)
        if (servers[i] > 0)
            waitpid(servers[i], NULL, 0);
    servers[0] = servers[1] = 0;
}
static int running(void) { /* asked past wifitransfer_running()'s one-second memory */
    int up = 0;
    FILE *f = fopen(in_work("pids"), "r");
    for (int pid; f && up < 2 && fscanf(f, "%d", &pid) == 1;)
        servers[up++] = pid;
    if (f)
        fclose(f);
    return up;
}
#define WAIT(ms, until) for (int t_ = 0; t_ < (ms) && !(until); t_ += 20) usleep(20 * 1000)

/* An upload whose file is all there as the page is left: moved into place a moment later, as upload.cgi does. */
static void finishing(void) {
    char from[600], to[600];
    snprintf(from, sizeof(from), "%s/cgicDONE03", card);
    snprintf(to, sizeof(to), "%s/book.m4b", card);
    usleep(300 * 1000);
    rename(from, to);
}
static void uploading(void) { sleep(30); }
/* One whose sender has gone (D481), as HiBy's upload.cgi is then: its file open, going round. */
static void stuck(void) {
    char path[600];
    snprintf(path, sizeof(path), "%s/cgicSTUK05", card);
    FILE *f = fopen(path, "w");
    fputs("half", f);
    fflush(f);
    for (volatile unsigned n = 0;; n++)
        ;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc != 2)
        return 2;
    prctl(PR_SET_CHILD_SUBREAPER, 1);
    snprintf(work, sizeof(work), "%s", argv[1]);
    snprintf(card, sizeof(card), "%s/card", work);
    mkdir(card, 0755);
#ifdef WIFITRANSFER_HAS_CARD_ROOT
    wifitransfer_set_card_root(card);
#endif
    leave("cgic7CAu0c");
    leave("Song.flac");
    wifitransfer_set_enabled(true);
    WAIT(5000, running() == 2);
    CHECK("both servers are started", running() == 2);
    char line[600];
    int limited = 0, unlimited = 0;
    FILE *f = fopen(in_work("servers"), "r");
    while (f && fgets(line, sizeof(line), f)) {
        limited += strstr(line, " limited") != NULL;
        unlimited += strstr(line, " unlimited") != NULL;
    }
    if (f)
        fclose(f);
    CHECK("neither ends an upload after 30 seconds", !limited && unlimited == 2);
    CHECK("an earlier upload's leftover is gone at the start", !there("cgic7CAu0c"));

    leave("cgicBBBB02");
    leave("cgicDONE03");
    pid_t upload = stand_in("upload", finishing);
    wifitransfer_set_enabled(false);
#ifdef WIFITRANSFER_HAS_CARD_ROOT /* the switch used again while the server is still being ended: the screen does not wait */
    usleep(100 * 1000);
    struct timespec asked, answered;
    clock_gettime(CLOCK_MONOTONIC, &asked);
    wifitransfer_set_card_root(card);
    clock_gettime(CLOCK_MONOTONIC, &answered);
    long ms = (answered.tv_sec - asked.tv_sec) * 1000 + (answered.tv_nsec - asked.tv_nsec) / 1000000;
    CHECK("the card named again does not wait for the server", ms < 50 && there("cgicDONE03"));
#endif
    WAIT(5000, !running() && !there("cgicBBBB02") && !there("cgicDONE03"));
    CHECK("the servers are ended", !running());
    reap_servers();
    CHECK("a cut-off upload's leftover is gone at the end", !there("cgicBBBB02"));
    waitpid(upload, NULL, 0);
    CHECK("an upload that was all there is kept", there("book.m4b"));

    /* The server gone while its upload goes on: put back, and the upload's file left to it. */
    wifitransfer_set_enabled(true);
    WAIT(5000, running() == 2);
    leave("cgicCCCC04");
    upload = stand_in("upload", uploading);
    for (int i = 0; i < 2; i++)
        if (servers[i] > 0)
            kill(servers[i], SIGTERM);
    reap_servers();
    unlink(in_work("pids"));
    wifitransfer_watchdog();
    WAIT(5000, running() == 2);
    CHECK("the watchdog puts the servers back", running() == 2);
    CHECK("an upload still going keeps its file", there("cgicCCCC04"));

    /* An upload cancelled in the browser: ended by the watchdog, which the open page calls once a second. */
    pid_t cancelled = stand_in("upload", stuck);
    int gone = 0;
    WAIT(2000, there("cgicSTUK05"));
    for (int i = 0; i < 24 && !gone; i++) {
        usleep(500 * 1000);
        wifitransfer_watchdog();
        gone = waitpid(cancelled, NULL, WNOHANG) == cancelled;
    }
    CHECK("a cancelled upload's program is ended", gone);
    CHECK("and its file is gone at once", !there("cgicSTUK05"));
    CHECK("with the upload that only waits left alone", !waitpid(upload, NULL, WNOHANG) && there("cgicCCCC04"));
    if (!gone) {
        kill(cancelled, SIGKILL);
        waitpid(cancelled, NULL, 0);
    }
    kill(upload, SIGKILL);
    waitpid(upload, NULL, 0);
    wifitransfer_set_enabled(false);
    WAIT(5000, !running() && !there("cgicCCCC04"));
    CHECK("and it is gone with the server", !there("cgicCCCC04"));
    CHECK("the card's own files are as they were", there("Song.flac") && there("book.m4b"));
    CHECK("no copy of the server is left behind", access("/tmp/sonix-thttpd", F_OK) != 0);
    puts(failed ? "TRANSFER_E2E_FAILED" : "TRANSFER_E2E_OK");
    return failed;
}
