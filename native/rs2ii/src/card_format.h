/* Format card (D292): the microSD card in the player's own slot made new, and never anything else. Plain C with no
 * Sonix in it, so that the guards and the writer are tried on the PC against a made-up /sys and disk images
 * (tools/card-format-test.c); session.c does the steps around it on the player.
 *
 * What it writes follows Oasis Core for Windows' formatter (Sync/CardFormat.cs), so a card made by either reads the
 * same: one MBR partition from the SD standard's boundary unit (4 MiB up to 32 GiB, 16 MiB to 128 GiB, 32 MiB to
 * 512 GiB, 64 MiB above), then exFAT (128 KiB clusters above 32 GiB, 32 KiB at or below) or FAT32 (32 KiB clusters,
 * the data area on a boundary unit). The label is kept as the format can hold it, as the shared sync-spec says: at
 * most 11 characters, FAT32's in capitals, "OASIS" when nothing is left. */
#ifndef OASIS_CARD_FORMAT_H
#define OASIS_CARD_FORMAT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { CARD_FS_EXFAT, CARD_FS_FAT32 };
#define CARD_FORMAT_SDHC (32ull << 30)          /* SDHC's top: FAT32 by size at or below it */
#define CARD_FORMAT_LARGEST 2000000000000ull    /* 2 TB, the SD standard's top, as the Mac and Windows count it */
#define CARD_FORMAT_SMALLEST (64ull << 20)

/* Where everything goes, in 512-byte sectors: from the card's start for the partition, from the partition's start
 * for the rest. */
typedef struct {
    int fs;
    uint64_t disk_sectors, boundary, part_start, part_sectors;
    uint32_t cluster_sectors, clusters;
    uint64_t reserved;            /* FAT32: reserved sectors (the FAT's offset); exFAT: 24, the boot regions */
    uint64_t fat_offset, fat_sectors; /* FAT32: each of the two FATs; exFAT: the one FAT */
    uint64_t data_offset;         /* cluster 2 */
} CardLayout;

/* The layout for a card of `bytes`; false, with nothing set, outside 64 MiB to 2 TB. */
bool card_format_layout(int fs, uint64_t bytes, CardLayout *out);

/* The label kept, from UTF-8, as `fs` can hold it, into out as UTF-8: no control characters and none of
 * "*\/:<>?\|+,;=[]; for FAT32 capitals, with only A-Z, 0-9, space and !#$%&'()-@^_`{}~; at most 11 UTF-16 units,
 * spaces at either end gone; "OASIS" when nothing is left. */
void card_format_label(const char *name, int fs, char *out, size_t size);

/* Which file system to offer first (the sync-spec's rule): FAT32 if a profile the card is for needs it, else exFAT
 * if one says so, else by size. This player's own profile, oasis-core-firmware, says exFAT. `card_json` is the card's
 * .oasis-sync/card.json or NULL; `exfat_here` whether this kernel can mount exFAT at all. */
int card_format_default(const char *card_json, uint64_t bytes, bool exfat_here);

/* The card made new on fd, a whole disk of `bytes` (a block device, or an image in the tests). `serial` is the new
 * volume's; `disk_signature` the MBR's (the card's own kept, as Windows does). `progress`, if not NULL, hears 0 to
 * 100. False if a write failed: then the card is to be formatted again. */
bool card_format_write(int fd, uint64_t bytes, int fs, const char *label, uint32_t serial, uint32_t disk_signature,
                       void (*progress)(int percent, void *user), void *user);

/* What a card holds now, read from its whole disk: the MBR's disk signature and the first partition's file system
 * and label (UTF-8). False when neither FAT32 nor exFAT is found; the signature is set whenever sector 0 reads. */
bool card_format_read(int fd, uint32_t *disk_signature, int *fs, char *label, size_t size);

/* ---- The guards ---- */

/* Why a format is refused (the UI words each). */
enum {
    CARD_FORMAT_OK,
    CARD_FORMAT_NO_CARD,      /* no card on the player's slot */
    CARD_FORMAT_UNSURE,       /* two block devices on the slot, or one that can't be read as a card */
    CARD_FORMAT_NOT_SD,       /* device/type is not "SD" (an eMMC chip says "MMC") */
    CARD_FORMAT_LOCKED,       /* read-only: its switch, or the kernel */
    CARD_FORMAT_SIZE,         /* under 64 MiB or over 2 TB, or not 512-byte sectors */
    CARD_FORMAT_IN_USE,       /* a partition of it mounted anywhere but the card's place, or swap on it */
    CARD_FORMAT_LENT,         /* shared with a computer over USB */
    CARD_FORMAT_OASIS_ON_CARD,/* Oasis runs from this card and nowhere else (the Shanling M1 Plus, D216, D333) */
    CARD_FORMAT_CHANGED,      /* not the card the user confirmed */
    CARD_FORMAT_NO_FS,        /* this kernel can't mount the file system asked for */
    CARD_FORMAT_BUSY,         /* a backup is being made, or another program has a file open on it */
    CARD_FORMAT_FAILED,       /* a write failed */
    CARD_FORMAT_REASONS
};

/* Where to look: the real ones on the player, a made-up tree in the tests. */
typedef struct {
    const char *sys;         /* "/sys" */
    const char *dev;         /* "/dev" */
    const char *mountinfo;   /* "/proc/self/mountinfo" */
    const char *swaps;       /* "/proc/swaps" */
    const char *filesystems; /* "/proc/filesystems" */
    const char *host;        /* the slot's MMC host as card.c finds it: "mmc1:", "mmc4:" on the M1 Plus */
    const char *card_root;   /* where the card is mounted: "/mnt/sd_0" */
    const char *self_exe;    /* the running program's path, NULL to leave it out */
    bool lent;               /* session.c: the card is with a computer */
    bool oasis_on_card;      /* device.c: the card's Oasis runs on this player */
    const char *oasis_image; /* and where its image may hold one too, "/usr/oasis": then what is on the card can go */
#ifdef CARD_FORMAT_TEST
    bool image;              /* the tests: the node is an image file, not a block device */
#endif
    /* Check card: a disk whose ro is 1 noted in the card found (read_only) rather than refused, and opened read-only.
     * Format card leaves it false. */
    bool read_only_ok;
} CardFormatPlaces;

/* The card found, as the confirmation names it and the last check compares it. */
typedef struct {
    char disk[32];        /* "mmcblk1" */
    char node[96];        /* "/dev/mmcblk1" */
    unsigned major, minor;
    uint64_t bytes;
    char cid[40];         /* device/cid: the card's own identity, which no format changes */
    char name[16];        /* device/name, the maker's product name: "SN128" */
    unsigned maker;       /* device/manfid */
    bool mounted;         /* at card_root */
    bool exfat, fat32;    /* this kernel mounts them */
    bool read_only;       /* its ro is 1: only with read_only_ok, which otherwise refuses it */
} CardFormatCard;

/* Every guard but the last: the card on the slot is found and looked over. CARD_FORMAT_OK or why not; `detail`
 * gets the words for the log. */
int card_format_check(const CardFormatPlaces *p, CardFormatCard *card, char *detail, size_t size);
/* The last, immediately before the first write: everything again, the card unmounted from everywhere, and the same
 * card as `want` (disk, numbers, size and CID). Then the disk opened for writing, exclusively, and checked to be
 * that block device and that size. The fd, or -1 with *why set. */
int card_format_open(const CardFormatPlaces *p, const CardFormatCard *want, int *why, char *detail, size_t size);

/* Whether a path is on the card: the home of a program that a format takes with it. NULL and "" are not. */
bool card_format_on_card(const char *path, const char *card_root);

/* The maker's name for a card's manfid, "" when not known. */
const char *card_format_maker(unsigned manfid);

/* ---- The card's set-up on a computer, kept through the format (the sync-spec's order) ---- */

/* card.json again with "lastSync" and "answeredRequest" null, everything else as it was. False when it isn't a
 * JSON object, or out is too small. */
bool card_format_card_json(const char *card_json, char *out, size_t size);
/* A sync.json with no files and the same "cardID" and "library" as before; the cardID from card.json where the
 * record has none. False when there is neither a cardID nor a library to keep. */
bool card_format_sync_json(const char *sync_json, const char *card_json, char *out, size_t size);
/* A top-level member's value as JSON text ("\"abc\"", "{...}"), into out; false when it isn't there. */
bool card_format_json_member(const char *json, const char *key, char *out, size_t size);
/* A small file written whole: beside its place as ".part", synced, then renamed over it. */
bool card_format_put(const char *path, const char *text);

#endif
