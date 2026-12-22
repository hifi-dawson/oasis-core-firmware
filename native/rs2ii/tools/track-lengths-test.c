/* track_lengths.c on its own (D429): made-up files and a made-up library in a folder given, the pass a step at a time.
 *   track-lengths-test FOLDER */
#include "src/system/db/sqlite3.h"
#include "track_lengths.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

static char dir[300], db_file[400], store[400];
static int reads, scans;
static bool may = true, may_asked = true;
static char last[500];
static int fails, vanish; /* the next reads that cannot be made; a read the file goes away in */
static int read_it(const char *path) { /* the "header": the file's text is its length */
    reads++;
    if (vanish) {
        vanish = 0;
        unlink(path);
        return LENGTH_NONE;
    }
    if (fails) {
        fails--;
        return LENGTH_UNKNOWN;
    }
    snprintf(last, sizeof(last), "%s", path);
    char file[500];
    snprintf(file, sizeof(file), "%.*s", (int)strcspn(path, "?"), path);
    FILE *f = fopen(file, "r");
    int n = 0;
    assert(f && fscanf(f, "%d", &n) == 1);
    fclose(f);
    return n;
}
static bool may_run(bool asked) { return asked ? may_asked : may; }
static int scans_ended(void) { return scans; }
static LengthsFrom FROM = {read_it, may_run, scans_ended, NULL};
static const char *track(int i) {
    static char p[4][500];
    static int at;
    at = (at + 1) % 4;
    snprintf(p[at], sizeof(p[at]), "%s/track %04d.flac", dir, i);
    return p[at];
}
static void write_track(int i, int seconds, time_t when) {
    FILE *f = fopen(track(i), "w");
    fprintf(f, "%d\n", seconds);
    fclose(f);
    struct utimbuf t = {when, when};
    utime(track(i), &t);
}
static void sql(const char *text) {
    sqlite3 *db;
    assert(sqlite3_open(db_file, &db) == SQLITE_OK && sqlite3_exec(db, text, NULL, NULL, NULL) == SQLITE_OK);
    sqlite3_close(db);
}
static void library_row(int i) {
    struct stat st;
    char text[900];
    stat(track(i), &st);
    snprintf(text, sizeof(text), "DELETE FROM MEDIA_TABLE WHERE path='%s'; INSERT INTO MEDIA_TABLE VALUES('%s',%lld,%lld)", track(i), track(i),
             (long long)st.st_size, (long long)st.st_mtime);
    sql(text);
}
static void all(void) {
    for (int i = 0; lengths_step(); i++)
        assert(i < 100000);
}
static void wav(const char *path, uint32_t rate, uint32_t data, uint32_t says, bool list) {
    FILE *f = fopen(path, "wb");
    unsigned char fmt[16] = {1, 0, 2, 0};
    uint32_t bytes = rate * 4, size = 16, riff = 0, odd = 5;
    memcpy(fmt + 4, &rate, 4);
    memcpy(fmt + 8, &bytes, 4);
    fwrite("RIFF", 1, 4, f), fwrite(&riff, 1, 4, f), fwrite("WAVE", 1, 4, f);
    if (list)
        fwrite("LIST", 1, 4, f), fwrite(&odd, 1, 4, f), fwrite("hello\0", 1, 6, f); /* an odd one, and its pad */
    fwrite("fmt ", 1, 4, f), fwrite(&size, 1, 4, f), fwrite(fmt, 1, 16, f);
    fwrite("data", 1, 4, f), fwrite(&says, 1, 4, f);
    for (uint32_t i = 0; i < data; i++)
        fputc(0, f);
    fclose(f);
}
int main(int argc, char **argv) {
    assert(argc == 2);
    snprintf(dir, sizeof(dir), "%s", argv[1]);
    snprintf(db_file, sizeof(db_file), "%s/library.db", dir);
    snprintf(store, sizeof(store), "%s/lengths.bin", dir);
    sql("CREATE TABLE MEDIA_TABLE(path TEXT, size INT, mtime INT)");
    enum { N = 700 };
    for (int i = 0; i < N; i++) {
        write_track(i, 100 + i, 1000000 + i * 10);
        library_row(i);
    }
    assert(lengths_of(track(3)) == LENGTH_NONE); /* before it is open: nothing is said, nothing is asked */
    /* What is on screen first, the last asked for before the others. */
    assert(lengths_open(dir, db_file, &FROM));
    assert(lengths_of(track(650)) == LENGTH_UNKNOWN && lengths_of(track(651)) == LENGTH_UNKNOWN && lengths_of(track(650)) == LENGTH_UNKNOWN);
    assert(!lengths_came() && lengths_step() && !strcmp(last, track(650)) && lengths_came() && !lengths_came());
    assert(lengths_of(track(650)) == 750 && lengths_step() && lengths_of(track(651)) == 751 && reads == 2);
    /* Nothing while it may not. */
    may = may_asked = false;
    lengths_of(track(5));
    assert(!lengths_step() && reads == 2);
    may_asked = true; /* a row is waiting, and the rest are not read yet */
    assert(lengths_step() && reads == 3 && !lengths_step() && reads == 3);
    may = true;
    /* Then the whole library, each file once. */
    all();
    assert(reads == N && lengths_kept() == N);
    for (int i = 0; i < N; i++)
        assert(lengths_of(track(i)) == 100 + i);
    all();
    assert(reads == N);
    /* Kept: the next start reads none. */
    lengths_close();
    assert(lengths_open(dir, db_file, &FROM) && lengths_kept() == N);
    all();
    assert(reads == N && lengths_of(track(699)) == 799);
    /* The same card where another player has it: its files are known by where they are on it. */
    {
        char moved[700], link[400];
        lengths_close();
        unlink(store);
        FROM.root = dir;
        assert(lengths_open(dir, db_file, &FROM));
        all();
        lengths_close();
        reads = 0;
        snprintf(link, sizeof(link), "%s-moved", dir);
        unlink(link);
        assert(!symlink(dir, link));
        FROM.root = link;
        snprintf(moved, sizeof(moved), "%s/track 0012.flac", link);
        assert(lengths_open(dir, db_file, &FROM) && lengths_of(moved) == 112 && !reads);
        lengths_close();
        unlink(link);
        FROM.root = NULL;
        unlink(store);
        assert(lengths_open(dir, db_file, &FROM));
        all();
        reads = N;
    }
    /* A file changed is read again once a scan has seen it, and one added is read. */
    write_track(7, 42, 2000000);
    library_row(7);
    write_track(N, 9, 2000001);
    library_row(N);
    all();
    assert(reads == N && lengths_of(track(7)) == 107);
    scans++;
    all();
    assert(reads == N + 2 && lengths_of(track(7)) == 42 && lengths_of(track(N)) == 9 && lengths_kept() == N + 1);
    /* A file with no length to give is known to have none, and not read again. */
    write_track(8, 0, 2000002);
    library_row(8);
    scans++;
    all();
    assert(lengths_of(track(8)) == LENGTH_NONE && reads == N + 3);
    scans++;
    all();
    assert(reads == N + 3);
    /* A cue sheet's tracks are each their own. */
    char cue[600];
    snprintf(cue, sizeof(cue), "%s?track=2", track(9));
    assert(lengths_of(cue) == LENGTH_UNKNOWN && lengths_step() && lengths_of(cue) == 109 && lengths_of(track(9)) == 109);
    /* One that is gone is left unknown, and the store goes on. */
    assert(lengths_of(track(9999)) == LENGTH_UNKNOWN && lengths_step() && lengths_of(track(9999)) == LENGTH_UNKNOWN);
    /* More asked for than it keeps: the oldest go, none twice, nothing is lost of memory. */
    for (int i = 0; i < 300; i++)
        lengths_of(track(5000 + i % 120));
    all();
    lengths_close();
    /* A record cut short by a power cut is passed over, and what is added after it is read back. */
    struct stat st;
    assert(!stat(store, &st) && !truncate(store, st.st_size - 10));
    assert(lengths_open(dir, db_file, &FROM));
    int kept = lengths_kept();
    write_track(N + 1, 77, 2000003);
    library_row(N + 1);
    scans++;
    all();
    lengths_close();
    assert(lengths_open(dir, db_file, &FROM) && lengths_kept() >= kept + 1 && lengths_of(track(N + 1)) == 77);
    lengths_close();
    /* Damage inside it loses that one alone. */
    FILE *f = fopen(store, "r+b");
    fseek(f, 8 + 24 * 10 + 4, SEEK_SET);
    fputc(0x5a, f);
    fputc(0xa5, f);
    fclose(f);
    assert(lengths_open(dir, db_file, &FROM) && lengths_kept() >= N - 1);
    lengths_close();
    /* Another file in its place is not read as ours. */
    f = fopen(store, "wb");
    fputs("something else entirely", f);
    fclose(f);
    reads = 0;
    assert(lengths_open(dir, db_file, &FROM) && lengths_kept() == 0);
    all();
    assert(reads == N + 2);
    lengths_close();
    /* A read that fails is not held against the file: none for now, and tried again at the next start. */
    write_track(20, 333, 2000010);
    library_row(20);
    assert(lengths_open(dir, db_file, &FROM));
    fails = 1;
    assert(lengths_of(track(5555)) == LENGTH_UNKNOWN); /* no such file: passed over */
    write_track(5555, 61, 2000011);
    assert(lengths_step() && lengths_of(track(5555)) == LENGTH_NONE && !fails);
    lengths_close();
    assert(lengths_open(dir, db_file, &FROM));
    assert(lengths_of(track(5555)) == LENGTH_UNKNOWN && lengths_step() && lengths_of(track(5555)) == 61);
    /* The card gone while it is read: nothing is kept of it, and it is there again with the card. */
    write_track(5556, 62, 2000012);
    lengths_of(track(5556));
    vanish = 1;
    lengths_came();
    assert(lengths_step() && lengths_of(track(5556)) == LENGTH_UNKNOWN && !lengths_came());
    write_track(5556, 62, 2000012);
    assert(lengths_step() && lengths_of(track(5556)) == 62);
    all();
    /* Tracks that have left the library leave the store, once there are many: the few, as of a card that is out, stay. */
    {
        char some[200];
        int before = lengths_kept();
        snprintf(some, sizeof(some), "DELETE FROM MEDIA_TABLE WHERE rowid %% 4 != 0");
        sql(some);
        lengths_spare = 5000;
        scans++;
        all();
        assert(lengths_kept() == before);
        lengths_spare = 10;
        scans++;
        all();
        int left = lengths_kept();
        assert(left < before / 3 && left > before / 6);
        reads = 0;
        lengths_close();
        assert(lengths_open(dir, db_file, &FROM) && lengths_kept() == left);
        all();
        assert(!reads);
        scans++;
        all();
        scans++;
        all();
        assert(!reads && lengths_kept() == left); /* walked again and again: the same */
    }
    lengths_close();
    /* No library yet, then one. */
    char none[400];
    snprintf(none, sizeof(none), "%s/none.db", dir);
    assert(lengths_open(dir, none, &FROM) && !lengths_step());
    lengths_close();
    /* WAV files. */
    char w[400];
    snprintf(w, sizeof(w), "%s/a.wav", dir);
    wav(w, 8000, 96000, 96000, false);
    assert(wav_seconds(w) == 3);
    wav(w, 8000, 96000, 96000, true);
    assert(wav_seconds(w) == 3);
    wav(w, 8000, 64000, 0, false); /* never finished: what is there */
    assert(wav_seconds(w) == 2);
    wav(w, 8000, 64000, 0xffffffffu, false);
    assert(wav_seconds(w) == 2);
    wav(w, 0, 100, 100, false);
    assert(wav_seconds(w) == LENGTH_NONE);
    f = fopen(w, "wb");
    fputs("RIFF", f);
    fclose(f);
    assert(wav_seconds(w) == LENGTH_NONE && wav_seconds("/nowhere.wav") == LENGTH_NONE);
    puts("track-lengths: all good");
    return 0;
}
