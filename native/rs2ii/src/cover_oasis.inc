
/* Oasis (D468): appended to Sonix's cover.c as it is compiled (Makefile.sonix), the checkout left as it is. A thumbnail's
 * key holds its song's path, time and size, and not those of a cover.jpg beside the song, so one put there or replaced
 * later was never seen: the picture each was made with is noted here, in the same file, and one that has changed is made
 * anew under the same key. */
#include <fcntl.h>
#include "cover_oasis.h"
#include "src/system/library/cue.h"

int cover_thumb_has(const char *song, int size) {
	char key[32];
	if (!thumb_key(key, sizeof(key), song, size, false)) {
		return -1;
	}
	int has = -1;
	pthread_mutex_lock(&thumb_db_lock);
	sqlite3_stmt *stmt = NULL;
	/* length() of a blob is in the row's header: the picture itself is not read. */
	if (thumb_db && sqlite3_prepare_v2(thumb_db,
									   "SELECT CASE WHEN w = 0 AND h = ?2 THEN 0 WHEN w > 0 AND length(pixels) = w * h * 2 THEN 1"
									   " ELSE -1 END FROM thumbs WHERE key = ?1",
									   -1, &stmt, NULL) == SQLITE_OK) {
		sqlite3_bind_text(stmt, 1, key, -1, SQLITE_STATIC);
		sqlite3_bind_int(stmt, 2, THUMB_NONE_EPOCH);
		if (sqlite3_step(stmt) == SQLITE_ROW) {
			has = sqlite3_column_int(stmt, 0);
		}
		sqlite3_finalize(stmt);
	}
	pthread_mutex_unlock(&thumb_db_lock);
	return has;
}

uint64_t cover_thumb_song(const char *song) {
	char key[32], sheet[512];
	if (!thumb_key(key, sizeof(key), song, THUMB_DISK_MAX_SIZE, false)) {
		return 0;
	}
	uint64_t version = strtoull(key, NULL, 16) ^ THUMB_NONE_EPOCH;
	if (cue_split_path(song, sheet, sizeof(sheet)) > 0) { /* no file has that name, so its key has no time and size in it */
		cue_sheet_t *cue = malloc(sizeof(*cue)); /* 35 KB: not on a worker's stack */
		struct stat st;
		if (cue && cue_parse(sheet, cue) && stat(cue->audio_path, &st) == 0) {
			version = (version ^ (uint64_t)st.st_mtime) * 1099511628211ULL;
			version = (version ^ (uint64_t)st.st_size) * 1099511628211ULL;
		}
		free(cue);
	}
	return version;
}

/* Whether the song's file (a cue sheet's track: the sheet) can still be read, from the card and not from memory. */
static bool song_reads(const char *song) {
	char sheet[512], byte;
	int fd = open(cue_split_path(song, sheet, sizeof(sheet)) > 0 ? sheet : song, O_RDONLY | O_CLOEXEC);
	if (fd < 0) {
		return false;
	}
	posix_fadvise(fd, 0, 4096, POSIX_FADV_DONTNEED);
	bool reads = read(fd, &byte, 1) == 1;
	close(fd);
	return reads;
}

int cover_thumb_again(const char *song, int size, cover_image_t *out) {
	memset(out, 0, sizeof(*out));
	cover_build_t built = thumb_load_uncached(song, false, size, out);
	return built == COVER_BUILD_OK ? 1 : built == COVER_BUILD_NONE && song_reads(song) ? 0 : -1;
}

bool cover_thumb_put(const char *song, int size, const cover_image_t *image) {
	char key[32];
	if (!thumb_key(key, sizeof(key), song, size, false)) {
		return false;
	}
	thumb_db_store(key, image, image != NULL);
	if (!image) {
		return cover_thumb_has(song, size) == 0;
	}
	cover_image_t kept; /* read back: a write that fails says nothing, and leaves the picture that was there */
	if (!cover_thumb_cached(song, size, &kept)) {
		return false;
	}
	bool same = kept.dsc.header.w == image->dsc.header.w && kept.dsc.header.h == image->dsc.header.h &&
				kept.dsc.data_size == image->dsc.data_size && !memcmp(kept.dsc.data, image->dsc.data, kept.dsc.data_size);
	cover_free(&kept);
	return same;
}

void cover_thumb_forget(const char *song, int size) {
	char key[32];
	if (!thumb_key(key, sizeof(key), song, size, false)) {
		return;
	}
	pthread_mutex_lock(&thumb_db_lock);
	sqlite3_stmt *stmt = NULL;
	if (thumb_db && sqlite3_prepare_v2(thumb_db, "DELETE FROM thumbs WHERE key = ?1", -1, &stmt, NULL) == SQLITE_OK) {
		sqlite3_bind_text(stmt, 1, key, -1, SQLITE_STATIC);
		sqlite3_step(stmt);
		sqlite3_finalize(stmt);
	}
	pthread_mutex_unlock(&thumb_db_lock);
}

bool cover_noted(const char *song, cover_note_t *note) {
	memset(note, 0, sizeof(*note));
	bool noted = false;
	pthread_mutex_lock(&thumb_db_lock);
	sqlite3_stmt *stmt = NULL; /* no such table: nothing noted yet */
	if (thumb_db && sqlite3_prepare_v2(thumb_db, "SELECT song, picture, failed, look, again FROM oasis_pictures WHERE path = ?1",
									   -1, &stmt, NULL) == SQLITE_OK) {
		sqlite3_bind_int64(stmt, 1, (sqlite3_int64)fnv1a(song));
		if (sqlite3_step(stmt) == SQLITE_ROW) {
			noted = true;
			note->song = (uint64_t)sqlite3_column_int64(stmt, 0);
			note->picture = (uint64_t)sqlite3_column_int64(stmt, 1);
			note->failed = (uint64_t)sqlite3_column_int64(stmt, 2);
			note->look = (uint64_t)sqlite3_column_int64(stmt, 3);
			note->again = (unsigned)sqlite3_column_int(stmt, 4);
		}
		sqlite3_finalize(stmt);
	}
	pthread_mutex_unlock(&thumb_db_lock);
	return noted;
}

void cover_note(const char *song, const cover_note_t *note) {
	pthread_mutex_lock(&thumb_db_lock);
	sqlite3_stmt *stmt = NULL;
	if (thumb_db &&
		sqlite3_exec(thumb_db,
					 "CREATE TABLE IF NOT EXISTS oasis_pictures("
					 "path INTEGER PRIMARY KEY, song INTEGER NOT NULL, picture INTEGER NOT NULL, failed INTEGER NOT NULL,"
					 " look INTEGER NOT NULL, again INTEGER NOT NULL)",
					 NULL, NULL, NULL) == SQLITE_OK &&
		sqlite3_prepare_v2(thumb_db,
						   "INSERT OR REPLACE INTO oasis_pictures(path, song, picture, failed, look, again)"
						   " VALUES(?1, ?2, ?3, ?4, ?5, ?6)",
						   -1, &stmt, NULL) == SQLITE_OK) {
		sqlite3_bind_int64(stmt, 1, (sqlite3_int64)fnv1a(song));
		sqlite3_bind_int64(stmt, 2, (sqlite3_int64)note->song);
		sqlite3_bind_int64(stmt, 3, (sqlite3_int64)note->picture);
		sqlite3_bind_int64(stmt, 4, (sqlite3_int64)note->failed);
		sqlite3_bind_int64(stmt, 5, (sqlite3_int64)note->look);
		sqlite3_bind_int(stmt, 6, (int)note->again);
		sqlite3_step(stmt); /* a note that fails only costs the cover being made once more */
		sqlite3_finalize(stmt);
	}
	pthread_mutex_unlock(&thumb_db_lock);
}
