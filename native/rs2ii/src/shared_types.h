/* A shared library's listener (D327): what its wire (shared_link.h) and the pages (shared_library.h) both speak of. */
#ifndef OASIS_SHARED_TYPES_H
#define OASIS_SHARED_TYPES_H
#include <stdbool.h>
#include <stddef.h>

#define SL_LIBRARIES 16
#define SL_NAME 96

/* How a call ended. */
enum {
    SL_OK,
    SL_STOPPED,     /* stop was set */
    SL_UNREACHABLE, /* no such host, refused, or silent */
    SL_UNPAIRED,    /* the library isn't paired with this listener (any more) */
    SL_REFUSED,     /* refused, with why */
    SL_DECLINED,    /* Don't Allow on the computer, or nobody answered */
    SL_MISMATCH,    /* the commitment, or the keys: something in between, or another computer */
    SL_MISSING,     /* not there */
    SL_FAILED,      /* it couldn't, with why */
    SL_BROKEN       /* not the protocol, or the connection ended */
};
typedef struct {
    char name[SL_NAME], app[16], edition[16], version[32];
    char library_id[96], library_name[SL_NAME]; /* the library's own, as sync.json's library.id */
    int tracks;                                 /* -1 when not said */
    bool browse, search, art, pick, estimate;
    char no_pick[16], no_pick_why[240]; /* pro, off, other, unknown; "" when it may, or when nothing was said */
} SlInfo;
typedef struct {
    int tracks, copy, remove, waiting, unknown;
    long long bytes, free, room, short_by; /* free, room: -1 when not said */
    bool fits;
} SlEstimate;

#endif
