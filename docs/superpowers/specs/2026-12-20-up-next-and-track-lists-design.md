# Up next and the track lists: five requests, in every product

**Amended on 2026-12-21 by D435 (section 8): Up next has no Edit, a grip in each row's ... place and its menu on a hold, and its numbers and lengths start off.**

**Amended on 2026-12-25 by D484 (section 6): Play next goes straight after the track playing, every time it is pressed.**

2026-12-20. Chosen by the user ("Take the set") from captures of every option at 480x800, 480x720, 360x640, 320x480 and 240x320, and mock-ups for the apps.

## Why

Beta testers asked for five things: a queue's places as numbers, dragging a row by a handle, swiping a row left to remove it (issue 22), long titles readable in full (a queue of one classical work showed the same cut title on every row), and track lengths in lists. The user wants them in every product, with the same names, defaults and meaning, and a setting where a small screen has no clean place.

## What every product has

| | Name and words | At first |
|---|---|---|
| 1 | Setting **Show numbers in Up next**. Under it: "Each track's place in the queue" | On |
| 2 | **Edit** and **Done** on touch screens; **Move earlier**, **Move later** in a row's menu | |
| 3 | **Remove from Up next** in a row's menu; the notice **Removed from Up next** with **Undo** | |
| 4 | Setting **Long names**: **Wrap**, **Scroll** (Android's and the iPhone's, 2026-12-16) | Wrap; Scroll on the V1 |
| 5 | Setting **Show track lengths**. Under it: "In track lists, on album pages and in Up next" | On |

### 1. Numbers
- The place in the **whole queue**, from 1, in the order it plays (with Shuffle on, the shuffled order). It agrees with Now Playing's "3 of 16". Where Up next starts at the track playing, that row says its own place, not 1.
- Players and phones: on the artist's line, before the artist: `3 · Arden`. With no artist, the number alone.
- Mac, Windows, Apple TV: a column of its own before the cover, muted, set right, its digits of one width.
- A move or a removal renumbers at once.

### 2. Moving
- Firmware, Android, iPhone: Edit gives each row an X and a handle; Done, Back or leaving the page ends it. A tap on a row plays nothing while editing. Pressing the handle lifts the row with no wait; the rows between step aside; the list scrolls near its ends; letting go moves it. The iPhone keeps iOS's own minus and handles.
- Firmware at 360 wide and below: the covers step out while editing. Lengths step out at every size while editing. At 240 "Edit" is a word beside Clear upcoming.
- Mac and Windows keep the handle and drag they have, and gain Move earlier and Move later.
- Apple TV: a hold on a row opens its menu with Play next, Move earlier, Move later and Remove from Up next.
- Where Up next starts at the track playing, that row stays first: it has no X or handle, and nothing moves above it.
- Wheel and key players: Edit is reached as the header's other buttons are. In Edit, pressing a row opens a short menu: **Move** (then turn to move it, press to drop it, Back puts it back) and Remove from Up next. On the V1 the skip keys stop at a row's X and handle; Play on the handle lifts it, the skip keys move it, Play drops it.
- A move keeps the entry itself, so two copies of one track stay two.

### 3. Removing
- Touch: a swipe left on a row. It is the row's only when the finger has gone 16 px sideways and more than twice as far sideways as up or down, so a scroll is never one. Past half the row's width, or a flick of at least a quarter, the row goes; short of that it slides back.
- It never starts at the left edge's Back strip, nor while the page is still sliding in. On Android it starts outside the system's back gesture at both edges.
- The track playing is not swiped.
- The notice offers Undo for 5 seconds. Undo puts the same entry back at its place; where the music has passed that place meanwhile, straight after the track playing, so that it is heard. A new queue, or Clear upcoming, takes the offer away. One removal is kept: the last.
- The X, the menu's Remove and the Delete key (Mac, Windows) give the same notice and Undo.
- Reduced motion: the row does not follow the finger; it goes as the finger lifts past the same point.
- The iPhone keeps iOS's own swipe, and gains the notice with Undo.
- Apple TV has no swipe: the menu removes, with the notice; Undo is the menu's first row while it is offered.

### 4. Long names
The rules are Android's `LongNames.kt`, as they are:
- **Wrap**: two lines. One still too long is cut in the middle: its start, "…", and about its last third from the start of a word.
- **Scroll**: one line, cut in the middle; only the selected row's name scrolls (the one the wheel, keys, remote or pointer is on; else the one playing), at 24 px (dp, pt) a second with a 1.5 s pause before each pass.
- Reduced motion, or the system's: nothing scrolls.
- Screen readers get the whole name.
- The firmware cuts at the line break: the start and "…" on the first line, the end on the second, as whole words there read better in about 200 px. A list's rows all grow together where two lines and the artist's line do not fit (Larger text, and the V1).
- The firmware's Scroll runs two passes, then rests at the start until the track changes or the page is opened again, so a still screen goes back to drawing nothing.
- The V1 starts on Scroll: Wrap gives it three rows to a screen.
- Where: Up next, all track lists, albums' pages, playlists, albums and artists in lists.

### 5. Lengths
- `m:ss`, and `h:mm:ss` from an hour. Nothing where it is not known.
- Players and phones: at the right of the artist's line; on an album's page, where most rows have no such line, at the right of the title.
- Mac, Windows, Apple TV: their column, as it is.
- In: All tracks, Favorites, playlists, an album's page, search's tracks, Up next. Most played keeps its count and History its day.
- Android's choice of 2026-11-08, "⋯ on track rows instead of lengths", is changed by this: both show. Where a row has no room for both, the length is on the artist's line.
- Firmware: Sonix's library has no lengths. Oasis reads each file's header once, at the lowest priority, the list on screen first, and keeps them in a file of its own with the file's size and date. It never runs while the card is shared or a scan runs.

### 6. Play next goes straight after the track playing
Changed on 2026-12-25, for every product. The user, after using the rule before it on Windows, where a track went "after the next track, not after the currently playing track": "Always straight after".
- What is added with Play next goes straight after the track playing, every time it is pressed. Pressed on A, then on B, B plays first.
- An album, or several rows, go in as one block, in their own order, before anything Play next added earlier.
- With Shuffle on, the same, in the order heard; and Add to queue goes last in the order heard.
- Nothing about earlier presses counts: not a row moved, taken out or put back, nor Clear upcoming, a new queue, or Shuffle turned on or off. Turning Shuffle on still deals the tracks to come anew, those Play next added among them.
- Play next on a row already in Up next follows the same rule.
- Products: the firmware, Android, Windows, Mac, iPhone and Apple TV. Windows had it first (the Windows app#351); the firmware's is D484.

**Before, from 2026-12-20 to 2026-12-25,** Play next kept the order it was pressed in (the user's "Order pressed", asked "Should Play next keep the order you press it in, everywhere?" in the parity audit's session; the firmware's D434). What was added went after the tracks already added that way that were still to come, and straight after the track playing only when there were none: A, then B, played A first. A new queue and Clear upcoming ended that order; a row moved by hand no longer counted.

### 7. Clear upcoming asks first
Added the same day. The user's answer in the parity audit's session, as it relayed it: "Always ask".
- The firmware's question, in every product: the title **Clear upcoming tracks?**, under it "The track playing now stays. Your library is not changed.", then **Remove n upcoming tracks** ("Remove 1 upcoming track") and **Keep them**.
- Wherever it can be pressed: the page, a drawer or panel, a menu, the menu bar and keys. A remote's command, where there is one, asks on the device it was pressed on.
- With nothing after the track playing there is no button and nothing to ask.
- It takes the offer of Undo away when it clears, not when it asks.
- Choosing a track that replaces the queue does not ask: not decided.

## Not in this
- The file format on Now Playing (issue 22's third point).
- Changes to Sonix. Syncing these settings between products: none of the like (track numbers, Long names) is synced.

## Accepted differences
Number and length in columns on computers and the TV (there is room); the iPhone's own edit controls; no drag or swipe with a remote; the V1 on Scroll; the firmware's cut at the line break and its two passes.

## 8. Amended on 2026-12-21 (D435)

The user tried D429 on the firmware and asked for two changes, in every product: "should be off by default for all platforms" and "Yes, handle on the right".

- **Off at first:** Show numbers in Up next and Show track lengths start off, for a new install and after a reset. A saved choice stays; nothing turns them off where they are on. Each product says in its own decisions how it keeps them, and so who keeps them on.
- **No Edit:** Edit, Done, the pencil and Edit's X go, in every product that had them.
- **Firmware, Android, iPhone:** every row of Up next has a handle at its right, in the place and width of the "..." it takes the place of, so it costs no room at 320 and 240 wide. Pressing it lifts the row with no wait; the rows between step aside; the list scrolls near its ends; letting go moves it. A tap on a row plays it. A hold on a row opens its menu: Move earlier, Move later, Remove from Up next (and Undo where section 3 put it). On the firmware and Android it is the track's whole menu with these at its top (the user, 2026-12-21: "Full menu first"); the iPhone's has Play next with them. A swipe to the left removes, with the notice and Undo. The row playing has no handle and stays first.
- **Keys and wheels:** every action through the row's menu. On Pocket the keys stop at each row and its handle: Play on the handle lifts the row, the skip keys move it, Play drops it; Play held on a row opens its menu.
- **Mac and Windows:** the drag on the row, the right-click menu with Remove from Up next, Move earlier and Move later, the Delete key, no swipe and no Edit.
- **Apple TV:** the hold menu, as before.

Sections 1 to 7 stand where this does not say otherwise: in section 2, Edit is replaced by this; in the table above, numbers and lengths are off at first.
