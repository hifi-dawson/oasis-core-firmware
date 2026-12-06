# Architecture and status

## Browser study

`prototype/` is dependency-free browser code with original demonstration art and fixtures. It explores profiles, pinning, queue/playlist behavior and browser-local persistence. It does not scan a card or decode audio. It predates the latest native Music, shade and motion refinements; use native test 08 for the latest accepted device interaction. Oasis on the players today is the Sonix-backed program below.

## The bounded UI trial (2026-10-28)

This is the build of `build.py` and `device.py` that ran the trials of 2026-10-28, kept as it was. Oasis as it runs on the players is the Sonix-backed program under "Sonix backend and dev sessions" below, where brightness, gain, Darwin and audio are real.

`src/model.c` owns demonstration library state, pins, playlists, queue identity and UI preferences. `src/ui.c` builds LVGL screens, handles item menus and gestures, and contains the offscreen interaction checks. `src/main.c` supplies RGB565 output, evdev input, the live clock and bounded test loop. `src/display_lease.c` owns the independent display/input restoration guardian.

The model currently has 8 albums, 3 artists, 42 tracks and 3 playlists. Native preferences and queue changes last for one trial. Play, seek and elapsed-time controls are simulated. Brightness and gain have dedicated **preview** fields, not hardware bindings.

The RS2 II target is MIPS32r2, hard-float FP32, legacy NaN and glibc requirements no newer than 2.22. The copied LVGL and FreeType archives and headers are verified against `provenance/dependencies.json`. `build/build.json` records the current package's executable, source and asset hashes. `provenance/ui-test08-build.json` preserves the original pre-repository build manifest.

The native test does not link audio implementations. The launcher checks the exact known foreground-player executable, device profile, free resources and package hashes. An interactive run temporarily pauses the known player rather than terminating it, grabs the touchscreen and saves the framebuffer. The UI can run for 38 seconds; an independent guardian has a 40-second lease and restores input/display and resumes the same process. Exit ends it early. Unknown binaries and active PCM descriptors are rejected. No boot installation or firmware update is performed.

## Motion

Page Back uses a bounded previous-route/current-frame cache to reveal the real preceding page and restore its scroll position. It keeps the shared mini-player and status strip fixed where applicable. The shade instead moves live widgets inside a clipping container; on-device measurements favored that approach. Both support cancellation and Reduced motion. Gain selection repaints existing controls rather than rebuilding the panel.

## Planned platform boundary

`profiles/rs2ii.json` is an integration contract, not a runtime feature-discovery implementation yet. A real platform backend must expose readback, validated operations, availability and errors separately from the UI model. Do not let demo values masquerade as device state.

Real brightness, audio routing, native gain, Darwin, USB modes, media scanning, persistent settings, hardware keys and suspend/resume remain integration work. **Since:** all of them are done, through Sonix's backend below ([Features](FEATURES.md)). What differs between players is a row in `src/device.c` and in Sonix's model table (D136); no code loads `profiles/rs2ii.json`. Similar screen sizes permit shared layouts, not shared hardware assumptions.

## Sonix backend and dev sessions

The session build (`native/rs2ii/Makefile.sonix`, run in WSL) compiles Oasis with Sonix's own RS2 II toolchain and flags and links Sonix's `src/system` and `src/gui/nowplaying/cover.c` from a pinned checkout as an archive. Only the backend objects Oasis reaches are linked. `src/sonix_glue.c` supplies the hooks the backend expects from a UI (`gui_post`, key/volume/popup notices, a few no-ops). The backend's threads never call LVGL: they post callbacks that the Oasis loop runs. The same source serves every player (D235): one build for the HiBy-system players, the RS2 II, R1, R3 Pro II and AP80 Pro Max, and one with the Codescape toolchain for the M1 Plus's X2000 (D200), both against Sonix `m1plus-oasis`.

The UI reads music through `src/lib.h`, a table of functions with two implementations, selected at run time:

- `lib_demo.c`: the fixture and simulated queue, used by `--offscreen-test` so the accepted UI checks keep running against the exact binary.
- `lib_sonix.c`: Sonix's SQLite index (windowed list handles, A-Z buckets), its queue and decoder thread (`device_state`, `playlist`), and its cover loader on a worker thread with a 3 MB reference-counted cache. Ids for albums, artists, tracks and playlists are interned as rows are read.

Long lists (albums, artists, tracks, queue, playlists) keep a pool of 12 rows that are moved and refilled as the page scrolls, with an A-Z strip when the index can count the buckets. Covers show a lettered tile until they are decoded.

`src/session.c` runs a session: it opens the four button devices by name, takes the lease (`rs2ii_display_lease_session`), starts the backend only once Sonix is paused, and maps the wheel (KEY_RIGHT/KEY_LEFT as volume, per Sonix's model flags), play, next, previous, Fn (Now Playing) and power (tap: screen off/on with keys still working; hold 3 s: end). On exit it stops the output, waits for the device to close and restores Sonix's volume before the guardian resumes Sonix.

That is a guest session, over a paused SonixOS. Since D70 and D72 Oasis also runs alone (`--standalone`), with no stock player to pause, and that is how it runs on every player now: from the image on the RS2 II and the R1, from `session.py alone` on the R3 Pro II, from the player's storage on the AP80 Pro Max, and from the card on the M1 Plus ([Players](PLAYERS.md)). Alone, a one-second hold of power opens the power menu (D76).

`--backend-check` opens the library beside the running player (no audio init, no volume, no screen) and renders the real pages offscreen with their covers.
