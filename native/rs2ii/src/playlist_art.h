/* What each playlist shows beside its name (D267): nothing, the cover of its first track's album, or a picture chosen
 * from the card. Kept by the playlist's name under Oasis's own folder, apart from the settings and the library, so a
 * firmware from before this reads what it always did and the choice follows the card:
 *
 *   .oasis/playlist-covers.txt     a line for each playlist not on the default: kind, picture, name, tabs between
 *   .oasis/playlist-covers/N.cover the picture, already its centre square at PLAYLIST_ART_SIZE, in the screen's RGB565
 *
 * A picture is decoded and cut once, when it is chosen. Showing it is a read of 131 KB, with no decoder, and it goes
 * through the same cache as the albums' covers. A number is never used twice, so a cover being shown is never the wrong
 * picture after another is chosen. Everything here but the _make and _load at the end works without Sonix or LVGL. */
#ifndef OASIS_PLAYLIST_ART_H
#define OASIS_PLAYLIST_ART_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The numbers are in the file: new ones go at the end. A playlist with no line has the default, what every playlist
 * showed before there was a choice. */
enum { PLAYLIST_COVER_NONE, PLAYLIST_COVER_FIRST, PLAYLIST_COVER_IMAGE, PLAYLIST_COVER_KINDS };
#define PLAYLIST_COVER_DEFAULT PLAYLIST_COVER_FIRST
/* As large as a thumbnail is kept (THUMB_MAX in lib_sonix.c): more than the largest place one is shown, Home's 206. */
#define PLAYLIST_ART_SIZE 256

/* Reads the list under data_dir; "" or NULL keeps it in memory only. Any earlier list is let go. */
void playlist_art_open(const char *data_dir);
int playlist_art_kind(const char *name);
unsigned playlist_art_picture(const char *name); /* 0 with none */
/* No cover or the first track's: a picture it had is deleted. False if that could not be kept. */
bool playlist_art_set(const char *name, int kind);
bool playlist_art_set_picture(const char *name, unsigned picture);
unsigned playlist_art_next(void); /* a number no picture has had */
/* The playlist renamed, gone, or all of them gone (with its picture or theirs). */
void playlist_art_rename(const char *from, const char *to);
void playlist_art_forget(const char *name);
void playlist_art_clear(void);
bool playlist_art_path(unsigned picture, char *out, size_t size);

/* A picture's file: 8 bytes of head, then side * side pixels. Written whole or not at all. stride is in pixels. */
bool playlist_art_write(const char *path, const uint16_t *pixels, int side, int stride);
uint16_t *playlist_art_read(const char *path, int *side); /* malloc'd; NULL if it is not one */

/* And with Sonix's cover.h, where cover_image_t is (lib_sonix.c, and only there, as ui.c has names of its own like it):
 *   bool playlist_art_make(const char *image, const char *out);
 *     A JPEG or PNG made into a picture's file. Slow: not on the interface's thread. Refused when the file is larger
 *     than a third of the memory free, as reading it in whole could then take what the music needs.
 *   bool playlist_art_load(const char *path, int size, cover_image_t *out);
 *     A picture's file at the size a tile wants, as the covers of albums come. */
#endif
