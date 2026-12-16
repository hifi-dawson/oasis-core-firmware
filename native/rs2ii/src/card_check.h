/* Check card: the microSD card in the player's own slot read through for damage by exfatprogs' fsck or dosfstools'
 * fsck.fat (vendor/, compiled in), and repaired only when the user says so. Plain C with no Sonix in it, so that it is
 * tried on the PC against a made-up /sys and damaged disk images (tools/card-check-test.c); session.c does the steps
 * around it at the top of a start, as it does for Format card (card_format.h, D292). Design:
 * docs/superpowers/specs/2026-12-16-card-repair-design.md. */
#ifndef OASIS_CARD_CHECK_H
#define OASIS_CARD_CHECK_H
#include "card_format.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Why a check or a repair is refused: Format card's reasons (CARD_FORMAT_*), and these. */
enum { CARD_CHECK_OTHER_FS = CARD_FORMAT_REASONS, CARD_CHECK_MEMORY, CARD_CHECK_BATTERY, CARD_CHECK_REASONS };
/* What is asked: a look that changes nothing, or a repair. */
enum { CARD_CHECK_LOOK, CARD_CHECK_REPAIR };
/* What the user is told. */
enum {
    CHECKED_FINE,
    CHECKED_FINE_UNEJECTED, /* the volume's dirty mark the only finding: taken out without ejecting, no damage */
    CHECKED_PROBLEMS,
    CHECKED_REPAIRED,       /* the look after a repair found nothing */
    CHECKED_LEFT,           /* the look after a repair still found some */
    CHECKED_UNREADABLE,     /* reads failed: the card may be failing */
    CHECKED_NO_MEMORY,
    CHECKED_UNFINISHED,     /* a repair's marker found at a start, its checker gone */
    CHECKED_BUSY,           /* it would not unmount, or something holds it: nothing ran */
    CHECKED_OUTCOMES
};
/* What the read-only watch makes of a card in use. */
enum { RO_WATCH_NONE, RO_WATCH_OFFER, RO_WATCH_LOCKED };

/* Left on the player's own storage before a repair unmounts the card, and taken away once it is mounted again. */
typedef struct {
    char cid[40];
    int fs;              /* CARD_FS_* */
    long long when;      /* seconds since 1970 */
    int pid;             /* the checker, 0 until it is started */
    long long pid_start; /* its start time in clock ticks since boot (/proc/<pid>/stat, field 22) */
} CardCheckMarker;

/* The memory a checker needs for a file system of `clusters` clusters whose FAT is `fat_bytes` (FAT32; 0 for exFAT). */
uint64_t card_check_estimate(int fs, uint64_t clusters, uint64_t fat_bytes);
/* The first partition's file system and size, from its boot sector, on fd (the whole disk, or one with no partition
 * table). False when it is neither exFAT nor FAT32. */
bool card_check_geometry(int fd, int *fs, uint64_t *clusters, uint64_t *fat_bytes);
/* Free memory in bytes: MemAvailable, or where the kernel has none (the F28's 3.10) MemFree + Buffers + Cached. 0 if
 * the file can't be read. */
uint64_t card_check_free(const char *meminfo_path);
/* Every guard, CARD_FORMAT_OK or why not, `detail` for the log: Format card's (but a card running Oasis, which a check
 * erases nothing of, and, for a look, a card that won't take writes), then the file system read from the card, the
 * memory, and for a repair the battery (`battery` -1 when not known) and the card taking writes. `*fs` is set to
 * CARD_FS_* when the card is read. */
int card_check_guards(const CardFormatPlaces *p, CardFormatCard *c, int mode, uint64_t free_bytes, int battery, bool cable,
                      int *fs, char *detail, size_t size);
/* A refusal at the top of the start, as the user is told it: busy, or CHECKED_OUTCOMES when it is said as a refusal. */
int card_check_refusal_outcome(int refused);

bool card_check_marker_write(const char *path, const CardCheckMarker *m); /* written, synced, its folder synced */
bool card_check_marker_read(const char *path, CardCheckMarker *m);
/* Whether the marker's checker still runs: that pid, started then, and a --card-check. `proc` is "/proc". */
bool card_check_marker_live(const CardCheckMarker *m, const char *proc);
/* Whether the marker is this card's: any other waits for its own card. */
bool card_check_marker_mine(const CardCheckMarker *m, const char *cid);
/* A process's start time (field 22 of <proc>/<pid>/stat), -1 if it can't be read. */
long long card_check_pid_start(const char *proc, int pid);

/* ---- The run ---- */

/* The child: argv "--card-check" exfat|fat look|repair <node>. Runs exfatprogs' fsck (-n, or -y -s) or fsck.fat (-n, or
 * -a) as if it were that program, and returns its exit code. In card_check_child.c, with the checkers. */
int card_check_child_main(int argc, char **argv);
/* `exe` run as that child, its output in `output_path`, allowed `limit` bytes of address space on top of its own size
 * as it starts (0: no limit; the child sets it, OASIS_CARD_CHECK_LIMIT). Waits for it to end, never
 * signalling it, and calls `beat` at least every 250 ms while it runs; `*pid` is set before the first beat. The wait
 * status, or -1 if it could not be started; `*peak_kb` (if not NULL) its largest resident size. */
int card_check_run(const char *exe, int fs, int mode, const char *node, uint64_t limit, const char *output_path, int *pid,
                   long *peak_kb, void (*beat)(void *), void *user);
/* A look's outcome (CHECKED_FINE to CHECKED_NO_MEMORY), from how the child ended and its output: "not ejected" only as
 * the checker says it (fsck.fat's dirty bit). Not from the mark Oasis reads itself: the M1 Plus's 5.10 exFAT leaves
 * VolumeDirty set after a clean unmount. */
int card_check_outcome(int fs, int status, const char *output);
/* What a repair is told as: the repair run's own outcome where it could not do its work (busy, reads failed, out of
 * memory), else the look after it. */
int card_check_after_repair(int repair_ran, int look_after);
/* Whether the child holds the card exclusively itself for the run: not where the checker does (exfatprogs, to repair),
 * as a second exclusive open is refused. */
static inline bool card_check_child_holds(bool exfat, bool repair) { return !(exfat && repair); }
/* The volume's own "not ejected" mark: exFAT's VolumeDirty, FAT32's dirty bit in the boot sector (both as Linux sets
 * them), for the log only. fd as for card_check_geometry. */
bool card_check_dirty(int fd);
/* The pieces a repair keeps, on the mounted card at `root`: LOST+FOUND/FILE*.CHK (exFAT), FSCK*.REC at the top (FAT). */
int card_check_rescued(const char *root, int fs);

/* The places a check uses, from the session's: Format card's refusal of a card the M1 Plus's Oasis came from left out
 * (a check erases nothing of it, copied to /tmp, D216), and for a look a card that refuses writes allowed. */
CardFormatPlaces card_check_places(const CardFormatPlaces *p, int mode);
/* The end of a checker's output, at most `most` bytes, as a string to free: what it is told by is at its end. NULL if
 * the file can't be read. */
char *card_check_output(const char *path, size_t most);

/* Whether the card mounted at `root` is read-only, by `mountinfo` (/proc/self/mountinfo): the mount's own options or
 * its file system's. 1 or 0; -1 when nothing is mounted there. statvfs() says only the mount's: on the R1's 4.4 kernel
 * an exFAT turned read-only on damage leaves the mount rw and its file system ro (read on the unit, 2026-12-16). */
int card_check_mount_ro(const char *mountinfo, const char *root);

/* What to do about a card in use: `rw_at_start` it was mounted to be written, `ro_now` it is read-only now, `disk_ro`
 * the disk's own /sys/block/<disk>/ro. */
int card_check_ro_watch(bool rw_at_start, bool ro_now, int disk_ro);

#endif
