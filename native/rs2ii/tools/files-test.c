/* Host test of files.c's changes to the card (D229), on any computer with a C compiler:
 *   cc -std=c11 -Wall -Wextra -Werror -I src tools/files-test.c src/files.c -o files-test
 *   ./files-test <empty folder, for the made-up card>
 * Counts, deletes (a folder with what a desktop left in it too) and moves, with each reason a move is refused. */
#define _GNU_SOURCE
#include "files.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", name);
    if (!ok)
        failures++;
}
static void put(const char *card, const char *rel) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/%s", card, rel);
    FILE *f = fopen(path, "w");
    if (f) {
        fputs("x", f);
        fclose(f);
    }
}
static void folder(const char *card, const char *rel) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/%s", card, rel);
    mkdir(path, 0755);
}
static int there(const char *card, const char *rel) {
    char path[1200];
    struct stat st;
    snprintf(path, sizeof(path), "%s/%s", card, rel);
    return !lstat(path, &st);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <empty folder>\n", argv[0]);
        return 2;
    }
    const char *card = argv[1];
    char a[1200], b[1200], to[1600];
    folder(card, "Music");
    folder(card, "Music/Artist");
    folder(card, "Music/Artist/Album");
    put(card, "Music/Artist/Album/01 One.flac");
    put(card, "Music/Artist/Album/02 Two.flac");
    put(card, "Music/Artist/Album/cover.jpg");
    put(card, "Music/Artist/Album/._01 One.flac"); /* what a Mac leaves */
    put(card, "Music/Artist/Album/.DS_Store");
    folder(card, "Music/Artist/Album/CD 2");
    put(card, "Music/Artist/Album/CD 2/01 Three.flac");
    folder(card, "Elsewhere");
    folder(card, "Elsewhere/Album"); /* a name taken */

    snprintf(a, sizeof(a), "%s/Music/Artist/Album", card);
    check("a folder's files counted, all the way down, the desktop's left out", files_count(a, 100) == 4);
    check("counting stops at the limit", files_count(a, 2) == 2);
    snprintf(b, sizeof(b), "%s/Music/Artist/Album/01 One.flac", card);
    check("a file is one", files_count(b, 100) == 1);
    snprintf(b, sizeof(b), "%s/Nothing", card);
    check("nothing there: -1", files_count(b, 100) == -1);

    /* The songs a ticked row stands for (D497), as Files lists them. */
    {
        static const char *const WANT[] = {"Music/Artist/Album/CD 2/01 Three.flac", "Music/Artist/Album/01 One.flac",
                                           "Music/Artist/Album/02 Two.flac"};
        char *songs[8] = {0};
        snprintf(a, sizeof(a), "%s/Music", card);
        int n = files_songs(a, songs, 8), right = n == 3;
        for (int i = 0; i < n; i++) {
            snprintf(b, sizeof(b), "%s/%s", card, i < 3 ? WANT[i] : "");
            right = right && !strcmp(songs[i], b);
            free(songs[i]);
        }
        check("a folder's songs: its folders' first, by name, the picture and the desktop's files left out", right);
        n = files_songs(a, songs, 2);
        check("no more than asked for", n == 2);
        for (int i = 0; i < n; i++)
            free(songs[i]);
        snprintf(b, sizeof(b), "%s/Music/Artist/Album/02 Two.flac", card);
        n = files_songs(b, songs, 8);
        check("a song is itself", n == 1 && !strcmp(songs[0], b));
        for (int i = 0; i < n; i++)
            free(songs[i]);
        snprintf(b, sizeof(b), "%s/Music/Artist/Album/cover.jpg", card);
        check("a picture is none", files_songs(b, songs, 8) == 0);
        snprintf(b, sizeof(b), "%s/Elsewhere", card);
        check("a folder without songs has none", files_songs(b, songs, 8) == 0);
        snprintf(b, sizeof(b), "%s/Nothing", card);
        check("nothing there: none", files_songs(b, songs, 8) == 0);
        folder(card, "Named.flac"); /* a folder may be called anything */
        put(card, "Named.flac/In it.mp3");
        snprintf(b, sizeof(b), "%s/Named.flac", card);
        n = files_songs(b, songs, 8);
        check("a folder with a song's name: what is in it", n == 1 && strstr(songs[0], "Named.flac/In it.mp3"));
        for (int i = 0; i < n; i++)
            free(songs[i]);
        files_delete(b);
    }

    /* By name, folders first, the numbers in names as numbers (D412). */
    {
        static const char *const IN[] = {"Set/Disc 10", "Set/Disc 2", "Set/disc 1"};
        static const char *const WANT[] = {"disc 1", "Disc 2", "Disc 10", "2 Two.flac", "03 Three.flac", "10 Ten.flac", "Outro.flac"};
        folder(card, "Set");
        for (int i = 0; i < 3; i++)
            folder(card, IN[i]);
        for (int i = 0; i < 4; i++) {
            char at[700];
            snprintf(at, sizeof(at), "Set/%s", WANT[6 - i]);
            put(card, at);
        }
        FileList list;
        snprintf(a, sizeof(a), "%s/Set", card);
        int ok = files_read(a, &list) && list.count == 7;
        for (int i = 0; ok && i < 7; i++)
            ok = !strcmp(list.entries[i].name, WANT[i]);
        check("a folder listed with its numbers as numbers", ok);
        files_free(&list);
        files_delete(a);
        snprintf(a, sizeof(a), "%s/Music/Artist/Album", card);
    }

    /* Moving. */
    snprintf(b, sizeof(b), "%s/Music/Artist", card);
    check("into the folder it is in: already there", files_move(a, b, to, sizeof(to)) == FILES_ALREADY_THERE && !to[0]);
    snprintf(b, sizeof(b), "%s/music/artist", card);
    if (there(card, "music/artist")) /* a disk blind to case, as the card's exFAT is */
        check("the same folder in another case: already there", files_move(a, b, to, sizeof(to)) == FILES_ALREADY_THERE);
    else
        printf("  skip the same folder in another case (this disk minds case; the card doesn't)\n");
    snprintf(b, sizeof(b), "%s/Music/Artist/Album/CD 2", card);
    check("into a folder inside itself: refused", files_move(a, b, to, sizeof(to)) == FILES_INTO_ITSELF);
    check("into itself: refused", files_move(a, a, to, sizeof(to)) == FILES_INTO_ITSELF);
    snprintf(b, sizeof(b), "%s/Elsewhere", card);
    check("a name already there: refused, nothing moved", files_move(a, b, to, sizeof(to)) == FILES_NAME_TAKEN && there(card, "Music/Artist/Album/02 Two.flac"));
    snprintf(b, sizeof(b), "%s/Music/Artist/Albums", card); /* a name that only starts like it */
    folder(card, "Music/Artist/Albums");
    check("a folder whose name only starts the same is not inside it",
          files_move(a, b, to, sizeof(to)) == FILES_MOVED && there(card, "Music/Artist/Albums/Album/CD 2/01 Three.flac") && !there(card, "Music/Artist/Album"));
    check("where it went", strstr(to, "/Music/Artist/Albums/Album") != NULL);
    snprintf(a, sizeof(a), "%s/Music/Artist/Albums/Album/02 Two.flac", card);
    snprintf(b, sizeof(b), "%s/Music", card);
    check("a file moved", files_move(a, b, to, sizeof(to)) == FILES_MOVED && there(card, "Music/02 Two.flac"));
    snprintf(b, sizeof(b), "%s/Gone", card);
    check("into a folder that isn't there: not moved", files_move(to, b, a, sizeof(a)) == FILES_NOT_MOVED && there(card, "Music/02 Two.flac"));

    /* Deleting. */
    snprintf(a, sizeof(a), "%s/Music/02 Two.flac", card);
    check("a file deleted", files_delete(a) && !there(card, "Music/02 Two.flac"));
    check("deleted again: false", !files_delete(a));
    snprintf(a, sizeof(a), "%s/Music/Artist/Albums/Album", card);
    check("a folder deleted, the desktop's files and a folder inside it with it",
          files_delete(a) && !there(card, "Music/Artist/Albums/Album") && there(card, "Music/Artist/Albums"));
    check("nothing to delete: false", !files_delete("") && !files_delete(NULL));
    check("the rest left as it was", there(card, "Elsewhere/Album") && there(card, "Music/Artist"));

    printf(failures ? "files: %d failed\n" : "files: all good\n", failures);
    return failures ? 1 : 0;
}
