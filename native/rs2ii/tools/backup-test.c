/* backup.c on its own (D153), on a player's folder and a card it makes in /tmp. Built and run by
 * tools/asan-check.sh, given tools/fixtures/named-backup-r1: the shared spec's worked example of a named backup, as the
 * apps make it (D458). Linked with rename, readdir, lstat, fsync and syncfs wrapped, so that a
 * move can be made to fail, a card can keep to itself what is a folder, looks at the card are counted, and what is
 * flushed, and when, is known (D460). */
#include "../src/backup.h"
#include <assert.h>
#include <dirent.h>
#include <errno.h>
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
/* Named backups (D458), on a card of their own. */
#define NAMED BASE "/named-card"
/* A line's worth of one letter, or of anything else said over and over. */
static const char *times(const char *what, int n) {
    static char out[1000];
    out[0] = 0;
    for (int i = 0; i < n; i++)
        strcat(out, what);
    return out;
}
/* The one backup on the card, with these bytes for its backup.txt, as the list has it. */
static OasisBackup noted_bytes(const char *note, size_t n) {
    BackupPlaces p = {PLAYER, BASE "/usr/data/device_config.ini", NAMED, "R1", "x"};
    OasisBackup got[2];
    put(NAMED "/" BACKUP_FOLDER "/Note/backup.txt", "");
    FILE *f = fopen(NAMED "/" BACKUP_FOLDER "/Note/backup.txt", "w");
    assert(f && fwrite(note, 1, n, f) == n && !fclose(f));
    assert(backup_list(&p, got, 2) == 1);
    /* Whatever its name line is, the rest is read as it stands. */
    assert(!strcmp(got[0].name, "Note") && !strcmp(got[0].made, "2026-12-22 14:02") && got[0].kind == BACKUP_MANUAL);
    assert(!got[0].library && !strcmp(got[0].device, "R1") && got[0].bytes == 99);
    return got[0];
}
/* The same with this name line's value, the lines after it still to be read. */
static OasisBackup noted_n(const char *value, size_t n) {
    static const char BEFORE[] = "# Oasis Core backup\nmade=2026-12-22 14:02\nkind=manual\nlibrary=0\ndevice=R1\nname=", AFTER[] = "\nbytes=99\n";
    char note[1400];
    size_t at = sizeof(BEFORE) - 1;
    assert(at + n + sizeof(AFTER) <= sizeof(note));
    memcpy(note, BEFORE, at);
    memcpy(note + at, value, n);
    memcpy(note + at + n, AFTER, sizeof(AFTER) - 1);
    return noted_bytes(note, at + n + sizeof(AFTER) - 1);
}
static OasisBackup noted(const char *value) { return noted_n(value, strlen(value)); }
static bool labelled(const char *value, const char *label) {
    OasisBackup b = noted(value);
    if (strcmp(b.label, label))
        fprintf(stderr, "name=%s\n  read as \"%s\"\n  not     \"%s\"\n", value, b.label, label);
    return !strcmp(b.label, label);
}
static void name_line(void) {
    char value[600], want[200];
    assert(labelled("Before the trip", "Before the trip") && labelled("", "") && labelled("a=b", "a=b"));
    /* The longest an app writes, whole; anything longer cut to 150 bytes at a whole character */
    snprintf(want, sizeof(want), "%s", times("\xC3\xA9", 75));
    assert(strlen(want) == 150 && labelled(want, want));
    assert(labelled(times("\xC3\xA9", 76), want));
    snprintf(want, sizeof(want), "%s", times("x", 150));
    assert(labelled(times("x", 170), want));
    snprintf(want, sizeof(want), "%s", times("\xF0\x9F\x8E\xB5", 37));
    assert(labelled(times("\xF0\x9F\x8E\xB5", 38), want)); /* 148 bytes: four more have no space */
    /* Control characters, one space for each */
    assert(labelled("a\tb", "a b") && labelled("a\x7F" "b", "a b") && labelled("a\rb", "a b"));
    assert(labelled("a\xC2\x80" "b\xC2\x9F" "c", "a b c") && labelled("a\xC2\xA0" "b", "a\xC2\xA0" "b"));
    assert(!strcmp(noted_n("a\0b", 3).label, "a b"));
    assert(labelled("Trip\r", "Trip")); /* a Windows line end, where someone saved it from Notepad */
    assert(labelled("\t \t", ""));      /* nothing to see in it */
    /* Not UTF-8: a stray byte, one cut short, a slash the long way round, half a pair, past the last */
    static const char *const BAD[] = {"a\xFF" "b", "a\xC3", "a\xE3\x81", "\xC0\xAF", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\x80"};
    for (size_t i = 0; i < sizeof(BAD) / sizeof(BAD[0]); i++)
        assert(labelled(BAD[i], ""));
    snprintf(value, sizeof(value), "%s\xFF", times("x", 160)); /* past the cut too */
    assert(labelled(value, ""));
}
/* longNoteLine: a line longer than the reader's own 200 bytes is passed over whole. Read 199 bytes at a time, as it was
 * until D458, its 200th byte began a line of its own. */
static void long_note_line(void) {
    char value[600];
    memset(value, 'x', sizeof(value));
    memcpy(value + 199 - 5, "kind=daily\r", 11); /* "name=" is the line's first five */
    value[395] = 0;                              /* 400 bytes of line */
    assert(labelled(value, ""));
    value[199 - 5 + 10] = 0; /* and with kind=daily the last of it */
    assert(labelled(value, ""));
    memset(value, 'x', sizeof(value));
    memcpy(value + 2 * 199 - 5, "bytes=7", 7);
    value[2 * 199 - 5 + 7] = 0;
    assert(labelled(value, ""));
    for (int n = 180; n < 210; n++) { /* about the buffer's own end: the name or none, and the next line read */
        OasisBackup b = noted(times("x", n));
        assert(strlen(b.label) == 150 || !b.label[0]);
        assert(n > 190 || b.label[0]);
        assert(n < 200 || !b.label[0]);
    }
    /* A Windows line end is no part of how long a line is */
    char crlf[600];
    for (int n = 193; n < 197; n++) {
        snprintf(crlf, sizeof(crlf), "%s\r", times("x", n));
        assert(!noted(crlf).label[0] == !noted(times("x", n)).label[0]);
    }
    snprintf(crlf, sizeof(crlf), "%s\r", times("x", 194)); /* 199 bytes with "name=", the longest read */
    assert(strlen(noted(crlf).label) == 150);
    /* The last line, with no end to it */
    static const char HEAD[] = "made=2026-12-22 14:02\nkind=manual\nlibrary=0\ndevice=R1\nbytes=99\nname=";
    char note[900];
    int n = snprintf(note, sizeof(note), "%sTrip", HEAD);
    assert(!strcmp(noted_bytes(note, (size_t)n).label, "Trip"));
    n = snprintf(note, sizeof(note), "%s%s", HEAD, times("x", 400));
    assert(!noted_bytes(note, (size_t)n).label[0]);
}
/* Every line but the name's reads as it did before D458: it ends at its first CR or NUL. So a note with odd line ends, or
 * a NUL after a word, still lists, and can still be restored. */
static void read_as_before(void) {
#define NOTE_ROW(text, label) {text, sizeof(text) - 1, label}
    static const struct {
        const char *note;
        size_t n;
        const char *label;
    } ROWS[] = {
        NOTE_ROW("made=2026-12-22 14:02\r\r\nkind=manual\r\r\nlibrary=0\r\r\ndevice=R1\r\r\nbytes=99\r\r\nname=Trip\r\r\n", "Trip"),
        NOTE_ROW("made=2026-12-22 14:02\nkind=manual\0\nlibrary=0\ndevice=R1\nbytes=99\nname=Trip\n", "Trip"),
        NOTE_ROW("made=2026-12-22 14:02\0x\nkind=manual\0daily\nlibrary=0\ndevice=R1\0 x\nbytes=99\n", ""),
        NOTE_ROW("made=2026-12-22 14:02\rx\nkind=manual\rdaily\nlibrary=0\ndevice=R1\rx\nbytes=99\n", ""),
    };
#undef NOTE_ROW
    BackupPlaces p = {BASE "/named/oasis", BASE "/named/device_config.ini", NAMED, "R1", "x"};
    put(BASE "/named/oasis/prefs.txt", "volume=1\n");
    for (size_t i = 0; i < sizeof(ROWS) / sizeof(ROWS[0]); i++) {
        assert(!strcmp(noted_bytes(ROWS[i].note, ROWS[i].n).label, ROWS[i].label));
        put(NAMED "/" BACKUP_FOLDER "/Note/player/prefs.txt", "volume=40\n");
        put(BASE "/named/oasis/prefs.txt", "volume=1\n");
        assert(backup_stage(&p, "Note", false) && backup_apply_staged(&p, NULL, 0));
        assert(holds(BASE "/named/oasis/prefs.txt", "volume=40\n"));
    }
}
/* A backup with a name isn't left out of the page's list for ones without (D458): two hundred and more of the player's
 * own, all newer, on a card that lists them in an order of its own. */
static void named_ones_kept(void) {
    enum { OWN = 230, SHOWN = 24, ALL = 240 };
    static const char *const NAMES[] = {"First", "Second", "Third"};
    BackupPlaces p = {PLAYER, BASE "/usr/data/device_config.ini", NAMED, "R1", "x"};
    static OasisBackup b[ALL];
    char path[300], note[300];
    assert(!system("rm -rf " NAMED));
    for (int i = 0, named = 0; i < OWN; i++) {
        if (i % 100 == 0) { /* 2025-01-01, -02 and -03 */
            snprintf(path, sizeof(path), NAMED "/" BACKUP_FOLDER "/%s/backup.txt", NAMES[named]);
            snprintf(note, sizeof(note), "made=2025-01-0%d 09:00\nkind=manual\nname=%s\n", named + 1, NAMES[named]);
            put(path, note);
            named++;
        }
        snprintf(path, sizeof(path), NAMED "/" BACKUP_FOLDER "/%03d/backup.txt", i);
        snprintf(note, sizeof(note), "made=2026-12-22 %02d:%02d\nkind=manual\n", i / 60, i % 60);
        put(path, note);
    }
    assert(backup_list_named(&p, b, ALL) == OWN + 3 && backup_list(&p, b, ALL) == OWN + 3);
    for (int max = SHOWN; max <= 200; max += 200 - SHOWN) { /* the page's, and the most asked for anywhere */
        assert(backup_list_named(&p, b, max) == max);
        for (int i = 0; i < max; i++) {
            snprintf(note, sizeof(note), "%03d", OWN - 1 - i);
            assert(!strcmp(b[i].name, i < max - 3 ? note : NAMES[max - 1 - i])); /* newest first, named or not */
        }
        assert(backup_list(&p, b, max) == max); /* the newest, whatever they are called */
        for (int i = 0; i < max; i++) {
            snprintf(note, sizeof(note), "%03d", OWN - 1 - i);
            assert(!strcmp(b[i].name, note));
        }
    }
    /* More named than fit: the newest of those */
    assert(backup_list_named(&p, b, 2) == 2 && !strcmp(b[0].name, "Third") && !strcmp(b[1].name, "Second"));
    assert(backup_list_named(&p, b, 0) == 0);
    assert(!system("rm -rf " NAMED));
}
static bool same(const char *a, const char *b) {
    char cmd[1600];
    snprintf(cmd, sizeof(cmd), "cmp '%s' '%s'", a, b);
    return !system(cmd);
}
/* The worked example, put on a card, listed by its name and restored: on an R1, whose it is, and on an RS2 II. */
static void worked_example(const char *fixture) {
    static const char *const SETTINGS[] = {"prefs.txt", "config.ini", "scan_folders.txt", "artist_exceptions.txt"};
    static const char *const PRESETS[] = {".oasis/PEQ/one.txt", ".oasis/EQ/two.json", ".oasis/.local/eq/three.txt"};
    static const char *const PLAYERS[] = {"R1", "RS2 II"};
    char cmd[1600], from[900], to[900];
    for (int i = 0; i < 2; i++) {
        BackupPlaces p = {BASE "/named/oasis", BASE "/named/device_config.ini", NAMED, PLAYERS[i], "x"};
        assert(!system("rm -rf " NAMED " " BASE "/named"));
        put(NAMED "/" BACKUP_FOLDER "/.keep", "");
        snprintf(cmd, sizeof(cmd), "cp -r '%s/backup/Before the trip' '" NAMED "/" BACKUP_FOLDER "/'", fixture);
        assert(!system(cmd));
        put(BASE "/named/device_config.ini", "as it was\n");
        put(BASE "/named/oasis/prefs.txt", "volume=1\n");
        OasisBackup b[2];
        assert(backup_list(&p, b, 2) == 1);
        assert(!strcmp(b[0].name, "Before the trip") && !strcmp(b[0].label, "Before the trip"));
        assert(!strcmp(b[0].made, "2026-12-22 14:02") && b[0].kind == BACKUP_MANUAL && !b[0].library);
        assert(!strcmp(b[0].device, "R1") && !strcmp(b[0].build, "0.9.0-beta.21") && b[0].bytes == 99);
        char made[32] = "";
        assert(backup_stage(&p, b[0].name, false) && backup_apply_staged(&p, made, sizeof(made)) && !strcmp(made, "2026-12-22 14:02"));
        for (int k = 0; k < 4; k++) {
            snprintf(from, sizeof(from), "%s/backup/Before the trip/player/%s", fixture, SETTINGS[k]);
            snprintf(to, sizeof(to), BASE "/named/oasis/%s", SETTINGS[k]);
            assert(same(from, to));
        }
        for (int k = 0; k < 3; k++) {
            snprintf(from, sizeof(from), "%s/backup/Before the trip/card/%s", fixture, PRESETS[k]);
            snprintf(to, sizeof(to), NAMED "/%s", PRESETS[k]);
            assert(same(from, to));
        }
        snprintf(from, sizeof(from), "%s/backup/Before the trip/player/device_config.ini", fixture);
        if (i) /* another player's: its hardware settings stay (D172) */
            assert(holds(BASE "/named/device_config.ini", "as it was\n"));
        else
            assert(same(from, BASE "/named/device_config.ini"));
    }
    assert(!system("rm -rf " NAMED));
}
/* What Sonix's config reads for a key in a config.ini: the last value under a section of that name, "" for none. */
static const char *said(const char *path, const char *section, const char *key) {
    static char got[4][64];
    static int turn;
    char line[256], in[64] = "", *out = got[turn++ % 4];
    out[0] = 0;
    FILE *f = fopen(path, "r");
    assert(f);
    while (fgets(line, sizeof(line), f)) {
        char k[64], v[64];
        if (sscanf(line, " [%63[^]]]", in) == 1 || strcmp(in, section))
            continue;
        if (sscanf(line, " %63[^ =] = %63[^\r\n]", k, v) == 2 && !strcmp(k, key))
            snprintf(out, sizeof(got[0]), "%s", v);
    }
    fclose(f);
    return out;
}
/* Another model's config.ini (D477): how loud this player is and how its converter is set stay its own, and all else
 * comes. What it has no choice of its own for is not taken from the other: it is as it comes. */
static void another_models(void) {
#define OTHERS BASE "/other/oasis/config.ini"
    static const char *const OWN[][2] = {
        {"player", "volume"}, {"player", "volume_balanced"}, {"player", "volume_usb"}, {"player", "start_volume"},
        {"wireless", "bt_volume"}, {"audio", "volume_scale"}, {"audio", "volume_limit"}, {"audio", "volume_limit_phones"},
        {"audio", "volume_limit_balanced"}, {"audio", "volume_limit_usb"}, {"audio", "high_gain"}, {"audio", "dsd_gain"},
        {"audio", "dac_filter"}, {"audio", "dac_nos"}, {"audio", "dac_dre"}, {"audio", "dre"}, {"audio", "digital_out"}, {"darwin", "gain"},
        {"darwin", "filter"}, {"darwin", "nos"}, {"darwin", "dsd_gain"}, {"darwin", "harmonic"}, {"darwin", "harmonic_level"}};
    enum { OWNS = sizeof(OWN) / sizeof(OWN[0]) };
    /* The rest, some of it named much alike */
    static const char *const COME[][3] = {
        {"player", "playback_mode", "2"}, {"audio", "gapless", "0"}, {"audio", "replaygain", "3"}, {"audio", "dsd_to_pcm", "1"},
        {"audio", "replaygain_preamp", "-4"}, {"wireless", "bt_name", "Mine"}, {"eq", "gain", "5"}, {"clock", "zone", "UTC+9"},
        {"player", "skip_articles", "1"}};
    enum { COMES = sizeof(COME) / sizeof(COME[0]) };
    char theirs[2000] = "# sonix_player settings\n", ours[2000] = "", name[100], made[32];
    const char *in = "";
    for (int i = 0; i < OWNS; i++) { /* theirs: 90 for all */
        size_t n = strlen(theirs);
        snprintf(theirs + n, sizeof(theirs) - n, "%s%s%s%s = 90\n", strcmp(in, OWN[i][0]) ? "\n[" : "", strcmp(in, OWN[i][0]) ? OWN[i][0] : "",
                 strcmp(in, OWN[i][0]) ? "]\n" : "", OWN[i][1]);
        in = OWN[i][0];
    }
    for (int i = 0; i < COMES; i++) { /* sections again, and the last line without its end */
        size_t n = strlen(theirs);
        snprintf(theirs + n, sizeof(theirs) - n, "%s[%s]\n%s=%s", i ? "\n" : "", COME[i][0], COME[i][1], COME[i][2]);
    }
    for (int have = 0; have < 3; have++) { /* this player with every one of its own, with one, and with no config.ini */
        BackupPlaces r1 = {BASE "/other/oasis", BASE "/other/device_config.ini", NAMED, "R1", "x"}, m1 = r1;
        m1.device = "M1 Plus";
        assert(!system("rm -rf " NAMED " " BASE "/other"));
        put(NAMED "/.keep", "");
        put(BASE "/other/oasis/prefs.txt", "day=1\n");
        put(OTHERS, theirs);
        assert(backup_make(&r1, BACKUP_MANUAL, false, 1794000000, name, sizeof(name)));
        ours[0] = 0;
        in = "";
        for (int i = OWNS - 1; i >= 0 && have < 2; i--) /* in another order than theirs */
            if (!have || !strcmp(OWN[i][1], "volume")) {
                size_t n = strlen(ours);
                snprintf(ours + n, sizeof(ours) - n, "[%s]\n%s = %d\n", OWN[i][0], OWN[i][1], 10 + i);
            }
        if (have < 2) {
            strcat(ours, "[audio]\ngapless = 1\n");
            put(OTHERS, ours);
        } else
            assert(!unlink(OTHERS));
        assert(backup_stage(&m1, name, false) && backup_apply_staged(&m1, made, sizeof(made)));
        assert(holds(BASE "/other/oasis/prefs.txt", "day=1\n") && !there(OTHERS ".part"));
        for (int i = 0; i < OWNS; i++) {
            char mine[16] = "";
            if (!have || (have == 1 && !strcmp(OWN[i][1], "volume")))
                snprintf(mine, sizeof(mine), "%d", 10 + i);
            if (strcmp(said(OTHERS, OWN[i][0], OWN[i][1]), mine))
                fprintf(stderr, "another model's [%s] %s: \"%s\", not \"%s\"\n", OWN[i][0], OWN[i][1], said(OTHERS, OWN[i][0], OWN[i][1]), mine);
            assert(!strcmp(said(OTHERS, OWN[i][0], OWN[i][1]), mine));
        }
        for (int i = 0; i < COMES; i++)
            assert(!strcmp(said(OTHERS, COME[i][0], COME[i][1]), COME[i][2]));
        /* On the model it was made on, all of it, to the byte */
        put(OTHERS, ours);
        assert(backup_stage(&r1, name, false) && backup_apply_staged(&r1, made, sizeof(made)));
        char all[2100] = "";
        FILE *f = fopen(OTHERS, "r");
        assert(f && fread(all, 1, sizeof(all) - 1, f) == strlen(theirs) && !fclose(f) && !strcmp(all, theirs));
    }
    /* One spoiled by a power cut, with a line that begins with a zero byte: read as Sonix's config reads it, to the end */
    BackupPlaces m1 = {BASE "/other/oasis", BASE "/other/device_config.ini", NAMED, "M1 Plus", "x"};
    char spoiled[300];
    snprintf(spoiled, sizeof(spoiled), NAMED "/" BACKUP_FOLDER "/%s/player/config.ini", name);
    FILE *f = fopen(spoiled, "w");
    static const char BYTES[] = "\0\0\n[player]\nvolume = 90\nskip_articles = 1\n";
    assert(f && fwrite(BYTES, 1, sizeof(BYTES) - 1, f) == sizeof(BYTES) - 1 && !fclose(f));
    put(OTHERS, "[player]\nvolume = 12\n");
    assert(backup_stage(&m1, name, false) && backup_apply_staged(&m1, made, sizeof(made)));
    assert(!strcmp(said(OTHERS, "player", "volume"), "12") && !strcmp(said(OTHERS, "player", "skip_articles"), "1"));
    assert(!system("rm -rf " NAMED " " BASE "/other"));
}
/* Taking one in (D460), on a card of its own: what a computer left in .oasis-sync/backups, moved into Oasis Backups. */
#define TAKE BASE "/take-card"
#define STAGED TAKE "/.oasis-sync/backups"
#define TRIP STAGED "/Before the trip"
#define NOT_A_NAME "Not a backup's name"
#define NOT_READ "Not a backup this player can read"
#define IS_THERE "A backup of that name is there"
#define NOT_NOW "The player can't take a backup in now"
static int rename_fails; /* with this */
int __real_rename(const char *from, const char *to);
int __wrap_rename(const char *from, const char *to);
int __wrap_rename(const char *from, const char *to) {
    if (!rename_fails)
        return __real_rename(from, to);
    errno = rename_fails;
    return -1;
}
static bool types_hidden; /* as from a file system that doesn't say what each name is */
struct dirent *__real_readdir(DIR *d);
struct dirent *__wrap_readdir(DIR *d);
struct dirent *__wrap_readdir(DIR *d) {
    struct dirent *e = __real_readdir(d);
    if (e && types_hidden)
        e->d_type = DT_UNKNOWN;
    return e;
}
static int looks;
int __real_lstat(const char *path, struct stat *st);
int __wrap_lstat(const char *path, struct stat *st);
int __wrap_lstat(const char *path, struct stat *st) {
    looks++;
    return __real_lstat(path, st);
}
/* What is flushed out of the card's cache, in order, and whether the trip was in Oasis Backups by then. "all" is the card. */
static struct {
    char path[300];
    bool moved;
} flushed[64];
static int flushes, fsync_fails; /* with this */
int __real_fsync(int fd);
int __wrap_fsync(int fd);
int __real_syncfs(int fd);
int __wrap_syncfs(int fd);
static int flush(int fd, bool all) {
    if (flushes < 64) {
        char link[64];
        snprintf(link, sizeof(link), "/proc/self/fd/%d", fd);
        ssize_t n = all ? 0 : readlink(link, flushed[flushes].path, sizeof(flushed[0].path) - 1);
        flushed[flushes].path[n > 0 ? n : 0] = 0;
        if (all)
            strcpy(flushed[flushes].path, "all");
        flushed[flushes++].moved = there(TAKE "/" BACKUP_FOLDER "/Before the trip");
    }
    if (!fsync_fails)
        return all ? __real_syncfs(fd) : __real_fsync(fd);
    errno = fsync_fails;
    return -1;
}
int __wrap_fsync(int fd) { return flush(fd, false); }
int __wrap_syncfs(int fd) { return flush(fd, true); }
/* Its place among those flushed, before the move or after it; -1 for none. */
static int flushed_at(const char *path, bool moved) {
    for (int i = 0; i < flushes; i++)
        if (!strcmp(flushed[i].path, path) && flushed[i].moved == moved)
            return i;
    return -1;
}
static void run(const char *cmd) {
    if (system(cmd)) {
        fprintf(stderr, "could not: %s\n", cmd);
        abort();
    }
}
/* Every name on the card, what each is, where a link leads and what a file holds, as one number. */
static void card_as_it_is(char out[80]) {
    FILE *f = popen("cd " TAKE " && (find . -printf '%y %p %l\\n' | sort; find . -type f -print0 | sort -z | xargs -0 -r sha256sum) | sha256sum", "r");
    assert(f && fgets(out, 80, f) && strlen(out) > 64);
    pclose(f);
}
static bool take(const char *name, char *why, size_t size) {
    BackupPlaces p = {PLAYER, BASE "/usr/data/device_config.ini", TAKE, "R1", "x"};
    snprintf(why, size, "-");
    return backup_take_in(&p, name, why, size);
}
/* Not taken in, with these words, and nothing on the card moved, made or changed. */
static void refused(const char *what, const char *name, const char *want) {
    char before[80], after[80], why[200];
    card_as_it_is(before);
    bool took = take(name, why, sizeof(why));
    card_as_it_is(after);
    if (took || strcmp(why, want) || strcmp(before, after)) {
        fprintf(stderr, "%s: %s, \"%s\" for \"%s\", the card %s\n", what, took ? "taken in" : "refused", why, want,
                strcmp(before, after) ? "changed" : "as it was");
        abort();
    }
}
/* The card with nothing but the worked example staged, under this name. */
static void staged_as(const char *fixture, const char *name) {
    char cmd[1600];
    run("rm -rf " TAKE " && mkdir -p " STAGED);
    snprintf(cmd, sizeof(cmd), "cp -r '%s/backup/Before the trip' '" STAGED "/%s'", fixture, name);
    run(cmd);
}
static void taken_in(const char *name) {
    char why[200], path[700];
    if (!take(name, why, sizeof(why))) {
        fprintf(stderr, "\"%s\" not taken in: %s\n", name, why);
        abort();
    }
    snprintf(path, sizeof(path), STAGED "/%s", name);
    assert(!there(path));
    snprintf(path, sizeof(path), TAKE "/" BACKUP_FOLDER "/%s/backup.txt", name);
    assert(there(path));
}
/* Answered only once the card has it: a power cut finds it whole, and never in neither folder. */
static void take_in_flushed(const char *fixture) {
    for (int made = 1; made >= 0; made--) { /* no Oasis Backups before, then one */
        staged_as(fixture, "Before the trip");
        if (!made)
            run("mkdir '" TAKE "/" BACKUP_FOLDER "'");
        flushes = 0;
        taken_in("Before the trip");
        int itself = flushed_at(TAKE "/" BACKUP_FOLDER "/Before the trip", true), to = flushed_at(TAKE "/" BACKUP_FOLDER, true);
        int top = flushed_at(TAKE, true), from = flushed_at("all", true);
        assert(flushed_at("all", false) == 0); /* its files, before it is moved */
        assert(itself > 0 && to > itself && from > to); /* itself, where it is now, then the rest */
        assert(made ? top > to && top < from : top < 0);
    }
    /* The card can't flush, or its driver doesn't: it is there all the same, and said to be */
    static const int WHY[] = {EIO, EINVAL};
    for (int i = 0; i < 2; i++) {
        staged_as(fixture, "Before the trip");
        fsync_fails = WHY[i];
        taken_in("Before the trip");
        fsync_fails = 0;
    }
}
static void take_in_refusals(const char *fixture) {
    BackupPlaces p = {PLAYER, BASE "/usr/data/device_config.ini", TAKE, "R1", "x"};
    OasisBackup b[4];
    char cmd[1600], long_name[100];
    /* Taken in whole, on a card with no Oasis Backups yet, and listed by its name */
    staged_as(fixture, "Before the trip");
    taken_in("Before the trip");
    assert(backup_list(&p, b, 4) == 1 && !strcmp(b[0].name, "Before the trip") && !strcmp(b[0].label, "Before the trip"));
    snprintf(cmd, sizeof(cmd), "diff -r '%s/backup/Before the trip' '" TAKE "/" BACKUP_FOLDER "/Before the trip'", fixture);
    run(cmd);
    refused("asked for again, nothing staged", "Before the trip", NOT_READ);
    /* One of that name there: the same, or in other letter case, whatever it is */
    snprintf(cmd, sizeof(cmd), "cp -r '%s/backup/Before the trip' '" STAGED "/'", fixture);
    run(cmd);
    refused("a second of the same name", "Before the trip", IS_THERE);
    run("mv '" TRIP "' '" STAGED "/BEFORE THE TRIP'");
    refused("the same in capitals", "BEFORE THE TRIP", IS_THERE);
    run("rm -rf '" TAKE "/" BACKUP_FOLDER "'/* && mkdir '" TAKE "/" BACKUP_FOLDER "/before THE trip'");
    refused("a folder there that is no backup", "BEFORE THE TRIP", IS_THERE);
    run("rmdir '" TAKE "/" BACKUP_FOLDER "'/* && touch '" TAKE "/" BACKUP_FOLDER "/before the trip'");
    refused("a file there", "BEFORE THE TRIP", IS_THERE);
    run("rm '" TAKE "/" BACKUP_FOLDER "'/* && ln -s nowhere '" TAKE "/" BACKUP_FOLDER "/BEFORE THE TRIP'");
    refused("a link to nothing there", "BEFORE THE TRIP", IS_THERE);
    run("rm '" TAKE "/" BACKUP_FOLDER "'/* && mkdir '" TAKE "/" BACKUP_FOLDER "/Before the trip 2'");
    taken_in("BEFORE THE TRIP"); /* a longer name beside it is another */

    /* Names */
    staged_as(fixture, "Before the trip");
    snprintf(long_name, sizeof(long_name), "%s", times("x", 80));
    static const char *const NAMES[] = {"..", ".", "a/b", "Before the trip/", "/Before the trip", ".hidden", "", NULL};
    for (int i = 0; i < 8; i++)
        refused(NAMES[i] ? NAMES[i] : "no name", NAMES[i], NOT_A_NAME);
    refused("80 bytes", long_name, NOT_A_NAME);
    long_name[79] = 0;
    staged_as(fixture, long_name);
    taken_in(long_name);

    /* What is staged. Each is made of the worked example by one command. */
    static const struct {
        const char *what, *cmd;
    } NOT_ONE[] = {
        {"no backup.txt", "rm '" TRIP "/backup.txt'"},
        {"no player folder", "rm -r '" TRIP "/player'"},
        {"with the library", "sed -i s/library=0/library=1/ '" TRIP "/backup.txt'"},
        {"a daily one", "sed -i s/kind=manual/kind=daily/ '" TRIP "/backup.txt'"},
        {"of no kind", "sed -i /kind=/d '" TRIP "/backup.txt'"},
        {"made at no time", "sed -i /made=/d '" TRIP "/backup.txt'"},
        {"a library.db", "touch '" TRIP "/card/.oasis/library.db'"},
        {"the library's playlists", "mkdir '" TRIP "/card/playlist_data'"},
        {"a file more in player", "touch '" TRIP "/player/extra.txt'"},
        {"a folder in player", "mkdir '" TRIP "/player/PEQ'"},
        {"a folder for a file", "rm '" TRIP "/player/prefs.txt' && mkdir '" TRIP "/player/prefs.txt'"},
        {"a file for a folder", "rm -r '" TRIP "/card/.oasis/PEQ' && touch '" TRIP "/card/.oasis/PEQ'"},
        {"a file for player", "rm -r '" TRIP "/player' && touch '" TRIP "/player'"},
        {"a file more at the top", "touch '" TRIP "/extra.txt'"},
        {"a folder more at the top", "mkdir '" TRIP "/extra'"},
        {"a file in card", "touch '" TRIP "/card/one.txt'"},
        {"a folder in a preset folder", "mkdir '" TRIP "/card/.oasis/PEQ/deeper' && touch '" TRIP "/card/.oasis/PEQ/deeper/x.txt'"},
        {"an empty one there", "mkdir '" TRIP "/card/.oasis/PEQ/deeper'"},
        {"another case of a name", "mv '" TRIP "/player/prefs.txt' '" TRIP "/player/PREFS.txt'"},
        {"a write cut short at the top", "touch '" TRIP "/.backup.txt.oasis-partial'"},
        {"in player", "touch '" TRIP "/player/.prefs.txt.oasis-partial'"},
        {"in a preset folder", "touch '" TRIP "/card/.oasis/PEQ/.one.txt.oasis-partial'"},
        {"a hidden folder", "mkdir '" TRIP "/card/.oasis/.hidden'"},
        {"a link for a file", "mv '" TRIP "/player/prefs.txt' " TAKE "/p && ln -s " TAKE "/p '" TRIP "/player/prefs.txt'"},
        {"a link in a preset folder", "ln -s one.txt '" TRIP "/card/.oasis/PEQ/two.txt'"},
        {"a link for the note", "mv '" TRIP "/backup.txt' " TAKE "/n && ln -s " TAKE "/n '" TRIP "/backup.txt'"},
        {"a link for player", "mv '" TRIP "/player' " TAKE "/p && ln -s " TAKE "/p '" TRIP "/player'"},
        {"a link for a preset folder", "mv '" TRIP "/card/.oasis/PEQ' " TAKE "/p && ln -s " TAKE "/p '" TRIP "/card/.oasis/PEQ'"},
        {"no file and no folder", "mkfifo '" TRIP "/card/.oasis/PEQ/pipe'"},
        {"a link for the whole", "mv '" TRIP "' " TAKE "/b && ln -s " TAKE "/b '" TRIP "'"},
        {"a link for backups", "mv " STAGED " " TAKE "/b && ln -s " TAKE "/b " STAGED},
        {"a link for .oasis-sync", "mv " TAKE "/.oasis-sync " TAKE "/s && ln -s " TAKE "/s " TAKE "/.oasis-sync"},
        {"a file for the whole", "rm -r '" TRIP "' && touch '" TRIP "'"},
        {"nothing at all", "rm -r " TAKE "/.oasis-sync"},
    };
    for (size_t i = 0; i < sizeof(NOT_ONE) / sizeof(NOT_ONE[0]); i++) {
        staged_as(fixture, "Before the trip");
        run(NOT_ONE[i].cmd);
        refused(NOT_ONE[i].what, "Before the trip", NOT_READ);
        /* Asked in this order: what is staged comes before what is there */
        run("mkdir -p '" TAKE "/" BACKUP_FOLDER "/Before the trip'");
        refused(NOT_ONE[i].what, "Before the trip", NOT_READ);
    }
    /* A note of 4 KB is read, and none longer: the interface may be waiting */
#define NOTE_OF(size) "f='" TRIP "/backup.txt'; n=$(stat -c %s \"$f\") && { printf '#'; head -c $((" #size " - n - 2)) /dev/zero | tr '\\0' x; echo; } >> \"$f\" && " \
                      "[ $(stat -c %s \"$f\") = " #size " ]"
    staged_as(fixture, "Before the trip");
    run(NOTE_OF(4097));
    refused("a note of 4097 bytes", "Before the trip", NOT_READ);
    staged_as(fixture, "Before the trip");
    run(NOTE_OF(4096));
    taken_in("Before the trip");
    /* Many presets: each is asked after by its folder's listing, not one by one, where the card says there what it is */
    staged_as(fixture, "Before the trip");
    run("for i in $(seq 500); do : > '" TRIP "/card/.oasis/PEQ/'$i.txt; done");
    looks = 0;
    taken_in("Before the trip");
    assert(types_hidden ? looks > 500 : looks < 20);
    /* Folders with nothing in them are no reason */
    staged_as(fixture, "Before the trip");
    run("rm '" TRIP "'/player/* '" TRIP "'/card/.oasis/PEQ/*");
    taken_in("Before the trip");
    staged_as(fixture, "Before the trip");
    run("rm -r '" TRIP "/card'");
    taken_in("Before the trip");

    /* The move itself fails, or there is nowhere to move it to */
    staged_as(fixture, "Before the trip");
    rename_fails = EIO;
    refused("a move that fails, no Oasis Backups before", "Before the trip", NOT_NOW);
    run("mkdir '" TAKE "/" BACKUP_FOLDER "'");
    refused("a move that fails", "Before the trip", NOT_NOW);
    /* A FAT32 card finds "Été" under "été" only as it is moved there, by its short name */
    rename_fails = EEXIST;
    refused("a move onto a name the card has", "Before the trip", IS_THERE);
    rename_fails = ENOTEMPTY;
    refused("a move onto a folder with something in it", "Before the trip", IS_THERE);
    rename_fails = 0;
    run("rmdir '" TAKE "/" BACKUP_FOLDER "' && touch '" TAKE "/" BACKUP_FOLDER "'");
    refused("a file for Oasis Backups", "Before the trip", NOT_NOW);
    run("rm '" TAKE "/" BACKUP_FOLDER "' && mkdir " TAKE "/b && ln -s b '" TAKE "/" BACKUP_FOLDER "'");
    refused("a link for Oasis Backups", "Before the trip", NOT_NOW);
    run("rm '" TAKE "/" BACKUP_FOLDER "'");
    taken_in("Before the trip"); /* and the next works */
    run("rm -rf " TAKE);
}
int main(int argc, char **argv) {
    assert(argc == 2); /* tools/fixtures/named-backup-r1 */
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
    assert(!list[0].label[0] && !list[1].label[0] && !list[2].label[0]); /* the player gives its own no name (D458) */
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
    worked_example(argv[1]);
    another_models();
    name_line();
    read_as_before();
    long_note_line();
    named_ones_kept();
    take_in_flushed(argv[1]);
    take_in_refusals(argv[1]);
    run("rm -rf " TAKE);
    types_hidden = true;
    take_in_refusals(argv[1]);
    types_hidden = false;
    puts("backup: all as they should be");
    return 0;
}
