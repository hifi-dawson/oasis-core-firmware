/* The books' part of the snapshot a computer reads (D220): where each book was left, and the finished ones (D67), from
 * Sonix's index of them. Apart from lib_sonix.c so a host test can run it on that index itself (tools/sync-books-test.c). */
#ifndef OASIS_SYNC_BOOKS_H
#define OASIS_SYNC_BOOKS_H

#include <stdbool.h>

/* One file of a book, by its whole path: where it was left in seconds (-1: nothing kept), and whether it was heard to
 * the end. Called with the index free, so it may read it. */
typedef void (*sync_books_cb)(const char *file, double position, bool finished, void *user);
/* Every book's files that have something to say. */
void sync_books_each(sync_books_cb said, void *user);

#endif
