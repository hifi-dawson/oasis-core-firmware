#ifndef OASIS_SAME_SONG_H
#define OASIS_SAME_SONG_H
/* The same song on another album (D461): title and artist alike, with capitals, accents, spaces, marks and guest credits
 * set aside. Any other word makes another version: "Crazy" is not "Crazy (Live)", nor its remaster. Every Oasis Core
 * product goes by the same list of cases, tests/same-song.tsv; tools/same-song-test.c tries it here. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The song as it is compared, a number for each: 0 for a track never taken for another's song, one with no title, or
 * with no artist but "Unknown Artist" or "Various Artists". By album artist, a compilation's Various Artists says
 * nothing of the song, so the track's own artist stands in for it. Where either is missing the other is used. */
uint64_t same_song_key(const char *title, const char *artist, const char *album_artist, bool by_album_artist);

/* same_song_db.c, on the library at db_file: which of these tracks a playlist hasn't, and which of those are songs it
 * has from another album. The playlist is read once, however many are going in. */
enum { SONG_THERE, SONG_NEW, SONG_SAME }; /* the track itself is there; it isn't; it isn't, but its song is */
typedef struct {
    int fresh, same;          /* how many are not there themselves, and how many of those are the same songs */
    char title[200];          /* the first fresh track's */
    char album[200];          /* of the track there that is the first same song; empty where it has none */
} SongsFound;
/* what[i] says paths[i]; a path given twice is SONG_THERE the second time. false when the library could not be read. */
bool same_songs_in(const char *db_file, const char *playlist, char *const *paths, int count, bool by_album_artist,
                   uint8_t *what, SongsFound *found);
#endif
