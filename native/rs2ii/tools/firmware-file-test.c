/* firmware_file.c on its own, on small images it builds, and any real one named on the command
 * line (D109). Built and run by tools/asan-check.sh. Needs genisoimage and md5sum.
 *
 *     firmware-file-test                 the cases below
 *     firmware-file-test FILE KERNEL ROOTFS    prints what it makes of a real image, given the
 *                                              partitions as files; needs them built in */
#define FIRMWARE_KERNEL_DEV "/tmp/oasis-firmware-test/kernel"
#define FIRMWARE_ROOTFS_DEV "/tmp/oasis-firmware-test/rootfs"
#include "../src/firmware_file.c"
#include <assert.h>

#define BASE "/tmp/oasis-firmware-test"
#define IMAGE BASE "/image"
#define UPT BASE "/rs2ii.upt"

static void run(const char *command) {
    int rc = system(command);
    if (rc) {
        fprintf(stderr, "failed (%d): %s\n", rc, command);
        abort();
    }
}
static void write_bytes(const char *path, const char *data, size_t length) {
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fwrite(data, 1, length, f) == length);
    fclose(f);
}
/* An image of the packer's shape: a kernel of two pieces and a root filesystem of three, with a
 * list of what they should be. `extra` goes on the end of the list. */
static void build(const char *extra) {
    run("rm -rf " IMAGE " && mkdir -p " IMAGE "/ota_v0 && cd " IMAGE " && printf 'current_version=0\\n' > ota_config.in");
    run("cd " IMAGE "/ota_v0 && printf 1 > ota_v0.ok && "
        "head -c 3000 /dev/zero | tr '\\0' K > k0 && head -c 1000 /dev/zero | tr '\\0' L > k1 && "
        "head -c 5000 /dev/zero | tr '\\0' R > r0 && head -c 5000 /dev/zero | tr '\\0' S > r1 && head -c 123 /dev/zero | tr '\\0' T > r2 && "
        "cat k0 k1 > " BASE "/kernel && cat r0 r1 r2 > " BASE "/rootfs.new && "
        "mv k0 xImage.0000.$(md5sum k0 | cut -c1-32) && mv k1 xImage.0001.$(md5sum k1 | cut -c1-32) && "
        "mv r0 rootfs.squashfs.0000.$(md5sum r0 | cut -c1-32) && mv r1 rootfs.squashfs.0001.$(md5sum r1 | cut -c1-32) && "
        "mv r2 rootfs.squashfs.0002.$(md5sum r2 | cut -c1-32) && "
        "printf 'ota_version=0\\n\\nimg_type=kernel\\nimg_name=xImage\\nimg_size=4000\\nimg_md5=%s\\n\\n"
        "img_type=rootfs\\nimg_name=rootfs.squashfs\\nimg_size=10123\\nimg_md5=%s\\n' "
        "$(md5sum < " BASE "/kernel | cut -c1-32) $(md5sum < " BASE "/rootfs.new | cut -c1-32) > ota_update.in");
    if (extra) {
        char command[400];
        snprintf(command, sizeof(command), "printf '%s' >> " IMAGE "/ota_v0/ota_update.in", extra);
        run(command);
    }
}
static void pack(void) {
    run("rm -f " UPT " && genisoimage -quiet -R -o " UPT " " IMAGE " 2>/dev/null");
}
int main(int argc, char **argv) {
    if (argc == 4) { /* a real one: the partitions copied to the two names above first */
        volatile int percent = 0;
        printf("%s: %d (%d%%)\n", argv[1], firmware_file_check(argv[1], &percent), percent);
        return 0;
    }
    run("rm -rf " BASE " && mkdir -p " BASE);

    /* MD5, against the known answers. */
    {
        static const struct {
            const char *text, *md5;
        } KNOWN[] = {
            {"", "d41d8cd98f00b204e9800998ecf8427e"},
            {"abc", "900150983cd24fb0d6963f7d28e17f72"},
            {"12345678901234567890123456789012345678901234567890123456789012345678901234567890", "57edf4a22be3c955ac49da2e2107b67a"},
        };
        for (size_t i = 0; i < sizeof(KNOWN) / sizeof(KNOWN[0]); i++) {
            Md5 m;
            char hex[33];
            md5_start(&m);
            md5_add(&m, (const unsigned char *)KNOWN[i].text, strlen(KNOWN[i].text));
            md5_hex(&m, hex);
            assert(!strcmp(hex, KNOWN[i].md5));
        }
    }

    /* Found by its own name in any case, and by no other. */
    {
        char found[200];
        run("mkdir -p " BASE "/card && : > " BASE "/card/update.upt && : > " BASE "/card/r3proii.upt && mkdir " BASE "/card/rs2ii.upt.d");
        assert(!firmware_file_find(BASE "/card", "rs2ii", found, sizeof(found)) && !found[0]);
        assert(!firmware_file_find(BASE "/card", NULL, found, sizeof(found)));
        assert(!firmware_file_find(BASE "/nowhere", "rs2ii", found, sizeof(found)));
        run(": > " BASE "/card/RS2II.UPT");
        assert(firmware_file_find(BASE "/card", "rs2ii", found, sizeof(found)) && !strcmp(found, BASE "/card/RS2II.UPT"));
    }

    /* One that differs from what is on the player, with the same kernel: ready, and all of it read. */
    build(NULL);
    run("head -c 20000 /dev/zero | tr '\\0' O > " BASE "/rootfs");
    pack();
    volatile int percent = -1;
    assert(firmware_file_check(UPT, &percent) == FIRMWARE_READY);
    assert(percent == 100);

    /* What the player runs now: the same. */
    run("cp " BASE "/rootfs.new " BASE "/rootfs");
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_SAME);

    /* A longer partition than the image, as they always are: only the image's length counts. */
    run("cp " BASE "/rootfs.new " BASE "/rootfs && head -c 500 /dev/zero >> " BASE "/rootfs");
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_SAME);
    run("head -c 500 /dev/zero | tr '\\0' Z > " BASE "/kernel.tail");

    /* Another kernel, as HiBy's own firmware on a player running Sonix's: the recovery key's, before anything else is
     * read (D345). */
    run("mv " BASE "/kernel " BASE "/kernel.good && head -c 4000 /dev/zero | tr '\\0' X > " BASE "/kernel");
    percent = -1;
    assert(firmware_file_check(UPT, &percent) == FIRMWARE_OTHER_KERNEL);
    assert(percent >= 0 && percent < 25);
    run("mv " BASE "/kernel.good " BASE "/kernel");

    /* A partition that cannot be read is no answer to go on. */
    run("mv " BASE "/kernel " BASE "/kernel.good");
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_WRONG);
    run("mv " BASE "/kernel.good " BASE "/kernel");

    /* A byte changed, in the last piece. */
    run("cp " UPT " " BASE "/good.upt");
    {
        FILE *f = fopen(UPT, "r+b");
        assert(f);
        unsigned char *all = malloc(4 * 1024 * 1024);
        size_t n = fread(all, 1, 4 * 1024 * 1024, f);
        unsigned char *at = memmem(all, n, "TTTTTTTT", 8);
        assert(at);
        at[50] = 'U';
        fseek(f, 0, SEEK_SET);
        assert(fwrite(all, 1, n, f) == n);
        fclose(f);
        free(all);
    }
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_DAMAGED);

    /* Cut short, at several places. */
    {
        struct stat st;
        assert(!stat(BASE "/good.upt", &st));
        static const long CUTS[] = {0, 100, 16 * 2048, 16 * 2048 + 2047, 20 * 2048, 30 * 2048};
        for (size_t i = 0; i < sizeof(CUTS) / sizeof(CUTS[0]); i++) {
            char command[200];
            assert(CUTS[i] < st.st_size);
            snprintf(command, sizeof(command), "head -c %ld " BASE "/good.upt > " UPT, CUTS[i]);
            run(command);
            assert(firmware_file_check(UPT, NULL) == FIRMWARE_DAMAGED);
        }
        char command[200];
        snprintf(command, sizeof(command), "head -c %ld " BASE "/good.upt > " UPT, (long)st.st_size - 2048 * 3);
        run(command);
        int cut = firmware_file_check(UPT, NULL);
        assert(cut == FIRMWARE_DAMAGED || cut == FIRMWARE_SAME); /* mkisofs pads its end: that much may be padding */
    }

    /* Not an image at all. */
    write_bytes(UPT, "this is not firmware", 20);
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_DAMAGED);
    assert(firmware_file_check(BASE "/no-such-file", NULL) == FIRMWARE_DAMAGED);

    /* A piece gone: its size missing, and then with the list claiming less, its number. */
    build(NULL);
    run("rm " IMAGE "/ota_v0/rootfs.squashfs.0001.*");
    pack();
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_DAMAGED);
    run("cd " IMAGE "/ota_v0 && sed -i 's/img_size=10123/img_size=5123/' ota_update.in");
    pack();
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_DAMAGED);

    /* No list. */
    build(NULL);
    run("rm " IMAGE "/ota_v0/ota_update.in");
    pack();
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_DAMAGED);

    /* The two small files the recovery copies first, and stops without (D242): none, another version, no mark. */
    build(NULL);
    run("rm " IMAGE "/ota_config.in");
    pack();
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_DAMAGED);
    build(NULL);
    run("printf 'current_version=1\\n' > " IMAGE "/ota_config.in");
    pack();
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_DAMAGED);
    build(NULL);
    run("printf 'something_else=0\\n' > " IMAGE "/ota_config.in");
    pack();
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_DAMAGED);
    build(NULL);
    run("rm " IMAGE "/ota_v0/ota_v0.ok");
    pack();
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_DAMAGED);

    /* A bootloader in it: this page will not write that, whole as it may be. */
    build("\\nimg_type=uboot\\nimg_name=u-boot.bin\\nimg_size=10\\nimg_md5=00000000000000000000000000000000\\n");
    pack();
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_WRONG);

    /* Too large for the partition. */
    build(NULL);
    run("cd " IMAGE "/ota_v0 && sed -i 's/img_size=10123/img_size=99999999/' ota_update.in");
    pack();
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_WRONG);

    /* No kernel or no root filesystem. */
    build(NULL);
    run("cd " IMAGE "/ota_v0 && sed -i '/img_type=kernel/,+2d' ota_update.in");
    pack();
    assert(firmware_file_check(UPT, NULL) == FIRMWARE_WRONG);

    /* In a thread: asked once, and the answer stays. */
    build(NULL);
    run("head -c 20000 /dev/zero | tr '\\0' O > " BASE "/rootfs");
    pack();
    assert(firmware_file_state(NULL) == FIRMWARE_NOT_LOOKED);
    firmware_file_begin(UPT);
    int state = FIRMWARE_CHECKING, seen;
    for (int i = 0; i < 500 && state == FIRMWARE_CHECKING; i++) {
        usleep(10000);
        state = firmware_file_state(&seen);
    }
    assert(state == FIRMWARE_READY && seen == 100);
    firmware_file_begin(BASE "/no-such-file");
    assert(firmware_file_state(NULL) == FIRMWARE_READY);

    puts("firmware file: all as they should be");
    return 0;
}
