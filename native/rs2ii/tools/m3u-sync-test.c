/* m3u_sync.c on its own (D154), with playlists of its own: each one a file in a folder standing for the
 * library, written out and read in by copying. Built and run by tools/asan-check.sh. */
#include "../src/m3u_sync.h"
#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>

#define BASE "/tmp/oasis-m3u-test"
#define DB BASE "/library"
#define FOLDER BASE "/card/Playlist"
#define RECORD BASE "/playlist-files.txt"
#define SOURCE BASE "/card/playlist_data"
#define SOURCE_RECORD BASE "/playlist-data-files.txt"

static void put(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}
static bool holds(const char *path, const char *text) {
    char got[512] = "";
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    size_t n = fread(got, 1, sizeof(got) - 1, f);
    got[n] = 0;
    fclose(f);
    return !strcmp(got, text);
}
static bool there(const char *path) { return !access(path, F_OK); }
static void copy(const char *from, const char *to) {
    char text[512] = "";
    FILE *f = fopen(from, "r");
    assert(f);
    size_t n = fread(text, 1, sizeof(text) - 1, f);
    text[n] = 0;
    fclose(f);
    put(to, text);
}
static void set_time(const char *path, time_t when) {
    struct utimbuf t = {when, when};
    assert(!utime(path, &t));
}
static int names(char (*out)[M3U_NAME], int max, void *user) {
    (void)user;
    int n = 0;
    DIR *d = opendir(DB);
    for (struct dirent *e; d && n < max && (e = readdir(d));)
        if (e->d_name[0] != '.')
            snprintf(out[n++], M3U_NAME, "%s", e->d_name);
    if (d)
        closedir(d);
    return n;
}
static int writes;
static bool write_one(const char *name, void *user) {
    (void)user;
    char a[600], b[600];
    snprintf(a, sizeof(a), DB "/%s", name);
    snprintf(b, sizeof(b), FOLDER "/%s.m3u", name);
    copy(a, b);
    writes++;
    return true;
}
static int imports;
static bool import_one(const char *path, char *name, size_t size, void *user) {
    (void)user;
    const char *slash = strrchr(path, '/');
    snprintf(name, size, "%s", slash + 1);
    char *dot = strrchr(name, '.');
    *dot = 0;
    char to[600];
    snprintf(to, sizeof(to), DB "/%s", name);
    copy(path, to);
    imports++;
    return true;
}
static bool remove_one(const char *name, void *user) {
    (void)user;
    char p[600];
    snprintf(p, sizeof(p), DB "/%s", name);
    return !unlink(p);
}
int main(void) {
    assert(!system("rm -rf " BASE " && mkdir -p " DB " " FOLDER));
    M3uSync s = {FOLDER, RECORD, names, write_one, import_one, remove_one, NULL, NULL, NULL};
    time_t then = time(NULL) - 3600;
    /* Two playlists in the library, and a file on the card from a computer */
    put(DB "/Chill", "a.flac\nb.flac\n");
    put(DB "/Rock", "c.flac\n");
    put(FOLDER "/Road Trip.m3u", "#EXTM3U\nd.flac\n");
    M3uLook l = m3u_look(&s);
    assert(l.imported == 1 && l.written == 2 && l.removed == 0);
    assert(holds(FOLDER "/Chill.m3u", "a.flac\nb.flac\n") && holds(DB "/Road Trip", "#EXTM3U\nd.flac\n"));
    /* Nothing changed: nothing done, files Oasis wrote not taken for changes */
    writes = imports = 0;
    l = m3u_look(&s);
    assert(!l.imported && !l.written && !l.removed && !writes && !imports);
    /* A change in Oasis: its file written again, and still nothing for a look to do */
    put(DB "/Chill", "a.flac\nb.flac\nz.flac\n");
    assert(m3u_changed(&s, "Chill") && holds(FOLDER "/Chill.m3u", "a.flac\nb.flac\nz.flac\n"));
    l = m3u_look(&s);
    assert(!l.imported && !l.written && !l.removed);
    /* The card's time 1 s off what was kept, as FAT rounds it: the same file */
    struct stat st;
    stat(FOLDER "/Rock.m3u", &st);
    set_time(FOLDER "/Rock.m3u", st.st_mtime - 1);
    l = m3u_look(&s);
    assert(!l.imported);
    /* Edited on a computer: read in again */
    put(FOLDER "/Rock.m3u", "c.flac\ne.flac\n");
    set_time(FOLDER "/Rock.m3u", then);
    l = m3u_look(&s);
    assert(l.imported == 1 && holds(DB "/Rock", "c.flac\ne.flac\n"));
    /* Deleted on a computer: the playlist goes */
    unlink(FOLDER "/Road Trip.m3u");
    l = m3u_look(&s);
    assert(l.removed == 1 && !there(DB "/Road Trip"));
    /* Renamed in Oasis: the old file gone, the new one written */
    rename(DB "/Rock", DB "/Rock Classics");
    m3u_renamed(&s, "Rock");
    assert(m3u_changed(&s, "Rock Classics") && !there(FOLDER "/Rock.m3u") && there(FOLDER "/Rock Classics.m3u"));
    l = m3u_look(&s);
    assert(!l.imported && !l.written && !l.removed && there(DB "/Rock Classics"));
    /* Deleted in Oasis: its file too, and a look brings nothing back */
    unlink(DB "/Chill");
    m3u_deleted(&s, "Chill");
    assert(!there(FOLDER "/Chill.m3u"));
    l = m3u_look(&s);
    assert(!l.imported && !there(DB "/Chill"));
    /* A playlist lost from the library with its file unchanged (a library replaced): read back in */
    unlink(DB "/Rock Classics");
    l = m3u_look(&s);
    assert(l.imported == 1 && holds(DB "/Rock Classics", "c.flac\ne.flac\n"));
    /* A .m3u8 copied in: a playlist; Oasis's next change writes .m3u and the .m3u8 goes */
    put(FOLDER "/Gym.m3u8", "g.flac\n");
    l = m3u_look(&s);
    assert(l.imported == 1 && there(DB "/Gym"));
    put(DB "/Gym", "g.flac\nh.flac\n");
    assert(m3u_changed(&s, "Gym") && there(FOLDER "/Gym.m3u") && !there(FOLDER "/Gym.m3u8"));
    l = m3u_look(&s);
    assert(!l.imported && !l.written && !l.removed);
    /* A file for a playlist it was never kept for: the playlist's version is written over it */
    unlink(RECORD);
    put(FOLDER "/Gym.m3u", "stale\n");
    l = m3u_look(&s);
    assert(l.written >= 1 && holds(FOLDER "/Gym.m3u", "g.flac\nh.flac\n") && holds(DB "/Gym", "g.flac\nh.flac\n"));
    /* Export: every one written */
    assert(m3u_write_all(&s) == 2);
    /* Clear playlists too: every playlist and every file */
    put(FOLDER "/Loose.m3u", "x.flac\n");
    assert(m3u_clear(&s) == 2 && !there(FOLDER "/Gym.m3u") && !there(FOLDER "/Loose.m3u") && !there(DB "/Gym"));
    l = m3u_look(&s);
    assert(!l.imported && !l.written && !l.removed);

    /* playlist_data, read from only (D351). The first look: a file named for a playlist already there is
     * taken as read (the playlist may have been imported from it and changed since); a new one is read in,
     * and its file in the Playlist folder written. */
    assert(!system("mkdir -p " SOURCE));
    s.source = SOURCE;
    s.source_record = SOURCE_RECORD;
    put(DB "/Chill", "a.flac\n");
    put(SOURCE "/Chill.m3u", "old.flac\n");
    put(SOURCE "/Mix.m3u", "m.flac\n");
    imports = 0;
    l = m3u_look(&s);
    assert(l.imported == 1 && imports == 1 && !l.removed);
    assert(holds(DB "/Chill", "a.flac\n") && holds(DB "/Mix", "m.flac\n"));
    assert(holds(FOLDER "/Mix.m3u", "m.flac\n") && holds(FOLDER "/Chill.m3u", "a.flac\n"));
    /* Nothing changed: nothing read, nothing written */
    writes = imports = 0;
    l = m3u_look(&s);
    assert(!l.imported && !l.written && !l.removed && !writes && !imports);
    /* Changed by the computer's sync: read in, replacing the playlist, its Playlist file following; the
     * Playlist file Oasis wrote is not taken for a change at the next look */
    put(SOURCE "/Chill.m3u", "new.flac\n");
    set_time(SOURCE "/Chill.m3u", then);
    l = m3u_look(&s);
    assert(l.imported == 1 && holds(DB "/Chill", "new.flac\n") && holds(FOLDER "/Chill.m3u", "new.flac\n"));
    writes = imports = 0;
    l = m3u_look(&s);
    assert(!l.imported && !l.written && !writes && !imports);
    /* Gone from playlist_data: the playlist stays, and its Playlist file */
    unlink(SOURCE "/Mix.m3u");
    l = m3u_look(&s);
    assert(!l.removed && there(DB "/Mix") && there(FOLDER "/Mix.m3u"));
    /* Deleted in Oasis: its file in playlist_data stays, and a look does not bring it back */
    unlink(DB "/Chill");
    m3u_deleted(&s, "Chill");
    l = m3u_look(&s);
    assert(!l.imported && !there(DB "/Chill") && !there(FOLDER "/Chill.m3u"));
    assert(holds(SOURCE "/Chill.m3u", "new.flac\n"));
    /* After the first look, a new file named for a playlist there replaces it */
    put(SOURCE "/Mix.m3u", "m2.flac\n");
    l = m3u_look(&s);
    assert(l.imported == 1 && holds(DB "/Mix", "m2.flac\n") && holds(FOLDER "/Mix.m3u", "m2.flac\n"));
    /* A .m3u8 beside a .m3u of the same name: each kept by its file, neither read again unchanged */
    put(SOURCE "/Mix.m3u8", "m8.flac\n");
    l = m3u_look(&s);
    assert(l.imported == 1 && holds(DB "/Mix", "m8.flac\n"));
    imports = 0;
    l = m3u_look(&s);
    assert(!l.imported && !imports);
    unlink(SOURCE "/Mix.m3u8");
    /* Never written to: playlist_data holds just what the computer put there */
    assert(holds(SOURCE "/Chill.m3u", "new.flac\n") && holds(SOURCE "/Mix.m3u", "m2.flac\n"));
    {
        int files = 0;
        DIR *d = opendir(SOURCE);
        for (struct dirent *e; d && (e = readdir(d));)
            files += e->d_name[0] != '.';
        closedir(d);
        assert(files == 2);
    }
    /* A card with no playlist_data at the first look: one made later has its files read in, even one
     * named for a playlist already there */
    assert(!system("rm -rf " SOURCE " " SOURCE_RECORD));
    l = m3u_look(&s);
    assert(!l.imported && there(SOURCE_RECORD) && !there(SOURCE));
    assert(!system("mkdir -p " SOURCE));
    put(SOURCE "/Mix.m3u", "m3.flac\n");
    l = m3u_look(&s);
    assert(l.imported == 1 && holds(DB "/Mix", "m3.flac\n"));
    /* Files ticked together on the Import page (D368): of two that give one playlist, the one changed last, and as the
     * library takes a name whatever its case; of two as old as each other, the first. One that is gone loses to one there. */
    {
        assert(!system("mkdir -p " BASE "/two"));
        static const char *const FILES[] = {FOLDER "/Same.m3u", SOURCE "/same.m3u8", FOLDER "/Alone.m3u", FOLDER "/Even.m3u", SOURCE "/Even.m3u",
                                            SOURCE "/Gone.m3u", BASE "/two/Gone.m3u"};
        static const long AT[] = {1000, 2000, 5, 3000, 3000, 0, 10};
        for (int i = 0; i < 7; i++)
            if (AT[i]) {
                put(FILES[i], "x.flac\n");
                assert(!utime(FILES[i], &(struct utimbuf){AT[i], AT[i]}));
            }
        bool keep[7];
        assert(m3u_newest(FILES, 7, keep) == 4);
        assert(!keep[0] && keep[1] && keep[2] && keep[3] && !keep[4] && !keep[5] && keep[6]);
        assert(!utime(FILES[0], &(struct utimbuf){2001, 2001})); /* edited in Oasis since: its copy is the one */
        assert(m3u_newest(FILES, 7, keep) == 4 && keep[0] && !keep[1]);
        assert(m3u_newest(FILES, 0, keep) == 0);
    }
    /* What a restart left of an import (D370): which names are such copies, and what becomes of each. */
    {
        char base[M3U_NAME];
        assert(m3u_importing(".importing Mix") && !m3u_importing("Mix") && !m3u_importing("Mix (import)"));
        assert(!strcmp(m3u_left_base(".importing 80's", base, sizeof(base)), "80's"));
        assert(!strcmp(m3u_left_base("80's (import)", base, sizeof(base)), "80's"));
        assert(!m3u_left_base("80's", base, sizeof(base)) && !m3u_left_base(" (import)", base, sizeof(base)) &&
               !m3u_left_base(M3U_IMPORTING, base, sizeof(base)) && !m3u_left_base("Mix (import) 2", base, sizeof(base)));
        assert(m3u_left(".importing Mix", true, true) == M3U_LEFT_CLEAR);  /* cut short before the old one went */
        assert(m3u_left(".importing Mix", true, false) == M3U_LEFT_CLEAR); /* or before its tracks were in */
        assert(m3u_left(".importing Mix", false, true) == M3U_LEFT_TAKE_PLACE); /* the old one gone, this not named yet */
        assert(m3u_left(".importing Mix", false, false) == M3U_LEFT_CLEAR);
        assert(m3u_left("Mix (import)", true, false) == M3U_LEFT_CLEAR); /* an older version's: empty, beside its playlist */
        assert(m3u_left("Mix (import)", true, true) == M3U_LEFT_NONE);   /* with tracks it may be somebody's own */
        assert(m3u_left("Mix (import)", false, false) == M3U_LEFT_NONE);
        assert(m3u_left("Mix", true, false) == M3U_LEFT_NONE);
    }
    puts("m3u sync: all as it should be");
    return 0;
}
