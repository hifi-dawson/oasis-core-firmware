/* What organize_start() (src/organize_start.c, D431) asks of Sonix, answered for tools/settings-list.sh as a player with
 * no settings yet has it: nothing chosen, and each thing it then sets put in the demo's library, so that the list gives
 * a new setup's Organize by the release's own code. */
#include "lib.h"
#include "src/system/core/config.h"
#include "src/system/library/library.h"
#include "src/system/library/metadata.h"
#include <stddef.h>

const char *config_get(const char *section, const char *key, const char *fallback) {
    (void)section;
    (void)key;
    return fallback;
}
const char *config_path(void) { return NULL; } /* no list of names beside the settings */
void library_set_split_artists(bool on) { lib->organize_set(LIB_ORG_SPLIT_ARTISTS, on); }
void library_set_split_genres(bool on) { lib->organize_set(LIB_ORG_SPLIT_GENRES, on); }
void metadata_set_track_artist(bool on) { lib->organize_set(LIB_ORG_TRACK_ARTIST, on); }
void library_set_genre_separators(unsigned separators) { lib->separators_set(true, separators); }
void library_set_artist_exceptions(const char *const *names, int count) { lib->unsplit_set(names, count); }
