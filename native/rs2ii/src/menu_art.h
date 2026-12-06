/* What goes behind the menu when the wall's album is large (D123): one picture, made once per album,
 * that then only has to move with the album. */
#ifndef MENU_ART_H
#define MENU_ART_H
#include <stdbool.h>
#include <stdint.h>
#include "lvgl/lvgl.h"
/* From a cover in RGB565. Its width is left + travel: to the left of the cover there is nothing to
 * show, so the cover is mirrored there and joins itself at the menu's edge. Frosted is blurred and
 * dimmed towards the page, with its highlights held down so that the words stay readable on a white
 * cover; otherwise it is the cover as it is under a heavier veil. False when there is no memory. */
bool menu_art_make(lv_image_dsc_t *out, const lv_image_dsc_t *cover, int left, int travel, bool frosted,
                   uint32_t page, bool light_page);
void menu_art_free(lv_image_dsc_t *image);
#endif
