/* What Oasis asks of Sonix's covers beyond Sonix's own calls (D468): cover_oasis.inc and albumart_oasis.inc, appended to
 * its cover.c and albumart.c as they are compiled (Makefile.sonix). */
#ifndef COVER_OASIS_H
#define COVER_OASIS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "src/gui/nowplaying/cover.h"

/* The folder albumart_beside() read last, all 0 before the first: not read again for the next song in it, as thousands may
 * be loose in one (D469). Let go of when a look is over. */
typedef struct {
    char *path, *shared; /* `shared`: the picture of every song in it that has none named after it; NULL: none */
    char **images;
    int count;
} albumart_folder_t;
void albumart_folder_done(albumart_folder_t *folder);
/* The picture file beside a song that its cover is made from where the song has none in it: 1 and its path, 0 where
 * there is none, -1 where the folder cannot be read. */
int albumart_beside(const char *song, albumart_folder_t *folder, char *out, size_t size);
extern unsigned albumart_folder_reads; /* how many folders that has read, for the pass's line */
/* What the thumbnail cache has of a song's cover at `size`, without reading the picture: 1 it is there, 0 the song has
 * none, -1 nothing. */
int cover_thumb_has(const char *song, int size);
/* A song's cover at `size` made anew, whatever the cache has: 1 and the picture, 0 where the song has none, -1 where it
 * cannot be told (a picture that will not decode, a card that is out). The cache has it once it is put there: the picture,
 * or NULL for none; false where it has not taken it, as on a card with no room, and what it had is there still. */
int cover_thumb_again(const char *song, int size, cover_image_t *out);
bool cover_thumb_put(const char *song, int size, const cover_image_t *image);
/* A song's cover at `size` let go of by the cache. */
void cover_thumb_forget(const char *song, int size);
/* What stands for the song's file: another once it is written again. A cue sheet's track: the sheet's audio file. */
uint64_t cover_thumb_song(const char *song);
/* Noted in the cache beside a song's covers; all 0 and false where nothing is. */
typedef struct {
    uint64_t song;    /* the song's file they were made from (cover_thumb_song) */
    uint64_t picture; /* the picture file they were made with; 0: none */
    uint64_t failed;  /* they could not be made, and in which library then; 0: they were */
    uint64_t look;    /* the picture itself, by its pixels; 0: none */
    unsigned again;   /* how many times they have come out another picture than before under the same song */
} cover_note_t;
bool cover_noted(const char *song, cover_note_t *note);
void cover_note(const char *song, const cover_note_t *note);
#endif
