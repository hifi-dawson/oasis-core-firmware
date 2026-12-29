/* The cover a phone sends, made off the interface thread (D496): phone_cover.c with a made-up decoder that can be held
 * up, on the interface's own queue. Built and run by tools/asan-check.sh. */
#include "phone_cover.h"
#include "src/gui/nowplaying/cover.h"
#include "src/gui/shell/gui.h"
#include "src/system/core/utils.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static _Atomic int checks;
#define CHECK(what)                                                                                                    \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(what)) {                                                                                                 \
            printf("phone-cover-test: line %d: %s\n", __LINE__, #what);                                                \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

static pthread_mutex_t bench = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t moved = PTHREAD_COND_INITIALIZER;
static pthread_t interface;
static int allowed, made, making, most_at_once; /* how many the decoder may finish, has, has in hand, ever had */
static char file[32];                           /* what is at the path now: its first letter fills the picture */
void thread_be_background(const char *name) { (void)name; }
bool cover_load_image_file(const char *path, int w, int h, cover_fit_t fit, cover_image_t *out) {
    CHECK(!pthread_equal(pthread_self(), interface) && !strcmp(path, "/tmp/x") && fit == COVER_FIT_COVER);
    pthread_mutex_lock(&bench);
    if (++making > most_at_once)
        most_at_once = making;
    while (!allowed)
        pthread_cond_wait(&moved, &bench);
    allowed--;
    char is = file[0];
    making--;
    pthread_mutex_unlock(&bench);
    memset(out, 0, sizeof(*out));
    if (is != '-') {
        out->pixels = malloc((size_t)w * h * 2);
        memset(out->pixels, is, (size_t)w * h * 2);
        out->dsc.header.w = (uint32_t)w, out->dsc.header.h = (uint32_t)h, out->dsc.data = out->pixels;
    }
    return is != '-';
}
void cover_free(cover_image_t *c) { free(c->pixels); memset(c, 0, sizeof(*c)); }
static struct { void (*cb)(void *); void *arg; } queue[8];
static int queued;
static bool closed;
bool gui_post(void (*cb)(void *), void *arg) {
    pthread_mutex_lock(&bench);
    bool took = !closed;
    if (took)
        queue[queued].cb = cb, queue[queued++].arg = arg;
    made++;
    pthread_cond_broadcast(&moved);
    pthread_mutex_unlock(&bench);
    return took;
}
static void lets(int n) { /* the decoder finishes n more, and the interface hears of each */
    pthread_mutex_lock(&bench);
    int until = made + n;
    allowed += n;
    pthread_cond_broadcast(&moved);
    while (made < until)
        pthread_cond_wait(&moved, &bench);
    int have = queued;
    queued = 0;
    pthread_mutex_unlock(&bench);
    for (int i = 0; i < have; i++)
        queue[i].cb(queue[i].arg);
}
static bool shows(const lv_image_dsc_t *image, char what, int side) {
    return image && (int)image->header.w == side && ((const char *)image->data)[side * side * 2 - 1] == what;
}
static void at_path(const char *what) { pthread_mutex_lock(&bench); strcpy(file, what); pthread_mutex_unlock(&bench); }
#define NOW(n) phone_cover(n, "/tmp/x", 80)

int main(void) {
    interface = pthread_self();
    CHECK(!NOW(0));
    /* The first: nothing until it is ready. */
    at_path("a");
    unsigned serial = phone_cover_serial();
    CHECK(!NOW(1) && !NOW(1) && phone_cover_serial() == serial);
    lets(1);
    CHECK(phone_cover_serial() != serial && shows(NOW(1), 'a', 80));
    /* The next: the one before stays meanwhile, and is still good once the new one has been asked for. */
    const lv_image_dsc_t *before = NOW(1);
    at_path("b");
    CHECK(shows(NOW(2), 'a', 80));
    lets(1);
    CHECK(shows(before, 'a', 80));
    const lv_image_dsc_t *after = NOW(2);
    CHECK(shows(after, 'b', 80) && shows(before, 'a', 80));
    phone_cover_rest();
    CHECK(shows(NOW(2), 'b', 80));
    /* Skipping through several: one is made at a time, and only the first and the last. */
    int so_far = made;
    at_path("c");
    CHECK(shows(NOW(3), 'b', 80) && shows(NOW(4), 'b', 80) && shows(NOW(5), 'b', 80));
    at_path("e");
    lets(1);
    CHECK(shows(NOW(5), 'b', 80)); /* not one that was passed by */
    lets(1);
    CHECK(shows(NOW(5), 'e', 80) && made == so_far + 2 && most_at_once == 1);
    phone_cover_rest();
    /* None: gone at once, and one still being made for before does not come back. */
    at_path("f");
    CHECK(shows(NOW(6), 'e', 80) && !NOW(0));
    lets(1);
    CHECK(!NOW(0));
    phone_cover_rest();
    /* What is no picture: nothing, and it is not tried again. */
    at_path("-");
    so_far = made;
    serial = phone_cover_serial();
    CHECK(!NOW(7));
    lets(1);
    CHECK(!NOW(7) && !NOW(7) && phone_cover_serial() != serial);
    usleep(30000);
    CHECK(made == so_far + 1 && !making);
    /* Another size is another picture. */
    at_path("g");
    CHECK(!NOW(8));
    lets(1);
    CHECK(shows(NOW(8), 'g', 80) && shows(phone_cover(8, "/tmp/x", 60), 'g', 80));
    lets(1);
    CHECK(shows(phone_cover(8, "/tmp/x", 60), 'g', 60));
    /* The page left, with one being made; and back. */
    at_path("h");
    CHECK(NOW(9));
    phone_cover_release();
    lets(1);
    CHECK(!NOW(9)); /* made afresh */
    lets(1);
    CHECK(shows(NOW(9), 'h', 80));
    phone_cover_release();
    /* The interface closing: nobody to hand it to. */
    CHECK(!NOW(10));
    pthread_mutex_lock(&bench);
    closed = true;
    pthread_mutex_unlock(&bench);
    lets(1);
    printf("phone-cover-test: %d checks passed\n", checks);
    return 0;
}
