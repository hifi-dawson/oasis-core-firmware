# Design goals

These requirements summarize the user's decisions through October 28, 2026. Acceptance of an interaction prototype does not imply that the full OS or its hardware integration is complete. Both have been completed since: Oasis Core runs on Sonix's backend with its hardware real, and has been the only interface on the RS2 II since 2026-11-05. The direction since, with the pages as they are drawn, is in [UI direction](DESIGN.md), and what is built today in [Features](FEATURES.md).

## Product direction

Oasis Core should be clean, modern and centered on music. Album art, navigation and playback are the primary content. Keep secondary controls quiet, avoid duplicate actions, and use recognizable icons with short captions where necessary. Preserve optional workflows rather than forcing a single listening pattern.

Use the Sleeve direction. Support Night and Day appearances. The first native target is the RS2 II's 480 × 800 portrait display; the browser study also explores 320 × 480. Treat these as layout profiles, not a promise that every device is supported. Exclude M0 Pura, M0s and M0 Pro for now.

## Home and Music

- Home is a customizable pinboard for playlists, artists, albums and individual tracks. Playlists must be visible in the library navigation.
- A Home player card is optional. The bottom mini-player is independently optional. Support all four combinations; defaults are Home player off and bottom player on.
- Put Home management behind the pencil. Do not restore a separate Home Add pin button or an Unpin button on the player card. Adding/removing/reordering remains possible in the editor and item menus.
- Artists should not have inline Pin buttons in the browsing list. Pin actions belong on the artist's detail page and in its item menu.
- Home sections and Music categories can each be ordered and hidden independently.
- Music defaults to icon tiles and retains a List option. Category counts can be shown or hidden in either view without resetting the preference when switching layouts.

## Albums, playlists and queue

- Offer Sleeves, the iPod's row of covers, for the full album library (a Music section) and for albums belonging to one artist (Albums on artist pages in Settings, Albums and artists, Artists: List, Covers or Sleeves, for every artist, D447; a List / Sleeves choice on each page at first, then a switch, D192). Keep an alternative list view.
- Detailed album information is the default album page; retain a compact alternative in Settings. Sleeves draws them as the iPod did: side covers turned with real perspective, drawn a column at a time by flow.c (D190).
- Up next must remain reachable from Now Playing and the shade, even when both optional players are hidden.
- Queue additions, removals and reordering must preserve entry identity, including duplicate tracks. Artist/album/playlist actions should apply to the intended collection.
- Long-press artists, albums, tracks and playlists to offer relevant pinning, Play next, queue and playlist actions. Keep explicit button/menu alternatives. Scrolling cancels a pending hold, and releasing a completed hold must not also activate the underlying item.

## Gestures and motion

- Keep Back buttons alongside gestures. Edge Back must not conflict with Sleeves, seeking or vertical scrolling.
- Back follows the finger, reveals the previous route and its saved scroll position, and finishes or cancels smoothly. Shared status/player regions remain anchored where appropriate.
- The shade is a rounded, compact top panel. Opening and dismissal follow vertical movement and settle on release. A visible top handle provides a tap alternative.
- Organize the shade into brightness, gain and a four-tile shortcut grid: Now Playing, Up next, appearance and Settings. Use a sun icon for brightness and level icons for gain. Keep short labels where they clarify an action.
- Preserve the accepted shade shape and icon organization. Reduced motion keeps direct feedback and immediate navigation instead of requiring animated transitions.

## Device features

Preserve Darwin on the RS2 II, including model-specific filters and distinct NOS/Harmonic Controller/gain/output behaviors. Do not substitute a generic DAC page or copy controls from a different Darwin player without verification.

Model USB DAC input, USB audio output and file transfer separately. On devices that support them, account for Wi-Fi, Bluetooth transmit/receive roles, codecs and streaming/network services. Wi-Fi alone does not imply a functioning streaming service. Unsupported controls should be absent; supported features awaiting a connection need a useful connection state.

Home, Music and shade customization must reflect actual capabilities. Record physical support, backend implementation, validation and current availability separately. Native keys, volume controls, audio routing, charging, suspend and card slots also belong in device profiles.

## Working constraints

The original Sonix port must stay free of these UI changes until a working implementation is agreed. Use the RS2 II as the first test device. Keep a record of measured results and user feedback, and distinguish demonstration controls from working hardware controls.
