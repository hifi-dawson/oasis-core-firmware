#ifndef OASIS_LIB_TOOLS_H
#define OASIS_LIB_TOOLS_H
/* Statistics and Duplicates (D291): what the library holds, and the tracks in it more than once, as the Mac,
 * Windows and the Launcher show them. lib_tools.c names, counts and groups; lib_tools_db.c reads Sonix's library
 * database, off the interface's thread. tools/lib-tools-test.c tries both on a made-up database. */
#include <stdbool.h>
#include <stddef.h>

/* The format codes of Sonix's MEDIA_TABLE (its library.c). */
enum { TOOLS_WAV, TOOLS_MP3, TOOLS_FLAC, TOOLS_OGG, TOOLS_DSD, TOOLS_AAC, TOOLS_OPUS, TOOLS_WAVPACK, TOOLS_ALAC, TOOLS_APE };

#define TOOLS_TALLIES 10 /* kinds kept of each; past them, "Other" */
typedef struct {
    char name[24];   /* in English: the interface puts it into its language */
    int count;       /* tracks */
    long long order; /* rates: by rate, DSD after PCM, "Not known" last */
} ToolsTally;
typedef struct {
    int tracks, files; /* a cue sheet's tracks are one file */
    long long bytes;
    ToolsTally formats[TOOLS_TALLIES], rates[TOOLS_TALLIES], depths[TOOLS_TALLIES];
    int format_kinds, rate_kinds, depth_kinds;
    int checked, missing; /* files looked for on the card so far, and those not there */
} ToolsStats;

const char *tools_format_name(int code, const char *path);
/* "44.1 kHz", "DSD64", "Not known" (MP3, Ogg, Opus and WavPack, whose rate a scan does not read); order sorts them. */
void tools_rate_name(int code, int rate, char *out, size_t size, long long *order);
/* "24-bit", "1-bit (DSD)", "Lossy", "Not known". */
void tools_depth_name(int code, int bits, char *out, size_t size);
/* One copy in a line: "FLAC · 24-bit · 96 kHz", "MP3". */
void tools_copy_format(int code, const char *path, int rate, int bits, char *out, size_t size);
/* A track counted under each heading; then each heading's largest first (rates in rate order). */
void tools_count(ToolsStats *s, int code, const char *path, int rate, int bits);
void tools_sort(ToolsStats *s);
/* A title or a name as copies are compared: case, Latin accents, spaces and marks aside. */
void tools_fold(const char *text, char *out, size_t size);

typedef struct {
    char *path; /* full, as the library has it */
    char *title, *artist;
    char *key; /* the folded title and artist */
    int code, rate, bits;
    long long bytes;
    int seconds; /* -1: not known */
    int group;   /* -1: in none */
    int copies;  /* in its group */
} ToolsCopy;
/* Copies of the same track side by side: the same title and artist, folded, and lengths within 2 s of each other,
 * asked of seconds_of only for those that share a title and artist. Group 0 has the most copies; those in no group
 * come after the groups. How many groups, -1 when stop was set. */
int tools_group(ToolsCopy *c, int n, int (*seconds_of)(const char *path, void *user), void *user, volatile const bool *stop);
void tools_copies_free(ToolsCopy *c, int n);

/* lib_tools_db.c, on the library at db_file. Statistics: counted, then each file looked for, progress told after
 * every hundred (and at the end); false when the library could not be read or stop was set. */
bool tools_db_stats(const char *db_file, ToolsStats *out, void (*progress)(const ToolsStats *now, void *user), void *user,
                    volatile const bool *stop);
/* Every track, for tools_group: how many, -1 when the library could not be read. */
int tools_db_copies(const char *db_file, ToolsCopy **out);
#endif
