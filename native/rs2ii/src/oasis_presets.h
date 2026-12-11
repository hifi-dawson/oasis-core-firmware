/* Equalizer presets in DAP sync (D362), the player's half: the user's own parametric (PEQ) and graphic equalizer
 * presets go to the computer with the listening snapshot, and the computer's agreed list comes back and is written into
 * the player's own folders. The computer does all the merging; this side only reports and applies. The files are those
 * of the shared spec (sync-spec/README.md, "Equalizer presets"):
 *
 *   <card>/.oasis/sync/<player ID>-presets.json          this player's user presets, as text, and its limits
 *   <card>/.oasis/sync/<player ID>-presets-took-in.txt   the presets.json last taken in (its "written")
 *   <card>/.oasis-sync/presets.json                      the computer's agreed list and what to delete (read only)
 *
 * The presets themselves are files in Oasis's own folder, each kept as it comes:
 *
 *   <card>/.oasis/PEQ/<name>.txt   a parametric preset, Equalizer APO text, read by Sonix's engine (D79)
 *   <card>/.oasis/EQ/<name>.txt    a graphic one, the one-line "GraphicEQ: 31 0; 63 2; ..." (D363), read and written
 *                                  here: the Equalizer's own presets, its import and its export. The old
 *                                  .oasis/.local/eq/<name>.ini of Sonix's (D78) are moved there once.
 *
 * Nothing here plays: the backend applies what a graphic preset reads as. Paths are from the card's root for the sync,
 * and from Oasis's folder on it (<card>/.oasis, "data") for the graphic presets. */
#ifndef OASIS_PRESETS_H
#define OASIS_PRESETS_H
#include <stdbool.h>
#include <stddef.h>

/* What this player plays, as its presets file says it (the spec's "limits"). */
#define OASIS_PRESETS_PEQ_FILTERS 10
#define OASIS_PRESETS_BANDS 10
extern const int OASIS_PRESETS_GRAPHIC_BANDS[OASIS_PRESETS_BANDS]; /* 31, 63, 125 ... 16000 Hz */
#define OASIS_PRESETS_GRAPHIC_STEP 1                                /* whole dB */
#define OASIS_PRESETS_GAIN_MAX 12                                   /* dB either way */

/* What is passed over (the spec's take-in rules). */
#define OASIS_PRESETS_FILE_MAX (1024 * 1024) /* presets.json */
#define OASIS_PRESETS_COUNT_MAX 512          /* presets in it; and of each kind in this player's file and lists */
#define OASIS_PRESETS_TEXT_MAX (64 * 1024)   /* one preset's text */
#define OASIS_PRESETS_NAME 104               /* room for a name of 100 bytes */

/* Writes <id>-presets.json: every user preset in the two folders (names that are their own safe name, texts that are
 * UTF-8 and no longer than OASIS_PRESETS_TEXT_MAX), each file's text as it is, named as the Presets pages show it (the
 * file's name less ".txt" and AutoEq's " ParametricEQ" or " GraphicEQ"; of two files of one shown name in any case, the
 * first the page lists), with "tookIn" from
 * <id>-presets-took-in.txt. To a ".part" first, then renamed into place. now: seconds since the epoch. */
bool oasis_presets_write(const char *card, const char *player_id, const char *model, long long now);

/* Takes in .oasis-sync/presets.json once per "written", and only when its "player" is player_id: each preset's text
 * written as it is into its folder as <name>.txt (the file listed under that name's key replaced, in another case or
 * with AutoEq's suffix), each "removed" one's listed file deleted, any
 * other left alone; then notes it as taken in and writes <id>-presets.json again. Returns 1 when taken in now, 0 when it
 * was taken in before, -1 when there is none, it isn't this player's, or it is passed over (unreadable, over 1 MiB,
 * over 512 presets). written, removed and passed (any may be NULL): how many presets were written, deleted and passed
 * over. */
int oasis_presets_take_in(const char *card, const char *player_id, const char *model, long long now, int *written,
                          int *removed, int *passed);

/* A name this player takes as it is: the spec's safe name of itself (no / \ : * ? " < > | or control character, no
 * space at either end, not empty), UTF-8, at most 100 bytes (Sonix's limit, which is also never over 100 characters),
 * and not starting with "." (the engine's lists leave those out). */
bool oasis_presets_name_ok(const char *name);
/* A name typed on the player made its own safe name where that only tidies it (the user, 2026-12-10): spaces taken
 * from both ends and a "." first made "-", in place, so a preset saved here is never left out of a sync. Any other
 * character the safe name would change is left, for the save to refuse. Inline, as the interface uses it with no more
 * of this file. */
static inline void oasis_presets_tidy_name(char *name) {
    if (!name)
        return;
    size_t start = 0, n = 0;
    while (name[start] == ' ')
        start++;
    while (name[start + n])
        n++;
    while (n && name[start + n - 1] == ' ')
        n--;
    for (size_t i = 0; i < n; i++)
        name[i] = name[start + i];
    name[n] = 0;
    if (name[0] == '.')
        name[0] = '-';
}
/* Two names with the same key: the same once lowercased (ASCII, Latin-1, Latin Extended-A, Greek and Cyrillic). */
bool oasis_presets_same_key(const char *a, const char *b);

/* The graphic equalizer's text form, "GraphicEQ: 31 0; 63 1.5; ...", read onto bands (Hz, n of them, rising) at step
 * (dB, 0 for any value) by the spec's one rule. No more points than bands: each band takes the point nearest it within a
 * ratio of 1.12. More (a curve): each band takes the curve at it, interpolated on a log-frequency scale. gains has n;
 * left_out (when not NULL) the frequencies of the points left out whose gain isn't 0, at most left_max, their count in
 * *left_n. False when there is no GraphicEQ line. */
bool oasis_presets_graphic_read(const char *text, const int *bands, int n, double step, double *gains, double *left_out,
                                int *left_n, int left_max);
/* The same, and what the reading changed: clamped (when not NULL) the frequencies of the bands held to 12 dB, at most n,
 * their count in *clamped_n; *rounded, a value the step changed. */
typedef struct {
    double left_out[32];
    int left_n; /* how many there were in all, which may be more than were kept */
    double clamped[32];
    int clamped_n;
    bool rounded;
} OasisGraphicReading;
bool oasis_presets_graphic_import(const char *text, const int *bands, int n, double step, double *gains,
                                  OasisGraphicReading *what);
/* Written: frequencies whole, gains the shortest decimal with a "." ("0", never "-0"). False when out is too small. */
bool oasis_presets_graphic_text(const int *bands, const double *gains, int n, char *out, size_t size);

/* ---- The Equalizer's own presets, files in <data>/EQ (D363) ---- */

/* The old .local/eq/<name>.ini moved into <data>/EQ as GraphicEQ text, once: each one renamed <name>.ini.migrated, a
 * preset already there under its name left as it is. Returns how many were moved. */
int oasis_presets_eq_migrate(const char *data);
/* Its presets' names: the .txt files in <data>/EQ but dot files, at most OASIS_PRESETS_COUNT_MAX read, in order without
 * case, the first max put in names. Returns how many were put there. */
int oasis_presets_eq_list(const char *data, char (*names)[OASIS_PRESETS_NAME], int max);
/* A preset read at the engine's whole dB onto its ten bands (gains), the file left as it is; what the reading changed in
 * *what (may be NULL). False when it can't be read or has no GraphicEQ line. */
bool oasis_presets_eq_load(const char *data, const char *name, int *gains, OasisGraphicReading *what);
/* The ten bands written as <data>/EQ/<name>.txt, one GraphicEQ line (one of the name in another case replaced). */
bool oasis_presets_eq_save(const char *data, const char *name, const int *gains);
bool oasis_presets_eq_delete(const char *data, const char *name);

/* A parametric preset's file read as the engine reads it (Sonix's peq_read_apo): used, the filters it plays (at most
 * OASIS_PRESETS_PEQ_FILTERS); total, the filters in the file, those that could not come along included. False when
 * it can't be read. */
bool oasis_presets_peq_filters(const char *path, int *used, int *total);

#endif
