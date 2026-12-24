/* card_layout.c (D321) on made-up cards in the folder given: the music folder from card.json or Music, in any case,
 * a nested one's top, JSON that says nothing or is broken, Podcasts against Podcast, and which folder a path is in. */
#include "card_layout.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char card[512];
static void json(const char *text);
/* card.json naming this for its music folder. */
static void named(const char *folder) {
    char text[300];
    snprintf(text, sizeof(text), "{\"musicFolder\": \"%s\"}", folder);
    json(text);
}
static void make(const char *rel) {
    char p[1024];
    snprintf(p, sizeof(p), "%s/%s", card, rel);
    assert(!mkdir(p, 0755));
}
static void unmake(const char *rel) {
    char p[1024];
    snprintf(p, sizeof(p), "%s/%s", card, rel);
    assert(!rmdir(p));
}
static void json(const char *text) {
    char p[1024];
    snprintf(p, sizeof(p), "%s/.oasis-sync/card.json", card);
    if (!text) {
        unlink(p);
        return;
    }
    FILE *f = fopen(p, "wb");
    assert(f);
    fputs(text, f);
    fclose(f);
}
static const char *music(bool *there) {
    static char out[256];
    *there = card_layout_music(card, out, sizeof(out));
    return out;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    snprintf(card, sizeof(card), "%s", argv[1]);
    bool there;
    char out[256];

    /* An empty card: Music, not there; Podcasts, not there. */
    assert(!strcmp(music(&there), "Music") && !there);
    assert(!card_layout_podcasts(card, out, sizeof(out)) && !strcmp(out, "Podcasts"));

    /* Music in another case is found, as the card has it. */
    make("MUSIC");
    assert(!strcmp(music(&there), "MUSIC") && there);
    assert(card_layout_find(card, "music", out, sizeof(out)) && !strcmp(out, "MUSIC"));
    unmake("MUSIC");
    make("Music");

    /* A file called Music is not the folder. */
    unmake("Music");
    {
        char p[1024];
        snprintf(p, sizeof(p), "%s/Music", card);
        FILE *f = fopen(p, "wb");
        fclose(f);
        assert(!strcmp(music(&there), "Music") && !there);
        unlink(p);
    }
    make("Music");

    /* card.json's own musicFolder. */
    make(".oasis-sync");
    make("Musik");
    json("{\"profile\": {\"musicFolder\": \"Other\"}, \"musicFolder\": \"Musik\"}");
    assert(!strcmp(music(&there), "Musik") && there);
    /* Only the top object's key: a profile's alone says nothing. */
    json("{\"profile\": {\"musicFolder\": \"Musik\"}, \"name\": \"x\"}");
    assert(!strcmp(music(&there), "Music") && there);
    /* A folder inside another: its top. Slashes either way, a leading one. */
    json("{\"musicFolder\": \"/Musik/Lossless/\"}");
    assert(!strcmp(music(&there), "Musik") && there);
    json("{\"musicFolder\":\"Musik\\\\Lossless\"}");
    assert(!strcmp(music(&there), "Musik") && there);
    /* Escapes: \/ and é. */
    make("Musique \xc3\xa9t\xc3\xa9");
    json("{\"a\": [\"musicFolder\", 1], \"musicFolder\": \"Musique \\u00e9t\\u00e9\"}");
    assert(!strcmp(music(&there), "Musique \xc3\xa9t\xc3\xa9") && there);
    /* Named but not on the card: that name, not there. */
    json("{\"musicFolder\": \"Gone\"}");
    assert(!strcmp(music(&there), "Gone") && !there);
    /* Nothing usable: empty, a dot folder, not a string, broken JSON. Music. */
    const char *nothing[] = {"{\"musicFolder\": \"\"}", "{\"musicFolder\": \"..\"}", "{\"musicFolder\": \".oasis\"}",
                             "{\"musicFolder\": 3}", "{\"musicFolder\": \"Mus", "{\"musicFolder\"", "", "[1,2"};
    for (size_t i = 0; i < sizeof(nothing) / sizeof(nothing[0]); i++) {
        json(nothing[i]);
        assert(!strcmp(music(&there), "Music") && there);
    }
    /* Never the player's backups (D460), as Wi-Fi sync has it: by name, there or not, as a card may take it; and by being
     * the same folder, as a FAT card's short name ("OASISB~1") is: links stand in for one. */
    static const char *const NEVER[] = {"Oasis Backups", "/Oasis Backups", "OASIS BACKUPS/x", "oasis backups/Before the trip/",
                                        "Oasis Backups.", "Oasis Backups. ./x", "Oas\xC4\xB1s Backups", "Oa\xC5\xBFis Backups",
                                        "Link", "Link/x", "Own"};
    enum { BY_NAME = 8, NEVERS = sizeof(NEVER) / sizeof(NEVER[0]) };
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < (pass ? NEVERS : BY_NAME); i++) {
            named(NEVER[i]);
            if (strcmp(music(&there), "Music") || !there) {
                fprintf(stderr, "card.json naming %s, %s: taken\n", NEVER[i], pass ? "a backup there" : "no backup there");
                abort();
            }
        }
        if (!pass) {
            char p[1024];
            make("Oasis Backups");
            make(".oasis");
            snprintf(p, sizeof(p), "%s/Link", card);
            assert(!symlink("Oasis Backups", p));
            snprintf(p, sizeof(p), "%s/Own", card);
            assert(!symlink(".oasis", p));
        }
    }
    make("Oasis Backups of mine"); /* one whose name only begins so is as any other */
    named("Oasis Backups of mine/FLAC");
    assert(!strcmp(music(&there), "Oasis Backups of mine") && there);
    json(NULL);

    /* Podcasts, else Podcast. */
    make("Podcast");
    assert(card_layout_podcasts(card, out, sizeof(out)) && !strcmp(out, "Podcast"));
    make("podcasts");
    assert(card_layout_podcasts(card, out, sizeof(out)) && !strcmp(out, "podcasts"));

    /* Which folder a path is in. */
    make("Audiobooks");
    char p[1024];
    snprintf(p, sizeof(p), "%s/Music/Artist/01.flac", card);
    assert(card_layout_in(card, p) == CARD_LAYOUT_IN_MUSIC);
    snprintf(p, sizeof(p), "%s/music", card);
    assert(card_layout_in(card, p) == CARD_LAYOUT_IN_MUSIC);
    snprintf(p, sizeof(p), "%s/Musicals/01.flac", card);
    assert(card_layout_in(card, p) == CARD_LAYOUT_IN_NONE);
    snprintf(p, sizeof(p), "%s/AUDIOBOOKS/Book", card);
    assert(card_layout_in(card, p) == CARD_LAYOUT_IN_BOOKS);
    snprintf(p, sizeof(p), "%s/Podcasts/Show/1.mp3", card);
    assert(card_layout_in(card, p) == CARD_LAYOUT_IN_PODCASTS);
    snprintf(p, sizeof(p), "%s/Podcast/Show/1.mp3", card); /* Podcasts is there, so Podcast is no one's */
    assert(card_layout_in(card, p) == CARD_LAYOUT_IN_NONE);
    snprintf(p, sizeof(p), "%sX/Music", card);
    assert(card_layout_in(card, p) == CARD_LAYOUT_IN_NONE);

    printf("OASIS_CARD_LAYOUT_TEST_OK\n");
    return 0;
}
