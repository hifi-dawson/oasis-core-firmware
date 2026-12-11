/* Replay gain measured on the player (D148, D149), for the tracks whose tags have none.
 *
 * Sonix applies replay gain from the tags and measures nothing (replaygain.h). Here, a look at the
 * library knows each track's tags: from the library scan as it reads them (metadata_read reached
 * through Oasis, --wrap=metadata_read), or read once by the look itself. It counts the tracks with
 * no replay gain whenever the card is free. Measuring them waits for the charger, at the lowest
 * priority, unless a rescan was asked for, which goes on at once, on battery down to 20%. An album
 * with a track to measure is measured whole, so the album's own figure can be worked out, as
 * ReplayGain 2.0 has it (loudness.c). Measure everything measures every track, and its figures
 * are used in place of the tags'.
 *
 * What is measured goes in a file of Oasis's own beside the library and, with "In the music files"
 * chosen, into the FLAC and MP3 files' own tags as well (tagwrite.c), Sonix's reader checking each
 * one after. At each track change, Sonix's replaygain_load is reached through Oasis
 * (--wrap=replaygain_load), which gives a file the figures its tags lack, or all of them for
 * Measure everything; Sonix then does what it always does: the mode, the album to track fallback,
 * the clamp and the peak.
 *
 * Each line of the file is one track, the last line for a path the one that counts, and a track
 * whose size or time has changed is read again. Format 2:
 *   M size mtime tags track-gain track-peak album-gain album-peak path   measured, for what the tags lack
 *   E size mtime tags track-gain track-peak album-gain album-peak path   measured, used in place of the tags
 *   T size mtime tags path    the tags read, nothing measured
 *   S size mtime tags path    could not be measured: no decoder, or nothing to hear
 * tags: bit 0 a track gain in the file's tags, bit 1 an album gain, bit 2 Oasis's figures written
 * into them. "-" for no album. Format 1 (D148) had no tags on M and S lines; they are read again. */
#include "rg_oasis.h"
#include "loudness.h"
#include "tagwrite.h"
#include "ui.h"
#include "session.h"
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "src/system/audio/replaygain.h"
#include "src/system/audio/usbdac.h"
#include "src/system/decode/decode.h"
#include "src/system/decode/sndfile.h"
#include "src/system/device/system.h"
#include "src/system/device/usb.h"
#include "src/system/library/library.h"
#include "src/system/library/metadata.h"

#define RG_REFERENCE (-18.0)            /* LUFS: ReplayGain 2.0's */
#define RG_ALBUM_BLOCKS (6L * 3600 * 10) /* six hours of 100 ms blocks: longer is no album to level as one */
#define RG_READ_FRAMES 4096
#define RG_LOW_BATTERY 20 /* a rescan on battery stops under this, and goes on at the next charge */

const char *device_state_oasis_metadata_file(void); /* device_state_oasis.inc */
bool lib_sonix_card_wanted(void);                   /* lib_sonix.c: a scroll or the screen's covers */
int lib_sonix_scans_ended(void);                    /* lib_sonix.c: scans that have ended (D161) */
void __real_replaygain_load(const song_metadata_t *meta);
void __real_metadata_read(const char *filepath, song_metadata_t *out);

enum { TAG_TRACK = 1, TAG_ALBUM = 2, TAG_WRITTEN = 4, TAG_UNREAD = 8 };

typedef struct {
    char *path;
    int64_t size, mtime;
    char kind; /* 'M', 'E', 'T' or 'S', as above */
    unsigned char tags;
    bool has_album;
    bool write_failed; /* this session: not tried again */
    unsigned seen;     /* the look that last found it in the library */
    float tg, tp, ag, ap;
} RgEntry;

static pthread_mutex_t rg_lock = PTHREAD_MUTEX_INITIALIZER;
static RgEntry *table;
static size_t table_cap, table_used;
static char store_path[600], store_dir[600], rescan_path[600];
static volatile bool rg_ready, rg_looking, rg_measuring, rg_writing, rg_known, rg_low;
static volatile int rg_rescan_kind, rg_asked = -1;
static volatile int c_tracks, c_missing, c_measured, c_silent, c_left, c_to_write;

static uint64_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}
static bool measured(const RgEntry *e) { return e->kind == 'M' || e->kind == 'E'; }
/* The same file as the line was written for: its size, and its time to within the 2 s the card keeps. A file
 * just written has its time to the second until the card's own record of it is read back, rounded to the 2 s
 * FAT and exFAT keep; seen on the RS2 II as half the files Oasis wrote taken for changed ones (D152). */
static bool same_file(int64_t size, int64_t mtime, const struct stat *st) {
    int64_t apart = mtime - (int64_t)st->st_mtime;
    return size == (int64_t)st->st_size && apart >= -2 && apart <= 2;
}

/* ---- The tracks, by path: open addressing, the lock held ---- */

static uint32_t fnv(const char *s) {
    uint32_t h = 2166136261u;
    while (*s)
        h = (h ^ (unsigned char)*s++) * 16777619u;
    return h;
}
static RgEntry *slot_for(const char *path) {
    size_t mask = table_cap - 1, i = fnv(path) & mask;
    while (table[i].path && strcmp(table[i].path, path))
        i = (i + 1) & mask;
    return &table[i];
}
static bool table_grow(void) {
    RgEntry *old = table;
    size_t old_cap = table_cap, cap = table_cap ? table_cap * 2 : 4096;
    RgEntry *fresh = calloc(cap, sizeof(RgEntry));
    if (!fresh)
        return false;
    table = fresh;
    table_cap = cap;
    for (size_t i = 0; i < old_cap; i++)
        if (old[i].path)
            *slot_for(old[i].path) = old[i];
    free(old);
    return true;
}
static RgEntry *put(const RgEntry *e) {
    if ((table_used + 1) * 2 > table_cap && !table_grow())
        return NULL;
    RgEntry *slot = slot_for(e->path);
    char *path = slot->path ? slot->path : strdup(e->path);
    if (!path)
        return NULL;
    if (!slot->path)
        table_used++;
    unsigned seen = slot->seen;
    *slot = *e;
    slot->path = path;
    if (!slot->seen)
        slot->seen = seen;
    return slot;
}
static bool get(const char *path, RgEntry *out) {
    if (!table_cap)
        return false;
    RgEntry *slot = slot_for(path);
    if (!slot->path)
        return false;
    *out = *slot;
    return true;
}
static void table_clear(void) {
    for (size_t i = 0; i < table_cap; i++)
        free(table[i].path);
    free(table);
    table = NULL;
    table_cap = table_used = 0;
}

/* ---- The file ---- */

static const char STORE_HEAD[] =
    "# Oasis: replay gain measured on the player (D148, D149), format 3. Lines, by kind:\n"
    "# M|E size mtime tags track-gain track-peak album-gain album-peak path | T|S size mtime tags path\n";

static int line_for(char *out, size_t size, const RgEntry *e) {
    char tags[8] = "?"; /* not read yet: so a restart before they are does not take them for none */
    if (!(e->tags & TAG_UNREAD))
        snprintf(tags, sizeof(tags), "%u", (unsigned)(e->tags & (TAG_TRACK | TAG_ALBUM | TAG_WRITTEN)));
    if (measured(e)) {
        char album[40] = "-\t-";
        if (e->has_album)
            snprintf(album, sizeof(album), "%.2f\t%.6f", e->ag, e->ap);
        return snprintf(out, size, "%c\t%lld\t%lld\t%s\t%.2f\t%.6f\t%s\t%s\n", e->kind, (long long)e->size, (long long)e->mtime,
                        tags, e->tg, e->tp, album, e->path);
    }
    return snprintf(out, size, "%c\t%lld\t%lld\t%s\t%s\n", e->kind, (long long)e->size, (long long)e->mtime, tags, e->path);
}

typedef struct {
    char *text;
    size_t len, cap;
} Out;
static void out_add(Out *o, const RgEntry *e) {
    char line[1200];
    int n = line_for(line, sizeof(line), e);
    if (n <= 0 || (size_t)n >= sizeof(line))
        return;
    if (o->len + (size_t)n > o->cap) {
        size_t cap = o->cap ? o->cap * 2 : 16384;
        while (cap < o->len + (size_t)n)
            cap *= 2;
        char *more = realloc(o->text, cap);
        if (!more)
            return;
        o->text = more;
        o->cap = cap;
    }
    memcpy(o->text + o->len, line, (size_t)n);
    o->len += (size_t)n;
}
/* Appended whole, in one write, so a session ended halfway leaves at worst one part line,
 * which the next load passes over. */
static void out_flush(Out *o) {
    if (!o->len)
        return;
    bool fresh = access(store_path, F_OK) != 0;
    int fd = open(store_path, O_WRONLY | O_APPEND | O_CREAT, 0644);
    if (fd >= 0) {
        if (fresh && write(fd, STORE_HEAD, sizeof(STORE_HEAD) - 1) < 0)
            fresh = false;
        if (write(fd, o->text, o->len) < 0)
            printf("OASIS_RG could not write %s\n", store_path);
        close(fd);
    }
    o->len = 0;
}
/* What the scan noted, the lock held while it is gathered; written by the pass's own thread. */
static Out pending;
static void pending_flush(void) {
    pthread_mutex_lock(&rg_lock);
    Out o = pending;
    pending = (Out){0};
    pthread_mutex_unlock(&rg_lock);
    out_flush(&o);
    free(o.text);
}

static bool take(char **p, char **field) {
    char *tab = strchr(*p, '\t');
    if (!tab)
        return false;
    *tab = 0;
    *field = *p;
    *p = tab + 1;
    return true;
}
/* A plain WAV: Sonix plays it by a path of its own in audio.c, so no decoder is named for it (D239). */
static bool wav_name(const char *path) {
    size_t n = strlen(path);
    return n > 4 && !strcasecmp(path + n - 4, ".wav");
}
static void load_line(char *line, int format) {
    char *p = line, *kind, *size, *mtime, *tags = NULL, *a, *b, *c, *d;
    if (!take(&p, &kind) || kind[0] == '#' || kind[1] || !take(&p, &size) || !take(&p, &mtime))
        return;
    RgEntry e = {.kind = kind[0], .size = strtoll(size, NULL, 10), .mtime = strtoll(mtime, NULL, 10)};
    bool has_tags = format >= 2 || e.kind == 'T';
    if (has_tags && !take(&p, &tags))
        return;
    e.tags = tags && tags[0] != '?' ? (unsigned char)(atoi(tags) & (TAG_TRACK | TAG_ALBUM | TAG_WRITTEN)) : TAG_UNREAD;
    if (measured(&e)) {
        if (!take(&p, &a) || !take(&p, &b) || !take(&p, &c) || !take(&p, &d))
            return;
        e.tg = strtof(a, NULL);
        e.tp = strtof(b, NULL);
        e.has_album = strcmp(c, "-") != 0;
        if (e.has_album) {
            e.ag = strtof(c, NULL);
            e.ap = strtof(d, NULL);
        }
        if (!isfinite(e.tg) || !isfinite(e.ag) || (format < 2 && e.kind == 'E'))
            return;
    } else if (e.kind != 'T' && e.kind != 'S') {
        return;
    }
    if (p[0] != '/')
        return;
    if (format < 3 && e.kind == 'S' && wav_name(p)) /* passed over for want of a decoder before D239: measured now */
        return;
    e.path = p;
    put(&e);
}
static void store_write_whole(size_t lines) {
    char temp[620];
    snprintf(temp, sizeof(temp), "%s.new", store_path);
    Out o = {0};
    pthread_mutex_lock(&rg_lock);
    for (size_t i = 0; i < table_cap; i++)
        if (table[i].path)
            out_add(&o, &table[i]);
    size_t used = table_used;
    pthread_mutex_unlock(&rg_lock);
    FILE *w = fopen(temp, "w");
    if (w) {
        bool ok = fputs(STORE_HEAD, w) >= 0 && (!o.len || fwrite(o.text, 1, o.len, w) == o.len);
        ok = fclose(w) == 0 && ok;
        if (ok && !rename(temp, store_path))
            printf("OASIS_RG store written again: %zu lines to %zu\n", lines, used);
        else
            unlink(temp);
    }
    free(o.text);
}
/* Read once, at the start. A file mostly of lines that later ones replaced, or one of format 1,
 * is written again with only the lines that count. */
static void store_load(void) {
    FILE *f = fopen(store_path, "r");
    size_t lines = 0;
    int format = 1;
    if (f) {
        char line[1200];
        pthread_mutex_lock(&rg_lock);
        while (fgets(line, sizeof(line), f)) {
            size_t n = strlen(line);
            if (!n || line[n - 1] != '\n') /* too long, or the part line a session left */
                continue;
            line[n - 1] = 0;
            if (line[0] == '#') {
                if (strstr(line, "format 3"))
                    format = 3;
                else if (strstr(line, "format 2"))
                    format = 2;
                continue;
            }
            load_line(line, format);
            lines++;
        }
        pthread_mutex_unlock(&rg_lock);
        fclose(f);
    }
    if (lines > table_used * 2 + 500 || (lines && format < 3))
        store_write_whole(lines);
    printf("OASIS_RG store tracks=%zu lines=%zu format=%d\n", table_used, lines, format);
    rg_ready = true;
}

/* A rescan asked for: kept in a file beside the store, so it goes on after a restart. */
static void rescan_save(int kind) {
    rg_rescan_kind = kind;
    if (kind == LIB_RG_NONE) {
        unlink(rescan_path);
        return;
    }
    FILE *f = fopen(rescan_path, "w");
    if (f) {
        fputs(kind == LIB_RG_EVERYTHING ? "everything\n" : "missing\n", f);
        fclose(f);
    }
}
static void rescan_load(void) {
    char word[32] = "";
    FILE *f = fopen(rescan_path, "r");
    if (f) {
        if (!fgets(word, sizeof(word), f))
            word[0] = 0;
        fclose(f);
    }
    rg_rescan_kind = !strncmp(word, "everything", 10) ? LIB_RG_EVERYTHING : !strncmp(word, "missing", 7) ? LIB_RG_MISSING : LIB_RG_NONE;
}

/* ---- When ---- */

static bool card_there(void) { return access(store_dir, F_OK) == 0; }
/* The session's reading: the gauge's, or the voltage's on the M1 Plus (D365). */
static int battery(void) { return oasis_battery_level(); }
/* Not while the card or the output is someone else's, or a scan has the library. */
static bool card_free(void) { return !oasis_card_lent && !usbdac_is_active() && !library_scan_running() && card_there(); }
/* By itself only while charging; a rescan at once, on battery down to RG_LOW_BATTERY. */
static bool may_measure(void) {
    if (!card_free())
        return false;
    bool charging = usb_vbus_present();
    if (rg_rescan_kind != LIB_RG_NONE) {
        int level = battery();
        rg_low = !charging && level >= 0 && level < RG_LOW_BATTERY;
        return !rg_low;
    }
    rg_low = false;
    return oasis.rg_measure && charging;
}
/* Out of the way of a scroll and the screen's own covers, as the covers made ahead are. */
static bool wait_turn(void) {
    for (int i = 0; i < 50 && lib_sonix_card_wanted(); i++)
        usleep(200000);
    return may_measure();
}

/* ---- Measuring ---- */

enum { MEASURED, NO_DECODER, NOTHING_HEARD, STOPPED, GONE };

/* The pages the read went through, given back: a pass reads the card end to end, and the
 * library's own pages are worth more to the screen. */
static void forget_pages(const decoder_t *d, const char *path) {
    char file[600];
    double begin, end;
    if (!decoder_source_span(d, file, sizeof(file), &begin, &end))
        snprintf(file, sizeof(file), "%s", path);
    int fd = open(file, O_RDONLY);
    if (fd >= 0) {
        posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);
        close(fd);
    }
}
static int measure_file(const char *path, Loudness *l, bool checks) {
    memset(l, 0, sizeof(*l));
    decode_format_t format = decode_detect_format(path);
    /* D239: a plain WAV has no decoder of its own in Sonix (audio.c plays it whole by another path), so it was
     * passed over and kept as silent. libsndfile reads it, as it does a CUE sheet's WAV, where the player has it. */
    if (format == DECODE_FORMAT_UNKNOWN && wav_name(path) && sndfile_available())
        format = DECODE_FORMAT_SNDFILE;
    if (format == DECODE_FORMAT_UNKNOWN)
        return NO_DECODER;
    decoder_t *d = decoder_open(path, format);
    if (!d)
        return access(path, R_OK) ? GONE : NO_DECODER;
    if (decoder_dsd_multiple(d) && !decoder_dsd_to_pcm(d)) {
        decoder_close(d);
        return NO_DECODER;
    }
    int channels = decoder_channels(d);
    int32_t *pcm = NULL;
    if (decoder_passthrough(d) || !loud_init(l, decoder_sample_rate(d), channels) ||
        !(pcm = malloc((size_t)RG_READ_FRAMES * (size_t)channels * sizeof(int32_t)))) {
        decoder_close(d);
        loud_free(l);
        return NO_DECODER;
    }
    int result = MEASURED;
    uint64_t looked = now_us();
    unsigned reads = 0;
    uint64_t n;
    while ((n = decoder_read_pcm_frames_s32(d, RG_READ_FRAMES, pcm)) > 0) {
        loud_feed_s32(l, pcm, (size_t)n);
        if (++reads % 256 == 0)
            forget_pages(d, path);
        if (checks && now_us() - looked > 1000000) {
            looked = now_us();
            if (!wait_turn()) {
                result = STOPPED;
                break;
            }
        }
    }
    forget_pages(d, path);
    free(pcm);
    decoder_close(d);
    if (result == MEASURED && loud_integrated(l->blocks, l->count) == LOUD_NONE)
        result = NOTHING_HEARD;
    if (result != MEASURED)
        loud_free(l);
    return result;
}

/* ---- Writing into the files (D149) ---- */

/* What a track's own tags still lack of what was measured, or all of it for Measure everything. */
static TagGains to_write(const RgEntry *e) {
    TagGains g = {0};
    if (!measured(e) || (e->tags & TAG_WRITTEN))
        return g;
    bool over = e->kind == 'E';
    g.track = over || !(e->tags & TAG_TRACK);
    g.album = e->has_album && (over || !(e->tags & TAG_ALBUM));
    g.tg = e->tg, g.tp = e->tp, g.ag = e->ag, g.ap = e->ap;
    return g;
}
static bool wants_writing(const RgEntry *e) {
    TagGains g = to_write(e);
    return oasis.rg_files && !e->write_failed && (g.track || g.album) && tag_writable(e->path);
}
/* Written, then read back by Sonix's own reader: only what it reads as written counts. The track
 * loaded is left until another one is (held_back, D152), and anything that fails for this session. */
static char held_back[600];
static bool write_into(RgEntry e) {
    TagGains g = to_write(&e);
    const char *playing = device_state_oasis_metadata_file();
    if (playing && !strcmp(playing, e.path)) {
        snprintf(held_back, sizeof(held_back), "%s", e.path);
        printf("OASIS_RG held back, being the track loaded: %s\n", e.path);
        return false;
    }
    rg_writing = true;
    uint64_t t0 = now_us();
    bool copied = false;
    int r = tag_write_gains(e.path, &g, &copied);
    song_metadata_t m;
    struct stat st;
    __real_metadata_read(e.path, &m);
    bool ok = r == TAGW_DONE && !stat(e.path, &st) && (!g.track || (m.has_track_gain && fabsf(m.track_gain_db - g.tg) < 0.006f)) &&
              (!g.album || (m.has_album_gain && fabsf(m.album_gain_db - g.ag) < 0.006f));
    printf("OASIS_RG wrote %s r=%d%s ms=%u %s\n", ok ? "ok" : "failed", r, copied ? " copied" : "",
           (unsigned)((now_us() - t0) / 1000), e.path);
    pthread_mutex_lock(&rg_lock);
    if (ok) {
        e.size = st.st_size;
        e.mtime = st.st_mtime;
        e.tags = (unsigned char)((m.has_track_gain ? TAG_TRACK : 0) | (m.has_album_gain ? TAG_ALBUM : 0) | TAG_WRITTEN);
        out_add(&pending, &e);
    } else {
        e.write_failed = true;
    }
    put(&e);
    pthread_mutex_unlock(&rg_lock);
    rg_writing = false;
    return ok;
}

/* ---- The look ---- */

typedef struct {
    char **paths;
    int n, cap;
} Paths;
static bool keep_path(const char *name, const char *path, const char *artist, void *user) {
    (void)artist;
    Paths *p = user;
    const char *s = path ? path : name;
    if (p->n == p->cap) {
        int cap = p->cap ? p->cap * 2 : 64;
        char **more = realloc(p->paths, (size_t)cap * sizeof(char *));
        if (!more)
            return false;
        p->paths = more;
        p->cap = cap;
    }
    if (!(p->paths[p->n] = strdup(s)))
        return false;
    p->n++;
    return true;
}
/* An album row's name: its title with the key that tells two of one name apart, which is what
 * the album filter takes. */
static bool keep_name(const char *name, const char *path, const char *artist, void *user) {
    (void)path;
    return !name[0] || keep_path(name, NULL, artist, user);
}
static void paths_free(Paths *p) {
    for (int i = 0; i < p->n; i++)
        free(p->paths[i]);
    free(p->paths);
    memset(p, 0, sizeof(*p));
}
static bool list(library_list_t kind, library_filter_t filter, const char *value, Paths *out) {
    library_index_t *ix = library_index_open(kind, filter, value, LIBRARY_ORDER_DEFAULT, false);
    if (!ix)
        return false;
    library_row_cb keep = kind == LIBRARY_LIST_ALBUMS ? keep_name : keep_path;
    for (int offset = 0, got; (got = library_index_window(ix, offset, 50, keep, out)) == 50; offset += got)
        ;
    bool fine = !library_index_stale(ix);
    library_index_close(ix);
    return fine;
}

typedef struct {
    Paths tracks;
    bool album;   /* false: a track no album holds, measured alone */
    bool measure; /* false: only figures to write into the files */
} Work;
typedef struct {
    Work *w;
    int n, cap;
} WorkList;
static bool add_work(WorkList *l, Paths *tracks, bool album, bool measure) {
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 16;
        Work *more = realloc(l->w, (size_t)cap * sizeof(Work));
        if (!more)
            return false;
        l->w = more;
        l->cap = cap;
    }
    l->w[l->n++] = (Work){*tracks, album, measure};
    memset(tracks, 0, sizeof(*tracks));
    return true;
}
static void work_free(WorkList *l) {
    for (int i = 0; i < l->n; i++)
        paths_free(&l->w[i].tracks);
    free(l->w);
    memset(l, 0, sizeof(*l));
}

/* Each track as the look finds it: its line, its tags read if the store has none for this size
 * and time. False when it is not there to look at. */
static bool look_at(const char *path, unsigned look, RgEntry *e, Out *o, int *read) {
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode))
        return false;
    pthread_mutex_lock(&rg_lock);
    bool had = get(path, e) && same_file(e->size, e->mtime, &st);
    pthread_mutex_unlock(&rg_lock);
    if (!had || (e->tags & TAG_UNREAD)) {
        song_metadata_t m;
        __real_metadata_read(path, &m);
        unsigned char tags = (unsigned char)((m.has_track_gain ? TAG_TRACK : 0) | (m.has_album_gain ? TAG_ALBUM : 0));
        if (had) /* format 1: the figures kept, the tags now known */
            e->tags = tags;
        else
            *e = (RgEntry){.path = (char *)path, .size = st.st_size, .mtime = st.st_mtime, .kind = 'T', .tags = tags};
        out_add(o, e);
        (*read)++;
    }
    e->seen = look;
    pthread_mutex_lock(&rg_lock);
    put(e);
    pthread_mutex_unlock(&rg_lock);
    return true;
}
/* What is to be done with a track, by the rescan under way: measured, or its figures written. */
static bool needs_measuring(const RgEntry *e) {
    if (rg_rescan_kind == LIB_RG_EVERYTHING)
        return e->kind != 'E' && e->kind != 'S';
    return e->kind == 'T' && !(e->tags & TAG_TRACK);
}
typedef struct {
    int tracks, missing, measured, silent, left, to_write, read;
} Counts;
static void count(const RgEntry *e, Counts *c) {
    c->tracks++;
    if (measured(e))
        c->measured++;
    else if (e->kind == 'S')
        c->silent++;
    else if (!(e->tags & TAG_TRACK))
        c->missing++;
    if (wants_writing(e))
        c->to_write++;
}
/* One album's tracks, or one loose track: what of it is to be done. */
static bool look_group(Paths *tracks, bool album, unsigned look, Out *o, Counts *c, WorkList *work) {
    bool measure = false;
    Paths writes = {0};
    int kept = 0; /* a track the library has and the card no longer: left out until a scan */
    for (int i = 0; i < tracks->n; i++) {
        RgEntry e;
        if (!look_at(tracks->paths[i], look, &e, o, &c->read)) {
            free(tracks->paths[i]);
            continue;
        }
        count(&e, c);
        measure = measure || needs_measuring(&e);
        if (wants_writing(&e))
            keep_path(e.path, e.path, NULL, &writes);
        tracks->paths[kept++] = tracks->paths[i];
    }
    tracks->n = kept;
    bool ok = true;
    if (measure) {
        c->left += tracks->n;
        ok = add_work(work, tracks, album, true);
    } else if (writes.n) {
        ok = add_work(work, &writes, album, false);
    }
    paths_free(&writes);
    paths_free(tracks);
    return ok;
}
/* Every album's tracks, then those no album holds. False when it could not go to the end. */
static bool look(unsigned n, WorkList *work) {
    uint64_t t0 = now_us();
    rg_looking = true;
    Paths albums = {0}, tracks = {0};
    Out o = {0};
    Counts c = {0};
    bool whole = card_free() && list(LIBRARY_LIST_ALBUMS, LIBRARY_FILTER_NONE, NULL, &albums);
    for (int a = 0; whole && a < albums.n; a++) {
        for (int i = 0; i < 50 && lib_sonix_card_wanted(); i++)
            usleep(200000);
        whole = card_free() && list(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_ALBUM, albums.paths[a], &tracks) &&
                look_group(&tracks, true, n, &o, &c, work);
        paths_free(&tracks);
        if (o.len > 32768)
            out_flush(&o);
    }
    if (whole && (whole = card_free() && list(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_NONE, NULL, &tracks)))
        for (int i = 0; i < tracks.n && whole; i++) {
            RgEntry e;
            pthread_mutex_lock(&rg_lock);
            bool seen = get(tracks.paths[i], &e) && e.seen == n;
            pthread_mutex_unlock(&rg_lock);
            if (!seen) {
                Paths one = {0};
                whole = keep_path(tracks.paths[i], tracks.paths[i], NULL, &one) && look_group(&one, false, n, &o, &c, work);
            }
        }
    out_flush(&o);
    free(o.text);
    paths_free(&tracks);
    paths_free(&albums);
    if (whole) {
        c_tracks = c.tracks, c_missing = c.missing, c_measured = c.measured, c_silent = c.silent;
        c_left = c.left, c_to_write = c.to_write;
        rg_known = true;
    } else {
        work_free(work);
    }
    rg_looking = false;
    printf("OASIS_RG looked tracks=%d read=%d missing=%d measured=%d silent=%d to-measure=%d to-write=%d in=%d rescan=%d ms=%u%s\n",
           c.tracks, c.read, c.missing, c.measured, c.silent, c.left, c.to_write, work->n, rg_rescan_kind,
           (unsigned)((now_us() - t0) / 1000), whole ? "" : " (stopped)");
    return whole;
}

/* ---- Doing it ---- */

/* One album: every track measured, then all their lines at once, then written into the files
 * if that is chosen. False when it was stopped, and nothing of it is kept. */
static bool measure_work(Work *w) {
    Loudness album;
    loud_init(&album, 48000, 2); /* only its blocks and peak are used */
    bool album_ok = w->album;
    char kind = rg_rescan_kind == LIB_RG_EVERYTHING ? 'E' : 'M';
    RgEntry *found = calloc((size_t)w->tracks.n, sizeof(RgEntry));
    double *lufs = calloc((size_t)w->tracks.n, sizeof(double));
    if (!found || !lufs) {
        free(found);
        free(lufs);
        loud_free(&album);
        return false;
    }
    bool stopped = false;
    uint64_t t0 = now_us();
    double seconds = 0;
    rg_measuring = true;
    for (int i = 0; i < w->tracks.n && !stopped; i++) {
        const char *path = w->tracks.paths[i];
        struct stat st;
        if (!wait_turn()) {
            stopped = true;
            break;
        }
        RgEntry had = {0};
        pthread_mutex_lock(&rg_lock);
        bool known = get(path, &had);
        pthread_mutex_unlock(&rg_lock);
        Loudness l;
        int r = stat(path, &st) ? GONE : measure_file(path, &l, true);
        if (r == GONE && card_there()) { /* that one track gone since the look: the rest still make the album */
            c_left = c_left > 0 ? c_left - 1 : 0;
            continue;
        }
        found[i] = (RgEntry){.path = (char *)path, .size = st.st_size, .mtime = st.st_mtime, .kind = 'S',
                             .tags = known && same_file(had.size, had.mtime, &st) ? had.tags & (TAG_TRACK | TAG_ALBUM) : 0};
        if (r == STOPPED || r == GONE) {
            stopped = true;
            break;
        }
        if (r == MEASURED) {
            lufs[i] = loud_integrated(l.blocks, l.count);
            found[i].kind = kind;
            found[i].tg = (float)(RG_REFERENCE - lufs[i]);
            found[i].tp = (float)l.peak;
            seconds += (double)l.frames / l.rate;
            if (album_ok && (album.count + l.count > (size_t)RG_ALBUM_BLOCKS || !loud_append(&album, &l)))
                album_ok = false;
            loud_free(&l);
        }
        printf("OASIS_RG measured %s %s %.2f LUFS\n", r == MEASURED ? "ok" : r == NO_DECODER ? "no-decoder" : "silent",
               path, r == MEASURED ? lufs[i] : 0.0);
        c_left = c_left > 0 ? c_left - 1 : 0;
    }
    rg_measuring = false;
    if (!stopped) {
        double whole = album_ok ? loud_integrated(album.blocks, album.count) : LOUD_NONE;
        Out o = {0};
        pthread_mutex_lock(&rg_lock);
        for (int i = 0; i < w->tracks.n; i++) {
            if (!found[i].path) /* gone, above */
                continue;
            if (measured(&found[i]) && whole != LOUD_NONE) {
                found[i].has_album = true;
                found[i].ag = (float)(RG_REFERENCE - whole);
                found[i].ap = (float)album.peak;
            }
            out_add(&o, &found[i]);
            put(&found[i]);
        }
        pthread_mutex_unlock(&rg_lock);
        out_flush(&o);
        free(o.text);
        unsigned ms = (unsigned)((now_us() - t0) / 1000);
        printf("OASIS_RG album tracks=%d album=%.2f LUFS seconds=%.0f ms=%u speed=%.1fx\n", w->tracks.n,
               whole == LOUD_NONE ? 0.0 : whole, seconds, ms, ms ? seconds * 1000.0 / ms : 0.0);
        for (int i = 0; i < w->tracks.n; i++)
            if (found[i].path && wants_writing(&found[i]))
                write_into(found[i]);
        pending_flush();
    }
    free(found);
    free(lufs);
    loud_free(&album);
    return !stopped;
}
/* Figures measured before, written into their files now that that is chosen. True when any was. */
static bool write_work(Work *w) {
    bool any = false;
    for (int i = 0; i < w->tracks.n; i++) {
        RgEntry e;
        pthread_mutex_lock(&rg_lock);
        bool known = get(w->tracks.paths[i], &e);
        pthread_mutex_unlock(&rg_lock);
        if (known && wants_writing(&e) && write_into(e)) {
            c_to_write = c_to_write > 0 ? c_to_write - 1 : 0;
            any = true;
        }
    }
    pending_flush();
    return any;
}

/* A rescan asked for, done here in the pass's thread: what was measured forgotten first, for
 * Redo what's missing. */
static void take_asked(void) {
    int kind = rg_asked;
    if (kind < 0)
        return;
    rg_asked = -1;
    if (kind == LIB_RG_MISSING) {
        pthread_mutex_lock(&rg_lock);
        table_clear();
        free(pending.text);
        pending = (Out){0};
        pthread_mutex_unlock(&rg_lock);
        unlink(store_path);
        rg_known = false;
        puts("OASIS_RG rescan: what was measured forgotten, every track read again");
    }
    rescan_save(kind);
}

static void *rg_thread(void *arg) {
    (void)arg;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 19);
    store_load();
    rescan_load();
    bool was_scanning = false, was_on = oasis.rg_measure, was_files = oasis.rg_files, look_due = true, did = false;
    int was_rescan = rg_rescan_kind, was_scans = lib_sonix_scans_ended();
    unsigned looks = 0;
    WorkList work = {0};
    int next = 0;
    for (;;) {
        pending_flush();
        take_asked();
        bool scanning = library_scan_running(), on = oasis.rg_measure, files = oasis.rg_files;
        /* A scan counted as it ends, not only seen running: one of a track copied in takes a quarter
         * of a second, and ended unseen between two looks at it (D161). */
        int scans = lib_sonix_scans_ended();
        if ((was_scanning && !scanning) || scans != was_scans || on != was_on || files != was_files ||
            rg_rescan_kind != was_rescan)
            look_due = true; /* the library changed, or what is to be done did */
        was_scans = scans;
        if (held_back[0]) { /* the track held back is no longer the one loaded: written now */
            const char *loaded = device_state_oasis_metadata_file();
            if (!loaded || strcmp(loaded, held_back)) {
                held_back[0] = 0;
                look_due = true;
            }
        }
        was_scanning = scanning, was_on = on, was_files = files, was_rescan = rg_rescan_kind;
        if (!card_free()) {
            sleep(2);
            continue;
        }
        if (look_due) {
            work_free(&work);
            next = 0;
            did = false;
            look_due = !look(++looks, &work);
            if (look_due) {
                sleep(2);
                continue;
            }
            bool to_measure = false;
            for (int i = 0; i < work.n; i++)
                to_measure = to_measure || work.w[i].measure;
            if (!to_measure && rg_rescan_kind != LIB_RG_NONE) {
                printf("OASIS_RG rescan done\n");
                rescan_save(LIB_RG_NONE);
                was_rescan = LIB_RG_NONE;
            }
        }
        if (next < work.n) {
            Work *w = &work.w[next];
            bool done = false;
            if (!w->measure) {
                did = write_work(w) || did; /* the track playing is left for the next look */
                done = true;
            } else if (may_measure()) {
                done = measure_work(w);
                if (!done) { /* stopped: gone on with when it may */
                    sleep(2);
                    continue;
                }
                did = true;
            }
            if (done) {
                /* All done: counted again, and a rescan seen to its end, if anything changed;
                 * else nothing new until the library or a setting does. */
                if (++next == work.n && did)
                    look_due = true;
                continue;
            }
        }
        may_measure(); /* keeps the low-battery word up to date */
        sleep(2);
    }
    return NULL;
}

void rg_start(const char *data_dir) {
    snprintf(store_dir, sizeof(store_dir), "%s", data_dir);
    snprintf(store_path, sizeof(store_path), "%s/replaygain.txt", data_dir);
    snprintf(rescan_path, sizeof(rescan_path), "%s/replaygain-rescan.txt", data_dir);
    pthread_t t;
    if (pthread_create(&t, NULL, rg_thread, NULL) == 0)
        pthread_detach(t);
}
bool rg_busy(void) { return rg_looking || rg_measuring || rg_writing; }
void rg_rescan(int kind) { rg_asked = kind; }
void rg_state(LibRg *out) {
    int asked = rg_asked;
    *out = (LibRg){.on = oasis.rg_measure, .files = oasis.rg_files, .charging = usb_vbus_present(), .looking = rg_looking,
                   .measuring = rg_measuring, .writing = rg_writing, .known = rg_known, .low_battery = rg_low,
                   .rescan = asked >= 0 ? asked : rg_rescan_kind, .tracks = c_tracks, .missing = c_missing,
                   .measured = c_measured, .silent = c_silent, .left = c_left, .to_write = c_to_write};
}

/* ---- The tags, as the library scan and everything else reads them ---- */

/* Noted for the look, so the scan's reading of a track is the only one (D149). */
void __wrap_metadata_read(const char *filepath, song_metadata_t *out) {
    __real_metadata_read(filepath, out);
    struct stat st;
    if (!rg_ready || !filepath || filepath[0] != '/' || stat(filepath, &st) || !S_ISREG(st.st_mode))
        return;
    unsigned char tags = (unsigned char)((out->has_track_gain ? TAG_TRACK : 0) | (out->has_album_gain ? TAG_ALBUM : 0));
    RgEntry e;
    pthread_mutex_lock(&rg_lock);
    bool had = get(filepath, &e) && same_file(e.size, e.mtime, &st);
    if (had && (e.tags & TAG_UNREAD)) {
        e.tags = tags;
        put(&e);
        out_add(&pending, &e);
    } else if (!had) {
        e = (RgEntry){.path = (char *)filepath, .size = st.st_size, .mtime = st.st_mtime, .kind = 'T', .tags = tags};
        put(&e);
        out_add(&pending, &e);
    }
    pthread_mutex_unlock(&rg_lock);
}

/* ---- At each track change ---- */

bool rg_figures(const char *path, RgFigures *out) {
    struct stat st;
    RgEntry e;
    if (!rg_ready || !path || path[0] != '/' || stat(path, &st))
        return false;
    pthread_mutex_lock(&rg_lock);
    bool found = get(path, &e);
    pthread_mutex_unlock(&rg_lock);
    if (!found || !measured(&e) || !same_file(e.size, e.mtime, &st))
        return false;
    *out = (RgFigures){.album = e.has_album, .over = e.kind == 'E', .written = (e.tags & TAG_WRITTEN) != 0,
                       .tg = e.tg, .tp = e.tp, .ag = e.ag, .ap = e.ap};
    return true;
}

void __wrap_replaygain_load(const song_metadata_t *meta) {
    RgFigures f;
    if (meta && rg_figures(device_state_oasis_metadata_file(), &f) && (f.over || !meta->has_track_gain || !meta->has_album_gain)) {
        song_metadata_t m = *meta;
        if (f.over || !m.has_track_gain) {
            m.has_track_gain = true;
            m.track_gain_db = f.tg;
            m.track_peak = f.tp;
        }
        if (f.album && (f.over || !m.has_album_gain)) {
            m.has_album_gain = true;
            m.album_gain_db = f.ag;
            m.album_peak = f.ap;
        }
        printf("OASIS_RG measured figures: track %+.2f album %s%s\n", m.track_gain_db, f.album ? "yes" : "no",
               f.over ? ", in place of the tags'" : "");
        __real_replaygain_load(&m);
        return;
    }
    __real_replaygain_load(meta);
}

/* ---- For the PC ---- */

int rg_measure_command(int count, char **files) {
    Loudness album;
    loud_init(&album, 48000, 2);
    bool album_ok = true;
    double total_s = 0, total_ms = 0;
    song_metadata_t m;
    for (int i = 0; i < count; i++) {
        __real_metadata_read(files[i], &m);
        uint64_t t0 = now_us();
        Loudness l;
        int r = measure_file(files[i], &l, false);
        double ms = (double)(now_us() - t0) / 1000.0;
        char tags[96], tag_track[16] = "none", tag_album[16] = "none";
        if (m.has_track_gain)
            snprintf(tag_track, sizeof(tag_track), "%+.2f", m.track_gain_db);
        if (m.has_album_gain)
            snprintf(tag_album, sizeof(tag_album), "%+.2f", m.album_gain_db);
        snprintf(tags, sizeof(tags), "tag-track=%s tag-peak=%.6f tag-album=%s", tag_track, m.track_peak, tag_album);
        if (r != MEASURED) {
            printf("OASIS_RG_MEASURE %s result=%d %s\n", files[i], r, tags);
            album_ok = false;
            continue;
        }
        double lufs = loud_integrated(l.blocks, l.count), seconds = (double)l.frames / l.rate;
        printf("OASIS_RG_MEASURE %s rate=%d channels=%d seconds=%.1f ms=%.0f speed=%.1fx lufs=%.2f gain=%+.2f peak=%.6f %s\n",
               files[i], l.rate, l.channels, seconds, ms, ms > 0 ? seconds * 1000.0 / ms : 0.0, lufs, RG_REFERENCE - lufs,
               l.peak, tags);
        total_s += seconds;
        total_ms += ms;
        if (!loud_append(&album, &l))
            album_ok = false;
        loud_free(&l);
    }
    if (album_ok && count > 1) {
        double lufs = loud_integrated(album.blocks, album.count);
        printf("OASIS_RG_MEASURE album lufs=%.2f gain=%+.2f peak=%.6f seconds=%.1f ms=%.0f speed=%.1fx\n", lufs,
               RG_REFERENCE - lufs, album.peak, total_s, total_ms, total_ms > 0 ? total_s * 1000.0 / total_ms : 0.0);
    }
    loud_free(&album);
    return 0;
}

int rg_tag_test_command(int count, char **files) {
    if (count <= 0)
        return 1;
    for (int i = 0; i < count; i++)
        if (!strstr(files[i], "/rg-test/")) {
            printf("OASIS_RG_TAGTEST refused %s: copies only, in a folder named rg-test\n", files[i]);
            return 1;
        }
    Loudness album;
    loud_init(&album, 48000, 2);
    double *lufs = calloc((size_t)count, sizeof(double));
    float *peaks = calloc((size_t)count, sizeof(float));
    int bad = 0;
    for (int i = 0; i < count && lufs && peaks; i++) {
        Loudness l;
        if (measure_file(files[i], &l, false) != MEASURED) {
            printf("OASIS_RG_TAGTEST %s not measured\n", files[i]);
            bad++;
            continue;
        }
        lufs[i] = loud_integrated(l.blocks, l.count);
        peaks[i] = (float)l.peak;
        loud_append(&album, &l);
        loud_free(&l);
    }
    double whole = loud_integrated(album.blocks, album.count);
    for (int i = 0; i < count && lufs && peaks; i++) {
        struct stat before, after;
        stat(files[i], &before);
        TagGains g = {true, count > 1, (float)(RG_REFERENCE - lufs[i]), peaks[i], (float)(RG_REFERENCE - whole), (float)album.peak};
        bool copied = false;
        uint64_t t0 = now_us();
        int r = tag_write_gains(files[i], &g, &copied);
        unsigned ms = (unsigned)((now_us() - t0) / 1000);
        song_metadata_t m;
        __real_metadata_read(files[i], &m);
        Loudness l;
        int again = measure_file(files[i], &l, false);
        double after_lufs = again == MEASURED ? loud_integrated(l.blocks, l.count) : LOUD_NONE;
        if (again == MEASURED)
            loud_free(&l);
        stat(files[i], &after);
        bool ok = r == TAGW_DONE && m.has_track_gain && fabsf(m.track_gain_db - g.tg) < 0.006f &&
                  (!g.album || (m.has_album_gain && fabsf(m.album_gain_db - g.ag) < 0.006f)) && fabs(after_lufs - lufs[i]) < 0.0001;
        bad += !ok;
        printf("OASIS_RG_TAGTEST %s %s r=%d %s ms=%u size=%lld->%lld track=%+.2f/%+.2f album=%s%+.2f lufs=%.4f->%.4f\n",
               ok ? "ok" : "FAILED", files[i], r, copied ? "copied" : "in-place", ms, (long long)before.st_size,
               (long long)after.st_size, g.tg, m.track_gain_db, m.has_album_gain ? "" : "none ", m.album_gain_db, lufs[i], after_lufs);
    }
    free(lufs);
    free(peaks);
    loud_free(&album);
    printf("OASIS_RG_TAGTEST %s\n", bad ? "FAILED" : "OK");
    return bad ? 1 : 0;
}
