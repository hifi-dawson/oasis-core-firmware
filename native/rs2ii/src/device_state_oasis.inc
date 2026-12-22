
/* Oasis (D128): appended to Sonix's device_state.c as it is compiled (Makefile.sonix), the checkout left as it is.
 * A skip while paused: the track beside this one comes up paused at its beginning, with no sound at all, and
 * counts as started when play is pressed, as one put back at boot does. False where the next step is to another
 * album or folder, which only the usual way can do. */
#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
bool device_state_shuffle_back_ready(void);
#endif
bool device_state_step_paused(int direction) {
	char path[512];
	playlist_resync_to_current();
	bool edge = direction > 0 ? playlist_at_end() : playlist_current_index() <= 0;
	if (edge && (device_state_album_chaining() || device_state_folder_chaining())) {
		return false;
	}
#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
	/* D407: Shuffle albums takes this step to another album or folder, as only the usual way can. */
	const char *album = playlist_album();
#ifdef DEVICE_STATE_HAS_ALBUMS_IN_ORDER
	/* D450: Next album in order as well. */
	if (edge && (direction > 0 ? device_state_albums_in_order() && ((album && album[0]) || !playlist_is_custom())
							   : device_state_in_order_back_ready())) {
		return false;
	}
#endif
	if (edge && (direction > 0 ? device_state_shuffle_albums() && ((album && album[0]) || !playlist_is_custom())
							   : device_state_shuffle_back_ready())) {
		return false;
	}
#endif
	if (!(direction > 0 ? playlist_next(path, sizeof(path)) : playlist_prev(path, sizeof(path)))) {
		return false;
	}
	scrub_cancel();
	history_leave_for(path, -1.0);
	radio_clear();
	snprintf(current_metadata_file, sizeof(current_metadata_file), "%s", path);
	metadata_read(current_metadata_file, &current_metadata);
	audiobook_track_changed(current_metadata_file);
	replaygain_load(&current_metadata);
	apply_track_speed();
	audio_play_paused(current_metadata_file, 0);
	note_started(true);
	audiobook_suppress_rewind_once();
	interrupted_file[0] = '\0';
	interrupted_pos = -1.0;
	queue_persist();
	return true;
}
/* D148: the file replaygain_load() is about to be given the tags of: every call above and in Sonix's own sets it
 * first, so Oasis's measured figures can be found for it by path. */
const char *device_state_oasis_metadata_file(void) {
	return current_metadata_file;
}
#ifdef DEVICE_STATE_HAS_SHUFFLE_ALBUMS
/* D407: whether Previous here goes back to another album or folder of Shuffle albums' run, as chain_beside(false)
 * would: on the first track of an album the run started, or of a Files folder after another of its folders. False
 * leaves Previous as it always is. */
bool device_state_shuffle_back_ready(void) {
	if (!device_state_shuffle_albums()) {
		return false;
	}
	playlist_resync_to_current();
	if (playlist_current_index() > 0) {
		return false;
	}
	const char *album = playlist_album();
	if (album && album[0]) {
		return random_albums.on && random_albums.depth > 0 &&
			   library_album_same(random_albums.history[random_albums.depth - 1], album);
	}
	if (playlist_is_custom() || !current_metadata_file[0]) {
		return false;
	}
	char folder[512];
	snprintf(folder, sizeof(folder), "%s", current_metadata_file);
	char *slash = strrchr(folder, '/');
	if (!slash) {
		return false;
	}
	*slash = '\0';
	return folders.depth >= 2 && strcmp(folders.history[folders.depth - 1], folder) == 0;
}
#endif
