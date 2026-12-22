/* backup.c on its own (D153), on a player's folder and a card it makes in /tmp. Built and run by
 * tools/asan-check.sh. */
#include "../src/backup.h"
#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BASE "/tmp/oasis-backup-test"
#define PLAYER BASE "/usr/data/oasis"
#define CARD BASE "/card"

static void put(const char *path, const char *text) {
    char dir[512];
    snprintf(dir, sizeof(dir), "%s", path);
    for (char *s = strchr(dir + 1, '/'); s; s = strchr(s + 1, '/')) {
        *s = 0;
        mkdir(dir, 0755);
        *s = '/';
    }
    FILE *f = fopen(path, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}
static bool holds(const char *path, const char *text) {
    char got[256] = "";
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    size_t n = fread(got, 1, sizeof(got) - 1, f);
    got[n] = 0;
    fclose(f);
    return !strcmp(got, text);
}
static bool there(const char *path) { return access(path, F_OK) == 0; }
static int dots_in(const char *dir) { /* folders a backup cut short would leave */
    int n = 0;
    DIR *d = opendir(dir);
    for (struct dirent *e; d && (e = readdir(d));)
        n += !strncmp(e->d_name, ".making", 7);
    if (d)
        closedir(d);
    return n;
}
int main(void) {
    assert(!system("rm -rf " BASE));
    BackupPlaces p = {PLAYER, BASE "/usr/data/device_config.ini", CARD, "RS2 II", "dca46dd7"};
    put(PLAYER "/prefs.txt", "theme=night\n");
    put(PLAYER "/config.ini", "[audio]\nreplaygain = 3\n");
    put(PLAYER "/scan_folders.txt", "Music\n");
    put(BASE "/usr/data/device_config.ini", "[sonix]\n");
    put(CARD "/.oasis/PEQ/Warm.txt", "peq warm\n");
    put(CARD "/.oasis/.local/eq/Rock.eq", "eq rock\n");
    put(CARD "/.oasis/EQ/Mine.txt", "GraphicEQ: 31 1\n");
    put(CARD "/.oasis/library.db", "the library\n");
    put(CARD "/.oasis/favorites.txt", "fav 1\n");
    put(CARD "/.oasis/ratings.txt", "5\t/mnt/sd_0/Music/A/01.flac\n");
    put(CARD "/.oasis/pins.txt", "pin=1\n");
    put(CARD "/playlist_data/Chill.m3u", "#EXTM3U\n");
    put(CARD "/.oasis/.local/thumbnails/x", "cache\n"); /* a cache: never in a backup */
    time_t when = 1794000000; /* a fixed day */
    char name[100], name2[100], bare[100];
    /* With the library */
    assert(backup_make(&p, BACKUP_MANUAL, true, when, name, sizeof(name)));
    char dir[700], path[900];
    snprintf(dir, sizeof(dir), CARD "/" BACKUP_FOLDER "/%s", name);
    snprintf(path, sizeof(path), "%s/player/prefs.txt", dir);
    assert(holds(path, "theme=night\n"));
    snprintf(path, sizeof(path), "%s/player/device_config.ini", dir);
    assert(holds(path, "[sonix]\n"));
    snprintf(path, sizeof(path), "%s/card/.oasis/library.db", dir);
    assert(holds(path, "the library\n"));
    snprintf(path, sizeof(path), "%s/card/.oasis/ratings.txt", dir);
    assert(holds(path, "5\t/mnt/sd_0/Music/A/01.flac\n")); /* the stars, which no scan makes again (D290, D428) */
    snprintf(path, sizeof(path), "%s/card/playlist_data/Chill.m3u", dir);
    assert(holds(path, "#EXTM3U\n"));
    snprintf(path, sizeof(path), "%s/card/.oasis/.local/thumbnails/x", dir);
    assert(!there(path));
    /* The same minute again: a second name; and one without the library */
    assert(backup_make(&p, BACKUP_MANUAL, true, when, name2, sizeof(name2)) && strcmp(name, name2) && strstr(name2, " 2"));
    assert(backup_make(&p, BACKUP_DAILY, false, when + 60, bare, sizeof(bare)));
    snprintf(path, sizeof(path), CARD "/" BACKUP_FOLDER "/%s/card/.oasis/library.db", bare);
    assert(!there(path));
    snprintf(path, sizeof(path), CARD "/" BACKUP_FOLDER "/%s/card/.oasis/ratings.txt", bare);
    assert(!there(path)); /* the library's, as favorites are */
    snprintf(path, sizeof(path), CARD "/" BACKUP_FOLDER "/%s/card/.oasis/PEQ/Warm.txt", bare);
    assert(holds(path, "peq warm\n")); /* presets are settings */
    snprintf(path, sizeof(path), CARD "/" BACKUP_FOLDER "/%s/card/.oasis/EQ/Mine.txt", bare);
    assert(holds(path, "GraphicEQ: 31 1\n")); /* the Equalizer's too (D363) */
    OasisBackup list[8];
    int n = backup_list(&p, list, 8);
    assert(n == 3 && !strcmp(list[0].name, bare) && list[0].kind == BACKUP_DAILY && !list[0].library);
    assert(list[1].library && list[1].kind == BACKUP_MANUAL && !strcmp(list[1].device, "RS2 II") && list[1].bytes > 0);
    assert(backup_made_today(&p, when + 3600) && !backup_made_today(&p, when + 3 * 86400));
    /* Changed since, then restored with the library */
    put(PLAYER "/prefs.txt", "theme=day\n");
    put(CARD "/.oasis/library.db", "another library\n");
    put(CARD "/.oasis/library.db-journal", "a hot journal\n");
    put(CARD "/playlist_data/New.m3u", "#EXTM3U new\n");
    unlink(CARD "/.oasis/ratings.txt"); /* as on a new card */
    assert(backup_stage(&p, name, true) && there(PLAYER "/restore.txt"));
    char made[32] = "";
    assert(backup_apply_staged(&p, made, sizeof(made)) && made[0] && !there(PLAYER "/restore.txt"));
    assert(holds(PLAYER "/prefs.txt", "theme=night\n") && holds(CARD "/.oasis/library.db", "the library\n"));
    assert(holds(CARD "/.oasis/ratings.txt", "5\t/mnt/sd_0/Music/A/01.flac\n"));
    assert(!there(CARD "/.oasis/library.db-journal"));                                   /* not this database's */
    assert(holds(CARD "/playlist_data/New.m3u", "#EXTM3U new\n"));                        /* made since: kept */
    assert(!backup_apply_staged(&p, made, sizeof(made)));                                 /* once */
    /* From a backup made before ratings were in one: the stars given here stay */
    snprintf(path, sizeof(path), "%s/card/.oasis/ratings.txt", dir);
    assert(!unlink(path));
    put(CARD "/.oasis/ratings.txt", "3\t/mnt/sd_0/Music/B/02.flac\n");
    put(CARD "/.oasis/favorites.txt", "fav 2\n");
    assert(backup_stage(&p, name, true) && backup_apply_staged(&p, made, sizeof(made)));
    assert(holds(CARD "/.oasis/favorites.txt", "fav 1\n") &&
           holds(CARD "/.oasis/ratings.txt", "3\t/mnt/sd_0/Music/B/02.flac\n"));
    /* Settings only, from a backup with the library: the library stays as it is */
    put(PLAYER "/prefs.txt", "theme=day\n");
    put(CARD "/.oasis/library.db", "another library\n");
    assert(backup_stage(&p, name, false) && backup_apply_staged(&p, made, sizeof(made)));
    assert(holds(PLAYER "/prefs.txt", "theme=night\n") && holds(CARD "/.oasis/library.db", "another library\n"));
    /* Asking for the library from one without it gives settings */
    assert(backup_stage(&p, bare, true) && backup_apply_staged(&p, made, sizeof(made)));
    assert(holds(CARD "/.oasis/library.db", "another library\n"));
    /* A backup cut short is cleared by the next; names that are not a backup's are refused */
    char stale[700];
    snprintf(stale, sizeof(stale), CARD "/" BACKUP_FOLDER "/.making 2026-01-01 0000 manual");
    mkdir(stale, 0755);
    assert(backup_make(&p, BACKUP_DAILY, false, when + 86400, NULL, 0) && dots_in(CARD "/" BACKUP_FOLDER) == 0);
    assert(!backup_delete(&p, "../usr") && !backup_delete(&p, ".making x") && !backup_delete(&p, "nothing"));
    assert(!backup_stage(&p, "../../etc", true) && !backup_stage(&p, "nothing", true));
    /* Only the newest of a kind kept */
    for (int i = 2; i < 6; i++)
        assert(backup_make(&p, BACKUP_DAILY, false, when + i * 86400, NULL, 0));
    backup_prune(&p, BACKUP_DAILY, 3);
    n = backup_list(&p, list, 8);
    int daily = 0, manual = 0;
    for (int i = 0; i < n; i++)
        daily += list[i].kind == BACKUP_DAILY, manual += list[i].kind == BACKUP_MANUAL;
    assert(daily == 3 && manual == 2);
    /* Fewer asked for than there are: still the newest, whatever order the card lists them in (D156). One older
     * than all the rest made last, so a folder's own order puts it first or near it. */
    char oldest[100];
    assert(backup_make(&p, BACKUP_MANUAL, false, when - 86400, oldest, sizeof(oldest)));
    n = backup_list(&p, list, 8);
    assert(n == 6 && !strcmp(list[n - 1].name, oldest));
    for (int k = 1; k < n; k++) {
        OasisBackup few[8];
        assert(backup_list(&p, few, k) == k);
        for (int i = 0; i < k; i++)
            assert(!strcmp(few[i].name, list[i].name));
    }
    assert(backup_delete(&p, name2) && backup_list(&p, list, 8) == n - 1);
    /* The same card in another player (D172): none of these offered as its own; restored by hand, Oasis's settings
     * and the library come back but its SonixOS settings stay. Then one of its own, and that one is its newest. */
    BackupPlaces r3 = {PLAYER, BASE "/usr/data/device_config.ini", CARD, "R3 Pro II", "ab13f624"};
    OasisBackup newest;
    assert(!backup_newest_here(&r3, &newest) && backup_newest_here(&p, &newest) && !strcmp(newest.device, "RS2 II"));
    put(PLAYER "/prefs.txt", "theme=oasis\n");
    put(BASE "/usr/data/device_config.ini", "[player]\nvolume = 36\n");
    put(CARD "/.oasis/library.db", "a third library\n");
    assert(backup_stage(&r3, name, true) && backup_apply_staged(&r3, made, sizeof(made)));
    assert(holds(PLAYER "/prefs.txt", "theme=night\n") && holds(CARD "/.oasis/library.db", "the library\n") &&
           holds(BASE "/usr/data/device_config.ini", "[player]\nvolume = 36\n"));
    char own[100];
    assert(backup_make(&r3, BACKUP_DAILY, false, when - 2 * 86400, own, sizeof(own)));
    assert(backup_newest_here(&r3, &newest) && !strcmp(newest.name, own) && !strcmp(newest.device, "R3 Pro II"));
    put(BASE "/usr/data/device_config.ini", "[player]\nvolume = 20\n");
    assert(backup_stage(&r3, own, false) && backup_apply_staged(&r3, made, sizeof(made)));
    assert(holds(BASE "/usr/data/device_config.ini", "[player]\nvolume = 36\n")); /* its own: SonixOS's too */
    /* No card folder at all: nothing listed */
    BackupPlaces none = {PLAYER, BASE "/usr/data/device_config.ini", BASE "/no-card", "RS2 II", "x"};
    assert(backup_list(&none, list, 8) == 0 && !backup_made_today(&none, when));
    puts("backup: all as they should be");
    return 0;
}
