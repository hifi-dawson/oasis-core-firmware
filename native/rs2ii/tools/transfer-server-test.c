/* Wi-Fi transfer's server without its time limit, and the upload's leftovers (D480), and the end of an upload whose sender
 * has gone (D481): the fork's transferserver.c.
 *
 *   transfer-server-test DIR [THTTPD...]
 *
 * SonixOS's thttpd 2.29 ends every program it runs after 30 seconds (cgi_kill), an upload among them. A made-up MIPS
 * program with the same calls is lifted here, and ones that are not quite it are refused; each THTTPD given is a real
 * one, lifted where it has the limit and left alone where it has none (HiBy's 2.27, Shanling's). DIR is made anew. */
#include "src/system/net/transferserver.h"

#include <assert.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define SIZE 0x1000
#define BASE 0x400000u
#define JR_RA 0x03e00008u

static void put(unsigned char *p, uint32_t w) {
    for (int i = 0; i < 4; i++)
        p[i] = (unsigned char)(w >> (8 * i));
}
static uint32_t get(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* A call of tmr_create as gcc lays it out: lui a1; lw gp; li a3,30000; addiu a1; sw zero,16(sp). */
static void call(unsigned char *elf, unsigned at, uint32_t function) {
    put(elf + at, 0x3c050000u | ((function + 0x8000u) >> 16));
    put(elf + at + 4, 0x8fbc0038u);
    put(elf + at + 8, 0x24077530u);
    put(elf + at + 12, 0x24a50000u | (function & 0xffffu));
    put(elf + at + 16, 0xafa00010u);
}
static void function_at(unsigned char *elf, unsigned at) {
    put(elf + at, 0x3c1c0042u);      /* lui gp */
    put(elf + at + 4, 0x27bdffd8u);  /* addiu sp,sp,-40 */
    put(elf + at + 24, 0x24050002u); /* li a1,2: SIGINT */
}
static void made(unsigned char *elf, uint32_t base) {
    memset(elf, 0, SIZE);
    memcpy(elf, "\177ELF\1\1\1", 7);
    elf[16] = 2;            /* a program */
    elf[18] = 8;            /* MIPS */
    put(elf + 28, 52);      /* one program header, straight after */
    elf[42] = 32;
    elf[44] = 1;
    put(elf + 52, 1);       /* PT_LOAD, the whole file at base */
    put(elf + 60, base);
    put(elf + 68, SIZE);
    put(elf + 72, SIZE);
    function_at(elf, 0x200);
    call(elf, 0x400, base + 0x200);
    call(elf, 0x500, base + 0x200);
    strcpy((char *)elf + 0x800, "tmr_create(cgi_kill child) failed");
}
/* Only cgi_kill's first two words may differ. */
static void lifted_only(const unsigned char *was, const unsigned char *now, size_t size, size_t at) {
    assert(get(now + at) == JR_RA && get(now + at + 4) == 0);
    assert(!memcmp(was, now, at) && !memcmp(was + at + 8, now + at + 8, size - at - 8));
}
static void refused(unsigned char *elf, int want) {
    static unsigned char was[SIZE];
    memcpy(was, elf, SIZE);
    assert(transferserver_lift(elf, SIZE) == want);
    assert(!memcmp(was, elf, SIZE)); /* left as it was */
}

static void lift(void) {
    static unsigned char elf[SIZE], was[SIZE];
    made(elf, BASE);
    memcpy(was, elf, SIZE);
    assert(transferserver_lift(elf, SIZE) == 1);
    lifted_only(was, elf, SIZE, 0x200);

    made(elf, 0x408f00); /* an address whose low half is negative */
    memcpy(was, elf, SIZE);
    assert(transferserver_lift(elf, SIZE) == 1);
    lifted_only(was, elf, SIZE, 0x200);

    made(elf, BASE); /* no limit in it: HiBy's own */
    elf[0x80b] = 'x';
    refused(elf, 0);
    made(elf, BASE); /* one call, where there are two */
    put(elf + 0x508, 0);
    refused(elf, -1);
    made(elf, BASE); /* a third */
    call(elf, 0x600, BASE + 0x200);
    refused(elf, -1);
    made(elf, BASE); /* two functions */
    call(elf, 0x500, BASE + 0x300);
    refused(elf, -1);
    made(elf, BASE); /* a function that is not in the file */
    call(elf, 0x400, BASE + SIZE);
    call(elf, 0x500, BASE + SIZE);
    refused(elf, -1);
    made(elf, BASE); /* one that sends no SIGINT */
    put(elf + 0x200 + 24, 0);
    refused(elf, -1);
    made(elf, BASE); /* one that does not begin as a function */
    put(elf + 0x204, 0);
    refused(elf, -1);
    made(elf, BASE); /* another machine's */
    elf[18] = 40;
    refused(elf, -1);
    made(elf, BASE); /* program headers past the end */
    put(elf + 28, 0xfffffff0u);
    refused(elf, -1);
    made(elf, BASE);
    for (size_t n = 0; n < SIZE; n += 7) { /* cut short anywhere: read no further than it goes */
        unsigned char *part = malloc(n ? n : 1);
        assert(part);
        memcpy(part, elf, n);
        assert(transferserver_lift(part, n) <= 0 || n > 0x514);
        free(part);
    }
}

static unsigned char *whole(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    unsigned char *b = malloc(1 << 20);
    assert(b);
    *size = fread(b, 1, 1 << 20, f);
    fclose(f);
    return b;
}
static void write_file(const char *path, const void *bytes, size_t size) {
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(bytes, 1, size, f) == size && !fclose(f));
}

static void program(const char *dir) {
    static unsigned char elf[SIZE];
    char firmware[512], copy[512], blocked[512];
    size_t size;
    snprintf(firmware, sizeof(firmware), "%s/thttpd", dir);
    snprintf(copy, sizeof(copy), "%s/own/thttpd", dir); /* its folder is not there yet */
    made(elf, BASE);
    write_file(firmware, elf, SIZE);
    for (int again = 0; again < 2; again++) { /* a second start finds the first one's copy */
        assert(!strcmp(transferserver_program(firmware, copy), copy));
        unsigned char *b = whole(copy, &size);
        assert(b && size == SIZE);
        lifted_only(elf, b, SIZE, 0x200);
        free(b);
        struct stat st;
        assert(!stat(copy, &st) && (st.st_mode & 07777) == 0755);
    }
    unsigned char *b = whole(firmware, &size); /* the firmware's own is only read */
    assert(b && size == SIZE && !memcmp(b, elf, SIZE));
    free(b);

    /* Where it cannot be written, and where there is nothing to lift or it is not known, the firmware's own. */
    snprintf(blocked, sizeof(blocked), "%s/thttpd/thttpd", dir);
    assert(!strcmp(transferserver_program(firmware, blocked), firmware));
    put(elf + 0x508, 0);
    write_file(firmware, elf, SIZE);
    assert(!strcmp(transferserver_program(firmware, copy), firmware) && access(copy, F_OK));
    elf[0x80b] = 'x';
    write_file(firmware, elf, SIZE);
    assert(!strcmp(transferserver_program(firmware, copy), firmware) && access(copy, F_OK));
    unlink(firmware);
    assert(!strcmp(transferserver_program(firmware, copy), firmware));
}

static void sweep(const char *dir) {
    static const char *const kept[] = {"cgicAbC12", "cgicAbC1234", "cgicAbC12.", "cgic-bC123", "cgicAbC1.m", "xcgicAbC123",
                                       "CGICAbC123", "cgic", "Music.flac", "Music/cgicAbC123"};
    char card[512], path[1024];
    snprintf(card, sizeof(card), "%s/card", dir);
    assert(!mkdir(card, 0755));
    snprintf(path, sizeof(path), "%s/Music", card);
    assert(!mkdir(path, 0755));
    snprintf(path, sizeof(path), "%s/cgicFolder", card); /* a folder of just such a name */
    assert(!mkdir(path, 0755));
    snprintf(path, sizeof(path), "%s/cgicLinked", card);
    assert(!symlink("Music.flac", path));
    for (unsigned i = 0; i < sizeof(kept) / sizeof(*kept); i++) {
        snprintf(path, sizeof(path), "%s/%s", card, kept[i]);
        write_file(path, "x", 1);
    }
    static const char *const left[] = {"cgic7CAu0c", "cgicc9RNhM", "cgicgIcZjX", "cgicJc6AMy", "cgicRvJRHJ"}; /* the issue's */
    for (unsigned i = 0; i < sizeof(left) / sizeof(*left); i++) {
        snprintf(path, sizeof(path), "%s/%s", card, left[i]);
        write_file(path, "x", 1);
    }
    assert(transferserver_sweep(card) == 5);
    for (unsigned i = 0; i < sizeof(left) / sizeof(*left); i++) {
        snprintf(path, sizeof(path), "%s/%s", card, left[i]);
        assert(access(path, F_OK));
    }
    struct stat st;
    for (unsigned i = 0; i < sizeof(kept) / sizeof(*kept); i++) {
        snprintf(path, sizeof(path), "%s/%s", card, kept[i]);
        assert(!lstat(path, &st));
    }
    snprintf(path, sizeof(path), "%s/cgicFolder", card);
    assert(!lstat(path, &st));
    snprintf(path, sizeof(path), "%s/cgicLinked", card);
    assert(!lstat(path, &st));
    assert(transferserver_sweep(card) == 0);
    snprintf(path, sizeof(path), "%s/no-card", dir);
    assert(transferserver_sweep(path) == 0 && transferserver_sweep(NULL) == 0 && transferserver_sweep("") == 0);
}

/* HiBy's upload program with its sender gone goes round reading nothing, its file open and no longer growing; stand-ins
 * for it here, and for what must be let be. */
static long ms_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static void burn(long ms) {
    for (long until = ms_now() + ms; ms_now() < until;)
        ;
}
enum { SPINS, WAITS, GROWS };
static pid_t a_program(const char *name, const char *card, const char *file, int does) {
    pid_t pid = fork();
    assert(pid >= 0);
    if (pid)
        return pid;
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    prctl(PR_SET_NAME, name);
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s", card, file);
    FILE *f = fopen(path, "w");
    for (int i = 0; i < 100; i++) { /* 1.5 s of coming in, at work */
        fputs("some of it", f);
        fflush(f);
        burn(15);
    }
    for (;;) {
        if (does == WAITS)
            pause();
        burn(20);
        if (does == GROWS) {
            fputs("more", f);
            fflush(f);
        }
    }
}
static void stuck(const char *dir) {
    static const struct { const char *name, *file; int does, ends; } P[] = {
        {"upload", "cgicSPIN01", SPINS, 1}, {"upload.cgi", "cgicSPIN02", SPINS, 1},
        {"upload", "cgicWAIT03", WAITS, 0},       /* a sender that is slow, or paused: it waits, and costs nothing */
        {"upload.cgi", "cgicGROW04", GROWS, 0},   /* one still coming in */
        {"uploader", "cgicELSE05", SPINS, 0},     /* another program */
        {"upload", "Upload.flac", SPINS, 0},      /* not at such a file */
    };
    enum { N = sizeof(P) / sizeof(*P) };
    char card[512], path[1024];
    snprintf(card, sizeof(card), "%s/stuck", dir);
    assert(!mkdir(card, 0755));
    pid_t pid[N];
    for (int i = 0; i < N; i++)
        pid[i] = a_program(P[i].name, card, P[i].file, P[i].does);
    long began = ms_now(), first = 0;
    int ended = 0;
    while (ms_now() - began < 20000 && ended < 2) {
        ended += transferserver_end_stuck(card);
        if (ended && !first)
            first = ms_now() - began;
        usleep(250 * 1000);
    }
    assert(ended == 2);
    assert(first > 1500 + 3000); /* not at the first pause */
    for (long until = ms_now() + 7000; ms_now() < until; usleep(250 * 1000))
        assert(transferserver_end_stuck(card) == 0);
    for (int i = 0; i < N; i++) {
        int status = 0;
        assert((waitpid(pid[i], &status, WNOHANG) == pid[i]) == P[i].ends);
        assert(!P[i].ends || (WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL));
        snprintf(path, sizeof(path), "%s/%s", card, P[i].file);
        assert(!access(path, F_OK) == !P[i].ends); /* its file goes with it, and no other */
        if (!P[i].ends) {
            kill(pid[i], SIGKILL);
            waitpid(pid[i], NULL, 0);
        }
    }
    assert(transferserver_end_stuck(card) == 0 && transferserver_end_stuck(NULL) == 0);
}

int main(int argc, char **argv) {
    assert(argc > 1);
    lift();
    assert(!mkdir(argv[1], 0755));
    program(argv[1]);
    sweep(argv[1]);
    stuck(argv[1]);
    for (int i = 2; i < argc; i++) {
        size_t size;
        unsigned char *b = whole(argv[i], &size), *was = malloc(1 << 20);
        assert(b && was);
        memcpy(was, b, size);
        int marked = memmem(b, size, "cgi_kill child", 14) != NULL;
        assert(transferserver_lift(b, size) == marked);
        size_t changed = 0, first = 0;
        for (size_t k = 0; k < size; k++)
            if (b[k] != was[k] && !changed++)
                first = k & ~(size_t)3;
        assert(!marked || (lifted_only(was, b, size, first), 1));
        assert(marked || !changed);
        printf("TRANSFER_SERVER %s: %s\n", argv[i], marked ? "its limit lifted" : "no limit in it");
        free(was);
        free(b);
    }
    puts("TRANSFER_SERVER_OK");
    return 0;
}
