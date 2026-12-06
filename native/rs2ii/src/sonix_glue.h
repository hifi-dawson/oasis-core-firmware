#ifndef OASIS_SONIX_GLUE_H
#define OASIS_SONIX_GLUE_H
#include <stdbool.h>
/* The UI-thread side of the backend's notifications. Sonix build only. */
typedef void (*oasis_key_cb)(int gui_key);
typedef void (*oasis_text_cb)(const char *text);
typedef void (*oasis_volume_cb)(int percent);
bool oasis_glue_init(void);
void oasis_glue_handlers(oasis_key_cb key, oasis_text_cb popup, oasis_volume_cb volume);
/* Readable when a backend thread has posted work; run it with gui_post_service(). */
int oasis_post_fd(void);
void gui_post_service(void);
#endif
