#ifndef OASIS_RG_H
#define OASIS_RG_H
/* Replay gain measured on the player, for the tracks whose tags have none (D148, D149). */
#include <stdbool.h>
#include "lib.h"

/* The store beside the library, read now; the pass that fills it in its own thread. */
void rg_start(const char *data_dir);
/* Reading tags, measuring or writing, so the card is in use: standby waits (D63). */
bool rg_busy(void);
void rg_state(LibRg *out);
/* A rescan, LIB_RG_MISSING or LIB_RG_EVERYTHING, begun at once; LIB_RG_NONE stops one. */
void rg_rescan(int kind);
/* What was measured for a file, for its details: false with nothing measured, or the file
 * changed since. over: used in place of the tags' own (Measure everything); written: in the file's
 * tags now. Album false for a track no album holds. */
typedef struct {
    bool album, over, written;
    float tg, tp, ag, ap;
} RgFigures;
bool rg_figures(const char *path, RgFigures *out);
/* --rg-measure FILE...: each one measured as the pass would, with what its tags say, and
 * the lot as an album. For checking the figures and the speed on the player itself. */
int rg_measure_command(int count, char **files);
/* --rg-tag-test FILE...: copies only (a path with /rg-test/ in it): measured, the figures written
 * in, read back by Sonix's own reader and measured again, so the audio is shown untouched. */
int rg_tag_test_command(int count, char **files);
#endif
