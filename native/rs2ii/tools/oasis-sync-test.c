/* Host test of oasis_sync.c (D220), on any computer with a C compiler:
 *   cc -std=c11 -Wall -Wextra -Werror -I src tools/oasis-sync-test.c src/oasis_sync.c -o oasis-sync-test
 *   ./oasis-sync-test <empty folder, for the made-up card>
 * It writes a player's snapshot, takes in a to-player.json as Oasis Core for Mac writes it (pretty, sorted keys,
 * "\/" in paths), reads the folders a sync changed, and leaves the card for the computer's side to read. */
#include "oasis_sync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", name);
    if (!ok)
        failures++;
}
static char *slurp(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1);
    size_t got = fread(b, 1, (size_t)n, f);
    b[got] = 0;
    fclose(f);
    return b;
}
static void put(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
}

typedef struct {
    int count;
    char paths[8][256];
    OasisSyncTrack tracks[8];
    int all, all_at, noted_first; /* asked to keep it, with how many given; the file noted as taken in by then */
    char noted[1200];
} Taken;
static void take(const OasisSyncTrack *t, void *user) {
    Taken *k = user;
    if (k->count >= 8)
        return;
    snprintf(k->paths[k->count], 256, "%s", t->path);
    k->tracks[k->count] = *t;
    k->tracks[k->count].path = k->paths[k->count];
    k->count++;
}

static void all_given(void *user) {
    Taken *k = user;
    k->all++;
    k->all_at = k->count;
    k->noted_first |= !access(k->noted, F_OK);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <empty folder>\n", argv[0]);
        return 2;
    }
    const char *card = argv[1];
    char path[1200];

    char id[64];
    oasis_sync_player_id("RS2 II", "A1B2:C3", id, sizeof(id));
    check("player ID from product and serial", !strcmp(id, "RS2-II-A1B2C3"));
    oasis_sync_player_id("R3 Pro II", "", id, sizeof(id));
    check("no serial, no ID", id[0] == 0);
    oasis_sync_player_id("HiBy R3 Pro II", "0123", id, sizeof(id));

    check("time with Z", oasis_sync_parse_time("2026-11-12T17:31:55Z") == 1794504715LL);
    check("time with fractions", oasis_sync_parse_time("2026-11-12T17:31:55.250Z") == 1794504715LL);
    check("time with an offset", oasis_sync_parse_time("2026-11-12T18:31:55+01:00") == 1794504715LL);
    check("not a time", oasis_sync_parse_time("yesterday") == -1 && oasis_sync_parse_time("2026-13-01T00:00:00Z") == -1);
    check("the epoch, and a leap day", oasis_sync_parse_time("1970-01-01T00:00:00Z") == 0 && oasis_sync_parse_time("2024-02-29T12:00:00Z") == 1709208000LL);
    char when[40];
    oasis_sync_format_time(1794504715LL, when, sizeof(when));
    check("time written", !strcmp(when, "2026-11-12T17:31:55Z"));

    /* The snapshot. */
    OasisSyncPlayer who = {.player_id = id, .model = "HiBy R3 Pro II", .firmware = "Oasis Core (1.4)"};
    OasisSyncTrack tracks[] = {
        {.path = "Music/Artist A/Album 1/01 One.flac", .plays = 5, .last_played = 1794504715LL, .favorite = 1, .rating = -1, .position = -1, .finished = -1},
        {.path = "Music/Björk/\"Quoted\" \\ name.flac", .plays = 0, .favorite = 0, .rating = -1, .position = -1, .finished = -1},
        {.path = "Audiobooks/Book/Part 2.m4a", .plays = -1, .favorite = -1, .rating = -1, .position = 812.5, .finished = 0},
    };
    OasisSyncPlayed hist[] = {{.path = "Music/Artist A/Album 1/01 One.flac", .when = 1794504715LL}};
    check("snapshot written", oasis_sync_write(card, &who, tracks, 3, hist, 1, 1794504800LL));
    snprintf(path, sizeof(path), "%s/.oasis/sync/%s-listening.json", card, id);
    char *snap = slurp(path);
    check("its fields", snap && strstr(snap, "\"playerID\":\"HiBy-R3-Pro-II-0123\"") && strstr(snap, "\"written\":\"2026-11-12T17:33:20Z\"")
                            && strstr(snap, "\"plays\":5") && strstr(snap, "\"favorite\":true") && strstr(snap, "\"position\":812.500")
                            && !strstr(snap, "tookIn"));
    check("names escaped", snap && strstr(snap, "Bj\xc3\xb6rk/\\\"Quoted\\\" \\\\ name.flac"));
    free(snap);
    snprintf(path, sizeof(path), "%s/.oasis/device.json", card);
    snap = slurp(path);
    check("device.json", snap && strstr(snap, "\"model\":\"HiBy R3 Pro II\"") && strstr(snap, "\"playerID\":\"HiBy-R3-Pro-II-0123\""));
    free(snap);

    /* Which Oasis it is and for which program (D330), where it is said: after the firmware, in both. */
    OasisSyncPlayer said = {.player_id = "Said-1", .model = "HiBy R1", .firmware = "Oasis Core on 1.3.0", .version = "0.9.0-beta.2", .program = "hiby"};
    check("a snapshot with the version", oasis_sync_write(card, &said, NULL, 0, NULL, 0, 1794504800LL));
    snprintf(path, sizeof(path), "%s/.oasis/device.json", card);
    snap = slurp(path);
    check("device.json says the version and the program",
          snap && !strcmp(snap, "{\"model\":\"HiBy R1\",\"playerID\":\"Said-1\",\"firmware\":\"Oasis Core on 1.3.0\",\"version\":\"0.9.0-beta.2\",\"program\":\"hiby\"}\n"));
    free(snap);
    snprintf(path, sizeof(path), "%s/.oasis/sync/Said-1-listening.json", card);
    snap = slurp(path);
    check("the snapshot too", snap && strstr(snap, "\"firmware\":\"Oasis Core on 1.3.0\",\"version\":\"0.9.0-beta.2\",\"program\":\"hiby\",\"written\""));
    free(snap);
    unlink(path);
    said.version = "";
    said.program = "";
    check("with neither", oasis_sync_write(card, &said, NULL, 0, NULL, 0, 1794504800LL));
    snap = slurp(path);
    check("…the snapshot says neither", snap && !strstr(snap, "\"version\"") && !strstr(snap, "\"program\""));
    free(snap);
    unlink(path);
    check("written again as it was", oasis_sync_write(card, &who, tracks, 3, hist, 1, 1794504800LL));
    snprintf(path, sizeof(path), "%s/.oasis/device.json", card);
    snap = slurp(path);
    check("…and device.json says neither, where they aren't set", snap && !strstr(snap, "\"version\"") && !strstr(snap, "\"program\""));
    free(snap);

    /* Nothing from the computer yet. */
    Taken k = {0};
    check("no to-player.json: -1", oasis_sync_take_in(card, id, take, all_given, &k) == -1 && k.count == 0);

    /* What the computer has, as Oasis Core for Mac writes it. */
    snprintf(path, sizeof(path), "%s/.oasis-sync", card);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/.oasis-sync/to-player.json", card);
    put(path, "{\n  \"format\" : 1,\n  \"library\" : {\n    \"computer\" : \"Mac\",\n    \"id\" : \"L\",\n    \"name\" : \"Music\"\n  },\n"
              "  \"tracks\" : [\n    {\n      \"favorite\" : true,\n      \"lastPlayed\" : \"2026-11-12T17:31:55Z\",\n"
              "      \"path\" : \"Music\\/Artist A\\/Album 1\\/01 One.flac\",\n      \"plays\" : 12,\n      \"rating\" : 4\n    },\n"
              "    {\n      \"favorite\" : false,\n      \"finished\" : true,\n      \"path\" : \"Audiobooks\\/Book\\/Part 2.m4a\",\n"
              "      \"plays\" : 0,\n      \"position\" : 1200.25\n    },\n"
              "    {\n      \"favorite\" : false,\n      \"path\" : \"Music\\/Bj\\u00f6rk\\/\\ud83c\\udfb5.flac\",\n      \"plays\" : 3\n    }\n"
              "  ],\n  \"written\" : \"2026-11-12T18:00:00Z\"\n}\n");
    snprintf(k.noted, sizeof(k.noted), "%s/.oasis/sync/%s-took-in.txt", card, id);
    int n = oasis_sync_take_in(card, id, take, all_given, &k);
    check("taken in: three tracks", n == 3 && k.count == 3);
    check("what must be kept is asked for once, after them all and before the file is noted (D439)",
          k.all == 1 && k.all_at == 3 && !k.noted_first);
    check("plays, favorite, rating, last played",
          k.count > 0 && !strcmp(k.paths[0], "Music/Artist A/Album 1/01 One.flac") && k.tracks[0].plays == 12 && k.tracks[0].favorite == 1
              && k.tracks[0].rating == 4 && k.tracks[0].last_played == 1794504715LL && k.tracks[0].position < 0 && k.tracks[0].finished == -1);
    check("a place, finished", k.count > 1 && k.tracks[1].position > 1200.2 && k.tracks[1].position < 1200.3 && k.tracks[1].finished == 1);
    check("\\u escapes, a surrogate pair too", k.count > 2 && !strcmp(k.paths[2], "Music/Bj\xc3\xb6rk/\xf0\x9f\x8e\xb5.flac"));
    Taken again = {0};
    check("the same file again: nothing", oasis_sync_take_in(card, id, take, all_given, &again) == 0 && again.count == 0 && again.all == 0);
    snprintf(path, sizeof(path), "%s/.oasis/sync/%s-took-in.txt", card, id);
    snap = slurp(path);
    check("took-in noted", snap && !strcmp(snap, "2026-11-12T18:00:00Z\n"));
    free(snap);

    /* The next snapshot says what it took in. */
    check("next snapshot", oasis_sync_write(card, &who, tracks, 1, NULL, 0, 1794600000LL));
    snprintf(path, sizeof(path), "%s/.oasis/sync/%s-listening.json", card, id);
    snap = slurp(path);
    check("with tookIn", snap && strstr(snap, "\"tookIn\":\"2026-11-12T18:00:00Z\""));
    free(snap);

    /* The record: the folders the sync changed. */
    snprintf(path, sizeof(path), "%s/.oasis-sync/sync.json", card);
    put(path, "{\n  \"cardID\" : \"X\",\n  \"changed\" : [\n    \"Music\\/Artist A\\/Album 1\",\n    \"Playlist\"\n  ],\n"
              "  \"files\" : [],\n  \"synced\" : \"2026-11-12T17:59:00Z\"\n}\n");
    char folders[8][256];
    long long synced = 0;
    n = oasis_sync_changed(card, &synced, folders, 8);
    check("changed folders", n == 2 && !strcmp(folders[0], "Music/Artist A/Album 1") && !strcmp(folders[1], "Playlist"));
    check("when it synced", synced == oasis_sync_parse_time("2026-11-12T17:59:00Z"));
    put(path, "{ not json");
    check("a broken record: -1", oasis_sync_changed(card, &synced, folders, 8) == -1);

    /* Sync with Oasis (D224): the request, and the record answering it. */
    char written[64];
    check("request written", oasis_sync_request(card, id, 1794504715250LL, written, sizeof(written)));
    check("its written, with milliseconds", !strcmp(written, "2026-11-12T17:31:55.250Z")
                                                && oasis_sync_parse_time(written) == 1794504715LL);
    snprintf(path, sizeof(path), "%s/.oasis/sync/sync-request.json", card);
    snap = slurp(path);
    check("request fields", snap && !strcmp(snap, "{\"format\":1,\"playerID\":\"HiBy-R3-Pro-II-0123\",\"written\":\"2026-11-12T17:31:55.250Z\"}\n"));
    free(snap);
    check("no player ID, no request", !oasis_sync_request(card, "", 1794504715250LL, written, sizeof(written)) && !written[0]);
    oasis_sync_request(card, id, 1794504715007LL, written, sizeof(written));
    check("milliseconds kept to three places", !strcmp(written, "2026-11-12T17:31:55.007Z"));
    oasis_sync_request_clear(card);
    check("request cleared", access(path, F_OK) != 0);

    OasisSyncAnswer a;
    snprintf(path, sizeof(path), "%s/.oasis-sync/sync.json", card);
    unlink(path);
    check("no record: -1", oasis_sync_answer(card, &a, folders, 8) == -1 && !a.answered[0] && a.copied == -1);
    /* As Oasis Core Beta answered a request on a test card (its record, with "files" and the snapshot's sentPlays
     * cut to one each and the computer's name made up): pretty, sorted keys, "\/" in paths, the name in UTF-8. */
    put(path, "{\n  \"answered\" : \"2026-11-12T22:12:34.567Z\",\n  \"cardID\" : \"REQ-TEST-CARD-2\",\n  \"changed\" : [\n"
              "    \"Music\\/MP3s to Keep\\/Age of Consent\\/2011 - The Beach - Single\",\n"
              "    \"Music\\/MP3s to Keep\\/Age of Consent\\/2012 - Heartbreak - Single\",\n"
              "    \"Music\\/MP3s to Keep\\/Age of Consent\\/2012 - I Still Believe\",\n"
              "    \"Music\\/MP3s to Keep\\/Age of Consent\\/2013 - The Music of Grand Theft Auto V\"\n  ],\n"
              "  \"files\" : [\n    { \"adopted\" : false, \"data\" : \"\", \"hash\" : \"89fba6f1c555d62b8a8fb874778aeb65\", "
              "\"path\" : \"Music\\/MP3s to Keep\\/Age of Consent\\/2011 - The Beach - Single\\/02 Columns.mp3\", "
              "\"size\" : 6808350, \"sourceHash\" : \"89fba6f1c555d62b8a8fb874778aeb65\", \"sourceModified\" : "
              "\"2026-09-24T18:43:39Z\", \"sourceSize\" : 6808350, \"track\" : \"052C3B0C-055E-4FCE-A704-90820187C0EC\" }\n  ],\n"
              "  \"format\" : 1,\n  \"inProgress\" : false,\n  \"last\" : {\n    \"copied\" : 5,\n    \"favoritesIn\" : 0,\n"
              "    \"playlists\" : 0,\n    \"playsIn\" : 0,\n    \"removed\" : 0,\n    \"replaced\" : 0\n  },\n"
              "  \"library\" : {\n    \"computer\" : \"Test\xe2\x80\x99s Mac\",\n    \"id\" : \"B70DD84E-67CE-448D-BEB0-70E3B67F41C2\",\n"
              "    \"name\" : \"My Music\"\n  },\n  \"players\" : {\n    \"TEST-2\" : {\n      \"sent\" : \"2026-11-12T21:19:56Z\",\n"
              "      \"sentPlays\" : { \"music\\/mp3s to keep\\/age of consent\\/2011 - the beach - single\\/01 the beach.mp3\" : 0 },\n"
              "      \"tracks\" : { },\n      \"written\" : \"2026-11-12T22:10:00Z\"\n    }\n  },\n  \"playlists\" : [ ],\n"
              "  \"synced\" : \"2026-11-12T21:19:56Z\"\n}\n");
    n = oasis_sync_answer(card, &a, folders, 8);
    check("Beta's answer", n == 4 && !strcmp(a.answered, "2026-11-12T22:12:34.567Z"));
    check("what it did", a.copied == 5 && a.replaced == 0 && a.removed == 0 && a.playlists == 0 && a.plays_in == 0
                             && a.favorites_in == 0);
    check("whose library", !strcmp(a.computer, "Test\xe2\x80\x99s Mac") && !strcmp(a.library, "My Music"));
    check("its folders", !strcmp(folders[0], "Music/MP3s to Keep/Age of Consent/2011 - The Beach - Single")
                             && !strcmp(folders[3], "Music/MP3s to Keep/Age of Consent/2013 - The Music of Grand Theft Auto V"));
    bool books_too = true;
    check("all four read again", oasis_sync_rescan_plan(folders, n, &books_too) == 4 && !books_too);
    /* More said, a name with \u. */
    put(path, "{\"answered\":\"2026-11-12T17:31:55.007Z\",\"changed\":[\"Music\\/Artist A\\/Album 1\",\"Music\\/Bj\\u00f6rk\","
              "\"Playlist\"],\"last\":{\"copied\":12,\"favoritesIn\":0,\"playlists\":3,\"playsIn\":27,\"removed\":1,"
              "\"replaced\":2},\"library\":{\"computer\":\"Studio\\u2019s Mac\",\"name\":\"Music\"}}");
    n = oasis_sync_answer(card, &a, folders, 8);
    check("answered", n == 3 && !strcmp(a.answered, "2026-11-12T17:31:55.007Z"));
    check("all it did", a.copied == 12 && a.replaced == 2 && a.removed == 1 && a.playlists == 3 && a.plays_in == 27
                            && a.favorites_in == 0);
    check("a name from \\u", !strcmp(a.computer, "Studio\xe2\x80\x99s Mac") && !strcmp(a.library, "Music"));
    check("its folders", !strcmp(folders[0], "Music/Artist A/Album 1") && !strcmp(folders[1], "Music/Bj\xc3\xb6rk"));
    char two[2][256];
    check("more folders than room: all counted, two given", oasis_sync_answer(card, &a, two, 2) == 3 && !strcmp(two[1], "Music/Bj\xc3\xb6rk"));
    put(path, "{\"cardID\":\"X\",\"changed\":[],\"synced\":\"2026-11-12T17:33:00Z\"}");
    check("a sync not asked for: no answer, nothing said", oasis_sync_answer(card, &a, folders, 8) == 0 && !a.answered[0]
                                                               && a.copied == -1 && a.plays_in == -1 && !a.computer[0]);

    /* What is read again. */
    char plan[10][256] = {"/Music/Artist A/Album 1/", "Music/Artist A/Album 1/CD 2", "Audiobooks/Book", "podcasts/Show",
                          "Music//./B", "Playlist", ".oasis/sync", "music/b/c", "Podcast", "Music/Artist A"};
    bool books = false;
    n = oasis_sync_rescan_plan(plan, 10, &books);
    check("music folders cleaned, those inside others dropped", n == 3 && !strcmp(plan[0], "Music/B") && !strcmp(plan[1], "Playlist")
                                                                    && !strcmp(plan[2], "Music/Artist A"));
    check("the books folder taken out, and said", books);
    char plan2[2][256] = {"Music/A", "Podcasts"};
    check("podcasts only: no books", oasis_sync_rescan_plan(plan2, 2, &books) == 1 && !books && !strcmp(plan2[0], "Music/A"));
    char root[2][256] = {"Music/A", "/"};
    check("the root: the whole card", oasis_sync_rescan_plan(root, 2, &books) == -1);
    char up[1][256] = {"Music/../../etc"};
    check("a ..: the whole card", oasis_sync_rescan_plan(up, 1, &books) == -1);
    check("nothing changed: nothing to read", oasis_sync_rescan_plan(up, 0, &books) == 0 && !books);
    char audiobooks_name[1][256] = {"Audiobooks Old/x"};
    check("only the folder itself is the books'", oasis_sync_rescan_plan(audiobooks_name, 1, &books) == 1 && !books);

    /* Left for the computer's side to read (Oasis Core for Mac: --selftest-read-listening <card>). */
    check("last snapshot left in place", oasis_sync_write(card, &who, tracks, 3, hist, 1, 1794600100LL));
    printf(failures ? "oasis_sync: %d failed\n" : "oasis_sync: all good\n", failures);
    return failures ? 1 : 0;
}
