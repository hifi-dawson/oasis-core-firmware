/* The card, when no SonixOS is there to look after it (D72): the steps of
 * Sonix's system.c, whose own start as well runs input threads and opens its
 * databases on the card. Read-only until card_bring_up. Sonix build only. */
#ifdef OASIS_SONIX
#include "card.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <signal.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include "src/system/device/sysserver.h"
#include "device.h"
#include "second_card.h"
#include "usb_release.h"

/* The card's host on the RS2 II and the R1 alike: mmc0 is the RS2 II's second slot and the R1's
 * Wi-Fi (RS2II.md; read on an R1, November 5, 2026). mmc4 on the M1 Plus, whose mmc3 is its Wi-Fi (D200). */
#define SLOT_HOST (oasis_card_host())

/* The block device of the slot, by the host it hangs from: a card put back while
 * the last one's mount is still held comes up under the next number. */
static bool slot_device(const char *host, char *name, size_t size) {
    DIR *d = opendir("/sys/block");
    if (!d)
        return false;
    bool found = false;
    struct dirent *e;
    while (!found && (e = readdir(d))) {
        char path[300], link[200];
        if (strncmp(e->d_name, "mmcblk", 6))
            continue;
        snprintf(path, sizeof(path), "/sys/block/%s/device", e->d_name);
        ssize_t n = readlink(path, link, sizeof(link) - 1);
        if (n <= 0)
            continue;
        link[n] = 0;
        if (strstr(link, host)) {
            snprintf(name, size, "%.60s", e->d_name);
            found = true;
        }
    }
    closedir(d);
    return found;
}
bool card_in_slot(void) {
    char name[64];
    return slot_device(SLOT_HOST, name, sizeof(name));
}
/* The node to mount or lend: its first partition, or the card whole if it has none. */
static bool slot_node(const char *host, char *device, size_t size) {
    char name[64];
    if (!slot_device(host, name, sizeof(name)))
        return false;
    snprintf(device, size, "/dev/%sp1", name);
    if (access(device, F_OK))
        snprintf(device, size, "/dev/%s", name);
    return !access(device, F_OK);
}
static bool is_mounted(const char *root) {
    FILE *f = fopen("/proc/mounts", "r");
    if (!f)
        return false;
    char device[256], point[256];
    bool found = false;
    while (!found && fscanf(f, "%255s %255s %*[^\n]", device, point) == 2)
        found = !strcmp(point, root);
    fclose(f);
    return found;
}
bool card_readable(const char *root) {
    DIR *d = opendir(root);
    if (!d)
        return false;
    errno = 0;
    readdir(d); /* "." on a live mount, NULL with EIO on a dead one */
    bool alive = !errno;
    closedir(d);
    return alive;
}
/* The kernel's own first, then the stock daemon, whose busybox mount reaches
 * the helpers the kernel has not (NTFS), as Sonix's mount_sd has it. */
static bool mount_as(const char *device, const char *root, const char *type, unsigned long flags) {
    /* As the firmware's own mount has it, where the row says (D273), and plainly if the kernel refuses that. */
    const char *asked = oasis_device()->card_options;
    const char *data = !asked ? NULL : !strcmp(type, "exfat") ? asked : !strcmp(type, "vfat") ? "iocharset=utf8" : NULL;
    return (data && !mount(device, root, type, flags, data)) || !mount(device, root, type, flags, NULL);
}
static bool mount_device(const char *device, const char *root) {
    static const char *const types[] = {"exfat", "vfat", "ext4", "ext3", "ext2"};
    for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        if (mount_as(device, root, types[i], MS_NOATIME)) {
            printf("OASIS_CARD mounted %s as %s\n", device, types[i]);
            return true;
        }
    /* Locked, or the kernel will not write to it: it can still be played (D106). */
    for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        if (mount_as(device, root, types[i], MS_NOATIME | MS_RDONLY)) {
            printf("OASIS_CARD mounted %s as %s, read-only\n", device, types[i]);
            return true;
        }
    if (!sysserver_mount(device, root) && is_mounted(root)) {
        printf("OASIS_CARD mounted %s by sys_server\n", device);
        return true;
    }
    return false;
}
static bool bring_up(const char *host, const char *root) {
    char name[64];
    if (is_mounted(root)) {
        if (slot_device(host, name, sizeof(name)) && card_readable(root))
            return true;
        /* What a card pulled leaves behind. Detached, it frees the place at once. */
        if (umount(root) && umount2(root, MNT_DETACH)) {
            printf("OASIS_CARD cannot clear %s: %s\n", root, strerror(errno));
            return false;
        }
    }
    char device[80];
    return slot_node(host, device, sizeof(device)) && mount_device(device, root) && card_readable(root);
}
bool card_bring_up(const char *root) { return bring_up(SLOT_HOST, root); }
bool card_mounted(const char *root) { return is_mounted(root); }
int card_disk_ro(void) {
    char name[64], path[128], text[8] = "";
    if (!slot_device(SLOT_HOST, name, sizeof(name)))
        return -1;
    snprintf(path, sizeof(path), "/sys/block/%s/ro", name);
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    bool read = fgets(text, sizeof(text), f) != NULL;
    fclose(f);
    return read ? text[0] == '1' : -1;
}
bool card_unmount(const char *root) {
    sync();
    for (int i = 0; i < 10 && is_mounted(root); i++) {
        if (!umount(root))
            break;
        printf("OASIS_CARD busy for the format: %s\n", strerror(errno));
        usleep(300 * 1000);
    }
    return !is_mounted(root);
}
void card_release(const char *root) {
    if (!is_mounted(root))
        return;
    sync();
    if (!umount(root))
        puts("OASIS_CARD released");
    else if (!mount(NULL, root, NULL, MS_REMOUNT | MS_RDONLY, NULL))
        puts("OASIS_CARD busy, read-only for the power-off");
    else
        printf("OASIS_CARD could not be released: %s\n", strerror(errno));
}

/* USB transfer (D73), the card reader as Sonix's usb.c builds it, in the gadget
 * DAC mode also uses. The one controller takes one gadget, so ADB's comes off
 * while the computer has the card, as for DAC mode. */
#define ADB_GADGET "/sys/kernel/config/usb_gadget/adb_demo"
#define ADB_UDC ADB_GADGET "/UDC"
#define READER "/sys/kernel/config/usb_gadget/android0"
#define READER_FILE READER "/functions/mass_storage.0/lun.0/file"
/* Where a kernel takes one gadget at a time (the M1 Plus's refuses a second with ENOMEM), ADB's gadget is the reader
 * while the computer has the card (D217): adbd stopped first, ADB's function and IDs out and the reader's in; back,
 * ADB's IDs and function in and a fresh adbd, as its run script started it, bound once its endpoints are there. The
 * card beside ADB in the one gadget was tried, and the computer never saw it: this adbd resets itself when its port
 * goes, and the kernel takes the gadget off the bus then, the card with it. */
#define ADB_FFS "/dev/usb-ffs/adb"
#define IN_ADB_FILE ADB_GADGET "/functions/mass_storage.0/lun.0/file"
/* The older kernels' one gadget (the F28's 3.10, D273): no configfs, and ADB, the card reader and DAC mode are each a
 * value of its "functions". HiBy's own USB mode lends the card through this same file, as c502:0086. */
#define ANDROID_USB "/sys/class/android_usb/android0"
#define ANDROID_FILE ANDROID_USB "/f_mass_storage/lun/file"
static char adb_controller[64];
static bool lent, in_adb, in_android;
static struct {
    char functions[64], vendor[16], product_id[16], manufacturer[64], product[64];
} android_kept;
static struct {
    char exe[200], vendor[16], product_id[16], manufacturer[64], product[64], serial[64];
    bool ffs_linked;
} adb_kept;

static bool read_line(const char *path, char *out, size_t size) {
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    if (!fgets(out, (int)size, f))
        out[0] = 0;
    fclose(f);
    out[strcspn(out, "\r\n")] = 0;
    return true;
}
/* Straight, not through a shell: a bind has to follow an unbind at once. False
 * when refused, which for a controller already let go of is fine. */
static bool write_line(const char *path, const char *text) {
    char line[100];
    int n = snprintf(line, sizeof(line), "%s\n", text);
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    bool ok = write(fd, line, (size_t)n) == n;
    close(fd);
    return ok;
}
/* The one USB controller's name. */
static bool controller(char *out, size_t size) {
    DIR *d = opendir("/sys/class/udc");
    if (!d)
        return false;
    bool found = false;
    struct dirent *e;
    while (!found && (e = readdir(d)))
        if (e->d_name[0] != '.') {
            snprintf(out, size, "%.60s", e->d_name);
            found = true;
        }
    closedir(d);
    return found;
}
static bool android_usb(void) { return !access(ANDROID_USB "/functions", F_OK); }
bool card_computer_attached(void) {
    char name[64], path[120], state[32], speed[32];
    /* Configured or not: Windows with no driver for ADB's gadget addresses it, then suspends it (D401, issue 15). */
    if (android_usb()) /* its controller's own state says "not attached" whatever the host is doing */
        return read_line(ANDROID_USB "/state", state, sizeof(state)) && usb_state_is_computer(state, NULL);
    if (!controller(name, sizeof(name)))
        return false;
    snprintf(path, sizeof(path), "/sys/class/udc/%s/state", name);
    if (!read_line(path, state, sizeof(state)))
        return false;
    snprintf(path, sizeof(path), "/sys/class/udc/%s/current_speed", name);
    return usb_state_is_computer(state, read_line(path, speed, sizeof(speed)) ? speed : NULL);
}
const char *card_adb_controller(void) {
    return adb_controller;
}
bool card_lent_ejected(void) {
    char file[100];
    return lent && read_line(in_android ? ANDROID_FILE : in_adb ? IN_ADB_FILE : READER_FILE, file, sizeof(file)) && !file[0];
}
/* adbd (D217): its process, whether one is still there (a zombie its run script has not reaped is not), and a fresh
 * one started as that script starts it, detached, with nothing of Oasis's open and its output where the script puts
 * it. */
static pid_t adbd_pid(void) {
    DIR *d = opendir("/proc");
    pid_t found = 0;
    struct dirent *e;
    char path[64], name[32];
    while (d && !found && (e = readdir(d)))
        if (e->d_name[0] >= '1' && e->d_name[0] <= '9') {
            snprintf(path, sizeof(path), "/proc/%.20s/comm", e->d_name);
            if (read_line(path, name, sizeof(name)) && !strcmp(name, "adbd"))
                found = (pid_t)atoi(e->d_name);
        }
    if (d)
        closedir(d);
    return found;
}
static bool alive(pid_t pid) {
    char path[48], line[200];
    snprintf(path, sizeof(path), "/proc/%d/stat", (int)pid);
    if (!read_line(path, line, sizeof(line)))
        return false;
    const char *s = strrchr(line, ')');
    return s && s[1] == ' ' && s[2] != 'Z' && s[2] != 'X';
}
static void adbd_stop(pid_t pid) {
    kill(pid, SIGTERM);
    for (int i = 0; i < 30 && alive(pid); i++)
        usleep(100 * 1000);
    if (alive(pid)) {
        kill(pid, SIGKILL);
        usleep(300 * 1000);
    }
}
static void adbd_start(const char *exe) {
    pid_t child = fork();
    if (child < 0)
        return;
    if (!child) {
        if (fork())
            _exit(0);
        setsid();
        for (int fd = 0; fd < 1024; fd++)
            close(fd);
        if (open("/dev/null", O_RDONLY) == 0 && open("/tmp/adbd.log", O_WRONLY | O_CREAT | O_APPEND, 0644) == 1)
            dup2(1, 2);
        execl(exe, exe, (char *)NULL);
        _exit(127);
    }
    waitpid(child, NULL, 0);
}
void card_take_back(void) {
    if (!lent)
        return;
    lent = false;
    if (in_android) { /* D273: off the port first, as a host holding the medium locked has the write refused */
        in_android = false;
        char file[100] = "x";
        write_line(ANDROID_USB "/enable", "0");
        for (int i = 0; i < 20 && file[0]; i++) {
            if (i)
                usleep(100 * 1000);
            write_line(ANDROID_FILE, "");
            if (!read_line(ANDROID_FILE, file, sizeof(file)))
                file[0] = 0;
        }
        write_line(ANDROID_USB "/idVendor", android_kept.vendor);
        write_line(ANDROID_USB "/idProduct", android_kept.product_id);
        write_line(ANDROID_USB "/iManufacturer", android_kept.manufacturer);
        write_line(ANDROID_USB "/iProduct", android_kept.product);
        write_line(ANDROID_USB "/functions", android_kept.functions);
        write_line(ANDROID_USB "/enable", "1");
        printf("OASIS_CARD taken back, USB as %s again%s\n", android_kept.functions, file[0] ? ", the card still held" : "");
        return;
    }
    if (in_adb) { /* D217: the reader out of ADB's gadget, ADB's IDs and function back, and a fresh adbd */
        in_adb = false;
        write_line(ADB_UDC, "");
        write_line(IN_ADB_FILE, "");
        unlink(ADB_GADGET "/configs/c.1/mass_storage.0");
        rmdir(ADB_GADGET "/functions/mass_storage.0");
        write_line(ADB_GADGET "/idVendor", adb_kept.vendor);
        write_line(ADB_GADGET "/idProduct", adb_kept.product_id);
        write_line(ADB_GADGET "/strings/0x409/manufacturer", adb_kept.manufacturer);
        write_line(ADB_GADGET "/strings/0x409/product", adb_kept.product);
        write_line(ADB_GADGET "/strings/0x409/serialnumber", adb_kept.serial);
        if (adb_kept.ffs_linked && symlink(ADB_GADGET "/functions/ffs.adb", ADB_GADGET "/configs/c.1/ffs.adb") &&
            errno != EEXIST)
            printf("OASIS_CARD ADB's function not linked again: %s\n", strerror(errno));
        if (adb_kept.exe[0]) {
            adbd_start(adb_kept.exe);
            for (int i = 0; i < 50 && access(ADB_FFS "/ep1", F_OK); i++)
                usleep(100 * 1000);
        }
        bool bound = !adb_controller[0];
        char now_on[64];
        for (int i = 0; i < 10 && !bound; i++) {
            if (i)
                usleep(300 * 1000);
            /* the run script's own watch may have bound it first (D218) */
            bound = write_line(ADB_UDC, adb_controller) ||
                    (read_line(ADB_UDC, now_on, sizeof(now_on)) && !strcmp(now_on, adb_controller));
        }
        printf("OASIS_CARD taken back from ADB's place, adbd %d, ADB %s\n", (int)adbd_pid(),
               !adb_controller[0] ? "was off" : bound ? "bound again" : "not bound again");
        return;
    }
    /* Off the controller first: a host holding the medium locked has the write refused. */
    write_line(READER "/UDC", "");
    write_line(READER_FILE, "");
    unlink(READER "/configs/c.1/mass_storage.0");
    rmdir(READER "/functions/mass_storage.0"); /* lets go of the card whatever the host did */
    if (adb_controller[0])
        write_line(ADB_UDC, adb_controller);
    puts("OASIS_CARD taken back");
}
bool card_held_elsewhere(const char *root, char *who, size_t size) {
    char self[256] = "", link[320], path[96];
    ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
    self[n > 0 ? n : 0] = 0;
    size_t len = strlen(root);
    DIR *proc = opendir("/proc");
    if (!proc)
        return false;
    bool held = false;
    struct dirent *p;
    while (!held && (p = readdir(proc))) {
        int pid = atoi(p->d_name);
        if (pid <= 0 || pid == getpid())
            continue;
        snprintf(path, sizeof(path), "/proc/%d/exe", pid);
        n = readlink(path, link, sizeof(link) - 1);
        if (n > 0 && self[0] && (link[n] = 0, !strcmp(link, self))) /* Oasis's own, forked */
            continue;
        snprintf(path, sizeof(path), "/proc/%d/fd", pid);
        DIR *fds = opendir(path);
        if (!fds)
            continue;
        struct dirent *f;
        while (!held && (f = readdir(fds))) {
            char fd_path[128];
            snprintf(fd_path, sizeof(fd_path), "/proc/%d/fd/%.20s", pid, f->d_name);
            n = f->d_name[0] == '.' ? -1 : readlink(fd_path, link, sizeof(link) - 1);
            if (n <= 0)
                continue;
            link[n] = 0;
            held = !strncmp(link, root, len) && (link[len] == '/' || !link[len]);
        }
        closedir(fds);
        if (held) {
            snprintf(path, sizeof(path), "/proc/%d/comm", pid);
            FILE *c = fopen(path, "r");
            if (!c || !fgets(who, (int)size, c))
                snprintf(who, size, "%d", pid);
            if (c)
                fclose(c);
            who[strcspn(who, "\r\n")] = 0;
        }
    }
    closedir(proc);
    return held;
}
/* The card in ADB's place (D217): what ADB's gadget had kept, off the port, adbd stopped, ADB's function out, the
 * reader's IDs and its function given the card, on the port again: the computer sees the reader the HiBys show. */
static bool lend_in_adb(const char *device) {
    char name[64], file[100] = "", path[48], cmd[900];
    if (!controller(name, sizeof(name))) {
        card_take_back();
        return false;
    }
    in_adb = true;
    read_line(ADB_GADGET "/idVendor", adb_kept.vendor, sizeof(adb_kept.vendor));
    read_line(ADB_GADGET "/idProduct", adb_kept.product_id, sizeof(adb_kept.product_id));
    read_line(ADB_GADGET "/strings/0x409/manufacturer", adb_kept.manufacturer, sizeof(adb_kept.manufacturer));
    read_line(ADB_GADGET "/strings/0x409/product", adb_kept.product, sizeof(adb_kept.product));
    read_line(ADB_GADGET "/strings/0x409/serialnumber", adb_kept.serial, sizeof(adb_kept.serial));
    struct stat st;
    adb_kept.ffs_linked = !lstat(ADB_GADGET "/configs/c.1/ffs.adb", &st);
    adb_kept.exe[0] = 0;
    pid_t pid = adbd_pid();
    write_line(ADB_UDC, "");
    if (pid) {
        snprintf(path, sizeof(path), "/proc/%d/exe", (int)pid);
        ssize_t n = readlink(path, adb_kept.exe, sizeof(adb_kept.exe) - 1);
        adb_kept.exe[n > 0 ? n : 0] = 0;
        adbd_stop(pid);
    }
    unlink(ADB_GADGET "/configs/c.1/ffs.adb");
    snprintf(cmd, sizeof(cmd),
             "cd " ADB_GADGET " && echo 0x32BB > idVendor; echo 0x0101 > idProduct; "
             "echo HiBy > strings/0x409/manufacturer; echo '%s' > strings/0x409/product; "
             "echo 'HiBy %s' > strings/0x409/serialnumber; "
             "mkdir -p functions/mass_storage.0 && "
             "echo 0 > functions/mass_storage.0/lun.0/ro; echo 1 > functions/mass_storage.0/lun.0/removable; "
             "echo 1 > functions/mass_storage.0/lun.0/nofua; echo 0 > functions/mass_storage.0/lun.0/cdrom; "
             "echo %s > functions/mass_storage.0/lun.0/file; "
             "[ -e configs/c.1/mass_storage.0 ] || ln -s functions/mass_storage.0 configs/c.1",
             oasis_device()->product, oasis_device()->product, device);
    int rc = system(cmd);
    read_line(IN_ADB_FILE, file, sizeof(file));
    if (strcmp(file, device) || !write_line(ADB_UDC, name)) {
        printf("OASIS_CARD not lent in ADB's place: rc=%d file=%s errno=%d\n", rc, file, errno);
        card_take_back();
        return false;
    }
    printf("OASIS_CARD lent %s in ADB's place on %s, adbd %s\n", device, name, adb_kept.exe[0] ? "stopped" : "not running");
    return true;
}
/* The card through android_usb (D273): what the port was kept, off the bus, the reader's IDs and function and the card,
 * on the bus again. adbd is left running, and finds its function again when the port goes back. */
static bool lend_android(const char *device) {
    char file[100] = "", maker[32];
    in_android = true;
    read_line(ANDROID_USB "/functions", android_kept.functions, sizeof(android_kept.functions));
    read_line(ANDROID_USB "/idVendor", android_kept.vendor, sizeof(android_kept.vendor));
    read_line(ANDROID_USB "/idProduct", android_kept.product_id, sizeof(android_kept.product_id));
    read_line(ANDROID_USB "/iManufacturer", android_kept.manufacturer, sizeof(android_kept.manufacturer));
    read_line(ANDROID_USB "/iProduct", android_kept.product, sizeof(android_kept.product));
    snprintf(maker, sizeof(maker), "%s", oasis_device()->device_name); /* "Surfans F28": the first word */
    maker[strcspn(maker, " ")] = 0;
    write_line(ANDROID_USB "/enable", "0");
    write_line(ANDROID_USB "/idVendor", "c502");
    write_line(ANDROID_USB "/idProduct", "0086");
    write_line(ANDROID_USB "/iManufacturer", maker);
    write_line(ANDROID_USB "/iProduct", oasis_device()->product);
    bool set = write_line(ANDROID_FILE, device) && read_line(ANDROID_FILE, file, sizeof(file)) && !strcmp(file, device) &&
               write_line(ANDROID_USB "/functions", "mass_storage") && write_line(ANDROID_USB "/enable", "1");
    if (!set) {
        printf("OASIS_CARD not lent through android_usb: file=%s errno=%d\n", file, errno);
        card_take_back();
        return false;
    }
    printf("OASIS_CARD lent %s through android_usb, it was %s\n", device, android_kept.functions);
    return true;
}
static bool lend(const char *host, const char *root) {
    char device[80];
    if (!slot_node(host, device, sizeof(device)))
        return false;
    usb_release_take_back("sharing the card"); /* ADB's binding read below, and put back after (D317) */
    sync();
    /* Never lent while mounted, as two writers corrupt it: Sonix goes on regardless, this does not. */
    for (int i = 0; i < 5 && is_mounted(root) && umount(root); i++) {
        printf("OASIS_CARD busy: %s\n", strerror(errno));
        usleep(300 * 1000);
    }
    if (is_mounted(root))
        return false;
    if (!read_line(ADB_UDC, adb_controller, sizeof(adb_controller)))
        adb_controller[0] = 0;
    lent = true;
    if (android_usb())
        return lend_android(device);
    struct stat st;
    if (!stat(ADB_GADGET, &st) && mkdir(READER, 0755) && errno != EEXIST) { /* one gadget at a time (D217) */
        printf("OASIS_CARD no second gadget (%s): the card in ADB's place\n", strerror(errno));
        return lend_in_adb(device);
    }
    char cmd[2048];
    snprintf(cmd, sizeof(cmd),
             "mkdir -p " READER "/strings/0x409 " READER "/configs/c.1/strings/0x409 && cd " READER " && "
             "echo 0x00 > bDeviceClass; echo 0x00 > bDeviceSubClass; echo 0x00 > bDeviceProtocol; "
             "echo 0x0200 > bcdUSB; echo 0x0100 > bcdDevice; echo 0x32BB > idVendor; echo 0x0101 > idProduct; "
             "echo HiBy > strings/0x409/manufacturer; echo '%s' > strings/0x409/product; "
             "echo 'HiBy %s' > strings/0x409/serialnumber; "
             "echo 500 > configs/c.1/MaxPower; echo 0x80 > configs/c.1/bmAttributes; "
             "echo storage > configs/c.1/strings/0x409/configuration; "
             "for l in configs/c.1/*; do [ -L \"$l\" ] && rm -f \"$l\"; done; "
             "mkdir -p functions/mass_storage.0; "
             "echo 0 > functions/mass_storage.0/lun.0/ro; echo 1 > functions/mass_storage.0/lun.0/removable; "
             "echo 1 > functions/mass_storage.0/lun.0/nofua; echo 0 > functions/mass_storage.0/lun.0/cdrom; "
             "echo %s > functions/mass_storage.0/lun.0/file; "
             "ln -s functions/mass_storage.0 configs/c.1",
             oasis_device()->product, oasis_device()->product, device);
    int rc = system(cmd);
    /* Built before ADB comes off, then the one write straight after the other:
     * adbd binds its gadget again as soon as it sees it off, and a bind that
     * loses to it is refused as busy. DAC mode wins the same way. */
    char name[64], file[100] = "", bound[64] = "";
    bool taken = false;
    read_line(READER_FILE, file, sizeof(file));
    if (!strcmp(file, device) && controller(name, sizeof(name)))
        for (int i = 0; i < 5 && !taken; i++) {
            if (i)
                usleep(50 * 1000);
            if (adb_controller[0])
                write_line(ADB_UDC, "");
            taken = write_line(READER "/UDC", name);
        }
    read_line(READER "/UDC", bound, sizeof(bound));
    if (!taken || !bound[0]) {
        printf("OASIS_CARD not lent: rc=%d file=%s udc=%s errno=%d\n", rc, file, bound, errno);
        card_take_back();
        return false;
    }
    printf("OASIS_CARD lent %s, ADB was on %s\n", device, adb_controller[0] ? adb_controller : "nothing");
    return true;
}
bool card_lend(const char *root) { return lend(SLOT_HOST, root); }

/* The second slot (D411). SECOND_CARD_ROOT goes through a link (/data is /usr/data), and /proc has a mount and an open
 * file by their real place, so that is what it is mounted, looked for and lent by. Its folder is in the player's own
 * storage: /mnt, where the first card is, is the image's and cannot be written. */
static const char *second_host(void) { return oasis_device()->second_host; }
static const char *second_place(void) {
    static char place[300];
    if (!place[0]) {
        char above[] = SECOND_CARD_ROOT, real[4096];
        char *last = strrchr(above, '/');
        *last = 0;
        if (mkdir(above, 0755) && errno != EEXIST)
            printf("OASIS_CARD no folder %s: %s\n", above, strerror(errno));
        if (!realpath(above, real) || strlen(real) > 200)
            return SECOND_CARD_ROOT;
        snprintf(place, sizeof(place), "%.200s/%s", real, last + 1);
    }
    return place;
}
bool card_second_in_slot(void) {
    char name[64];
    return second_host() && slot_device(second_host(), name, sizeof(name));
}
bool card_second_bring_up(void) {
    if (!card_second_in_slot()) {
        card_second_release(); /* what one pulled left behind */
        return false;
    }
    /* HiBy's system server takes the empty folders there away (rmdir) when it starts. */
    if (mkdir(second_place(), 0755) && errno != EEXIST) {
        printf("OASIS_CARD no folder for the second card: %s\n", strerror(errno));
        return false;
    }
    return bring_up(second_host(), second_place());
}
bool card_second_readable(void) { return is_mounted(second_place()) && card_readable(second_place()); }
void card_second_release(void) {
    if (!second_host() || !is_mounted(second_place()))
        return;
    sync();
    if (card_second_in_slot())
        card_release(second_place());
    else if (umount2(second_place(), MNT_DETACH))
        printf("OASIS_CARD cannot clear the second card's place: %s\n", strerror(errno));
}
bool card_second_lend(void) { return second_host() && lend(second_host(), second_place()); }
bool card_second_held_elsewhere(char *who, size_t size) { return card_held_elsewhere(second_place(), who, size); }
bool card_second_id(char *out, size_t size) {
    char name[64], path[128], cid[64] = "", device[80];
    unsigned char first[512] = {0};
    if (!second_host() || !slot_device(second_host(), name, sizeof(name)) || !slot_node(second_host(), device, sizeof(device)))
        return false;
    snprintf(path, sizeof(path), "/sys/block/%s/device/cid", name);
    if (!read_line(path, cid, sizeof(cid)) || !cid[0])
        return false;
    int fd = open(device, O_RDONLY | O_CLOEXEC);
    ssize_t n = fd < 0 ? -1 : read(fd, first, sizeof(first));
    if (fd >= 0)
        close(fd);
    /* exFAT's and FAT32's serial numbers, where each has it; none for another file system. */
    const unsigned char *s = n != (ssize_t)sizeof(first) ? NULL
                             : !memcmp(first + 3, "EXFAT   ", 8) ? first + 100
                             : !memcmp(first + 82, "FAT32   ", 8) ? first + 67 : NULL;
    snprintf(out, size, "%s-%08x", cid, s ? s[0] | (unsigned)s[1] << 8 | (unsigned)s[2] << 16 | (unsigned)s[3] << 24 : 0u);
    return true;
}
#endif
