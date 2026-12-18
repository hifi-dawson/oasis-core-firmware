/* Host test of oasis_presets.c (D362), on any computer with a C compiler:
 *   cc -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -I src tools/oasis-presets-test.c src/oasis_presets.c src/ws_json.c -lm \
 *      -o oasis-presets-test
 *   ./oasis-presets-test <empty folder, for the made-up card> [tools/graphic-eq-text.json]
 * It writes the player's presets file from made-up preset folders, takes in presets.json as the spec has a computer
 * write it, counts a parametric file's filters as Sonix does, and runs every row of the spec's graphic-eq-text.json
 * (a byte-for-byte copy beside this file). */
#include "oasis_presets.h"
#include "ws_json.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>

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
    FILE *f = fopen(path, "wb");
    fputs(text, f);
    fclose(f);
}
static void mkdir_p(const char *path) {
    char p[1024];
    snprintf(p, sizeof(p), "%s", path);
    for (char *c = p + 1; *c; c++)
        if (*c == '/') {
            *c = 0;
            mkdir(p, 0755);
            *c = '/';
        }
    mkdir(p, 0755);
}
static bool exists(const char *path) { return access(path, F_OK) == 0; }
static bool file_is(const char *path, const char *text) {
    char *t = slurp(path);
    bool same = t && !strcmp(t, text);
    free(t);
    return same;
}
/* No ".part" left behind in a folder. */
static bool no_parts(const char *dir) {
    DIR *d = opendir(dir);
    if (!d)
        return true;
    bool none = true;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        size_t n = strlen(e->d_name);
        if (n > 5 && !strcmp(e->d_name + n - 5, ".part"))
            none = false;
    }
    closedir(d);
    return none;
}

/* ---- The spec's table ---- */

static int numbers(const Doc *d, int arr, double *out, int max) {
    int n = 0;
    for (int c = arr >= 0 && d->nodes[arr].type == J_ARR ? d->nodes[arr].first : -1; c >= 0; c = d->nodes[c].next)
        if (d->nodes[c].type == J_NUM && n < max)
            out[n++] = d->nodes[c].num;
    return n;
}
static void table(const char *path) {
    char *text = slurp(path);
    check("graphic-eq-text.json is there", text != NULL);
    if (!text)
        return;
    Doc d;
    int root = j_parse(&d, text, strlen(text));
    check("graphic-eq-text.json reads", root >= 0);
    int own_read = 0, own_write = 0, rows = 0;
    int write = j_get(&d, root, "write");
    for (int r = write >= 0 ? d.nodes[write].first : -1; r >= 0; r = d.nodes[r].next) {
        double bands_d[32], gains[32];
        int bands[32];
        int n = numbers(&d, j_get(&d, r, "bands"), bands_d, 32);
        int g = numbers(&d, j_get(&d, r, "gains"), gains, 32);
        for (int i = 0; i < n; i++)
            bands[i] = (int)bands_d[i];
        const char *want = j_str(&d, r, "text");
        char got[512];
        bool ok = n == g && want && oasis_presets_graphic_text(bands, gains, n, got, sizeof(got)) && !strcmp(got, want);
        char name[600];
        snprintf(name, sizeof(name), "table write: %s", want ? want : "?");
        check(name, ok);
        if (!ok)
            printf("        got: %s\n", got);
        own_write += n == OASIS_PRESETS_BANDS && !memcmp(bands, OASIS_PRESETS_GRAPHIC_BANDS, sizeof(bands[0]) * OASIS_PRESETS_BANDS);
        rows++;
    }
    int read = j_get(&d, root, "read");
    for (int r = read >= 0 ? d.nodes[read].first : -1; r >= 0; r = d.nodes[r].next) {
        double bands_d[32], want[32], left_want[32], gains[32], left[32];
        int bands[32];
        int n = numbers(&d, j_get(&d, r, "bands"), bands_d, 32);
        for (int i = 0; i < n; i++)
            bands[i] = (int)bands_d[i];
        double step = 0;
        int s = j_get(&d, r, "step");
        if (s >= 0 && d.nodes[s].type == J_NUM)
            step = d.nodes[s].num;
        int gains_node = j_get(&d, r, "gains");
        bool none = gains_node >= 0 && d.nodes[gains_node].type == J_NULL;
        int g = numbers(&d, gains_node, want, 32);
        int lw = numbers(&d, j_get(&d, r, "leftOut"), left_want, 32);
        int ln = 0;
        bool got = oasis_presets_graphic_read(j_str(&d, r, "text"), bands, n, step, gains, left, &ln, 32);
        bool ok;
        if (none)
            ok = !got;
        else {
            ok = got && g == n && ln == lw;
            for (int i = 0; ok && i < n; i++)
                ok = fabs(gains[i] - want[i]) <= 0.001;
            for (int i = 0; ok && i < ln; i++)
                ok = fabs(left[i] - left_want[i]) <= 0.001;
        }
        char name[300];
        const char *row = j_str(&d, r, "name");
        snprintf(name, sizeof(name), "table read: %s", row ? row : "?");
        check(name, ok);
        if (!ok && got) {
            printf("        got:");
            for (int i = 0; i < n; i++)
                printf(" %g", gains[i]);
            printf(" leftOut %d\n", ln);
        }
        own_read += n == OASIS_PRESETS_BANDS && step == OASIS_PRESETS_GRAPHIC_STEP &&
                    !memcmp(bands, OASIS_PRESETS_GRAPHIC_BANDS, sizeof(bands[0]) * OASIS_PRESETS_BANDS);
        rows++;
    }
    /* The import rows: any text read as a file is, a curve sampled, the bands held to 12 dB named. */
    int import = j_get(&d, root, "import"), own_import = 0, imports = 0;
    for (int r = import >= 0 ? d.nodes[import].first : -1; r >= 0; r = d.nodes[r].next) {
        double bands_d[32], want[32], left_want[32], clamped_want[32], gains[32];
        int bands[32];
        int n = numbers(&d, j_get(&d, r, "bands"), bands_d, 32);
        for (int i = 0; i < n; i++)
            bands[i] = (int)bands_d[i];
        double step = 0;
        int s = j_get(&d, r, "step");
        if (s >= 0 && d.nodes[s].type == J_NUM)
            step = d.nodes[s].num;
        int g = numbers(&d, j_get(&d, r, "gains"), want, 32);
        int lw = numbers(&d, j_get(&d, r, "leftOut"), left_want, 32);
        int cw = numbers(&d, j_get(&d, r, "clamped"), clamped_want, 32);
        OasisGraphicReading what;
        bool ok = oasis_presets_graphic_import(j_str(&d, r, "text"), bands, n, step, gains, &what) && g == n && what.left_n == lw &&
                  what.clamped_n == cw;
        for (int i = 0; ok && i < n; i++)
            ok = fabs(gains[i] - want[i]) <= 0.001;
        for (int i = 0; ok && i < lw; i++)
            ok = fabs(what.left_out[i] - left_want[i]) <= 0.001;
        for (int i = 0; ok && i < cw; i++)
            ok = fabs(what.clamped[i] - clamped_want[i]) <= 0.001;
        char name[300];
        const char *row = j_str(&d, r, "name");
        snprintf(name, sizeof(name), "table import: %s", row ? row : "?");
        check(name, ok);
        if (!ok) {
            printf("        got:");
            for (int i = 0; i < n; i++)
                printf(" %g", gains[i]);
            printf(" leftOut %d clamped %d\n", what.left_n, what.clamped_n);
        }
        own_import += n == OASIS_PRESETS_BANDS && step == OASIS_PRESETS_GRAPHIC_STEP &&
                      !memcmp(bands, OASIS_PRESETS_GRAPHIC_BANDS, sizeof(bands[0]) * OASIS_PRESETS_BANDS);
        imports++;
        rows++;
    }
    printf("        %d rows; %d read, %d import and %d write with this player's own bands (and step)\n", rows, own_read,
           own_import, own_write);
    check("the table has rows on this player's own bands", own_read >= 1 && own_write >= 1 && own_import >= 1 && imports >= 5);
    j_free(&d);
    free(text);
}

/* ---- The player's presets file ---- */

typedef struct {
    Doc d;
    int root;
    char *text;
} Snap;
static bool snap_load(Snap *s, const char *card, const char *id) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/.oasis/sync/%s-presets.json", card, id);
    s->text = slurp(path);
    s->root = s->text ? j_parse(&s->d, s->text, strlen(s->text)) : -1;
    return s->root >= 0;
}
static void snap_free(Snap *s) {
    j_free(&s->d);
    free(s->text);
}
/* The text of a preset by kind and exact name; NULL when it isn't listed. */
static const char *snap_text(const Snap *s, const char *kind, const char *name) {
    int list = j_get(&s->d, s->root, "presets");
    for (int c = list >= 0 ? s->d.nodes[list].first : -1; c >= 0; c = s->d.nodes[c].next) {
        const char *k = j_str(&s->d, c, "kind"), *n = j_str(&s->d, c, "name");
        if (k && n && !strcmp(k, kind) && !strcmp(n, name))
            return j_str(&s->d, c, "text");
    }
    return NULL;
}
static int snap_count(const Snap *s) {
    int n = 0, list = j_get(&s->d, s->root, "presets");
    for (int c = list >= 0 ? s->d.nodes[list].first : -1; c >= 0; c = s->d.nodes[c].next)
        n++;
    return n;
}

static const char *WARM = "Preamp: -3.0 dB\r\nFilter 1: ON PK Fc 100 Hz Gain 3.0 dB Q 1.00\r\n";
static const char *HARMAN =
    "Preamp: -6.2 dB\n"
    "Filter 1: ON LSC Fc 105 Hz Gain 6.5 dB Q 0.70\n"
    "Filter 2: ON PK Fc 162 Hz Gain -2.8 dB Q 0.60\n"
    "Filter 3: ON PK Fc 400 Hz Gain 1 dB Q 1\n"
    "Filter 4: ON PK Fc 800 Hz Gain 1 dB Q 1\n"
    "Filter 5: ON PK Fc 1000 Hz Gain 1 dB Q 1\n"
    "Filter 6: ON PK Fc 2000 Hz Gain 1 dB Q 1\n"
    "Filter 7: ON PK Fc 3000 Hz Gain 1 dB Q 1\n"
    "Filter 8: OFF PK Fc 4000 Hz Gain 1 dB Q 1\n"
    "Filter 9: ON PK Fc 5000 Hz Gain 1 dB Q 1\n"
    "Filter 10: ON HSC Fc 6000 Hz Gain 1 dB Q 1\n"
    "Filter 11: ON PK Fc 7000 Hz Gain 1 dB Q 1\n"
    "Filter 12: ON PK Fc 8000 Hz Gain 1 dB Q 1\n"
    "Filter 13: ON PK Fc 9000 Hz Gain 1 dB Q 1\n"
    "Filter 14: ON PK Fc 10000 Hz Gain 1 dB Q 1\n";

static void counting(const char *card) {
    char path[1200];
    int used, total;
    snprintf(path, sizeof(path), "%s/count.txt", card);
    put(path, HARMAN);
    check("14 filters: 10 of 14 used", oasis_presets_peq_filters(path, &used, &total) && used == 10 && total == 14);
    put(path, "\xEF\xBB\xBF" "Preamp: -1 dB\n# a note\nFilter 1: ON PK Fc 100 Hz Gain 1 dB Q 1\nFilter 2: ON BP Fc 200 Hz Q 2\n"
              "Filter 3: None\nFilter 4: ON PK Gain 2 dB Q 1\nFilter 5:\nFilter 6: OFF LPQ Fc 15000 Hz Q 0.71\n"
              "Filter 7: HS Fc 8000 Hz Gain -2 dB\n");
    check("unusable ones counted, empty ones not", oasis_presets_peq_filters(path, &used, &total) && used == 3 && total == 5);
    put(path, "Channel: L\nFilter 1: ON PK Fc 100 Hz Gain 1 dB Q 1\nChannel: R\nFilter 1: ON PK Fc 100 Hz Gain 2 dB Q 1\n"
              "Filter 2: ON PK Fc 200 Hz Gain 2 dB Q 1\n");
    check("a second channel's curve is not read", oasis_presets_peq_filters(path, &used, &total) && used == 1 && total == 1);
    put(path, WARM);
    check("one filter: 1 of 1", oasis_presets_peq_filters(path, &used, &total) && used == 1 && total == 1);
    snprintf(path, sizeof(path), "%s/no-such.txt", card);
    check("no file: false", !oasis_presets_peq_filters(path, &used, &total));
}

static void names(void) {
    check("a plain name", oasis_presets_name_ok("Bass-Boost"));
    check("UTF-8 name", oasis_presets_name_ok("Caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC"));
    check("a slash: no", !oasis_presets_name_ok("Bass/Boost"));
    check("each of \\ : * ? \" < > |: no", !oasis_presets_name_ok("a\\b") && !oasis_presets_name_ok("a:b") && !oasis_presets_name_ok("a*b") &&
                                                  !oasis_presets_name_ok("a?b") && !oasis_presets_name_ok("a\"b") && !oasis_presets_name_ok("a<b") &&
                                                  !oasis_presets_name_ok("a>b") && !oasis_presets_name_ok("a|b"));
    check("a control character: no", !oasis_presets_name_ok("a\tb") && !oasis_presets_name_ok("a\x7f") && !oasis_presets_name_ok("a\xC2\x85"));
    check("spaces at either end: no", !oasis_presets_name_ok(" Warm") && !oasis_presets_name_ok("Warm "));
    check("empty, or a dot first: no", !oasis_presets_name_ok("") && !oasis_presets_name_ok(NULL) && !oasis_presets_name_ok(".hidden"));
    check("not UTF-8: no", !oasis_presets_name_ok("a\xC3") && !oasis_presets_name_ok("\xFF"));
    char long_name[120];
    memset(long_name, 'x', 100);
    long_name[100] = 0;
    check("100 bytes: yes", oasis_presets_name_ok(long_name));
    long_name[100] = 'x';
    long_name[101] = 0;
    check("101 bytes: no", !oasis_presets_name_ok(long_name));
    /* A name typed on the player tidied to its own safe name before it is saved (D364). */
    struct {
        const char *typed, *saved;
        bool ok;
    } TIDY[] = {{"  Commute ", "Commute", true},  {".hidden", "-hidden", true},   {"  .x  ", "-x", true},
                {"Plain", "Plain", true},         {"   ", "", false},              {"a/b ", "a/b", false},
                {"Caf\xC3\xA9 ", "Caf\xC3\xA9", true}, {"..x", "-.x", true}};
    for (size_t i = 0; i < sizeof(TIDY) / sizeof(TIDY[0]); i++) {
        char name[64], what[160];
        snprintf(name, sizeof(name), "%s", TIDY[i].typed);
        oasis_presets_tidy_name(name);
        snprintf(what, sizeof(what), "typed \"%s\" saved as \"%s\"%s", TIDY[i].typed, TIDY[i].saved,
                 TIDY[i].ok ? ", its own safe name" : ", still refused");
        check(what, !strcmp(name, TIDY[i].saved) && oasis_presets_name_ok(name) == TIDY[i].ok);
    }
    check("keys: any case",oasis_presets_same_key("Warm", "WARM") && oasis_presets_same_key("Caf\xC3\xA9", "CAF\xC3\x89"));
    check("keys: Greek and Cyrillic", oasis_presets_same_key("\xCE\xA3\xCE\x91", "\xCF\x83\xCE\xB1") &&
                                           oasis_presets_same_key("\xD0\x91\xD0\x90\xD0\xA1", "\xD0\xB1\xD0\xB0\xD1\x81"));
    check("keys: not the same", !oasis_presets_same_key("Warm", "Warmer") && !oasis_presets_same_key("Warm", "War"));
}

static void put_presets_json(const char *card, const char *body) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/.oasis-sync", card);
    mkdir_p(path);
    snprintf(path, sizeof(path), "%s/.oasis-sync/presets.json", card);
    put(path, body);
}

/* An AutoEq-like curve: more points than bands, one held to 12 dB, two beyond the bands' reach. */
static const char *CURVE = "GraphicEQ: 20 -1; 25 0; 31 1; 40 1.5; 50 2; 63 2; 80 1; 100 0; 200 -1; 400 0; 1000 0.5; 2000 14; "
                           "4000 3; 8000 0; 16000 1; 20000 3\n";

/* The Equalizer's own presets in <scratch>/eq-data/EQ (D363): list, load, save, delete. */
static void equalizer(const char *scratch) {
    char data[1100], dir[1200], path[1300];
    snprintf(data, sizeof(data), "%s/eq-data", scratch);
    snprintf(dir, sizeof(dir), "%s/EQ", data);
    char names[8][OASIS_PRESETS_NAME];
    check("eq: no folder, no presets, nothing to move", oasis_presets_eq_list(data, names, 8) == 0 && oasis_presets_eq_migrate(data) == 0);
    int rock[10] = {5, 4, 2, -1, -2, 0, 3, 4, 5, 5}, got[10];
    check("eq: saved", oasis_presets_eq_save(data, "Commute", rock));
    snprintf(path, sizeof(path), "%s/Commute.txt", dir);
    check("eq: ...as one GraphicEQ line on the ten bands",
          file_is(path, "GraphicEQ: 31 5; 63 4; 125 2; 250 -1; 500 -2; 1000 0; 2000 3; 4000 4; 8000 5; 16000 5\n"));
    OasisGraphicReading what;
    check("eq: loaded back the same, nothing changed by reading it",
          oasis_presets_eq_load(data, "Commute", got, &what) && !memcmp(got, rock, sizeof(rock)) && !what.rounded && !what.left_n &&
              !what.clamped_n);
    check("eq: names it won't take", !oasis_presets_eq_save(data, "a/b", rock) && !oasis_presets_eq_save(data, ".x", rock) &&
                                          !oasis_presets_eq_save(data, "", rock) && !oasis_presets_eq_load(data, "a:b", got, NULL));
    /* Files copied in by hand: an import. */
    snprintf(path, sizeof(path), "%s/Harman GraphicEQ.txt", dir);
    put(path, CURVE);
    snprintf(path, sizeof(path), "%s/Half.txt", dir);
    put(path, "GraphicEQ: 31 0.5; 63 1; 125 -1.5; 250 0; 500 0; 1000 0; 2000 0; 4000 0; 8000 0; 16000 0");
    snprintf(path, sizeof(path), "%s/.hidden.txt", dir);
    put(path, CURVE);
    snprintf(path, sizeof(path), "%s/notes.md", dir);
    put(path, "x");
    snprintf(path, sizeof(path), "%s/b.txt", dir);
    put(path, "GraphicEQ: 1000 1");
    snprintf(path, sizeof(path), "%s/Z.txt", dir);
    put(path, "GraphicEQ: 1000 1");
    int n = oasis_presets_eq_list(data, names, 8);
    check("eq: the .txt files listed, dot files not, in order without case",
          n == 5 && !strcmp(names[0], "b") && !strcmp(names[1], "Commute") && !strcmp(names[2], "Half") &&
              !strcmp(names[3], "Harman GraphicEQ") && !strcmp(names[4], "Z"));
    {
        static const char *const TEN[] = {"Bass 10", "Bass 9", "bass 1"};
        for (int i = 0; i < 3; i++) {
            snprintf(path, sizeof(path), "%s/%s.txt", dir, TEN[i]);
            put(path, "GraphicEQ: 1000 1");
        }
        int many = oasis_presets_eq_list(data, names, 8);
        check("eq: numbers in names as numbers (D412)",
              many == 8 && !strcmp(names[1], "bass 1") && !strcmp(names[2], "Bass 9") && !strcmp(names[3], "Bass 10"));
        for (int i = 0; i < 3; i++) {
            snprintf(path, sizeof(path), "%s/%s.txt", dir, TEN[i]);
            unlink(path);
        }
        oasis_presets_eq_list(data, names, 8);
    }
    check("eq: the list's first max", oasis_presets_eq_list(data, names, 2) == 2 && !strcmp(names[1], "Commute"));
    check("eq: a curve read at whole dB", oasis_presets_eq_load(data, "Harman GraphicEQ", got, &what) && got[0] == 1 && got[1] == 2 &&
                                              got[6] == 12 && got[8] == 0 && got[9] == 1);
    check("eq: ...rounded, two points left out, a band held, all said", what.rounded && what.left_n == 2 && what.clamped_n == 1 &&
                                                                       what.clamped[0] == 2000);
    snprintf(path, sizeof(path), "%s/Harman GraphicEQ.txt", dir);
    check("eq: ...its file left as it is", file_is(path, CURVE));
    check("eq: half dB rounded half away from zero, and said", oasis_presets_eq_load(data, "Half", got, &what) && got[0] == 1 &&
                                                               got[1] == 1 && got[2] == -2 && what.rounded && !what.left_n && !what.clamped_n);
    check("eq: saved under another case replaces it", oasis_presets_eq_save(data, "COMMUTE", rock));
    snprintf(path, sizeof(path), "%s/Commute.txt", dir);
    char path2[1300];
    snprintf(path2, sizeof(path2), "%s/COMMUTE.txt", dir);
    check("eq: ...the old case gone", !exists(path) && exists(path2));
    check("eq: deleted", oasis_presets_eq_delete(data, "COMMUTE") && !exists(path2) && !oasis_presets_eq_delete(data, "COMMUTE"));
    check("eq: no .part left", no_parts(dir));
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <empty folder> [graphic-eq-text.json]\n", argv[0]);
        return 2;
    }
    const char *card = argv[1], *id = "RS2-II-0123456789", *model = "HiBy RS2 II";
    char path[1200], peq[1100], eq[1100], old[1100], sync[1100], data[1100];
    snprintf(data, sizeof(data), "%s/.oasis", card);
    snprintf(peq, sizeof(peq), "%s/.oasis/PEQ", card);
    snprintf(eq, sizeof(eq), "%s/.oasis/EQ", card);
    snprintf(old, sizeof(old), "%s/.oasis/.local/eq", card);
    snprintf(sync, sizeof(sync), "%s/.oasis/sync", card);

    table(argc > 2 ? argv[2] : "tools/graphic-eq-text.json");
    names();
    counting(card);
    equalizer(argv[1]);

    /* ---- The snapshot ---- */
    Snap s;
    check("no folders: a file with no presets", oasis_presets_write(card, id, model, 1797000000LL) && snap_load(&s, card, id) &&
                                                     snap_count(&s) == 0);
    snap_free(&s);
    mkdir_p(peq);
    mkdir_p(old);
    mkdir_p(eq);
    snprintf(path, sizeof(path), "%s/Warm.txt", peq);
    put(path, WARM);
    snprintf(path, sizeof(path), "%s/Harman 14.txt", peq);
    put(path, HARMAN);
    snprintf(path, sizeof(path), "%s/.hidden.txt", peq);
    put(path, WARM);
    snprintf(path, sizeof(path), "%s/Bass?Boost.txt", peq);
    put(path, WARM);
    snprintf(path, sizeof(path), "%s/Not text.txt", peq);
    put(path, "Preamp: \xFF\xFE dB\n");
    snprintf(path, sizeof(path), "%s/readme.md", peq);
    put(path, "not a preset");
    snprintf(path, sizeof(path), "%s/Same.txt", peq);
    put(path, WARM);
    /* Sonix's old graphic presets, moved into EQ by the first snapshot; one already there under its name stays. */
    snprintf(path, sizeof(path), "%s/Mine.ini", old);
    put(path, "# equalizer preset\nb0=0\nb1=2\nb2=-3\nb3=0\nb4=0\nb5=0\nb6=0\nb7=0\nb8=0\nb9=5\n");
    snprintf(path, sizeof(path), "%s/Loud.ini", old);
    put(path, "# equalizer preset\nb0=15\nb9=-20\n");
    snprintf(path, sizeof(path), "%s/Same.ini", old);
    put(path, "# equalizer preset\nb5=1\n");
    snprintf(path, sizeof(path), "%s/Same.txt", eq);
    put(path, "GraphicEQ: 1000 2\n");
    snprintf(path, sizeof(path), "%s/Curve.txt", eq);
    put(path, CURVE);
    check("snapshot written", oasis_presets_write(card, id, model, 1797000000LL));
    snprintf(path, sizeof(path), "%s/Mine.ini.migrated", old);
    char gone_ini[1200];
    snprintf(gone_ini, sizeof(gone_ini), "%s/Mine.ini", old);
    check("old presets moved: each .ini renamed .migrated", exists(path) && !exists(gone_ini));
    snprintf(path, sizeof(path), "%s/Same.txt", eq);
    check("...one already in EQ under its name left as it is", file_is(path, "GraphicEQ: 1000 2\n"));
    check("...and moved only once", oasis_presets_eq_migrate(data) == 0);
    check("snapshot reads", snap_load(&s, card, id));
    check("format 1, player ID, model", j_long(&s.d, s.root, "format", 0) == 1 && j_str(&s.d, s.root, "playerID") &&
                                             !strcmp(j_str(&s.d, s.root, "playerID"), id) && !strcmp(j_str(&s.d, s.root, "model"), model));
    check("written in UTC", j_str(&s.d, s.root, "written") && !strcmp(j_str(&s.d, s.root, "written"), "2026-12-11T14:40:00Z"));
    check("no tookIn before any take-in", j_get(&s.d, s.root, "tookIn") < 0);
    int limits = j_get(&s.d, s.root, "limits");
    double bands[16];
    int nb = numbers(&s.d, j_get(&s.d, limits, "graphicBands"), bands, 16);
    bool bands_ok = nb == 10;
    for (int i = 0; bands_ok && i < 10; i++)
        bands_ok = (int)bands[i] == OASIS_PRESETS_GRAPHIC_BANDS[i];
    check("limits: 10 filters, the ten bands with 63 Hz, whole dB",
          j_long(&s.d, limits, "peqFilters", 0) == 10 && j_long(&s.d, limits, "graphicStep", 0) == 1 && bands_ok &&
              OASIS_PRESETS_GRAPHIC_BANDS[1] == 63);
    check("both kinds listed, the rest left out", snap_count(&s) == 7);
    check("a PEQ file's text as it is", snap_text(&s, "peq", "Warm") && !strcmp(snap_text(&s, "peq", "Warm"), WARM) &&
                                            snap_text(&s, "peq", "Harman 14") && !strcmp(snap_text(&s, "peq", "Harman 14"), HARMAN));
    check("hidden, unsafe, not UTF-8 and other files left out", !snap_text(&s, "peq", ".hidden") && !snap_text(&s, "peq", "Bass?Boost") &&
                                                                    !snap_text(&s, "peq", "Not text") && !snap_text(&s, "peq", "readme"));
    check("a moved preset as its GraphicEQ line on this player's bands",
          snap_text(&s, "eq", "Mine") &&
              !strcmp(snap_text(&s, "eq", "Mine"), "GraphicEQ: 31 0; 63 2; 125 -3; 250 0; 500 0; 1000 0; 2000 0; 4000 0; 8000 0; 16000 5\n"));
    check("its bands held to 12 dB as the engine held them, the missing 0",
          snap_text(&s, "eq", "Loud") &&
              !strcmp(snap_text(&s, "eq", "Loud"), "GraphicEQ: 31 12; 63 0; 125 0; 250 0; 500 0; 1000 0; 2000 0; 4000 0; 8000 0; 16000 -12\n"));
    check("an EQ file's text as it is, a curve too", snap_text(&s, "eq", "Curve") && !strcmp(snap_text(&s, "eq", "Curve"), CURVE));
    check("a peq and an eq preset of one name", snap_text(&s, "peq", "Same") && snap_text(&s, "eq", "Same"));
    snap_free(&s);
    check("no .part left", no_parts(sync));

    /* ---- Take-in ---- */
    int written, removed, passed;
    check("no presets.json: nothing", oasis_presets_take_in(card, id, model, 1797000100LL, &written, &removed, &passed) == -1);
    put_presets_json(card, "{\"format\":1,\"player\":\"R1-999\",\"written\":\"2026-12-12T12:41:00.000Z\","
                           "\"presets\":[{\"kind\":\"peq\",\"name\":\"Other\",\"text\":\"Preamp: 0 dB\"}],\"removed\":[]}");
    check("another player's: passed over", oasis_presets_take_in(card, id, model, 1797000100LL, &written, &removed, &passed) == -1);
    snprintf(path, sizeof(path), "%s/Other.txt", peq);
    check("...and nothing of it written", !exists(path));
    put_presets_json(card, "{\"format\":2,\"player\":\"RS2-II-0123456789\",\"written\":\"2026-12-12T12:41:00.000Z\",\"presets\":[],\"removed\":[]}");
    check("another format: passed over", oasis_presets_take_in(card, id, model, 1797000100LL, NULL, NULL, NULL) == -1);

    /* The computer's list: a preset replaced by another case, a graphic one read onto this player's bands, removals by key
     * and kind, and what is passed over. */
    char big[70 * 1024];
    memset(big, 'x', sizeof(big) - 1);
    big[sizeof(big) - 1] = 0;
    size_t body_cap = sizeof(big) + 4096;
    char *body = malloc(body_cap);
    snprintf(body, body_cap,
             "\xEF\xBB\xBF{\n  \"format\" : 1,\n  \"library\" : \"LIB\",\n  \"player\" : \"RS2-II-0123456789\",\n"
             "  \"written\" : \"2026-12-12T12:41:00.123Z\",\n  \"presets\" : [\n"
             "    {\"kind\":\"peq\",\"name\":\"WARM\",\"text\":\"Preamp: -1 dB\\nFilter 1: ON PK Fc 120 Hz Gain 2 dB Q 1\"},\n"
             "    {\"kind\":\"peq\",\"name\":\"Harman 14\",\"text\":\"%s\"},\n"
             "    {\"kind\":\"eq\",\"name\":\"Mine\",\"text\":\"GraphicEQ: 31 0; 62 1.5; 125 -2.5; 250 0.4; 500 0; 1000 0; 2000 0; 4000 0; 8000 0; 16000 0\"},\n"
             "    {\"kind\":\"eq\",\"name\":\"Fresh\",\"text\":\"GraphicEQ: 31 20; 16000 -0.5\"},\n"
             "    {\"kind\":\"peq\",\"name\":\"\\u00c4rger\",\"text\":\"Preamp: 0 dB\"},\n"
             "    {\"kind\":\"peq\",\"name\":\"Bad/Name\",\"text\":\"Preamp: 0 dB\"},\n"
             "    {\"kind\":\"peq\",\"name\":\".dot\",\"text\":\"Preamp: 0 dB\"},\n"
             "    {\"kind\":\"peq\",\"name\":\" Spaced\",\"text\":\"Preamp: 0 dB\"},\n"
             "    {\"kind\":\"eq\",\"name\":\"No line\",\"text\":\"Preamp: 0 dB\"},\n"
             "    {\"kind\":\"mseb\",\"name\":\"Mseb\",\"text\":\"x\"},\n"
             "    {\"kind\":\"peq\",\"name\":\"Too long\",\"text\":\"%s\"}\n"
             "  ],\n  \"removed\" : [ {\"kind\":\"eq\",\"name\":\"loud\"}, {\"kind\":\"eq\",\"name\":\"same\"},\n"
             "                      {\"kind\":\"peq\",\"name\":\"Gone\"} ]\n}\n",
             "Preamp: -6.2 dB\\nFilter 1: ON LSC Fc 105 Hz Gain 6.5 dB Q 0.70", big);
    put_presets_json(card, body);
    snprintf(path, sizeof(path), "%s/\xC3\xA4rger.txt", peq);
    put(path, "old");
    check("taken in", oasis_presets_take_in(card, id, model, 1797000200LL, &written, &removed, &passed) == 1);
    printf("        written %d, removed %d, passed over %d\n", written, removed, passed);
    check("six written, two removed, five passed over", written == 6 && removed == 2 && passed == 5);
    snprintf(path, sizeof(path), "%s/WARM.txt", peq);
    check("a peq text written as it is, under the new case", file_is(path, "Preamp: -1 dB\nFilter 1: ON PK Fc 120 Hz Gain 2 dB Q 1"));
    snprintf(path, sizeof(path), "%s/Warm.txt", peq);
    check("the old case gone", !exists(path));
    snprintf(path, sizeof(path), "%s/Harman 14.txt", peq);
    check("one of the same name replaced", file_is(path, "Preamp: -6.2 dB\nFilter 1: ON LSC Fc 105 Hz Gain 6.5 dB Q 0.70"));
    snprintf(path, sizeof(path), "%s/\xC3\x84rger.txt", peq);
    check("a name past ASCII replaced by its key", file_is(path, "Preamp: 0 dB"));
    snprintf(path, sizeof(path), "%s/\xC3\xA4rger.txt", peq);
    check("...its old case gone", !exists(path));
    snprintf(path, sizeof(path), "%s/Mine.txt", eq);
    check("an eq text kept as it is in EQ, half dB and 62 Hz too",
          file_is(path, "GraphicEQ: 31 0; 62 1.5; 125 -2.5; 250 0.4; 500 0; 1000 0; 2000 0; 4000 0; 8000 0; 16000 0"));
    snprintf(path, sizeof(path), "%s/Fresh.txt", eq);
    check("a new eq preset as it is", file_is(path, "GraphicEQ: 31 20; 16000 -0.5"));
    int g10[10];
    OasisGraphicReading what;
    check("...played at whole dB: 12 and -1, held and rounded said",
          oasis_presets_eq_load(data, "Fresh", g10, &what) && g10[0] == 12 && g10[9] == -1 && what.rounded && what.clamped_n == 1 &&
              file_is(path, "GraphicEQ: 31 20; 16000 -0.5"));
    snprintf(path, sizeof(path), "%s/No line.txt", eq);
    check("an eq text with no GraphicEQ line kept too (it reads as nothing)", file_is(path, "Preamp: 0 dB") &&
                                                                             !oasis_presets_eq_load(data, "No line", g10, NULL));
    snprintf(path, sizeof(path), "%s/Loud.txt", eq);
    check("removed by key", !exists(path));
    snprintf(path, sizeof(path), "%s/Same.txt", eq);
    char path2[1200];
    snprintf(path2, sizeof(path2), "%s/Same.txt", peq);
    check("removed by kind: the eq one goes, the peq one of its name stays", !exists(path) && exists(path2));
    snprintf(path, sizeof(path), "%s/Bad-Name.txt", peq);
    snprintf(path2, sizeof(path2), "%s/Too long.txt", peq);
    check("unsafe names and a text over 64 KiB passed over", !exists(path) && !exists(path2));
    snprintf(path, sizeof(path), "%s/Not text.txt", peq);
    snprintf(path2, sizeof(path2), "%s/readme.md", peq);
    check("presets not listed left alone", exists(path) && exists(path2));
    snprintf(path, sizeof(path), "%s/%s-presets-took-in.txt", sync, id);
    check("noted as taken in", file_is(path, "2026-12-12T12:41:00.123Z\n"));
    check("snapshot written again with tookIn", snap_load(&s, card, id) && j_str(&s.d, s.root, "tookIn") &&
                                                    !strcmp(j_str(&s.d, s.root, "tookIn"), "2026-12-12T12:41:00.123Z"));
    check("...listing what was taken in", snap_text(&s, "peq", "WARM") && !snap_text(&s, "peq", "Warm") &&
                                             snap_text(&s, "eq", "Fresh") && !snap_text(&s, "eq", "Loud") &&
                                             !strcmp(snap_text(&s, "eq", "Mine"),
                                                     "GraphicEQ: 31 0; 62 1.5; 125 -2.5; 250 0.4; 500 0; 1000 0; 2000 0; 4000 0; 8000 0; 16000 0"));
    check("...written at the take-in's time", !strcmp(j_str(&s.d, s.root, "written"), "2026-12-11T14:43:20Z"));
    snap_free(&s);
    check("no .part left in the folders", no_parts(peq) && no_parts(eq) && no_parts(sync));

    /* Once per written. */
    snprintf(path, sizeof(path), "%s/WARM.txt", peq);
    unlink(path);
    check("the same written again: taken in before", oasis_presets_take_in(card, id, model, 1797000300LL, &written, &removed, &passed) == 0);
    check("...nothing written", !exists(path) && written == 0);
    put_presets_json(card, "{\"format\":1,\"player\":\"RS2-II-0123456789\",\"written\":\"2026-12-12T13:00:00.000Z\","
                           "\"presets\":[{\"kind\":\"peq\",\"name\":\"Warm\",\"text\":\"Preamp: 0 dB\"}],\"removed\":[]}");
    check("a new written: taken in", oasis_presets_take_in(card, id, model, 1797000400LL, &written, &removed, &passed) == 1 && written == 1);
    snprintf(path, sizeof(path), "%s/Warm.txt", peq);
    check("...and written", file_is(path, "Preamp: 0 dB"));

    /* Over the limits: the whole file passed over. */
    size_t cap = 600 * 64 + 256, at = 0;
    char *many = malloc(cap);
    at += (size_t)snprintf(many + at, cap - at, "{\"format\":1,\"player\":\"%s\",\"written\":\"W-many\",\"presets\":[", id);
    for (int i = 0; i < 513; i++)
        at += (size_t)snprintf(many + at, cap - at, "%s{\"kind\":\"peq\",\"name\":\"P%d\",\"text\":\"Preamp: 0 dB\"}", i ? "," : "", i);
    snprintf(many + at, cap - at, "],\"removed\":[]}");
    put_presets_json(card, many);
    check("513 presets: passed over", oasis_presets_take_in(card, id, model, 1797000500LL, NULL, NULL, NULL) == -1);
    snprintf(path, sizeof(path), "%s/P0.txt", peq);
    check("...nothing of it written", !exists(path));
    free(many);
    size_t huge_n = 1024 * 1024 + 16;
    char *huge = malloc(huge_n + 1);
    int head = snprintf(huge, huge_n, "{\"format\":1,\"player\":\"%s\",\"written\":\"W-huge\",\"presets\":[],\"removed\":[]}", id);
    memset(huge + head, ' ', huge_n - (size_t)head);
    huge[huge_n] = 0;
    put_presets_json(card, huge);
    check("over 1 MiB: passed over", oasis_presets_take_in(card, id, model, 1797000600LL, NULL, NULL, NULL) == -1);
    free(huge);
    put_presets_json(card, "{\"format\":1,\"player\":");
    check("broken JSON: passed over", oasis_presets_take_in(card, id, model, 1797000700LL, NULL, NULL, NULL) == -1);
    snprintf(path, sizeof(path), "%s/%s-presets-took-in.txt", sync, id);
    check("still noted as the last one taken in", file_is(path, "2026-12-12T13:00:00.000Z\n"));
    free(body);

    /* AutoEq's file names (the R3 Pro II trial, 2026-12-10): a preset is named as the pages show it, without
     * " ParametricEQ" or " GraphicEQ", and taken in and removed by that name. */
    snprintf(path, sizeof(path), "%s/Trial Harman ParametricEQ.txt", peq);
    put(path, HARMAN);
    snprintf(path, sizeof(path), "%s/Trial Curve GraphicEQ.txt", eq);
    put(path, CURVE);
    snprintf(path, sizeof(path), "%s/X.txt", peq);
    put(path, "x plain");
    snprintf(path, sizeof(path), "%s/X ParametricEQ.txt", peq);
    put(path, "x autoeq");
    snprintf(path, sizeof(path), "%s/ParametricEQ.txt", peq); /* nothing before the suffix: its own name */
    put(path, "just a file");
    check("AutoEq names: snapshot written", oasis_presets_write(card, id, model, 1797000800LL) && snap_load(&s, card, id));
    check("...a PEQ file named less \" ParametricEQ\"", snap_text(&s, "peq", "Trial Harman") &&
                                                         !strcmp(snap_text(&s, "peq", "Trial Harman"), HARMAN) &&
                                                         !snap_text(&s, "peq", "Trial Harman ParametricEQ"));
    check("...an EQ file named less \" GraphicEQ\"", snap_text(&s, "eq", "Trial Curve") && !strcmp(snap_text(&s, "eq", "Trial Curve"), CURVE) &&
                                                      !snap_text(&s, "eq", "Trial Curve GraphicEQ"));
    int xs = 0, list = j_get(&s.d, s.root, "presets");
    for (int c = list >= 0 ? s.d.nodes[list].first : -1; c >= 0; c = s.d.nodes[c].next) {
        const char *k = j_str(&s.d, c, "kind"), *nm = j_str(&s.d, c, "name");
        xs += k && nm && !strcmp(k, "peq") && oasis_presets_same_key(nm, "x");
    }
    check("...two files of one shown name: the first the page lists goes, the other is left out",
          xs == 1 && snap_text(&s, "peq", "X") && !strcmp(snap_text(&s, "peq", "X"), "x plain"));
    check("...a file named only the suffix keeps its name", snap_text(&s, "peq", "ParametricEQ") != NULL);
    snap_free(&s);
    put_presets_json(card, "{\"format\":1,\"player\":\"RS2-II-0123456789\",\"written\":\"2026-12-12T14:00:00.000Z\","
                           "\"presets\":[{\"kind\":\"peq\",\"name\":\"Trial Harman\",\"text\":\"Preamp: -2 dB\"}],"
                           "\"removed\":[{\"kind\":\"eq\",\"name\":\"trial curve\"},{\"kind\":\"peq\",\"name\":\"x\"}]}");
    check("AutoEq names: taken in", oasis_presets_take_in(card, id, model, 1797000900LL, &written, &removed, &passed) == 1 &&
                                        written == 1 && removed == 2 && passed == 0);
    char path2b[1200];
    snprintf(path, sizeof(path), "%s/Trial Harman ParametricEQ.txt", peq);
    snprintf(path2b, sizeof(path2b), "%s/Trial Harman.txt", peq);
    check("...replaced by its shown name: the AutoEq file gone, <name>.txt written", !exists(path) && file_is(path2b, "Preamp: -2 dB"));
    snprintf(path, sizeof(path), "%s/Trial Curve GraphicEQ.txt", eq);
    check("...removed by its shown name", !exists(path));
    snprintf(path, sizeof(path), "%s/X.txt", peq);
    snprintf(path2b, sizeof(path2b), "%s/X ParametricEQ.txt", peq);
    check("...of two files of one shown name only the one listed removed", !exists(path) && exists(path2b));
    check("...and the other is listed now", snap_load(&s, card, id) && snap_text(&s, "peq", "X") &&
                                                !strcmp(snap_text(&s, "peq", "X"), "x autoeq"));
    snap_free(&s);
    check("AutoEq names: no .part left", no_parts(peq) && no_parts(eq));

    printf(failures ? "oasis_presets: %d failed\n" : "oasis_presets: all good\n", failures);
    return failures ? 1 : 0;
}
