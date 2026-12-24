/* Oasis (D468): appended to Sonix's albumart.c as it is compiled (Makefile.sonix), the checkout left as it is. Which picture
 * file albumart_load_candidate() takes from beside a song, by the same search, without reading it. */
#include "cover_oasis.h"

unsigned albumart_folder_reads;

/* A folder's pictures, and the one that is every song's but those with a picture named after them (D469). */
static bool folder_read(albumart_folder_t *f, const char *dirpath) {
	albumart_folder_done(f);
	albumart_folder_reads++;
	DIR *dir = opendir(dirpath);
	if (!dir) {
		return false;
	}
	bool whole = true;
	for (struct dirent *de; whole && (de = readdir(dir)) != NULL;) {
		if (de->d_name[0] == '.' || !is_image_name(de->d_name)) {
			continue;
		}
		char **images = realloc(f->images, (size_t)(f->count + 1) * sizeof(*images));
		whole = images && (images[f->count] = strdup(de->d_name));
		f->images = images ? images : f->images;
		f->count += whole;
	}
	closedir(dir);
	char shared[1300];
	whole = whole && (!f->count || !find_cover_file(dirpath, "", shared, sizeof(shared)) || (f->shared = strdup(shared)));
	if (!whole || !(f->path = strdup(dirpath))) {
		albumart_folder_done(f);
		return false;
	}
	return true;
}

void albumart_folder_done(albumart_folder_t *f) {
	for (int i = 0; i < f->count; i++) {
		free(f->images[i]);
	}
	free(f->images);
	free(f->shared);
	free(f->path);
	*f = (albumart_folder_t){0};
}

int albumart_beside(const char *song, albumart_folder_t *folder, char *out, size_t size) {
	char sheet_path[512];
	if (cue_split_path(song, sheet_path, sizeof(sheet_path)) > 0) {
		cue_sheet_t *cue = malloc(sizeof(*cue)); /* 35 KB: not on a worker's stack */
		int found = cue && cue_parse(sheet_path, cue) ? albumart_beside(cue->audio_path, folder, out, size) : -1;
		free(cue);
		return found;
	}
	char dir[1024], stem[256] = {0};
	const char *slash = strrchr(song, '/');
	if (!slash || slash == song || (size_t)(slash - song) >= sizeof(dir)) {
		return -1;
	}
	snprintf(dir, sizeof(dir), "%.*s", (int)(slash - song), song);
	const char *dot = strrchr(slash + 1, '.');
	size_t length = dot ? (size_t)(dot - slash - 1) : strlen(slash + 1);
	if (length < sizeof(stem)) {
		memcpy(stem, slash + 1, length);
	}
	if (access(song, R_OK)) { /* a song that is gone says nothing about its folder's picture */
		return -1;
	}
	if ((!folder->path || strcmp(folder->path, dir)) && !folder_read(folder, dir)) {
		return -1;
	}
	for (int i = 0; i < folder->count; i++) {
		if (image_named_after(folder->images[i], stem)) { /* nothing can beat it */
			snprintf(out, size, "%s/%s", dir, folder->images[i]);
			return 1;
		}
	}
	if (folder->shared) {
		snprintf(out, size, "%s", folder->shared);
	}
	return folder->shared != NULL;
}
