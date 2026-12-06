#ifndef OASIS_GLIBC216_COMPAT_H
#define OASIS_GLIBC216_COMPAT_H

/* The Surfans F28's glibc is 2.16 (D275); the rockbox toolchain's is 2.27, bridged to the other HiBys' 2.22 by Sonix's
 * glibc_compat.h. One function more stands between 2.22 and 2.16: clock_gettime, which glibc 2.17 moved from librt
 * into libc. Built against 2.27 a call asks for clock_gettime@GLIBC_2.17, which the F28's libc does not have, and the
 * program would not start. Asked of librt at GLIBC_2.2, where the F28's librt-2.16.so keeps it (and the toolchain's
 * librt still has it as its default), the same call works on both. Makefile.sonix's GLIBC=2.16 pulls this into every
 * unit, Sonix's included, with -include, and links -lrt.
 *
 * No #include may go in this file: it is read before the first line of every unit, before any feature-test macro
 * (glibc_compat.h says why). */
__asm__(".symver clock_gettime,clock_gettime@GLIBC_2.2");

#endif
