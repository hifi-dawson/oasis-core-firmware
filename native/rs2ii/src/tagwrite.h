#ifndef OASIS_TAGWRITE_H
#define OASIS_TAGWRITE_H
/* Replay gain written into the music (D149): REPLAYGAIN_TRACK_GAIN and the rest as Vorbis comments
 * in a FLAC, or as TXXX frames in an MP3's ID3v2 tag, replacing those already there. In place when
 * the room the file's tags have allows, which leaves every byte of the audio where it was; else a
 * whole new copy beside the file, checked, then renamed over it. A layout it does not know for
 * certain is left alone. Plain C with no Sonix in it, so it is tested on the PC. */
#include <stdbool.h>

typedef struct {
    bool track, album;    /* the pairs to write, or found */
    float tg, tp, ag, ap; /* dB, and the peak from 0 to 1 */
} TagGains;

enum {
    TAGW_DONE,
    TAGW_FORMAT, /* not a FLAC or an MP3 */
    TAGW_ODD,    /* a layout this leaves alone: the file is as it was */
    TAGW_IO,     /* could not be read or written */
    TAGW_ROOM,   /* no room on the card for the copy a larger tag needs */
};

/* By its name: .flac and .mp3. */
bool tag_writable(const char *path);
/* copied: true when the file was written again whole, false when changed in place. */
int tag_write_gains(const char *path, const TagGains *g, bool *copied);
/* What the file's own tags hold, read as this writes them: for the checks. */
bool tag_read_gains(const char *path, TagGains *out);
/* Whether a FLAC's own tags say it is MQA (D423): MQAENCODER, or ENCODER naming MQAEncode, in any case.
 * It only reads, a few short pieces, and never the audio. MQA in a file with no such tag is not found. */
bool tag_mqa(const char *path);
/* 0 when every case below gives what it should, on files made in dir. */
int tagwrite_self_test(const char *dir);
#endif
