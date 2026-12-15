# USB DAC screen: design

2026-12-15. From issue 14 on `hifi-dawson/oasis-core-firmware`: testing an iPhone on the RS2 II's image 11, the user found that USB DAC mode has no screen of its own that shows what is playing.

## Intent

In the user's words: "there should be a screen that pops up that says USB DAC, with the current sample rate etc. Still should allow users to navigate the device, but a USB DAC screen with shortcuts to the DAC filters, gain, and for the RS2 II, the DARWIN page, would be helpful I think".

The screen is for a listener whose player is a sound card for a computer or a phone. They can see that it is a DAC and what the stream is. They can reach the settings that still matter (filter, gain, Darwin) in one tap, and still use the rest of the player.

## Goals

- The screen comes up when DAC mode is turned on, from the pull-down tile, the Home row or Settings.
- It says the player is a USB DAC, gives its state (turning on, waiting for the computer, playing, failed), and when playing gives the rate the computer chose and PCM or DSD.
- It has shortcuts to the filter and to gain, and on a player with a Darwin board, to Darwin.
- The user can leave it and use the player while DAC mode stays on. Every way to Now Playing leads back to it.

## Non-goals

- Bit depth and DoP. The backend does not know either: Sonix's driver hands over 32-bit words whatever the computer sends, and DoP arrives as PCM. DoP detection is a later, separate branch of `the Sonix fork`, at the user's word. Bit depth only if a player test shows that the logged `format` value follows the computer's setting.
- Controlling the computer's playback (pause, skip). The gadget has no such channel here.
- The separate Sonix port's UI.

## Anti-goals

- Describing anything not measured as working. The screen states only what the backend reports. The demo keeps saying it cannot be a USB DAC.
- A second screen saying the same as the first (the design goals' "avoid duplicate actions").
- Shortcuts shown by screen size. Each shortcut follows the player's own capabilities.

## Constraints

- RS2 II: Darwin's filter, gain, NOS and Harmonic controller stay on Darwin's page as they are. The screen only links to it and to its filter list.
- Profile-aware: the M1 Plus has no DAC mode (D226), so it never sees the screen. The filter and gain shortcuts appear where `lib->darwin()` or `lib->dac()` reports a board. The Darwin row appears only where `darwin_board()` is true.
- Gesture and button alternatives: Back and the edge swipe leave the screen as they leave any page. Every shortcut is a tap target.
- Reduced motion: the screen opens with the same page change as any navigation, with no extra animation.
- Pocket (240 wide) and the compact 320 layouts must fit.

## Approaches

- **A. Grow the existing USB DAC page (chosen).** `SET_DAC` becomes the screen. While DAC mode is on, a route to Now Playing goes there instead. The mini-player and the Home player card get a DAC version. One page and one set of words, and Now Playing's code is left alone. The D56 tests already drive this page.
- B. Draw it inside Now Playing. Its pull-down and Back reveal would carry over, but Now Playing assumes a track in about 50 places (Immersive, cover, seek, format chip). Settings › USB DAC would still need its own page.
- C. A new page beside the existing one. Easy to keep apart, but two pages with the same card and words.

The user picked A.

## Decided with the user

- While DAC mode is on, the screen takes Now Playing's place: the mini-player, the Home player card and the pull-down's Now Playing tile all lead to it (the user, 2026-12-15).
- The first version shows the rate and PCM or DSD. DoP comes after, on its own `the Sonix fork` branch (the user, 2026-12-15).
- Build approach A (the user, 2026-12-15).

## The screen (proposed, accepted with approach A)

- A state card: the wave mark, the state, and when playing the rate large, e.g. "96 kHz · PCM" or the DSD rate.
- Filter: a row with the current filter's name. It opens Darwin's filter list on the RS2 II and the converter page elsewhere.
- Gain: buttons on the screen, Low/Mid/High where the player has three steps, Low/High where it has two.
- Darwin: a row, only where there is a Darwin board.
- Start or Stop DAC mode at the foot, and the existing note under it.
- While DAC mode is off, the page is as today: the state and Start.
- Opening: turning DAC mode on from the pull-down tile or the Home row opens the screen. It does not open again by itself once the user has left it, even when the computer starts or changes rate.
- The mini-player and the Home player card, while DAC mode is on: "USB DAC" and the state or rate, with the wave mark and no transport buttons. A tap opens the screen.

## Left to the builder

- How the DSD rate reads ("DSD64", "2.8 MHz" or the raw rate). It depends on the number the driver reports for DSD, which is not known until a DSD stream is tried on a player. Until then the screen keeps today's wording.
- Exact positions and sizes at each layout. They follow the existing page grid (`432 - WD`, Pocket, compact).
- Whether the filter shortcut also works while DAC mode is off. Proposed: yes, as the page shows it in both states.
- Tests: the existing D56 test grown for the shortcuts per board, the redirect, the tile opening the screen, the mini-player's DAC version, and the screen pass and words checks in all 11 languages.
