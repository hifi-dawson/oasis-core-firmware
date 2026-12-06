/* lib_tools.c and lib_tools_db.c on their own (D291): names, counts, the files looked for, copies grouped. A made-up
 * library database, on the SQLite Sonix's checkout carries, and a made-up card. tools/asan-check.sh runs it.
 *   lib-tools-test DIR */
#include "lib_tools.h"
#include "src/system/db/sqlite3.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static char dir[400];
static int progress_calls, last_checked;
static void progress(const ToolsStats *now, void *user) {
    (void)user;
    assert(now->checked >= last_checked); /* only ever forward */
    last_checked = now->checked;
    progress_calls++;
}
static int asked;
static int seconds_of(const char *path, void *user) {
    (void)user;
    asked++;
    const char *at = strstr(path, "#s=");
    return at ? atoi(at + 3) : -1;
}
static void put_file(const char *rel) {
    char full[600];
    snprintf(full, sizeof(full), "%s/%s", dir, rel);
    FILE *f = fopen(full, "w");
    assert(f);
    fputs("x", f);
    fclose(f);
}
static void row(sqlite3 *db, const char *rel, const char *name, const char *artist, long long size, int rate, int bits, int code) {
    char full[600];
    snprintf(full, sizeof(full), "%s/%s", dir, rel);
    sqlite3_stmt *q;
    assert(sqlite3_prepare_v2(db, "INSERT INTO MEDIA_TABLE(path,name,artist,size,sample_rate,bit,format) VALUES(?,?,?,?,?,?,?)",
                              -1, &q, NULL) == SQLITE_OK);
    sqlite3_bind_text(q, 1, full, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(q, 2, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(q, 3, artist, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(q, 4, size);
    sqlite3_bind_int(q, 5, rate);
    sqlite3_bind_int(q, 6, bits);
    sqlite3_bind_int(q, 7, code);
    assert(sqlite3_step(q) == SQLITE_DONE);
    sqlite3_finalize(q);
}
static const ToolsTally *find(const ToolsTally *t, int n, const char *name) {
    for (int i = 0; i < n; i++)
        if (!strcmp(t[i].name, name))
            return &t[i];
    return NULL;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    snprintf(dir, sizeof(dir), "%s", argv[1]);
    char words[64], db_file[600];
    long long order;
    /* Names */
    tools_rate_name(TOOLS_FLAC, 44100, words, sizeof(words), &order);
    assert(!strcmp(words, "44.1 kHz") && order == 44100);
    tools_rate_name(TOOLS_FLAC, 96000, words, sizeof(words), NULL);
    assert(!strcmp(words, "96 kHz"));
    tools_rate_name(TOOLS_FLAC, 22050, words, sizeof(words), NULL);
    assert(!strcmp(words, "22.1 kHz"));
    tools_rate_name(TOOLS_FLAC, 88200, words, sizeof(words), NULL);
    assert(!strcmp(words, "88.2 kHz"));
    tools_rate_name(TOOLS_DSD, 2822400, words, sizeof(words), NULL);
    assert(!strcmp(words, "DSD64"));
    tools_rate_name(TOOLS_DSD, 5644800, words, sizeof(words), NULL);
    assert(!strcmp(words, "DSD128"));
    tools_rate_name(TOOLS_MP3, 0, words, sizeof(words), NULL);
    assert(!strcmp(words, "Not known"));
    tools_depth_name(TOOLS_FLAC, 24, words, sizeof(words));
    assert(!strcmp(words, "24-bit"));
    tools_depth_name(TOOLS_DSD, 1, words, sizeof(words));
    assert(!strcmp(words, "1-bit (DSD)"));
    tools_depth_name(TOOLS_AAC, 0, words, sizeof(words));
    assert(!strcmp(words, "Lossy"));
    tools_depth_name(TOOLS_WAVPACK, 0, words, sizeof(words));
    assert(!strcmp(words, "Not known"));
    assert(!strcmp(tools_format_name(TOOLS_WAV, "/c/a.aiff"), "AIFF") && !strcmp(tools_format_name(TOOLS_WAV, "/c/a.wav"), "WAV") &&
           !strcmp(tools_format_name(TOOLS_DSD, "/c/a.DFF"), "DSD (DFF)") &&
           !strcmp(tools_format_name(TOOLS_FLAC, "/c/x.cue?track=2"), "FLAC") &&
           !strcmp(tools_format_name(TOOLS_WAV, "/c/a.b/noext"), "WAV"));
    tools_copy_format(TOOLS_FLAC, "/c/a.flac", 96000, 24, words, sizeof(words));
    assert(!strcmp(words, "FLAC · 24-bit · 96 kHz"));
    tools_copy_format(TOOLS_MP3, "/c/a.mp3", 0, 0, words, sizeof(words));
    assert(!strcmp(words, "MP3"));
    tools_copy_format(TOOLS_AAC, "/c/a.m4a", 44100, 0, words, sizeof(words));
    assert(!strcmp(words, "AAC · 44.1 kHz"));
    tools_copy_format(TOOLS_DSD, "/c/a.dsf", 2822400, 1, words, sizeof(words));
    assert(!strcmp(words, "DSD (DSF) · DSD64"));
    /* Folding: case, accents, spaces and marks aside; other alphabets as they are */
    tools_fold("Café del Mar", words, sizeof(words));
    assert(!strcmp(words, "cafedelmar"));
    tools_fold("CAFE DEL MAR!", db_file, sizeof(db_file));
    assert(!strcmp(words, db_file));
    tools_fold("AC/DC – Thunderstruck", words, sizeof(words));
    assert(!strcmp(words, "acdcthunderstruck"));
    tools_fold("Ærø «Straße»", words, sizeof(words));
    assert(!strcmp(words, "aerostrasse"));
    tools_fold("夜に駆ける", words, sizeof(words));
    assert(!strcmp(words, "夜に駆ける"));
    tools_fold("Long title", words, 5);
    assert(!strcmp(words, "long"));
    /* More kinds than are kept: the rest under Other, last */
    ToolsStats many = {0};
    for (int i = 0; i < 14; i++)
        tools_count(&many, TOOLS_FLAC, "/c/a.flac", 8000 * (i + 1), 16 + i);
    tools_sort(&many);
    assert(many.tracks == 14 && many.rate_kinds == TOOLS_TALLIES && many.depth_kinds == TOOLS_TALLIES);
    assert(!strcmp(many.depths[TOOLS_TALLIES - 1].name, "Other") && many.depths[TOOLS_TALLIES - 1].count == 5);
    assert(!strcmp(many.rates[TOOLS_TALLIES - 1].name, "Other") && !strcmp(many.rates[0].name, "8 kHz"));

    /* A library and a card */
    snprintf(db_file, sizeof(db_file), "%s/library.db", dir);
    remove(db_file);
    sqlite3 *db;
    assert(sqlite3_open(db_file, &db) == SQLITE_OK);
    assert(sqlite3_exec(db,
                        "CREATE TABLE MEDIA_TABLE(id INT,path TEXT COLLATE NOCASE,name TEXT COLLATE NOCASE,album TEXT,"
                        "artist TEXT COLLATE NOCASE,size INT,sample_rate INT,bit INT,format INT)",
                        NULL, NULL, NULL) == SQLITE_OK);
    put_file("a.flac");
    put_file("b.flac");
    put_file("c.mp3");
    put_file("d.dsf");
    put_file("live.cue");
    /* gone.flac and gone.m4a are not on the card */
    row(db, "a.flac", "Song", "Band", 30000000, 96000, 24, TOOLS_FLAC);
    row(db, "b.flac", "Other song", "Band", 20000000, 44100, 16, TOOLS_FLAC);
    row(db, "c.mp3", "Song", "Band", 5000000, 0, 0, TOOLS_MP3);
    row(db, "d.dsf", "Deep", "Band", 100000000, 2822400, 1, TOOLS_DSD);
    row(db, "live.cue?track=1", "One", "Band", 60000000, 44100, 16, TOOLS_FLAC);
    row(db, "live.cue?track=2", "Two", "Band", 60000000, 44100, 16, TOOLS_FLAC);
    row(db, "live.cue?track=3", "Three", "Band", 60000000, 44100, 16, TOOLS_FLAC);
    row(db, "gone.flac", "Gone", "Band", 1000, 48000, 24, TOOLS_FLAC);
    row(db, "gone.m4a", "Gone too", "Band", 1000, 44100, 0, TOOLS_AAC);
    sqlite3_close(db);

    ToolsStats s;
    assert(tools_db_stats(db_file, &s, progress, NULL, NULL));
    assert(s.tracks == 9 && s.files == 7 && s.bytes == 30000000LL + 20000000 + 5000000 + 100000000 + 60000000 + 2000);
    assert(s.checked == 7 && s.missing == 2 && last_checked == 7 && progress_calls == 2); /* counted, then looked for */
    assert(s.format_kinds == 4 && !strcmp(s.formats[0].name, "FLAC") && s.formats[0].count == 6);
    assert(find(s.formats, s.format_kinds, "DSD (DSF)")->count == 1 && find(s.formats, s.format_kinds, "AAC")->count == 1);
    /* Rates in rate order: 44.1, 48, 96, DSD64, then the one not known */
    assert(s.rate_kinds == 5 && !strcmp(s.rates[0].name, "44.1 kHz") && s.rates[0].count == 5 && !strcmp(s.rates[1].name, "48 kHz") &&
           !strcmp(s.rates[2].name, "96 kHz") && !strcmp(s.rates[3].name, "DSD64") && !strcmp(s.rates[4].name, "Not known"));
    assert(!strcmp(s.depths[0].name, "16-bit") && s.depths[0].count == 4 && find(s.depths, s.depth_kinds, "Lossy")->count == 2 &&
           find(s.depths, s.depth_kinds, "1-bit (DSD)")->count == 1 && find(s.depths, s.depth_kinds, "24-bit")->count == 2);
    /* Stopped: nothing claimed */
    volatile bool stop = true;
    assert(!tools_db_stats(db_file, &s, NULL, NULL, &stop));
    char nowhere[620];
    snprintf(nowhere, sizeof(nowhere), "%s/none/library.db", dir);
    assert(!tools_db_stats(nowhere, &s, NULL, NULL, NULL) && tools_db_copies(nowhere, &(ToolsCopy *){NULL}) == -1);

    /* Copies: the library's, with lengths made up in the paths */
    ToolsCopy *c;
    int n = tools_db_copies(db_file, &c);
    assert(n == 9);
    asked = 0;
    assert(tools_group(c, n, seconds_of, NULL, NULL) == 1 && asked == 2); /* "Song" twice, no length known for either */
    assert(c[0].group == 0 && c[1].group == 0 && c[0].copies == 2 && strstr(c[0].path, "/a.flac") && c[2].group == -1);
    tools_copies_free(c, n);
    /* Made by hand: a studio take and a live one, three copies of one, two with no length known */
    static const struct {
        const char *path, *title, *artist;
    } MADE[] = {
        {"/c/Music/x.flac#s=200", "Hold On", "Band"},       {"/c/Down/x.mp3#s=201", "hold on", "BAND"},
        {"/c/Live/x.flac#s=320", "Hold On", "Band"},        {"/c/A/y.flac#s=100", "Café", "Ana"},
        {"/c/B/y.mp3#s=101", "Cafe", "Ana"},                {"/c/C/y.m4a#s=99", "CAFÉ!", "ana"},
        {"/c/D/z.flac", "Same Name", "Other Band"},         {"/c/E/z.mp3", "Same name", "Other band"},
        {"/c/F/w.flac#s=100", "Same Name", "Someone Else"}, {"/c/G/q.flac#s=50", "", ""},
        {"/c/H/q.flac#s=50", "", ""},
    };
    n = (int)(sizeof(MADE) / sizeof(MADE[0]));
    c = calloc((size_t)n, sizeof(*c));
    assert(c);
    for (int i = 0; i < n; i++) {
        c[i].path = strdup(MADE[i].path);
        c[i].title = strdup(MADE[i].title);
        c[i].artist = strdup(MADE[i].artist);
        char t[64], a[64];
        tools_fold(MADE[i].title, t, sizeof(t));
        tools_fold(MADE[i].artist, a, sizeof(a));
        c[i].key = malloc(strlen(t) + strlen(a) + 2);
        sprintf(c[i].key, "%s|%s", t, a);
        if (!t[0] && !a[0])
            c[i].key[0] = 0;
        c[i].seconds = -1;
    }
    asked = 0;
    assert(tools_group(c, n, seconds_of, NULL, &(volatile bool){true}) == -1);
    for (int i = 0; i < n; i++)
        c[i].seconds = -1;
    asked = 0;
    assert(tools_group(c, n, seconds_of, NULL, NULL) == 3);
    assert(asked == 8); /* not "Same Name" by Someone Else, nor the two with nothing to compare by */
    /* Group 0 the three of Café, then Hold On (not its live take), then the two with no length */
    assert(c[0].group == 0 && c[1].group == 0 && c[2].group == 0 && c[0].copies == 3 && !strcmp(c[0].path, "/c/A/y.flac#s=100") &&
           !strcmp(c[2].path, "/c/C/y.m4a#s=99"));
    assert(c[3].group == 1 && c[4].group == 1 && strstr(c[3].path, "/c/Down/") && strstr(c[4].path, "/c/Music/"));
    assert(c[5].group == 2 && c[6].group == 2 && c[5].seconds == -1 && !strcmp(c[5].artist, "Other Band"));
    for (int i = 7; i < n; i++)
        assert(c[i].group == -1 && c[i].copies == 0);
    tools_copies_free(c, n);
    remove(db_file);
    printf("lib-tools: all as they should be\n");
    return 0;
}
