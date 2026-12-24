/* The last sync, however it was done (D462), on the host:
 *
 *   cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wno-format-truncation -fsanitize=address,undefined -I src \
 *      tools/last-sync-test.c src/last_sync.c src/ws_json.c -lpthread -o /tmp/last-sync-test
 *   /tmp/last-sync-test /tmp/last-sync      a made-up card and the player's own file, in a folder of their own
 *
 * The rules are Android's (its CardSyncTest), but for what the player knows better: whether the card was lent. */
#include "last_sync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>

static int failures;
static void check(const char *what, bool ok) {
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}
static char card[512], kept[600];
#define T0 1766438040LL /* seconds */
#define MIN 60
#define DAY 86400

static void put(const char *name, const char *text, long long at) {
    char path[900];
    snprintf(path, sizeof(path), "%s/.oasis-sync", card);
    mkdir(card, 0755);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/.oasis-sync/%s", card, name);
    if (!text) {
        unlink(path);
        return;
    }
    FILE *f = fopen(path, "w");
    if (!f)
        exit(2);
    fputs(text, f);
    fclose(f);
    utime(path, &(struct utimbuf){at, at});
}
/* A record as the Mac writes it, its keys by name. copying: NULL for none, else the array's inside. */
static const char *json(const char *id, const char *computer, long long synced, bool going, const char *copying, int files, bool changed) {
    static char out[8192];
    char when[40];
    time_t t = (time_t)synced;
    struct tm tm;
    gmtime_r(&t, &tm);
    strftime(when, sizeof(when), "%Y-%m-%dT%H:%M:%SZ", &tm);
    int n = snprintf(out, sizeof(out), "{\"cardID\":\"%s\",%s", id, changed ? "\"changed\":[\"Music/A\"]," : "");
    if (copying)
        n += snprintf(out + n, sizeof(out) - n, "\"copying\":[%s],", copying);
    n += snprintf(out + n, sizeof(out) - n, "\"files\":[");
    for (int i = 0; i < files; i++)
        n += snprintf(out + n, sizeof(out) - n, "%s{\"path\":\"Music/A/%d.flac\",\"track\":\"t%d\"}", i ? "," : "", i, i);
    snprintf(out + n, sizeof(out) - n, "],\"format\":1,\"inProgress\":%s,\"library\":{\"computer\":\"%s\",\"id\":\"L\"},\"synced\":\"%s\"}",
             going ? "true" : "false", computer, when);
    return out;
}
static void done_at(const char *id, const char *computer, long long at) { put("sync.json", json(id, computer, at, false, NULL, 2, true), at); }
static void cut_at(const char *id, long long before, long long at) { put("sync.json", json(id, "Studio Mac", before, true, "\"Music/B/1.flac\"", 2, true), at); }

/* Oasis started: the card looked at, and its record read if it is news. True when it was. */
static bool start(bool returned, const LastSyncWifi *w, long long now) {
    last_sync_open(kept);
    bool owed = last_sync_look(card, returned);
    if (owed)
        last_sync_read(card, w, now);
    return owed;
}
static void fresh(void) {
    put("sync.json", NULL, 0);
    put("sync-previous.json", NULL, 0);
    unlink(kept);
    last_sync_open(kept);
}
static LastSyncWifi wifi(long long ended, bool finished) { return (LastSyncWifi){"Studio Mac", ended - 5 * MIN, ended, finished}; }

int main(int argc, char **argv) {
    if (argc < 2)
        return 2;
    snprintf(card, sizeof(card), "%s/card", argv[1]);
    snprintf(kept, sizeof(kept), "%s/last-sync.json", argv[1]);
    LastSyncOther o;
    LastSyncWifi w = wifi(T0, true);

    puts("what a record says");
    fresh();
    check("no record: nothing to read, and no sync", !start(false, NULL, T0) && !last_sync_other(NULL, &o) && !last_sync_unread());
    done_at("C1", "Studio Mac", T0);
    check("a sync that ended is read once", start(false, NULL, T0) && last_sync_other(NULL, &o) && !strcmp(o.computer, "Studio Mac") &&
                                                o.state == LAST_SYNC_FINISHED && o.ended == T0);
    check("a card never seen: how is not said", o.how == LAST_SYNC_UNKNOWN);
    memset(&o, 0, sizeof(o));
    check("the next start reads nothing and still knows it", !start(false, NULL, T0 + DAY) && last_sync_other(NULL, &o) && o.ended == T0);
    fresh();
    cut_at("C1", T0 - DAY, T0);
    check("one cut off has no time", start(false, NULL, T0) && last_sync_other(NULL, &o) && o.state == LAST_SYNC_UNFINISHED && !o.ended);
    fresh();
    put("sync.json", json("C1", "Studio Mac", T0 - DAY, true, NULL, 2, true), T0);
    check("nor has one with no list of what it copies", start(false, NULL, T0) && last_sync_other(NULL, &o) && o.state == LAST_SYNC_UNFINISHED && !o.ended);
    fresh();
    put("sync.json", json("C1", "Studio Mac", T0, true, "", 2, true), T0);
    check("one stopped on the computer has its time", start(false, NULL, T0) && last_sync_other(NULL, &o) && o.state == LAST_SYNC_STOPPED && o.ended == T0);
    fresh();
    put("sync.json", json("C1", "Studio Mac", T0, false, NULL, 0, false), T0);
    check("a card just formatted has no sync", start(false, NULL, T0) && !last_sync_other(NULL, &o) && !last_sync_unread() && !start(false, NULL, T0));
    static const char *const BAD[] = {"", "{\"cardID\":", "[]", "{\"files\":[]}", "{\"cardID\":\"C1\"}x"};
    for (size_t i = 0; i < sizeof(BAD) / sizeof(BAD[0]); i++) {
        fresh();
        put("sync.json", BAD[i], T0);
        check("one that doesn't read is said to be that", start(false, NULL, T0) && !last_sync_other(NULL, &o) && last_sync_unread());
        check("and is tried again at the next start", start(false, NULL, T0));
    }
    fresh();
    put("sync-previous.json", json("C1", "Studio Mac", T0 - DAY, false, NULL, 2, true), T0 - DAY);
    check("the one before stands in for one the card lost", start(false, NULL, T0) && last_sync_other(NULL, &o) && o.state == LAST_SYNC_UNFINISHED && !o.ended);
    put("sync.json", "{\"cardID\":", T0);
    check("and for one it lost part of", start(false, NULL, T0) && last_sync_other(NULL, &o) && o.state == LAST_SYNC_UNFINISHED && !last_sync_unread());
    fresh();
    put("sync.json", "{\"cardID\":\"C1\",\"library\":{\"computer\":7},\"synced\":true,\"inProgress\":\"yes\",\"files\":{\"a\":1},\"copying\":3,\"changed\":[\"x\"]}", T0);
    check("wrong kinds of values are not trusted", start(false, NULL, T0) && last_sync_other(NULL, &o) && !o.computer[0] && !o.ended && o.state == LAST_SYNC_FINISHED);
    fresh();
    char big[4000];
    memset(big, 'x', sizeof(big));
    big[sizeof(big) - 1] = 0;
    put("sync.json", json("C1", big, T0, false, NULL, 1, true), T0);
    check("nor a name of any length", start(false, NULL, T0) && last_sync_other(NULL, &o) && strlen(o.computer) < LAST_SYNC_NAME);

    puts("whose it was");
    fresh();
    done_at("C1", "Studio Mac", T0);
    start(false, NULL, T0);
    done_at("C1", "Studio Mac", T0 + DAY);
    check("changed while the card was lent: by cable", start(true, NULL, T0 + DAY) && last_sync_other(NULL, &o) && o.how == LAST_SYNC_CABLE && o.ended == T0 + DAY);
    done_at("C1", "Studio Mac", T0 + 2 * DAY);
    check("changed while it was out: in a card reader", start(false, NULL, T0 + 2 * DAY) && last_sync_other(NULL, &o) && o.how == LAST_SYNC_READER);
    fresh();
    mkdir(card, 0755);
    start(false, NULL, T0);
    done_at("C1", "Studio Mac", T0);
    check("a new card's first sync, lent: by cable", start(true, NULL, T0) && last_sync_other(NULL, &o) && o.how == LAST_SYNC_CABLE);
    fresh();
    done_at("C1", "Studio Mac", T0);
    last_sync_open(kept);
    check("a start that ended before the record was read", last_sync_look(card, true));
    check("still owes it at the next", start(false, NULL, T0) && last_sync_other(NULL, &o));

    fresh();
    done_at("C1", "Studio Mac", T0);
    last_sync_wifi_left(card, "Studio Mac", T0);
    check("a Wi-Fi sync is never another", !start(false, &w, T0 + DAY) && !last_sync_other(&w, &o));
    done_at("C1", "Studio Mac", T0 + DAY);
    last_sync_wifi_left(card, "Studio Mac", T0 + DAY);
    check("nor is one after it that changed nothing", !start(false, &w, T0 + 2 * DAY) && !last_sync_other(&w, &o));
    cut_at("C1", T0 + DAY, T0 + 2 * DAY);
    check("one cut off since is newest", start(true, &w, T0 + 2 * DAY) && last_sync_other(&w, &o) && o.state == LAST_SYNC_UNFINISHED && o.how == LAST_SYNC_CABLE);
    fresh();
    done_at("C1", "Studio Mac", T0);
    last_sync_wifi_left(card, "Studio Mac", T0);
    done_at("C1", "Studio Mac", T0 - DAY);
    check("an Undo on the computer is no newer sync", start(false, &w, T0 + DAY) && !last_sync_other(&w, &o));
    done_at("C1", "PC", T0 - DAY + 1);
    check("another computer's record is one", start(false, &w, T0 + DAY) && last_sync_other(&w, &o) && !strcmp(o.computer, "PC"));

    puts("a FAT card's dates in another time zone");
    fresh();
    done_at("C1", "Studio Mac", T0);
    last_sync_wifi_left(card, "Studio Mac", T0);
    done_at("C1", "Studio Mac", T0);
    put("sync.json", json("C1", "Studio Mac", T0, false, NULL, 2, true), T0 + 330 * MIN);
    check("the same file moved by whole quarters of an hour is the same", !start(false, &w, T0 + DAY) && !last_sync_other(&w, &o));
    put("sync.json", json("C1", "Studio Mac", T0 + 400 * MIN + 7, false, NULL, 2, true), T0 + 400 * MIN + 7);
    check("moved by any other time, it is another", start(true, &w, T0 + DAY) && last_sync_other(&w, &o));

    puts("from before the update, and other cards");
    fresh();
    done_at("C1", "Studio Mac", T0 - MIN);
    check("the Wi-Fi sync kept is the record's", start(false, &w, T0 + DAY) && !last_sync_other(&w, &o));
    fresh();
    LastSyncWifi stopped = wifi(T0, false);
    cut_at("C1", T0 - 9 * DAY, T0 + DAY);
    check("one that was cut off too", start(false, &stopped, T0 + DAY) && !last_sync_other(&stopped, &o));
    fresh();
    done_at("C2", "Studio Mac", T0 - DAY);
    check("an older card isn't newer", start(false, &w, T0 + DAY) && !last_sync_other(&w, &o));
    done_at("C3", "Studio Mac", T0 + DAY);
    check("a newer one is", start(false, &w, T0 + DAY) && last_sync_other(&w, &o) && o.how == LAST_SYNC_UNKNOWN);

    puts("Wi-Fi after another way");
    fresh();
    done_at("C1", "Studio Mac", T0);
    last_sync_wifi_left(card, "Studio Mac", T0);
    done_at("C1", "Studio Mac", T0 + DAY);
    start(true, &w, T0 + DAY);
    done_at("C1", "Studio Mac", T0 + 2 * DAY);
    last_sync_wifi_left(card, "Studio Mac", T0 + 2 * DAY);
    check("one that changed nothing leaves the cable's shown", last_sync_other(&w, &o) && o.ended == T0 + DAY && !start(false, &w, T0 + 3 * DAY) &&
                                                                   last_sync_other(&w, &o));
    LastSyncWifi later = wifi(T0 + 2 * DAY, true);
    check("one that did something takes its place", !last_sync_other(&later, &o));

    puts("a Wi-Fi sync the player went off in");
    fresh();
    done_at("C1", "Studio Mac", T0);
    last_sync_wifi_left(card, "Studio Mac", T0);
    char who[LAST_SYNC_NAME];
    long long at = 0;
    check("none: nothing said", !last_sync_cut_off(who, sizeof(who), &at));
    last_sync_wifi_began("Studio Mac", T0 + DAY);
    cut_at("C1", T0, T0 + DAY + MIN);
    last_sync_open(kept);
    check("it is told once, whose and when", last_sync_cut_off(who, sizeof(who), &at) && !strcmp(who, "Studio Mac") && at == T0 + DAY &&
                                                 !last_sync_cut_off(who, sizeof(who), &at));
    LastSyncWifi off = {"Studio Mac", T0 + DAY, T0 + DAY, false};
    check("and its record is not another's", start(false, &off, T0 + 2 * DAY) && !last_sync_other(&off, &o));
    last_sync_wifi_began("Studio Mac", T0 + DAY);
    last_sync_wifi_over();
    last_sync_open(kept);
    check("one that ended here says nothing", !last_sync_cut_off(who, sizeof(who), &at));
    put("sync.json", NULL, 0);
    last_sync_wifi_left(card, "Studio Mac", T0 + DAY);
    cut_at("C1", T0, T0 + DAY + MIN);
    check("a card taken out during one: not told as another", start(false, &off, T0 + 2 * DAY) && !last_sync_other(&off, &o));

    puts("its own file");
    FILE *f = fopen(kept, "w");
    fputs("{\"marks\":[1,{\"card\":2}],\"other\":{\"state\":99},\"began\":[],\"owed\":7}", f);
    fclose(f);
    last_sync_open(kept);
    check("damaged, it is as none", !last_sync_other(NULL, &o) && !last_sync_cut_off(who, sizeof(who), &at));
    fresh();
    for (int i = 0; i < LAST_SYNC_CARDS + 20; i++) {
        char id[20];
        snprintf(id, sizeof(id), "N%d", i);
        done_at(id, "Studio Mac", T0 + i);
        start(false, NULL, T0 + i);
    }
    struct stat st;
    check("cards past count are let go of", !stat(kept, &st) && st.st_size < 20000 && !start(false, NULL, T0 + DAY));
    done_at("N0", "Studio Mac", T0);
    check("the oldest first", start(false, NULL, T0 + DAY));

    printf(failures ? "LAST_SYNC_FAILED %d\n" : "LAST_SYNC_OK\n", failures);
    return failures != 0;
}
