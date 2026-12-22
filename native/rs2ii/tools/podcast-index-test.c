/* Host test of a podcast episode deleted from the player (D280), on a made-up card: the file taken off it by Files' own
 * delete (files.c), and Oasis's index of the Podcast folder (podcast_index.c) and the queue following. Needs SQLite,
 * which Sonix's checkout carries (tools/asan-check.sh builds it):
 *   cc -c -I $SONIX $SONIX/src/system/db/sqlite3_impl.c -o sqlite3.o
 *   cc -std=c11 -Wall -Wextra -Werror -I src -I $SONIX tools/podcast-index-test.c src/podcast_index.c src/files.c \
 *      sqlite3.o -lpthread -ldl -lm -o podcast-index-test
 *   ./podcast-index-test <empty folder, for the made-up card> */
#define _GNU_SOURCE
#include "files.h"
#include "podcast_index.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "src/system/db/sqlite3.h"

static int failures;
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", name);
    if (!ok)
        failures++;
}
static char card[600];
static const char *at(const char *rel) {
    static char paths[16][1200];
    static int next;
    char *p = paths[next++ % 16];
    snprintf(p, sizeof(paths[0]), "%s/%s", card, rel);
    return p;
}
static void put(const char *rel) {
    FILE *f = fopen(at(rel), "w");
    if (f) {
        fputs("x", f);
        fclose(f);
    }
}
static int there(const char *rel) {
    struct stat st;
    return !lstat(at(rel), &st);
}
/* A row as the pass writes one, with a place as listening leaves it. */
static void row(sqlite3 *db, const char *rel, const char *show, int left_at) {
    sqlite3_stmt *q = NULL;
    sqlite3_prepare_v2(db,
                       "INSERT INTO EPISODES(path,show,title,mtime,size,left_at,touched,present) VALUES(?1,?2,?3,1700000000,1,?4,1,1)",
                       -1, &q, NULL);
    sqlite3_bind_text(q, 1, at(rel), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(q, 2, show, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(q, 3, rel, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(q, 4, left_at);
    sqlite3_step(q);
    sqlite3_finalize(q);
}
static int rows(sqlite3 *db) {
    sqlite3_stmt *q = NULL;
    int n = -1;
    if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM EPISODES", -1, &q, NULL) == SQLITE_OK && sqlite3_step(q) == SQLITE_ROW)
        n = sqlite3_column_int(q, 0);
    sqlite3_finalize(q);
    return n;
}
/* Its place, -1 when it has no row; mtime too when asked. */
static int place(sqlite3 *db, const char *rel, long long *mtime) {
    sqlite3_stmt *q = NULL;
    int left = -1;
    if (sqlite3_prepare_v2(db, "SELECT left_at, mtime FROM EPISODES WHERE path = ?1", -1, &q, NULL) == SQLITE_OK) {
        sqlite3_bind_text(q, 1, at(rel), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(q) == SQLITE_ROW) {
            left = sqlite3_column_int(q, 0);
            if (mtime)
                *mtime = sqlite3_column_int64(q, 1);
        }
    }
    sqlite3_finalize(q);
    return left;
}

static void state_of(sqlite3 *db, const char *rel, int *left, int *played) {
    sqlite3_stmt *q = NULL;
    *left = *played = -1;
    if (sqlite3_prepare_v2(db, "SELECT left_at, played FROM EPISODES WHERE path = ?1", -1, &q, NULL) == SQLITE_OK) {
        sqlite3_bind_text(q, 1, at(rel), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(q) == SQLITE_ROW) {
            *left = sqlite3_column_int(q, 0);
            *played = sqlite3_column_int(q, 1);
        }
    }
    sqlite3_finalize(q);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <empty folder>\n", argv[0]);
        return 2;
    }
    snprintf(card, sizeof(card), "%s", argv[1]);
    static const char *const folders[] = {"Podcast", "Podcast/Field Notes", "Podcast/Field Notes Extra", "Podcast/Café Talk",
                                          "Podcast/Archive", "Music", "Music/Album", "Music/Albums"};
    for (size_t i = 0; i < sizeof(folders) / sizeof(folders[0]); i++)
        mkdir(at(folders[i]), 0755);
    put("Podcast/Field Notes/Rivers in Spring.mp3");
    put("Podcast/Field Notes/Salt Marsh.mp3");
    put("Podcast/Field Notes Extra/Bonus.mp3");
    put("Podcast/Café Talk/Épisode 1.mp3");
    put("Podcast/Café Talk/Épisode 2.mp3");
    put("Podcast/Loose one.mp3");
    put("Music/Album/01 One.flac");
    put("Music/Albums/01 Two.flac");

    char db_path[700];
    snprintf(db_path, sizeof(db_path), "%s/podcasts.db", card);
    sqlite3 *db = NULL;
    check("the index opens with its table", sqlite3_open(db_path, &db) == SQLITE_OK && podcast_index_schema(db));
    check("its table made once, then left", podcast_index_schema(db));
    row(db, "Podcast/Field Notes/Rivers in Spring.mp3", "Field Notes", 900);
    row(db, "Podcast/Field Notes/Salt Marsh.mp3", "Field Notes", 0);
    row(db, "Podcast/Field Notes Extra/Bonus.mp3", "Field Notes Extra", 120);
    row(db, "Podcast/Café Talk/Épisode 1.mp3", "Café Talk", 60);
    row(db, "Podcast/Café Talk/Épisode 2.mp3", "Café Talk", 0);
    row(db, "Podcast/Loose one.mp3", "", 30);
    check("six episodes in the index", rows(db) == 6);

    /* One episode, from its sheet: Files' delete, then the index. */
    const char *ep = at("Podcast/Field Notes/Rivers in Spring.mp3");
    check("the episode's file is in the Podcast folder", files_under(ep, at("Podcast")));
    check("deleted from the card by Files' own delete", files_delete(ep) && !there("Podcast/Field Notes/Rivers in Spring.mp3"));
    check("its row goes, its place with it", podcast_index_forget(db, ep) == 1 && place(db, "Podcast/Field Notes/Rivers in Spring.mp3", NULL) == -1);
    check("the others keep theirs", rows(db) == 5 && place(db, "Podcast/Field Notes Extra/Bonus.mp3", NULL) == 120 &&
                                    place(db, "Podcast/Loose one.mp3", NULL) == 30);
    check("forgotten again: nothing", podcast_index_forget(db, ep) == 0);
    check("a file put back under the name starts as new", (put("Podcast/Field Notes/Rivers in Spring.mp3"), 1) &&
                                                         place(db, "Podcast/Field Notes/Rivers in Spring.mp3", NULL) == -1);

    /* A show's folder, from Files: a folder whose name only starts the same is another show. */
    const char *show = at("Podcast/Field Notes");
    check("a show deleted, folder and all", files_delete(show) && !there("Podcast/Field Notes"));
    check("its episodes go from the index", podcast_index_forget(db, show) == 1);
    check("Field Notes Extra is not inside Field Notes", place(db, "Podcast/Field Notes Extra/Bonus.mp3", NULL) == 120 && rows(db) == 4);
    /* A name the index keeps in more bytes than letters: SQLite measures text in characters. */
    const char *cafe = at("Podcast/Café Talk");
    check("a show named with an accent goes whole", files_delete(cafe) && podcast_index_forget(db, cafe) == 2 && rows(db) == 2);

    /* Moved by Files within the folder: the place follows, and the next pass reads its show again. */
    char moved_to[1600];
    const char *bonus = at("Podcast/Field Notes Extra/Bonus.mp3");
    check("an episode moved to another show", files_move(bonus, at("Podcast/Archive"), moved_to, sizeof(moved_to)) == FILES_MOVED);
    long long mtime = -1;
    check("its row follows with its place", podcast_index_moved(db, bonus, moved_to) == 1 &&
                                            place(db, "Podcast/Archive/Bonus.mp3", &mtime) == 120 && mtime == 0 &&
                                            place(db, "Podcast/Field Notes Extra/Bonus.mp3", NULL) == -1);
    row(db, "Podcast/Field Notes Extra/Bonus.mp3", "Field Notes Extra", 5); /* the old path, there again */
    check("onto a path with a row, that row gives way", podcast_index_moved(db, at("Podcast/Field Notes Extra/Bonus.mp3"),
                                                                            at("Podcast/Archive/Bonus.mp3")) == 1 &&
                                                        rows(db) == 2 && place(db, "Podcast/Archive/Bonus.mp3", NULL) == 5);
    const char *archive = at("Podcast/Archive");
    check("a folder moved: everything in it follows", podcast_index_moved(db, archive, at("Podcast/Old")) == 1 &&
                                                       place(db, "Podcast/Old/Bonus.mp3", NULL) == 5);
    check("a move or a delete with nothing to say changes nothing",
          podcast_index_moved(db, at("Music/Album"), at("Music/Albums/Album")) == 0 && podcast_index_forget(db, at("Music")) == 0 &&
              podcast_index_forget(db, NULL) == -1 && podcast_index_forget(db, "") == -1 && podcast_index_moved(db, archive, NULL) == -1);

    /* The queue: what a delete takes from it, by place. */
    const char *queue[] = {at("Music/Album/01 One.flac"), at("Podcast/Loose one.mp3"), at("Music/Albums/01 Two.flac"),
                           at("Podcast/Old/Bonus.mp3"), at("Podcast/Loose one.mp3"), ""};
    int gone[6];
    int n = files_gone_from(queue, 6, at("Podcast/Loose one.mp3"), gone);
    check("an episode queued twice: both places", n == 2 && gone[0] == 1 && gone[1] == 4);
    n = files_gone_from(queue, 6, at("Podcast"), gone);
    check("the Podcast folder: every episode, no song", n == 3 && gone[0] == 1 && gone[1] == 3 && gone[2] == 4);
    n = files_gone_from(queue, 6, at("Music/Album"), gone);
    check("an album's folder: not the one beside it whose name starts the same", n == 1 && gone[0] == 0);
    check("nothing taken by nothing", files_gone_from(queue, 6, "", gone) == 0 && !files_under(NULL, "x") && !files_under("x", NULL));
    check("a path is under itself", files_under(card, card));

    sqlite3_close(db);

    /* Video episodes (D334): their names, the folders whose queue takes them, and an index made before them. */
    check("a video file's names, in any case", podcast_index_video_name("Ep 1.mp4") && podcast_index_video_name("Ep 2.M4V") &&
                                                  podcast_index_video_name("Ep.3.mov"));
    check("and not another's, nor macOS's sidecar, nor an ending alone",
          !podcast_index_video_name("Ep.m4a") && !podcast_index_video_name("Ep.mp3") && !podcast_index_video_name("Ep.mp4.part") &&
              !podcast_index_video_name("._Ep.mp4") && !podcast_index_video_name(".mp4") && !podcast_index_video_name("mp4") &&
              !podcast_index_video_name(NULL));
    const char *root = at("Podcast");
    check("a show's folder and the Podcast folder itself queue a video file",
          podcast_index_folder_video(root, at("Podcast/Field Notes"), "Ep.mp4") && podcast_index_folder_video(root, root, "Ep.mov"));
    check("but no other folder, not one whose name only starts the same, nor without a Podcast folder",
          !podcast_index_folder_video(root, at("Music/Album"), "Clip.mp4") && !podcast_index_folder_video(root, at("Podcasts"), "Ep.mp4") &&
              !podcast_index_folder_video(root, at("Podcast/Field Notes"), "Ep.m4a") && !podcast_index_folder_video("", root, "Ep.mp4") &&
              !podcast_index_folder_video(NULL, root, "Ep.mp4"));
    char old_path[700];
    snprintf(old_path, sizeof(old_path), "%s/podcasts-old.db", card);
    sqlite3 *old = NULL;
    sqlite3_open(old_path, &old);
    sqlite3_exec(old,
                 "CREATE TABLE EPISODES(path TEXT PRIMARY KEY, show TEXT, title TEXT, mtime INT, size INT, length INT DEFAULT 0,"
                 " left_at INT DEFAULT 0, played INT DEFAULT 0, touched INT DEFAULT 0, present INT DEFAULT 1)",
                 NULL, NULL, NULL);
    row(old, "Podcast/Loose one.mp3", "", 30);
    check("an index from before them gains the two, its rows and places kept",
          podcast_index_schema(old) && podcast_index_schema(old) && rows(old) == 1 && place(old, "Podcast/Loose one.mp3", NULL) == 30);
    sqlite3_stmt *q = NULL;
    int video = -1, art = -1;
    if (sqlite3_prepare_v2(old, "SELECT video, art FROM EPISODES", -1, &q, NULL) == SQLITE_OK && sqlite3_step(q) == SQLITE_ROW) {
        video = sqlite3_column_int(q, 0);
        art = sqlite3_column_int(q, 1);
    }
    sqlite3_finalize(q);
    check("its rows neither video files nor with covers of their own", video == 0 && art == 0);
    /* Told in order (D427): the number and the season of each, which an index from before them has yet to read. */
    check("an index from before the numbers has none yet, so its files are read again though none has changed",
          !podcast_index_known(old, at("Podcast/Loose one.mp3"), 1700000000, 1));
    sqlite3_exec(old, "UPDATE EPISODES SET track = 0", NULL, NULL, NULL);
    check("read, and with no number: known, and not read again", podcast_index_known(old, at("Podcast/Loose one.mp3"), 1700000000, 1) &&
                                                                     place(old, "Podcast/Loose one.mp3", NULL) == 30);
    check("but a file changed since, or one never seen, is", !podcast_index_known(old, at("Podcast/Loose one.mp3"), 1700000001, 1) &&
                                                                 !podcast_index_known(old, at("Podcast/Loose one.mp3"), 1700000000, 2) &&
                                                                 !podcast_index_known(old, at("Podcast/Another.mp3"), 1700000000, 1));
    sqlite3_close(old);
    static const PodcastNumber one = {0, 1, "Z.mp3"}, two = {1, 2, "Y.mp3"}, ten = {0, 10, "X.mp3"}, second = {2, 1, "A.mp3"},
                               two_b = {1, 2, "Y2.mp3"}, two_c = {1, 2, "Y10.mp3"}, none = {0, 0, "B.mp3"}, unread = {0, -1, "C.mp3"};
    check("by number, as numbers, whatever the files are called", podcast_index_number_order(&one, &two) < 0 &&
                                                                      podcast_index_number_order(&ten, &two) > 0);
    check("a season after the one before, and no season is the first", podcast_index_number_order(&second, &ten) > 0 &&
                                                                           podcast_index_number_order(&one, &second) < 0);
    check("two with one number by their names, the numbers in them as numbers", podcast_index_number_order(&two_b, &two_c) < 0 &&
                                                                                    podcast_index_number_order(&two, &two) == 0);
    const PodcastNumber all[] = {ten, one, two, second}, some[] = {ten, none, two}, before[] = {ten, unread};
    check("a show is told in order when every episode has a number", podcast_index_in_order(all, 4) && podcast_index_in_order(all, 1));
    check("and not with one that has none, or is not read yet, or no episodes",
          !podcast_index_in_order(some, 3) && !podcast_index_in_order(before, 2) && !podcast_index_in_order(all, 0));
    /* A place from a computer (D436). Every Oasis app saves a finished episode at 0, so one finished with a place past 0
     * is a computer from before rule 8's "heard again" telling where it was heard to: the place alone. Otherwise its
     * finished is taken as it comes, both ways, with its place. */
    sqlite3 *k = NULL;
    char k_path[700];
    snprintf(k_path, sizeof(k_path), "%s/podcasts-take.db", card);
    unlink(k_path);
    check("an index for the take-in", sqlite3_open(k_path, &k) == SQLITE_OK && podcast_index_schema(k));
    row(k, "Podcast/A.mp3", "S", 0);
    sqlite3_exec(k, "UPDATE EPISODES SET played = 1", NULL, NULL, NULL); /* heard here */
    row(k, "Podcast/B.mp3", "S", 600);                                   /* part way here */
    row(k, "Podcast/C.mp3", "S", 0);
    int left = -1, played = -1;
#define STATE(rel) (state_of(k, rel, &left, &played), 1)
    check("a new computer: heard again there, so new again here, at its place",
          podcast_index_take(k, at("Podcast/A.mp3"), 1200, 0) == 1 && STATE("Podcast/A.mp3") && left == 1200 && !played);
    check("an older computer, which keeps finished: its place alone, not marked played",
          podcast_index_take(k, at("Podcast/B.mp3"), 900, 1) == 1 && STATE("Podcast/B.mp3") && left == 900 && !played);
    check("finished there at 0: played here, its place cleared",
          podcast_index_take(k, at("Podcast/C.mp3"), 0, 1) == 1 && STATE("Podcast/C.mp3") && left == 0 && played == 1);
    check("finished false with no place: new again, its place as it was",
          podcast_index_take(k, at("Podcast/C.mp3"), -1, 0) == 1 && STATE("Podcast/C.mp3") && left == 0 && !played);
    check("a place alone, finished not said: the place, played as it was",
          podcast_index_take(k, at("Podcast/A.mp3"), 300, -1) == 1 && STATE("Podcast/A.mp3") && left == 300 && !played);
    check("nothing said, or no such episode: nothing changes",
          podcast_index_take(k, at("Podcast/A.mp3"), -1, -1) == 0 && podcast_index_take(k, at("Podcast/none.mp3"), 10, 0) == 0 &&
              STATE("Podcast/A.mp3") && left == 300);
#undef STATE
    sqlite3_close(k);
    printf(failures ? "podcast index: %d failed\n" : "podcast index: all good\n", failures);
    return failures ? 1 : 0;
}
