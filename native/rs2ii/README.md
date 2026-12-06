# Oasis Core — RS2 II native UI test 08

**This page is the record of the native UI trials of 2026-10-28, kept as it was.** This folder is now Oasis Core itself, for every player, built on Sonix's backend: it has been the only interface on the RS2 II since 2026-11-05. Start at the repository's [README](../../README.md); how it is built today is in [Build and test](../../docs/BUILD-AND-TEST.md).

A separate, native LVGL implementation of the approved Sleeve direction. This native workspace is now archived in the separate private Oasis Core repository and does not alter the Sonix repository. The chronological notes below preserve the original local test history; see ../../docs/BUILD-AND-TEST.md for the portable repository commands. It is a **temporary UI test**, not a firmware update or complete replacement music player.

Test 08 adds direct manipulation and animated settling to the shade while preserving its shape and icon layout. Test 07 organized the shade around icons and compact groups. Test 06 added the top-down shade. Test 05 added a finger-following page slide and quieter navigation controls. Test 04 added live Back-swipe feedback, a shorter swipe distance and optional Music category counts. Test 03 introduced Music tiles, animated menus and left-edge Back gestures. The user confirmed that test 02 felt much faster and better to use. Layout acceptance remains provisional.

## Shade motion in test 08

- The shade follows vertical movement after an 8-pixel direction threshold. Opening starts in the header; closing can start on the panel outside the brightness slider. A 48-pixel release distance selects opening/closing; reversing toward the starting position cancels. Release eases to the chosen endpoint over 80–217 ms. Tap-to-open and Close use the same settling behavior.
- A clipping container keeps the status strip fixed and visible throughout the motion. The icon layout, panel shape, preview-only brightness/gain and page-slide Back remain intact. Reduced motion retains immediate open/close behavior.
- Gain selection updates the existing buttons and icons in place. It no longer destroys/recreates the shade. Animation updates are scheduled at 16 ms with same-iteration redraws; this is a scheduling target, not a measured display frame rate.
- An on-device comparison favored live panel drawing over cached panel/background images: 9.39 ms versus 13.47 ms mean CPU redraw in the experiment (`evidence/check-20261028T175255.251358Z.json`). The final implementation uses live rendering and adds no shade screenshot cache. The experimental binary/source is retained under `benchmarks/shade-cache-experiment/` for comparison.

Final offscreen evidence: `evidence/check-20261028T175558.511584Z.json`. Eight shade-frame samples averaged 7.51 ms (maximum 11.14 ms); these are CPU redraw measurements, not touch-to-display latency. Peak UI-process RSS was 6,820 KiB. Tests cover finger tracking, cancellation in both directions, settling, slider isolation, unchanged root/sheet during gain changes, icon taps, Reduced motion and existing navigation. Sonix remained running and temporary files were removed. Preview: `evidence/shade-motion-08.png`. The user-authorized test 08 physical trial completed successfully: framebuffer and input restored, the same Sonix process resumed, and temporary files removed. The UI recorded 13 paired press/release events and peaked at 7,744 KiB RSS. Evidence: `evidence/interactive-20261028T175751.355298Z.json`. User feedback on the new shade motion is pending.

## Icon shade in test 07

The shade is organized into three groups: sun-icon brightness slider with percentage, gain choices with level icons and short labels, and a two-by-two shortcut grid. The grid contains Now Playing, Up next, Day/Night and Settings. Icons share the existing stroke style; short captions clarify the destination. The appearance icon/caption names the mode it will switch to.

Duplicate Home and Return to player entries and the Darwin explanatory paragraph have been removed. Exit remains visible in the fixed trial status strip. The shade height is reduced from 680 to 548 pixels, with thin dividers and consistent spacing. The top-strip text chevron is now a matching icon. The compact preview notice still identifies brightness/gain as session-only examples, not hardware controls.

Final offscreen evidence: `evidence/check-20261028T173913.103014Z.json`. Header pull, upward dismissal, slider isolation, icon hit areas, appearance changes, queue navigation and existing page-slide behavior passed. An earlier synthetic icon-tap test ran before layout; it now waits for layout and uses the actual icon bounds. The final check confirmed Sonix identity and cleanup. UI-process peak RSS was 6,808 KiB. Preview: `evidence/icon-shade-07.png`. The user-authorized test 07 physical trial completed successfully: 29 paired press/release events, framebuffer restoration and input release, the same Sonix process resumed, and temporary files removed. UI-process peak RSS was 8,276 KiB. Evidence: `evidence/interactive-20261028T174138.563104Z.json`. The user found the icon shade better and clearer and liked its shape, but requested smoother interaction.

## Quick-controls shade in test 06

The old shade was a navigation-only bottom sheet reached through a narrow top-strip gesture. It is now a top-anchored panel with a 180 ms downward entrance. Pull down at least 48 pixels from anywhere in the top 112 pixels (status/header), or tap the visible down handle/status strip. Swipe up, tap Close or tap outside to dismiss. Reduced motion opens it immediately. Vertical library scrolling below the header does not open it; brightness-slider drags are excluded from dismissal gestures.

The shade contains a brightness slider, Low/Medium/High gain choices, Now Playing, Up next, Home, Settings, an appearance switch and Return to player. Queue access is independent of player placement. **Brightness and gain are explicitly labelled preview-only:** they update this demo's session state and do not read or change the physical backlight, amplifier gain or Sonix settings. The displayed values are sample values, not hardware readback. Operational controls require backend integration, native readback and route-dependent gain availability checks. Actual Darwin/output settings remain in Sonix; no wireless controls are shown on the RS2 II.

The native model includes separate preview brightness/gain fields. The original repository remains unchanged and no device settings or audio paths are written by this build. The previously accepted page-slide Back behavior is retained.

Final test 06 offscreen evidence: `evidence/check-20261028T172912.749665Z.json`. Header pull, handle tap, upward dismissal, brightness gesture isolation, Reduced motion and queue access passed. Sonix remained running and temporary files were removed. UI-process peak RSS was 6,784 KiB. Preview: `evidence/quick-controls-06.png`. The user-authorized test 06 physical trial completed successfully: 28 paired press/release events, framebuffer restoration and input release, the same Sonix process resumed, and temporary files removed. UI-process peak RSS was 7,724 KiB. Evidence: `evidence/interactive-20261028T173344.890682Z.json`. The user reported that the shade was reliable and generally smooth, and requested clearer organization with less text and more icons.

## Page transitions and visual cleanup in test 05

- A left-edge Back swipe moves the current page with the finger, revealing the actual previous route at its saved scroll position. Release beyond 48 pixels finishes with a short ease-out; retracting or drifting vertically cancels and returns the page. The finishing duration depends on remaining distance, from 90 to 210 ms.
- The status strip stays fixed. The mini-player also stays fixed when shared by both routes; transitions into or out of Now Playing include that bottom area. Back buttons remain available. Reduced motion retains the stationary chevron and immediate Back; modal dismissal retains the existing compact feedback.
- Only the preceding page and the current gesture frame are cached, at most 1,536,000 bytes of RGB565 pixels plus small buffer metadata. The previous page is prepared during idle time, with a lazy fallback for immediate gestures. Navigation depth does not grow the image cache. Snapshot allocation failure falls back to the existing indicator. Temporary gesture images are released after cancellation or completion.
- Header Back, Edit and overflow controls have transparent resting backgrounds and retain pressed feedback. Music uses a smaller segmented Tiles/List selector with muted inactive text. Count visibility, category ordering and both player-placement choices remain available.

Test 04 feedback was positive about the direction; the user requested a more fluid page animation and a less busy appearance. The test 05 physical trial completed on retry; the user reported that the page motion was much better and liked it.

Final test 05 offscreen check: `evidence/check-20261028T171851.066724Z.json`. Gesture commit/cancel, history restoration, Reduced motion and input suppression during settling passed. The eight sampled page-slide redraws averaged 20.74 ms (maximum 29.23 ms); these are CPU-side render measurements, not measured display frame rate or touch latency. UI-process peak RSS was 7,004 KiB. Sonix remained running and temporary files were removed. Preview: `evidence/page-slide-05.png`.

The initial live attempt stopped during touch setup before any display backup or painting; Sonix resumed and temporary files were removed. The exact touch-setup failure was not diagnosed. The authorized retry succeeded: framebuffer restoration, input release, original Sonix identity and cleanup all confirmed. Evidence: `evidence/interactive-20261028T172047.127943Z.json`. UI-process peak RSS was 8,584 KiB. The loop submitted 256 frames; this total includes idle time and is not an animation frame-rate measurement.

## Swipe feedback and optional counts in test 04

- Back shows a small edge chevron after 8 pixels of horizontal movement. It follows the finger over a short distance and highlights when the gesture is ready. The previous 72-pixel activation distance is now 48 pixels; release commits immediately without an exit animation. Returning toward the edge cancels. The leftmost 40-pixel start zone and Back button remain.
- Vertical drift cancels the gesture. Cover Flow retains its own swipes outside the edge zone; sliders remain excluded. The feedback updates without rebuilding the page. Reduced motion keeps the chevron stationary while retaining its ready-state color.
- Music's pencil menu now has **Show category counts** beside **Tile layout**. It defaults on and controls counts in both Tiles and List, including Favorites and Up next. Changing view does not reset the choice. As with other test preferences, it lasts for the current trial only.

The user described test 03 Back as slightly delayed and requested visual feedback. These changes shorten the required movement and provide feedback before release; perceived responsiveness still needs a new physical comparison. Automated checks cover feedback while held, retraction, shorter release distance, vertical cancellation, Reduced motion and count visibility in both layouts.

Final test 04 offscreen evidence: `evidence/check-20261028T170738.269999Z.json`. All checks passed; temporary files were removed and the same foreground Sonix process remained running. UI-process peak RSS: 5,456 KiB. Native captures: `evidence/swipe-counts-04.png`.

The user-authorized test 04 physical trial completed: 34 paired press/release events, framebuffer and input restored, the same Sonix process resumed, and temporary files removed. UI-process peak RSS was 7,236 KiB. Report: `evidence/interactive-20261028T170850.571178Z.json`. User feedback on the revised gesture is pending.

## Navigation and layout changes in test 03

- Music defaults to a two-column grid with icons, labels and counts. All six default categories fit on one screen. Tiles/List can be switched on the Music screen or through its editor; category ordering and visibility remain customizable.
- Swipe right from the leftmost 40 pixels to go Back. The gesture requires at least 72 pixels of horizontal movement with little vertical drift. The Back button remains available. Back dismisses an open menu first and restores the previous page's scroll position.
- Cover Flow keeps its horizontal swipe in the main content area. Sliders retain seeking, vertical drags retain scrolling, and releasing after a drag does not activate an underlying item.
- Menus enter with a short 140 ms upward motion. Dismissal is immediate. Settings offers Reduced motion to disable the entrance animation.

The RS2 II offscreen check passed for this exact build: `evidence/check-20261028T155744.953768Z.json`. Synthetic touch checks cover edge Back, history scroll restoration, modal dismissal, Cover Flow priority, drag/tap separation and button Back, alongside existing hold/scroll tests. Native captures are compared in `evidence/music-layouts-03.png`. Mean Home redraw was 10.81 ms and menu creation/redraw 35.18 ms; these are CPU-side measurements, not touch latency. UI-process peak RSS was 5,524 KiB. The foreground Sonix process remained running and temporary files were removed. The subsequent user-authorized physical trial completed successfully: 34 paired press/release events, framebuffer restoration, input release, the same Sonix process resumed, and temporary files removed. UI-process peak RSS was 7,024 KiB. Evidence: `evidence/interactive-20261028T170052.704309Z.json`. User feedback on gestures, animation and Music layouts is pending.

## Responsiveness changes in test 02

- Menus open and close as overlays without recreating the underlying screen or its touch target.
- Covers are prepared at the six actual drawing sizes; scrolling no longer transforms/resamples them every frame. A lazy cache has a maximum of 3,075,152 bytes of pixel data.
- Touch input wakes the main loop through `poll`, and event-triggered UI changes can draw in the same iteration. LVGL uses a live monotonic clock, so rendering time no longer leaves its input/animation clock temporarily behind.
- The countdown changes only once per second. Expiring a toast no longer rebuilds the page.
- The independent display guardian checks for submitted frames every 4 ms instead of 20 ms. Its process-identity, input-grab, restoration and 40-second deadline safeguards remain in place; all six guardian simulations passed again.

The same offscreen workloads were measured on the RS2 II, with 12 samples per workload:

| Workload | Test 01 baseline mean | Test 02 mean |
| --- | ---: | ---: |
| Home scroll redraw | 18.05 ms | 10.94 ms |
| Menu creation and redraw | 59.65 ms | 34.61 ms |
| Open Artists and redraw | 29.65 ms | 28.97 ms |

These are CPU-side build/render timings, not measured finger-to-display latency or a guarantee of perceived smoothness. Baseline evidence: `evidence/check-20261028T152336.570929Z.json`; test 02: `evidence/check-20261028T152918.551037Z.json`. The intentional hold threshold remains 550 ms. Synthetic LVGL touch tests verify that holding/releasing preserves the page and that scrolling cancels a hold. Test 02's offscreen process peaked at 5,504 KiB RSS. The live run reports loop work time and submitted-frame counts for further diagnosis.

The user-authorized test 02 physical trial subsequently completed successfully: 38 press/release pairs, 178 submitted frames across 8,810 loop iterations, mean loop work 280 microseconds and maximum loop work 68 ms. These loop figures include idle iterations and are not input-latency or active-scroll frame-rate measurements. UI-process peak RSS was 7,056 KiB. The framebuffer and touch grab were restored, the same Sonix process resumed, and temporary files were removed. Evidence: `evidence/interactive-20261028T154708.018943Z.json`. The user reported that it felt much faster and better to use.

## Try it on the RS2 II

Connect the player over authorized USB ADB, leave the screen awake, and pause playback. From this folder run:

```powershell
.\Start-Touch-Test.ps1
```

The launcher verifies the installed player and exact test-package hashes, stages the test on SD0, pauses the existing player without terminating it, and gives Oasis exclusive touch/display access. Tap **Exit** at the top to finish early. Otherwise the UI ends after 38 seconds and an independent guardian restores the screen/input and resumes the original process within its 40-second lease. All temporary SD files are removed.

This build recognizes stock HiBy 1.2 and the exact Sonix installation observed on this RS2 II on October 28, 2026. An unknown player binary or active PCM descriptor is rejected. Nothing is flashed, installed at boot, or written to the existing player’s settings/library. Physical side keys and the volume ring are not handled by this trial; use the touch interface.

## Included

- Native 480 × 800 RGB565 screens, original sample covers, Night and Day appearances.
- Home pinboard for albums, artists, playlists and tracks. Home editing stays behind the pencil; no Home Add pin or player Unpin control.
- Artist lists without inline pin buttons; pinning is available inside the artist and through its hold menu.
- List and Cover Flow album browsing, including artist-scoped albums and horizontal swiping. This first native Cover Flow uses scaled adjacent covers rather than perspective transforms.
- Detailed album pages by default; a compact option in Settings.
- Touch-and-hold context menus: pin/unpin, play next, queue, add to playlist, and favorites for tracks.
- A queue with selection, removal, and reordering that preserves the currently selected entry.
- Independently configurable Home player and bottom player bar. Up next remains in Now Playing and the shade with either/both players hidden.
- Independently ordered/hidden Home and Music shortcuts.
- Simulated playback controls, seeking, elapsed time, and queue advancement.

The library is the same original demonstration fixture used by the browser prototype: 8 albums, 3 artists, 42 tracks and 3 playlists. **This test does not read your music library or output audio.** Pin, playlist, queue and layout changes last only for the current trial. Real media scanning, durable settings, decoder/backend integration, hardware keys, suspend/resume and full OS packaging remain separate integration work.

## Device features are part of the product

Oasis Core must preserve each supported player's distinctive capabilities. The shared music interface is paired with an explicit device profile and a platform backend; equal screen dimensions do not imply equal hardware, audio paths, or services. The initial RS2 II test is not the complete feature inventory.

`profiles/rs2ii.json` records the initial capability contract. It is a design input for the next integration stage, not yet consumed by this trial executable. Keep physical support, backend implementation, validation, and current availability separate. Unknown support must remain unknown until verified. The existing port documentation predates the Sonix installation currently on the test device; validate against that installation as well as the port source before connecting controls.

| Feature | Placement and behavior |
| --- | --- |
| Darwin on RS2 II | A named **Darwin** page under Sound, with an optional shade shortcut. Preserve the model's stock filter catalogue, Darwin Ultra, NOS, Harmonic Controller, native gain choices, DSD gain and output-specific volume limits. Bind these to the RS2 II backend; never substitute generic DAC controls. Do not add controls copied from a different Darwin device without verifying them. |
| USB DAC input | An explicit mode with connection state, negotiated format/rate when available, applicable volume controls, and a clear exit back to local playback. Treat host connection, mode switching and library/storage ownership as runtime state. |
| USB audio output | A separate capability from USB DAC input and USB file transfer. Offer only routes and formats supported by that device's backend. |
| Wi-Fi | Connection settings and optional shade control only on supported devices. Keep disconnected state distinct from absent hardware. |
| Bluetooth | Model transmit and receive roles separately, with only verified codecs, route controls and connection states. Bluetooth does not imply Wi-Fi. |
| Streaming and network music | Show only implemented and validated services on a supported device. Wi-Fi alone does not imply service, authentication, codec or DRM support. Distinguish service availability from temporarily offline or signed-out state. |
| Other device differences | Native volume range, gain modes, headphone/line/digital output routes, hardware keys/knob, card slots, USB roles, charging and suspend behavior belong in the profile/backend. |

Home, Music and shade customization must list only features available in the current build on that model. Unsupported features stay out of the interface. Supported features that need a connection show a useful connection state instead of disappearing. Saved shortcuts for another device must not activate an unavailable backend; retain them for migration while omitting them from that device's active layout.

Darwin and USB DAC support are explicit RS2 II integration requirements. The current test provides neither operational Darwin controls nor USB mode switching. These require their own runtime checks and interaction tests before the controls become active. Wireless and streaming should be added through the same capability system when bringing up devices that support them; they are not RS2 II menu placeholders.

## Validation

`device.py check` executes the loader check, six guardian failure/timeout simulations, a read-only Sitronix touchscreen query, and native offscreen UI callback tests. It captures eighteen rendered screens while leaving the foreground player running. Tests cover artist-scoped Cover Flow, pins, queue identity, playlist additions, favorites, all four player placements, themes, Music layouts, menu animation and Reduced motion, Back gestures and 240 navigation transitions.

Reports and original PPM captures are in `evidence/`. `build/build.json` records the executable hash, ABI, runtime libraries, assets and source hashes. The native test passes with MIPS32r2 hard-float/FP32, legacy NaN, and glibc requirements no newer than 2.22. Audio implementations/imports are rejected at link inspection.

The source repository’s 1,342 tracked/untracked non-ignored files were hashed before work; the comparison after building found no changes. LVGL headers/config/archive and FreeType are independent copies under `vendor/`, with hashes in `provenance/dependencies.json`. The display guardian is copied from the existing RS2 II harness, with its executable allowlist extended to the identified Sonix player.

The first user-authorized physical touch trial completed on October 28, 2026. The device recorded 17 press events and 16 release events, restored the framebuffer, released its input grab, and resumed the same Sonix process with no reported restoration error. Temporary files were removed. Peak RSS for the UI process was 7,728 KiB; this excludes the guardian and existing player. The report is `evidence/interactive-20261028T151953.363378Z.json`. These logs establish touch activity and a successful return; user confirmation of appearance, gesture behavior and individual controls is still pending.

## Build and files

```powershell
& <path> build.py
& <path> device.py check
```

- `src/ui.c`: native screens, gestures, navigation and UI tests.
- `src/model.c`: queue, playlist and pin behavior, independent of LVGL.
- `src/main.c`: display buffer, evdev input and bounded trial loop.
- `src/display_lease.c`: independent display/input restoration guardian.
- `tests/model_test.c`: host-testable model invariants.
- `package/`: RS2 II executable, fonts and RGB565 artwork.
- `tools/assets.mjs`: exports the approved prototype’s original artwork and library fixtures.
- `tools/icons.mjs`: the icons (32 and 24 px) and the Darwin emblem tiles into `src/icons.inc`, with their `IC_` names.
- `reference/`: copied fixture/art source; no live browser dependency at runtime.

The build currently reads the existing Zig 0.15.2 executable from `../sonix-rs2ii/.work/python/ziglang/zig.exe`; all compiler caches and outputs go into this workspace. The launch script likewise uses the existing ADB executable. Neither tool changes the source repository. The source snapshot contains LVGL’s license and copyright notices. Fonts are copied from the existing local Sonix assets; this package is for local device testing.
