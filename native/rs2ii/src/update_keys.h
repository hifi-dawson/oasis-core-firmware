#ifndef OASIS_UPDATE_KEYS_H
#define OASIS_UPDATE_KEYS_H
/* The keys an update file may be signed with (D315): the public halves, Ed25519, 32 bytes each. No private half is in
 * this repository or on a player. `tools/update_file.py public <key>` prints a key's public half in this form.
 *
 * The production key is the user's: made by them with `tools/update_file.py keygen` on 2026-12-04 and kept with the
 * other production keys (`%APPDATA%\HiFi Oasis Keys\production\firmware-update.private`) and their backup. No session
 * reads it. Its public half is OASIS_PRODUCTION_KEY below, base64 MCBgqO2bc9j1pUgY1Pxk5/CBDHV139I7Xq/VW13lUO0=, the
 * same key the apps' FirmwareFeed and the update service's mirror trust for the feed. A release build trusts it alone;
 * without it here a release does not compile. A second production key can go beside it before the first is retired,
 * so that no player is stranded.
 *
 * The development key is on the build PC (`%APPDATA%\HiFi Oasis Keys\development`), made there at the user's word on
 * 2026-11-26, and session.py update-file signs with it. Only builds from an untagged commit trust it, beside the
 * production key, so a player running a release never takes a development build's file. */
#include "version.h"
typedef struct {
    const char *name;
    unsigned char key[32];
} OasisUpdateKey;

#define OASIS_PRODUCTION_KEY {0x30, 0x20, 0x60, 0xa8, 0xed, 0x9b, 0x73, 0xd8, 0xf5, 0xa5, 0x48, 0x18, 0xd4, 0xfc, 0x64, 0xe7, \
                              0xf0, 0x81, 0x0c, 0x75, 0x75, 0xdf, 0xd2, 0x3b, 0x5e, 0xaf, 0xd5, 0x5b, 0x5d, 0xe5, 0x50, 0xed}

#if OASIS_RELEASE && !defined(OASIS_PRODUCTION_KEY)
#error "A release build needs the production key's public half in update_keys.h (D315)"
#endif

static const OasisUpdateKey OASIS_UPDATE_KEYS[] = {
#ifdef OASIS_PRODUCTION_KEY
    {"production", OASIS_PRODUCTION_KEY},
#endif
#if !OASIS_RELEASE
    {"development", {0x24, 0x92, 0xc6, 0x8a, 0xb5, 0x9b, 0x5c, 0x18, 0x43, 0xff, 0x90, 0x4e, 0x6b, 0xc8, 0x9d, 0xa0,
                     0x2b, 0xef, 0x14, 0x85, 0x08, 0x9a, 0x4b, 0x4c, 0x42, 0xfb, 0x2e, 0xf1, 0x7f, 0x3f, 0x31, 0xe7}},
#endif
};
#define OASIS_UPDATE_KEY_COUNT (int)(sizeof(OASIS_UPDATE_KEYS) / sizeof(OASIS_UPDATE_KEYS[0]))
#endif
