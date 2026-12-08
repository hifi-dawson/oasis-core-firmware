/* The player checking for its own update over Wi-Fi, and downloading it (D336 to D339, docs/FIRMWARE-UPDATES-ONLINE.md
 * Task 4). By itself only while Wi-Fi is already joined, once a day, as the Over Wi-Fi setting says (D339); on the
 * listener's word whenever Wi-Fi is joined. It never switches Wi-Fi on or joins a network, and installs nothing: what it
 * downloads goes into Oasis's folder on the card (update_fetch.c), and Software update offers it (update.c).
 *
 * One thread at a time, joinable, so that the card can be taken back from it (update_online_release_card) before it is
 * lent or a Wi-Fi sync takes it. Everything the interface reads is a snapshot under one lock.
 *
 * Kept in <home>/update-online.txt, across starts and updates:
 *     address=<the feed address's SHA-256>   whose feed `seen` is of: another address starts again from 0
 *     seen=<build>                           the highest build taken from it: an older feed is no news (D337)
 *     checked=<time>                         the clock's time of the last check that finished
 *     told=<version>                         what Check only last told of, so as to tell of it once */
#include "update_online.h"
#include "src/system/core/sha256.h"
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    char address[65];
    unsigned long long seen;
    long long checked;
    char told[68];
} Kept;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static const OasisOnlineHost *host;
static int automatic;
static OasisOnline shown;          /* the snapshot */
static Kept kept;
static OasisOnlineRelease found;   /* what the last check found newer, for Download */
static bool have_found;
static int news;
static pthread_t worker;
static bool worker_live;           /* started and not yet joined */
static int stop_asked; /* read by the thread, set by the others: __atomic, as a plain flag is a race */
static long long joined_at = -1;   /* uptime Wi-Fi was seen joined from, -1 while it isn't */
static long long retry_at;         /* uptime before which nothing is checked by itself */
static int bad_files;              /* files that came whole and were not taken, today */
static long long bad_day;

void update_online_address(const char *home, bool release, char *out, size_t size) {
    snprintf(out, size, "%s", ONLINE_ADDRESS);
    if (release || !home)
        return;
    char path[400], line[600] = "";
    snprintf(path, sizeof(path), "%s/update-address.txt", home);
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    if (!fgets(line, sizeof(line), f))
        line[0] = 0;
    fclose(f);
    line[strcspn(line, "\r\n")] = 0;
    if (update_online_address_ok(line, false))
        snprintf(out, size, "%s", line);
}
bool update_online_address_ok(const char *url, bool release) {
    if (!url || strlen(url) > 500 || strchr(url, ' '))
        return false;
    if (!strncmp(url, "https://", 8))
        return url[8] && url[8] != '/';
    return !release && !strncmp(url, "http://", 7) && url[7] && url[7] != '/';
}

/* What is kept, read and written whole. */
static void kept_path(char *out, size_t size) { snprintf(out, size, "%s/update-online.txt", host->home); }
static void address_key(const char *address, char out[65]) {
    sha256_ctx c;
    sha256_init(&c);
    sha256_update(&c, address, strlen(address));
    sha256_final_hex(&c, out);
}
static void kept_read(void) {
    char path[400], line[200], key[65];
    memset(&kept, 0, sizeof(kept));
    kept_path(path, sizeof(path));
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *value = strchr(line, '=');
        if (!value)
            continue;
        *value++ = 0;
        if (!strcmp(line, "address"))
            snprintf(kept.address, sizeof(kept.address), "%s", value);
        else if (!strcmp(line, "seen"))
            kept.seen = strtoull(value, NULL, 10);
        else if (!strcmp(line, "checked"))
            kept.checked = strtoll(value, NULL, 10);
        else if (!strcmp(line, "told"))
            snprintf(kept.told, sizeof(kept.told), "%s", value);
    }
    if (f)
        fclose(f);
    address_key(host->address ? host->address : "", key);
    if (strcmp(kept.address, key)) { /* another address: what was seen of the last one says nothing of this one */
        memset(&kept, 0, sizeof(kept));
        snprintf(kept.address, sizeof(kept.address), "%s", key);
    }
}
static void kept_write(void) {
    char path[400], spare[420], text[400];
    kept_path(path, sizeof(path));
    snprintf(spare, sizeof(spare), "%s.new", path);
    int n = snprintf(text, sizeof(text), "address=%s\nseen=%llu\nchecked=%lld\ntold=%s\n", kept.address, kept.seen, kept.checked,
                     kept.told);
    int fd = open(spare, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    bool ok = fd >= 0 && write(fd, text, (size_t)n) == n && !fsync(fd);
    if (fd >= 0)
        close(fd);
    if (!ok || rename(spare, path)) {
        printf("OASIS_UPDATE_ONLINE cannot keep what it checked: %s\n", strerror(errno));
        unlink(spare);
    }
}

/* The snapshot, changed under the lock. */
static void say(int state) {
    pthread_mutex_lock(&lock);
    shown.state = state;
    shown.last_checked = kept.checked;
    shown.serial++;
    pthread_mutex_unlock(&lock);
}
static void say_release(int state, const OasisOnlineRelease *r, unsigned long got, unsigned long of) {
    pthread_mutex_lock(&lock);
    shown.state = state;
    shown.got = got;
    shown.of = of;
    snprintf(shown.version, sizeof(shown.version), "%s", r ? r->version : "");
    snprintf(shown.notes, sizeof(shown.notes), "%s", r ? r->notes : "");
    shown.last_checked = kept.checked;
    shown.serial++;
    pthread_mutex_unlock(&lock);
}
static void tell(int what) {
    pthread_mutex_lock(&lock);
    news = what;
    pthread_mutex_unlock(&lock);
}

static bool go_on(void *ctx) {
    (void)ctx;
    return !__atomic_load_n(&stop_asked, __ATOMIC_SEQ_CST) && host->wifi_joined() && host->card_free();
}
static void progress(void *ctx, unsigned long got, unsigned long of) {
    (void)ctx;
    pthread_mutex_lock(&lock);
    shown.got = got;
    shown.of = of;
    shown.serial++;
    pthread_mutex_unlock(&lock);
}

/* One whole small file of the service's: true with its body when it answered 200. */
static bool fetch_small(const char *url, char **body, size_t *n, int *status) {
    *body = NULL;
    *n = 0;
    *status = 0;
    if (!host->get_small(url, FEED_LONGEST + 1, body, n, status))
        return false;
    if (*status != 200) {
        free(*body);
        *body = NULL;
        *n = 0;
    }
    return true;
}

/* The download of r, by the setting or on the listener's word. */
static void download(const OasisOnlineRelease *r) {
    bool charging = false;
    int level = host->battery(&charging);
    if (level < ONLINE_BATTERY_LEAST && !charging) {
        printf("OASIS_UPDATE_ONLINE %s waits for the battery: %d %%\n", r->version, level);
        say_release(ONLINE_BATTERY, r, 0, r->size);
        return;
    }
    say_release(ONLINE_DOWNLOADING, r, 0, r->size);
    OasisFetchOps ops = {host->get_range, go_on, host->free_bytes, progress, NULL};
    int got = update_fetch(host->card, host->address, r, &ops);
    long long today = host->now() / ONLINE_DAY;
    switch (got) {
    case FETCH_DONE:
        say_release(ONLINE_DOWNLOADED, r, r->size, r->size);
        tell(ONLINE_NEWS_DOWNLOADED);
        break;
    case FETCH_HAD:
        say_release(ONLINE_DOWNLOADED, r, r->size, r->size);
        break;
    case FETCH_STOPPED:
        say_release(ONLINE_STOPPED, r, 0, r->size);
        break;
    case FETCH_NO_ROOM:
        say_release(ONLINE_NO_ROOM, r, 0, r->size);
        break;
    case FETCH_BAD_FILE: /* three in a day, and nothing more by itself until the next */
        if (bad_day != today)
            bad_day = today, bad_files = 0;
        if (++bad_files >= 3)
            retry_at = host->uptime() + ONLINE_DAY;
        say_release(ONLINE_FAILED, r, 0, r->size);
        break;
    default:
        retry_at = host->uptime() + ONLINE_RETRY;
        say_release(ONLINE_FAILED, r, 0, r->size);
    }
}

/* A check: the clock, the feed and its .sig, judged; then a download or a word, as the setting and the asking say. */
static void check(bool by_hand) {
    say(ONLINE_CHECKING);
    if (!update_online_address_ok(host->address, host->release)) {
        printf("OASIS_UPDATE_ONLINE this build takes no such address\n");
        say(ONLINE_FAILED);
        return;
    }
    if (host->now() < host->built) {
        printf("OASIS_UPDATE_ONLINE the clock is earlier than this build: asking the network's time\n");
        host->clock_sync(15);
        if (host->now() < host->built) {
            retry_at = host->uptime() + ONLINE_RETRY;
            say(ONLINE_CLOCK);
            return;
        }
    }
    char sig_url[600], shown_url[600];
    snprintf(sig_url, sizeof(sig_url), "%s.sig", host->address);
    update_mask_address(host->address, shown_url, sizeof(shown_url));
    char *feed = NULL, *sig = NULL;
    size_t n = 0, sig_n = 0;
    int status = 0, sig_status = 0;
    if (!fetch_small(host->address, &feed, &n, &status)) {
        printf("OASIS_UPDATE_ONLINE %s did not answer\n", shown_url);
        retry_at = host->uptime() + ONLINE_RETRY;
        say(ONLINE_FAILED);
        return;
    }
    if (status == 404) { /* no feed there yet (D338): nothing new, and checked */
        printf("OASIS_UPDATE_ONLINE %s answered 404: no feed there\n", shown_url);
        kept.checked = host->now();
        kept_write();
        say(ONLINE_NOTHING);
        return;
    }
    if (status != 200 || !fetch_small(sig_url, &sig, &sig_n, &sig_status) || sig_status != 200) {
        printf("OASIS_UPDATE_ONLINE %s answered %d, its .sig %d\n", shown_url, status, sig_status);
        free(feed);
        free(sig);
        retry_at = host->uptime() + ONLINE_RETRY;
        say(ONLINE_FAILED);
        return;
    }
    OasisOnlineRelease r;
    unsigned long long seen = kept.seen;
    int judged = update_feed_judge(feed, n, sig, sig_n, &seen, &r);
    free(feed);
    free(sig);
    printf("OASIS_UPDATE_ONLINE %s: %d%s%s\n", shown_url, judged, judged == FEED_NEWER ? ", " : "", judged == FEED_NEWER ? r.version : "");
    if (judged != FEED_NEWER && judged != FEED_NOTHING && judged != FEED_ROLLED_BACK) {
        retry_at = host->uptime() + ONLINE_RETRY;
        say(ONLINE_FAILED);
        return;
    }
    kept.seen = seen;
    kept.checked = host->now();
    kept_write();
    if (judged != FEED_NEWER) {
        if (judged == FEED_NOTHING) /* withdrawn, or this build is as new: the download is of nothing offered */
            update_fetch_forget(host->card);
        pthread_mutex_lock(&lock);
        have_found = false;
        pthread_mutex_unlock(&lock);
        say_release(ONLINE_NOTHING, NULL, 0, 0);
        return;
    }
    pthread_mutex_lock(&lock);
    found = r;
    have_found = true;
    int how = automatic;
    pthread_mutex_unlock(&lock);
    bool fetch = how == ONLINE_AUTO_DOWNLOAD || (by_hand && how == ONLINE_AUTO_NONE);
    if (fetch) {
        download(&r);
        return;
    }
    /* Check only: said, and fetched on Download. One already downloaded is said as such. */
    if (update_fetch_has(host->card, &r)) {
        say_release(ONLINE_DOWNLOADED, &r, r.size, r.size);
        return;
    }
    say_release(ONLINE_FOUND, &r, 0, r.size);
    if (strcmp(kept.told, r.version)) {
        snprintf(kept.told, sizeof(kept.told), "%s", r.version);
        kept_write();
        tell(ONLINE_NEWS_FOUND);
    }
}

typedef struct {
    bool by_hand, download_only;
} Job;
static void *work(void *arg) {
    Job job = *(Job *)arg;
    free(arg);
    if (job.download_only) {
        pthread_mutex_lock(&lock);
        OasisOnlineRelease r = found;
        pthread_mutex_unlock(&lock);
        download(&r);
    } else
        check(job.by_hand);
    pthread_mutex_lock(&lock);
    shown.running = false;
    shown.serial++;
    pthread_mutex_unlock(&lock);
    return NULL;
}
/* A job on a thread of its own: false where one is running. */
static bool begin(bool by_hand, bool download_only) {
    pthread_mutex_lock(&lock);
    if (shown.running) {
        pthread_mutex_unlock(&lock);
        return false;
    }
    bool join = worker_live;
    worker_live = false;
    pthread_mutex_unlock(&lock);
    if (join) /* the last one has finished: its thread is let go */
        pthread_join(worker, NULL);
    Job *job = malloc(sizeof(*job));
    if (!job)
        return false;
    *job = (Job){by_hand, download_only};
    __atomic_store_n(&stop_asked, 0, __ATOMIC_SEQ_CST);
    pthread_mutex_lock(&lock);
    shown.running = true;
    shown.serial++;
    bool started = !pthread_create(&worker, NULL, work, job);
    worker_live = started;
    if (!started)
        shown.running = false;
    pthread_mutex_unlock(&lock);
    if (!started)
        free(job);
    return started;
}

void update_online_start(const OasisOnlineHost *h, int how) {
    update_online_reset();
    host = h;
    automatic = how;
    kept_read();
    shown.last_checked = kept.checked;
}
void update_online_set_auto(int how) {
    pthread_mutex_lock(&lock);
    automatic = how;
    shown.serial++;
    pthread_mutex_unlock(&lock);
}
int update_online_auto(void) {
    pthread_mutex_lock(&lock);
    int how = automatic;
    pthread_mutex_unlock(&lock);
    return how;
}
void update_online_get(OasisOnline *out) {
    pthread_mutex_lock(&lock);
    *out = shown;
    pthread_mutex_unlock(&lock);
}
void update_online_tick(void) {
    if (!host)
        return;
    long long up = host->uptime();
    if (!host->wifi_joined()) {
        joined_at = -1;
        return;
    }
    if (joined_at < 0)
        joined_at = up;
    pthread_mutex_lock(&lock);
    bool running = shown.running;
    int how = automatic;
    pthread_mutex_unlock(&lock);
    if (running || how == ONLINE_AUTO_NONE || up - joined_at < ONLINE_SETTLE || up < retry_at || !host->card_free())
        return;
    long long now = host->now();
    if (!kept.checked || now < kept.checked || now - kept.checked >= ONLINE_DAY)
        begin(false, false);
}
bool update_online_check(bool by_hand) {
    if (!host)
        return false;
    if (!host->wifi_joined()) {
        say(ONLINE_NO_WIFI);
        return false;
    }
    return begin(by_hand, false);
}
bool update_online_download(void) {
    pthread_mutex_lock(&lock);
    bool have = have_found;
    pthread_mutex_unlock(&lock);
    if (!host || !have)
        return false;
    if (!host->wifi_joined()) {
        say(ONLINE_NO_WIFI);
        return false;
    }
    return begin(true, true);
}
void update_online_stop(void) { __atomic_store_n(&stop_asked, 1, __ATOMIC_SEQ_CST); }
void update_online_release_card(void) {
    pthread_mutex_lock(&lock);
    bool join = worker_live;
    worker_live = false;
    pthread_mutex_unlock(&lock);
    if (!join)
        return;
    __atomic_store_n(&stop_asked, 1, __ATOMIC_SEQ_CST);
    pthread_join(worker, NULL);
    __atomic_store_n(&stop_asked, 0, __ATOMIC_SEQ_CST);
}
int update_online_news(void) {
    pthread_mutex_lock(&lock);
    int said = news;
    news = ONLINE_NEWS_NONE;
    pthread_mutex_unlock(&lock);
    return said;
}
void update_online_reset(void) {
    update_online_release_card();
    pthread_mutex_lock(&lock);
    host = NULL;
    automatic = ONLINE_AUTO_DOWNLOAD;
    memset(&shown, 0, sizeof(shown));
    memset(&kept, 0, sizeof(kept));
    memset(&found, 0, sizeof(found));
    have_found = false;
    news = ONLINE_NEWS_NONE;
    joined_at = -1;
    retry_at = 0;
    bad_files = 0;
    bad_day = 0;
    pthread_mutex_unlock(&lock);
}
