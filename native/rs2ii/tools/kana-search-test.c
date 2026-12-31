/* Host test of Search matching hiragana with katakana (D515), on Sonix's own library.c and the SQLite its checkout
 * carries; tools/asan-check.sh builds it where the checkout has LIBRARY_HAS_KANA_SEARCH.
 *   ./kana-search-test <empty folder>
 * A made-up card: a folder is "artist=album", a file its title. */
#define _GNU_SOURCE
#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "name_holds.h"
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
void metadata_read(const char *path, song_metadata_t *out) {
    memset(out, 0, sizeof(*out));
    const char *name = strrchr(path, '/') + 1, *folder = name - 1;
    while (folder > path && folder[-1] != '/')
        folder--;
    const char *split = memchr(folder, '=', (size_t)(name - 1 - folder));
    snprintf(out->title, sizeof(out->title), "%.*s", (int)(strrchr(name, '.') - name), name);
    snprintf(out->artist, sizeof(out->artist), "%.*s", (int)(split - folder), folder);
    snprintf(out->album, sizeof(out->album), "%.*s", (int)(name - 1 - split - 1), split + 1);
    snprintf(out->genre, sizeof(out->genre), "Genre");
    out->has_tags = true;
}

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
/* How many rows of a list a search finds, as Oasis asks (lib_sonix.c). */
static int found(library_list_t kind, const char *typed) {
    library_index_t *ix = library_index_open(kind, LIBRARY_FILTER_SEARCH, typed, LIBRARY_ORDER_DEFAULT, false);
    int n = ix ? library_index_count(ix) : 0;
    if (ix)
        library_index_close(ix);
    return n;
}
static int all(library_list_t kind) {
    library_index_t *ix = library_index_open(kind, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    int n = ix ? library_index_count(ix) : 0;
    if (ix)
        library_index_close(ix);
    return n;
}
static int hits;
static void hit(library_search_type_t type, const char *name, const char *path, void *user) {
    (void)type, (void)name, (void)path, (void)user;
    hits++;
}
static int searched(const char *typed) {
    hits = 0;
    library_search(typed, 50, hit, NULL);
    return hits;
}
static int sign(int x) { return x < 0 ? -1 : x > 0; }

int main(int argc, char **argv) {
    if (argc != 2)
        return 64;
    char card[500], db[500];
    snprintf(card, sizeof(card), "%s/card", argv[1]);
    snprintf(db, sizeof(db), "%s/library.db", argv[1]);
    mkdir(card, 0777);
    a_file(card, "宇多田ヒカル=ヒカリ", "ひかりのなかで");
    a_file(card, "宇多田ヒカル=ヒカリ", "カタカナ ソング");
    a_file(card, "うただひかる=ひかり", "ヒカリノナカデ");
    a_file(card, "うただひかる=ひかり", "ひらがな そんぐ");
    a_file(card, "スーパーカー=Futurama", "ストロボライツ");
    a_file(card, "ヴァイオリン=ゔぁいおりん", "ヽヾ");
    a_file(card, "Björk=Vespertine", "Hidden Place");
    a_file(card, "Кино=Группа крови", "Звезда");
    a_file(card, "100%=50_50", "a_b");
    check("a library opens", library_open(db));
    library_scan_start(card);
    for (int i = 0; i < 6000 && library_scan_running(); i++)
        usleep(10000);
    check("a scan ends with every track", !library_scan_running() && library_track_count() == 9);

    /* Hiragana typed finds katakana, and katakana typed finds hiragana: tracks, albums and artists. */
    check("tracks by hiragana", found(LIBRARY_LIST_TRACKS, "ひかり") == 2);
    check("tracks by katakana", found(LIBRARY_LIST_TRACKS, "ヒカリ") == 2);
    check("tracks by both in one word", found(LIBRARY_LIST_TRACKS, "ひカり") == 2);
    check("albums by hiragana", found(LIBRARY_LIST_ALBUMS, "ひかり") == 2);
    check("albums by katakana", found(LIBRARY_LIST_ALBUMS, "ヒカリ") == 2);
    check("artists by hiragana", found(LIBRARY_LIST_ARTISTS, "ひかる") == 2);
    check("artists by katakana", found(LIBRARY_LIST_ARTISTS, "ヒカル") == 2);
    check("the long mark as written", found(LIBRARY_LIST_ARTISTS, "すーぱーかー") == 1 && found(LIBRARY_LIST_ARTISTS, "スーパー") == 1 &&
                                          found(LIBRARY_LIST_ARTISTS, "すうぱあ") == 0);
    check("vu and the small kana", found(LIBRARY_LIST_ARTISTS, "ゔぁいおりん") == 1 && found(LIBRARY_LIST_ALBUMS, "ヴァイオリン") == 1);
    check("the repeat marks", found(LIBRARY_LIST_TRACKS, "ゝゞ") == 1 && found(LIBRARY_LIST_TRACKS, "ヽヾ") == 1);
    check("kana in a longer name", found(LIBRARY_LIST_TRACKS, "そんぐ") == 2 && found(LIBRARY_LIST_TRACKS, "ソング") == 2);
    check("the other search too", searched("ひかり") == 4 && searched("ヒカリ") == 4);
    /* What Search did before is as it was. */
    check("kanji as written", found(LIBRARY_LIST_ARTISTS, "宇多田") == 1);
    check("Latin letters without their case or marks",
          found(LIBRARY_LIST_TRACKS, "hidden") == 1 && found(LIBRARY_LIST_ARTISTS, "bjork") == 1 && found(LIBRARY_LIST_ARTISTS, "BJÖRK") == 1);
    check("Cyrillic without its case", found(LIBRARY_LIST_ARTISTS, "кино") == 1 && found(LIBRARY_LIST_TRACKS, "ЗВЕЗДА") == 1);
    check("LIKE's own signs are themselves",
          found(LIBRARY_LIST_TRACKS, "_") == 1 && found(LIBRARY_LIST_ARTISTS, "%") == 1 && found(LIBRARY_LIST_ALBUMS, "50_5") == 1);
    check("nothing typed finds nothing", found(LIBRARY_LIST_TRACKS, "") == 0);
    /* Only Search: the two albums and the two artists are still two, each in its own place in the lists. */
    check("the lists are whole", all(LIBRARY_LIST_ALBUMS) == 7 && all(LIBRARY_LIST_ARTISTS) == 7 && all(LIBRARY_LIST_TRACKS) == 9);
    char a[LIBRARY_SORT_KEY_MAX], b[LIBRARY_SORT_KEY_MAX];
    library_sort_key("ひかり", a, sizeof(a));
    library_sort_key("ヒカリ", b, sizeof(b));
    check("the order tells hiragana from katakana as before",
          strcmp(a, b) != 0 && sign(library_collate_listorder(NULL, 9, "ひかり", 9, "ヒカリ")) == sign(strcmp(a, b)) &&
              sign(strcmp(a, b)) == sign(strcmp("ひかり", "ヒカリ")));
    library_close();
    /* Oasis's own search of playlists' names (name_holds.h), which the engine's does not reach. */
    check("a playlist by hiragana", name_holds("ドライブ", "どらいぶ") && name_holds("夜のドライブ", "どら") && name_holds("よるの どらいぶ", "の どら"));
    check("a playlist by katakana", name_holds("どらいぶ", "ドライブ") && name_holds("夜のどらいぶ", "ライブ"));
    check("a playlist by both in one word", name_holds("ドライブ", "どラいブ") && name_holds("ヽヾ", "ゝゞ"));
    check("a playlist's long mark and kanji as written", name_holds("スーパーカー", "すーぱーかー") && !name_holds("スーパーカー", "すうぱあかあ") &&
                                                            name_holds("夜", "夜") && !name_holds("夜", "昼"));
    check("a playlist's Latin letters without their case, as before",
          name_holds("Road Trip", "road") && name_holds("Road Trip", "TRIP") && name_holds("Björk mix", "björk") && !name_holds("Road Trip", "rode"));
    check("a playlist by a part of its name, and none by nothing",
          name_holds("ドライブ", "ぶ") && !name_holds("ドライブ", "ぶぶ") && !name_holds("ドライブ", "") && !name_holds("", "ど") && name_holds("ab", "b") &&
              !name_holds("ab", "abc") && !name_holds("ド", "ドラ"));
    check("a playlist's name cut short is read to its end", !name_holds("ab\xe3\x83", "\xe3\x83\x89") && name_holds("ab\xe3\x83", "b"));
    printf("%s\n", failures ? "OASIS_KANA_SEARCH_TEST_FAILED" : "OASIS_KANA_SEARCH_TEST_OK");
    return failures != 0;
}
