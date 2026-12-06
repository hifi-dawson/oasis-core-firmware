/* Host test of the books in the snapshot a computer reads (sync_books.c, D220), on Sonix's own index of them
 * (audiobookdb.c) and the SQLite its checkout carries; tools/asan-check.sh builds it. Sonix's window holds the index's
 * lock while it calls back, so a callback that reads the index waits for ever: a hang fails here by the alarm.
 *   ./sync-books-test <empty folder> */
#define _GNU_SOURCE
#include "sync_books.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "src/system/db/sqlite3.h"
#include "src/system/library/audiobookdb.h"

static int failures;
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", name);
    fflush(stdout);
    if (!ok)
        failures++;
}
static void hung(int sig) {
    (void)sig;
    static const char said[] = "  FAIL the books are read without waiting for ever on the index's lock\n";
    if (write(STDOUT_FILENO, said, sizeof(said) - 1) < 0)
        _exit(2);
    _exit(1);
}

/* What audiobookdb.c asks of the rest of Sonix to open its index; a scan's parts are never reached here. */
int library_collate_listorder(void *user, int a, const void *x, int b, const void *y) {
    (void)user;
    int r = memcmp(x, y, (size_t)(a < b ? a : b));
    return r ? r : a - b;
}

/* Named by audiobookdb.c's scan, which is never run here: there for the link alone. */
bool file_identity_read(const char *path, void *out) { (void)path, (void)out; return true; }
bool file_identity_changed(const char *path, const void *was) { (void)path, (void)was; return false; }
static int never(const char *what) {
    printf("  FAIL the test reached Sonix's %s\n", what);
    failures++;
    return 0;
}
#define NEVER(name) int name(void); int name(void) { return never(#name); }
NEVER(has_extension) NEVER(id3chap_present) NEVER(metadata_read) NEVER(metadata_read_with_description) NEVER(mp4_chapter_count)
NEVER(mp4_close) NEVER(mp4_open) NEVER(playlist_is_junk_name) NEVER(thread_be_background) NEVER(vorbischap_present)

typedef struct {
    char file[8][200];
    double position[8];
    bool finished[8];
    int n;
} Said;
static void said(const char *file, double position, bool finished, void *user) {
    Said *s = user;
    if (s->n < 8) {
        snprintf(s->file[s->n], sizeof(s->file[0]), "%s", file);
        s->position[s->n] = position;
        s->finished[s->n] = finished;
    }
    s->n++;
    audiobookdb_is_finished(file); /* the index is free while it is told */
}
static int find(const Said *s, const char *file, double position, bool finished) {
    for (int i = 0; i < s->n && i < 8; i++)
        if (!strcmp(s->file[i], file) && s->position[i] == position && s->finished[i] == finished)
            return 1;
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2)
        return 2;
    char path[600];
    snprintf(path, sizeof(path), "%s/audiobooks.db", argv[1]);
    unlink(path);
    signal(SIGALRM, hung);
    alarm(20);

    check("an index", audiobookdb_open(path));
    Said none = {.n = 0};
    sync_books_each(said, &none);
    check("no books, nothing said", none.n == 0);

    sqlite3 *db = NULL;
    sqlite3_open(path, &db);
    check("the books made up",
          sqlite3_exec(db,
                       "INSERT INTO AUDIOBOOK_TABLE(path,name,folder,resume_file,resume_pos) VALUES"
                       "('/c/A.m4b','A',0,NULL,NULL),"                       /* never opened */
                       "('/c/B.m4b','B',0,'/c/B.m4b',812.5),"                /* left part way */
                       "('/c/C.m4b','C',0,'/c/C.m4b',0),"                    /* one file, finished */
                       "('/c/D','D',1,'/c/D/2.mp3',30),"                     /* a folder, left in its second part */
                       "('/c/E','E',1,'/c/E/1.mp3',0);"                      /* a folder, finished */
                       "INSERT INTO AUDIOBOOK_PARTS(path,book,idx,title) VALUES"
                       "('/c/D/1.mp3','/c/D',0,'1'),('/c/D/2.mp3','/c/D',1,'2'),"
                       "('/c/E/1.mp3','/c/E',0,'1'),('/c/E/2.mp3','/c/E',1,'2');"
                       "INSERT INTO AUDIOBOOK_FINISHED(path) VALUES('/c/C.m4b'),('/c/E');",
                       NULL, NULL, NULL) == SQLITE_OK);
    sqlite3_close(db);

    Said s = {.n = 0};
    sync_books_each(said, &s);
    check("said without waiting for ever", 1);
    check("six files said, and the unopened book not", s.n == 6);
    check("a book left part way", find(&s, "/c/B.m4b", 812.5, false));
    check("a book of one file, finished", find(&s, "/c/C.m4b", 0, true));
    check("a folder book's part, left part way", find(&s, "/c/D/2.mp3", 30, false));
    check("a finished folder book's place, not itself the end", find(&s, "/c/E/1.mp3", 0, false));
    check("and each of its parts finished", find(&s, "/c/E/1.mp3", -1, true) && find(&s, "/c/E/2.mp3", -1, true));

    /* More books than one window's worth, as a real card may have. */
    sqlite3_open(path, &db);
    sqlite3_exec(db,
                 "WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i<300)"
                 " INSERT INTO AUDIOBOOK_TABLE(path,name,folder,resume_file,resume_pos)"
                 " SELECT '/c/more/'||i||'.m4b','more '||i,0,'/c/more/'||i||'.m4b',i FROM n",
                 NULL, NULL, NULL);
    sqlite3_close(db);
    s.n = 0;
    sync_books_each(said, &s);
    check("three hundred more all said", s.n == 306);

    printf(failures ? "SYNC_BOOKS_TEST FAILED %d\n" : "SYNC_BOOKS_TEST_OK\n", failures);
    return failures != 0;
}
