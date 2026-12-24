/* same_song.c and same_song_db.c on their own (D461): the list every Oasis Core product passes, then a made-up library
 * and its playlists, on the SQLite Sonix's checkout carries. tools/asan-check.sh runs it.
 *   same-song-test LIST DIR */
#include "same_song.h"
#include "src/system/db/sqlite3.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int failed;
static void check(bool ok, const char *what) {
    if (!ok) {
        printf("FAIL %s\n", what);
        failed++;
    }
}
static void the_list(const char *file) {
    FILE *f = fopen(file, "r");
    assert(f);
    char line[2000];
    int cases = 0;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0] || line[0] == '#')
            continue;
        char *field[9], *at = line;
        int n = 0;
        for (; n < 9 && at; n++) {
            field[n] = at;
            at = strchr(at, '\t');
            if (at)
                *at++ = 0;
        }
        assert(n == 9 && !at);
        for (int by = 0; by < 2; by++) {
            uint64_t there = same_song_key(field[0], field[1], field[2], by), going = same_song_key(field[3], field[4], field[5], by);
            char said[300];
            snprintf(said, sizeof(said), "%s: %s", by ? "Album artist" : "Artist", field[8]);
            check((there && there == going) == !strcmp(field[6 + by], "same"), said);
            cases++;
        }
    }
    fclose(f);
    check(cases > 80, "the list was read");
    printf("same-song list: %d checks\n", cases);
}

static sqlite3 *db;
static sqlite3_stmt *add_track, *add_row;
static void run(const char *sql) {
    char *why = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &why) != SQLITE_OK) {
        printf("%s: %s\n", sql, why);
        exit(1);
    }
}
static void track(const char *path, const char *name, const char *artist, const char *album_artist, const char *album) {
    const char *v[5] = {path, name, artist, album_artist, album};
    for (int i = 0; i < 5; i++)
        sqlite3_bind_text(add_track, i + 1, v[i], -1, SQLITE_TRANSIENT);
    assert(sqlite3_step(add_track) == SQLITE_DONE);
    sqlite3_reset(add_track);
}
static void playlist(const char *quoted, int count, const char *const *paths) {
    char sql[300];
    snprintf(sql, sizeof(sql), "CREATE TABLE %s(idx INTEGER PRIMARY KEY, path TEXT, title TEXT, artist TEXT, seconds INT, present INT, mount INT)", quoted);
    run(sql);
    snprintf(sql, sizeof(sql), "INSERT INTO %s(path,title,artist,present) VALUES(?,'','',1)", quoted);
    assert(sqlite3_prepare_v2(db, sql, -1, &add_row, NULL) == SQLITE_OK);
    for (int i = 0; i < count; i++) {
        sqlite3_bind_text(add_row, 1, paths[i], -1, SQLITE_TRANSIENT);
        assert(sqlite3_step(add_row) == SQLITE_DONE);
        sqlite3_reset(add_row);
    }
    sqlite3_finalize(add_row);
}
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

int main(int argc, char **argv) {
    assert(argc == 3);
    the_list(argv[1]);
    check(!same_song_key(NULL, NULL, NULL, false) && !same_song_key("Crazy", NULL, "", true), "no names at all");
    check(same_song_key("\xff\xc3", "\xe2\x82", NULL, false) == same_song_key("\xff\xc3", "\xe2\x82", NULL, false), "bytes that aren't text");
    char *longest = malloc(20001);
    memset(longest, 'x', 20000);
    longest[20000] = 0;
    check(same_song_key(longest, longest, NULL, false) != 0, "a title of 20,000 letters");
    free(longest);

    char file[600];
    snprintf(file, sizeof(file), "%s/library.db", argv[2]);
    remove(file);
    assert(sqlite3_open(file, &db) == SQLITE_OK);
    run("CREATE TABLE MEDIA_TABLE(id INT,path TEXT COLLATE NOCASE,name TEXT COLLATE NOCASE,album TEXT COLLATE NOCASE,"
        "artist TEXT COLLATE NOCASE,album_artist TEXT COLLATE NOCASE,cue_id INT,PRIMARY KEY(id, path, cue_id));"
        "CREATE INDEX media_path_idx ON MEDIA_TABLE(path); BEGIN");
    assert(sqlite3_prepare_v2(db, "INSERT INTO MEDIA_TABLE(id,path,name,artist,album_artist,album,cue_id) VALUES(0,?,?,?,?,?,0)", -1, &add_track,
                              NULL) == SQLITE_OK);
    track("/c/crazy.flac", "Crazy", "Gnarls Barkley", "Gnarls Barkley", "St. Elsewhere");
    track("/c/hits/crazy.flac", "Crazy", "Gnarls Barkley", "Various Artists", "Hits of 2006");
    track("/c/more/crazy.flac", "Crazy", "Gnarls Barkley", "", "More hits");
    track("/c/live.flac", "Crazy (Live)", "Gnarls Barkley", "Gnarls Barkley", "On stage");
    track("/c/pressure.flac", "Under Pressure", "Queen", "Queen", "Hot Space");
    track("/c/duet.flac", "Under Pressure", "Queen & David Bowie", "Queen", "Best of Bowie");
    track("/c/bare.flac", "Bare", "Someone", "", "");
    track("/c/bare2.flac", "Bare", "Someone", "", "Dressed");
    const char *road[] = {"/c/gone.flac", "/c/crazy.flac", "/c/hits/crazy.flac", "/c/pressure.flac", "/c/bare.flac"};
    playlist("\"M3U_Road \"\"trip\"\" 100%\"", COUNT(road), road);
    playlist("\"M3U_Empty\"", 0, NULL);

    run("COMMIT");
    uint8_t what[16];
    SongsFound f;
    const char *name = "Road \"trip\" 100%";
    char *one[] = {"/c/more/crazy.flac"};
    check(same_songs_in(file, name, one, 1, false, what, &f) && f.fresh == 1 && f.same == 1 && what[0] == SONG_SAME && !strcmp(f.title, "Crazy") &&
              !strcmp(f.album, "St. Elsewhere"), "one song there from another album: the first there says which");
    char *mixed[] = {"/C/CRAZY.flac", "/c/live.flac", "/c/duet.flac", "/c/more/crazy.flac", "/c/more/crazy.flac", "/pod/episode.mp3"};
    check(same_songs_in(file, name, mixed, 6, false, what, &f) && f.fresh == 4 && f.same == 1 && what[0] == SONG_THERE && what[1] == SONG_NEW &&
              what[2] == SONG_NEW && what[3] == SONG_SAME && what[4] == SONG_THERE && what[5] == SONG_NEW && !strcmp(f.title, "Crazy (Live)"),
          "by Artist: there, another version, a duet, the same song, given twice, an episode");
    check(same_songs_in(file, name, mixed, 6, true, what, &f) && f.fresh == 4 && f.same == 2 && what[2] == SONG_SAME && what[3] == SONG_SAME &&
              !strcmp(f.album, "Hot Space"), "by Album artist: the duet too, its album the one said");
    char *bare[] = {"/c/bare2.flac"};
    check(same_songs_in(file, name, bare, 1, false, what, &f) && f.same == 1 && !f.album[0], "one there with no album");
    check(same_songs_in(file, "Empty", mixed, 6, false, what, &f) && f.fresh == 5 && !f.same, "an empty playlist");
    check(same_songs_in(file, name, NULL, 0, false, what, &f) && !f.fresh && !f.same, "nothing going in");
    check(!same_songs_in(file, "Deleted", one, 1, false, what, &f), "a playlist that isn't there");
    check(!same_songs_in("/nowhere/library.db", name, one, 1, false, what, &f), "a library that isn't there");

    /* 10,000 in the playlist and 2,000 going in, every tenth of them there from another album. */
    static char kept[12000][64];
    static const char *there[10000];
    static char *going[2000];
    static uint8_t said[2000];
    run("BEGIN");
    for (int i = 0; i < 12000; i++) {
        int in = i < 10000, n = in ? i : (i - 10000) % 10 ? 50000 + i : i - 10000;
        char title[80], artist[40];
        snprintf(title, sizeof(title), "Söng number %d (feat. Guest %d)", n, i);
        snprintf(artist, sizeof(artist), "Ártist %d", n % 500);
        snprintf(kept[i], sizeof(kept[i]), "/mnt/sd_0/Music/%s/%05d.flac", in ? "First" : "Second", i);
        track(kept[i], title, artist, artist, in ? "First" : "Second");
        if (in)
            there[i] = kept[i];
        else
            going[i - 10000] = kept[i];
    }
    playlist("\"M3U_Large\"", 10000, there);
    run("COMMIT");
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    bool ok = same_songs_in(file, "Large", going, 2000, false, said, &f);
    clock_gettime(CLOCK_MONOTONIC, &b);
    int right = 0;
    for (int i = 0; i < 2000; i++)
        right += said[i] == (i % 10 ? SONG_NEW : SONG_SAME);
    check(ok && f.fresh == 2000 && f.same == 200 && right == 2000, "10,000 there and 2,000 going in");
    double ms = (double)(b.tv_sec - a.tv_sec) * 1000 + (double)(b.tv_nsec - a.tv_nsec) / 1e6;
    clock_gettime(CLOCK_MONOTONIC, &a);
    ok = same_songs_in(file, "Large", going, 1, false, said, &f);
    clock_gettime(CLOCK_MONOTONIC, &b);
    printf("same-song: 2,000 into 10,000 in %.1f ms, 1 into 10,000 in %.1f ms\n", ms,
           (double)(b.tv_sec - a.tv_sec) * 1000 + (double)(b.tv_nsec - a.tv_nsec) / 1e6);
    check(ok && f.same == 1, "one into 10,000");
    sqlite3_finalize(add_track);
    sqlite3_close(db);
    printf(failed ? "same-song-test: %d FAILED\n" : "same-song-test: all good\n", failed);
    return failed ? 1 : 0;
}
