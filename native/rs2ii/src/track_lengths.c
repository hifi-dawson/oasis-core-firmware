/* Each track's length, read once and kept (D429). See track_lengths.h.
 *
 * The store is <data>/lengths.bin: 8 bytes of head, then records of 24, each added at the end as it is read, the last
 * one for a path the one that counts. In memory, 20 bytes a track in order of the path's hash, and the latest few in a
 * short list beside it, so that 11,000 tracks take about 220 KB and adding one moves nothing. A record holds the
 * file's size and date as the file system gave them: one that has changed since is read again when the library has. */
#include "track_lengths.h"
#include "src/system/db/sqlite3.h"
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    uint32_t hi, lo;      /* the path's hash, in two so that nothing is padded */
    uint32_t size, mtime; /* the file's, each its low 32 bits */
    int32_t seconds;      /* and, in memory alone, SEEN: found in the library by the walk there is or the last one */
} Entry;
#define SEEN 0x40000000
#define FAILED 0x20000000 /* in memory alone too: it could not be read, and the next start tries again */
#define SECONDS(e) ((e)->seconds & ~(SEEN | FAILED))
typedef struct {
    Entry e;
    uint32_t sum; /* a record cut short or damaged is passed over */
} Record;
_Static_assert(sizeof(Record) == 24, "the store's records are 24 bytes");
static const char HEAD[8] = "OASLEN1";

#define LATEST_MAX 256
#define WANTED_MAX 48    /* a few screens of rows */
#define REFUSED_SOON 8   /* looks at a row's file a quarter of a second apart, before they are 2 s apart */
#define PAGE_ROWS 64     /* of the library, read at a time: no statement is held open over a file's reading */
#define ENTRIES_MAX 60000
#define FLUSH_EVERY 32   /* records put by before they are written */
#define FLUSH_AFTER_S 10

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake; /* on the clock that nobody sets (lengths_start) */
static Entry *entries, latest[LATEST_MAX];
static int entry_count, latest_count;
static char *wanted[WANTED_MAX];
static int wanted_count;
static bool came;
static volatile bool busy;
static char store_path[600], library_path[600];
static LengthsFrom from;
/* The pass's own, no lock needed. */
static Record unwritten[FLUSH_EVERY];
static int unwritten_count;
static time_t unwritten_since;
static long long walk_row;
static int walk_scans = -1;
static bool walking;
int lengths_spare = 2000;

static uint64_t hash_of(const char *s) {
    size_t n = from.root ? strlen(from.root) : 0;
    if (n && !strncmp(s, from.root, n) && s[n] == '/')
        s += n;
    uint64_t h = 14695981039346656037ull;
    while (*s)
        h = (h ^ (unsigned char)*s++) * 1099511628211ull;
    return h;
}
static uint32_t sum_of(const Entry *e) {
    const unsigned char *p = (const unsigned char *)e;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < sizeof(*e); i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}
static int order(const void *a, const void *b) {
    const Entry *x = a, *y = b;
    return x->hi != y->hi ? (x->hi < y->hi ? -1 : 1) : x->lo != y->lo ? (x->lo < y->lo ? -1 : 1) : 0;
}
/* The lock is held for these three. */
static Entry *find(const char *path) {
    uint64_t h = hash_of(path);
    Entry key = {.hi = (uint32_t)(h >> 32), .lo = (uint32_t)h};
    for (int i = latest_count - 1; i >= 0; i--)
        if (latest[i].hi == key.hi && latest[i].lo == key.lo)
            return &latest[i];
    return entry_count ? bsearch(&key, entries, (size_t)entry_count, sizeof(Entry), order) : NULL;
}
static bool merge(void) {
    if (!latest_count)
        return true;
    qsort(latest, (size_t)latest_count, sizeof(Entry), order); /* each path is in it once, and in neither twice */
    Entry *all = malloc((size_t)(entry_count + latest_count) * sizeof(Entry));
    if (!all)
        return false;
    int a = 0, b = 0, n = 0;
    while (a < entry_count || b < latest_count)
        all[n++] = b >= latest_count || (a < entry_count && order(&entries[a], &latest[b]) < 0) ? entries[a++] : latest[b++];
    free(entries);
    entries = all;
    entry_count = n;
    latest_count = 0;
    return true;
}
static bool put(const Entry *e) {
    for (int i = 0; i < latest_count; i++)
        if (latest[i].hi == e->hi && latest[i].lo == e->lo) {
            latest[i] = *e;
            return true;
        }
    Entry *there = entry_count ? bsearch(e, entries, (size_t)entry_count, sizeof(Entry), order) : NULL;
    if (there) {
        *there = *e;
        return true;
    }
    if (entry_count + latest_count >= ENTRIES_MAX || (latest_count == LATEST_MAX && !merge()))
        return false;
    latest[latest_count++] = *e;
    return true;
}

static bool write_all(int fd, const void *data, size_t size) {
    const char *p = data;
    while (size) {
        ssize_t n = write(fd, p, size);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        p += n;
        size -= (size_t)n;
    }
    return true;
}
/* Those put by, added to the file in one write. */
static void flush(void) {
    if (!unwritten_count)
        return;
    busy = true;
    int fd = open(store_path, O_WRONLY | O_APPEND | O_CREAT, 0644);
    struct stat st;
    if (fd >= 0) {
        bool ok = fstat(fd, &st) == 0 && (st.st_size || write_all(fd, HEAD, sizeof(HEAD)));
        /* after a record a session left cut short, the next would not be read: back to the last whole one */
        if (ok && st.st_size > (off_t)sizeof(HEAD) && (st.st_size - (off_t)sizeof(HEAD)) % (off_t)sizeof(Record))
            ok = ftruncate(fd, st.st_size - (st.st_size - (off_t)sizeof(HEAD)) % (off_t)sizeof(Record)) == 0;
        if (!ok || !write_all(fd, unwritten, (size_t)unwritten_count * sizeof(Record)))
            printf("OASIS_LENGTHS could not write %s\n", store_path);
        close(fd);
    }
    unwritten_count = 0;
    busy = false;
}
static void write_whole(void) {
    char temp[620];
    snprintf(temp, sizeof(temp), "%s.new", store_path);
    FILE *f = fopen(temp, "wb");
    if (!f)
        return;
    bool ok = fwrite(HEAD, sizeof(HEAD), 1, f) == 1;
    for (int i = 0; ok && i < entry_count; i++) {
        if (entries[i].seconds & FAILED)
            continue;
        Record r = {.e = entries[i]};
        r.e.seconds = SECONDS(&entries[i]);
        r.sum = sum_of(&r.e);
        ok = fwrite(&r, sizeof(r), 1, f) == 1;
    }
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(temp, store_path))
        unlink(temp);
}
static void load(void) {
    FILE *f = fopen(store_path, "rb");
    if (!f)
        return;
    char head[sizeof(HEAD)];
    int records = 0;
    bool ours = fread(head, sizeof(head), 1, f) == 1 && !memcmp(head, HEAD, sizeof(HEAD));
    Record r;
    pthread_mutex_lock(&lock);
    while (ours && fread(&r, sizeof(r), 1, f) == 1) {
        records++;
        if (r.sum == sum_of(&r.e) && r.e.seconds >= 0 && r.e.seconds < FAILED)
            put(&r.e);
    }
    merge();
    int kept = entry_count;
    pthread_mutex_unlock(&lock);
    fclose(f);
    if (!ours) /* not this file's form: begun again */
        unlink(store_path);
    else if (records > kept * 2 + 500) /* mostly records that later ones took the place of */
        write_whole();
    printf("OASIS_LENGTHS kept=%d records=%d\n", kept, records);
}

/* The file a path is in: a cue sheet's track is "<file>?track=N". */
static bool file_stat(const char *path, struct stat *st) {
    const char *track = strstr(path, "?track=");
    char file[1024];
    int n = track ? (int)(track - path) : (int)strlen(path);
    return snprintf(file, sizeof(file), "%.*s", n, path) < (int)sizeof(file) && !stat(file, st);
}
/* The same file: its size, and its date to the 2 s the card keeps. */
static bool same(const Entry *e, uint32_t size, uint32_t mtime) {
    int32_t apart = (int32_t)(e->mtime - mtime);
    return e->size == size && apart >= -2 && apart <= 2;
}
static void read_one(const char *path) {
    struct stat st, after;
    busy = true;
    bool there = file_stat(path, &st);
    int seconds = there ? from.read(path) : LENGTH_NONE;
    /* Gone, or the card is, before the read or in it: nothing is said of it, and it is asked for again. */
    there = there && file_stat(path, &after) && after.st_size == st.st_size && after.st_mtime == st.st_mtime;
    busy = false;
    if (!there)
        return;
    uint64_t h = hash_of(path);
    Entry e = {(uint32_t)(h >> 32), (uint32_t)h, (uint32_t)st.st_size, (uint32_t)st.st_mtime,
               seconds > 0 && seconds < FAILED ? seconds : LENGTH_NONE};
    Record r = {e, sum_of(&e)};
    e.seconds |= SEEN | (seconds == LENGTH_UNKNOWN ? FAILED : 0); /* asked for from a list, or by the walk */
    pthread_mutex_lock(&lock);
    bool kept = put(&e);
    if (kept)
        __atomic_store_n(&came, true, __ATOMIC_RELAXED);
    pthread_mutex_unlock(&lock);
    if (!kept || seconds == LENGTH_UNKNOWN) /* not read now: none till the next start, which tries it again */
        return;
    if (!unwritten_count)
        unwritten_since = time(NULL);
    unwritten[unwritten_count++] = r;
    if (unwritten_count == FLUSH_EVERY)
        flush();
}
static char *wanted_take(void) {
    pthread_mutex_lock(&lock);
    char *path = wanted_count ? wanted[--wanted_count] : NULL; /* the last asked for: what is on screen now */
    pthread_mutex_unlock(&lock);
    return path;
}

typedef struct {
    char *path;
    uint32_t size, mtime;
} Row;
/* The next rows of the library, as many as a page: their number, -1 when it cannot be read now. */
static int page_of(Row *rows) {
    sqlite3 *db = NULL;
    sqlite3_stmt *q = NULL;
    int n = 0;
    bool ok = sqlite3_open_v2(library_path, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK &&
              sqlite3_busy_timeout(db, 200) == SQLITE_OK &&
              sqlite3_prepare_v2(db, "SELECT rowid, path, size, mtime FROM MEDIA_TABLE WHERE rowid > ?1 ORDER BY rowid LIMIT ?2", -1, &q,
                                 NULL) == SQLITE_OK;
    int rc = SQLITE_DONE;
    long long began = walk_row;
    if (ok) {
        sqlite3_bind_int64(q, 1, walk_row);
        sqlite3_bind_int(q, 2, PAGE_ROWS);
        while (n < PAGE_ROWS && (rc = sqlite3_step(q)) == SQLITE_ROW) {
            const char *path = (const char *)sqlite3_column_text(q, 1);
            walk_row = sqlite3_column_int64(q, 0);
            if (path && (rows[n].path = strdup(path))) {
                rows[n].size = (uint32_t)sqlite3_column_int64(q, 2);
                rows[n++].mtime = (uint32_t)sqlite3_column_int64(q, 3);
            }
        }
    }
    sqlite3_finalize(q);
    sqlite3_close(db);
    if (ok && (rc == SQLITE_DONE || rc == SQLITE_ROW))
        return n;
    while (n)
        free(rows[--n].path);
    walk_row = began; /* the same rows, the next time */
    return -1;
}
/* Tracks that left the library, deleted or moved, let go at the end of a walk, once they are many: the few stay, as those
 * of a second card that is out, which would be read again each time it came back. */
static void let_go(void) {
    pthread_mutex_lock(&lock);
    int seen = 0;
    merge();
    for (int i = 0; i < entry_count; i++)
        seen += (entries[i].seconds & SEEN) != 0;
    bool many = !latest_count && entry_count > seen + seen / 2 + lengths_spare;
    if (many) {
        int n = 0;
        for (int i = 0; i < entry_count; i++)
            if (entries[i].seconds & SEEN)
                entries[n++] = entries[i];
        entry_count = n;
    }
    pthread_mutex_unlock(&lock);
    if (many) {
        busy = true;
        write_whole(); /* the pass alone changes the entries: no lock */
        unwritten_count = 0;
        busy = false;
    }
}
static Row page[PAGE_ROWS];
static int page_at, page_count;
static void page_drop(void) {
    for (; page_at < page_count; page_at++)
        free(page[page_at].path);
    page_at = page_count = 0;
}
bool lengths_step(void) {
    bool idle = from.may_run(false);
    char *path = idle || from.may_run(true) ? wanted_take() : NULL;
    if (path) {
        read_one(path);
        free(path);
        return true;
    }
    if (!idle) {
        flush();
        return false;
    }
    int scans = from.scans();
    if (scans != walk_scans) { /* the first time, or the library may have changed */
        walk_scans = scans;
        walk_row = 0;
        walking = true;
        pthread_mutex_lock(&lock);
        for (int i = 0; i < entry_count; i++)
            entries[i].seconds &= ~SEEN;
        for (int i = 0; i < latest_count; i++)
            latest[i].seconds &= ~SEEN;
        pthread_mutex_unlock(&lock);
        page_drop();
    }
    while (page_at < page_count) {
        Row r = page[page_at++];
        pthread_mutex_lock(&lock);
        Entry *e = find(r.path);
        bool known = e && same(e, r.size, r.mtime), full = !e && entry_count + latest_count >= ENTRIES_MAX;
        if (e)
            e->seconds |= SEEN;
        pthread_mutex_unlock(&lock);
        if (full) /* no room to keep it: not read for nothing */
            known = true;
        if (!known)
            read_one(r.path);
        free(r.path);
        if (!known)
            return true;
    }
    if (walking) {
        page_at = 0;
        page_count = page_of(page);
        if (page_count < 0) { /* being written: later */
            page_count = 0;
            return false;
        }
        if (page_count > 0)
            return true;
        walking = false;
        let_go();
        flush();
        printf("OASIS_LENGTHS all read, kept=%d\n", lengths_kept());
    }
    if (unwritten_count && time(NULL) - unwritten_since >= FLUSH_AFTER_S)
        flush();
    return false;
}

static void *pass(void *unused) {
    (void)unused;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 19);
    for (int refused = 0;;) {
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        bool more = lengths_step();
        clock_gettime(CLOCK_MONOTONIC, &t1);
        pthread_mutex_lock(&lock);
        if (!more || !wanted_count) {
            /* Between two files nobody waits for, twice as long as the last one took. With a row waiting while a list moves,
             * look again soon, and not for ever so, as the screen may be dark. With nothing to do, until a row asks or 5 s,
             * for a scan that has ended or what is put by. */
            long us = (t1.tv_sec - t0.tv_sec) * 1000000L + (t1.tv_nsec - t0.tv_nsec) / 1000;
            refused = !more && wanted_count ? refused + 1 : 0;
            us = !more ? (!refused ? 5000000L : refused <= REFUSED_SOON ? 250000L : 2000000L) : us * 2 > 500000L ? 500000L : us * 2;
            struct timespec until;
            clock_gettime(CLOCK_MONOTONIC, &until);
            until.tv_sec += us / 1000000;
            until.tv_nsec += us % 1000000 * 1000;
            if (until.tv_nsec >= 1000000000)
                until.tv_sec++, until.tv_nsec -= 1000000000;
            pthread_cond_timedwait(&wake, &lock, &until);
        }
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}
bool lengths_open(const char *data_dir, const char *library_file, const LengthsFrom *with) {
    from = *with;
    snprintf(library_path, sizeof(library_path), "%s", library_file);
    if (snprintf(store_path, sizeof(store_path), "%s/lengths.bin", data_dir) >= (int)sizeof(store_path))
        return false;
    load();
    return true;
}
bool lengths_start(const char *data_dir, const char *library_file, const LengthsFrom *with) {
    pthread_t t;
    pthread_condattr_t clock;
    pthread_condattr_init(&clock);
    pthread_condattr_setclock(&clock, CLOCK_MONOTONIC); /* the day's clock can be set back, and a wait on it would grow */
    pthread_cond_init(&wake, &clock);
    pthread_condattr_destroy(&clock);
    if (!lengths_open(data_dir, library_file, with) || pthread_create(&t, NULL, pass, NULL))
        return false;
    pthread_detach(t);
    return true;
}
void lengths_close(void) {
    flush();
    page_drop();
    pthread_mutex_lock(&lock);
    free(entries);
    entries = NULL;
    entry_count = latest_count = 0;
    while (wanted_count)
        free(wanted[--wanted_count]);
    came = false;
    pthread_mutex_unlock(&lock);
    walk_scans = -1;
    walking = false;
}
int lengths_of(const char *path) {
    if (!path || !path[0] || !store_path[0])
        return LENGTH_NONE;
    pthread_mutex_lock(&lock);
    Entry *e = find(path);
    int seconds = e ? SECONDS(e) : LENGTH_UNKNOWN;
    if (!e) {
        int i = 0;
        while (i < wanted_count && strcmp(wanted[i], path))
            i++;
        char *ask = i < wanted_count ? wanted[i] : strdup(path);
        if (ask) {
            if (i == wanted_count && wanted_count == WANTED_MAX) /* the one asked for longest ago */
                free(wanted[i = 0]);
            else if (i == wanted_count)
                wanted_count++;
            memmove(wanted + i, wanted + i + 1, (size_t)(wanted_count - 1 - i) * sizeof(wanted[0]));
            wanted[wanted_count - 1] = ask;
            pthread_cond_signal(&wake);
        }
    }
    pthread_mutex_unlock(&lock);
    return seconds;
}
bool lengths_came(void) {
    if (!__atomic_load_n(&came, __ATOMIC_RELAXED)) /* asked each pass of the loop: no lock for the usual answer */
        return false;
    __atomic_store_n(&came, false, __ATOMIC_RELAXED); /* before the rows are filled: one that comes now is seen next time */
    return true;
}
bool lengths_busy(void) { return busy; }
int lengths_kept(void) {
    pthread_mutex_lock(&lock);
    int n = entry_count + latest_count;
    pthread_mutex_unlock(&lock);
    return n;
}

static uint32_t le32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
int wav_seconds(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return LENGTH_NONE;
    unsigned char b[20];
    uint32_t rate = 0;
    int seconds = LENGTH_NONE;
    if (fread(b, 1, 12, f) == 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WAVE", 4))
        for (int chunks = 0; chunks < 64 && fread(b, 1, 8, f) == 8; chunks++) {
            uint32_t size = le32(b + 4);
            if (!memcmp(b, "data", 4)) {
                struct stat st;
                long at = ftell(f);
                /* one still being written, or over 4 GB, says 0 or all ones: what is left of the file */
                if (at >= 0 && !fstat(fileno(f), &st) && (!size || size > st.st_size - at))
                    size = (uint32_t)(st.st_size - at);
                seconds = rate ? (int)((size + rate / 2) / rate) : LENGTH_NONE;
                break;
            }
            long skip = (long)size + (size & 1);
            if (!memcmp(b, "fmt ", 4) && size >= 16) {
                if (fread(b, 1, 16, f) != 16)
                    break;
                rate = le32(b + 8); /* bytes a second */
                skip -= 16;
            }
            if (fseek(f, skip, SEEK_CUR))
                break;
        }
    fclose(f);
    return seconds;
}
