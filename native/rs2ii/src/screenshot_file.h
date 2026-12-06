#ifndef OASIS_SCREENSHOT_FILE_H
#define OASIS_SCREENSHOT_FILE_H
#include <stdbool.h>
/* What is on the screen, as a PNG in `folder` (D115). The frame is copied here and the file is
 * written on a thread of its own, so nothing stops. False if there was no taking it. */
bool screenshot_file_take(const char *folder);
#endif
