/* What plays, moved to the way out in use as it changes (D485). */
#ifndef OASIS_OUTPUT_FOLLOW_H
#define OASIS_OUTPUT_FOLLOW_H
#include <stdbool.h>
/* Looked at once a second, on the interface's thread. True when the volume has moved to another way out. */
bool output_follow(void);
#endif
