/* Host test of Chinese names in pinyin order (D498), on Sonix's own library.c with Oasis's table of readings; built on
 * number-order-test.c, whose made-up card and library it uses. tools/asan-check.sh builds it where the checkout has
 * LIBRARY_HAS_READINGS.
 *   ./pinyin-order-test <empty folder> */
#define main number_order_main
#include "number-order-test.c"
#undef main

#include "pinyin.h"

static void pinyin(bool on) {
    library_set_readings(on ? pinyin_reading : NULL, PINYIN_TABLE);
    pinyin_names(on);
}
static void readings(void) {
    static const struct {
        const char *read;
        uint32_t code;
    } ROWS[] = {{"zhouA", 0x5468}, {"aE", 0x554A},   {"nuH", 0x5973}, {"luI", 0x7EFF},  {"lueI", 0x7565}, {"deE", 0x7684},
                {"dengD", 0x9127}, {"taiB", 0x81FA}, {"wanA", 0x7063}, {"lingB", 0x3007}, {"yuD", 0x9FA5},  {"", 'z'},
                {"", 0x3042},      {"", 0xD55C},     {"", 0x4DC0},     {"", 0x20000},     {"", 0},          {"", 0xFFFFFFFF}};
    for (size_t i = 0; i < sizeof(ROWS) / sizeof(ROWS[0]); i++) {
        char out[PINYIN_READING_MAX + 1] = {0}, said[60];
        int n = pinyin_reading(ROWS[i].code, out);
        snprintf(said, sizeof(said), "U+%04X reads \"%s\"", (unsigned)ROWS[i].code, ROWS[i].read);
        check(said, n == (int)strlen(ROWS[i].read) && !strcmp(out, ROWS[i].read));
    }
    int bad = 0, some = 0;
    for (uint32_t c = 0; c < 0x11000; c++) {
        char out[PINYIN_READING_MAX + 1];
        memset(out, '!', sizeof(out));
        int n = pinyin_reading(c, out);
        some += n > 0;
        bad += n < 0 || n == 1 || n >= PINYIN_READING_MAX || (n && (out[n - 1] < 'A' || out[n - 1] > 'J')) || out[n] != '!';
        for (int i = 0; i < n - 1; i++)
            bad += out[i] < 'a' || out[i] > 'z';
    }
    check("every reading is letters and a mark, in its room", !bad && some > 27000);
}
static void orders(void) {
    static const struct {
        const char *a, *b;
        int library, file, off; /* in pinyin order: the library's lists, and Files; and the library's without it */
    } ROWS[] = {
        {"周杰伦", "Zebra", 1, 1, 1},
        {"周杰伦", "Zz Top", -1, -1, 1},
        {"北京", "Beatles", 1, 1, 1},
        {"北京", "Bon Jovi", -1, -1, 1},
        {"The Beatles", "北京", -1, 1, -1}, /* only the library passes over an article */
        {"周杰伦", "Zhou Jielun", 1, 1, 1}, /* the name in letters, then in characters */
        {"周杰伦", "Zhoua", -1, -1, 1},
        {"西安", "先", -1, -1, 1},          /* xi an before xian */
        {"路", "绿", -1, -1, 1},            /* lu, then lu with dots, then luan */
        {"绿", "乱", -1, -1, 1},
        {"妈", "马", -1, -1, -1},           /* by tone */
        {"马", "骂", -1, -1, -1},
        {"周b", "州a", -1, -1, -1},         /* read alike: a character's names stay together */
        {"新 2", "新 10", -1, -1, -1},      /* numbers as before (D412) */
        {"新2", "新10", -1, -1, -1},
        {"1989", "啊", -1, -1, -1},
        {"Zz", "あ", -1, -1, -1},           /* kana, Hangul and the rest stay past Z */
        {"周", "あ", -1, 1, 1},
        {"周", "한", -1, -1, -1},
        {"A周", "Az", 1, 1, 1},
        {"A周", "Azz", -1, -1, 1},
        {"鄧麗君", "邓丽君", 1, 1, 1},      /* the same reading, the older characters after */
        {"周", "周", 0, 0, 0},
        {"周", "周杰伦", -1, -1, -1},
    };
    for (size_t i = 0; i < sizeof(ROWS) / sizeof(ROWS[0]); i++) {
        const char *a = ROWS[i].a, *b = ROWS[i].b;
        char said[200];
        pinyin(true);
        snprintf(said, sizeof(said), "\"%s\" against \"%s\"", a, b);
        bool files = i == 17 || (sign(name_order(a, b)) == ROWS[i].file && sign(name_order(b, a)) == -ROWS[i].file);
        check(said, collate(a, b) == ROWS[i].library && collate(b, a) == -ROWS[i].library && keys(a, b) == ROWS[i].library && files &&
                        sign(library_name_order(a, b)) == sign(name_order(a, b)));
        pinyin(false);
        snprintf(said, sizeof(said), "and as before without it: \"%s\", \"%s\"", a, b);
        check(said, collate(a, b) == ROWS[i].off && keys(a, b) == ROWS[i].off && sign(library_name_order(a, b)) == sign(name_order(a, b)));
    }
    static const struct {
        const char *name;
        char on, off;
    } LETTERS[] = {{"周杰伦", 'Z', '~'}, {"啊", 'A', '~'}, {"女", 'N', '~'}, {"あ", '~', '~'}, {"한", '~', '~'}, {"The 北京", 'B', '~'}, {"Zebra", 'Z', 'Z'}, {"9", '#', '#'}, {"", '#', '#'}};
    for (size_t i = 0; i < sizeof(LETTERS) / sizeof(LETTERS[0]); i++)
        for (int on = 0; on < 2; on++) {
            char key[LIBRARY_SORT_KEY_MAX], said[80], want = on ? LETTERS[i].on : LETTERS[i].off;
            pinyin(on);
            library_sort_key(LETTERS[i].name, key, sizeof(key));
            snprintf(said, sizeof(said), "\"%s\" is at %c %s", LETTERS[i].name, want, on ? "in pinyin order" : "without it");
            check(said, library_index_letter(LETTERS[i].name) == want && library_index_letter_of_key(key) == want);
        }
}
/* The keys against the order over names made at random, as number-order-test.c does, with Chinese in them. */
static void agree_pinyin(void) {
    static const char *const PIECES[] = {"周", "州", "杰", "绿", "路", "乱", "西", "安", "先", "あ", "한", "zhou", "Zhou", "lu", "xi", "A", "z", "J",
                                         "1", "10", "02", " ", "The ", "-", "[", "_", "\xC3\xA9", "\xE5\x91", "\xE5", "\xF0\x9F\x8E\xB5", "\x01"};
    static char key[2500][LIBRARY_SORT_KEY_MAX];
    pinyin(true);
    for (int i = 0; i < 2500; i++) {
        names[i][0] = 0;
        for (unsigned n = pick(6); n; n--)
            strncat(names[i], PIECES[pick(sizeof(PIECES) / sizeof(PIECES[0]))], sizeof(names[i]) - strlen(names[i]) - 1);
        library_sort_key(names[i], key[i], sizeof(key[i]));
    }
    long wrong = 0, files = 0, letters = 0;
    for (int i = 0; i < 2500; i++) {
        letters += library_index_letter(names[i]) != library_index_letter_of_key(key[i]);
        for (int j = i; j < 2500; j++) {
            int c = collate(names[i], names[j]);
            if ((c != sign(strcmp(key[i], key[j])) || c != -collate(names[j], names[i])) && !wrong++)
                printf("  \"%s\" \"%s\": the order says %d, the keys %d\n", names[i], names[j], c, sign(strcmp(key[i], key[j])));
            int f = sign(name_order(names[i], names[j]));
            if ((sign(library_name_order(names[i], names[j])) != f || f != -sign(name_order(names[j], names[i])) || (!f && strcmp(names[i], names[j]))) && !files++)
                printf("  \"%s\" \"%s\": Files\n", names[i], names[j]);
        }
    }
    check("the keys and the order agree over three million pairs", !wrong);
    check("Sonix's order of file names is Oasis's, and says one is first", !files);
    check("and the strip's letters", !letters);
    char most[3 * 600 + 1];
    for (int i = 0; i < 600; i++)
        memcpy(most + 3 * i, "双", 3);
    most[sizeof(most) - 1] = 0;
    int held = 1;
    for (size_t size = 2; size <= LIBRARY_SORT_KEY_MAX; size++) {
        char *room = malloc(size);
        library_sort_key(most, room, size);
        held &= strlen(room) < size;
        free(room);
    }
    check("a long name's key is cut to its room", held);
    pinyin(false);
}
static bool marked_pinyin(void) { return number("SELECT COUNT(*) FROM COUNT_TABLE WHERE keys=2") == 1; }
static bool lists_in_order(void) { return in_order(LIBRARY_LIST_TRACKS) && in_order(LIBRARY_LIST_ALBUMS) && in_order(LIBRARY_LIST_ARTISTS); }
static int at_letter(char letter) {
    int counts[LIBRARY_INDEX_BUCKETS] = {0};
    library_index_t *ix = library_index_open(LIBRARY_LIST_TRACKS, LIBRARY_FILTER_NONE, NULL, LIBRARY_ORDER_DEFAULT, false);
    int n = ix && library_index_buckets(ix, counts) ? counts[library_index_slot(letter)] : -1;
    if (ix)
        library_index_close(ix);
    return n;
}
static void library_flipped(const char *home) {
    char card[500], db[500];
    snprintf(card, sizeof(card), "%s/card", home);
    snprintf(db, sizeof(db), "%s/library.db", home);
    mkdir(card, 0777);
    static const char *const SONGS[] = {"晴天", "稻香", "夜曲", "七里香", "Zebra", "Apple", "Queen", "青花瓷", "安静", "告白气球", "Dear", "Yellow", "珊瑚海", "9 Lives", "あの日"};
    static const char *const ALBUMS[] = {"叶惠美", "范特西", "Fearless", "Abbey Road", "依然范特西", "魔杰座", "Yes", "Zoo", "我很忙", "八度空间", "Moon", "Wish", "十一月的萧邦", "跨时代", "Jay"}; /* one song each */
    for (int i = 0; i < 15; i++)
        a_file(card, ALBUMS[i], SONGS[i]);
    pinyin(false);
    check("a library opens", library_open(db));
    side_open(db);
    library_scan_start(card);
    check("a scan without pinyin order", wait_for(scan_over, 60) && marked() && !wrong_keys() && lists_in_order());
    check("Chinese past Z", at_letter('Z') == 1 && at_letter('Q') == 1 && at_letter('~') == 9);

    unsigned before = library_revision(LIBRARY_LIST_TRACKS);
    pinyin(true);
    check("switched on, the lists are to be read again", library_revision(LIBRARY_LIST_TRACKS) != before);
    check("and are in pinyin order at once", lists_in_order());
    check("the keys written again, and marked as its own", wait_for(marked_pinyin, 30) && !wrong_keys() && !marked());
    check("in order by them", lists_in_order());
    check("Chinese at its letters", at_letter('Q') == 4 && at_letter('A') == 2 && at_letter('~') == 1 && at_letter('Z') == 1);
    library_close();
    library_open(db);
    usleep(200000);
    check("the next start has nothing to write", marked_pinyin() && !wrong_keys() && lists_in_order());
    library_close();
    pinyin(false);
    library_open(db);
    check("switched off while closed, written back at the start", lists_in_order() && wait_for(marked, 30) && !wrong_keys());
    for (int i = 0; i < 9; i++)
        pinyin(!(i & 1));
    check("switched back and forth, the last holds", wait_for(marked_pinyin, 30) && !wrong_keys() && lists_in_order());

    read_wait_us = 100000;
    library_scan_start(card);
    usleep(500000);
    check("a scan is under way", library_scan_running());
    pinyin(false);
    check("switched during a scan: right once both are done",
          wait_for(scan_over, 60) && wait_for(marked, 30) && !wrong_keys() && lists_in_order() && library_track_count() == 15);
    library_scan_start(card); /* and before the first track is in */
    pinyin(true);
    check("switched as a scan starts", wait_for(scan_over, 60) && wait_for(marked_pinyin, 30) && !wrong_keys() && lists_in_order());
    read_wait_us = 0;
    library_close();
    pinyin(false);
    sqlite3_close(side);
}
int main(int argc, char **argv) {
    if (argc < 2)
        return 2;
    readings();
    orders();
    agree_pinyin();
    library_flipped(argv[1]);
    printf("%s\n", failures ? "OASIS_PINYIN_ORDER_TEST_FAILED" : "OASIS_PINYIN_ORDER_TEST_OK");
    return failures != 0;
}
