#ifndef OASIS_BACKUP_H
#define OASIS_BACKUP_H
/* Backups of Oasis's settings, and the library if asked (D153): each a folder in "Oasis Backups" at the
 * top of the card, with a note of what it holds, so it can be copied to a computer or another card and
 * restored after another firmware, a new card or an erase. Restoring is staged and done at the next
 * start, before anything has the files open. Plain C; the databases are copied through SQLite in the
 * Sonix build, so a copy is whole even while the library has them open. */
#include <stdbool.h>
#include <stddef.h>
#include <time.h>

enum { BACKUP_MANUAL, BACKUP_DAILY, BACKUP_UPDATE, BACKUP_FIRMWARE, BACKUP_KINDS };

typedef struct {
    char name[80];   /* the folder's */
    char made[20];   /* "2026-11-06 16:30" */
    int kind;        /* BACKUP_* */
    bool library;    /* holds the library too */
    long long bytes;
    char device[24]; /* the player it was made on */
    char build[16];  /* the Oasis that made it */
} OasisBackup;

typedef struct {
    const char *player;        /* Oasis's own folder on the player: /usr/data/oasis */
    const char *device_config; /* SonixOS's settings beside it: /usr/data/device_config.ini */
    const char *card;          /* the card's root: /mnt/sd_0 */
    const char *device, *build;
} BackupPlaces;

#define BACKUP_FOLDER "Oasis Backups"

/* Made now, named for `now` and its kind; false, and nothing left half made, if it could not be. */
bool backup_make(const BackupPlaces *p, int kind, bool library, time_t now, char *name, size_t name_size);
/* The backups on the card, newest first. */
int backup_list(const BackupPlaces *p, OasisBackup *out, int max);
/* The newest made on this player (p->device), for a fresh start's offer (D172): 1, or 0 if there is none. */
int backup_newest_here(const BackupPlaces *p, OasisBackup *out);
/* Only the newest `keep` of a kind are kept. */
void backup_prune(const BackupPlaces *p, int kind, int keep);
bool backup_delete(const BackupPlaces *p, const char *name);
/* Whether a daily backup was made on `now`'s day. */
bool backup_made_today(const BackupPlaces *p, time_t now);
/* Asked for: noted in Oasis's folder, done by backup_apply_staged at the next start. */
bool backup_stage(const BackupPlaces *p, const char *name, bool library);
/* At a start, before anything reads them: the staged restore, if there is one. `made` says from when. */
bool backup_apply_staged(const BackupPlaces *p, char *made, size_t made_size);
#endif
