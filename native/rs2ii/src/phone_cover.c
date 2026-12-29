#include "phone_cover.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/gui/nowplaying/cover.h"
#include "src/gui/shell/gui.h"
#include "src/system/core/utils.h"

typedef struct {
    unsigned generation;
    char path[128];
    int side;
    cover_image_t image;
    bool ok;
} Job;
/* Two on the page, each at its own address: the one shown, and the one before it, which the page as last drawn still has
 * until the next has replaced it. Ready: made since, shown from the next time it is drawn. */
static cover_image_t slots[2], ready;
static int at; /* the one shown */
static bool has_ready;
static unsigned wanted, generation, serial;
static int wanted_side;
static bool making, asked_again; /* one at a time: a picture can take megabytes to make */
static char wanted_path[128];

static void make(void);
static void arrived(void *arg) {
    Job *job = arg;
    making = false;
    if (job->generation == generation) {
        cover_free(&ready);
        ready = job->image;
        has_ready = true;
        serial++;
    } else
        cover_free(&job->image);
    free(job);
    if (asked_again)
        make();
}
static void *worker(void *arg) {
    Job *job = arg;
    thread_be_background("phone cover");
    job->ok = cover_load_image_file(job->path, job->side, job->side, COVER_FIT_COVER, &job->image);
    if (!job->ok)
        memset(&job->image, 0, sizeof(job->image));
    if (!gui_post(arrived, job)) { /* nobody to hand it to */
        cover_free(&job->image);
        free(job);
    }
    return NULL;
}
static void make(void) {
    asked_again = making;
    if (making)
        return;
    Job *job = calloc(1, sizeof(*job));
    if (!job)
        return;
    job->generation = generation;
    job->side = wanted_side;
    snprintf(job->path, sizeof(job->path), "%s", wanted_path);
    pthread_t t;
    if (pthread_create(&t, NULL, worker, job))
        free(job);
    else {
        pthread_detach(t);
        making = true;
    }
}
static void replace(cover_image_t with) {
    if (slots[at].pixels)
        at = !at;
    cover_free(&slots[at]);
    slots[at] = with;
}
const lv_image_dsc_t *phone_cover(unsigned cover, const char *path, int side) {
    if (cover != wanted || (cover && side != wanted_side)) {
        wanted = cover;
        wanted_side = side;
        snprintf(wanted_path, sizeof(wanted_path), "%s", path);
        generation++;
        cover_free(&ready);
        has_ready = asked_again = false;
        if (cover)
            make();
        else
            replace((cover_image_t){0});
    }
    if (has_ready) {
        replace(ready);
        memset(&ready, 0, sizeof(ready));
        has_ready = false;
    }
    return slots[at].pixels ? &slots[at].dsc : NULL;
}
unsigned phone_cover_serial(void) { return serial; }
void phone_cover_rest(void) { cover_free(&slots[!at]); }
void phone_cover_release(void) {
    if (wanted)
        generation++;
    wanted = 0;
    has_ready = asked_again = false;
    cover_free(&ready);
    cover_free(&slots[0]);
    cover_free(&slots[1]);
}
