/* Files kept from the programs Oasis starts (D160): see fds.h. */
#include "fds.h"
#include <dirent.h>
#include <fcntl.h>
#include <stdlib.h>

void fds_kept_from_children(void) {
    DIR *d = opendir("/proc/self/fd");
    if (!d)
        return;
    int own = dirfd(d);
    for (struct dirent *e; (e = readdir(d));) {
        int fd = atoi(e->d_name); /* "." and ".." read as 0, and are passed over with stdin */
        if (fd <= 2 || fd == own)
            continue; /* stdin, stdout and stderr are what a child is meant to have */
        int flags = fcntl(fd, F_GETFD);
        if (flags >= 0 && !(flags & FD_CLOEXEC))
            fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
    }
    closedir(d);
}
