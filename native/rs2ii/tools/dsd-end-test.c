/* The end of a DSD file, on Sonix's own dsd.c (D488): every file ends, whatever its length, and gives what it holds.
 *
 * DoP carries two bytes of each channel a frame. A file with an odd number of bytes a channel has one over at its end,
 * and the reader went round for ever on it: a track that never ended, on a thread that kept the core to itself, until
 * the guardian killed the interface and the player restarted (oasis-core-firmware issue 27). The byte over is dropped,
 * as the way to PCM drops a tail shorter than a frame.
 *
 *   dsd-end-test FOLDER    FOLDER: where the made files go; each is removed again
 */
#define _GNU_SOURCE
#include "src/system/decode/dsd.h"
#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define BLOCK 4096
#define READ 32768 /* as many frames as the engine asks for at a time */
static int failed, checks;
static char path[512];

static void little(unsigned char *p, uint64_t v, int n) { for (int i = 0; i < n; i++) p[i] = (unsigned char)(v >> (8 * i)); }
static void big(unsigned char *p, uint64_t v, int n) { for (int i = 0; i < n; i++) p[i] = (unsigned char)(v >> (8 * (n - 1 - i))); }

/* What byte `i` of channel `c` is: never the same run twice in a block, and each channel its own. */
static unsigned char at(int c, uint64_t i) { return (unsigned char)((i * 31 + i / 251 + (uint64_t)c * 97) & 0xFF); }
static unsigned char turned(unsigned char v) {
    unsigned char r = 0;
    for (int b = 0; b < 8; b++) if (v >> b & 1) r |= (unsigned char)(0x80 >> b);
    return r;
}

static void make(bool dsf, int multiple, uint64_t bytes) {
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    uint32_t rate = 44100u * (uint32_t)multiple;
    if (dsf) {
        uint64_t blocks = (bytes + BLOCK - 1) / BLOCK;
        unsigned char h[92] = {0}, block[BLOCK];
        memcpy(h, "DSD ", 4); little(h + 4, 28, 8); little(h + 12, sizeof h + blocks * 2 * BLOCK, 8);
        memcpy(h + 28, "fmt ", 4); little(h + 32, 52, 8); little(h + 40, 1, 4); little(h + 48, 2, 4); little(h + 52, 2, 4);
        little(h + 56, rate, 4); little(h + 60, 1, 4); little(h + 64, bytes * 8, 8); little(h + 72, BLOCK, 4);
        memcpy(h + 80, "data", 4); little(h + 84, 12 + blocks * 2 * BLOCK, 8);
        fwrite(h, 1, sizeof h, f);
        for (uint64_t b = 0; b < blocks; b++)
            for (int c = 0; c < 2; c++) {
                for (int i = 0; i < BLOCK; i++) block[i] = b * BLOCK + (uint64_t)i < bytes ? at(c, b * BLOCK + (uint64_t)i) : 0;
                fwrite(block, 1, BLOCK, f);
            }
    } else {
        unsigned char h[74] = {0};
        memcpy(h, "FRM8", 4); big(h + 4, sizeof h - 12 + bytes * 2, 8); memcpy(h + 12, "DSD ", 4);
        memcpy(h + 16, "PROP", 4); big(h + 20, 34, 8); memcpy(h + 28, "SND ", 4);
        memcpy(h + 32, "FS  ", 4); big(h + 36, 4, 8); big(h + 44, rate, 4);
        memcpy(h + 48, "CHNL", 4); big(h + 52, 2, 8); big(h + 60, 2, 2);
        memcpy(h + 62, "DSD ", 4); big(h + 66, bytes * 2, 8);
        fwrite(h, 1, sizeof h, f);
        for (uint64_t i = 0; i < bytes; i++) { fputc(at(0, i), f); fputc(at(1, i), f); }
    }
    if (fclose(f)) { perror(path); exit(2); }
}

/* Reads to the end from output frame `from`. 0: it ended with every frame it says it has, each DoP word right. */
static int read_through(bool dsf, bool pcm, uint64_t from) {
    static int32_t out[READ * 2];
    dsd_file_t *d = dsd_open(path);
    if (!d) return 2;
    if (pcm && !dsd_to_pcm(d)) return 3;
    if (from && !dsd_seek(d, from)) return 4;
    uint64_t n = from, got;
    int bad = 0;
    while ((got = dsd_read(d, READ, out)) > 0) {
        for (uint64_t i = 0; !pcm && i < got; i++)
            for (int c = 0; c < 2; c++) {
                unsigned char hi = at(c, (n + i) * 2), lo = at(c, (n + i) * 2 + 1);
                if (dsf) hi = turned(hi), lo = turned(lo);
                uint32_t want = ((n + i - from) & 1 ? 0xFAu : 0x05u) << 24 | (uint32_t)hi << 16 | (uint32_t)lo << 8;
                bad += (uint32_t)out[i * 2 + (uint64_t)c] != want;
            }
        n += got;
    }
    if (n != dsd_total_frames(d)) bad = 5;
    dsd_close(d);
    return bad ? 5 : 0;
}

/* In a process of its own with an alarm: a reader that never ends is a check that failed, not a test that hangs. */
static void check(bool dsf, int multiple, uint64_t bytes, bool pcm, int from_end) {
    make(dsf, multiple, bytes);
    uint64_t frames = bytes / 2, from = from_end < 0 ? 0 : frames - (uint64_t)from_end;
    fflush(NULL);
    pid_t pid = fork();
    if (pid == 0) {
        signal(SIGALRM, SIG_DFL);
        alarm(2);
        _exit(read_through(dsf, pcm, from));
    }
    int status = 0;
    waitpid(pid, &status, 0);
    checks++;
    const char *what = WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM ? "never ended"
                       : !WIFEXITED(status)                              ? "crashed"
                       : WEXITSTATUS(status) == 5                        ? "gave the wrong frames"
                       : WEXITSTATUS(status)                             ? "was not opened"
                                                                         : NULL;
    if (what) {
        failed++;
        printf("FAIL %s DSD%d, %" PRIu64 " bytes a channel, %s%s: %s\n", dsf ? "dsf" : "dff", multiple, bytes,
               pcm ? "PCM" : "DoP", from ? ", moved near its end" : "", what);
    }
    unlink(path);
}

int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "usage: dsd-end-test FOLDER\n"); return 2; }
    snprintf(path, sizeof path, "%s/dsd-end-test-%d.bin", argv[1], (int)getpid());
    if (!freopen("/dev/null", "w", stderr)) return 2; /* the reader says what it opened */
    /* A pair over nothing, over a block, over a read; and one byte more than each, the last alone in its block. */
    static const uint64_t lengths[] = {2, 3, BLOCK, BLOCK + 1, 32768, 32769, 100000, 100001, 98303};
    for (int dsf = 0; dsf < 2; dsf++)
        for (int multiple = 64; multiple <= 256; multiple *= 2)
            for (size_t i = 0; i < sizeof lengths / sizeof *lengths; i++) check(dsf, multiple, lengths[i], false, -1);
    for (int dsf = 0; dsf < 2; dsf++) {
        for (int multiple = 64; multiple <= 256; multiple *= 2) check(dsf, multiple, 100001, true, -1);
        for (int odd = 0; odd < 2; odd++) { /* the bar moved to the very end, and to just before it */
            check(dsf, 128, 100000 + (uint64_t)odd, false, 0);
            check(dsf, 128, 100000 + (uint64_t)odd, false, 5);
        }
    }
    if (failed) { printf("OASIS_DSD_END_FAILED %d of %d\n", failed, checks); return 1; }
    printf("OASIS_DSD_END_OK %d\n", checks);
    return 0;
}
