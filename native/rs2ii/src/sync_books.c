/* The books' part of the snapshot: see sync_books.h. Sonix's index holds its lock while it calls back, and the lock is
 * not one a thread may take twice: a callback that asks the index anything waits for ever, and the player with it until
 * the guardian ends Oasis. So the paths are gathered first, and the index asked of each once it is free. */
#include "sync_books.h"

#include <stdlib.h>
#include <string.h>

#include "src/system/library/audiobookdb.h"

typedef struct {
    char **at;
    int n, cap;
} Paths;
static bool keep(const char *path, Paths *l) {
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 64;
        char **at = realloc(l->at, (size_t)cap * sizeof(*at));
        if (!at)
            return false;
        l->at = at;
        l->cap = cap;
    }
    return (l->at[l->n] = strdup(path)) && ++l->n;
}
static bool keep_book(const char *name, const char *path, void *user) {
    (void)name;
    return !path[0] || keep(path, user); /* empty: a row gone while the window was read */
}
static bool keep_part(const char *path, const char *title, void *user) {
    (void)title;
    return keep(path, user);
}
static void drop(Paths *l) {
    for (int i = 0; i < l->n; i++)
        free(l->at[i]);
    free(l->at);
}

void sync_books_each(sync_books_cb said, void *user) {
    audiobookdb_index_t *ix = audiobookdb_index_open(AUDIOBOOK_LIST_ALL, NULL, AUDIOBOOK_ORDER_NAME, false);
    if (!ix)
        return;
    Paths books = {0};
    audiobookdb_index_window(ix, 0, audiobookdb_index_count(ix), keep_book, &books);
    audiobookdb_index_close(ix);
    for (int i = 0; i < books.n; i++) {
        const char *book = books.at[i];
        char file[600] = "";
        double seconds = 0;
        bool finished = audiobookdb_is_finished(book), folder = audiobookdb_is_folder_book(book);
        if (audiobookdb_get_position(book, file, sizeof(file), &seconds) && file[0])
            said(file, seconds, finished && !folder, user);
        if (finished && folder) {
            Paths parts = {0};
            audiobookdb_parts_for_each(book, keep_part, &parts);
            for (int p = 0; p < parts.n; p++)
                said(parts.at[p], -1, true, user);
            drop(&parts);
        }
    }
    drop(&books);
}
