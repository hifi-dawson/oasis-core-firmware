/* The tidy after a put-back (card_tidy.c, D293, D311) as three starts in a row would run it, on the PC: the folders it
 * opens and its time, the caches dropped before each (run as root in WSL). With tidy-card.sh's card, shaped as the
 * RS2 II's (five backups, 26 folders in Oasis Backups):
 *
 *   cc -O2 -I src tools/pc-timing/tidy-time.c src/card_tidy.c -Wl,--wrap=opendir -o /tmp/tidy-time
 *   bash tools/pc-timing/tidy-card.sh /tmp/tidy-card && /tmp/tidy-time /tmp/tidy-card */
#include "card_tidy.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static int opened;
DIR *__real_opendir(const char *path);
DIR *__wrap_opendir(const char *path) {
    opened++;
    return __real_opendir(path);
}
static long long now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
}
int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: tidy-time CARD\n");
        return 64;
    }
    for (int start = 1; start <= 3; start++) {
        if (system("sync; echo 3 > /proc/sys/vm/drop_caches"))
            fprintf(stderr, "caches not dropped: not root?\n");
        opened = 0;
        long long t = now_us();
        int gone = card_tidy(argv[1]);
        printf("TIDY start=%d taken=%d folders=%d us=%lld\n", start, gone, opened, now_us() - t);
    }
    return 0;
}
