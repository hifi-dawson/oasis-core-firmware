/* The RS2 II's two volume laws (Sonix's darwinvol.c, D357), without a player: the conversion of saved levels
 * between them, the 1.3 law against HiBy's own tables, what is shown while a DoP stream plays, the trim's easing,
 * and the conversion of a stand-in config as a start does it, with a card topping at 52 and one at 100.
 *
 *   gcc -I SONIX tools/volume-law-test.c SONIX/src/system/audio/darwinvol.c SONIX/src/system/core/config.c -lm
 *   volume-law-test DIR            the checks, with a stand-in config written in DIR
 *   volume-law-test --dump         the law as compiled, for tools/volume-law-check.py to hold against HiBy's files
 */
#include "src/system/audio/darwinvol.h"
#include "src/system/core/config.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(cond, ...)                                                                                               \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            failures++;                                                                                                \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                                       \
            fprintf(stderr, __VA_ARGS__);                                                                              \
            fputc('\n', stderr);                                                                                       \
        }                                                                                                              \
    } while (0)

#define HALF DARWIN_SCALE_HALF
#define FINE DARWIN_SCALE_FINE

static void dump(void) {
    darwin_volume_set_top(DARWIN_TOP_FINE);
    for (int v = 0; v <= 100; v++)
        printf("volume %d chip %ld trim %d db10 %d\n", v, darwin_volume_chip(v), darwin_volume_trim_db10(v),
               darwin_volume_db10(FINE, v));
    for (int p = 0; p <= 100; p++)
        printf("half %d db10 %d\n", p, darwin_volume_db10(HALF, p));
}

/* Every one of the 50 old levels, both ways: the same dB each way, never louder. */
static void conversions(void) {
    int exact = 0;
    for (int raw = 0; raw <= 50; raw++) {
        int old = raw * 2, level = darwin_volume_db10(HALF, old);
        int fine = darwin_volume_convert(HALF, FINE, old);
        CHECK(darwin_volume_db10(FINE, fine) == level, "old %d (%d) -> new %d (%d)", raw, level, fine,
              darwin_volume_db10(FINE, fine));
        int back = darwin_volume_convert(FINE, HALF, fine);
        CHECK(back == old, "old %d -> new %d -> old percent %d", raw, fine, back);
        exact += darwin_volume_db10(FINE, fine) == level && back == old;
        if (raw == 39)
            CHECK(fine == 68 && level == -220, "old 39 is -22 dB and new 68 (got %d, %d)", fine, level);
    }
    CHECK(exact == 51, "%d of 51 old levels (0 and 1..50) exact both ways", exact);
    /* Odd percents, as a 1.2 build could save from a slider: the index they wrote, the same dB. */
    for (int p = 0; p <= 100; p++) {
        int fine = darwin_volume_convert(HALF, FINE, p);
        CHECK(darwin_volume_db10(FINE, fine) == darwin_volume_db10(HALF, p), "percent %d", p);
    }
    /* Every new volume back to the old law: never louder, and the loudest old level that is not. */
    for (int v = 0; v <= 100; v++) {
        int old = darwin_volume_convert(FINE, HALF, v), level = darwin_volume_db10(FINE, v);
        CHECK(darwin_volume_db10(HALF, old) <= level, "new %d -> old %d is louder", v, old);
        CHECK(old % 2 == 0, "new %d -> odd old percent %d", v, old);
        if (old < 100)
            CHECK(darwin_volume_db10(HALF, old + 2) > level, "new %d -> old %d: a louder one would do", v, old);
    }
    /* Out of range in, in range out, never louder than the top. */
    CHECK(darwin_volume_convert(HALF, FINE, 250) == 100 && darwin_volume_convert(HALF, FINE, -5) == 0, "clamped");
    CHECK(darwin_volume_convert(FINE, FINE, 37) == 37 && darwin_volume_convert(HALF, HALF, 37) == 37, "same scale");
    printf("conversions: all 51 old levels exact both ways (old 39 = new 68), every new volume back never louder\n");
}

/* 1.3's law: monotonic, top 0 dB, the trim at most 1.5 dB, and what DoP plays shown truly. */
static void law(void) {
    darwin_volume_set_top(DARWIN_TOP_FINE);
    CHECK(darwin_volume_fine() && darwin_volume_scale() == FINE, "52 is the fine law");
    CHECK(darwin_volume_db10(FINE, 100) == 0 && darwin_volume_chip(100) == 52, "top is chip 52, 0 dB");
    CHECK(darwin_volume_db10(FINE, 0) == DARWIN_VOLUME_MUTE && darwin_volume_chip(0) == 0, "0 is the mute");
    CHECK(darwin_volume_db10(FINE, 1) == -1200, "1 is -120 dB");
    for (int v = 1; v < 100; v++)
        CHECK(darwin_volume_db10(FINE, v) < darwin_volume_db10(FINE, v + 1), "not rising at %d", v);
    for (int v = 0; v <= 100; v++) {
        int trim = darwin_volume_trim_db10(v);
        CHECK(trim <= 0 && trim >= -15 && trim % 5 == 0, "trim %d at %d", trim, v);
        int shown = darwin_volume_shown(v, true);
        CHECK(darwin_volume_trim_db10(shown) == 0 && darwin_volume_chip(shown) == darwin_volume_chip(v),
              "DoP at %d shown as %d", v, shown);
        CHECK(darwin_volume_shown(v, false) == v, "PCM at %d shown as itself", v);
        CHECK(shown >= v && shown - v <= 3, "DoP at %d shown as %d", v, shown);
    }
    CHECK(darwin_volume_limit_least() == 5 && darwin_volume_convert(HALF, FINE, 10) == 5, "the limit's floor");
    /* Anything but 52 is today's law, 100 (HiBy 1.2's card) and an unreadable card (-1) alike. */
    long tops[] = {100, 50, -1, 0, 53};
    for (size_t i = 0; i < sizeof(tops) / sizeof(tops[0]); i++) {
        darwin_volume_set_top(tops[i]);
        CHECK(!darwin_volume_fine() && darwin_volume_scale() == HALF, "top %ld is the 1.2 law", tops[i]);
        for (int p = 0; p <= 100; p++) {
            CHECK(darwin_volume_chip(p) == (p + 1) / 2 && darwin_volume_shown(p, false) == (p + 1) / 2 &&
                      darwin_volume_shown(p, true) == (p + 1) / 2 && darwin_volume_trim_db10(p) == 0,
                  "1.2 law at %d is not today's", p);
        }
        CHECK(darwin_volume_limit_least() == 10, "the 1.2 law's limit floor");
    }
    printf("law: rising from -120 dB to 0, trims 0 to -1.5 dB, DoP shown at its chip step; 100, 50, 53, 0 and an "
           "unread card all keep today's law\n");
}

/* The trim: unity left alone, a change eased over 5 ms in a straight line, then held. */
static void trim(void) {
    enum { RATE = 48000, FRAMES = 1000, EASE = RATE * 5 / 1000 };
    static int32_t buf[FRAMES * 2];
    darwin_trim_set_db10(0);
    for (int i = 0; i < FRAMES * 2; i++)
        buf[i] = 1 << 30;
    darwin_trim_apply_s32(buf, FRAMES * 2, 2, RATE);
    for (int i = 0; i < FRAMES * 2; i++)
        CHECK(buf[i] == 1 << 30, "unity touched sample %d", i);
    darwin_trim_set_db10(-10);
    darwin_trim_apply_s32(buf, FRAMES * 2, 2, RATE);
    int64_t want = ((int64_t)(1 << 30) * darwin_trim_q31(-10)) >> 31;
    for (int f = 1; f < FRAMES; f++) {
        CHECK(buf[2 * f] == buf[2 * f + 1], "channels apart at %d", f);
        if (f < EASE)
            CHECK(buf[2 * f] <= buf[2 * f - 2], "not falling at %d", f);
        else
            CHECK(buf[2 * f] == want, "frame %d is %d, not %lld", f, buf[2 * f], (long long)want);
    }
    CHECK(buf[0] < 1 << 30 && buf[2 * (EASE - 2)] > want, "eased over %d frames", EASE);
    /* the largest step of the ease is a small part of the whole 1 dB */
    int biggest = 0;
    for (int f = 1; f < EASE; f++)
        if (buf[2 * f - 2] - buf[2 * f] > biggest)
            biggest = buf[2 * f - 2] - buf[2 * f];
    CHECK(biggest * 100 < (1 << 30) - want, "a step of %d", biggest);
    /* and back to unity, after which samples are untouched again */
    darwin_trim_set_db10(0);
    for (int i = 0; i < FRAMES * 2; i++)
        buf[i] = 1 << 30;
    darwin_trim_apply_s32(buf, FRAMES * 2, 2, RATE);
    CHECK(buf[2 * (FRAMES - 1)] == 1 << 30, "back to unity");
    for (int i = 0; i < FRAMES * 2; i++)
        buf[i] = 1 << 30;
    darwin_trim_apply_s32(buf, FRAMES * 2, 2, RATE);
    CHECK(buf[0] == 1 << 30, "unity after the ease");
    static short s16[200];
    for (int i = 0; i < 200; i++)
        s16[i] = 20000;
    darwin_trim_set_db10(-15);
    darwin_trim_apply_s16(s16, 200, 2, 1); /* a rate so low the ease is one frame */
    CHECK(s16[198] == (short)((20000LL * darwin_trim_q31(-15)) >> 31), "16-bit at -1.5 dB");
    darwin_trim_set_db10(0);
    darwin_trim_apply_s16(s16, 200, 2, 1);
    printf("trim: unity untouched, 1 dB eased over %d frames at 48 kHz, largest step %d of %lld\n", EASE, biggest,
           (long long)((1 << 30) - want));
}

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}

/* A start, as Sonix's audio_init() does it: the config loaded, the card read, the levels settled once. */
static void start(const char *path, long top) {
    config_init(path);
    darwin_volume_set_top(top);
    darwin_volume_settle();
}

static void settle(const char *dir) {
    char path[512];
    snprintf(path, sizeof(path), "%s/config.ini", dir);
    /* A player's config as image 10 leaves it: the 3.5 mm at 78 (39 shown, -22 dB), the 4.4 mm at 77 (an odd one),
     * limits of 10 and 60, Volume at start 30, and USB-C and Bluetooth levels that do not go through the chip. */
    write_file(path, "[player]\nvolume=78\nvolume_balanced=77\nvolume_usb=64\nstart_volume=30\n"
                     "[audio]\nvolume_limit=1\nvolume_limit_phones=10\nvolume_limit_balanced=60\nvolume_limit_usb=70\n"
                     "[wireless]\nbt_volume=44\n");
    start(path, 100); /* image 10's card: nothing to do, nothing written */
    CHECK(config_get_int("player", "volume", -1) == 78 && config_get(  "audio", "volume_scale", NULL) == NULL,
          "image 10 changed the config");
    start(path, DARWIN_TOP_FINE); /* image 11's: converted by level, the scale written beside them */
    CHECK(config_get_int("audio", "volume_scale", -1) == 52, "scale not written");
    CHECK(config_get_int("player", "volume", -1) == 68, "3.5 mm 78 -> %ld", config_get_int("player", "volume", -1));
    CHECK(config_get_int("player", "volume_balanced", -1) == 68, "4.4 mm 77 -> %ld",
          config_get_int("player", "volume_balanced", -1));
    CHECK(config_get_int("audio", "volume_limit_phones", -1) == 5, "limit 10 -> %ld",
          config_get_int("audio", "volume_limit_phones", -1));
    CHECK(config_get_int("audio", "volume_limit_balanced", -1) == 55, "limit 60 (raw 30, -40 dB) -> %ld",
          config_get_int("audio", "volume_limit_balanced", -1));
    CHECK(config_get_int("player", "start_volume", -1) == 30, "start 30 (raw 15, -70 dB) -> %ld",
          config_get_int("player", "start_volume", -1));
    CHECK(config_get_int("player", "volume_usb", -1) == 64 && config_get_int("audio", "volume_limit_usb", -1) == 70 &&
              config_get_int("wireless", "bt_volume", -1) == 44 && config_get_int("audio", "volume_limit", -1) == 1,
          "a level off the chip, or the limit's switch, moved");
    start(path, DARWIN_TOP_FINE); /* a second start converts nothing again */
    CHECK(config_get_int("player", "volume", -1) == 68 && config_get_int("audio", "volume_limit_phones", -1) == 5,
          "converted twice");
    /* A level moved on image 11, then image 10 again: back by level, the in-between one down. */
    config_set_int("player", "volume", 69); /* -21 dB: between old 39 (-22) and 40 (-20) */
    config_save();
    start(path, 100);
    CHECK(config_get_int("audio", "volume_scale", -1) == 50, "scale not written back");
    CHECK(config_get_int("player", "volume", -1) == 78, "new 69 -> old %ld, not 78 (raw 39, -22 dB)",
          config_get_int("player", "volume", -1));
    CHECK(config_get_int("player", "volume_balanced", -1) == 78 && config_get_int("audio", "volume_limit_phones", -1) == 10 &&
              config_get_int("audio", "volume_limit_balanced", -1) == 60 && config_get_int("player", "start_volume", -1) == 30,
          "not back where they were");
    /* A scale this build does not know: left alone. */
    config_set_int("audio", "volume_scale", 77);
    config_save();
    start(path, DARWIN_TOP_FINE);
    CHECK(config_get_int("player", "volume", -1) == 78 && config_get_int("audio", "volume_scale", -1) == 77,
          "an unknown scale was converted");
    /* Keys never saved stay unsaved; start_volume 0 ("last used") stays 0. */
    write_file(path, "[player]\nstart_volume=0\n");
    start(path, DARWIN_TOP_FINE);
    CHECK(config_get_int("player", "start_volume", -1) == 0 && !config_get("player", "volume", NULL) &&
              config_get_int("audio", "volume_scale", -1) == 52,
          "a missing level was made up, or Last used moved");
    printf("settle: a stand-in config at 100, at 52, at 52 again, back at 100 and with an unknown scale\n");
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--dump")) {
        dump();
        return 0;
    }
    if (argc != 2) {
        fprintf(stderr, "usage: %s DIR | --dump\n", argv[0]);
        return 2;
    }
    conversions();
    law();
    trim();
    settle(argv[1]);
    if (failures) {
        printf("volume-law-test: %d failed\n", failures);
        return 1;
    }
    printf("volume-law-test: passed\n");
    return 0;
}
