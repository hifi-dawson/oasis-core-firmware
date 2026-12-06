/* Music picked on the player (D327), the files on the card, on the host:
 *
 *   cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wno-format-truncation -fsanitize=address,undefined -I src \
 *      tools/picks-test.c src/picks.c src/ws_json.c -o /tmp/picks-test
 *   /tmp/picks-test /tmp/picks                     the checks, on made-up cards in a folder of their own
 *   /tmp/picks-test /tmp/picks <sync-spec/cases>   and on the cards of the spec's picks-* cases themselves
 *   /tmp/picks-test write <card> <player ID> <library ID> [track...]   the file written for a card, or (with no track) what came of it
 *
 * A computer is written here as sync-spec/README.md has it ("Taking it in", "Not trusted"): it reads the file the
 * player wrote as strictly as the spec says, and applies it to choices, so what the player writes is checked by what comes of it.
 * The inputs are the picks-* cases' (picks-add, -remove, -once, -not-taken, -another-library, -storages). */
#include "picks.h"

#include "ws_json.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int failures;
static void check(const char *what, bool ok) {
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failures++;
}
static char card[512];
#define ME "R1-0123456789"
#define LIB "test-library"
#define ONE "0A5E0000-0000-4000-8000-000000000001"
#define TWO "0A5E0000-0000-4000-8000-000000000002"
#define THREE "0A5E0000-0000-4000-8000-000000000003"
#define MIX "B0A70000-0000-4000-8000-0000000000A1"
#define ROAD "B0A70000-0000-4000-8000-0000000000A2"
#define NOW 1764687845000LL

static void path_of(char *out, size_t size, const char *name) { snprintf(out, size, "%s/%s", card, name); }
static void put(const char *name, const char *text) {
    char path[800];
    path_of(path, sizeof(path), name);
    for (char *p = path + 1; *p; p++)
        if (*p == '/') {
            *p = 0;
            mkdir(path, 0755);
            *p = '/';
        }
    FILE *f = fopen(path, "w");
    if (!f) {
        perror(path);
        exit(2);
    }
    fputs(text, f);
    fclose(f);
}
static void gone(const char *name) {
    char path[800];
    path_of(path, sizeof(path), name);
    unlink(path);
}
static char *text_of(const char *name) {
    char path[800];
    path_of(path, sizeof(path), name);
    FILE *f = fopen(path, "r");
    if (!f)
        return NULL;
    char *t = calloc(1, 4 << 20);
    size_t n = fread(t, 1, (4 << 20) - 1, f);
    t[n] = 0;
    fclose(f);
    return t;
}
static bool has(const char *name) {
    char path[800];
    struct stat st;
    path_of(path, sizeof(path), name);
    return !lstat(path, &st);
}
#define PICKS_JSON ".oasis/sync/" ME "-picks.json"

/* ---- A computer ---- */

static const char *const LISTS[PICK_LISTS] = {"artists", "albums", "genres", "playlists", "tracks"};
typedef struct {
    char id[PICK_LISTS][64][64];
    int n[PICK_LISTS];
    bool everything, no_music, picks;
    char taken[80];
    char library[80]; /* sync.json's, "" for none */
} Computer;
static bool same_id(int list, const char *a, const char *b) { return list >= PICK_PLAYLISTS ? !strcasecmp(a, b) : !strcmp(a, b); }
static int at_of(const Computer *c, int list, const char *id) {
    for (int i = 0; i < c->n[list]; i++)
        if (same_id(list, c->id[list][i], id))
            return i;
    return -1;
}
static bool chosen(const Computer *c, int list, const char *id) { return at_of(c, list, id) >= 0; }
static void write_card(const Computer *c) {
    Buf b = {0};
    JW w = {.b = &b};
    jw_begin(&w, '{');
    jw_key(&w, "format");
    jw_int(&w, 1);
    jw_key(&w, "cardID");
    jw_str(&w, "C0DE0000-0000-4000-8000-0000000000F1");
    jw_key(&w, "playlistStyle");
    jw_null(&w);
    jw_key(&w, "choices");
    jw_begin(&w, '{');
    jw_key(&w, "everything");
    jw_bool(&w, c->everything);
    for (int i = 0; i < PICK_LISTS; i++) {
        jw_key(&w, LISTS[i]);
        jw_begin(&w, '[');
        for (int k = 0; k < c->n[i]; k++)
            jw_str(&w, c->id[i][k]);
        jw_end(&w, ']');
    }
    jw_key(&w, "favorites");
    jw_bool(&w, false);
    if (c->no_music) {
        jw_key(&w, "copyMusic");
        jw_bool(&w, false);
    }
    jw_key(&w, "autofill");
    jw_begin(&w, '{');
    jw_key(&w, "seed");
    jw_int(&w, -12);
    jw_end(&w, '}');
    jw_end(&w, '}');
    jw_key(&w, "options");
    jw_begin(&w, '{');
    jw_key(&w, "syncWhenConnected");
    jw_bool(&w, true);
    jw_key(&w, "playerPicks");
    jw_bool(&w, c->picks);
    jw_end(&w, '}');
    if (c->taken[0]) {
        jw_key(&w, "picksTaken");
        jw_begin(&w, '{');
        jw_key(&w, "AP80-1");
        jw_str(&w, "2026-12-02T17:00:00Z");
        jw_key(&w, ME);
        jw_str(&w, c->taken);
        jw_end(&w, '}');
    }
    jw_end(&w, '}');
    buf_add(&b, "\n", 2);
    put(".oasis-sync/card.json", (char *)b.p);
    buf_free(&b);
    if (c->library[0]) {
        char t[300];
        snprintf(t, sizeof(t), "{\"format\":1,\"library\":{\"name\":\"Test\",\"id\":\"%s\"},\"files\":[{\"path\":\"a/b.flac\",\"track\":\"" TWO "\",\"size\":12}]}", c->library);
        put(".oasis-sync/sync.json", t);
    } else
        gone(".oasis-sync/sync.json");
}
/* The file read as strictly as README.md's "Not trusted" says, and taken in: 1 taken, 0 not for this card, -1 passed over. */
static int take_in(Computer *c) {
    char *t = text_of(PICKS_JSON);
    if (!t)
        return 0;
    Doc d;
    int r = j_parse(&d, t, strlen(t)), result = -1, total = 0;
    const char *player = j_str(&d, r, "playerID"), *library = j_str(&d, r, "library"), *written = j_str(&d, r, "written");
    bool good = r >= 0 && strlen(t) <= PICKS_FILE && j_long(&d, r, "format", 0) == 1 && player && !strcmp(player, ME) && written && written[0] &&
                strlen(written) <= 64;
    for (int side = 0; side < 2 && good; side++) {
        int o = j_get(&d, r, side ? "remove" : "add");
        for (int i = 0; i < PICK_LISTS && good; i++) {
            int l = o >= 0 ? j_get(&d, o, LISTS[i]) : -1;
            good = l < 0 || d.nodes[l].type == J_ARR;
            for (int k = l >= 0 && good ? d.nodes[l].first : -1; k >= 0; k = d.nodes[k].next)
                good = good && d.nodes[k].type == J_STR && strlen(d.nodes[k].str) <= 1000 && ++total <= 10000;
        }
    }
    if (good)
        result = c->picks && library && !strcmp(library, LIB) && (!c->library[0] || !strcmp(c->library, LIB)) && strcmp(c->taken, written) ? 1 : 0;
    if (result == 1) {
        for (int side = 0; side < 2 && !c->everything && !c->no_music; side++)
            for (int i = 0; i < PICK_LISTS; i++) {
                int o = j_get(&d, r, side ? "remove" : "add"), l = o >= 0 ? j_get(&d, o, LISTS[i]) : -1;
                for (int k = l >= 0 ? d.nodes[l].first : -1; k >= 0; k = d.nodes[k].next) {
                    int at = at_of(c, i, d.nodes[k].str);
                    if (side && at >= 0)
                        memmove(c->id[i][at], c->id[i][at + 1], (size_t)(--c->n[i] - at) * 64);
                    else if (!side && at < 0)
                        snprintf(c->id[i][c->n[i]++], 64, "%s", d.nodes[k].str);
                }
            }
        snprintf(c->taken, sizeof(c->taken), "%s", written);
        write_card(c);
    }
    j_free(&d);
    free(t);
    return result;
}
static void choose(Computer *c, int list, const char *id) { snprintf(c->id[list][c->n[list]++], 64, "%s", id); }

/* ---- The cases' ---- */

static void cases(void) {
    int a, r;
    puts("picks-add:");
    Computer c = {.picks = true};
    choose(&c, PICK_ALBUMS, "Artist A|Album 1");
    write_card(&c);
    Picks *p = picks_open(card, ME, LIB);
    check("a card never synced, set up for it: may pick", picks_may(p) == PICKS_MAY && !strcmp(picks_card_id(p), "C0DE0000-0000-4000-8000-0000000000F1"));
    check("what is chosen shows", picks_mark(p, PICK_ALBUMS, "Artist A|Album 1") == PICK_CHOSEN && picks_mark(p, PICK_ALBUMS, "Artist A|album 1") == PICK_NO &&
                                  !picks_on_card(p, TWO));
    check("an artist, an album, a genre, a playlist and two tracks, one with its ID in small letters",
          picks_set(p, PICK_ARTISTS, "Artist A", true) == PICKS_DONE && picks_set(p, PICK_ALBUMS, "Artist B|Album 2", true) == PICKS_DONE &&
              picks_set(p, PICK_GENRES, "Jazz", true) == PICKS_DONE && picks_set(p, PICK_PLAYLISTS, MIX, true) == PICKS_DONE &&
              picks_set(p, PICK_TRACKS, "0a5e0000-0000-4000-8000-000000000001", true) == PICKS_DONE && picks_set(p, PICK_TRACKS, THREE, true) == PICKS_DONE);
    check("an album already chosen is no change; what is no UUID can't be a track", picks_set(p, PICK_ALBUMS, "Artist A|Album 1", true) == PICKS_DONE &&
                                                                               picks_set(p, PICK_TRACKS, "no uuid", true) == PICKS_UNFIT);
    check("a UUID in other letters is the same", picks_mark(p, PICK_TRACKS, ONE) == PICK_ADDED);
    check("six changes, not sent", picks_changes(p, &a, &r) == 6 && a == 6 && r == 0 && picks_unsent(p) && !picks_waiting(p) && !has(PICKS_JSON));
    check("written", picks_write(p, NOW) && has(PICKS_JSON) && !has(PICKS_JSON ".part") && !picks_unsent(p) && picks_waiting(p));
    char *t = text_of(PICKS_JSON);
    check("as the spec has it", t && !strcmp(t, "{\"format\":1,\"playerID\":\"" ME "\",\"library\":\"" LIB "\",\"written\":\"2025-12-02T15:04:05.000Z\","
                                             "\"add\":{\"artists\":[\"Artist A\"],\"albums\":[\"Artist B|Album 2\"],\"genres\":[\"Jazz\"],\"playlists\":[\"" MIX
                                             "\"],\"tracks\":[\"0a5e0000-0000-4000-8000-000000000001\",\"" THREE "\"]},"
                                             "\"remove\":{\"artists\":[],\"albums\":[],\"genres\":[],\"playlists\":[],\"tracks\":[]}}\n"));
    free(t);
    check("before a sync nothing was taken in", picks_after_sync(card, ME) == PICKS_LEFT && has(PICKS_JSON));
    check("a computer takes it in", take_in(&c) == 1 && chosen(&c, PICK_ARTISTS, "Artist A") && chosen(&c, PICK_GENRES, "Jazz") && chosen(&c, PICK_PLAYLISTS, MIX) &&
                                        chosen(&c, PICK_TRACKS, ONE) && chosen(&c, PICK_TRACKS, THREE) && c.n[PICK_ALBUMS] == 2);
    check("and the player deletes it then", picks_after_sync(card, ME) == PICKS_TAKEN && !has(PICKS_JSON) && picks_after_sync(card, ME) == PICKS_NONE);
    picks_reload(p);
    check("what was picked is chosen now, and no change", picks_changes(p, NULL, NULL) == 0 && picks_mark(p, PICK_TRACKS, ONE) == PICK_CHOSEN && !picks_unsent(p) &&
                                                             !picks_waiting(p));
    picks_free(p);

    puts("picks-remove:");
    c = (Computer){.picks = true, .library = LIB};
    choose(&c, PICK_ALBUMS, "Artist A|Album 1");
    choose(&c, PICK_ALBUMS, "Artist B|Album 2");
    choose(&c, PICK_PLAYLISTS, "b0a70000-0000-4000-8000-0000000000a1");
    choose(&c, PICK_TRACKS, ONE);
    write_card(&c);
    p = picks_open(card, ME, LIB);
    check("synced from this library; what is on it", picks_may(p) == PICKS_MAY && picks_on_card(p, "0a5e0000-0000-4000-8000-000000000002") && !picks_on_card(p, ONE));
    check("an album, a playlist and a track off", picks_set(p, PICK_ALBUMS, "Artist A|Album 1", false) == PICKS_DONE && picks_set(p, PICK_PLAYLISTS, MIX, false) == PICKS_DONE &&
                                                      picks_set(p, PICK_TRACKS, ONE, false) == PICKS_DONE);
    check("what isn't in the lists can't be taken off: no change", picks_set(p, PICK_ARTISTS, "Artist B", false) == PICKS_DONE &&
                                                                 picks_set(p, PICK_TRACKS, THREE, false) == PICKS_DONE && picks_changes(p, &a, &r) == 3 && r == 3);
    check("taken in", picks_write(p, NOW) && take_in(&c) == 1 && c.n[PICK_ALBUMS] == 1 && !c.n[PICK_PLAYLISTS] && !c.n[PICK_TRACKS] && picks_after_sync(card, ME) == PICKS_TAKEN);
    picks_free(p);

    puts("picks-once:");
    c = (Computer){.picks = true};
    write_card(&c);
    p = picks_open(card, ME, LIB);
    picks_set(p, PICK_TRACKS, ONE, true);
    picks_set(p, PICK_TRACKS, TWO, true);
    picks_write(p, NOW);
    check("taken in", take_in(&c) == 1 && c.n[PICK_TRACKS] == 2);
    c.n[PICK_TRACKS] = 1; /* unticked on the computer since */
    write_card(&c);
    check("not twice, and what was unticked there stays so", take_in(&c) == 0 && c.n[PICK_TRACKS] == 1);
    picks_reload(p);
    check("the player's page says the same, its own file gone", picks_mark(p, PICK_TRACKS, ONE) == PICK_CHOSEN && picks_changes(p, NULL, NULL) == 1 && !has(PICKS_JSON));
    picks_undo(p);
    picks_set(p, PICK_ALBUMS, "Artist A|Album 1", true);
    picks_set(p, PICK_TRACKS, ONE, false);
    check("a new file, written again at the same time, is another", picks_write(p, NOW) && take_in(&c) == 1 && chosen(&c, PICK_ALBUMS, "Artist A|Album 1") && !c.n[PICK_TRACKS]);
    picks_free(p);

    puts("picks-not-taken, picks-another-library:");
    static const struct {
        const char *what;
        Computer c;
        int may;
    } NOT[] = {{"the switch off", {.picks = false}, PICKS_OFF},
               {"everything chosen", {.picks = true, .everything = true}, PICKS_EVERYTHING},
               {"music not copied", {.picks = true, .no_music = true}, PICKS_NO_MUSIC},
               {"another library's", {.picks = true, .library = "another"}, PICKS_OTHER},
               {"this one's again", {.picks = true, .library = LIB}, PICKS_MAY}};
    for (size_t i = 0; i < sizeof(NOT) / sizeof(NOT[0]); i++) {
        c = NOT[i].c;
        write_card(&c);
        p = picks_open(card, ME, LIB);
        picks_set(p, PICK_TRACKS, ONE, true);
        bool wrote = picks_write(p, NOW);
        check(NOT[i].what, picks_may(p) == NOT[i].may && wrote == (NOT[i].may == PICKS_MAY));
        picks_free(p);
        gone(PICKS_JSON);
    }
    static const struct {
        const char *what, *file;
    } FILES[] = {{"not JSON", "{\"format\": 1,"},
                 {"another player's than its name says", "{\"format\":1,\"playerID\":\"AP80-1\",\"library\":\"" LIB "\",\"written\":\"x\",\"add\":{\"tracks\":[\"" ONE "\"]}}"},
                 {"no written", "{\"format\":1,\"playerID\":\"" ME "\",\"library\":\"" LIB "\",\"written\":\"\",\"add\":{\"tracks\":[\"" ONE "\"]}}"},
                 {"another library's", "{\"format\":1,\"playerID\":\"" ME "\",\"library\":\"another\",\"written\":\"x\",\"add\":{\"tracks\":[\"" ONE "\"]}}"}};
    for (size_t i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++) {
        put(PICKS_JSON, FILES[i].file);
        p = picks_open(card, ME, LIB);
        char what[120];
        snprintf(what, sizeof(what), "a file of the player's own that is %s: no changes of it", FILES[i].what);
        check(what, picks_may(p) == PICKS_MAY && !picks_changes(p, NULL, NULL) && !picks_waiting(p));
        picks_free(p);
    }
    p = picks_open(card, ME, LIB);
    check("and with nothing picked, another library's is left alone", picks_write(p, NOW) && has(PICKS_JSON));
    picks_free(p);
    put(PICKS_JSON, "{\"format\":1,\"playerID\":\"" ME "\",\"library\":\"" LIB "\",\"written\":\"x\",\"add\":{\"tracks\":[7,\"" ONE "\",null,[\"a\"]],\"books\":[\"b\"]},\"more\":{\"a\":[{}]}}");
    p = picks_open(card, ME, LIB);
    check("a list with something else in it: the rest", picks_changes(p, NULL, NULL) == 1 && picks_mark(p, PICK_TRACKS, ONE) == PICK_ADDED && picks_waiting(p));
    picks_undo(p);
    check("no changes left: the file that waits goes", picks_unsent(p) && picks_write(p, NOW) && !has(PICKS_JSON) && !picks_waiting(p) && !picks_unsent(p));
    picks_free(p);

    puts("Read from the card:");
    gone(".oasis-sync/card.json");
    p = picks_open(card, ME, LIB);
    check("no card.json", picks_may(p) == PICKS_NO_CARD && !picks_write(p, NOW));
    picks_free(p);
    c = (Computer){.picks = true, .library = LIB};
    write_card(&c);
    t = text_of(".oasis-sync/card.json");
    bool any = false;
    for (size_t n = strlen(t) - 2; n > 0; n--) { /* cut anywhere */
        char was = t[n];
        t[n] = 0;
        put(".oasis-sync/card.json", t);
        p = picks_open(card, ME, LIB);
        any = any || picks_may(p) == PICKS_MAY;
        picks_free(p);
        t[n] = was;
    }
    check("card.json cut anywhere: never read as whole", !any);
    free(t);
    put(".oasis-sync/card.json", "{\"choices\":{\"artists\":[\"Sigur R\\u00f3s\",\"\\ud83d\\udd34\",\"a\\u0000b\",\"\\\"q\\\"\"]},\"options\":{\"playerPicks\":true}, \"x\":[[[{\"a\":-1.5e3}]],true,null] }\n ");
    p = picks_open(card, ME, LIB);
    check("escapes, and values nobody asked for", picks_may(p) == PICKS_MAY && picks_ticked(p, PICK_ARTISTS, "Sigur R\xc3\xb3s") &&
                                                      picks_ticked(p, PICK_ARTISTS, "\xf0\x9f\x94\xb4") && picks_ticked(p, PICK_ARTISTS, "\"q\"") && !picks_ticked(p, PICK_ARTISTS, "a"));
    picks_free(p);
    write_card(&c);
    put(".oasis-sync/sync.json", "{\"library\":{\"id\":\"" LIB "\"},\"files\":[{\"track\":\"" ONE);
    p = picks_open(card, ME, LIB);
    check("a record that doesn't read is as another library's", picks_may(p) == PICKS_OTHER && !picks_on_card(p, ONE));
    picks_free(p);
    put(".oasis-sync/sync-previous.json", "{\"files\":[{\"track\":\"" THREE "\"},{\"track\":null},7],\"library\":{\"id\":\"" LIB "\"}}");
    p = picks_open(card, ME, LIB);
    check("the record before is read in its place", picks_may(p) == PICKS_MAY && picks_on_card(p, THREE) && !picks_on_card(p, ONE));
    picks_free(p);
    gone(".oasis-sync/sync-previous.json");
    write_card(&c);
    p = picks_open(card, "..", LIB);
    check("an ID that can't name a file", picks_may(p) == PICKS_BAD);
    picks_free(p);
    char path[800];
    path_of(path, sizeof(path), PICKS_JSON);
    if (symlink("/etc/passwd", path) == 0) {
        p = picks_open(card, ME, LIB);
        check("a link in the file's place isn't followed", !picks_waiting(p) && picks_set(p, PICK_TRACKS, ONE, true) == PICKS_DONE && picks_write(p, NOW));
        struct stat st;
        check("and is replaced, not written through", !lstat(path, &st) && S_ISREG(st.st_mode) && take_in(&c) == 1);
        picks_free(p);
        gone(PICKS_JSON);
    }

    puts("Changes over a sync:");
    c = (Computer){.picks = true, .library = LIB};
    choose(&c, PICK_ALBUMS, "X|Kept");
    write_card(&c);
    p = picks_open(card, ME, LIB);
    picks_set(p, PICK_TRACKS, ONE, true);
    picks_set(p, PICK_ALBUMS, "X|Kept", false);
    picks_write(p, NOW);
    picks_set(p, PICK_TRACKS, ONE, false); /* both changed back here after sending */
    picks_set(p, PICK_ALBUMS, "X|Kept", true);
    picks_set(p, PICK_GENRES, "Jazz", true);
    check("changed back here after it was sent: unsent", picks_unsent(p) && picks_changes(p, NULL, NULL) == 1);
    take_in(&c);
    picks_reload(p);
    check("taken in meanwhile: they are changes the other way", picks_mark(p, PICK_TRACKS, ONE) == PICK_REMOVED && picks_mark(p, PICK_ALBUMS, "X|Kept") == PICK_ADDED &&
                                                                  picks_mark(p, PICK_GENRES, "Jazz") == PICK_ADDED && picks_changes(p, NULL, NULL) == 3);
    picks_write(p, NOW);
    picks_free(p);
    p = picks_open(card, ME, LIB);
    check("the file's changes come back as they were", picks_changes(p, NULL, NULL) == 3 && picks_waiting(p) && !picks_unsent(p));
    choose(&c, PICK_GENRES, "Jazz"); /* ticked on the computer as well */
    write_card(&c);
    picks_reload(p);
    check("what is chosen on the computer meanwhile is no change here", picks_changes(p, NULL, NULL) == 2 && !picks_unsent(p));
    picks_free(p);
    gone(PICKS_JSON);

    puts("Limits:");
    c = (Computer){.picks = true, .library = LIB};
    write_card(&c);
    p = picks_open(card, ME, LIB);
    char id[1100];
    int done = 0;
    for (int i = 0; i < 10050; i++) {
        snprintf(id, sizeof(id), "0A5E0000-0000-4000-8000-%012X", i * 7919 % 65536 + (i / 65536) * 65536);
        done += picks_set(p, PICK_TRACKS, id, true) == PICKS_DONE;
    }
    check("10,000 IDs and no more", done == 10000 && picks_changes(p, NULL, NULL) == 10000);
    picks_write(p, NOW);
    t = text_of(PICKS_JSON);
    Doc d;
    int root = j_parse(&d, t, strlen(t));
    check("they fit in a file a computer reads", root >= 0 && strlen(t) < PICKS_FILE);
    j_free(&d);
    free(t);
    picks_free(p);
    p = picks_open(card, ME, LIB);
    check("and come back", picks_changes(p, NULL, NULL) == 10000);
    picks_undo(p);
    memset(id, 'x', sizeof(id));
    id[1001] = 0;
    check("an ID over 1,000 bytes isn't taken", picks_set(p, PICK_ALBUMS, id, true) == PICKS_UNFIT);
    for (int i = 0; i < 2000; i++) {
        memset(id, '"', 1000);
        id[1000] = 0;
        snprintf(id, 8, "%06d", i);
        id[6] = '"';
        picks_set(p, PICK_ALBUMS, id, true);
    }
    check("long ones stop before the file is over 1 MiB", picks_changes(p, NULL, NULL) < 600 && picks_write(p, NOW));
    t = text_of(PICKS_JSON);
    check("and it is", t && strlen(t) <= PICKS_FILE);
    free(t);
    picks_undo(p);
    picks_write(p, NOW);
    /* A clock never set. */
    picks_set(p, PICK_TRACKS, ONE, true);
    picks_write(p, 5000);
    t = text_of(PICKS_JSON);
    char *first = t ? strstr(t, "\"written\":") : NULL, was[80] = "";
    if (first)
        snprintf(was, sizeof(was), "%.50s", first);
    picks_write(p, 5000);
    char *u = text_of(PICKS_JSON);
    check("a clock never set: written differs all the same", first && strstr(was, "1970-01-01T00:00:05.000Z-") && !strstr(u, was));
    free(t);
    free(u);
    picks_free(p);
    gone(PICKS_JSON);

    puts("A full card:");
    path_of(path, sizeof(path), ".oasis-sync/sync.json");
    FILE *f = fopen(path, "w");
    fputs("{\"format\":1,\"files\":[", f);
    for (int i = 0; i < 40000; i++)
        fprintf(f, "%s\n{\"track\":\"0A5E0000-0000-4000-8000-%012X\",\"path\":\"Music/Artist %d/Album %d/%02d Track.flac\",\"size\":31234567,\"hash\":\"0123456789abcdef\","
                   "\"sourceSize\":31234567,\"sourceModified\":\"2026-11-20T10:00:00Z\",\"sourceHash\":\"0123456789abcdef\",\"converted\":null,\"data\":\"\",\"adopted\":false}",
                i ? "," : "", i, i / 20, i / 10, i % 10);
    fputs("],\"library\":{\"id\":\"" LIB "\"}}", f);
    fclose(f);
    struct stat st;
    stat(path, &st);
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    p = picks_open(card, ME, LIB);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    printf("  note a record of %lld bytes and 40,000 tracks read in %ld ms (a PC, sanitized)\n", (long long)st.st_size,
           (long)((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000));
    check("a record of 40,000 tracks", picks_may(p) == PICKS_MAY && picks_on_card(p, "0A5E0000-0000-4000-8000-000000009C3F") && !picks_on_card(p, "0A5E0000-0000-4000-8000-000000009C40"));
    picks_free(p);
}
/* The cards of the cases themselves. */
static void real_cases(const char *root) {
    static const char *const NAMES[] = {"picks-add/card", "picks-remove/card", "picks-once/card", "picks-not-taken/card", "picks-another-library/card",
                                        "picks-storages/storages/player", "picks-storages/storages/9CE2-91D3"};
    puts("The spec's own cards:");
    for (size_t i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); i++) {
        char path[700], what[200];
        snprintf(path, sizeof(path), "%s/%s", root, NAMES[i]);
        Picks *p = picks_open(path, ME, LIB);
        snprintf(what, sizeof(what), "%s: card %s, may %d, album 1 %d, album 2 %d, one %d", NAMES[i], picks_card_id(p), picks_may(p),
                 picks_mark(p, PICK_ALBUMS, "Artist A|Album 1"), picks_mark(p, PICK_ALBUMS, "Artist B|Album 2"), picks_mark(p, PICK_TRACKS, ONE));
        check(what, picks_may(p) == PICKS_MAY && strlen(picks_card_id(p)) == 36);
        picks_free(p);
    }
}

/* By hand: a picks file for a card, adding tracks, as the player writes it; or, with none, what came of it. */
static int by_hand(const char *where, const char *player, const char *library, char **tracks, int n) {
    if (!n) {
        static const char *const CAME[] = {"none", "taken in, and deleted", "left"};
        printf("PICKS %s\n", CAME[picks_after_sync(where, player)]);
        return 0;
    }
    Picks *p = picks_open(where, player, library);
    for (int i = 0; i < n; i++)
        printf("PICKS %s %d\n", tracks[i], picks_set(p, PICK_TRACKS, tracks[i], true));
    bool ok = picks_write(p, (long long)time(NULL) * 1000);
    printf("PICKS may=%d card=%s written=%d\n", picks_may(p), picks_card_id(p), ok);
    picks_free(p);
    return !ok;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc >= 5 && !strcmp(argv[1], "write"))
        return by_hand(argv[2], argv[3], argv[4], argv + 5, argc - 5);
    if (argc < 2) {
        fprintf(stderr, "usage: %s <scratch folder> [sync-spec/cases]\n", argv[0]);
        return 2;
    }
    mkdir(argv[1], 0755);
    snprintf(card, sizeof(card), "%s/card", argv[1]);
    mkdir(card, 0755);
    cases();
    if (argc > 2)
        real_cases(argv[2]);
    printf(failures ? "picks: %d FAILED\n" : "picks: all good\n", failures);
    return failures ? 1 : 0;
}
