/* A card that comes from a player with another path for it (D329, src/card_paths.c): what its library, its books and its
 * lists keep by the full path made this player's, on the SQLite Sonix's checkout carries, in a folder of the test's.
 * Built and run by tools/asan-check.sh:
 *   card-paths-test DIR */
#include "card_paths.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "src/system/db/sqlite3.h"

static int failures;
static char dir[400];
static sqlite3 *db;
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", name);
    if (!ok)
        failures++;
}
static const char *in(const char *name) {
    static char out[4][600];
    static int next;
    char *o = out[next++ % 4];
    snprintf(o, sizeof(out[0]), "%s/%s", dir, name);
    return o;
}
static void open_db(const char *name) {
    sqlite3_close(db);
    db = NULL;
    if (sqlite3_open(in(name), &db) != SQLITE_OK) {
        printf("  FAIL cannot open %s\n", name);
        exit(1);
    }
}
static void exec(const char *sql) {
    char *err = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &err) != SQLITE_OK) {
        printf("  FAIL %s: %s\n", sql, err ? err : "?");
        failures++;
    }
    sqlite3_free(err);
}
static int number(const char *format, ...) {
    char sql[900];
    va_list args;
    va_start(args, format);
    vsnprintf(sql, sizeof(sql), format, args);
    va_end(args);
    sqlite3_stmt *q = NULL;
    int n = -1;
    if (sqlite3_prepare_v2(db, sql, -1, &q, NULL) == SQLITE_OK && sqlite3_step(q) == SQLITE_ROW)
        n = sqlite3_column_int(q, 0);
    else
        printf("  ?    %s: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_finalize(q);
    return n;
}
static void put(const char *name, const char *text) {
    FILE *f = fopen(in(name), "w");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}
static int is(const char *name, const char *text) {
    static char have[4000];
    FILE *f = fopen(in(name), "r");
    size_t n = f ? fread(have, 1, sizeof(have) - 1, f) : 0;
    have[n] = 0;
    if (f)
        fclose(f);
    if (strcmp(have, text))
        printf("  ?    %s is:\n%s", name, have);
    return f && !strcmp(have, text);
}
/* Sonix's key for an album with no artist (library.c, album_key): its folder's. */
static const char *folder_key(const char *folder) {
    static char out[4][16];
    static int next;
    char *o = out[next++ % 4];
    unsigned h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)folder; *p; p++)
        h = (h ^ (*p >= 'A' && *p <= 'Z' ? *p + 32u : *p)) * 16777619u;
    snprintf(o, sizeof(out[0]), "d%08x", h);
    return o;
}

/* Sonix's tables, as library.c makes them, with the columns this reads. */
static void library_tables(void) {
    unlink(in("library.db"));
    open_db("library.db");
    exec("CREATE TABLE MEDIA_TABLE(id INT,path TEXT COLLATE NOCASE,name TEXT COLLATE NOCASE,album TEXT COLLATE NOCASE,"
         "cue_id INT,album_key TEXT,PRIMARY KEY(id, path, cue_id));"
         "CREATE INDEX media_path_idx ON MEDIA_TABLE(path);"
         "CREATE TABLE ALBUM_GROUP_TABLE(album TEXT COLLATE NOCASE, album_key TEXT, sortkey TEXT, PRIMARY KEY(album, album_key));"
         "CREATE TABLE FAVOURITES(path TEXT PRIMARY KEY, name TEXT, artist TEXT, added_at INT);"
         "CREATE TABLE PLAY_COUNTS(path TEXT PRIMARY KEY, plays INT NOT NULL, last_played INT);"
         "CREATE TABLE PLAY_HISTORY(id INTEGER PRIMARY KEY AUTOINCREMENT, path TEXT NOT NULL, name TEXT, artist TEXT, played_at INT);"
         "CREATE TABLE PLAYBACK_STATE(id INT PRIMARY KEY, path TEXT, position REAL, updated_at INT);"
         "CREATE TABLE PLAYBACK_QUEUE(idx INT PRIMARY KEY, path TEXT, slot INT);"
         "CREATE TABLE FOLDER_TABLE(path TEXT COLLATE NOCASE PRIMARY KEY, mtime INT, files INT, names INT);"
         "CREATE TABLE CUE_STATE(path TEXT COLLATE NOCASE PRIMARY KEY, mtime INT, size INT, audio TEXT, version INT);"
         "CREATE TABLE ARTIST_LINK(path TEXT COLLATE NOCASE, artist TEXT COLLATE NOCASE);"
         "CREATE TABLE COUNT_TABLE(cn INT);"
         "CREATE TABLE \"M3U_Été \"\"live\"\"\"(idx INTEGER PRIMARY KEY, path TEXT, title TEXT);");
}
/* Two songs, one by an artist and one with none, kept under `root`. */
static void library_rows(const char *root) {
    char sql[2400];
    char own[200];
    snprintf(own, sizeof(own), "%s/Music/Loose Ünder", root);
    snprintf(sql, sizeof(sql),
             "INSERT INTO MEDIA_TABLE VALUES(1,'%s/Music/Café/01 Ça.flac','Ça','Café',0,'a1234');"
             "INSERT INTO MEDIA_TABLE VALUES(2,'%s/02 It''s.flac','It''s','Loose',0,'%s');"
             "INSERT OR IGNORE INTO ALBUM_GROUP_TABLE VALUES('Café','a1234','cafe');"
             "INSERT OR IGNORE INTO ALBUM_GROUP_TABLE VALUES('Loose','%s','loose');"
             "INSERT INTO FAVOURITES VALUES('%s/Music/Café/01 Ça.flac','Ça','X',5);"
             "INSERT INTO PLAY_COUNTS VALUES('%s/Music/Café/01 Ça.flac',3,100);"
             "INSERT INTO PLAY_HISTORY(path,name) VALUES('%s/Music/Café/01 Ça.flac','Ça');"
             "INSERT OR REPLACE INTO PLAYBACK_QUEUE VALUES(0,'%s/02 It''s.flac',-1);"
             "INSERT INTO FOLDER_TABLE VALUES('%s/Music/Café',1,2,3);"
             "INSERT INTO FOLDER_TABLE VALUES('%s',1,2,3);"
             "INSERT INTO CUE_STATE VALUES('%s/Music/Café/a.cue',1,2,'%s/Music/Café/a.wav',1);"
             "INSERT INTO ARTIST_LINK VALUES('%s/Music/Café/01 Ça.flac','A');"
             "INSERT INTO ARTIST_LINK VALUES('%s/Music/Café/01 Ça.flac','B');"
             "INSERT INTO \"M3U_Été \"\"live\"\"\"(path,title) VALUES('%s/02 It''s.flac','It''s');",
             root, own, folder_key(own), folder_key(own), root, root, root, own, root, own, root, root, root, root, own);
    exec(sql);
    exec("DELETE FROM COUNT_TABLE; INSERT INTO COUNT_TABLE SELECT COUNT(*) FROM MEDIA_TABLE");
}
static int under(const char *table, const char *column, const char *root) {
    return number("SELECT COUNT(*) FROM \"%s\" WHERE substr(%s, 1, %d) = '%s/'", table, column, (int)strlen(root) + 1, root);
}
static const char *const TABLES[] = {"MEDIA_TABLE", "FAVOURITES", "PLAY_COUNTS", "PLAY_HISTORY", "PLAYBACK_QUEUE", "FOLDER_TABLE",
                                     "CUE_STATE", "ARTIST_LINK", "M3U_Été \"\"live\"\""};
static void empty_dir(void) {
    static const char *const files[] = {"library.db", "audiobooks.db", "podcasts.db", "queue.txt", "replaygain.txt", "favorites.txt",
                                        "ratings.txt", "playlists.txt", "pins.txt"};
    sqlite3_close(db);
    db = NULL;
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++)
        unlink(in(files[i]));
}

static void moved(const char *from, const char *to) {
    char name[200];
    empty_dir();
    library_tables();
    library_rows(from);
    char before[8];
    snprintf(before, sizeof(before), "%d", number("SELECT COUNT(*) FROM MEDIA_TABLE"));
    open_db("library.db");
    sqlite3_close(db);
    db = NULL;
    int rows = card_paths_follow(to, dir);
    open_db("library.db");
    snprintf(name, sizeof(name), "%s to %s: the rows are counted", from, to);
    check(name, rows > 0);
    for (size_t t = 0; t < sizeof(TABLES) / sizeof(TABLES[0]); t++) {
        snprintf(name, sizeof(name), "%s to %s: none of %s is left behind, and all of it is here", from, to, TABLES[t]);
        check(name, under(TABLES[t], "path", from) == 0 && under(TABLES[t], "path", to) > 0);
    }
    check("a cue sheet's audio follows too", under("CUE_STATE", "audio", from) == 0 && under("CUE_STATE", "audio", to) == 1);
    check("the song's name is whole, accents and all",
          number("SELECT COUNT(*) FROM MEDIA_TABLE WHERE path = '%s/Music/Café/01 Ça.flac'", to) == 1);
    check("no song is gained or lost", number("SELECT COUNT(*) FROM MEDIA_TABLE") == 2);
    check("the album with an artist keeps its key", number("SELECT COUNT(*) FROM MEDIA_TABLE WHERE album_key = 'a1234'") == 1);
    char folder[200];
    snprintf(folder, sizeof(folder), "%s/Music/Loose Ünder", to);
    check("the album with none has its folder's key here, as a look here would give it",
          number("SELECT COUNT(*) FROM MEDIA_TABLE WHERE album_key = '%s'", folder_key(folder)) == 1);
    check("and so has the albums' list, still two long",
          number("SELECT COUNT(*) FROM ALBUM_GROUP_TABLE WHERE album_key = '%s'", folder_key(folder)) == 1 &&
              number("SELECT COUNT(*) FROM ALBUM_GROUP_TABLE") == 2);
    sqlite3_close(db);
    db = NULL;
    check("done once: nothing to do at the next start", card_paths_follow(to, dir) == 0);
}

int main(int argc, char **argv) {
    if (argc < 2)
        return 2;
    snprintf(dir, sizeof(dir), "%s", argv[1]);
    mkdir(dir, 0755);

    /* Each way between the players, and from the names HiBy's firmware has for the same place. */
    moved("/mnt/mmc", "/mnt/sd_0");
    moved("/mnt/sd_0", "/mnt/mmc");
    moved("/usr/data/mnt/sd_0", "/mnt/mmc");
    moved("/data/mnt/sd_0", "/mnt/sd_0");

    /* This player's own card is left alone, byte for byte. */
    empty_dir();
    library_tables();
    library_rows("/mnt/sd_0");
    exec("INSERT INTO MEDIA_TABLE VALUES(9,'/mnt/mmcard/x.flac','x','x',0,'a1'); INSERT INTO MEDIA_TABLE VALUES(10,NULL,'y','y',0,NULL);");
    sqlite3_close(db);
    db = NULL;
    put("queue.txt", "version=1\ntrack=/mnt/sd_0/Music/a.flac\n");
    struct stat a, b;
    stat(in("library.db"), &a);
    check("a card of this player's: nothing is done", card_paths_follow("/mnt/sd_0", dir) == 0);
    stat(in("library.db"), &b);
    check("and nothing is written", a.st_mtime == b.st_mtime && a.st_size == b.st_size &&
                                        is("queue.txt", "version=1\ntrack=/mnt/sd_0/Music/a.flac\n"));
    open_db("library.db");
    check("a path that only begins like another's is not one", number("SELECT COUNT(*) FROM MEDIA_TABLE WHERE path = '/mnt/mmcard/x.flac'") == 1);
    empty_dir();
    check("a card with no library: nothing to do, and none is made", card_paths_follow("/mnt/sd_0", dir) == 0 && access(in("library.db"), F_OK));

    /* A card doubled before this (the R1, 2026-12-02): both players' rows for the same songs. */
    empty_dir();
    library_tables();
    library_rows("/mnt/mmc");
    library_rows("/mnt/sd_0");
    exec("UPDATE PLAY_COUNTS SET plays = 4, last_played = 900 WHERE path LIKE '/mnt/mmc/%'");
    exec("INSERT INTO MEDIA_TABLE VALUES(7,'/mnt/mmc/Music/Only there.flac','o','o',0,'a77')");
    sqlite3_close(db);
    db = NULL;
    check("doubled: put right", card_paths_follow("/mnt/sd_0", dir) > 0);
    open_db("library.db");
    check("doubled: each song once, and the one only the other had",
          number("SELECT COUNT(*) FROM MEDIA_TABLE") == 3 && number("SELECT COUNT(DISTINCT path) FROM MEDIA_TABLE") == 3 &&
              under("MEDIA_TABLE", "path", "/mnt/mmc") == 0);
    check("doubled: the count kept beside it is the count", number("SELECT cn FROM COUNT_TABLE") == 3);
    check("doubled: the plays on both are added up, the last of them kept",
          number("SELECT COUNT(*) FROM PLAY_COUNTS") == 1 && number("SELECT plays FROM PLAY_COUNTS") == 7 &&
              number("SELECT last_played FROM PLAY_COUNTS") == 900);
    check("doubled: a favourite once", number("SELECT COUNT(*) FROM FAVOURITES") == 1);
    check("doubled: each folder once", number("SELECT COUNT(*) FROM FOLDER_TABLE") == 2 && under("FOLDER_TABLE", "path", "/mnt/mmc") == 0);
    check("doubled: a song's two artists, not four", number("SELECT COUNT(*) FROM ARTIST_LINK") == 2);
    check("doubled: two albums", number("SELECT COUNT(*) FROM ALBUM_GROUP_TABLE") == 2);
    check("doubled: both plays stay in the history", number("SELECT COUNT(*) FROM PLAY_HISTORY") == 2 && under("PLAY_HISTORY", "path", "/mnt/mmc") == 0);

    /* Books and podcasts: places in them, and the newer of two. */
    empty_dir();
    library_tables();
    open_db("audiobooks.db");
    exec("CREATE TABLE AUDIOBOOK_TABLE(path TEXT PRIMARY KEY, name TEXT COLLATE NOCASE, last_played INT DEFAULT 0, resume_file TEXT, resume_pos REAL);"
         "CREATE TABLE AUDIOBOOK_PARTS(path TEXT PRIMARY KEY, book TEXT, idx INT);"
         "CREATE TABLE AUDIOBOOK_FINISHED(path TEXT PRIMARY KEY, finished_at INT DEFAULT 0);"
         "CREATE TABLE AUDIOBOOK_BOOKMARKS(id INTEGER PRIMARY KEY, book TEXT, file TEXT, pos REAL);"
         "INSERT INTO AUDIOBOOK_TABLE VALUES('/mnt/mmc/Audiobooks/Dune','Dune',50,'/mnt/mmc/Audiobooks/Dune/02.mp3',42);"
         "INSERT INTO AUDIOBOOK_TABLE VALUES('/mnt/sd_0/Audiobooks/Dune','Dune',20,'/mnt/sd_0/Audiobooks/Dune/01.mp3',7);"
         "INSERT INTO AUDIOBOOK_TABLE VALUES('/mnt/mmc/Audiobooks/Emma','Emma',1,'',0);"
         "INSERT INTO AUDIOBOOK_TABLE VALUES('/mnt/sd_0/Audiobooks/Emma','Emma',9,'/mnt/sd_0/Audiobooks/Emma/05.mp3',5);"
         "INSERT INTO AUDIOBOOK_PARTS VALUES('/mnt/mmc/Audiobooks/Dune/02.mp3','/mnt/mmc/Audiobooks/Dune',1);"
         "INSERT INTO AUDIOBOOK_FINISHED VALUES('/mnt/mmc/Audiobooks/Ulysses',3);"
         "INSERT INTO AUDIOBOOK_BOOKMARKS VALUES(1,'/mnt/mmc/Audiobooks/Dune','/mnt/mmc/Audiobooks/Dune/02.mp3',9);");
    open_db("podcasts.db");
    exec("CREATE TABLE EPISODES(path TEXT PRIMARY KEY, show TEXT, left_at INT DEFAULT 0, touched INT DEFAULT 0);"
         "INSERT INTO EPISODES VALUES('/mnt/mmc/Podcasts/S/1.mp3','S',120,8); INSERT INTO EPISODES VALUES('/mnt/sd_0/Podcasts/S/1.mp3','S',3,2);");
    sqlite3_close(db);
    db = NULL;
    check("books and podcasts alone are enough to see", card_paths_follow("/mnt/sd_0", dir) > 0);
    open_db("audiobooks.db");
    check("a book's newer place is kept, at this player's path",
          number("SELECT COUNT(*) FROM AUDIOBOOK_TABLE WHERE path = '/mnt/sd_0/Audiobooks/Dune' AND resume_pos = 42 AND "
                 "resume_file = '/mnt/sd_0/Audiobooks/Dune/02.mp3'") == 1);
    check("and this player's where it is the newer",
          number("SELECT COUNT(*) FROM AUDIOBOOK_TABLE WHERE path = '/mnt/sd_0/Audiobooks/Emma' AND resume_pos = 5") == 1 &&
              number("SELECT COUNT(*) FROM AUDIOBOOK_TABLE") == 2);
    check("its parts, its end and its bookmarks follow",
          number("SELECT COUNT(*) FROM AUDIOBOOK_PARTS WHERE path LIKE '/mnt/sd_0/%%' AND book LIKE '/mnt/sd_0/%%'") == 1 &&
              number("SELECT COUNT(*) FROM AUDIOBOOK_FINISHED WHERE path LIKE '/mnt/sd_0/%%'") == 1 &&
              number("SELECT COUNT(*) FROM AUDIOBOOK_BOOKMARKS WHERE book LIKE '/mnt/sd_0/%%' AND file LIKE '/mnt/sd_0/%%'") == 1);
    open_db("podcasts.db");
    check("an episode once, at its newer place",
          number("SELECT COUNT(*) FROM EPISODES") == 1 && number("SELECT left_at FROM EPISODES WHERE path = '/mnt/sd_0/Podcasts/S/1.mp3'") == 120);

    /* The lists Oasis keeps as text: the path at the start of a field, once a line, nothing else. */
    empty_dir();
    library_tables();
    library_rows("/mnt/mmc");
    sqlite3_close(db);
    db = NULL;
    put("queue.txt", "version=1\ntrack=/mnt/mmc/Music/a b=c.flac\nvalue=Album /mnt/mmcard\nextra=3 /mnt/mmc/x y.flac\npath=/mnt/mmc/p.flac\n");
    put("replaygain.txt", "# Oasis: /mnt/mmc is not a path here\nT\t10\t20\t3\t/mnt/mmc/Music/Ça.flac\nT\t1\t2\t3\t/mnt/sd_0/own.flac");
    put("favorites.txt", "/mnt/mmc/Music/1.flac\n/mnt/sd_0/Music/2.flac\n");
    put("ratings.txt", "5\t/mnt/mmc/Music/1.flac\n");
    put("playlists.txt", "create\tMine\nadd\tMine\t/mnt/mmc/Music/1.flac\nmove\tMine\t/mnt/mmc/Music/1.flac\t2\n");
    put("pins.txt", "pin=album:Café\npin=track:/mnt/mmc/Music/1.flac\npin=book:/mnt/mmc/Audiobooks/Dune\n");
    check("the lists follow with the library", card_paths_follow("/mnt/sd_0", dir) > 0);
    check("the queue", is("queue.txt", "version=1\ntrack=/mnt/sd_0/Music/a b=c.flac\nvalue=Album /mnt/mmcard\nextra=3 /mnt/sd_0/x y.flac\npath=/mnt/sd_0/p.flac\n"));
    check("replay gain, its last line with no end too",
          is("replaygain.txt", "# Oasis: /mnt/mmc is not a path here\nT\t10\t20\t3\t/mnt/sd_0/Music/Ça.flac\nT\t1\t2\t3\t/mnt/sd_0/own.flac"));
    check("favourites", is("favorites.txt", "/mnt/sd_0/Music/1.flac\n/mnt/sd_0/Music/2.flac\n"));
    check("ratings", is("ratings.txt", "5\t/mnt/sd_0/Music/1.flac\n"));
    check("the playlists' edits", is("playlists.txt", "create\tMine\nadd\tMine\t/mnt/sd_0/Music/1.flac\nmove\tMine\t/mnt/sd_0/Music/1.flac\t2\n"));
    check("pins", is("pins.txt", "pin=album:Café\npin=track:/mnt/sd_0/Music/1.flac\npin=book:/mnt/sd_0/Audiobooks/Dune\n"));
    check("no part-written file is left", access(in("queue.txt.part"), F_OK) && access(in("replaygain.txt.part"), F_OK));

    /* A library from before Sonix had some of its tables: what is there follows. */
    empty_dir();
    open_db("library.db");
    exec("CREATE TABLE MEDIA_TABLE(id INT, path TEXT COLLATE NOCASE); INSERT INTO MEDIA_TABLE VALUES(1,'/mnt/mmc/a.flac');");
    sqlite3_close(db);
    db = NULL;
    check("an older library, with fewer tables", card_paths_follow("/mnt/sd_0", dir) == 1);
    open_db("library.db");
    check("its song is here", number("SELECT COUNT(*) FROM MEDIA_TABLE WHERE path = '/mnt/sd_0/a.flac'") == 1);

    /* Not written: the library is opened as it is, and the next start tries again. */
    empty_dir();
    library_tables();
    library_rows("/mnt/mmc");
    exec("BEGIN EXCLUSIVE");
    check("held by something else: said, not half done", card_paths_follow("/mnt/sd_0", dir) == -1);
    exec("ROLLBACK");
    check("and as it was", under("MEDIA_TABLE", "path", "/mnt/mmc") == 2);
    sqlite3_close(db);
    db = NULL;
    put("library.db", "this is not a database, and is longer than the hundred bytes of one's header, so that it is read as one");
    check("a file that is no library: said", card_paths_follow("/mnt/sd_0", dir) <= 0);

    empty_dir();
    printf(failures ? "CARD_PATHS_TEST_FAILED %d\n" : "CARD_PATHS_TEST_OK\n", failures);
    return failures ? 1 : 0;
}
