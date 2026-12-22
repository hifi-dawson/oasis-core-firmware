/* Oasis's settings on the card as well as in its own folder (D108). `mount_ubifs.sh` erases
 * the settings partition when it will not mount, as it did on November 4, 2026, and leaves the
 * card alone. So what that would lose is copied to the card while Oasis runs, and comes back at
 * the next start if it has gone. Each copy is written beside the old one and renamed over it, so
 * losing power leaves one whole copy or the other. Sonix build only. */
#ifdef OASIS_SONIX
#include "settings_copy.h"
#include "data_root.h"
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef SETTINGS_ROOT /* elsewhere for its test */
#define SETTINGS_ROOT OASIS_DATA_ROOT /* /data on the F28 (D276) */
#endif
#define FOLDER "settings" /* the RS2 II's, and any player's until told its own (D172) */
static const char *folder_name = FOLDER;
void settings_copy_folder(const char *name) { folder_name = name && name[0] && !strchr(name, '/') ? name : FOLDER; }
#define MOST_BYTES (64 * 1024) /* far more than any of these: larger is not what it should be */

static const struct {
    const char *live, *name;
    bool own; /* Oasis's: back if it has gone. Not Oasis's: SonixOS makes its own afresh after an
               * erase, so back only when Oasis's are gone too, which is how an erase looks. */
    bool may_be_empty; /* an empty scan list says the whole card */
} FILES[] = {
    {SETTINGS_ROOT "/oasis/prefs.txt", "prefs.txt", true, false},
    {SETTINGS_ROOT "/oasis/config.ini", "config.ini", true, false},
    {SETTINGS_ROOT "/oasis/scan_folders.txt", "scan_folders.txt", true, true},
    {SETTINGS_ROOT "/device_config.ini", "device_config.ini", false, false},
    {SETTINGS_ROOT "/oasis/artist_exceptions.txt", "artist_exceptions.txt", true, true}, /* D116 */
};
#define FRESH SETTINGS_ROOT "/oasis/settings-fresh" /* made with no card, after an erase */
#define FILE_COUNT (sizeof(FILES) / sizeof(FILES[0]))

static bool none_found; /* the last settings_copy_restore(): none here and none on the card */
/* What is known to be on the card, so an unchanged file costs no card access. */
static uint64_t kept_sum[FILE_COUNT];
static bool kept_known[FILE_COUNT];

/* A whole text file, or NULL: gone, empty unless that is allowed, too large, or not text. */
static char *read_whole(const char *path, size_t *length, bool may_be_empty) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return NULL;
    char *data = NULL;
    struct stat st;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && (st.st_size > 0 || may_be_empty) && st.st_size <= MOST_BYTES) {
        data = malloc((size_t)st.st_size + 1);
        if (data && (read(fd, data, (size_t)st.st_size) != st.st_size || memchr(data, 0, (size_t)st.st_size))) {
            free(data);
            data = NULL;
        }
        *length = (size_t)st.st_size;
    }
    close(fd);
    return data;
}
static bool write_whole(const char *path, const char *data, size_t length) {
    char part[600];
    snprintf(part, sizeof(part), "%s.part", path);
    int fd = open(part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0)
        return false;
    bool ok = write(fd, data, length) == (ssize_t)length;
    ok = !fsync(fd) && ok;
    ok = !close(fd) && ok;
    ok = ok && !rename(part, path);
    if (!ok)
        unlink(part);
    return ok;
}
static uint64_t sum_of(const char *data, size_t length) {
    uint64_t sum = 14695981039346656037ull;
    for (size_t i = 0; i < length; i++)
        sum = (sum ^ (unsigned char)data[i]) * 1099511628211ull;
    return sum;
}
void settings_copy_no_card(void) {
    if (!access(FILES[0].live, F_OK) || !access(FILES[1].live, F_OK))
        return;
    int fd = open(FRESH, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
    if (fd >= 0)
        close(fd);
}
bool settings_copy_restore(const char *data_dir) {
    bool fresh = !access(FRESH, F_OK);
    bool erased = fresh || (access(FILES[0].live, F_OK) && access(FILES[1].live, F_OK));
    bool back = false;
    none_found = false;
    for (size_t i = 0; i < FILE_COUNT; i++) {
        if (!erased && (!FILES[i].own || !access(FILES[i].live, F_OK)))
            continue;
        char path[600];
        size_t length = 0;
        snprintf(path, sizeof(path), "%s/%s/%s", data_dir, folder_name, FILES[i].name);
        char *copy = read_whole(path, &length, FILES[i].may_be_empty);
        if (!copy)
            continue;
        if (write_whole(FILES[i].live, copy, length)) {
            printf("OASIS_SETTINGS back from the card: %s\n", FILES[i].name);
            back = true;
        } else
            printf("OASIS_SETTINGS could not put back %s: %s\n", FILES[i].name, strerror(errno));
        free(copy);
    }
    if (fresh)
        unlink(FRESH);
    none_found = erased && !back;
    return back;
}
void settings_copy_forget(const char *data_dir) {
    static const char *const GOES[] = {"prefs.txt", "config.ini", "artist_exceptions.txt"};
    for (size_t i = 0; i < sizeof(GOES) / sizeof(GOES[0]); i++) {
        char path[600];
        snprintf(path, sizeof(path), "%s/%s/%s", data_dir, folder_name, GOES[i]);
        unlink(path);
    }
}
bool settings_copy_new_setup(const char *data_dir) {
    char library[600];
    snprintf(library, sizeof(library), "%s/library.db", data_dir);
    return none_found && access(library, F_OK);
}
void settings_copy_keep(const char *data_dir) {
    static bool told;
    for (size_t i = 0; i < FILE_COUNT; i++) {
        size_t length = 0;
        char *live = read_whole(FILES[i].live, &length, FILES[i].may_be_empty);
        if (!live)
            continue; /* never one gone or spoiled over a good copy */
        uint64_t sum = sum_of(live, length);
        if (kept_known[i] && kept_sum[i] == sum) {
            free(live);
            continue;
        }
        char path[600];
        size_t held = 0;
        snprintf(path, sizeof(path), "%s/%s/%s", data_dir, folder_name, FILES[i].name);
        char *copy = read_whole(path, &held, FILES[i].may_be_empty);
        bool same = copy && held == length && !memcmp(copy, live, length);
        free(copy);
        bool ok = same;
        if (!same) {
            struct timespec a, b;
            clock_gettime(CLOCK_MONOTONIC, &a);
            char folder[600];
            snprintf(folder, sizeof(folder), "%s/%s", data_dir, folder_name);
            mkdir(folder, 0755); /* with no card, no data_dir, and so no folder either */
            ok = write_whole(path, live, length);
            clock_gettime(CLOCK_MONOTONIC, &b);
            if (ok)
                printf("OASIS_SETTINGS kept %s ms=%ld\n", FILES[i].name,
                       (b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000);
            else if (!told) {
                told = true; /* a card that will not take it says so once, and is tried again */
                printf("OASIS_SETTINGS could not keep %s: %s\n", FILES[i].name, strerror(errno));
            }
        }
        if (ok) {
            kept_sum[i] = sum;
            kept_known[i] = true;
        }
        free(live);
    }
}
#endif
