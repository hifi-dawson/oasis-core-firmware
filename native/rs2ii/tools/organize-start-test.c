/* How a new setup files the library (D431): Oasis's organize_start.c on Sonix's own library.c, config.c and SQLite, with a
 * made-up card whose files' tags are made here. Built and run by tools/asan-check.sh, with an empty folder to write in. */
#define _GNU_SOURCE
#include "organize_start.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "src/system/core/config.h"
#include "src/system/decode/apedec.h"
#include "src/system/decode/mp4.h"
#include "src/system/library/cue.h"
#include "src/system/library/library.h"
#include "src/system/library/metadata.h"

static int failures;
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", name);
    fflush(stdout);
    failures += !ok;
}
/* ---- what library.c asks of the rest of Sonix: no sheets, and a file's tags by its name ---- */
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
/* As metadata.c keeps it, less its memory of the last answer, so each start here reads its own settings. */
bool metadata_track_artist(void) { return config_get_bool("music", "track_artist", false); }
void metadata_set_track_artist(bool on) {
    config_set_bool("music", "track_artist", on);
    config_save();
}
static const struct {
    const char *file, *artist, *genre;
} SONGS[] = {{"1.flac", "Ana & Bo feat. Cy", "Rock; Pop/Folk"}, {"2.flac", "Simon & Garfunkel", "Folk, World"},
             {"3.flac", "Tyler, the Creator", "Rock"},          {"4.flac", "AC/DC", "Rock"}};
#define SONG_COUNT (int)(sizeof(SONGS) / sizeof(SONGS[0]))
void metadata_read(const char *path, song_metadata_t *out) {
    memset(out, 0, sizeof(*out));
    const char *name = strrchr(path, '/') + 1;
    for (int i = 0; i < SONG_COUNT; i++)
        if (!strcmp(SONGS[i].file, name)) {
            snprintf(out->title, sizeof(out->title), "Song %d", i + 1);
            snprintf(out->artist, sizeof(out->artist), "%s", SONGS[i].artist);
            snprintf(out->genre, sizeof(out->genre), "%s", SONGS[i].genre);
            snprintf(out->album, sizeof(out->album), "Album");
            out->has_tags = true;
        }
}

static char home[400], config[500], names_file[500], card[500];
static void begin(const char *settings) { /* a player's settings as they are at its start */
    unlink(names_file);
    FILE *f = fopen(config, "w");
    if (f) {
        fputs(settings, f);
        fclose(f);
    }
    config_init(config);
}
static bool row(const char *name, const char *path, const char *artist, void *user) {
    (void)path, (void)artist;
    strcat(strcat(user, name), "|");
    return true;
}
static const char *list(library_list_t kind) {
    static char said[2][1000];
    static int next;
    char *out = said[next++ % 2];
    out[0] = 0;
    library_index_t *ix = library_index_open(kind, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    if (ix) {
        library_index_window(ix, 0, 64, row, out);
        library_index_close(ix);
    }
    return out;
}
static void wait_scan(void) {
    while (library_scan_running())
        usleep(5000);
}
static const char *db_named(const char *name) {
    static char path[600];
    snprintf(path, sizeof(path), "%s/%s.db", home, name);
    return path;
}

int main(int c, char **v) {
    if (c != 2)
        return 2;
    setbuf(stdout, NULL);
    snprintf(home, sizeof(home), "%s", v[1]);
    snprintf(config, sizeof(config), "%s/config.ini", home);
    snprintf(names_file, sizeof(names_file), "%s/artist_exceptions.txt", home);
    snprintf(card, sizeof(card), "%s/card", home);
    mkdir(card, 0755);
    for (int i = 0; i < SONG_COUNT; i++) {
        char path[600];
        snprintf(path, sizeof(path), "%s/%s", card, SONGS[i].file);
        FILE *f = fopen(path, "w");
        if (f) {
            fputs("x", f);
            fclose(f);
        }
    }

    /* A player in use: nothing is asked of organize_start, and it files as it always has, whatever its settings name. */
    begin("[player]\nvolume = 40\n");
    check("a player in use is as it was", !library_split_artists() && !library_split_genres() && !metadata_track_artist());
    library_open(db_named("in-use"));
    library_scan_start(card);
    wait_scan();
    check("its artists and genres as tagged", strstr(list(LIBRARY_LIST_ARTISTS), "Ana & Bo feat. Cy|") && strstr(list(LIBRARY_LIST_GENRES), "Rock; Pop/Folk|"));
    check("and its library is not filed again", !library_organize_check());
    library_close();

    /* A new setup: before the first scan, which then files it once. */
    begin("");
    organize_start();
    check("Split artists, Split genres and Use track artist on", library_split_artists() && library_split_genres() && metadata_track_artist());
    check("artists at ; / & and feat alone", library_artist_separators() == (LIBRARY_SPLIT_SEMICOLON | LIBRARY_SPLIT_SLASH |
                                                                              LIBRARY_SPLIT_AMPERSAND | LIBRARY_SPLIT_FEAT));
    check("genres at ; alone", library_genre_separators() == LIBRARY_SPLIT_SEMICOLON);
    check("Split album artists and Join albums off", !library_split_album_artists() && !library_join_albums());
    static const char *const APPS[] = { /* the apps' list, word for word (Organize.kt, SplitMarks.swift) */
        "AC/DC", "Simon & Garfunkel", "Earth, Wind & Fire", "Crosby, Stills, Nash & Young", "Emerson, Lake & Palmer",
        "Hall & Oates", "Florence + the Machine", "Mumford & Sons", "Of Monsters and Men", "Tyler, the Creator",
        "Iron & Wine", "Sly & the Family Stone", "Echo & the Bunnymen", "Siouxsie and the Banshees",
        "Belle and Sebastian", "Huey Lewis & the News", "Bob Marley & the Wailers", "Tom Petty and the Heartbreakers",
        "Kool & the Gang", "Peter, Paul and Mary", "Above & Beyond", "Nick Cave & the Bad Seeds",
        "Derek & the Dominos", "Mike + the Mechanics", "Chase & Status", "Years & Years"};
    int n = 0, same = 1;
    char **names = library_artist_exceptions(&n);
    for (int i = 0; i < n && i < 26; i++)
        same &= !strcmp(names[i], APPS[i]);
    check("the apps' 26 names not to split", n == 26 && same && sizeof(APPS) / sizeof(APPS[0]) == 26);
    library_artist_exceptions_free(names, n);
    config_init(config); /* the next start */
    check("kept for the next start", library_split_artists() && library_split_genres() && metadata_track_artist() &&
                                         library_genre_separators() == LIBRARY_SPLIT_SEMICOLON);
    library_open(db_named("new"));
    check("a library with nothing in it has nothing to file", !library_organize_check());
    library_scan_start(card);
    wait_scan();
    const char *artists = list(LIBRARY_LIST_ARTISTS), *genres = list(LIBRARY_LIST_GENRES);
    check("each artist is listed, and those 26 whole", strstr(artists, "Ana|") && strstr(artists, "Bo|") && strstr(artists, "Cy|") &&
                                                           strstr(artists, "Simon & Garfunkel|") && strstr(artists, "Tyler, the Creator|") &&
                                                           strstr(artists, "AC/DC|") && !strstr(artists, "Garfunkel|AC") && !strstr(artists, "feat"));
    check("each genre is listed", strstr(genres, "Rock|") && strstr(genres, "Pop/Folk|") && strstr(genres, "Folk, World|") && !strstr(genres, "Rock;"));
    check("by the scan itself: nothing is left to file again", !library_organize_check());
    library_close();

    /* What somebody chose in SonixOS, whose settings Oasis's begin as a copy of, or wrote in the list of names, stays. */
    begin("[library]\nsplit_artists = 0\ngenre_separators = 3\n[music]\ntrack_artist = 0\n");
    const char *mine[] = {"Me & You"};
    library_set_artist_exceptions(mine, 1);
    organize_start();
    names = library_artist_exceptions(&n);
    check("a choice already there stays", !library_split_artists() && !metadata_track_artist() && library_genre_separators() == 3 &&
                                              library_split_genres() && n == 1 && !strcmp(names[0], "Me & You"));
    library_artist_exceptions_free(names, n);
    /* Reset all settings: what was chosen goes with the settings, read again after it in the same run. */
    begin("[player]\nvolume = 40\n");
    organize_start();
    check("after a reset, as a new setup", library_split_artists() && library_split_genres() && metadata_track_artist() &&
                                               library_genre_separators() == LIBRARY_SPLIT_SEMICOLON);
    printf(failures ? "organize start: %d failed\n" : "organize start: all good\n", failures);
    return failures ? 1 : 0;
}
