/* How a new setup files the library (D431). See organize_start.h. Sonix files by its own settings, whose defaults split
 * nothing: each choice is written down as if made, so the first scan goes by it and a later start finds it. The marks an
 * artist is split at (; / & and feat) and Split album artists and Join albums (off) are Sonix's defaults already. */
#include "organize_start.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "src/system/core/config.h"
#include "src/system/library/library.h"
#include "src/system/library/metadata.h"

/* Names that hold a mark but are one artist: the other products' list, word for word. */
static const char *const WHOLE[] = {
    "AC/DC", "Simon & Garfunkel", "Earth, Wind & Fire", "Crosby, Stills, Nash & Young", "Emerson, Lake & Palmer",
    "Hall & Oates", "Florence + the Machine", "Mumford & Sons", "Of Monsters and Men", "Tyler, the Creator",
    "Iron & Wine", "Sly & the Family Stone", "Echo & the Bunnymen", "Siouxsie and the Banshees",
    "Belle and Sebastian", "Huey Lewis & the News", "Bob Marley & the Wailers", "Tom Petty and the Heartbreakers",
    "Kool & the Gang", "Peter, Paul and Mary", "Above & Beyond", "Nick Cave & the Bad Seeds",
    "Derek & the Dominos", "Mike + the Mechanics", "Chase & Status", "Years & Years"};

/* Whether a list of names is there already, beside the settings, where library.c keeps it. */
static bool names_there(void) {
    char path[512];
    const char *settings = config_path(), *slash = settings ? strrchr(settings, '/') : NULL;
    if (!slash)
        return false;
    snprintf(path, sizeof(path), "%.*s/artist_exceptions.txt", (int)(slash - settings), settings);
    return !access(path, F_OK);
}
void organize_start(void) {
    if (!config_get("library", "split_artists", NULL))
        library_set_split_artists(true);
    if (!config_get("library", "split_genres", NULL))
        library_set_split_genres(true);
    if (!config_get("library", "genre_separators", NULL))
        library_set_genre_separators(LIBRARY_SPLIT_SEMICOLON);
    if (!config_get("music", "track_artist", NULL))
        metadata_set_track_artist(true);
    if (!names_there())
        library_set_artist_exceptions(WHOLE, (int)(sizeof(WHOLE) / sizeof(WHOLE[0])));
}
