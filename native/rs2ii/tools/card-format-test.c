/* Format card (D292) and the card after a put-back (D293) on the PC: card_format.c and card_tidy.c against disk
 * images and a made-up /sys, /dev and /proc in a folder of the test's own. Never a real block device: the only
 * nodes it opens are image files it made (CARD_FORMAT_TEST lets an image stand in for the disk).
 *
 *   cc -std=c11 -D_GNU_SOURCE -DCARD_FORMAT_TEST -Wall -Wextra -Werror -fsanitize=address,undefined -I src \
 *      tools/card-format-test.c src/card_format.c src/card_tidy.c -o /tmp/card-format-test
 *   rm -rf /tmp/card-format && mkdir -p /tmp/card-format && /tmp/card-format-test /tmp/card-format
 *
 * Where exfatprogs and dosfstools are installed, every image's partition is checked by fsck.exfat or fsck.vfat and
 * its label read by their own tools; run as root (WSL), each is also mounted through a loop device with the kernel's
 * own driver, a file written and read back, and checked again. */
#include "card_format.h"
#include "card_tidy.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *root;
static int checks;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            fprintf(stderr, "card-format-test:%d: %s\n", __LINE__, #x);                                                \
            exit(1);                                                                                                   \
        }                                                                                                              \
        checks++;                                                                                                      \
    } while (0)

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
static bool read_file(const char *path, char *out, size_t size) {
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    size_t n = fread(out, 1, size - 1, f);
    out[n] = 0;
    fclose(f);
    return true;
}
static char *at(const char *tail) {
    static char paths[8][1024];
    static int next;
    char *out = paths[next++ % 8];
    snprintf(out, sizeof(paths[0]), "%s/%s", root, tail);
    return out;
}
static bool have(const char *tool) {
    char cmd[200];
    snprintf(cmd, sizeof(cmd), "command -v %s >/dev/null 2>&1", tool);
    return !system(cmd);
}
static int run(const char *cmd) {
    int rc = system(cmd);
    return WIFEXITED(rc) ? WEXITSTATUS(rc) : -1;
}

/* ---- Layouts ---- */

static void layouts(void) {
    static const unsigned long long SIZES[] = {64ull << 20, 128ull << 20, 255ull << 20, 1ull << 30, 7948206080ull, 15931539456ull,
                                               31914983424ull, 32ull << 30, (32ull << 30) + 512, 63864569856ull, 127865454592ull,
                                               255869321216ull, 512ull << 30, 1024209543168ull, 2000000000000ull};
    for (size_t i = 0; i < sizeof(SIZES) / sizeof(SIZES[0]); i++)
        for (int fs = 0; fs < 2; fs++) {
            CardLayout g;
            unsigned long long bytes = SIZES[i];
            CHECK(card_format_layout(fs, bytes, &g));
            unsigned long long bu = bytes <= (32ull << 30) ? 8192 : bytes <= (128ull << 30) ? 32768 : bytes <= (512ull << 30) ? 65536 : 131072;
            CHECK(g.boundary == bu && g.part_start == bu);
            CHECK(g.part_start + g.part_sectors <= bytes / 512 && g.part_sectors <= 0xFFFFFFFFull);
            CHECK(g.data_offset + (unsigned long long)g.clusters * g.cluster_sectors <= g.part_sectors);
            CHECK((g.part_start + g.data_offset) % bu == 0); /* the data area on a boundary unit */
            if (fs == CARD_FS_FAT32) {
                CHECK(g.clusters >= 65525 && g.clusters <= 0x0FFFFFF4);
                CHECK(g.reserved >= 32 && g.reserved <= 0xFFFF && g.fat_sectors * 512 / 4 >= g.clusters + 2ull);
                CHECK(g.data_offset == g.reserved + 2 * g.fat_sectors);
                CHECK(bytes < (3ull << 30) || g.cluster_sectors == 64); /* 32 KiB from 3 GiB up: below, too few clusters for FAT32 */
            } else {
                CHECK(g.fat_offset == bu / 2 && g.fat_offset >= 24 && g.fat_sectors * 512 / 4 >= g.clusters + 2ull);
                CHECK(g.data_offset >= g.fat_offset + g.fat_sectors);
                CHECK(g.cluster_sectors == (bytes > (32ull << 30) ? 256u : bytes >= (256ull << 20) ? 64u : 8u));
            }
        }
    CardLayout g;
    CHECK(!card_format_layout(CARD_FS_EXFAT, (64ull << 20) - 512, &g));
    CHECK(!card_format_layout(CARD_FS_FAT32, 2000000000512ull, &g));
    CHECK(!card_format_layout(7, 1ull << 30, &g));
    puts("CARD_FORMAT_TEST layouts ok");
}

/* ---- Labels, as the Mac's FormatGuard.label and Windows' CardFormatter.Label have them ---- */

static void label_is(const char *in, int fs, const char *want) {
    char out[64];
    card_format_label(in, fs, out, sizeof(out));
    if (strcmp(out, want))
        fprintf(stderr, "label %s (%s): %s, not %s\n", in, fs ? "FAT32" : "exFAT", out, want);
    CHECK(!strcmp(out, want));
}
static void labels(void) {
    label_is("Oasis Card", CARD_FS_FAT32, "OASIS CARD");
    label_is("A very long card name", CARD_FS_EXFAT, "A very long");
    label_is("Lexar Blue", CARD_FS_EXFAT, "Lexar Blue");
    label_is("Mix\xF0\x9F\x8E\xB5:Tape", CARD_FS_FAT32, "MIXTAPE");
    label_is("Mix\xF0\x9F\x8E\xB5:Tape", CARD_FS_EXFAT, "Mix\xF0\x9F\x8E\xB5Tape"); /* the note is two UTF-16 units */
    label_is("\xF0\x9F\x8E\xB5", CARD_FS_FAT32, "OASIS");
    label_is("", CARD_FS_EXFAT, "OASIS");
    label_is(NULL, CARD_FS_FAT32, "OASIS");
    label_is("   ", CARD_FS_EXFAT, "OASIS");
    label_is("  Three players  ", CARD_FS_FAT32, "THREE PLA"); /* cut to 11, then trimmed, as the Mac does */
    label_is("Caf\xC3\xA9 m\xC3\xBAsica", CARD_FS_EXFAT, "Caf\xC3\xA9 m\xC3\xBAsica");
    label_is("Caf\xC3\xA9", CARD_FS_FAT32, "CAF");
    label_is("a*b/c:d<e>f?g\\h|i+j,k;l=m[n]o\"p", CARD_FS_EXFAT, "abcdefghijk");
    label_is("tab\there", CARD_FS_EXFAT, "tabhere");
    label_is("1234567890\xF0\x9F\x8E\xB5Z", CARD_FS_EXFAT, "1234567890Z"); /* the note doesn't fit, Z does */
    label_is("bad\xFF\xFEutf8", CARD_FS_EXFAT, "badutf8");
    puts("CARD_FORMAT_TEST labels ok");
}

/* ---- Images ---- */

/* The partition's bytes into a file of their own, for the tools that take a file system and not a disk: only what
 * was written is copied (SEEK_DATA), so a 2 TB image costs what was written of it. */
static bool partition_copy(const char *image, unsigned long long start, unsigned long long length, const char *out) {
    int in = open(image, O_RDONLY), to = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (in < 0 || to < 0 || ftruncate(to, (off_t)length))
        return false;
    static char buf[1 << 20];
    off_t pos = (off_t)start, end = (off_t)(start + length);
    while (pos < end) {
        off_t data = lseek(in, pos, SEEK_DATA);
        if (data < 0 || data >= end)
            break;
        off_t hole = lseek(in, data, SEEK_HOLE);
        if (hole > end)
            hole = end;
        for (off_t p = data; p < hole;) {
            size_t n = (size_t)(hole - p < (off_t)sizeof(buf) ? hole - p : (off_t)sizeof(buf));
            if (pread(in, buf, n, p) != (ssize_t)n || pwrite(to, buf, n, p - (off_t)start) != (ssize_t)n)
                return false;
            p += (off_t)n;
        }
        pos = hole;
    }
    close(in);
    return !close(to);
}
static int last_percent = -1, percent_steps;
static void heard(int percent, void *user) {
    (void)user;
    CHECK(percent > last_percent && percent >= 0 && percent <= 100);
    last_percent = percent;
    percent_steps++;
}
static void image(unsigned long long bytes, int fs, const char *label, const char *want_label, bool tools) {
    char path[512], part[512], cmd[2048];
    snprintf(path, sizeof(path), "%s/card-%llu-%s.img", root, bytes, fs ? "fat32" : "exfat");
    unlink(path);
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0644);
    CHECK(fd >= 0 && !ftruncate(fd, (off_t)bytes));
    /* What a card had before: an old table, a GPT header and its copy at the end, a boot sector. */
    CHECK(pwrite(fd, "EFI PART", 8, 512) == 8 && pwrite(fd, "EFI PART", 8, (off_t)bytes - 512) == 8);
    CHECK(pwrite(fd, "\x55\xAA", 2, 510) == 2);
    last_percent = -1;
    percent_steps = 0;
    CHECK(card_format_write(fd, bytes, fs, label, 0x1234ABCD, 0xC0FFEE11, heard, NULL));
    CHECK(last_percent == 100 && percent_steps >= 2);
    uint32_t signature = 0;
    int found = -2;
    char read_label[64];
    CHECK(card_format_read(fd, &signature, &found, read_label, sizeof(read_label)));
    if (strcmp(read_label, want_label))
        fprintf(stderr, "read back %s, not %s\n", read_label, want_label);
    CHECK(found == fs && signature == 0xC0FFEE11 && !strcmp(read_label, want_label));
    char gpt[8];
    CHECK(pread(fd, gpt, 8, 512) == 8 && memcmp(gpt, "EFI PART", 8) && pread(fd, gpt, 8, (off_t)bytes - 512) == 8 &&
          memcmp(gpt, "EFI PART", 8));
    close(fd);
    CardLayout g;
    CHECK(card_format_layout(fs, bytes, &g));
    if (tools && have("sfdisk")) {
        snprintf(cmd, sizeof(cmd), "sfdisk -d '%s' 2>/dev/null | grep -q 'start= *%llu, size= *%llu, type=%s'", path,
                 (unsigned long long)g.part_start, (unsigned long long)g.part_sectors, fs ? "c" : "7");
        CHECK(!run(cmd));
    }
    snprintf(part, sizeof(part), "%s.part", path);
    bool fsck = tools && have(fs ? "fsck.vfat" : "fsck.exfat");
    if (fsck) {
        CHECK(partition_copy(path, g.part_start * 512, g.part_sectors * 512, part));
        snprintf(cmd, sizeof(cmd), fs ? "fsck.vfat -n -v '%s' > '%s.fsck' 2>&1" : "fsck.exfat -n -v '%s' > '%s.fsck' 2>&1", part, part);
        int rc = run(cmd);
        if (rc) {
            snprintf(cmd, sizeof(cmd), "cat '%s.fsck'", part);
            run(cmd);
        }
        CHECK(rc == 0);
        /* Their own word for the label. */
        if (have(fs ? "fatlabel" : "exfatlabel")) {
            snprintf(cmd, sizeof(cmd), "%s '%s' 2>/dev/null | grep -qxF '%s%s'", fs ? "fatlabel" : "exfatlabel", part, fs ? "" : "label: ",
                     want_label);
            CHECK(!run(cmd));
        }
        /* The kernel's own driver, where the test may mount: a file written, read back, and the file system clean
         * after. */
        if (!geteuid() && have("mount") && have("losetup")) {
            char mnt[600];
            snprintf(mnt, sizeof(mnt), "%s.mnt", path);
            mkdir(mnt, 0755);
            snprintf(cmd, sizeof(cmd),
                     "mount -t %s -o loop '%s' '%s' && head -c 300000 /dev/urandom > '%s/x' && mkdir -p '%s/.oasis/settings-r1' && "
                     "cp '%s/x' '%s/.oasis/settings-r1/y' && sync && cmp '%s/x' '%s/.oasis/settings-r1/y' && umount '%s'",
                     fs ? "vfat" : "exfat", part, mnt, mnt, mnt, mnt, mnt, mnt, mnt, mnt);
            int mounted = run(cmd);
            if (mounted) {
                snprintf(cmd, sizeof(cmd), "umount '%s' 2>/dev/null", mnt);
                run(cmd);
            }
            CHECK(mounted == 0);
            rmdir(mnt);
            snprintf(cmd, sizeof(cmd), fs ? "fsck.vfat -n '%s' > /dev/null 2>&1" : "fsck.exfat -n '%s' > /dev/null 2>&1", part);
            CHECK(!run(cmd));
            printf("CARD_FORMAT_TEST mounted %s %llu bytes, wrote and read a file\n", fs ? "FAT32" : "exFAT", bytes);
        }
        unlink(part);
        snprintf(cmd, sizeof(cmd), "%s.fsck", part);
        unlink(cmd);
    }
    printf("CARD_FORMAT_TEST image %llu bytes %s \"%s\": clusters %u x %u bytes, partition at %llu MiB%s\n", bytes,
           fs ? "FAT32" : "exFAT", want_label, g.clusters, g.cluster_sectors * 512, (unsigned long long)g.part_start / 2048,
           fsck ? ", fsck clean" : "");
    unlink(path);
}
static void images(void) {
    bool tools = !getenv("CARD_FORMAT_NO_TOOLS");
    if (tools && (!have("fsck.exfat") || !have("fsck.vfat")))
        puts("CARD_FORMAT_TEST note: fsck.exfat or fsck.vfat missing, images read back by the test alone");
    image(64ull << 20, CARD_FS_FAT32, "small", "SMALL", tools);
    image(64ull << 20, CARD_FS_EXFAT, "small", "small", tools);
    image(128ull << 20, CARD_FS_EXFAT, "", "OASIS", tools);
    image(7948206080ull, CARD_FS_FAT32, "Oasis Card", "OASIS CARD", tools);
    image(31914983424ull, CARD_FS_FAT32, "R1 card", "R1 CARD", tools);
    image(31914983424ull, CARD_FS_EXFAT, "R1 card", "R1 card", tools);
    image(63864569856ull, CARD_FS_EXFAT, "Caf\xC3\xA9 m\xC3\xBAsica", "Caf\xC3\xA9 m\xC3\xBAsica", tools);
    image(255869321216ull, CARD_FS_EXFAT, "Three players", "Three playe", tools);
    image(255869321216ull, CARD_FS_FAT32, "Three players", "THREE PLAYE", tools);
    image(1024209543168ull, CARD_FS_EXFAT, "TB", "TB", tools);
    image(2000000000000ull, CARD_FS_EXFAT, "Largest", "Largest", tools);
    image(2000000000000ull, CARD_FS_FAT32, "Largest", "LARGEST", tools);
    /* Cut short: a write that fails says so. */
    int fd = open(at("closed.img"), O_RDONLY | O_CREAT, 0644);
    CHECK(fd >= 0);
    CHECK(!card_format_write(fd, 1ull << 30, CARD_FS_EXFAT, "x", 1, 1, NULL, NULL));
    close(fd);
    unlink(at("closed.img"));
    puts("CARD_FORMAT_TEST images ok");
}

/* ---- The guards, against a made-up /sys ---- */

static unsigned long long card_bytes = 31914983424ull;
static void sys_card(const char *disk, const char *host_dir, const char *type, const char *numbers) {
    char path[1024], target[600];
    snprintf(path, sizeof(path), "%s/sys/devices/%s/type", root, host_dir);
    put_file(path, type);
    snprintf(path, sizeof(path), "%s/sys/devices/%s/cid", root, host_dir);
    put_file(path, "035344534e31323880a1b2c3d4e5f601\n");
    snprintf(path, sizeof(path), "%s/sys/devices/%s/name", root, host_dir);
    put_file(path, "SN128\n");
    snprintf(path, sizeof(path), "%s/sys/devices/%s/manfid", root, host_dir);
    put_file(path, "0x000003\n");
    snprintf(path, sizeof(path), "%s/sys/block/%s/dev", root, disk);
    put_file(path, numbers);
    snprintf(path, sizeof(path), "%s/sys/block/%s/ro", root, disk);
    put_file(path, "0\n");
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
static void made_up_system(void) {
    char cmd[1200];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s/sys' '%s/dev' '%s/proc'", root, root, root);
    CHECK(!run(cmd));
    /* The library's slot on mmc1, its partition, the second slot (mmc0) with a card of its own, and an eMMC. */
    sys_card("mmcblk1", "mmc_host/mmc1/mmc1:aaaa", "SD\n", "179:24\n");
    put_file(at("sys/block/mmcblk1/mmcblk1p1/dev"), "179:25\n");
    put_file(at("sys/block/mmcblk1/mmcblk1p1/partition"), "1\n");
    sys_card("mmcblk0", "mmc_host/mmc0/mmc0:0001", "SD\n", "179:0\n");
    sys_card("mmcblk2", "mmc_host/mmc2/mmc2:0001", "MMC\n", "179:48\n");
    put_file(at("sys/block/mmcblk2boot0/dev"), "179:56\n");
    put_file(at("proc/mountinfo"), "17 1 0:15 / / rw - ubifs ubi0:rootfs rw\n"
                                    "24 17 179:25 / /mnt/sd_0 rw,noatime - exfat /dev/mmcblk1p1 rw\n"
                                    "25 17 179:1 / /mnt/other\\040card rw - vfat /dev/mmcblk0p1 rw\n");
    put_file(at("proc/swaps"), "Filename\tType\tSize\tUsed\tPriority\n");
    put_file(at("proc/filesystems"), "nodev\tsysfs\nnodev\tproc\n\tvfat\n\texfat\n\text4\n");
    mkdir(at("dev"), 0755);
    int fd = open(at("dev/mmcblk1"), O_RDWR | O_CREAT | O_TRUNC, 0644);
    CHECK(fd >= 0 && !ftruncate(fd, (off_t)card_bytes));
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
    return (CardFormatPlaces){sys, dev, mountinfo, swaps, filesystems, "mmc1:", "/mnt/sd_0", "/usr/data/oasis/oasis-ui", false, false, image, true, false};
}
static int refused(CardFormatPlaces p) {
    CardFormatCard c;
    char detail[300];
    int why = card_format_check(&p, &c, detail, sizeof(detail));
    printf("CARD_FORMAT_TEST refused %d: %s\n", why, detail);
    return why;
}
static void guards(void) {
    made_up_system();
    CardFormatPlaces p = places();
    CardFormatCard c;
    char detail[300];
    CHECK(card_format_check(&p, &c, detail, sizeof(detail)) == CARD_FORMAT_OK);
    CHECK(!strcmp(c.disk, "mmcblk1") && c.major == 179 && c.minor == 24 && c.bytes == card_bytes && c.mounted);
    CHECK(!strcmp(c.cid, "035344534e31323880a1b2c3d4e5f601") && !strcmp(c.name, "SN128") && c.maker == 3);
    CHECK(c.exfat && c.fat32 && !strcmp(card_format_maker(c.maker), "SanDisk"));
    /* The M1 Plus's slot is on mmc4; the RS2 II's second slot (mmc0) is never the one formatted. */
    p.host = "mmc4:";
    CHECK(refused(p) == CARD_FORMAT_NO_CARD);
    p.host = "mmc2:";
    CHECK(refused(p) == CARD_FORMAT_NOT_SD); /* the eMMC says MMC */
    p.host = "mmc";
    CHECK(refused(p) == CARD_FORMAT_UNSURE); /* three answer: doubt */
    p.host = "";
    CHECK(refused(p) == CARD_FORMAT_NO_CARD);
    p = places();
    p.oasis_on_card = true; /* the M1 Plus under the image before D331: nothing else to start */
    CHECK(refused(p) == CARD_FORMAT_OASIS_ON_CARD);
    /* With Oasis in its image as well, whole as the launcher looks for it, it is formatted like any other (D333). */
    put_file(at("usr/oasis/oasis-ui"), "program");
    CHECK(refused(p) == CARD_FORMAT_OASIS_ON_CARD);
    put_file(at("usr/oasis/run-oasis.sh"), "");
    CHECK(refused(p) == CARD_FORMAT_OASIS_ON_CARD);
    put_file(at("usr/oasis/run-oasis.sh"), "echo");
    CHECK(refused(p) == CARD_FORMAT_OK);
    p.self_exe = "/mnt/sd_0/oasis/oasis-core/oasis-ui"; /* never one running from the card itself */
    CHECK(refused(p) == CARD_FORMAT_OASIS_ON_CARD);
    p = places();
    p.oasis_on_card = true;
    p.oasis_image = NULL;
    CHECK(refused(p) == CARD_FORMAT_OASIS_ON_CARD);
    put_file(at("usr/oasis/oasis-ui"), "");
    p.oasis_image = at("usr/oasis");
    CHECK(refused(p) == CARD_FORMAT_OASIS_ON_CARD);
    /* The program's home gone with the card, or not. */
    CHECK(card_format_on_card("/mnt/mmc/oasis/oasis-core", "/mnt/mmc") && !card_format_on_card("/mnt/data/oasis-program", "/mnt/mmc") &&
          !card_format_on_card("/mnt/mmcx/oasis", "/mnt/mmc") && !card_format_on_card(NULL, "/mnt/mmc") && !card_format_on_card("", "/mnt/mmc"));
    p = places();
    p.self_exe = "/mnt/sd_0/oasis/oasis-core/oasis-ui";
    CHECK(refused(p) == CARD_FORMAT_OASIS_ON_CARD);
    p.self_exe = "/mnt/sd_0x/oasis-ui"; /* only under the card itself */
    CHECK(refused(p) == CARD_FORMAT_OK);
    p = places();
    p.lent = true;
    CHECK(refused(p) == CARD_FORMAT_LENT);
    /* Lent through a gadget, whatever the session thinks. */
    put_file(at("sys/kernel/config/usb_gadget/adb_demo/functions/mass_storage.0/lun.0/file"), "/dev/mmcblk1p1\n");
    CHECK(refused(places()) == CARD_FORMAT_LENT);
    put_file(at("sys/kernel/config/usb_gadget/adb_demo/functions/mass_storage.0/lun.0/file"), "\n");
    put_file(at("sys/kernel/config/usb_gadget/android0/functions/mass_storage.0/lun.0/file"), "/dev/mmcblk0p1\n");
    CHECK(refused(places()) == CARD_FORMAT_OK); /* the other slot's card lent says nothing of this one */
    /* Mounted anywhere but the card's place, by its numbers or by its name. */
    put_file(at("proc/mountinfo"), "17 1 0:15 / / rw - ubifs ubi0:rootfs rw\n24 17 179:25 / /usr/data rw - vfat /dev/mmcblk1p1 rw\n");
    CHECK(refused(places()) == CARD_FORMAT_IN_USE);
    put_file(at("proc/mountinfo"), "17 1 179:24 / / rw - ext4 /dev/root rw\n");
    CHECK(refused(places()) == CARD_FORMAT_IN_USE);
    put_file(at("proc/mountinfo"), "17 1 0:15 / / rw - ubifs ubi0:rootfs rw\n30 17 0:40 / /mnt/sd_0/x rw - vfat /dev/mmcblk1p2 rw\n");
    CHECK(refused(places()) == CARD_FORMAT_IN_USE);
    put_file(at("proc/mountinfo"), "17 1 0:15 / / rw - ubifs ubi0:rootfs rw\n24 17 179:25 / /mnt/sd_0 rw - vfat /dev/mmcblk1p1 rw\n"
                                    "25 17 179:25 / /mnt/sd_0/bind rw - vfat /dev/mmcblk1p1 rw\n");
    CHECK(refused(places()) == CARD_FORMAT_IN_USE); /* a second place for it */
    put_file(at("proc/mountinfo"), "17 1 0:15 / / rw - ubifs ubi0:rootfs rw\n26 17 179:9 / /mnt/sd_0x rw - vfat /dev/mmcblk10p1 rw\n");
    p = places();
    CHECK(card_format_check(&p, &c, detail, sizeof(detail)) == CARD_FORMAT_OK && !c.mounted); /* mmcblk10 isn't mmcblk1 */
    put_file(at("proc/swaps"), "Filename\tType\tSize\tUsed\tPriority\n/dev/mmcblk1p2 partition 1024 0 -2\n");
    CHECK(refused(places()) == CARD_FORMAT_IN_USE);
    put_file(at("proc/swaps"), "Filename\tType\tSize\tUsed\tPriority\n/mnt/sd_0/swapfile file 1024 0 -2\n");
    CHECK(refused(places()) == CARD_FORMAT_IN_USE);
    put_file(at("proc/swaps"), "Filename\tType\tSize\tUsed\tPriority\n");
    /* Locked, too small, too large, sectors that aren't 512 bytes. */
    put_file(at("sys/block/mmcblk1/ro"), "1\n");
    CHECK(refused(places()) == CARD_FORMAT_LOCKED);
    put_file(at("sys/block/mmcblk1/ro"), "0\n");
    put_file(at("sys/block/mmcblk1/size"), "65536\n");
    CHECK(refused(places()) == CARD_FORMAT_SIZE);
    put_file(at("sys/block/mmcblk1/size"), "4000000001\n");
    CHECK(refused(places()) == CARD_FORMAT_SIZE);
    char size[40];
    snprintf(size, sizeof(size), "%llu\n", card_bytes / 512);
    put_file(at("sys/block/mmcblk1/size"), size);
    put_file(at("sys/block/mmcblk1/queue/logical_block_size"), "4096\n");
    CHECK(refused(places()) == CARD_FORMAT_SIZE);
    put_file(at("sys/block/mmcblk1/queue/logical_block_size"), "512\n");
    /* No CID: it can't be told it's the card confirmed. No type: doubt. */
    put_file(at("sys/devices/mmc_host/mmc1/mmc1:aaaa/cid"), "\n");
    CHECK(refused(places()) == CARD_FORMAT_UNSURE);
    put_file(at("sys/devices/mmc_host/mmc1/mmc1:aaaa/cid"), "035344534e31323880a1b2c3d4e5f601\n");
    unlink(at("sys/devices/mmc_host/mmc1/mmc1:aaaa/type"));
    CHECK(refused(places()) == CARD_FORMAT_UNSURE);
    put_file(at("sys/devices/mmc_host/mmc1/mmc1:aaaa/type"), "SD\n");
    put_file(at("proc/filesystems"), "nodev\tsysfs\n\text4\n");
    CHECK(refused(places()) == CARD_FORMAT_NO_FS);
    put_file(at("proc/filesystems"), "nodev\tsysfs\n\tvfat\n");
    p = places();
    CHECK(card_format_check(&p, &c, detail, sizeof(detail)) == CARD_FORMAT_OK && !c.exfat && c.fat32);
    put_file(at("proc/filesystems"), "nodev\tsysfs\n\tvfat\n\texfat\n");

    /* The last check: still mounted, another card, then the one confirmed, unmounted, opened and formatted. */
    put_file(at("proc/mountinfo"), "17 1 0:15 / / rw - ubifs ubi0:rootfs rw\n24 17 179:25 / /mnt/sd_0 rw - exfat /dev/mmcblk1p1 rw\n");
    p = places();
    CardFormatCard want;
    CHECK(card_format_check(&p, &want, detail, sizeof(detail)) == CARD_FORMAT_OK && want.mounted);
    int why;
    CHECK(card_format_open(&p, &want, &why, detail, sizeof(detail)) < 0 && why == CARD_FORMAT_IN_USE);
    put_file(at("proc/mountinfo"), "17 1 0:15 / / rw - ubifs ubi0:rootfs rw\n");
    put_file(at("sys/devices/mmc_host/mmc1/mmc1:aaaa/cid"), "035344534e31323880a1b2c3d4e5f6ff\n");
    CHECK(card_format_open(&p, &want, &why, detail, sizeof(detail)) < 0 && why == CARD_FORMAT_CHANGED);
    put_file(at("sys/devices/mmc_host/mmc1/mmc1:aaaa/cid"), "035344534e31323880a1b2c3d4e5f601\n");
    put_file(at("sys/block/mmcblk1/size"), "62333440\n"); /* 256 KiB less */
    CHECK(card_format_open(&p, &want, &why, detail, sizeof(detail)) < 0 && why == CARD_FORMAT_CHANGED);
    put_file(at("sys/block/mmcblk1/size"), size);
    p.lent = true;
    CHECK(card_format_open(&p, &want, &why, detail, sizeof(detail)) < 0 && why == CARD_FORMAT_LENT);
    p.lent = false;
    /* An image that isn't the size the card says is not the card. */
    CHECK(!truncate(at("dev/mmcblk1"), (off_t)card_bytes - 512));
    CHECK(card_format_open(&p, &want, &why, detail, sizeof(detail)) < 0 && why == CARD_FORMAT_UNSURE);
    CHECK(!truncate(at("dev/mmcblk1"), (off_t)card_bytes));
    int fd = card_format_open(&p, &want, &why, detail, sizeof(detail));
    CHECK(fd >= 0 && why == CARD_FORMAT_OK);
    CHECK(card_format_write(fd, want.bytes, CARD_FS_EXFAT, "OASIS", 7, 9, NULL, NULL));
    uint32_t signature;
    int fs;
    char label[40];
    CHECK(card_format_read(fd, &signature, &fs, label, sizeof(label)) && fs == CARD_FS_EXFAT && !strcmp(label, "OASIS"));
    close(fd);
    unlink(at("dev/mmcblk1"));
    /* The real thing refuses an image: without CARD_FORMAT_TEST's image flag it must be a block device. */
    p.image = false;
    fd = open(at("dev/mmcblk1"), O_RDWR | O_CREAT, 0644);
    CHECK(fd >= 0 && !ftruncate(fd, (off_t)card_bytes));
    close(fd);
    CHECK(card_format_open(&p, &want, &why, detail, sizeof(detail)) < 0 && why == CARD_FORMAT_UNSURE);
    unlink(at("dev/mmcblk1"));
    puts("CARD_FORMAT_TEST guards ok");
}

/* ---- The card's set-up kept, and which format to offer ---- */

static void json(void) {
    const char *card = "{\n  \"format\" : 1, \"cardID\":\"C-1\", \"name\":\"Road {card}\", \"players\":[\"oasis-core-firmware\"],"
                       "\"choices\":{\"everything\":true,\"playlists\":[\"a\",\"b}\"]}, \"lastSync\":\"2026-11-19T10:00:00Z\","
                       "\"answeredRequest\":\"2026-11-19T09:59:00.123Z\", \"checkStep\":2, \"options\":{\"oasisData\":true},"
                       "\"note\":\"say \\\"hi\\\" \\\\\"}\n";
    char out[4096], value[256];
    CHECK(card_format_card_json(card, out, sizeof(out)));
    CHECK(!strstr(out, "lastSync") && !strstr(out, "answeredRequest") && !strstr(out, "checkStep"));
    CHECK(strstr(out, "\"cardID\":\"C-1\"") && strstr(out, "\"name\":\"Road {card}\"") && strstr(out, "\"b}\"") &&
          strstr(out, "\"options\":{\"oasisData\":true}") && strstr(out, "\"note\":\"say \\\"hi\\\" \\\\\""));
    CHECK(card_format_json_member(out, "format", value, sizeof(value)) && !strcmp(value, "1"));
    CHECK(card_format_json_member(out, "choices", value, sizeof(value)) && !strcmp(value, "{\"everything\":true,\"playlists\":[\"a\",\"b}\"]}"));
    CHECK(!card_format_card_json("[1,2]", out, sizeof(out)) && !card_format_card_json("{\"a\":", out, sizeof(out)));
    CHECK(!card_format_card_json(card, out, 40)); /* too small: refused, never cut */
    CHECK(card_format_card_json("{}", out, sizeof(out)) && !strcmp(out, "{}\n"));
    const char *sync = "{\"format\":1,\"cardID\":\"C-1\",\"library\":{\"id\":\"L\",\"name\":\"Music\",\"computer\":\"Mac\"},"
                       "\"synced\":\"2026-11-19T10:00:00Z\",\"inProgress\":false,\"files\":[{\"track\":\"t\",\"path\":\"Music/a.flac\"}],"
                       "\"playlists\":[{\"id\":\"p\"}],\"answered\":\"x\",\"changed\":[\"Music\"]}";
    CHECK(card_format_sync_json(sync, card, out, sizeof(out)));
    CHECK(strstr(out, "\"cardID\":\"C-1\"") && strstr(out, "\"library\":{\"id\":\"L\",\"name\":\"Music\",\"computer\":\"Mac\"}") &&
          strstr(out, "\"files\":[]") && strstr(out, "\"playlists\":[]") && strstr(out, "\"inProgress\":false") &&
          !strstr(out, "a.flac") && !strstr(out, "answered") && !strstr(out, "changed"));
    CHECK(card_format_json_member(out, "synced", value, sizeof(value)) && strlen(value) == 22 && value[20] == 'Z');
    CHECK(!card_format_sync_json(NULL, card, out, sizeof(out)));  /* no record: no library to keep */
    CHECK(!card_format_sync_json("{\"cardID\":\"C-1\"}", card, out, sizeof(out)));
    CHECK(card_format_sync_json("{\"library\":{\"id\":\"L\"}}", card, out, sizeof(out)) && strstr(out, "\"cardID\":\"C-1\""));
    /* What to offer first. */
    CHECK(card_format_default(NULL, 16ull << 30, true) == CARD_FS_EXFAT); /* an Oasis Core player's: exFAT, any size */
    CHECK(card_format_default(NULL, 16ull << 30, false) == CARD_FS_FAT32); /* a kernel with no exFAT */
    CHECK(card_format_default(card, 256ull << 30, true) == CARD_FS_EXFAT);
    CHECK(card_format_default("{\"players\":[\"oasis-core-firmware\",\"snowsky-os\"],\"models\":[\"SnowSky Echo Mini\"]}", 1ull << 36, true) ==
          CARD_FS_FAT32);
    CHECK(card_format_default("{\"players\":[\"snowsky-os\"],\"models\":[\"SnowSky DISC\"]}", 1ull << 36, true) == CARD_FS_EXFAT);
    CHECK(card_format_default("{\"players\":[\"snowsky-os\"],\"models\":[\"SnowSky DISC\",\"SnowSky Echo Nano\"]}", 1ull << 36, true) ==
          CARD_FS_FAT32);
    CHECK(card_format_default("{\"players\":[\"hiby-os\",\"mtouch-os\"]}", 8ull << 30, true) == CARD_FS_EXFAT);
    puts("CARD_FORMAT_TEST json ok");
}

/* ---- After a put-back cut short (D293) ---- */

static bool there(const char *tail) { return !access(at(tail), F_OK); }
static void tidy(void) {
    char cmd[700];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s/card'", root);
    CHECK(!run(cmd));
    put_file(at("card/rs2ii.upt"), "image");
    put_file(at("card/.r1.upt.oasis-partial"), "half an image");
    put_file(at("card/.oasis-update.bin.oasis-partial"), "half");
    put_file(at("card/.oasis/device.json"), "{}");
    put_file(at("card/.oasis/.device.json.oasis-partial"), "{");
    put_file(at("card/.oasis/library.db"), "db");
    put_file(at("card/.oasis/settings-r1/prefs.txt"), "a=1");
    put_file(at("card/.oasis/settings-r1/.prefs.txt.oasis-partial"), "a=");
    put_file(at("card/.oasis/settings-r1/config.ini.part"), "[x");
    put_file(at("card/.oasis/settings/prefs.txt"), "b=1");
    put_file(at("card/.oasis/covers/.x.oasis-partial"), "not a put-back's place: left");
    put_file(at("card/.oasis/library.db.part"), "not a settings copy's: left");
    put_file(at("card/Oasis Backups/2026-11-06 1630 manual/backup.txt"), "made=2026-11-06 16:30\nkind=manual\n");
    put_file(at("card/Oasis Backups/2026-11-06 1630 manual/card/.oasis/.library.db.oasis-partial"), "half");
    put_file(at("card/Oasis Backups/.making 2026-11-07 0900 daily/backup.txt"), "made=2026-11-07 09:00\nkind=daily\n");
    put_file(at("card/Oasis Backups/.making 2026-11-07 0900 daily/player/prefs.txt"), "x");
    put_file(at("card/oasis/oasis-core/.oasis-ui.oasis-partial"), "half");
    put_file(at("card/oasis/oasis-core/oasis-ui"), "whole");
    put_file(at("card/Music/.song.flac.oasis-partial"), "the computer's to tidy");
    put_file(at("card/.oasis-sync/.card.json.oasis-partial"), "the computer's to tidy");
    put_file(at("card/.oasis-partial"), "no name before it: not a put-back's");
    mkdir(at("card/.dir.oasis-partial"), 0755); /* a folder is never taken */
    char card[600];
    snprintf(card, sizeof(card), "%s/card", root);
    CHECK(card_tidy(card) == 8);
    CHECK(there("card/rs2ii.upt") && !there("card/.r1.upt.oasis-partial") && !there("card/.oasis-update.bin.oasis-partial"));
    CHECK(there("card/.oasis/device.json") && !there("card/.oasis/.device.json.oasis-partial") && there("card/.oasis/library.db"));
    CHECK(there("card/.oasis/settings-r1/prefs.txt") && !there("card/.oasis/settings-r1/.prefs.txt.oasis-partial") &&
          !there("card/.oasis/settings-r1/config.ini.part") && there("card/.oasis/settings/prefs.txt"));
    CHECK(there("card/.oasis/covers/.x.oasis-partial") && there("card/.oasis/library.db.part"));
    CHECK(there("card/Oasis Backups/2026-11-06 1630 manual/backup.txt") &&
          !there("card/Oasis Backups/2026-11-06 1630 manual/card/.oasis/.library.db.oasis-partial"));
    CHECK(!there("card/Oasis Backups/.making 2026-11-07 0900 daily"));
    CHECK(!there("card/oasis/oasis-core/.oasis-ui.oasis-partial") && there("card/oasis/oasis-core/oasis-ui"));
    CHECK(there("card/Music/.song.flac.oasis-partial") && there("card/.oasis-sync/.card.json.oasis-partial"));
    CHECK(there("card/.oasis-partial") && there("card/.dir.oasis-partial"));
    CHECK(card_tidy(card) == 0); /* nothing left to take */
    /* A whole backup is looked through once, then noted (D311): one found again is not walked, one new is. */
    char note[200];
    CHECK(read_file(at("card/.oasis/tidied-backups.txt"), note, sizeof(note)) && !strcmp(note, "2026-11-06 1630 manual\n"));
    put_file(at("card/Oasis Backups/2026-11-06 1630 manual/card/.oasis/.x.oasis-partial"), "nothing writes here now");
    put_file(at("card/Oasis Backups/2026-11-08 0900 daily/backup.txt"), "made=2026-11-08 09:00\nkind=daily\n");
    put_file(at("card/Oasis Backups/2026-11-08 0900 daily/player/a/b/c/.d.oasis-partial"), "half");
    CHECK(card_tidy(card) == 1);
    CHECK(there("card/Oasis Backups/2026-11-06 1630 manual/card/.oasis/.x.oasis-partial") &&
          !there("card/Oasis Backups/2026-11-08 0900 daily/player/a/b/c/.d.oasis-partial"));
    CHECK(read_file(at("card/.oasis/tidied-backups.txt"), note, sizeof(note)) && strstr(note, "2026-11-06 1630 manual\n") &&
          strstr(note, "2026-11-08 0900 daily\n"));
    CHECK(!unlink(at("card/.oasis/tidied-backups.txt")) && card_tidy(card) == 1); /* the note gone: all looked at again */
    CHECK(!there("card/Oasis Backups/2026-11-06 1630 manual/card/.oasis/.x.oasis-partial"));
    snprintf(cmd, sizeof(cmd), "rm -rf '%s/card/Oasis Backups/2026-11-06 1630 manual'", root);
    CHECK(!run(cmd) && card_tidy(card) == 0); /* a backup gone leaves the note */
    CHECK(read_file(at("card/.oasis/tidied-backups.txt"), note, sizeof(note)) && !strcmp(note, "2026-11-08 0900 daily\n"));
    CHECK(card_tidy(at("no-card")) == 0);
    puts("CARD_FORMAT_TEST tidy ok");
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: card-format-test <empty folder>\n");
        return 2;
    }
    root = argv[1];
    layouts();
    labels();
    json();
    tidy();
    guards();
    images();
    printf("CARD_FORMAT_TEST_OK %d checks\n", checks);
    return 0;
}
