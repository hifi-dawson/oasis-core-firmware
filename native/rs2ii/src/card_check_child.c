/* Check card's child: the checkers compiled into Oasis (vendor/README-card-check.md), run as if each were its own
 * program. Kept apart from card_check.c so that the rest is tried on the PC without them. */
#include "card_check.h"
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

int card_check_exfat_main(int argc, char **argv);
int card_check_fat_main(int argc, char **argv);

/* The child's own peak, said as it ends (the checkers end by exit() too): wait4's counts the pages it shared with Oasis
 * before the exec. */
static void say_peak(void) {
    FILE *f = fopen("/proc/self/status", "r");
    char line[200];
    long kb = -1;
    while (f && fgets(line, sizeof(line), f))
        if (sscanf(line, "VmHWM: %ld kB", &kb) == 1)
            break;
    if (f)
        fclose(f);
    printf("card-check peak %ld kB\n", kb);
    fflush(stdout);
}
int card_check_child_main(int argc, char **argv) {
    if (argc != 5 || strcmp(argv[1], "--card-check"))
        return 16; /* exfatprogs' word for a usage error, as fsck has it */
    bool exfat = !strcmp(argv[2], "exfat"), repair = !strcmp(argv[3], "repair");
    if ((!exfat && strcmp(argv[2], "fat")) || (!repair && strcmp(argv[3], "look")))
        return 16;
    char *args[6];
    int n = 0;
    args[n++] = exfat ? "fsck.exfat" : "fsck.fat";
    if (!repair)
        args[n++] = "-n";
    else if (exfat) {
        args[n++] = "-y";
        args[n++] = "-s"; /* orphaned clusters kept in LOST+FOUND, not freed */
    } else
        args[n++] = "-a"; /* 4.2's -a keeps lost chains as FSCK*.REC files (it sets salvage_files) */
    args[n++] = argv[4];
    args[n] = NULL;
    optind = 1; /* getopt from the start, as in a program of its own */
    atexit(say_peak);
    setvbuf(stdout, NULL, _IOLBF, 0);
    /* The memory it may use: what Oasis allowed, on top of its own size now, which counts Oasis's libraries and its
     * .bss as well as the checkers. Set by the system call itself, with the kernel's own struct of two unsigned longs:
     * glibc's setrlimit under 64-bit file offsets is setrlimit64, which the F28's glibc 2.16 lacks on MIPS. */
    const char *given = getenv("OASIS_CARD_CHECK_LIMIT");
    if (given && *given) {
        long own = -1;
        FILE *f = fopen("/proc/self/status", "r");
        char line[200];
        while (f && fgets(line, sizeof(line), f))
            if (sscanf(line, "VmSize: %ld kB", &own) == 1)
                break;
        if (f)
            fclose(f);
        unsigned long long most = strtoull(given, NULL, 10) + (own > 0 ? (unsigned long long)own * 1024 : 0);
        unsigned long r[2];
        r[0] = r[1] = most > (unsigned long long)LONG_MAX ? (unsigned long)LONG_MAX : (unsigned long)most;
        syscall(SYS_setrlimit, RLIMIT_AS, r);
        printf("card-check limit %llu kB, its own %ld kB\n", most / 1024, own);
    }
    /* Its own hold on the card for as long as it runs, so nothing mounts it meanwhile: fsck.fat opens it without O_EXCL.
     * Not for exfatprogs' repair, which holds it itself (O_RDWR | O_EXCL) and would find this hold in its way. */
    int hold = card_check_child_holds(exfat, repair) ? open(argv[4], O_RDONLY | O_EXCL | O_CLOEXEC) : -1;
    if (card_check_child_holds(exfat, repair) && hold < 0 && errno == EBUSY) {
        puts("card-check: the card is held elsewhere");
        return 32;
    }
    return exfat ? card_check_exfat_main(n, args) : card_check_fat_main(n, args);
}
