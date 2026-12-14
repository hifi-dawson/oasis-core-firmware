/* Which way out the volume, its limit and its saved level are for (D389). */
#ifndef OASIS_VOLUME_OUTPUT_H
#define OASIS_VOLUME_OUTPUT_H
#include <stdbool.h>
/* The levels kept for each way out handed to the engine, and the way out in use chosen: the level to start at. Alone, a
 * Volume at start the listener has set is that of each (D168, D392). */
int volume_output_start(bool alone);
/* Looked at once a second: the volume moved to the way out in use. True when it has changed. */
bool volume_output_follow(void);
#endif
