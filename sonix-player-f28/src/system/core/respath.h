#ifndef RESPATH_H
#define RESPATH_H

// Root of the resource tree. Absolute on the device, relative to the working
// directory on the host. The Makefile's RESOURCE_DIR= overrides it for a build
// that runs from the card (the M1 Plus behind its launcher, M1PLUS.md).
#ifndef RESOURCE_DIR
#ifdef HOST_BUILD
#define RESOURCE_DIR "usr/resource"
#else
#define RESOURCE_DIR "/usr/resource"
#endif
#endif

#define SONIX_RESOURCE_DIR RESOURCE_DIR "/sonix"

#endif /* RESPATH_H */
