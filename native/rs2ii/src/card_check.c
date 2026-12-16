/* Check card: everything that can be tried on the PC (card_check.h). */
#include "card_check.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <signal.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MIB (1024ull * 1024)
#define MEMORY_KEPT (4 * MIB) /* left for Oasis and the guardian beside the checker */

static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

uint64_t card_check_estimate(int fs, uint64_t clusters, uint64_t fat_bytes) {
    if (fs == CARD_FS_EXFAT) /* three bitmaps of a bit a cluster, the folders walked and the program's buffers */
        return 3 * ((clusters + 7) / 8) + 4 * MIB;
    /* fsck.fat: the FAT read in and an owner for each cluster (Compás's rule), or the two copies compared, whichever is
     * more; a quarter more, and 2 MiB. */
    uint64_t base = fat_bytes + 8 * clusters;
    if (2 * fat_bytes > base)
        base = 2 * fat_bytes;
    return base + base / 4 + 2 * MIB;
}

bool card_check_geometry(int fd, int *fs, uint64_t *clusters, uint64_t *fat_bytes) {
    uint8_t s[512], b[512];
    *fs = -1;
    *clusters = *fat_bytes = 0;
    if (pread(fd, s, sizeof(s), 0) != (ssize_t)sizeof(s))
        return false;
    uint64_t start = 0;
    bool boot_here = !memcmp(s + 3, "EXFAT   ", 8) || !memcmp(s + 82, "FAT32   ", 8);
    if (!boot_here && s[510] == 0x55 && s[511] == 0xAA && get32(s + 446 + 8))
        start = get32(s + 446 + 8);
    if (pread(fd, b, sizeof(b), (off_t)(start * 512)) != (ssize_t)sizeof(b) || b[510] != 0x55 || b[511] != 0xAA)
        return false;
    if (!memcmp(b + 3, "EXFAT   ", 8)) {
        *fs = CARD_FS_EXFAT;
        *clusters = get32(b + 92);
        return *clusters > 0;
    }
    if (!memcmp(b + 82, "FAT32   ", 8)) {
        unsigned bps = get16(b + 11), spc = b[13];
        uint64_t reserved = get16(b + 14), fats = b[16], fat_size = get32(b + 36);
        uint64_t total = get16(b + 19) ? get16(b + 19) : get32(b + 32);
        uint64_t data = reserved + fats * fat_size;
        if (bps < 512 || !spc || !fat_size || total <= data)
            return false;
        *fs = CARD_FS_FAT32;
        *clusters = (total - data) / spc;
        *fat_bytes = fat_size * bps;
        return true;
    }
    return false;
}

uint64_t card_check_free(const char *meminfo_path) {
    FILE *f = fopen(meminfo_path, "r");
    if (!f)
        return 0;
    char line[200];
    unsigned long long available = 0, free = 0, buffers = 0, cached = 0, kb;
    bool has_available = false;
    while (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "MemAvailable: %llu kB", &kb) == 1)
            available = kb, has_available = true;
        else if (sscanf(line, "MemFree: %llu kB", &kb) == 1)
            free = kb;
        else if (sscanf(line, "Buffers: %llu kB", &kb) == 1)
            buffers = kb;
        else if (sscanf(line, "Cached: %llu kB", &kb) == 1)
            cached = kb;
    }
    fclose(f);
    return (has_available ? available : free + buffers + cached) * 1024;
}

int card_check_guards(const CardFormatPlaces *p, CardFormatCard *c, int mode, uint64_t free_bytes, int battery, bool cable,
                      int *fs, char *detail, size_t size) {
    CardFormatPlaces q = card_check_places(p, mode);
    *fs = -1;
    int why = card_format_check(&q, c, detail, size);
    if (why != CARD_FORMAT_OK)
        return why;
    int fd = open(c->node, O_RDONLY | O_CLOEXEC);
    uint64_t clusters = 0, fat_bytes = 0;
    bool known = fd >= 0 && card_check_geometry(fd, fs, &clusters, &fat_bytes);
    if (fd >= 0)
        close(fd);
    if (!known) {
        if (size)
            snprintf(detail, size, "%s is neither exFAT nor FAT32", c->node);
        return CARD_CHECK_OTHER_FS;
    }
    uint64_t need = card_check_estimate(*fs, clusters, fat_bytes);
    if (free_bytes < MEMORY_KEPT || need > free_bytes - MEMORY_KEPT) {
        if (size)
            snprintf(detail, size, "needs %llu kB, %llu kB free", (unsigned long long)(need / 1024),
                     (unsigned long long)(free_bytes / 1024));
        return CARD_CHECK_MEMORY;
    }
    if (mode == CARD_CHECK_REPAIR && battery >= 0 && battery < 50 && !(cable && battery >= 20)) {
        if (size)
            snprintf(detail, size, "battery %d%%%s", battery, cable ? " on the cable" : "");
        return CARD_CHECK_BATTERY;
    }
    if (size)
        snprintf(detail, size, "%s, %s, needs %llu kB of %llu kB free", c->disk, *fs == CARD_FS_FAT32 ? "FAT32" : "exFAT",
                 (unsigned long long)(need / 1024), (unsigned long long)(free_bytes / 1024));
    return CARD_FORMAT_OK;
}

CardFormatPlaces card_check_places(const CardFormatPlaces *p, int mode) {
    CardFormatPlaces q = *p;
    q.oasis_on_card = false;
    q.read_only_ok = mode == CARD_CHECK_LOOK;
    return q;
}
char *card_check_output(const char *path, size_t most) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return NULL;
    off_t end = lseek(fd, 0, SEEK_END);
    off_t from = end > (off_t)most ? end - (off_t)most : 0;
    char *text = end >= 0 ? malloc((size_t)(end - from) + 1) : NULL;
    ssize_t n = text ? pread(fd, text, (size_t)(end - from), from) : -1;
    close(fd);
    if (n < 0) {
        free(text);
        return NULL;
    }
    text[n] = 0;
    return text;
}
int card_check_refusal_outcome(int refused) {
    return refused == CARD_FORMAT_BUSY || refused == CARD_FORMAT_IN_USE ? CHECKED_BUSY : CHECKED_OUTCOMES;
}

/* ---- The marker ---- */

static bool sync_folder(const char *path) {
    char copy[1024];
    snprintf(copy, sizeof(copy), "%s", path);
    int fd = open(dirname(copy), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    bool ok = !fsync(fd);
    close(fd);
    return ok;
}
bool card_check_marker_write(const char *path, const CardCheckMarker *m) {
    char part[1100], text[200];
    snprintf(part, sizeof(part), "%s.part", path);
    int n = snprintf(text, sizeof(text), "%s %d %lld %d %lld\n", m->cid[0] ? m->cid : "-", m->fs, m->when, m->pid, m->pid_start);
    int fd = open(part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0)
        return false;
    bool ok = write(fd, text, (size_t)n) == n && !fsync(fd);
    ok = !close(fd) && ok && !rename(part, path);
    return ok && sync_folder(path);
}
bool card_check_marker_read(const char *path, CardCheckMarker *m) {
    memset(m, 0, sizeof(*m));
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    bool ok = fscanf(f, "%39s %d %lld %d %lld", m->cid, &m->fs, &m->when, &m->pid, &m->pid_start) == 5;
    fclose(f);
    if (!strcmp(m->cid, "-"))
        m->cid[0] = 0;
    return ok;
}
long long card_check_pid_start(const char *proc, int pid) {
    char path[300], text[1024];
    snprintf(path, sizeof(path), "%s/%d/stat", proc, pid);
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    size_t n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = 0;
    char *s = strrchr(text, ')'); /* the name can hold spaces and brackets: the fields start after the last ")" */
    if (!s)
        return -1;
    s++;
    for (int field = 3; field <= 22; field++) { /* the state is field 3 */
        while (*s == ' ')
            s++;
        if (field == 22)
            return strtoll(s, NULL, 10);
        s = strchr(s, ' ');
        if (!s)
            return -1;
    }
    return -1;
}
bool card_check_marker_live(const CardCheckMarker *m, const char *proc) {
    if (m->pid <= 0 || card_check_pid_start(proc, m->pid) != m->pid_start)
        return false;
    char path[300], line[1024];
    snprintf(path, sizeof(path), "%s/%d/cmdline", proc, m->pid);
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    size_t n = fread(line, 1, sizeof(line) - 1, f);
    fclose(f);
    line[n] = 0;
    for (size_t i = 0; i < n; i += strlen(line + i) + 1) /* its arguments, each ended by a NUL */
        if (!strcmp(line + i, "--card-check"))
            return true;
    return false;
}
bool card_check_marker_mine(const CardCheckMarker *m, const char *cid) {
    return cid && cid[0] && m->cid[0] && !strcmp(m->cid, cid);
}

static bool has_ro(const char *options) {
    for (const char *o = options; o && *o;) {
        size_t n = strcspn(o, ",");
        if (n == 2 && !strncmp(o, "ro", 2))
            return true;
        o += n + (o[n] == ',');
    }
    return false;
}
int card_check_mount_ro(const char *mountinfo, const char *root) {
    FILE *f = fopen(mountinfo, "r");
    if (!f)
        return -1;
    char line[2048];
    int found = -1;
    while (found < 0 && fgets(line, sizeof(line), f)) {
        char point[1024], mount_options[512], super_options[1024] = "";
        if (sscanf(line, "%*s %*s %*s %*s %1023s %511s", point, mount_options) != 2)
            continue;
        char *o = point, *s = point; /* \040 and the like, as the kernel escapes them */
        for (; *s; s++)
            if (s[0] == '\\' && s[1] >= '0' && s[1] <= '3' && s[2] >= '0' && s[2] <= '7' && s[3] >= '0' && s[3] <= '7') {
                *o++ = (char)((s[1] - '0') << 6 | (s[2] - '0') << 3 | (s[3] - '0'));
                s += 3;
            } else
                *o++ = *s;
        *o = 0;
        if (strcmp(point, root))
            continue;
        const char *dash = strstr(line, " - ");
        if (dash)
            sscanf(dash + 3, "%*s %*s %1023s", super_options);
        found = has_ro(mount_options) || has_ro(super_options);
    }
    fclose(f);
    return found;
}
int card_check_ro_watch(bool rw_at_start, bool ro_now, int disk_ro) {
    if (!rw_at_start || !ro_now)
        return RO_WATCH_NONE;
    return disk_ro ? RO_WATCH_LOCKED : RO_WATCH_OFFER;
}

/* ---- The run ---- */

int card_check_run(const char *exe, int fs, int mode, const char *node, uint64_t limit, const char *output_path, int *pid,
                   long *peak_kb, void (*beat)(void *), void *user) {
    int out = open(output_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (out < 0)
        return -1;
    fflush(NULL);
    pid_t child = fork();
    if (child < 0) {
        close(out);
        return -1;
    }
    if (!child) {
        if (limit) { /* set by the child itself, on top of its own size as it starts: Oasis's libraries and .bss count */
            char given[24];
            snprintf(given, sizeof(given), "%llu", (unsigned long long)limit);
            setenv("OASIS_CARD_CHECK_LIMIT", given, 1);
        } else
            unsetenv("OASIS_CARD_CHECK_LIMIT");
        int null = open("/dev/null", O_RDONLY);
        if (null >= 0)
            dup2(null, STDIN_FILENO);
        dup2(out, STDOUT_FILENO);
        dup2(out, STDERR_FILENO);
        execl(exe, "oasis-ui", "--card-check", fs == CARD_FS_FAT32 ? "fat" : "exfat", mode == CARD_CHECK_REPAIR ? "repair" : "look",
              node, (char *)NULL);
        _exit(127);
    }
    close(out);
    if (pid)
        *pid = child;
    /* Waited for, however long it takes: never signalled, never left. */
    int status = 0;
    struct rusage use;
    for (;;) {
        if (beat)
            beat(user);
        pid_t done = wait4(child, &status, WNOHANG, &use);
        if (done == child)
            break;
        if (done < 0 && errno != EINTR) { /* it can't be waited for: still, nothing goes on while it lives */
            while (!kill(child, 0)) {
                if (beat)
                    beat(user);
                usleep(250 * 1000);
            }
            return -1;
        }
        usleep(250 * 1000);
    }
    if (peak_kb) { /* the child's own word, or failing that wait4's, which counts what it shared before the exec */
        *peak_kb = use.ru_maxrss;
        FILE *f = fopen(output_path, "r");
        char line[300];
        long kb;
        while (f && fgets(line, sizeof(line), f))
            if (sscanf(line, "card-check peak %ld kB", &kb) == 1 && kb > 0)
                *peak_kb = kb;
        if (f)
            fclose(f);
    }
    return status;
}

static bool has(const char *output, const char *const *any) {
    for (; *any; any++)
        if (strstr(output, *any))
            return true;
    return false;
}
static const char *const READ_FAILED[] = {"I/O error", "failed to read", "Input/output error", "Read ", "Got ", "Seek to",
                                          "open:", "failed to open", NULL};
static const char *const NO_MEMORY[] = {"failed to allocate", "Cannot allocate memory", "malloc:", NULL};
/* fsck.fat's closing summary, "<node>: <n> files, <used>/<all> clusters": it says the check went to its end. */
static bool fat_summary(const char *output) {
    for (const char *line = output; *line;) {
        const char *eol = strchr(line, '\n');
        size_t n = eol ? (size_t)(eol - line) : strlen(line);
        char text[600];
        snprintf(text, sizeof(text), "%.*s", (int)(n < sizeof(text) - 1 ? n : sizeof(text) - 1), line);
        const char *s = strrchr(text, ':');
        unsigned files;
        unsigned long used, all;
        int end = 0;
        if (s && sscanf(s, ": %u files, %lu/%lu clusters%n", &files, &used, &all, &end) == 3 && end && !s[end])
            return true;
        if (!eol)
            break;
        line = eol + 1;
    }
    return false;
}
/* Whether fsck.fat said nothing but the dirty bit: every line between its first and its summary one of those. */
static bool fat_dirty_only(const char *output) {
    /* Linux marks only the boot sector in use, so a card pulled while mounted also differs from its backup there, at
     * offset 65 alone, which fsck.fat calls mostly harmless and leaves (boot.c). */
    static const char *const OK[] = {"fsck.fat ", "Dirty bit is set.", " Automatically removing dirty bit.",
                                     "Leaving filesystem unchanged.", "There are differences between boot sector and its backup.",
                                     "This is mostly harmless. Differences: (offset:original/backup)", "  65:01/00",
                                     "  Not automatically fixing this.", "card-check peak ", "card-check limit ", NULL};
    bool dirty = false;
    for (const char *line = output; *line;) {
        const char *eol = strchr(line, '\n');
        size_t n = eol ? (size_t)(eol - line) : strlen(line);
        bool known = n == 0;
        for (const char *const *ok = OK; !known && *ok; ok++)
            known = !strncmp(line, *ok, strlen(*ok));
        char text[300];
        snprintf(text, sizeof(text), "%.*s", (int)(n < sizeof(text) - 1 ? n : sizeof(text) - 1), line);
        if (!known && !fat_summary(text))
            return false;
        dirty = dirty || !strncmp(line, "Dirty bit is set.", 17);
        if (!eol)
            break;
        line = eol + 1;
    }
    return dirty;
}
int card_check_outcome(int fs, int status, const char *output) {
    if (status < 0 || WIFSIGNALED(status))
        return CHECKED_NO_MEMORY; /* ended from outside: for this child, the memory it was allowed */
    int code = WEXITSTATUS(status);
    if (strstr(output, "card-check: the card is held elsewhere") || strstr(output, "Device or resource busy"))
        return CHECKED_BUSY;
    if (has(output, NO_MEMORY))
        return CHECKED_NO_MEMORY;
    if (fs == CARD_FS_EXFAT) {
        if (code == 0)
            return strstr(output, ": clean.") ? CHECKED_FINE : CHECKED_UNREADABLE;
        if (code == 1 || code == 4)
            return CHECKED_PROBLEMS;
        if (has(output, READ_FAILED))
            return CHECKED_UNREADABLE;
        /* An operation error with no word of a read: exfatprogs ends so when an allocation fails without a message. */
        return code == 8 && !strstr(output, ": corrupted.") ? CHECKED_NO_MEMORY : CHECKED_UNREADABLE;
    }
    if (!fat_summary(output)) /* it died before its end: die() and pdie() exit 1 too */
        return CHECKED_UNREADABLE;
    if (code == 0)
        return CHECKED_FINE;
    return fat_dirty_only(output) ? CHECKED_FINE_UNEJECTED : CHECKED_PROBLEMS;
}

int card_check_after_repair(int repair_ran, int look_after) {
    if (repair_ran == CHECKED_BUSY || repair_ran == CHECKED_UNREADABLE || repair_ran == CHECKED_NO_MEMORY)
        return repair_ran;
    return look_after == CHECKED_FINE || look_after == CHECKED_FINE_UNEJECTED ? CHECKED_REPAIRED
           : look_after == CHECKED_PROBLEMS                                    ? CHECKED_LEFT
                                                                               : look_after;
}
bool card_check_dirty(int fd) {
    uint8_t s[512], b[512];
    if (pread(fd, s, sizeof(s), 0) != (ssize_t)sizeof(s))
        return false;
    uint64_t start = 0;
    if (memcmp(s + 3, "EXFAT   ", 8) && memcmp(s + 82, "FAT32   ", 8) && s[510] == 0x55 && s[511] == 0xAA)
        start = get32(s + 446 + 8);
    if (pread(fd, b, sizeof(b), (off_t)(start * 512)) != (ssize_t)sizeof(b))
        return false;
    if (!memcmp(b + 3, "EXFAT   ", 8))
        return (get16(b + 106) & 2) != 0;
    if (!memcmp(b + 82, "FAT32   ", 8))
        return (b[65] & 1) != 0;
    return false;
}
int card_check_rescued(const char *root, int fs) {
    char path[1100];
    snprintf(path, sizeof(path), fs == CARD_FS_EXFAT ? "%s/LOST+FOUND" : "%s", root);
    DIR *d = opendir(path);
    if (!d)
        return 0;
    int n = 0;
    for (struct dirent *e; (e = readdir(d));) {
        const char *dot = strrchr(e->d_name, '.');
        if (fs == CARD_FS_EXFAT ? !strncasecmp(e->d_name, "FILE", 4) && dot && !strcasecmp(dot, ".CHK")
                                : !strncasecmp(e->d_name, "FSCK", 4) && dot && !strcasecmp(dot, ".REC"))
            n++;
    }
    closedir(d);
    return n;
}
