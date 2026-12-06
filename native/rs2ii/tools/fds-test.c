/* fds.c on its own (D160): a file opened as Sonix's decoders open a track reaches a program started
 * after it, until fds_kept_from_children() has run; stdin, stdout and stderr still do. Built and run by
 * tools/asan-check.sh. */
#include "../src/fds.h"
#include <assert.h>
#include <stdbool.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

/* Whether a program started now has fd open: sh, asked to look in its own /proc. */
static bool child_has(int fd) {
    char test[64];
    snprintf(test, sizeof(test), "[ -e /proc/self/fd/%d ]", fd);
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        execl("/bin/sh", "sh", "-c", test, (char *)NULL);
        _exit(127);
    }
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) != 127);
    return WEXITSTATUS(status) == 0;
}
int main(void) {
    int track = open("/proc/self/exe", O_RDONLY); /* no O_CLOEXEC, as a decoder's fopen */
    FILE *also = fopen("/proc/self/exe", "r");
    assert(track > 2 && also);
    int other = fileno(also);
    assert(child_has(track) && child_has(other)); /* the leak, as it was */
    fds_kept_from_children();
    assert(!child_has(track) && !child_has(other));
    assert(child_has(1) && child_has(2)); /* what a child is meant to have */
    char byte;
    assert(read(track, &byte, 1) == 1); /* still open here */
    fclose(also);
    close(track);
    puts("fds: all as they should be");
    return 0;
}
