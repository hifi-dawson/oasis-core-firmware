/* Music from a second card (D411): Sonix's own scan with a second root, its library and its playlists (library.c,
 * playlists.c of the pinned checkout), and the entries of a card that is out set aside and brought back
 * (src/second_card.c), on two made-up cards in a folder of the test's. A "song" is a file whose words are its tags.
 * Built and run by tools/asan-check.sh, where the checkout has LIBRARY_HAS_SECOND_ROOT:
 *   second-card-test DIR */
#define _GNU_SOURCE
#include "second_card.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

#include "src/system/core/config.h"
#include "src/system/core/utils.h"
#include "src/system/db/sqlite3.h"
#include "src/system/decode/apedec.h"
#include "src/system/decode/decode.h"
#include "src/system/decode/mp4.h"
#include "src/system/library/library.h"
#include "src/system/library/metadata.h"
#include "src/system/library/playlists.h"
#include "src/system/playback/playlist.h"

/* What library.c, cue.c and playlists.c ask of the rest of Sonix. */
bool apedec_probe(const char *f, int *r, int *b) { (void)f, (void)r, (void)b; return false; }
void crumb_set(const char *w) { (void)w; }
decode_format_t decode_detect_format(const char *f) { (void)f; return (decode_format_t)0; }
decoder_t *decoder_open_info(const char *f, decode_format_t t) { (void)f, (void)t; return NULL; }
void decoder_close(decoder_t *d) { (void)d; }
int decoder_sample_rate(const decoder_t *d) { (void)d; return 0; }
uint64_t decoder_total_pcm_frames(const decoder_t *d) { (void)d; return 0; }
mp4_file_t *mp4_open(const char *p) { (void)p; return NULL; }
void mp4_close(mp4_file_t *m) { (void)m; }
mp4_codec_t mp4_audio_codec(const mp4_file_t *m) { (void)m; return (mp4_codec_t)0; }
const unsigned char *mp4_audio_config(const mp4_file_t *m, int *n) { (void)m, (void)n; return NULL; }
int mp4_audio_sample_rate(const mp4_file_t *m) { (void)m; return 0; }
bool mp4_file_has_video(const char *p) { (void)p; return false; }
void thread_be_background(const char *n) { (void)n; }
void thread_be_low_priority(const char *n) { (void)n; }
bool file_identity_changed(const char *p, const file_identity_t *w) { (void)p, (void)w; return false; }
void file_identity_read(const char *p, file_identity_t *o) { (void)p; memset(o, 0, sizeof(*o)); }
bool has_extension(const char *n, const char *e) { const char *d = strrchr(n, '.'); return d && !strcasecmp(d, e); }
bool playlist_is_junk_name(const char *n) { return !strncmp(n, "._", 2); }
bool playlist_is_playable_file(const char *n) { return has_extension(n, ".mp3"); }
static int files_read; /* the tags read: what a look costs */
void metadata_read(const char *path, song_metadata_t *m) { /* artist|album|genre|title */
    memset(m, 0, sizeof(*m));
    files_read++;
    char line[400] = "";
    FILE *f = fopen(path, "r");
    if (f) {
        if (!fgets(line, sizeof(line), f))
            line[0] = 0;
        fclose(f);
    }
    char *at = line, *part[4] = {"", "", "", ""};
    for (int i = 0; i < 4 && at; i++)
        part[i] = strsep(&at, "|");
    snprintf(m->artist, sizeof(m->artist), "%s", part[0]);
    snprintf(m->album_artist, sizeof(m->album_artist), "%s", part[0]);
    snprintf(m->album, sizeof(m->album), "%s", part[1]);
    snprintf(m->genre, sizeof(m->genre), "%s", part[2]);
    snprintf(m->title, sizeof(m->title), "%s", part[3]);
    m->has_tags = line[0] != 0;
}

static int failures;
static char dir[300], first[340], second[340], elsewhere[340], db_path[360];
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", name);
    failures += !ok;
}
static void song(const char *root, const char *rel, const char *tags) {
    char path[900];
    snprintf(path, sizeof(path), "%s/%s", root, rel);
    for (char *s = strchr(path + strlen(root) + 1, '/'); s; s = strchr(s + 1, '/')) {
        *s = 0;
        mkdir(path, 0755);
        *s = '/';
    }
    FILE *f = fopen(path, "w");
    if (f) {
        fputs(tags, f);
        fclose(f);
    }
}
static int number(const char *format, ...) {
    char sql[900];
    va_list args;
    va_start(args, format);
    vsnprintf(sql, sizeof(sql), format, args);
    va_end(args);
    sqlite3 *db = NULL;
    sqlite3_stmt *q = NULL;
    int n = -1;
    if (sqlite3_open(db_path, &db) == SQLITE_OK && sqlite3_prepare_v2(db, sql, -1, &q, NULL) == SQLITE_OK) {
        if (sqlite3_step(q) == SQLITE_ROW)
            n = sqlite3_column_int(q, 0);
    } else
        printf("  ?    %s: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_finalize(q);
    sqlite3_close(db);
    return n;
}
static void sql(const char *text) {
    sqlite3 *db = NULL;
    char *err = NULL;
    sqlite3_open(db_path, &db);
    sqlite3_busy_timeout(db, 3000); /* as every connection of Oasis's own: the library may be writing its sort keys (D412) */
    if (!db || sqlite3_exec(db, text, NULL, NULL, &err) != SQLITE_OK)
        printf("  FAIL %s: %s\n", text, err ? err : "?"), failures++;
    sqlite3_free(err);
    sqlite3_close(db);
}
static int listed(library_list_t kind, const char *value) { /* as a page counts it */
    library_index_t *ix = library_index_open(kind, LIBRARY_FILTER_NONE, value, LIBRARY_ORDER_DEFAULT, false);
    int n = library_index_count(ix);
    library_index_close(ix);
    return n;
}
static void scan_wait(void) {
    while (library_scan_running())
        usleep(2000);
}
static int added, removed;
static void told(library_update_event_t event, int a, int r, int u) {
    (void)u;
    if (event == LIBRARY_UPDATE_FINISHED)
        added = a, removed = r;
}
static void full(void) { check("a scan starts", library_scan_start(first)); scan_wait(); }
static void look(void) {
    added = removed = -1;
    files_read = 0;
    check("a look starts", library_detect_changes_now(first));
    scan_wait();
}
/* A start of Oasis with this card in the second slot, "" for none: what session.c does before anything is listed. */
static SecondCard start(const char *card) {
    SecondCard c;
    library_close();
    check("the second card's entries followed", second_card_follow(db_path, second, card, &c));
    library_open(db_path);
    library_set_second_root(card[0] ? second : NULL);
    library_set_away_root(c.used ? second : NULL);
    playlists_set_away_root(c.used ? second : NULL);
    return c;
}
static void card_out(void) { rename(second, elsewhere); mkdir(second, 0755); }
static void card_in(void) { rmdir(second); rename(elsewhere, second); }

int main(int argc, char **argv) {
    if (argc < 2)
        return 2;
    snprintf(dir, sizeof(dir), "%s", argv[1]);
    char path[900];
    snprintf(first, sizeof(first), "%s/sd_0", dir);
    snprintf(second, sizeof(second), "%s/sd_1", dir);
    snprintf(elsewhere, sizeof(elsewhere), "%s/out", dir);
    snprintf(db_path, sizeof(db_path), "%s/library.db", dir);
    mkdir(first, 0755);
    mkdir(second, 0755);
    snprintf(path, sizeof(path), "%s/config.ini", dir);
    config_init(path);
    library_set_update_listener(told);
    song(first, "Music/A/1.mp3", "Ann|Alpha|Rock|One");
    song(first, "Music/A/2.mp3", "Ann|Alpha|Rock|Two");
    song(first, "Other/x.mp3", "Xen|Extra|Noise|Outside the chosen folder");
    song(second, "Anywhere/B/1.mp3", "Ann|Beta|Jazz|Three");
    song(second, "Anywhere/B/2.mp3", "Bob|Beta|Jazz|Four");
    song(second, "loose.mp3", "Bob||Rock|Five");
    song(second, "Audiobooks/b.mp3", "Reader|Book|Speech|Not music");
    song(second, "Podcasts/p.mp3", "Host|Show|Speech|Not music");
    const char *chosen[] = {"Music"};
    library_scan_folders_set(chosen, 1);
    playlists_init(first);

    /* No second card, ever: nothing of it in the library. */
    SecondCard c = start("");
    check("never a second card: not used", !c.used && !c.came);
    full();
    check("one card scanned", library_track_count() == 2);
    library_close();
    check("and nothing made for another", number("SELECT COUNT(*) FROM sqlite_master WHERE name LIKE 'SECOND%%' OR name LIKE 'AWAY%%'") == 0);

    /* One put in. */
    c = start("X");
    check("a new card came", c.used && c.came && !c.known);
    look();
    check("a look finds its songs: whole but for books and podcasts, the first by its folders", added == 3 && library_track_count() == 5);
    look();
    check("another finds nothing and reads nothing", !added && !removed && !files_read);
    full();
    check("a scan reads both", library_track_count() == 5);
    check("one list of albums, artists and genres", listed(LIBRARY_LIST_ALBUMS, NULL) >= 2 && listed(LIBRARY_LIST_ARTISTS, NULL) == 2 && listed(LIBRARY_LIST_GENRES, NULL) == 2);
    int albums = listed(LIBRARY_LIST_ALBUMS, NULL);
    char a1[700], b1[700], b2[700];
    snprintf(a1, sizeof(a1), "%s/Music/A/1.mp3", first);
    snprintf(b1, sizeof(b1), "%s/Anywhere/B/1.mp3", second);
    snprintf(b2, sizeof(b2), "%s/Anywhere/B/2.mp3", second);
    library_fav_toggle(a1, "One", "Ann");
    library_fav_toggle(b1, "Three", "Ann");
    library_note_play(b1);
    check("a playlist of both", playlists_create("Mixed"));
    library_playlist_row_t row = {.present = true};
    const char *rows[] = {a1, b1, b2};
    for (int i = 0; i < 3; i++) {
        snprintf(row.path, sizeof(row.path), "%s", rows[i]);
        library_playlist_append("Mixed", &row);
    }
    check("three in it, two favourites", listed(LIBRARY_LIST_PLAYLIST, "Mixed") == 3 && listed(LIBRARY_LIST_FAVOURITES, NULL) == 2);

    /* The same start again with it still in. */
    c = start("X");
    check("still in: nothing moved", c.used && !c.came && !c.set_aside && library_track_count() == 5);

    /* Out. */
    card_out();
    c = start("");
    check("out: its songs set aside", c.used && !c.came && c.set_aside == 3 && library_track_count() == 2);
    check("no album, artist or genre of its own left", listed(LIBRARY_LIST_ALBUMS, NULL) == 1 && listed(LIBRARY_LIST_ARTISTS, NULL) == 1 && listed(LIBRARY_LIST_GENRES, NULL) == 1);
    check("the playlist and favourites show the first card's", listed(LIBRARY_LIST_PLAYLIST, "Mixed") == 1 && listed(LIBRARY_LIST_FAVOURITES, NULL) == 1);
    check("most played leaves it out", listed(LIBRARY_LIST_MOST_PLAYED, NULL) == 0);
    look();
    check("a look with it out takes nothing away", !added && !removed);
    full();
    check("nor does a scan", library_track_count() == 2 && number("SELECT COUNT(*) FROM AWAY_MEDIA_TABLE") == 3);
    /* A playlist file edited on a computer meanwhile. */
    snprintf(path, sizeof(path), "%s/Edited.m3u", first);
    FILE *f = fopen(path, "w");
    fprintf(f, "#EXTM3U\n%s\n%s\n/nowhere/gone.mp3\n", b2, a1);
    fclose(f);
    playlists_import_result_t got;
    check("a playlist read in keeps its song, and drops one that is nowhere", playlists_import(path, true, &got) && got.found == 2);
    check("and shows what is here", listed(LIBRARY_LIST_PLAYLIST, "Edited") == 1);

    /* Another card in its place, with a song at the same path. */
    song(second, "Anywhere/B/1.mp3", "Cyd|Gamma|Folk|Six");
    c = start("Y");
    check("another card: not known", c.came && !c.known && library_track_count() == 2);
    look();
    check("its own song only", added == 1 && library_track_count() == 3 && number("SELECT COUNT(*) FROM MEDIA_TABLE WHERE album='Beta'") == 0);
    library_close();
    snprintf(path, sizeof(path), "rm -rf '%s'", second);
    if (system(path))
        return 2;
    mkdir(second, 0755);

    /* The first one back, swapped while the player was off. */
    card_in();
    c = start("X");
    check("back: its songs at once, the other's set aside", c.came && c.known && c.back == 3 && c.set_aside == 1 && library_track_count() == 5);
    check("its albums, artists and genres", listed(LIBRARY_LIST_ALBUMS, NULL) == albums && listed(LIBRARY_LIST_ARTISTS, NULL) == 2 && listed(LIBRARY_LIST_GENRES, NULL) == 2);
    check("its playlists' songs, favourite and plays", listed(LIBRARY_LIST_PLAYLIST, "Mixed") == 3 && listed(LIBRARY_LIST_PLAYLIST, "Edited") == 2 && listed(LIBRARY_LIST_FAVOURITES, NULL) == 2 && listed(LIBRARY_LIST_MOST_PLAYED, NULL) == 1);
    look();
    check("and nothing read again", !added && !removed && !files_read);

    /* Changes on each card. */
    song(second, "Anywhere/C/1.mp3", "Dee|Delta|Rock|Seven");
    song(first, "Music/D/1.mp3", "Eve|Epsilon|Rock|Eight");
    unlink(b2);
    look();
    check("a look finds what changed on both", added == 2 && removed == 1 && library_track_count() == 6);
    const char *again[] = {second};
    look();
    files_read = 0;
    check("a folder of the second read again", library_rescan_folders(first, again, 1));
    scan_wait();
    check("and only it", files_read == 3 && library_track_count() == 6);

    /* Each card's entries stay when that card reads as empty, whatever the other holds. */
    card_out();
    look();
    check("the second, pulled in the middle: its songs stay", !removed && library_track_count() == 6);
    card_in();
    char hidden[700];
    snprintf(hidden, sizeof(hidden), "%s/hidden", dir);
    rename(first, hidden);
    mkdir(first, 0755);
    look();
    check("the first the same", !removed && library_track_count() == 6);
    rmdir(first);
    rename(hidden, first);
    char away[700];
    snprintf(away, sizeof(away), "%s-gone", second);
    rename(second, away);
    look();
    check("no second folder at all: nothing taken out", !removed && library_track_count() == 6);
    rename(away, second);

#ifdef LIBRARY_HAS_NUMBER_ORDER
    /* Which rule the sort keys are by (D412) goes out with the card and comes back with it: nothing to write again. Not
     * so with songs set aside by a build from before, which says nothing of theirs. */
    library_close();
    SecondCard k;
    check("the keys marked with both in", number("SELECT keys FROM COUNT_TABLE") == 1);
    check("out: still marked", second_card_follow(db_path, second, "", &k) && k.set_aside == 3 && number("SELECT keys FROM COUNT_TABLE") == 1);
    check("back: still marked", second_card_follow(db_path, second, "X", &k) && k.back == 3 && number("SELECT keys FROM COUNT_TABLE") == 1 &&
                                    number("SELECT cn FROM COUNT_TABLE") == 6);
    second_card_follow(db_path, second, "", &k);
    sql("UPDATE SECOND_CARDS SET keys = NULL");
    check("back from before: to be looked at", second_card_follow(db_path, second, "X", &k) && k.back == 3 &&
                                                   number("SELECT COUNT(*) FROM COUNT_TABLE WHERE keys IS NULL") == 1);
    start("X");
    for (int i = 0; i < 1000 && number("SELECT COUNT(*) FROM COUNT_TABLE WHERE keys = 1") != 1; i++)
        usleep(5000);
    check("and marked again", number("SELECT keys FROM COUNT_TABLE") == 1);
#endif

    /* Filed another way while it was out. */
    card_out();
    start("");
    sql("INSERT OR REPLACE INTO ORGANIZE_STATE(id, rules) VALUES(0, 'others')");
    card_in();
    c = start("X");
    check("back under other rules: to be filed again", c.back == 3 && number("SELECT rules = 'second card' FROM ORGANIZE_STATE") == 1);
    sql("DELETE FROM ORGANIZE_STATE");

    /* A column added by a later Sonix while it was out. */
    card_out();
    start("");
    library_close();
    sql("ALTER TABLE MEDIA_TABLE ADD COLUMN later INT");
    card_in();
    c = start("X");
    check("a column added meanwhile", c.back == 3 && library_track_count() == 6);

    /* The library held by something else: left as it was. */
    library_close();
    sqlite3 *held = NULL;
    sqlite3_open(db_path, &held);
    sqlite3_exec(held, "BEGIN IMMEDIATE", NULL, NULL, NULL);
    SecondCard r;
    check("held elsewhere: refused", !second_card_follow(db_path, second, "", &r));
    sqlite3_exec(held, "ROLLBACK", NULL, NULL, NULL);
    sqlite3_close(held);
    check("and as it was", number("SELECT COUNT(*) FROM MEDIA_TABLE") == 6 && number("SELECT card = 'X' FROM SECOND_CARD") == 1);

    /* More cards than are kept: the one away the longest goes. */
    for (int i = 0; i < 12; i++) {
        char name[8];
        snprintf(name, sizeof(name), "n%d", i);
        second_card_follow(db_path, second, name, &r);
    }
    check("eight cards kept", number("SELECT COUNT(*) FROM SECOND_CARDS") == 8 && number("SELECT COUNT(*) FROM AWAY_MEDIA_TABLE WHERE card='X'") == 0);
    check("none once the library is cleared", second_card_forget(db_path) && number("SELECT COUNT(*) FROM SECOND_CARDS") == 0);

    /* A card put in before there is any library. */
    snprintf(db_path, sizeof(db_path), "%s/new.db", dir);
    c = start("X");
    full();
    check("a first library with both cards in", library_track_count() == 6);
    c = start("");
    check("and its songs known for the card's", c.set_aside == 3 && library_track_count() == 3);
    library_close();
    printf("second-card-test: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
    return failures != 0;
}
