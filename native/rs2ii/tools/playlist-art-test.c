/* playlist_art.c on its own (D267): what each playlist shows, kept and read back, older and damaged files, and a
 * picture's file. Built with Sonix's cover.c and -DOASIS_SONIX_COVERS it also makes pictures from the JPEG and PNG files
 * named on its command line: each a green square in the middle of a picture with red on two sides (check_made). */
#include "playlist_art.h"
#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char dir[64] = "/tmp/playlist-art-XXXXXX";
static void path_in(char *out, size_t size, const char *name) { snprintf(out, size, "%s/%s", dir, name); }
static void put_text(const char *name, const char *text) {
    char path[128];
    path_in(path, sizeof(path), name);
    FILE *f = fopen(path, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}
static bool there(unsigned picture) {
    char path[640];
    assert(playlist_art_path(picture, path, sizeof(path)));
    return !access(path, F_OK);
}
static void make_picture(unsigned picture, uint16_t colour) {
    uint16_t pixels[4 * 4];
    for (int i = 0; i < 16; i++)
        pixels[i] = colour;
    char path[640];
    assert(playlist_art_path(picture, path, sizeof(path)));
    assert(playlist_art_write(path, pixels, 4, 4));
}
#ifdef OASIS_SONIX_COVERS
#include "src/gui/nowplaying/cover.h"
bool playlist_art_make(const char *image, const char *out);
bool playlist_art_load(const char *path, int size, cover_image_t *out);
/* The test pictures are a red band on each side of a green middle square, so the middle being what is kept is seen at
 * every edge of what comes out. */
static void check_made(const char *image) {
    char out[640];
    assert(playlist_art_path(playlist_art_next(), out, sizeof(out)));
    assert(playlist_art_make(image, out));
    int side = 0;
    uint16_t *pixels = playlist_art_read(out, &side);
    assert(pixels && side == PLAYLIST_ART_SIZE);
    int green = 0, red = 0;
    for (int i = 0; i < side * side; i++) {
        int r = pixels[i] >> 11, g = pixels[i] >> 5 & 63;
        green += g > 40 && r < 10;
        red += r > 20 && g < 20;
    }
    printf("%s: %d green, %d red of %d\n", image, green, red, side * side);
    assert(green > side * side * 97 / 100 && red == 0); /* the middle square, and nothing of the sides */
    free(pixels);
    cover_image_t small, whole;
    assert(playlist_art_load(out, 64, &small) && small.dsc.header.w == 64 && small.dsc.header.h == 64 && small.pixels);
    uint16_t middle = ((const uint16_t *)small.pixels)[32 * 64 + 32];
    assert((middle >> 5 & 63) > 40 && (middle >> 11) < 10);
    cover_free(&small);
    assert(playlist_art_load(out, PLAYLIST_ART_SIZE, &whole) && whole.dsc.header.w == PLAYLIST_ART_SIZE);
    cover_free(&whole);
    assert(!playlist_art_load("/nonexistent.cover", 64, &small));
}
#endif
int main(int argc, char **argv) {
    assert(mkdtemp(dir));
    /* No card, no list: everything has the default, kept for the run. */
    playlist_art_open(NULL);
    char path[640];
    assert(playlist_art_kind("x") == PLAYLIST_COVER_DEFAULT && !playlist_art_picture("x") && !playlist_art_path(1, path, sizeof(path)));
    assert(playlist_art_set("x", PLAYLIST_COVER_NONE) && playlist_art_kind("x") == PLAYLIST_COVER_NONE);
    /* A card from before any of this: no file, every playlist as it was, and nothing written by reading. */
    playlist_art_open(dir);
    char list[128];
    path_in(list, sizeof(list), "playlist-covers.txt");
    assert(playlist_art_kind("Road") == PLAYLIST_COVER_FIRST && playlist_art_kind("x") == PLAYLIST_COVER_FIRST && access(list, F_OK));
    /* The choices, kept across a start. */
    assert(playlist_art_set("Road", PLAYLIST_COVER_NONE));
    unsigned one = playlist_art_next();
    make_picture(one, 0x07e0);
    assert(playlist_art_set_picture("Night drive", one));
    assert(!playlist_art_set("Night drive 2", PLAYLIST_COVER_IMAGE) && !playlist_art_set("y", -1) && !playlist_art_set_picture("y", 0));
    playlist_art_open(dir);
    assert(playlist_art_kind("Road") == PLAYLIST_COVER_NONE && !playlist_art_picture("Road"));
    assert(playlist_art_kind("Night drive") == PLAYLIST_COVER_IMAGE && playlist_art_picture("Night drive") == one && there(one));
    /* Another picture: the old file goes, and its number is never given out again, even after a start. */
    unsigned two = playlist_art_next();
    assert(two > one);
    make_picture(two, 0xf800);
    assert(playlist_art_set_picture("Night drive", two) && !there(one) && there(two));
    playlist_art_open(dir);
    assert(playlist_art_next() > two);
    /* A rename follows, over anything a playlist of that name left; a delete takes the picture. */
    assert(playlist_art_set("Old", PLAYLIST_COVER_NONE));
    playlist_art_rename("Night drive", "Old");
    assert(playlist_art_kind("Night drive") == PLAYLIST_COVER_FIRST && playlist_art_picture("Old") == two && there(two));
    playlist_art_rename("nobody", "somebody");
    assert(playlist_art_kind("somebody") == PLAYLIST_COVER_FIRST);
    playlist_art_open(dir);
    assert(playlist_art_picture("Old") == two);
    playlist_art_forget("Old");
    assert(playlist_art_kind("Old") == PLAYLIST_COVER_FIRST && !there(two));
    /* Back to the first track's: no line left for it, and any picture gone. */
    unsigned three = playlist_art_next();
    make_picture(three, 0x001f);
    assert(playlist_art_set_picture("Road", three) && playlist_art_set("Road", PLAYLIST_COVER_FIRST) && !there(three));
    assert(playlist_art_kind("Road") == PLAYLIST_COVER_FIRST);
    /* A list from a newer Oasis or damaged: what cannot be used is passed over, the rest is read. */
    put_text("playlist-covers.txt", "0\t0\tKept\nnonsense\n9\t0\tFuture\n2\t0\tNo picture\n1\t0\tDefault\n0\t0\t\n2\t77\tPictured\n0\t0\tKept\n");
    playlist_art_open(dir);
    assert(playlist_art_kind("Kept") == PLAYLIST_COVER_NONE && playlist_art_kind("Future") == PLAYLIST_COVER_FIRST);
    assert(playlist_art_kind("No picture") == PLAYLIST_COVER_FIRST && playlist_art_kind("Default") == PLAYLIST_COVER_FIRST);
    assert(playlist_art_picture("Pictured") == 77 && playlist_art_next() > 77);
    /* What a stop halfway through writing left is cleared, and its number not reused. */
    char folder[128], part[160], stray[160];
    path_in(folder, sizeof(folder), "playlist-covers");
    mkdir(folder, 0755);
    snprintf(part, sizeof(part), "%s/500.cover.part", folder);
    snprintf(stray, sizeof(stray), "%s/600.cover", folder);
    fclose(fopen(part, "w"));
    fclose(fopen(stray, "w"));
    playlist_art_open(dir);
    assert(access(part, F_OK) && playlist_art_next() > 600);
    /* Clearing the library's playlists takes every one. */
    assert(playlist_art_set_picture("Kept", 600) && !access(stray, F_OK));
    playlist_art_clear();
    assert(playlist_art_kind("Kept") == PLAYLIST_COVER_FIRST && access(stray, F_OK));
    /* A picture's file: back as it went, row by row whatever the stride, and refused when it is not one. */
    uint16_t pixels[3 * 5];
    for (int i = 0; i < 15; i++)
        pixels[i] = (uint16_t)(i * 1000);
    char file[640];
    assert(playlist_art_path(9000, file, sizeof(file)) && playlist_art_write(file, pixels, 3, 5));
    int side = 0;
    uint16_t *back = playlist_art_read(file, &side);
    assert(back && side == 3 && back[0] == 0 && back[2] == 2000 && back[3] == 5000 && back[8] == 12000);
    free(back);
    assert(!playlist_art_write(file, pixels, 1, 5) && !playlist_art_write(file, pixels, 3, 2) && !playlist_art_write(file, NULL, 3, 3));
    truncate(file, 12);
    assert(!playlist_art_read(file, &side));
    put_text("not-a-picture", "this is not a picture at all");
    path_in(file, sizeof(file), "not-a-picture");
    assert(!playlist_art_read(file, &side) && !playlist_art_read("/nonexistent", &side));
#ifdef OASIS_SONIX_COVERS
    for (int i = 1; i < argc; i++)
        check_made(argv[i]);
#else
    (void)argc, (void)argv;
#endif
    char clean[128];
    snprintf(clean, sizeof(clean), "rm -rf %s", dir);
    assert(!system(clean));
    puts("playlist art: all as it should be");
    return 0;
}
