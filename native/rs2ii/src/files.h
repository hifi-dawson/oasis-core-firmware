/* The card as files (D82): what a folder holds, what kind of file a name is, and
 * a text file's words; and a file or folder deleted or moved (D229), the only two
 * things here that change the card. */
#ifndef OASIS_FILES_H
#define OASIS_FILES_H

#include <stdbool.h>
#include <stddef.h>

enum { FILE_OTHER, FILE_AUDIO, FILE_IMAGE, FILE_TEXT };
#define FILES_TEXT_MAX (128 * 1024) /* of a file's bytes: a page, not a book */

typedef struct {
    char *name;
    bool dir;
} FileEntry;

typedef struct {
    FileEntry *entries; /* folders first, then files, each by name */
    int count;
    int skipped; /* past what one list holds */
} FileList;

/* False, with the list empty, when the folder cannot be read. What a desktop leaves
 * behind is left out; a dot file is shown, as a file manager hiding files is not one. */
bool files_read(const char *folder, FileList *out);
void files_free(FileList *list);
int files_kind(const char *name);
long long files_size(const char *path); /* -1 when it cannot be read */
void files_size_words(long long bytes, char *out, size_t size);
/* The words as UTF-8, to free(), from UTF-8, UTF-16 with its mark or Windows-1252.
 * NULL when the file cannot be read; cut says when it ran past FILES_TEXT_MAX. */
char *files_text(const char *path, bool *cut);

/* Changes (D229). How many files there are at path, all the way down (a file is one), counting no further than
 * limit; -1 when it can't be read. */
int files_count(const char *path, int limit);
/* The songs at path as Files lists them (D497): one itself, or a folder's, its folders' first and all the way down.
 * Their paths in out, each to free(), no more than max; how many. */
int files_songs(const char *path, char **out, int max);
/* The folder has a folder in it. */
bool files_has_folders(const char *folder);
/* Gone for good: a file, or a folder with everything in it, what a desktop left there included. False when any of it
 * couldn't be; what could be is gone. */
bool files_delete(const char *path);
/* path into folder, under its own name: FILES_MOVED, or why not. moved_to: where it is now. */
enum { FILES_MOVED, FILES_ALREADY_THERE, FILES_INTO_ITSELF, FILES_NAME_TAKEN, FILES_NOT_MOVED,
       FILES_OTHER_CARD /* a move is a rename, which one card cannot do onto another (D411) */ };
int files_move(const char *path, const char *folder, char *moved_to, size_t size);
/* What follows a delete (D280). The path is from itself, or something inside it: compared as text, as the library keeps
 * paths, so "Album" never takes in "Albums". */
bool files_under(const char *path, const char *from);
/* Which of a list of paths (the queue's, say) a delete of from takes, put in gone by their places: how many. */
int files_gone_from(const char *const *paths, int count, const char *from, int *gone);

#endif
