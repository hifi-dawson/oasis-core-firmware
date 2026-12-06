/* Host test of video podcast episodes' sound (D334), on Sonix's backend built for x86 as Makefile.sonix builds it, with
 * its three changes for them (the names its decoder takes, QuickTime's sound in its MP4 reader, and a show's folder
 * queueing them). tools/video-episode-test.sh makes the files with ffmpeg and runs it:
 *   video-episode-test <Podcast folder> <show folder> <video file> <the same sound alone, as .m4a> [cover: 0 or 1]
 * What it checks of the video file: Sonix names it an MP4 and reads it, with its picture and its sound, the sound from
 * its own track among the picture's interleaved chunks; its sound decodes to exactly the samples of the same sound
 * alone (the .m4a, copied out of it without re-encoding, which plays as any audio episode does); a seek lands where it
 * is asked to, as in the .m4a, at a few places; and its show's folder queues it with the episode beside it. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "podcast_index.h"
#include "src/system/decode/decode.h"
#include "src/system/decode/mp4.h"
#include "src/system/playback/playlist.h"

static int failures;
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", name);
    if (!ok)
        failures++;
}

/* Makefile.sonix's playlist.c asks Oasis this; lib_sonix.c answers it from the card's Podcast folder. */
static const char *podcast_root;
bool oasis_folder_plays(const char *folder, const char *name);
bool oasis_folder_plays(const char *folder, const char *name) { return podcast_index_folder_video(podcast_root, folder, name); }

/* A whole file's sound, as 16-bit samples, channels interleaved. */
static short *decode_all(const char *path, uint64_t *frames, int *channels, int *rate) {
    decoder_t *d = decoder_open(path, decode_detect_format(path));
    if (!d)
        return NULL;
    *channels = decoder_channels(d);
    *rate = decoder_sample_rate(d);
    uint64_t total = decoder_total_pcm_frames(d), got = 0, cap = total ? total + 4096 : 1 << 20;
    short *pcm = malloc((size_t)cap * (size_t)*channels * sizeof(short));
    for (uint64_t n; pcm; got += n) {
        if (got + 4096 > cap) {
            cap *= 2;
            short *grown = realloc(pcm, (size_t)cap * (size_t)*channels * sizeof(short));
            if (!grown) {
                free(pcm);
                pcm = NULL;
                break;
            }
            pcm = grown;
        }
        if (!(n = decoder_read_pcm_frames_s16(d, 4096, pcm + got * (size_t)*channels)))
            break;
    }
    decoder_close(d);
    *frames = got;
    return pcm;
}

/* After a seek to `frame`, how far its samples are from the whole file's at the same place: the lag of the closest
 * match within 4096 frames either way (0 is a seek that lands), and the largest difference there once the decoder has
 * had two frames of AAC to settle. -1 when it would not seek or read. */
#define SPAN 8192
static int seek_lag(const char *path, uint64_t frame, const short *whole, uint64_t frames, int channels, int *diff) {
    decoder_t *d = decoder_open(path, decode_detect_format(path));
    static short got[SPAN * 8];
    int lag = -1;
    *diff = -1;
    if (d && decoder_seek_to_frame(d, frame) && decoder_read_pcm_frames_s16(d, SPAN, got) == SPAN) {
        double best = -1;
        for (int l = -4096; l <= 4096; l++) {
            if ((int64_t)frame + l < 0 || frame + (uint64_t)l + SPAN > frames)
                continue;
            double s = 0;
            for (int i = 2048; i < SPAN; i++)
                s += fabs((double)got[i * channels] - whole[(frame + (uint64_t)l + (uint64_t)i) * (uint64_t)channels]);
            if (best < 0 || s < best) {
                best = s;
                lag = l;
            }
        }
        int most = 0;
        for (int i = 2048; lag == 0 && i < SPAN * channels; i++) {
            int dd = abs(got[i] - whole[frame * (uint64_t)channels + (uint64_t)i]);
            if (dd > most)
                most = dd;
        }
        *diff = lag == 0 ? most : -1;
    }
    decoder_close(d);
    return lag;
}

int main(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "usage: %s <Podcast folder> <show folder> <video file> <its sound as .m4a> [cover 0/1]\n", argv[0]);
        return 2;
    }
    podcast_root = argv[1];
    const char *show = argv[2], *video = argv[3], *sound = argv[4];
    int cover = argc > 5 ? atoi(argv[5]) : -1;
    const char *name = strrchr(video, '/') ? strrchr(video, '/') + 1 : video;
    printf("%s\n", name);

    check("Sonix's decoder takes it for an MP4, as its sound alone", decode_detect_format(video) == DECODE_FORMAT_AAC_MP4 &&
                                                                      decode_detect_format(sound) == DECODE_FORMAT_AAC_MP4);
    mp4_file_t *m = mp4_open(video), *a = mp4_open(sound);
    check("its MP4 reader opens it and finds AAC", m && mp4_audio_codec(m) == MP4_CODEC_AAC);
    check("with its picture, which the sound alone has not", m && a && mp4_has_video(m) && !mp4_has_video(a));
    check("its sound's frames and length the sound alone's", m && a && mp4_audio_frame_count(m) == mp4_audio_frame_count(a) &&
                                                                 fabs(mp4_duration_seconds(m) - mp4_duration_seconds(a)) < 0.001);
    if (m && a) { /* each frame where the picture's chunks leave it, read out of the video file as out of the .m4a */
        static unsigned char x[65536], y[65536];
        uint32_t n = mp4_audio_frame_count(m), same = 0;
        for (uint32_t i = 0; i < n; i++) {
            int p = mp4_read_audio_frame(m, i, x, sizeof(x)), q = mp4_read_audio_frame(a, i, y, sizeof(y));
            same += p > 0 && p == q && !memcmp(x, y, (size_t)p);
        }
        check("every AAC frame read from among the picture's chunks is the sound alone's", n > 0 && same == n);
        double t = mp4_frame_time(m, n / 2);
        check("a time finds the frame it is in", mp4_frame_at_time(m, t) == n / 2 && mp4_frame_at_time(m, t) == mp4_frame_at_time(a, t));
    }
    if (cover >= 0) {
        uint64_t at;
        uint32_t size;
        bool png;
        check(cover ? "its own cover is found" : "it has no cover of its own", m && mp4_cover_art(m, &at, &size, &png) == (cover == 1));
    }
    mp4_close(m);
    mp4_close(a);

    uint64_t vf = 0, sf = 0;
    int vc = 0, vr = 0, sc = 0, sr = 0;
    short *vp = decode_all(video, &vf, &vc, &vr), *sp = decode_all(sound, &sf, &sc, &sr);
    printf("        decoded: %llu frames at %d Hz, %d channels\n", (unsigned long long)vf, vr, vc);
    check("its sound decodes", vp && vf > (uint64_t)vr);
    check("to exactly the samples of its sound alone", vp && sp && vf == sf && vc == sc && vr == sr &&
                                                           !memcmp(vp, sp, (size_t)vf * (size_t)vc * sizeof(short)));
    /* A seek, as a skip, a chapter or a resume makes one, at a few places: a quarter in, the middle, near the end. */
    for (int k = 1; vp && sp && k <= 3; k++) {
        uint64_t to = k == 3 ? vf - (uint64_t)vr / 2 - SPAN : vf * (uint64_t)k / 4;
        int vd, sd, vl = seek_lag(video, to, vp, vf, vc, &vd), sl = seek_lag(sound, to, sp, sf, sc, &sd);
        char what[160];
        snprintf(what, sizeof(what), "a seek to %.2f s lands there (lag %d, largest difference %d; the .m4a's: %d, %d)",
                 (double)to / vr, vl, vd, sl, sd);
        check(what, vl == 0 && sl == 0 && vd == sd && vd <= 2);
    }
    free(vp);
    free(sp);

    /* Its show's folder as the queue, as playing an episode makes it: with it, and with the episode beside it. */
    playlist_load_folder(show, name);
    char now[1024] = "";
    int count = playlist_count();
    bool has = false;
    for (int i = 0; i < count; i++) {
        char at[1024];
        has |= playlist_path_at(i, at, sizeof(at)) && !strcmp(at, video);
    }
    check("its show's folder queues it, with the audio episode beside it", count == 2 && has &&
                                                                           playlist_current_path(now, sizeof(now)) && !strcmp(now, video));
    playlist_load_folder(podcast_root, NULL);
    printf(failures ? "video episode %s: %d failed\n" : "video episode %s: all good\n", name, failures);
    return failures ? 1 : 0;
}
