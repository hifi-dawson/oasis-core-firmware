#ifndef OASIS_DATA_ROOT_H
#define OASIS_DATA_ROOT_H
/* Where the player keeps its own data, with Oasis's folder under it when it runs alone (D72): /usr/data on every
 * HiBy so far; /data on the Surfans F28, which has no /usr/data and whose own build says so (Makefile.sonix's
 * GLIBC=2.16, D276). A build-wide string, so the paths made from it stay strings. */
#ifndef OASIS_DATA_ROOT
#define OASIS_DATA_ROOT "/usr/data"
#endif
#endif
