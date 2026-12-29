/* The cover a phone sends over AirPlay (D496): a picture file, made into the picture on the page off the interface
 * thread, one at a time. Everything here is the interface thread's to call. */
#ifndef OASIS_PHONE_COVER_H
#define OASIS_PHONE_COVER_H
#include "lvgl.h"

/* The picture for `cover`, the number its file has at `path` (0 for none), `side` across. What was there before stays
 * until it is ready, NULL while there was nothing, or where the file is no picture. Good until this is asked for another
 * and phone_cover_rest() has been called after that: a page drawn with it can be let go first. */
const lv_image_dsc_t *phone_cover(unsigned cover, const char *path, int side);
unsigned phone_cover_serial(void); /* moves when one is ready, or found not to be a picture */
void phone_cover_rest(void);       /* the one before is on no page now */
void phone_cover_release(void);    /* none is */
#endif
