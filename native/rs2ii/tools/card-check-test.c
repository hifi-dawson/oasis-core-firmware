/* Check card on the PC: card_check.c against disk images and a made-up /sys, /dev and /proc in a folder of the
 * test's own. Never a real block device: the only nodes it opens are image files it made (CARD_FORMAT_TEST lets an
 * image stand in for the disk).
 *
 *   cc -std=c11 -D_GNU_SOURCE -DCARD_FORMAT_TEST -Wall -Wextra -Werror -fsanitize=address,undefined -I src \
 *      tools/card-check-test.c src/card_check.c src/card_format.c -o /tmp/card-check-test
 *   rm -rf /tmp/card-check && mkdir -p /tmp/card-check && /tmp/card-check-test /tmp/card-check */
#include "card_check.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

static const char *root;
static int checks;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            fprintf(stderr, "card-check-test:%d: %s\n", __LINE__, #x);                                                 \
            exit(1);                                                                                                   \
        }                                                                                                              \
        checks++;                                                                                                      \
    } while (0)
#define MIB (1024ull * 1024)

static void put_file(const char *path, const char *text) {
    char dir[1024];
    snprintf(dir, sizeof(dir), "%s", path);
    for (char *s = strchr(dir + 1, '/'); s; s = strchr(s + 1, '/')) {
        *s = 0;
        mkdir(dir, 0755);
        *s = '/';
    }
    FILE *f = fopen(path, "w");
    CHECK(f);
    fputs(text, f);
    fclose(f);
}
static char *at(const char *tail) {
    static char paths[8][1024];
    static int next;
    char *out = paths[next++ % 8];
    snprintf(out, sizeof(paths[0]), "%s/%s", root, tail);
    return out;
}
static int run(const char *cmd) {
    int rc = system(cmd);
    return WIFEXITED(rc) ? WEXITSTATUS(rc) : -1;
}

/* ---- The estimate, the boot sector and the free memory ---- */

static void estimate(void) {
    uint64_t fat = card_check_estimate(CARD_FS_FAT32, 1048576, 4194304);
    CHECK(fat >= 16 * MIB && fat <= 18 * MIB); /* 32 GB with 32 KiB clusters: about 17 MiB (the spec's Memory) */
    CHECK(card_check_estimate(CARD_FS_EXFAT, 2097152, 0) < 6 * MIB);
    /* Larger cards need more, never less. */
    CHECK(card_check_estimate(CARD_FS_FAT32, 2097152, 8388608) > fat);
    puts("CARD_CHECK_TEST estimate ok");
}
static void geometry_of(uint64_t bytes, int fs) {
    int fd = open(at("geometry.img"), O_RDWR | O_CREAT | O_TRUNC, 0644);
    CHECK(fd >= 0 && !ftruncate(fd, (off_t)bytes));
    CHECK(card_format_write(fd, bytes, fs, "geo", 1, 1, NULL, NULL));
    CardLayout g;
    CHECK(card_format_layout(fs, bytes, &g));
    int found = -2;
    uint64_t clusters = 0, fat_bytes = 0;
    CHECK(card_check_geometry(fd, &found, &clusters, &fat_bytes));
    CHECK(found == fs && clusters == g.clusters);
    CHECK(fs == CARD_FS_FAT32 ? fat_bytes == g.fat_sectors * 512 : fat_bytes == 0);
    close(fd);
    unlink(at("geometry.img"));
}
static void geometry(void) {
    geometry_of(64 * MIB, CARD_FS_EXFAT);
    geometry_of(64 * MIB, CARD_FS_FAT32);
    geometry_of(7948206080ull, CARD_FS_EXFAT);
    geometry_of(7948206080ull, CARD_FS_FAT32);
    geometry_of(31914983424ull, CARD_FS_EXFAT);
    geometry_of(31914983424ull, CARD_FS_FAT32);
    /* An NTFS volume, and nothing at all. */
    int fd = open(at("other.img"), O_RDWR | O_CREAT | O_TRUNC, 0644);
    CHECK(fd >= 0 && !ftruncate(fd, (off_t)(64 * MIB)));
    int fs;
    uint64_t clusters, fat_bytes;
    CHECK(!card_check_geometry(fd, &fs, &clusters, &fat_bytes));
    unsigned char ntfs[512] = {0xEB, 0x52, 0x90, 'N', 'T', 'F', 'S', ' ', ' ', ' ', ' '};
    ntfs[510] = 0x55;
    ntfs[511] = 0xAA;
    CHECK(pwrite(fd, ntfs, sizeof(ntfs), 0) == (ssize_t)sizeof(ntfs));
    CHECK(!card_check_geometry(fd, &fs, &clusters, &fat_bytes));
    close(fd);
    unlink(at("other.img"));
    puts("CARD_CHECK_TEST geometry ok");
}
static void free_memory(void) {
    put_file(at("meminfo-new"), "MemTotal:          58284 kB\nMemFree:            9000 kB\nMemAvailable:      31000 kB\n"
                                "Buffers:            1000 kB\nCached:            12000 kB\n");
    CHECK(card_check_free(at("meminfo-new")) == 31000ull * 1024);
    put_file(at("meminfo-old"), "MemTotal:          57764 kB\nMemFree:            9000 kB\nBuffers:            1000 kB\n"
                                "Cached:            12000 kB\nSwapCached:            0 kB\n");
    CHECK(card_check_free(at("meminfo-old")) == 22000ull * 1024);
    CHECK(card_check_free(at("no-such-file")) == 0);
    puts("CARD_CHECK_TEST free ok");
}

/* ---- The guards, against a made-up /sys ---- */

static unsigned long long card_bytes = 1024ull * MIB;
static void sys_card(const char *disk, const char *host_dir, const char *ro) {
    char path[1024], target[600];
    snprintf(path, sizeof(path), "%s/sys/devices/%s/type", root, host_dir);
    put_file(path, "SD\n");
    snprintf(path, sizeof(path), "%s/sys/devices/%s/cid", root, host_dir);
    put_file(path, "035344534e31323880a1b2c3d4e5f601\n");
    snprintf(path, sizeof(path), "%s/sys/devices/%s/name", root, host_dir);
    put_file(path, "SN128\n");
    snprintf(path, sizeof(path), "%s/sys/devices/%s/manfid", root, host_dir);
    put_file(path, "0x000003\n");
    snprintf(path, sizeof(path), "%s/sys/block/%s/dev", root, disk);
    put_file(path, "179:24\n");
    snprintf(path, sizeof(path), "%s/sys/block/%s/ro", root, disk);
    put_file(path, ro);
    snprintf(path, sizeof(path), "%s/sys/block/%s/queue/logical_block_size", root, disk);
    put_file(path, "512\n");
    snprintf(path, sizeof(path), "%s/sys/block/%s/size", root, disk);
    char size[40];
    snprintf(size, sizeof(size), "%llu\n", card_bytes / 512);
    put_file(path, size);
    snprintf(path, sizeof(path), "%s/sys/block/%s/device", root, disk);
    snprintf(target, sizeof(target), "../../devices/%s", host_dir);
    unlink(path);
    CHECK(!symlink(target, path));
}
/* The library's slot on mmc1 with a card of `fs` (-1: NTFS), its partition mounted at the card's place. */
static void made_up_system(int fs, const char *ro) {
    char cmd[1200];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s/sys' '%s/dev' '%s/proc'", root, root, root);
    CHECK(!run(cmd));
    sys_card("mmcblk1", "mmc_host/mmc1/mmc1:aaaa", ro);
    put_file(at("sys/block/mmcblk1/mmcblk1p1/dev"), "179:25\n");
    put_file(at("sys/block/mmcblk1/mmcblk1p1/partition"), "1\n");
    put_file(at("proc/mountinfo"), "17 1 0:15 / / rw - ubifs ubi0:rootfs rw\n"
                                    "24 17 179:25 / /mnt/sd_0 rw,noatime - exfat /dev/mmcblk1p1 rw\n");
    put_file(at("proc/swaps"), "Filename\tType\tSize\tUsed\tPriority\n");
    put_file(at("proc/filesystems"), "nodev\tsysfs\n\tvfat\n\texfat\n");
    mkdir(at("dev"), 0755);
    int fd = open(at("dev/mmcblk1"), O_RDWR | O_CREAT | O_TRUNC, 0644);
    CHECK(fd >= 0 && !ftruncate(fd, (off_t)card_bytes));
    if (fs >= 0)
        CHECK(card_format_write(fd, card_bytes, fs, "guards", 1, 1, NULL, NULL));
    else {
        unsigned char mbr[512] = {0}, ntfs[512] = {0xEB, 0x52, 0x90, 'N', 'T', 'F', 'S', ' ', ' ', ' ', ' '};
        mbr[446 + 4] = 0x07;
        mbr[446 + 8] = 0x00, mbr[446 + 9] = 0x08; /* the partition at sector 2048 */
        mbr[510] = ntfs[510] = 0x55;
        mbr[511] = ntfs[511] = 0xAA;
        CHECK(pwrite(fd, mbr, 512, 0) == 512 && pwrite(fd, ntfs, 512, 2048 * 512) == 512);
    }
    close(fd);
}
static CardFormatPlaces places(void) {
    static char sys[600], dev[600], mountinfo[600], swaps[600], filesystems[600], image[600];
    snprintf(sys, sizeof(sys), "%s/sys", root);
    snprintf(dev, sizeof(dev), "%s/dev", root);
    snprintf(mountinfo, sizeof(mountinfo), "%s/proc/mountinfo", root);
    snprintf(swaps, sizeof(swaps), "%s/proc/swaps", root);
    snprintf(filesystems, sizeof(filesystems), "%s/proc/filesystems", root);
    snprintf(image, sizeof(image), "%s/usr/oasis", root);
    return (CardFormatPlaces){sys, dev, mountinfo, swaps, filesystems, "mmc1:", "/mnt/sd_0", "/usr/data/oasis/oasis-ui", false, false,
                              image, true, false};
}
static int guarded(int mode, uint64_t free_bytes, int battery, bool cable, int *fs) {
    CardFormatPlaces p = places();
    CardFormatCard c;
    char detail[300];
    int why = card_check_guards(&p, &c, mode, free_bytes, battery, cable, fs, detail, sizeof(detail));
    printf("CARD_CHECK_TEST guards %d: %s\n", why, detail);
    return why;
}
static void guards(void) {
    int fs = -2;
    uint64_t plenty = 40 * MIB;
    made_up_system(CARD_FS_EXFAT, "0\n");
    CHECK(guarded(CARD_CHECK_LOOK, plenty, -1, false, &fs) == CARD_FORMAT_OK && fs == CARD_FS_EXFAT);
    CHECK(guarded(CARD_CHECK_REPAIR, plenty, 80, false, &fs) == CARD_FORMAT_OK);
    /* Format card's own refusals come through: lent, and mounted somewhere else too. */
    CardFormatPlaces p = places();
    CardFormatCard c;
    char detail[300];
    p.lent = true;
    CHECK(card_check_guards(&p, &c, CARD_CHECK_LOOK, plenty, -1, false, &fs, detail, sizeof(detail)) == CARD_FORMAT_LENT);
    put_file(at("proc/mountinfo"), "24 17 179:25 / /mnt/sd_0 rw - exfat /dev/mmcblk1p1 rw\n"
                                    "25 17 179:25 / /mnt/elsewhere rw - exfat /dev/mmcblk1p1 rw\n");
    CHECK(guarded(CARD_CHECK_LOOK, plenty, -1, false, &fs) == CARD_FORMAT_IN_USE);
    /* Oasis running from the card is Format card's refusal, not a check's. */
    made_up_system(CARD_FS_EXFAT, "0\n");
    p = places();
    p.oasis_on_card = true;
    CHECK(card_check_guards(&p, &c, CARD_CHECK_LOOK, plenty, -1, false, &fs, detail, sizeof(detail)) == CARD_FORMAT_OK);
    /* The memory: a FAT32 card needs more than is free less 4 MiB. */
    made_up_system(CARD_FS_FAT32, "0\n");
    CHECK(guarded(CARD_CHECK_LOOK, plenty, -1, false, &fs) == CARD_FORMAT_OK && fs == CARD_FS_FAT32);
    CHECK(guarded(CARD_CHECK_LOOK, 3 * MIB, -1, false, &fs) == CARD_CHECK_MEMORY);
    CHECK(guarded(CARD_CHECK_LOOK, 0, -1, false, &fs) == CARD_CHECK_MEMORY);
    /* Another file system. */
    made_up_system(-1, "0\n");
    CHECK(guarded(CARD_CHECK_LOOK, plenty, -1, false, &fs) == CARD_CHECK_OTHER_FS);
    /* The battery, for a repair only: 50 %, or 20 % on the cable; not known passes, as the firmware update's rule. */
    made_up_system(CARD_FS_EXFAT, "0\n");
    CHECK(guarded(CARD_CHECK_REPAIR, plenty, 49, false, &fs) == CARD_CHECK_BATTERY);
    CHECK(guarded(CARD_CHECK_REPAIR, plenty, 19, true, &fs) == CARD_CHECK_BATTERY);
    CHECK(guarded(CARD_CHECK_REPAIR, plenty, 50, false, &fs) == CARD_FORMAT_OK);
    CHECK(guarded(CARD_CHECK_REPAIR, plenty, 20, true, &fs) == CARD_FORMAT_OK);
    CHECK(guarded(CARD_CHECK_LOOK, plenty, 5, false, &fs) == CARD_FORMAT_OK);
    /* A card that won't take writes: looked at, never repaired. */
    made_up_system(CARD_FS_EXFAT, "1\n");
    CHECK(guarded(CARD_CHECK_LOOK, plenty, -1, false, &fs) == CARD_FORMAT_OK);
    CHECK(guarded(CARD_CHECK_REPAIR, plenty, 90, false, &fs) == CARD_FORMAT_LOCKED);
    /* Format card itself still refuses it. */
    p = places();
    CHECK(card_format_check(&p, &c, detail, sizeof(detail)) == CARD_FORMAT_LOCKED);
    /* And busy, at the top of the start, is said as busy; other refusals as themselves. */
    CHECK(card_check_refusal_outcome(CARD_FORMAT_BUSY) == CHECKED_BUSY);
    CHECK(card_check_refusal_outcome(CARD_FORMAT_IN_USE) == CHECKED_BUSY);
    CHECK(card_check_refusal_outcome(CARD_FORMAT_CHANGED) == CHECKED_OUTCOMES);
    /* oasis_on_card_open: the places a check uses at the top of the start, for the M1 Plus running from the card with
     * no Oasis in its image: Format card's refusal left out there too, so the exclusive open after the unmount works. */
    made_up_system(CARD_FS_EXFAT, "0\n");
    put_file(at("proc/mountinfo"), "17 1 0:15 / / rw - ubifs ubi0:rootfs rw\n"); /* unmounted, as at the last check */
    p = places();
    p.oasis_on_card = true;
    CHECK(card_check_guards(&p, &c, CARD_CHECK_REPAIR, plenty, 90, false, &fs, detail, sizeof(detail)) == CARD_FORMAT_OK);
    int why = -1;
    CHECK(card_format_open(&p, &c, &why, detail, sizeof(detail)) < 0 && why == CARD_FORMAT_OASIS_ON_CARD); /* as it was */
    CardFormatPlaces q = card_check_places(&p, CARD_CHECK_REPAIR);
    CHECK(!q.oasis_on_card && !q.read_only_ok && card_check_places(&p, CARD_CHECK_LOOK).read_only_ok);
    int open_fd = card_format_open(&q, &c, &why, detail, sizeof(detail));
    CHECK(open_fd >= 0 && why == CARD_FORMAT_OK);
    close(open_fd);
    puts("CARD_CHECK_TEST guards ok");
}

/* ---- The marker ---- */

static void marker(const char *self) {
    CardCheckMarker m = {.cid = "035344534e31323880a1b2c3d4e5f601", .fs = CARD_FS_FAT32, .when = 1797000000, .pid = 0},
                    back;
    CHECK(card_check_marker_write(at("marker"), &m));
    CHECK(card_check_marker_read(at("marker"), &back));
    CHECK(!strcmp(back.cid, m.cid) && back.fs == m.fs && back.when == m.when && back.pid == 0);
    CHECK(!card_check_marker_read(at("no-marker"), &back));
    /* A checker of our own: this test run as --card-check, which waits to be ended. */
    pid_t child = fork();
    CHECK(child >= 0);
    if (!child) {
        execl(self, "card-check-test", "--card-check", (char *)NULL);
        _exit(127);
    }
    for (int i = 0; i < 50 && card_check_pid_start("/proc", child) < 0; i++)
        usleep(20 * 1000);
    usleep(200 * 1000); /* the exec done, its command line its own */
    m.pid = child;
    m.pid_start = card_check_pid_start("/proc", child);
    CHECK(m.pid_start > 0);
    CHECK(card_check_marker_write(at("marker"), &m) && card_check_marker_read(at("marker"), &back));
    CHECK(back.pid == child && back.pid_start == m.pid_start);
    CHECK(card_check_marker_live(&back, "/proc"));
    CardCheckMarker reused = back;
    reused.pid_start++;
    CHECK(!card_check_marker_live(&reused, "/proc"));
    CardCheckMarker other = back; /* a live process that is not a checker: this test itself */
    other.pid = getpid();
    other.pid_start = card_check_pid_start("/proc", getpid());
    CHECK(!card_check_marker_live(&other, "/proc"));
    kill(child, SIGTERM);
    waitpid(child, NULL, 0);
    CHECK(!card_check_marker_live(&back, "/proc"));
    /* marker_other_card */
    CHECK(card_check_marker_mine(&back, "035344534e31323880a1b2c3d4e5f601"));
    CHECK(!card_check_marker_mine(&back, "035344534e31323880a1b2c3d4e5f699"));
    CHECK(!card_check_marker_mine(&back, ""));
    puts("CARD_CHECK_TEST marker ok");
}

/* ---- The read-only watch ---- */

static void ro_watch(void) {
    CHECK(card_check_ro_watch(true, true, 0) == RO_WATCH_OFFER);
    CHECK(card_check_ro_watch(true, true, 1) == RO_WATCH_LOCKED);
    CHECK(card_check_ro_watch(false, true, 0) == RO_WATCH_NONE); /* read-only from the start: the problem card offers it */
    CHECK(card_check_ro_watch(true, false, 0) == RO_WATCH_NONE);
    /* mount_ro: as the R1's 4.4 kernel left it after exFAT found damage (2026-12-16): the mount itself still rw,
     * its file system ro, which statvfs() does not report. */
    put_file(at("ro/mountinfo"), "15 1 0:15 / / rw - ubifs ubi0:rootfs rw\n"
                                  "27 15 179:1 / /mnt/sd_0 rw,noatime - exfat /dev/mmcblk0p1 ro,fmask=0022,dmask=0022,"
                                  "errors=remount-ro,delayed_meta\n");
    CHECK(card_check_mount_ro(at("ro/mountinfo"), "/mnt/sd_0") == 1);
    put_file(at("ro/mountinfo"), "27 15 179:1 / /mnt/sd_0 ro,noatime - exfat /dev/mmcblk0p1 rw,errors=remount-ro\n");
    CHECK(card_check_mount_ro(at("ro/mountinfo"), "/mnt/sd_0") == 1); /* the mount read-only */
    put_file(at("ro/mountinfo"), "27 15 179:1 / /mnt/sd_0 rw,noatime - exfat /dev/mmcblk0p1 rw,errors=remount-ro,delayed_meta\n"
                                  "28 15 179:2 / /mnt/sd_1 rw - vfat /dev/mmcblk1p1 ro\n");
    CHECK(card_check_mount_ro(at("ro/mountinfo"), "/mnt/sd_0") == 0); /* another mount's ro is not this one's */
    put_file(at("ro/mountinfo"), "27 15 179:1 / /mnt/sd_0x rw - exfat /dev/mmcblk0p1 ro\n");
    CHECK(card_check_mount_ro(at("ro/mountinfo"), "/mnt/sd_0") == -1); /* not mounted there */
    CHECK(card_check_mount_ro(at("no-mountinfo"), "/mnt/sd_0") == -1);
    puts("CARD_CHECK_TEST ro_watch ok");
}


/* ---- The run, on damaged images (needs the checker child and, for the filled images, root) ---- */

static const char *child; /* the checkers as Oasis runs them: tools/card-check-main-test.c, plain and static */
static uint8_t sector[4096];
static uint32_t g32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void p32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }
static void get(int fd, uint64_t at_, void *buf, size_t n) { CHECK(pread(fd, buf, n, (off_t)at_) == (ssize_t)n); }
static void put(int fd, uint64_t at_, const void *buf, size_t n) { CHECK(pwrite(fd, buf, n, (off_t)at_) == (ssize_t)n); }

/* The partition of a card of `bytes` made by Oasis's own formatter, copied out to `path`. */
static void make_partition(const char *path, uint64_t bytes, int fs) {
    char whole[1100];
    snprintf(whole, sizeof(whole), "%s.whole", path);
    int fd = open(whole, O_RDWR | O_CREAT | O_TRUNC, 0644);
    CHECK(fd >= 0 && !ftruncate(fd, (off_t)bytes));
    CHECK(card_format_write(fd, bytes, fs, "CHECK", 7, 7, NULL, NULL));
    close(fd);
    CardLayout g;
    CHECK(card_format_layout(fs, bytes, &g));
    /* Only what was written is copied: the holes stay holes, so a 2 TB card takes no time. */
    int in = open(whole, O_RDONLY), to = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    CHECK(in >= 0 && to >= 0 && !ftruncate(to, (off_t)(g.part_sectors * 512)));
    static char buf[1 << 20];
    off_t pos = (off_t)(g.part_start * 512), end = pos + (off_t)(g.part_sectors * 512);
    while (pos < end) {
        off_t data = lseek(in, pos, SEEK_DATA);
        if (data < 0 || data >= end)
            break;
        off_t hole = lseek(in, data, SEEK_HOLE);
        if (hole > end)
            hole = end;
        for (off_t p = data; p < hole;) {
            size_t n = (size_t)(hole - p < (off_t)sizeof(buf) ? hole - p : (off_t)sizeof(buf));
            CHECK(pread(in, buf, n, p) == (ssize_t)n && pwrite(to, buf, n, p - (off_t)(g.part_start * 512)) == (ssize_t)n);
            p += (off_t)n;
        }
        pos = hole;
    }
    close(in);
    CHECK(!close(to));
    unlink(whole);
}
/* Folders and files with known contents, accented and Japanese names among them, and a list of their sums beside it. */
static void fill(const char *path, int fs) {
    char cmd[4000];
    snprintf(cmd, sizeof(cmd),
             "set -e; m='%s.mnt'; mkdir -p \"$m\"; mount -o loop%s -t %s '%s' \"$m\"; "
             "head -c 300000 /dev/urandom > \"$m/A.BIN\"; head -c 300000 /dev/urandom > \"$m/B.BIN\"; "
             "mkdir -p \"$m/Music/Bj\xC3\xB6rk/Homogenic\" \"$m/Music/Caf\xC3\xA9 Tacvba\" \"$m/\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\"; "
             "for f in 'Music/Bj\xC3\xB6rk/Homogenic/01 J\xC3\xB3ga.flac' 'Music/Caf\xC3\xA9 Tacvba/\xC3\x9Cn\xC3\xAF" "c\xC3\xB6" "d\xC3\xA9.m4a' "
             "'\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E/\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E.flac' 'Music/plain.mp3'; do "
             "head -c 200000 /dev/urandom > \"$m/$f\"; done; "
             "(cd \"$m\" && find . -type f -print0 | sort -z | xargs -0 sha256sum) > '%s.sums'; umount \"$m\"",
             path, fs == CARD_FS_FAT32 ? ",utf8" : "", fs == CARD_FS_FAT32 ? "vfat" : "exfat", path, path);
    CHECK(!run(cmd));
}
/* The files not damaged read back the same, and the pieces kept; -1 when the image won't mount. */
static int verify(const char *path, int fs, const char *skip) {
    char cmd[3000];
    snprintf(cmd, sizeof(cmd),
             "sync; echo 3 > /proc/sys/vm/drop_caches; m='%s.mnt'; mount -o loop,ro%s -t %s '%s' \"$m\" || exit 9; "
             "grep -v -E '%s' '%s.sums' > '%s.keep'; (cd \"$m\" && sha256sum -c --quiet '%s.keep'); rc=$?; umount \"$m\"; exit $rc",
             path, fs == CARD_FS_FAT32 ? ",utf8" : "", fs == CARD_FS_FAT32 ? "vfat" : "exfat", path, skip, path, path, path);
    return run(cmd);
}
static int rescued_on(const char *path, int fs) {
    char cmd[1200], mnt[1100];
    snprintf(mnt, sizeof(mnt), "%s.mnt", path);
    snprintf(cmd, sizeof(cmd), "sync; echo 3 > /proc/sys/vm/drop_caches; mount -o loop,ro -t %s '%s' '%s'", fs == CARD_FS_FAT32 ? "vfat" : "exfat", path, mnt);
    CHECK(!run(cmd));
    int n = card_check_rescued(mnt, fs);
    snprintf(cmd, sizeof(cmd), "umount '%s'", mnt);
    CHECK(!run(cmd));
    return n;
}
static void sum_of(const char *path, char *out, size_t size) {
    char cmd[1200];
    snprintf(cmd, sizeof(cmd), "sha256sum '%s' > '%s.sum'", path, path);
    CHECK(!run(cmd));
    snprintf(cmd, sizeof(cmd), "%s.sum", path);
    FILE *f = fopen(cmd, "r");
    CHECK(f && fgets(out, (int)size, f));
    fclose(f);
}
static int beats;
static void beat(void *user) { (void)user, beats++; }
static char output[1 << 16];
/* A run of the checker child on `path`: its outcome for a look, its wait status for a repair. */
static int checked(const char *path, int fs, int mode, uint64_t limit, int *status) {
    char out[1100];
    snprintf(out, sizeof(out), "%s.out", path);
    int pid = 0;
    long peak = 0;
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    beats = 0;
    *status = card_check_run(child, fs, mode, path, limit, out, &pid, &peak, beat, NULL);
    clock_gettime(CLOCK_MONOTONIC, &b);
    long ms = (long)((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000);
    CHECK(*status != -1 && pid > 0);
    CHECK(beats >= ms / 1000); /* beats */
    FILE *f = fopen(out, "r");
    CHECK(f);
    size_t n = fread(output, 1, sizeof(output) - 1, f);
    output[n] = 0;
    fclose(f);
    int outcome = card_check_outcome(fs, *status, output);
    printf("CARD_CHECK_TEST %s %s %s: outcome %d, %ld ms, peak %ld kB, %d beats\n", mode == CARD_CHECK_LOOK ? "look" : "repair",
           fs == CARD_FS_FAT32 ? "FAT32" : "exFAT", strrchr(path, '/') + 1, outcome, ms, peak, beats);
    return outcome;
}
static int look(const char *path, int fs) {
    char before[200], after[200];
    int status;
    sum_of(path, before, sizeof(before));
    int outcome = checked(path, fs, CARD_CHECK_LOOK, 0, &status);
    sum_of(path, after, sizeof(after));
    CHECK(!strcmp(before, after)); /* a look changes nothing */
    return outcome;
}
static int repair(const char *path, int fs) {
    int status;
    int ran = checked(path, fs, CARD_CHECK_REPAIR, 0, &status);
    return card_check_after_repair(ran, look(path, fs));
}

/* The layout of a partition, for the damage. */
typedef struct {
    int fs;
    uint64_t bps, cluster, fat, fats, fat_bytes, heap, root;
} Shape;
static Shape shape(int fd, int fs) {
    Shape s = {.fs = fs};
    get(fd, 0, sector, 512);
    if (fs == CARD_FS_FAT32) {
        s.bps = sector[11] | sector[12] << 8;
        s.cluster = s.bps * sector[13];
        s.fat = (uint64_t)(sector[14] | sector[15] << 8) * s.bps;
        s.fats = sector[16];
        s.fat_bytes = g32(sector + 36) * s.bps;
        s.heap = s.fat + s.fats * s.fat_bytes;
        s.root = g32(sector + 44);
    } else {
        s.bps = 1ull << sector[108];
        s.cluster = s.bps << sector[109];
        s.fat = g32(sector + 80) * s.bps;
        s.fats = 1;
        s.fat_bytes = g32(sector + 84) * s.bps;
        s.heap = g32(sector + 88) * s.bps;
        s.root = g32(sector + 96);
    }
    return s;
}
static uint64_t cluster_at(const Shape *s, uint32_t c) { return s->heap + (uint64_t)(c - 2) * s->cluster; }
static uint32_t fat_get(int fd, const Shape *s, uint32_t c, int copy) {
    uint8_t e[4];
    get(fd, s->fat + copy * s->fat_bytes + 4ull * c, e, 4);
    return g32(e);
}
static void fat_put(int fd, const Shape *s, uint32_t c, uint32_t v, int copy) {
    uint8_t e[4];
    p32(e, v);
    put(fd, s->fat + copy * s->fat_bytes + 4ull * c, e, 4);
}
/* FAT32: the root folder's entry for an 8.3 name ("A       BIN"), its offset. */
static uint64_t fat_entry(int fd, const Shape *s, const char *name83) {
    uint8_t *dir = malloc(s->cluster);
    CHECK(dir);
    get(fd, cluster_at(s, (uint32_t)s->root), dir, s->cluster);
    for (uint64_t i = 0; i + 32 <= s->cluster && dir[i]; i += 32)
        if (dir[i] != 0xE5 && dir[i + 11] != 0x0F && !memcmp(dir + i, name83, 11)) {
            free(dir);
            return cluster_at(s, (uint32_t)s->root) + i;
        }
    CHECK(!"no such entry");
    return 0;
}
static uint32_t fat_first(int fd, uint64_t entry) {
    uint8_t e[32];
    get(fd, entry, e, 32);
    return (uint32_t)(e[20] | e[21] << 8) << 16 | (uint32_t)(e[26] | e[27] << 8);
}
/* exFAT: a root folder entry set by its ASCII name, the offset of its file entry and how many entries it has. */
static uint64_t exfat_set(int fd, const Shape *s, const char *name, int *count) {
    uint8_t *dir = malloc(s->cluster);
    CHECK(dir);
    get(fd, cluster_at(s, (uint32_t)s->root), dir, s->cluster);
    for (uint64_t i = 0; i + 96 <= s->cluster && dir[i]; i += 32) {
        if (dir[i] != 0x85)
            continue;
        uint8_t len = dir[i + 32 + 3];
        char got[32] = "";
        for (int k = 0; k < len && k < 15; k++)
            got[k] = (char)dir[i + 64 + 2 + 2 * k];
        if (!strcmp(got, name)) {
            *count = dir[i + 1] + 1;
            free(dir);
            return cluster_at(s, (uint32_t)s->root) + i;
        }
    }
    CHECK(!"no such set");
    return 0;
}
static void exfat_set_sum(int fd, uint64_t at_, int count) {
    uint8_t set[19 * 32];
    get(fd, at_, set, (size_t)count * 32);
    uint16_t sum = 0;
    for (int i = 0; i < count * 32; i++)
        if (i != 2 && i != 3)
            sum = (uint16_t)(((sum & 1) ? 0x8000 : 0) + (sum >> 1) + set[i]);
    set[2] = (uint8_t)sum, set[3] = (uint8_t)(sum >> 8);
    put(fd, at_, set, 4);
}
static uint64_t exfat_bitmap(int fd, const Shape *s) {
    uint8_t dir[512];
    get(fd, cluster_at(s, (uint32_t)s->root), dir, sizeof(dir));
    for (int i = 0; i < 512; i += 32)
        if (dir[i] == 0x81)
            return cluster_at(s, g32(dir + i + 20));
    CHECK(!"no bitmap");
    return 0;
}
static void bitmap_bit(int fd, const Shape *s, uint32_t c, bool on) {
    uint64_t byte = exfat_bitmap(fd, s) + (c - 2) / 8;
    uint8_t v;
    get(fd, byte, &v, 1);
    v = on ? (uint8_t)(v | 1 << ((c - 2) % 8)) : (uint8_t)(v & ~(1 << ((c - 2) % 8)));
    put(fd, byte, &v, 1);
}

enum { CLEAN, DIRTY_ONLY, FATS_DIFFER, CROSS_LINKED, LOST_CHAIN, SIZE_PAST_CHAIN, BAD_ENTRY_CHECKSUM, BITMAP_DISAGREES,
       BOOT_DAMAGED, CUT_SHORT, DAMAGES };
static const char *const DAMAGE[DAMAGES] = {"clean", "dirty_only", "fats_differ", "cross_linked", "lost_chain", "size_past_chain",
                                            "bad_entry_checksum", "bitmap_disagrees", "boot_damaged", "cut_short"};
/* What each damage leaves the files not to compare by: the ones it touched. */
static const char *damaged_files(int d) {
    return d == CROSS_LINKED ? "/(A|B)\\.BIN$" : d == SIZE_PAST_CHAIN || d == BAD_ENTRY_CHECKSUM ? "/A\\.BIN$" : "^$";
}
static void damage(const char *path, int fs, int d) {
    int fd = open(path, O_RDWR);
    CHECK(fd >= 0);
    Shape s = shape(fd, fs);
    if (fs == CARD_FS_FAT32) {
        uint64_t a = fat_entry(fd, &s, "A       BIN"), b = fat_entry(fd, &s, "B       BIN");
        get(fd, 0, sector, 512);
        /* The last cluster there is, +2: the FAT has room for more than the volume holds. */
        uint32_t total = (uint32_t)((g32(sector + 32) * s.bps - s.heap) / s.cluster) + 2;
        uint32_t a1 = fat_first(fd, a), b1 = fat_first(fd, b);
        uint8_t e[32];
        switch (d) {
        case DIRTY_ONLY: /* as Linux's vfat marks a volume in use: the boot sector's state, the backup's left */
            get(fd, 0, sector, 512);
            sector[65] |= 1;
            put(fd, 0, sector, 512);
            break;
        case FATS_DIFFER:
            fat_put(fd, &s, a1, 0, 1);
            break;
        case CROSS_LINKED: { /* A's last cluster leads into B */
            uint32_t c = a1;
            while ((fat_get(fd, &s, c, 0) & 0x0FFFFFFF) < 0x0FFFFFF8)
                c = fat_get(fd, &s, c, 0) & 0x0FFFFFFF;
            for (int k = 0; k < 2; k++)
                fat_put(fd, &s, c, b1, k);
            break;
        }
        case LOST_CHAIN: /* two clusters chained near the end, nothing pointing at them */
            for (int k = 0; k < 2; k++) {
                fat_put(fd, &s, total - 20, total - 19, k);
                fat_put(fd, &s, total - 19, 0x0FFFFFFF, k);
            }
            break;
        case SIZE_PAST_CHAIN:
            get(fd, a, e, 32);
            p32(e + 28, g32(e + 28) + 10 * (uint32_t)s.cluster);
            put(fd, a, e, 32);
            break;
        case BOOT_DAMAGED: /* the backup boot sector differs */
            get(fd, 6 * 512, sector, 512);
            sector[3] ^= 0x20;
            put(fd, 6 * 512, sector, 512);
            break;
        }
    } else {
        int na, nb;
        uint64_t a = exfat_set(fd, &s, "A.BIN", &na), b = exfat_set(fd, &s, "B.BIN", &nb);
        uint8_t e[32];
        get(fd, a + 32, e, 32);
        uint32_t a1 = g32(e + 20);
        switch (d) {
        case DIRTY_ONLY: /* VolumeFlags' VolumeDirty, outside the boot checksum */
            get(fd, 0, sector, 512);
            sector[106] |= 2;
            put(fd, 0, sector, 512);
            break;
        case CROSS_LINKED:
            get(fd, b + 32, e, 32);
            p32(e + 20, a1);
            put(fd, b + 32, e, 32);
            exfat_set_sum(fd, b, nb);
            break;
        case LOST_CHAIN: { /* four clusters marked in use near the end, nothing using them */
            get(fd, 0, sector, 512);
            uint32_t count = g32(sector + 92);
            for (uint32_t c = count - 20; c < count - 16; c++)
                bitmap_bit(fd, &s, c + 2, true);
            break;
        }
        case SIZE_PAST_CHAIN: /* its clusters said to be a FAT chain, which the FAT does not have: longer than its chain.
                                * (A longer DataLength on a contiguous file would claim the files after it instead.) */
            e[1] &= (uint8_t)~2;
            put(fd, a + 32, e, 32);
            exfat_set_sum(fd, a, na);
            break;
        case BAD_ENTRY_CHECKSUM:
            get(fd, a, e, 32);
            e[2] ^= 0xFF;
            put(fd, a, e, 32);
            break;
        case BITMAP_DISAGREES:
            bitmap_bit(fd, &s, a1, false);
            break;
        case BOOT_DAMAGED: /* the main boot region's checksum no longer matches: the backup restores it */
            get(fd, 0, sector, 512);
            sector[120] ^= 0xFF; /* boot code */
            put(fd, 0, sector, 512);
            break;
        }
    }
    if (d == CUT_SHORT) {
        struct stat st;
        CHECK(!fstat(fd, &st) && !ftruncate(fd, st.st_size / 2));
    }
    close(fd);
}
/* One damage on a fresh filled image: looked at, repaired, looked at again. */
static void damaged(int fs, int d, int want_look, int want_repair) {
    char path[1100];
    snprintf(path, sizeof(path), "%s/%s-%s.img", root, fs == CARD_FS_FAT32 ? "fat" : "exfat", DAMAGE[d]);
    make_partition(path, 1024 * MIB, fs);
    fill(path, fs);
    damage(path, fs, d);
    int got = look(path, fs);
    if (got != want_look)
        fprintf(stderr, "%s: look %d, wanted %d\n%s\n", path, got, want_look, output);
    CHECK(got == want_look);
    if (want_repair < 0)
        return;
    int before = d == CUT_SHORT || d == BOOT_DAMAGED ? 0 : rescued_on(path, fs); /* a bad boot region will not mount */
    got = repair(path, fs);
    if (verify(path, fs, damaged_files(d)))
        fprintf(stderr, "%s: files differ after the repair; its look said:\n%s\n", path, output);
    if (got != want_repair)
        fprintf(stderr, "%s: repaired %d, wanted %d\n%s\n", path, got, want_repair, output);
    CHECK(got == want_repair);
    CHECK(verify(path, fs, damaged_files(d)) == 0);
    int rescued = rescued_on(path, fs) - before;
    /* A lost chain is kept; a cross-link, a broken chain or an entry dropped may leave what it cut off as a piece kept
     * too; nothing else. */
    CHECK(d == LOST_CHAIN ? rescued > 0 : d == CROSS_LINKED || d == SIZE_PAST_CHAIN || d == BAD_ENTRY_CHECKSUM ? rescued >= 0 : rescued == 0);
    unlink(path);
}
static void no_memory(int fs, uint64_t bytes, uint64_t limit) {
    char path[1100];
    snprintf(path, sizeof(path), "%s/%s-large.img", root, fs == CARD_FS_FAT32 ? "fat" : "exfat");
    make_partition(path, bytes, fs);
    int status;
    int got = checked(path, fs, CARD_CHECK_LOOK, 0, &status);
    CHECK(got == CHECKED_FINE);
    got = checked(path, fs, CARD_CHECK_LOOK, limit, &status);
    /* child_limit: what it was given is on top of its own size as it starts, not instead of it */
    long given = -1, vm = -1;
    const char *said = strstr(output, "card-check limit ");
    CHECK(said && sscanf(said, "card-check limit %ld kB, its own %ld kB", &given, &vm) == 2);
    CHECK(vm > 0 && given >= vm + (long)(limit / 1024));
    if (got != CHECKED_NO_MEMORY)
        fprintf(stderr, "%s: %d with %llu bytes\n%s\n", path, got, (unsigned long long)limit, output);
    CHECK(got == CHECKED_NO_MEMORY);
    unlink(path);
}
static void runs(void) {
    unsetenv("LANG"), unsetenv("LC_ALL"), unsetenv("LC_CTYPE"); /* names_not_damage: whatever the locale */
    CHECK(card_check_after_repair(CHECKED_PROBLEMS, CHECKED_FINE) == CHECKED_REPAIRED &&
          card_check_after_repair(CHECKED_PROBLEMS, CHECKED_FINE_UNEJECTED) == CHECKED_REPAIRED);
    CHECK(card_check_after_repair(CHECKED_PROBLEMS, CHECKED_PROBLEMS) == CHECKED_LEFT &&
          card_check_after_repair(CHECKED_PROBLEMS, CHECKED_UNREADABLE) == CHECKED_UNREADABLE);
    /* repair_did_not_run (the R1, 2026-12-16): a repair that could not start is told as itself, not as problems left */
    CHECK(card_check_after_repair(CHECKED_BUSY, CHECKED_PROBLEMS) == CHECKED_BUSY);
    CHECK(card_check_after_repair(CHECKED_NO_MEMORY, CHECKED_PROBLEMS) == CHECKED_NO_MEMORY);
    CHECK(card_check_after_repair(CHECKED_UNREADABLE, CHECKED_PROBLEMS) == CHECKED_UNREADABLE);
    /* exfat_busy: exfatprogs' own words when its exclusive open of a held card is refused */
    CHECK(card_check_outcome(CARD_FS_EXFAT, 8 << 8, "exfatprogs version : 1.4.5 (2026-11-18)\n"
                                                    "open failed : /dev/mmcblk0p1, Device or resource busy\n"
                                                    "failed to open /dev/mmcblk0p1. -1\n") == CHECKED_BUSY);
    /* child_holds: Oasis's own hold only where the checker takes none: exfatprogs holds the card itself to repair it */
    CHECK(card_check_child_holds(false, false) && card_check_child_holds(false, true) && card_check_child_holds(true, false) &&
          !card_check_child_holds(true, true));
    /* outcome_words: what each checker prints as its reads fail, as their sources word it (exfatprogs' fsck.c, its
     * I/O error callback; dosfstools' io.c, fs_read's pdie and die), and as their allocations fail. */
    int exit8 = 8 << 8, exit1 = 1 << 8, exit0 = 0;
    CHECK(card_check_outcome(CARD_FS_EXFAT, exit8, "exfatprogs version : 1.4.5 (2026-11-18)\n"
                                                   "ERROR: I/O error 5 at 1081344, length 32768, read\n") == CHECKED_UNREADABLE);
    CHECK(card_check_outcome(CARD_FS_EXFAT, exit8, "exfatprogs version : 1.4.5 (2026-11-18)\nfailed to read bitmap\n") ==
          CHECKED_UNREADABLE);
    CHECK(card_check_outcome(CARD_FS_EXFAT, exit8, "exfatprogs version : 1.4.5 (2026-11-18)\nfailed to allocate bitmap\n") ==
          CHECKED_NO_MEMORY);
    CHECK(card_check_outcome(CARD_FS_FAT32, exit1, "fsck.fat 4.2 (2021-01-31)\nRead 32768 bytes at 1081344:Input/output error\n") ==
          CHECKED_UNREADABLE);
    CHECK(card_check_outcome(CARD_FS_FAT32, exit1, "fsck.fat 4.2 (2021-01-31)\nGot 0 bytes instead of 512 at 1081344\n") ==
          CHECKED_UNREADABLE);
    CHECK(card_check_outcome(CARD_FS_FAT32, exit1, "fsck.fat 4.2 (2021-01-31)\nmalloc:Cannot allocate memory\n") ==
          CHECKED_NO_MEMORY);
    CHECK(card_check_outcome(CARD_FS_FAT32, 6 << 8, "open: No medium found\n") == CHECKED_UNREADABLE);
    /* not_ejected_from_the_checker: only what the checker says. The M1 Plus's 5.10 exFAT leaves VolumeDirty set after a
     * clean unmount (read on the unit, 2026-12-16), so Oasis's own reading of the mark said "not ejected" wrongly. */
    CHECK(card_check_outcome(CARD_FS_FAT32, exit0, "fsck.fat 4.2 (2021-01-31)\n/dev/mmcblk1p1: 12 files, 3/100 clusters\n") ==
          CHECKED_FINE);
    CHECK(card_check_outcome(CARD_FS_EXFAT, exit0, "exfatprogs version : 1.4.5 (2026-11-18)\n/dev/mmcblk4p1: clean. directories 415, "
                                                   "files 658\n") == CHECKED_FINE);
    CHECK(card_check_outcome(CARD_FS_EXFAT, SIGKILL, "") == CHECKED_NO_MEMORY); /* ended from outside */
    /* held_elsewhere: the child's own exclusive hold on the card refused, as a mount under it would be */
    CHECK(card_check_outcome(CARD_FS_FAT32, 32 << 8, "card-check: the card is held elsewhere\n") == CHECKED_BUSY);
    /* long_output: a FAT32 card with more findings than a megabyte still tells problems, by the summary at its end. */
    {
        FILE *f = fopen(at("long.out"), "w");
        CHECK(f);
        fputs("fsck.fat 4.2 (2021-01-31)\n", f);
        for (int i = 0; i < 40000; i++)
            fprintf(f, "/MUSIC/ALBUM%05d/TRACK.FLAC\n  File size is 4000000 bytes, cluster chain length is 0 bytes.\n", i);
        fputs("/dev/mmcblk1p1: 40000 files, 1000/100000 clusters\ncard-check peak 9000 kB\n", f);
        fclose(f);
        char *tail = card_check_output(at("long.out"), 256 * 1024);
        CHECK(tail && strlen(tail) <= 256 * 1024);
        CHECK(card_check_outcome(CARD_FS_FAT32, exit1, tail) == CHECKED_PROBLEMS);
        free(tail);
        tail = card_check_output(at("no-such-output"), 1024);
        CHECK(tail == NULL);
    }
    puts("CARD_CHECK_TEST outcome_words ok");
    no_memory(CARD_FS_FAT32, 31914983424ull, 2 * MIB); /* on top of the child's own size, which it adds itself */
    no_memory(CARD_FS_EXFAT, 2000000000000ull, 256 * 1024);
    if (geteuid()) {
        puts("CARD_CHECK_TEST note: not root, so no filled images: the damaged cases are left out");
        return;
    }
    for (int fs = CARD_FS_EXFAT; fs <= CARD_FS_FAT32; fs++) {
        damaged(fs, CLEAN, CHECKED_FINE, -1); /* names_not_damage: accented and Japanese names, no locale */
        /* exFAT's mark alone: fine, as exfatprogs says nothing of it; FAT's dirty bit: fsck.fat's own words */
        damaged(fs, DIRTY_ONLY, fs == CARD_FS_EXFAT ? CHECKED_FINE : CHECKED_FINE_UNEJECTED, -1);
        damaged(fs, CROSS_LINKED, CHECKED_PROBLEMS, CHECKED_REPAIRED);
        /* exfatprogs' look does not count clusters marked in use that nothing uses: no file is damaged, only room lost.
         * The repair is still tried, for its LOST+FOUND. */
        damaged(fs, LOST_CHAIN, fs == CARD_FS_EXFAT ? CHECKED_FINE : CHECKED_PROBLEMS, CHECKED_REPAIRED);
        damaged(fs, SIZE_PAST_CHAIN, CHECKED_PROBLEMS, CHECKED_REPAIRED);
        /* exFAT: the main boot region spoilt, restored from the backup. FAT: the backup differs, which fsck.fat calls
         * mostly harmless, exits 0 on and will not change unasked: fine. */
        damaged(fs, BOOT_DAMAGED, fs == CARD_FS_EXFAT ? CHECKED_PROBLEMS : CHECKED_FINE, fs == CARD_FS_EXFAT ? CHECKED_REPAIRED : -1);
        /* An image cut short: fsck.fat's reads come back short; exfatprogs sees a boot region larger than the device. A
         * card pulled during a check fails its reads instead: outcome_words below. */
        damaged(fs, CUT_SHORT, fs == CARD_FS_EXFAT ? CHECKED_PROBLEMS : CHECKED_UNREADABLE, -1);
    }
    damaged(CARD_FS_FAT32, FATS_DIFFER, CHECKED_PROBLEMS, CHECKED_REPAIRED);
    damaged(CARD_FS_EXFAT, BAD_ENTRY_CHECKSUM, CHECKED_PROBLEMS, CHECKED_REPAIRED);
    damaged(CARD_FS_EXFAT, BITMAP_DISAGREES, CHECKED_PROBLEMS, CHECKED_REPAIRED);
    puts("CARD_CHECK_TEST runs ok");
}
int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--card-check")) { /* the marker's stand-in checker */
        sleep(30);
        return 0;
    }
    if (argc != 2 && argc != 3) {
        fprintf(stderr, "usage: card-check-test <empty folder> [the checker child]\n");
        return 2;
    }
    root = argv[1];
    setvbuf(stdout, NULL, _IOLBF, 0);
    char self[1024];
    ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
    CHECK(n > 0);
    self[n] = 0;
    estimate();
    geometry();
    free_memory();
    guards();
    marker(self);
    ro_watch();
    if (argc == 3) {
        child = argv[2];
        runs();
    }
    printf("CARD_CHECK_TEST_OK %d checks\n", checks);
    return 0;
}
