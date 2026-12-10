#ifndef OASIS_M3U_SYNC_H
#define OASIS_M3U_SYNC_H
/* Playlists kept in step with .m3u files in the card's Playlist folder, both ways (D154). A playlist
 * lives in the library's database; with this on, each one is also <folder>/<name>.m3u, written again
 * whenever it changes, and the folder is looked at for what a computer or another player did to it:
 * a file changed there is read in again, a new one becomes a playlist, and one gone takes its
 * playlist with it. A record beside the library says which file each playlist was last written to or
 * read from, and its size and time, so a file Oasis wrote itself is never taken for a change. Plain C,
 * the playlists reached through the functions given, so the PC tests it with playlists of its own. */
#include <stdbool.h>
#include <stddef.h>

#define M3U_NAME 201

typedef struct {
    const char *folder; /* where the files are: <card>/Playlist */
    const char *record; /* what was last written or read: <data>/playlist-files.txt */
    /* The playlists there are, by name. */
    int (*names)(char (*out)[M3U_NAME], int max, void *user);
    /* One written out as <folder>/<name>.m3u. */
    bool (*write)(const char *name, void *user);
    /* A file read in, replacing the playlist of its name; `name` says what it is called now. */
    bool (*import)(const char *path, char *name, size_t size, void *user);
    /* One deleted from the library. */
    bool (*remove)(const char *name, void *user);
    void *user;
    /* A folder only read from (D351): the stock player's playlist_data, where a computer's own sync may
     * keep writing. At each look a file new or changed there is read in, replacing the playlist of its
     * name, and that playlist's file in `folder` is written again; nothing there is ever written or
     * deleted, and a file gone from it leaves its playlist. Its own record says what was read, as the
     * other's does. NULL: none. */
    const char *source;
    const char *source_record;
} M3uSync;

typedef struct {
    int written, imported, removed;
} M3uLook;

/* Every playlist written out: Export, and the setting turned on, so changes made while it was off
 * are not lost to an older file. */
int m3u_write_all(const M3uSync *s);
/* One changed in Oasis. */
bool m3u_changed(const M3uSync *s, const char *name);
/* One renamed in Oasis: the old file goes. Then m3u_changed for the new name writes the new one. */
void m3u_renamed(const M3uSync *s, const char *from);
/* One deleted in Oasis: its file goes too. */
void m3u_deleted(const M3uSync *s, const char *name);
/* Every playlist deleted, and every file in the folder (Clear playlists too). */
int m3u_clear(const M3uSync *s);
/* The folder looked at, and what changed there brought in; then the source, if there is one (D351). */
M3uLook m3u_look(const M3uSync *s);
#endif
