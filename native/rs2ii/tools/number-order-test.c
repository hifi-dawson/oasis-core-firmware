/* Host test of names ordered with their numbers as numbers (D412), on Sonix's own library.c and the SQLite its checkout
 * carries; tools/asan-check.sh builds it where the checkout has LIBRARY_HAS_NUMBER_ORDER.
 *   ./number-order-test <empty folder>            the order, the stored key against it, and a library's keys written again
 *   ./number-order-test time <empty folder> <tracks> <percent with a number>   how long writing them again takes */
#define _GNU_SOURCE
#include "name_order.h"

#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "src/system/core/config.h"
#include "src/system/db/sqlite3.h"
#include "src/system/decode/apedec.h"
#include "src/system/decode/mp4.h"
#include "src/system/library/cue.h"
#include "src/system/library/library.h"
#include "src/system/library/metadata.h"

static int failures;
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", name);
    fflush(stdout);
    if (!ok)
        failures++;
}

/* ---- what library.c asks of the rest of Sonix: no settings, no sheets, and a file's tags are its folder and name ---- */
const char *config_get(const char *s, const char *k, const char *fallback) { (void)s, (void)k; return fallback; }
long config_get_int(const char *s, const char *k, long fallback) { (void)s, (void)k; return fallback; }
bool config_get_bool(const char *s, const char *k, bool fallback) { (void)s, (void)k; return fallback; }
void config_set(const char *s, const char *k, const char *v) { (void)s, (void)k, (void)v; }
void config_set_int(const char *s, const char *k, long v) { (void)s, (void)k, (void)v; }
void config_set_bool(const char *s, const char *k, bool v) { (void)s, (void)k, (void)v; }
bool config_save(void) { return true; }
const char *config_path(void) { return ""; }
bool cue_parse(const char *p, cue_sheet_t *o) { (void)p, (void)o; return false; }
bool cue_is_sheet(const char *p) { (void)p; return false; }
bool cue_wav_has_markers(const char *p) { (void)p; return false; }
void cue_virtual_path(const char *p, int n, char *out, size_t size) { snprintf(out, size, "%s?track=%d", p, n); }
bool apedec_probe(const char *p, int *rate, int *bits) { (void)p, (void)rate, (void)bits; return false; }
mp4_file_t *mp4_open(const char *p) { (void)p; return NULL; }
void mp4_close(mp4_file_t *m) { (void)m; }
mp4_codec_t mp4_audio_codec(const mp4_file_t *m) { (void)m; return (mp4_codec_t)0; }
bool mp4_file_has_video(const char *p) { (void)p; return false; }
const unsigned char *mp4_audio_config(const mp4_file_t *m, int *len) { (void)m, (void)len; return NULL; }
int mp4_audio_sample_rate(const mp4_file_t *m) { (void)m; return 0; }
bool playlist_is_junk_name(const char *name) { (void)name; return false; }
static volatile int read_wait_us; /* a slow card: a scan goes on a while */
void metadata_read(const char *path, song_metadata_t *out) {
    memset(out, 0, sizeof(*out));
    const char *name = strrchr(path, '/') + 1, *folder = name - 1;
    while (folder > path && folder[-1] != '/')
        folder--;
    snprintf(out->title, sizeof(out->title), "%.*s", (int)(strrchr(name, '.') - name), name);
    snprintf(out->album, sizeof(out->album), "%.*s", (int)(name - 1 - folder), folder);
    snprintf(out->artist, sizeof(out->artist), "Artist %d", (int)strlen(name) % 12);
    snprintf(out->genre, sizeof(out->genre), "Genre");
    out->has_tags = true;
    if (read_wait_us)
        usleep((useconds_t)read_wait_us);
}

/* ---- the order itself ---- */

static int sign(int x) { return x < 0 ? -1 : x > 0; }
static int collate(const char *a, const char *b) {
    return sign(library_collate_listorder(NULL, (int)strlen(a), a, (int)strlen(b), b));
}
static int keys(const char *a, const char *b) {
    char x[LIBRARY_SORT_KEY_MAX], y[LIBRARY_SORT_KEY_MAX];
    library_sort_key(a, x, sizeof(x));
    library_sort_key(b, y, sizeof(y));
    return sign(strcmp(x, y));
}
static void examples(void) {
    static const struct {
        const char *a, *b;
        int library, file; /* a against b: the library's lists, and names as Files has them */
    } ROWS[] = {
        {"Now 9", "Now 10", -1, -1},
        {"Now That's What I Call Music! 2", "Now That's What I Call Music! 100", -1, -1},
        {"Vol. 2 Side B", "Vol. 2 Side A", 1, 1},
        {"Vol. 2", "Vol. 2 Live", -1, -1},
        {"Symphony No. 5 in C", "Symphony No. 40 in G", -1, -1},
        {"1.5", "1.10", -1, -1},
        {"2 Tone", "10cc", -1, -1},
        {"99 Luftballons", "1999", -1, -1},
        {"Track 01", "Track 1", 0, -1}, /* the same number: equal in the library, the zero first by its byte in Files */
        {"Track 01b", "Track 1a", 1, 1},
        {"0", "00", 0, -1},
        {"0", "1", -1, -1},
        {"a0b", "a0c", -1, -1},
        {"a1", "a", 1, 1},
        {"a1", "ab", -1, -1}, /* a digit before a letter, as before */
        {"a1", "a ", 1, 1},   /* and after a space */
        {"a1", "a:", -1, -1},
        {"a9", "a/", 1, 1},
        {"123456789", "1234567890", -1, -1}, /* nine digits and ten: where the count takes a second byte */
        {"99999999", "100000000", -1, -1},
        {"99999999999999999999999999", "100000000000000000000000000", -1, -1},
        {"20261218123456789012", "20261218123456789013", -1, -1}, /* past any integer */
        {"The 10 Best", "9 Lives", 1, 1},
        {"the beatles", "Beatles", 0, 1}, /* only the library passes over an article */
        {"\xC3\x89t\xC3\xA9 2", "Ete 10", -1, 1}, /* and over an accent */
        {"\xE6\x96\xB0 2", "\xE6\x96\xB0 10", -1, -1},
    };
    for (size_t i = 0; i < sizeof(ROWS) / sizeof(ROWS[0]); i++) {
        char said[200];
        snprintf(said, sizeof(said), "\"%s\" against \"%s\"", ROWS[i].a, ROWS[i].b);
        check(said, collate(ROWS[i].a, ROWS[i].b) == ROWS[i].library && collate(ROWS[i].b, ROWS[i].a) == -ROWS[i].library &&
                        keys(ROWS[i].a, ROWS[i].b) == ROWS[i].library && sign(name_order(ROWS[i].a, ROWS[i].b)) == ROWS[i].file &&
                        sign(name_order(ROWS[i].b, ROWS[i].a)) == -ROWS[i].file);
    }
}
static unsigned rng = 1218;
static unsigned pick(unsigned n) {
    rng = rng * 1103515245u + 12345u;
    return (rng >> 16) % n;
}
#define NAMES 4000
static char names[NAMES][96];
static void a_name(char *out, size_t size) {
    static const char *const PIECES[] = {"0",  "1",  "2",  "9",  "10", "00", "09", "123456789", "a",    "B",     "The ", " ",  "/",  ":",
                                         "\'", "\xC3\xA9", "\xC3\x9F", "\xC3\x97", "\xD0\x96", "\xE6\x96\xB0", "\xF0\x9F\x8E\xB5", "\xC3", "\x80",
                                         "\xEF\xBC\x91" /* a full-width 1, not a digit here */, "z", "-", "~", "\x01"};
    out[0] = 0;
    for (unsigned n = pick(9); n; n--)
        strncat(out, PIECES[pick(sizeof(PIECES) / sizeof(PIECES[0]))], size - strlen(out) - 1);
}
static void agree(void) {
    static char key[NAMES][LIBRARY_SORT_KEY_MAX];
    for (int i = 0; i < NAMES; i++) {
        a_name(names[i], sizeof(names[i]));
        library_sort_key(names[i], key[i], sizeof(key[i]));
    }
    long wrong = 0, files = 0, pairs = 0;
    for (int i = 0; i < NAMES; i++)
        for (int j = i; j < NAMES; j++, pairs++) {
            int c = collate(names[i], names[j]);
            if (c != sign(strcmp(key[i], key[j])) || c != -collate(names[j], names[i])) {
                if (!wrong++)
                    printf("  \"%s\" \"%s\": the order says %d, the keys %d\n", names[i], names[j], c, sign(strcmp(key[i], key[j])));
            }
            if (sign(library_name_order(names[i], names[j])) != sign(name_order(names[i], names[j])))
                files++;
        }
    char said[120];
    snprintf(said, sizeof(said), "the keys and the order agree over %ld pairs of names", pairs);
    check(said, !wrong);
    check("Sonix's order of file names is Oasis's, over the same pairs", !files);
    int letters = 0;
    for (int i = 0; i < NAMES; i++)
        letters += library_index_letter(names[i]) != library_index_letter_of_key(key[i]);
    check("the strip's letter from a key is the name's", !letters);
    /* Longer than a key has room for: no byte past the room, and nothing out of order for it. */
    static char longest[4][1200];
    for (int k = 0; k < 4; k++) {
        memset(longest[k], '7', 1100);
        longest[k][k == 3 ? 1101 : 1100] = 0;
    }
    longest[1][1099] = '8';
    memset(longest[2], 'x', 400);
    longest[3][1100] = '7';
    int held = 1;
    for (size_t size = 2; size <= LIBRARY_SORT_KEY_MAX; size++)
        for (int k = 0; k < 4; k++) {
            char *room = malloc(size); /* the sanitizer watches its end */
            library_sort_key(longest[k], room, size);
            held &= strlen(room) < size;
            free(room);
        }
    check("a name longer than its key's room is cut to it", held && keys(longest[0], longest[1]) <= 0 &&
                                                                collate(longest[0], longest[1]) < 0 && keys(longest[0], longest[3]) < 0);
}

/* ---- a library's keys written again ---- */

static sqlite3 *side; /* a connection of the test's own */
static void sql(const char *text) {
    char *error = NULL;
    if (sqlite3_exec(side, text, NULL, NULL, &error) != SQLITE_OK) {
        printf("  FAIL %s: %s\n", text, error);
        failures++;
        sqlite3_free(error);
    }
}
static int number(const char *text) {
    sqlite3_stmt *q = NULL;
    int n = -1;
    if (sqlite3_prepare_v2(side, text, -1, &q, NULL) == SQLITE_OK && sqlite3_step(q) == SQLITE_ROW)
        n = sqlite3_column_int(q, 0);
    sqlite3_finalize(q);
    return n;
}
static void key_now(sqlite3_context *c, int n, sqlite3_value **v) {
    (void)n;
    char key[LIBRARY_SORT_KEY_MAX];
    library_sort_key((const char *)sqlite3_value_text(v[0]), key, sizeof(key));
    sqlite3_result_text(c, key, -1, SQLITE_TRANSIENT);
}
/* The key as Sonix made it before, for the ASCII names here: the group, then the name in small letters. */
static void key_before(sqlite3_context *c, int n, sqlite3_value **v) {
    (void)n;
    const char *s = (const char *)sqlite3_value_text(v[0]);
    char key[300];
    s += !strncasecmp(s, "the ", 4) ? 4 : 0;
    snprintf(key, sizeof(key), "%c%s", name_order_digit(*s) ? '2' : '3', s);
    for (char *p = key + 1; *p; p++)
        *p = *p >= 'A' && *p <= 'Z' ? (char)(*p + 32) : *p;
    sqlite3_result_text(c, key, -1, SQLITE_TRANSIENT);
}
static const char *const TABLES[][2] = {{"MEDIA_TABLE", "name"},           {"ALBUM_TABLE", "album"},
                                        {"ARTIST_TABLE", "artist"},        {"ALBUM_ARTIST_TABLE", "album_artist"},
                                        {"GENRE_TABLE", "genre"},          {"ALBUM_GROUP_TABLE", "album"}};
static void side_open(const char *db) {
    sqlite3_open(db, &side);
    sqlite3_busy_timeout(side, 20000);
    sqlite3_create_function(side, "key_now", 1, SQLITE_UTF8, NULL, key_now, NULL, NULL);
    sqlite3_create_function(side, "key_before", 1, SQLITE_UTF8, NULL, key_before, NULL, NULL);
}
static int wrong_keys(void) {
    int n = 0;
    for (size_t i = 0; i < sizeof(TABLES) / sizeof(TABLES[0]); i++) {
        char text[200];
        snprintf(text, sizeof(text), "SELECT COUNT(*) FROM %s WHERE sortkey IS NOT key_now(%s)", TABLES[i][0], TABLES[i][1]);
        n += number(text);
    }
    return n;
}
/* As a build from before has it: every key by the old rule, and the count written without the mark. */
static void keys_before(void) {
    sql("BEGIN");
    for (size_t i = 0; i < sizeof(TABLES) / sizeof(TABLES[0]); i++) {
        char text[200];
        snprintf(text, sizeof(text), "UPDATE %s SET sortkey=key_before(%s)", TABLES[i][0], TABLES[i][1]);
        sql(text);
    }
    sql("DELETE FROM COUNT_TABLE");
    sql("INSERT INTO COUNT_TABLE(cn) SELECT COUNT(*) FROM MEDIA_TABLE");
    sql("COMMIT");
}
static bool row_name(const char *name, const char *path, const char *artist, void *user) {
    (void)path, (void)artist;
    char (*said)[64] = user;
    for (int i = 0; i < 64; i++)
        if (!said[i][0]) {
            snprintf(said[i], sizeof(said[0]), "%s", name);
            return true;
        }
    return false;
}
static bool in_order(library_list_t kind) {
    char said[64][64] = {{0}};
    library_index_t *ix = library_index_open(kind, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    int n = ix ? library_index_window(ix, 0, 64, row_name, said) : 0;
    bool ok = n > 1;
    for (int i = 1; i < n; i++)
        if (collate(said[i - 1], said[i]) > 0) {
            printf("  \"%s\" comes before \"%s\"\n", said[i - 1], said[i]);
            ok = false;
        }
    if (ix)
        library_index_close(ix);
    return ok;
}
static bool marked(void) { return number("SELECT COUNT(*) FROM COUNT_TABLE WHERE keys=1") == 1; }
static bool wait_for(bool (*what)(void), int seconds) {
    for (int i = 0; i < seconds * 100; i++, usleep(10000))
        if (what())
            return true;
    return false;
}
static bool scan_over(void) { return !library_scan_running(); }
static void a_file(const char *card, const char *folder, const char *name) {
    char path[700];
    snprintf(path, sizeof(path), "%s/%s", card, folder);
    mkdir(path, 0777);
    snprintf(path, sizeof(path), "%s/%s/%s.flac", card, folder, name);
    FILE *f = fopen(path, "w");
    if (f) {
        fputs("x", f);
        fclose(f);
    }
}
static void library(const char *home) {
    char card[500], db[500];
    snprintf(card, sizeof(card), "%s/card", home);
    snprintf(db, sizeof(db), "%s/library.db", home);
    mkdir(card, 0777);
    for (int i = 1; i <= 12; i++) {
        char folder[40], name[40];
        snprintf(folder, sizeof(folder), "Now %d", i);
        for (int t = 1; t <= 3; t++) {
            snprintf(name, sizeof(name), "Song %d", (i - 1) * 3 + t);
            a_file(card, folder, name);
        }
    }
    check("a library opens", library_open(db));
    side_open(db);
    check("with no tracks nothing is marked yet", !marked());
    library_scan_start(card);
    check("a scan ends", wait_for(scan_over, 60));
    check("a scan's keys are by the rule, and the file says so", library_track_count() == 36 && !wrong_keys() && marked());
    check("tracks and albums come in that order", in_order(LIBRARY_LIST_TRACKS) && in_order(LIBRARY_LIST_ALBUMS));
    library_close();

    keys_before();
    check("a library from before: its keys are by the old rule", wrong_keys() > 36 && !marked());
    library_open(db);
    check("in order from the start, while they are written", in_order(LIBRARY_LIST_TRACKS) && in_order(LIBRARY_LIST_ALBUMS));
    check("written again, and marked", wait_for(marked, 30) && !wrong_keys());
    check("the indexes over them built again, and none left over",
          number("SELECT COUNT(*) FROM sqlite_master WHERE name IN ('media_sort_idx','media_genre_sort_idx','album_group_sort_idx')") == 3 &&
              number("SELECT COUNT(*) FROM sqlite_master WHERE name='media_genre_idx'") == 0);
    check("in order by them", in_order(LIBRARY_LIST_TRACKS) && in_order(LIBRARY_LIST_ALBUMS) && in_order(LIBRARY_LIST_ARTISTS));
    library_close();

    /* A key put wrong by hand, the file still marked, says whether a start looks at them again. */
    sql("UPDATE MEDIA_TABLE SET sortkey='left' WHERE name='Song 7'");
    library_open(db);
    usleep(300000);
    library_close();
    check("the next start leaves the keys alone", number("SELECT COUNT(*) FROM MEDIA_TABLE WHERE sortkey='left'") == 1 && marked());

    /* The card in a player with a build from before: it adds a track by the old rule, and writes the count again. */
    sql("INSERT INTO MEDIA_TABLE(id,path,name,album,cue_id,sortkey) VALUES(99,'/x/Song 100.flac','Song 100','Now 100',0,key_before('Song 100'))");
    sql("DELETE FROM COUNT_TABLE");
    sql("INSERT INTO COUNT_TABLE(cn) VALUES(37)");
    library_open(db);
    check("an older build's track is put right at the next start", wait_for(marked, 30) && !wrong_keys());
    library_close();

    /* The look for changes at a start, at the same moment: the keys wait for it and are written all the same. */
    keys_before();
    a_file(card, "Now 100", "Song 200");
    read_wait_us = 400000;
    library_open(db);
    library_detect_changes_now(card);
    check("with a look for changes at the same start", wait_for(scan_over, 60) && wait_for(marked, 30) && !wrong_keys());
    read_wait_us = 0;
    check("and its track is in its place", in_order(LIBRARY_LIST_TRACKS) && number("SELECT COUNT(*) FROM MEDIA_TABLE WHERE name='Song 200'") == 1);
    library_close();

    /* Closed at once, as a card taken out: nothing half done is called done. */
    keys_before();
    library_open(db);
    library_close();
    check("closed part way, it is marked only if every key is right", !marked() || !wrong_keys());
    library_open(db);
    check("and finished at the next start", wait_for(marked, 30) && !wrong_keys());

    /* A write that fails, as on a full card: not called done, and the order still right on the screen. */
    library_close();
    keys_before();
    sql("CREATE TRIGGER full BEFORE UPDATE ON MEDIA_TABLE BEGIN SELECT RAISE(ABORT,'full'); END");
    library_open(db);
    usleep(500000);
    check("keys that cannot be written are not marked", !marked() && in_order(LIBRARY_LIST_TRACKS));
    library_close();
    sql("DROP TRIGGER full");
    library_open(db);
    check("and are written once they can be", wait_for(marked, 30) && !wrong_keys());

    check("cleared, it opens again as empty", library_clear());
    library_close();
    library_open(db);
    library_close();
    sqlite3_close(side);
}

/* ---- how long ---- */

static double now_s(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
static long long io(const char *what) {
    FILE *f = fopen("/proc/self/io", "r");
    char line[80];
    long long v = 0;
    while (f && fgets(line, sizeof(line), f))
        if (!strncmp(line, what, strlen(what)))
            v = atoll(line + strlen(what) + 2);
    if (f)
        fclose(f);
    return v;
}
static void timed(const char *home, int tracks, int percent) {
    char db[500];
    snprintf(db, sizeof(db), "%s/library.db", home);
    library_open(db);
    library_close();
    side_open(db);
    static const char *const WORDS[] = {"Glass", "River", "North", "Quiet", "Lantern", "Velvet", "Ember", "Harbor", "Paper", "Signal",
                                        "Hollow", "Echo", "Amber", "Violet", "Static", "Winter", "Copper", "Meadow", "Silver", "Orbit"};
    sql("BEGIN");
    sqlite3_stmt *t = NULL, *l = NULL;
    sqlite3_prepare_v2(side, "INSERT INTO MEDIA_TABLE(id,path,name,album,artist,genre,year,album_artist,album_key,cue_id,ctime,mtime,size) "
                             "VALUES(?1,?2,?3,?4,?5,?6,?7,?5,?5,0,?1,?1,30000000)", -1, &t, NULL);
    sqlite3_prepare_v2(side, "INSERT OR IGNORE INTO ALBUM_GROUP_TABLE(album,album_key) VALUES(?1,?2)", -1, &l, NULL);
    for (int i = 0; i < tracks; i++) {
        char name[160], album[100], artist[60], path[400], genre[20];
        int n = snprintf(name, sizeof(name), "%s %s %s", WORDS[pick(20)], WORDS[pick(20)], WORDS[pick(20)]);
        if ((int)pick(100) < percent)
            snprintf(name + n, sizeof(name) - (size_t)n, " No. %u", pick(120) + 1);
        snprintf(artist, sizeof(artist), "%s %s", WORDS[i / 260 % 20], WORDS[i / 5200 % 20]);
        snprintf(album, sizeof(album), "%s %s %d", WORDS[i / 13 % 20], WORDS[i / 260 % 20], i / 13);
        snprintf(genre, sizeof(genre), "%s", WORDS[i / 13 % 12]);
        snprintf(path, sizeof(path), "/mnt/sd_0/Music/%s/%s/%02d - %s.flac", artist, album, i % 13 + 1, name);
        sqlite3_bind_int(t, 1, i + 1);
        sqlite3_bind_text(t, 2, path, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(t, 3, name, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(t, 4, album, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(t, 5, artist, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(t, 6, genre, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(t, 7, 1960 + i / 13 % 60);
        sqlite3_step(t);
        sqlite3_reset(t);
        sqlite3_bind_text(l, 1, album, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(l, 2, artist, -1, SQLITE_TRANSIENT);
        sqlite3_step(l);
        sqlite3_reset(l);
    }
    sqlite3_finalize(t);
    sqlite3_finalize(l);
    sql("INSERT OR IGNORE INTO ALBUM_TABLE(id,album) SELECT DISTINCT 0,album FROM MEDIA_TABLE");
    sql("INSERT OR IGNORE INTO ARTIST_TABLE(id,artist) SELECT DISTINCT 0,artist FROM MEDIA_TABLE");
    sql("INSERT OR IGNORE INTO ALBUM_ARTIST_TABLE(id,album_artist) SELECT DISTINCT 0,artist FROM MEDIA_TABLE");
    sql("INSERT OR IGNORE INTO GENRE_TABLE(id,genre) SELECT DISTINCT 0,genre FROM MEDIA_TABLE");
    sql("COMMIT");
    keys_before();
    sql("UPDATE COUNT_TABLE SET keys=1"); /* opened once for its indexes, as a player that has run has them */
    library_open(db);
    library_close();
    sql("UPDATE COUNT_TABLE SET keys=NULL");
    sql("VACUUM");
    struct stat st;
    stat(db, &st);
    long long r0 = io("rchar"), w0 = io("wchar");
    double t0 = now_s(), slowest = 0;
    library_open(db);
    char want[80];
    snprintf(want, sizeof(want), "SELECT 1");
    /* What a list costs meanwhile, as the screen would ask for one. */
    double a0 = now_s();
    library_index_t *ix = library_index_open(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    double first = now_s() - a0;
    if (ix)
        library_index_close(ix);
    while (!marked()) { /* and how long the lock is held from a short read */
        a0 = now_s();
        library_track_count();
        double took = now_s() - a0;
        slowest = took > slowest ? took : slowest;
        usleep(2000);
    }
    double spent = now_s() - t0;
    long long r1 = io("rchar"), w1 = io("wchar");
    a0 = now_s();
    ix = library_index_open(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    double after = now_s() - a0;
    if (ix)
        library_index_close(ix);
    printf("OASIS_NUMBER_ORDER_TIME tracks=%d with_number=%d%% db_kb=%lld ms=%.0f lock_ms=%.0f read_kb=%lld written_kb=%lld "
           "list_meanwhile_ms=%.0f list_after_ms=%.0f wrong=%d\n",
           tracks, percent, (long long)st.st_size / 1024, spent * 1000, slowest * 1000, (r1 - r0) / 1024, (w1 - w0) / 1024, first * 1000,
           after * 1000, wrong_keys());
    library_close();
    sqlite3_close(side);
}

int main(int argc, char **argv) {
    if (argc == 5 && !strcmp(argv[1], "time")) {
        timed(argv[2], atoi(argv[3]), atoi(argv[4]));
        return 0;
    }
    if (argc != 2)
        return 64;
    examples();
    agree();
    library(argv[1]);
    printf("%s\n", failures ? "OASIS_NUMBER_ORDER_TEST_FAILED" : "OASIS_NUMBER_ORDER_TEST_OK");
    return failures != 0;
}
