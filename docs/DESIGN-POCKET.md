# Pocket: Oasis Core on a 240x320 screen

Written November 17, 2026, on `feature/v1-port`, and **agreed by the user the same day (D257, D258), to be tried in practice**. The pages are drawn at their real size in [`design/v1-pocket.html`](../design/v1-pocket.html). The player it is for, and the plan to get Oasis onto it, are in [The V1 port](V1-PORT.md).

The TempoTec Variations V1's screen is 2" at 240x320: 76,800 pixels, a quarter of the RS2 II's 384,000, at about 200 to the inch. It is the smallest Oasis has been asked to fit. The user, the same day: the V1 "will need to have a specific UI direction". Pocket is that direction. It keeps [Sleeve's](DESIGN.md) language and changes how the pages are put together.

## Why not the compact size made smaller

Each port so far stepped the same pages down: 480 to 360 by moving what is measured from the right (D175), 360 to 320 with the compact size (D204) and the narrow-screen rules (D201, D231, D233). At 240x320 that stops working:

- **The frame eats the page.** The compact heading (88 px) and bottom bar (64 px) are 152 of 320 px, 47 % of the screen, before a single row.
- **Lists show two rows.** At 70 px a row, 168 px leaves room for two and a bit.
- **Now Playing has no art.** D201's rule gives the art what is left under 640 tall: 188 px at 480 tall, and nothing at 320.
- **Words are cut everywhere.** At 320 a list title has about 170 px (D231); at 240 it would have about 120, eleven or twelve letters.

So Pocket lays out the pages that carry the player (Home, lists, an album, Now Playing, the pull-down, search) for 240x320 directly, and lets every other page take Pocket's sizes and D184's fitting.

## The idea

**The V1's buttons do the playing; the glass does the browsing.** The V1 has power, previous, play and next on one side and volume up and down on the other. Pocket leaves the transport to them and uses the screen for what buttons cannot do: finding music and seeing it.

1. **One column, one thing.** Nothing sits beside anything else that could be a row of its own: no rows beside the cover wall, no cover beside Now Playing's words. Every list is the screen's width.
2. **The heading carries the status.** One 40 px line: Back, the page's title in 20 bold, and the time and battery at the right. No separate status line.
3. **The art is Now Playing.** The cover edge to edge, 240x240, and the words under it. The transport is the V1's own buttons, a tap on the art (play and pause) and a swipe across it (skip). The on-screen transport, Shuffle, Repeat, the heart, Up next and the track's menu are one swipe or tap away in a sheet, so no gesture or button is the only way to anything.
4. **Fewer sizes of type.** Caption 11, small 13, body 15, bold 17, title 20. Words that do not fit take D184's next size down once, then a second line, never a third size.
5. **40 px is the smallest target.** About 5 mm at 200 pixels to the inch. Rows are the full width, so a row at 40 to 48 px is easier than its height suggests.
6. **A small full keyboard.** Ten keys a row at 24x38, the key under the finger shown above it at twice its size (the user chose it over a grid of letters, D257).
7. **The skip keys can move a selection.** On a list, Previous and Next move a highlight and Play opens the row, so most of Oasis can be used without the glass (D258, a trial).

What does not change: the music supplies the color, one accent, type rather than boxes, the secondary things quiet, the user's choices kept (Home's rows and pins, Music Tiles/List, counts, the optional Home and bottom players), Up next reachable with both players hidden, Reduced motion, and a button beside every gesture ([Design goals](DESIGN-GOALS.md)).

## The pages

| Page | Pocket | Mockup |
| --- | --- | --- |
| Home | The player card at the top (228x72, tinted by the album, a 56 px cover and a 40 px play button), then Home's rows at 44 px in bold 17. The cover wall is Home's other view, the whole screen, its menu a swipe up: at 240 wide there is no room for rows beside it. | 1 |
| A list | Rows of 48 px with a 40 px cover, a title in 15 bold and one line under it in 13; no "…", a hold opens the menu (D233). Five rows a screen with the bottom bar. Rows without pictures 40 px (tracks) or 44 (Home's, Music's, settings). | 2 |
| Bottom bar | 40 px, inset 6 px, one line: a 30 px cover, the title, a 32 px play button and a 2 px line for the place. No Up next button (D201 below 360). | 2 |
| An album, a book, a show | The cover at 84 px beside its name (17 bold, two lines at most), its artist and its facts; Play and Shuffle side by side at 36 px; the tracks at 40 px with their number and length, the one playing in the accent. | 3 |
| Now Playing | The art 240x240 from the top edge; Close and Up next over it at 40 px on a shade. Under it the place as a 3 px line, the title in 17 bold with the heart beside it, the artist and album in 13, the times and the format pill ("FLAC 16/44.1", its short form, D204). | 4 |
| Now Playing's sheet | From a swipe up from the words or a tap on them, over the dimmed art: the title, the place with a 16 px handle and its times, the transport (previous and next 48, play 56), then Shuffle, Repeat, the heart, Up next and the track's menu at 44. | 5 |
| Volume | Its keys are on the V1's left side, so its bar stands at the left edge over the art, the art's height, as the RS2 II's stands beside its wheel (D132). The pill under the art shows the socket and gain while the bar is up. A drag on the bar sets the volume. | 6 |
| Quick controls | The whole screen: the time in 34 bold and the date (the time has no other large place), the battery, four tiles of 104x56, brightness, and Home. The tiles are the user's, as on every player; on the V1 Wi-Fi, Bluetooth, gain and Settings at first. | 7 |
| Search | A 32 px field, the results so far under it (two rows of 40 px), and the small full keyboard below, 160 px tall: four rows of keys 24x38 (q to p; a to l set in 12 px; shift, z to m, delete; 123, space, Done), the key under the finger drawn above it at 30x44. Done puts the keyboard away and the results take the page. | 8 |
| Settings | Grouped rows at 44 px and one line, the value at the right in 13. The line under a setting's name on larger screens opens from the row instead, in full (D184). | 9 |
| Sheets and menus | The screen's width, rows at 44 px, at most five before they scroll. | |
| Sleeves (was Cover Flow, renamed in every Oasis product on November 17, 2026) | The middle cover at 140 px and two at each side, its name under it in one line (D190's flow, its sizes only). | |
| The keyboard elsewhere | Search's keyboard for a Wi-Fi password and a playlist's name too, the field above it. | |
| The selection | A row selected by the skip keys: the accent at 14 % behind it, a 3 px bar of the accent at its left edge, its chevron in the accent. | 10 |

**Larger controls** stays a choice: on Pocket it makes the 40 px targets 48 and the bottom bar 48 px, not more.

## The buttons

The V1's six, read from its stock image ([V1 port](V1-PORT.md) section 1); which physical button sends which code is for the unit to say.

| Button | On every page |
| --- | --- |
| Play | Play and pause; held, as Oasis's remappable keys have it now |
| Previous, Next | The track before and after |
| Volume up, down | The volume, with its bar at the left edge |
| Power | The screen off and on; held, the power menu |

**The selection (D258, a trial).** As an iPod's wheel would, on a page that is a list:

- **Previous and Next** move a selection up and down the list, one row a press, repeating while held; the page scrolls to keep it in view. The first press puts it on the first row in view. From the first row, Previous selects the heading's Back.
- **Play** opens the selected row as a tap would (Back, if Back is selected); **Play held** opens the row's menu, as a hold on it.
- **A touch, or five seconds with no key,** puts the selection away; the skip keys are the track's again and Play is play and pause.
- **Never** on Now Playing or its sheet, with the screen dark, on the keyboard, or on a page with no list: there the skip keys are always the track's.
- **In Settings** (D463) the first press lights the first setting rather than the search or an "i" above it; Previous from there goes to its section's "i", then to what is above. **In an "i"'s sheet** the skip keys scroll its words and Play closes it. No line stands under a setting's name, but why it is off: the "i" says the rest.
- **A setting,** Settings, Buttons, "Skip keys move the selection": on at first on the V1, not offered on other players until tried.

The trade is known: while browsing, Next moves the selection rather than skipping the track; the bottom bar's play button and Now Playing still skip. Lists are Home's rows, Music's, every library list, an album's, a book's or a show's tracks, Up next, the settings pages and the sheets' rows. The same focus is what the Shanling Q2's wheel would need ([Players](PLAYERS.md)).

## How it lives in the code

One program for every player stays (D136). Pocket is a layout class chosen by the V1's row in `src/device.c`, as `compact` is for the M1 Plus (D204): a new `pocket` flag. The pages in the table above that Pocket draws differently (Home's list view, the list row, the bottom bar, an album's head, Now Playing and its sheet, the volume bar, the pull-down, search's letters) get a Pocket version beside the present one, chosen by the flag. The selection (D258) is one more piece: a focus over a list's rows that the keys move and that Play activates, kept beside the touch handling rather than in place of it. Every other page takes Pocket's sizes through the same constants the compact size changed (`HEAD_H`, row heights, type) and D184's fitting at 240.

Checks, as for every port: a page pass at 240x320 on the PC (`OASIS_V1_PASS=1`, as `OASIS_AP80_PASS` at 360) that reports anything past the right edge and every label cut, and every other player's captures the same byte for byte.

## Built so far (November 17, 2026, PC only)

On `feature/v1-port`, with the demo library; nothing of it has run on a V1. The V1's pages are drawn only when `OASIS_V1_PAGES=1` is set, so no player's own check runs them yet. Captures: [`design/screens/v1-pocket-sheet.png`](../design/screens/v1-pocket-sheet.png) and the `v1-*.png` beside it.

- **The V1's row** in `src/device.c` (`pocket`, `compact`, 240x320, `settings-v1`, `stock_name` "V1").
- **The page's geometry.** `WD` is 216 on Pocket, not 240, and the page sits at `PAGE_X` 12, so every page laid out against the 480 has 12 px a side. What is placed against the screen rather than the page (the sheets, the pull-down, the bars, the heading and status line, 120 lines) now says `SW`, the screen's own difference, and `(480 - WD)` became `SCREEN_W`. On every other player `SW` is `WD`: their 325 captures that come out the same on every run of `main` are the same byte for byte (the 4 of Home's drifting wall differ between two runs of `main` itself).
- **Type** at 11, 13, 15, 17 and 20 (12 to 22 with Larger text).
- **The heading:** one 40 px line, Back at the left edge, the title beside it, the page's buttons at 40 px, then the time and the battery's case; Exit in a session as a small pill at the far end. The whole line opens the pull-down.
- **Rows** of 48 px with a 40 px cover, the words in the middle; rows without pictures 40, Home's and Music's 44.
- **The bottom bar:** 40 px, one line, a 2 px line for the place.
- **Home's player card:** one row of 72 px.
- **Now Playing:** the art 240x240 from the top edge, Close and Up next over it, the place as a 3 px line, the words, the heart, the times and the format; no transport. A tap on the words opens **its sheet** (`NOW_SHEET`, opened by `A_SHADE` with that value, as the action list is full at 255): the place, previous, play and next, Shuffle, Repeat, the heart, Up next and the track's menu.
- **The keyboard:** already ten keys a row, edge to edge, below 360 wide (D221), as D257 asks.
- **Two faults found on the way:** at 320 tall the old rule for Now Playing's art came out below nothing, and the cover's color was then read outside its picture (a cover now needs 8 px to be asked for); and the demo library kept 4 sizes of an album's cover it lacks, too few for Pocket's (now 8).

**Then, the same day:**

- **The pull-down** is the whole screen: the time in 34 bold, the battery's percent, the gain across the width, the first four tiles two to a row at 104x56, brightness, then Home and Close as buttons beside the swipe up that closes it; over Home, Close alone, the whole width (D374).
- **The volume bar** stands at the left edge beside the V1's keys (the right with the picture turned over), 40 by 192 from under the heading, inside Now Playing's art.
- **The cover wall** is the whole screen under the heading: the album playing at the screen's width, the pins and picks two to a row, scrolling. Home's rows are a menu sheet (`HOME_MENU`) from a 28 px strip at the wall's foot, by a tap or a swipe up; Now Playing's sheet opens the same way from under the art. Later the same day, the wall's movement: while the music plays, the album playing is drawn 120 px larger than its square and drifts inside it at 12.5 px a second, about 10 s a way, turning at once at each end (D121, D122); a pause stops it where it is and the same album takes it up from there, a new album starts at its left, and with Reduced motion or a dark screen it is still. Stopped, the album is a tile first among the rest, so the covers that change are on the screen, and one of the library's picks at least half on it fades into another album every 5 s over 600 ms (D228), through the wall's own `swap_tick`, in the same place.
- **The selection (D258):** `oasis_key()` asks it first. It holds what is selected by its place in the page, so a long list's moving rows keep it, draws its mark on the top layer, and opens a row by sending it the tap. The headphone remote's presses are marked by the session (`oasis_key_remote`, carried to a skip's release) and stay the track's. Settings, Controls, "Skip keys move the selection" (`keys_select`, saved), on at first on Pocket. Later the same day, the held keys: with a selection showing, Next or Previous held moves it a row every 250 ms in place of seeking, and nothing more at the release; Play waits for its release (it opens the row) or 550 ms held (the row's menu, as a finger's hold: `oasis_select_hold`). `session.c` has it; it builds against Sonix `ef4bd79` but has run on no player.
- **Larger controls:** the bottom bar 48 px.
- **Words:** a page's title too long for 17 takes 13 on two lines in the heading, and a sheet's with a line under it the same; a playlist's page has no title in its heading, its name being its own title; the year strip, the search field, Import and Export and the DAC page's note inside the screen. The pass finds nothing past the edge or the foot; 36 labels are cut, nearly all library names in lists (as at 320, D233), and 177 words in the twelve languages' check, the new rows' English among them until they are translated.

**New words:** "Menu", "Skip keys move the selection" and "Play opens what is selected" are lines 1234 to 1236 of `lang/strings.txt`, in all eleven languages, each naming the buttons as its Controls page does ("Zurück und Weiter bewegen die Auswahl"); "Close" had them. The view Pocket shows as a row of covers is Sleeves (`FLOW_LABEL`, D259).

**The search field and the keyboard:** the keyboard 160 tall, its edge and gaps 2 px, ten keys a row about 21 px wide and 37 tall, as chosen in D257 (below D221's 28 px at 320); the field 32 px with its clear button and its Searching note inside it, the results 4 px under it and the page down to the keyboard, so two results of 40 show above it.

**Folders and Library folders, the evening of the same day:** found by the V1's first `session.py check`, which stopped on the card's Folders page with "A Perfect Circle" cut to "A Perfect..." (both pages still had 480's rows, the name 74 px wide at 240). Pocket's rows there are 48 px, the box at 8, the name at 40, the arrow 44 wide, which gives the name 116 px (164 on Library folders), and a second line where one has no room, before it is cut short. The V1's pages now open Folders at Music's level, which the pass did not reach, and find every name whole.

**Not yet:** a session on a V1, bounded or alone: the held keys and the remote's marking are in `session.c`, which the checks do not run; the rest of the port's stages ([V1 port](V1-PORT.md) section 6). The V1's `session.py check` passed on the unit the same evening ([test history](TEST-HISTORY.md)).

## Agreed, November 17, 2026

The user's answers to the five questions the proposal asked:

1. The direction, and the name Pocket: yes.
2. Now Playing with no on-screen transport until its sheet is opened (mockup 4): to be tried.
3. Home's cover wall as a whole-screen view only: "let's see how it works in practice".
4. A small full keyboard, not a grid of letters.
5. The skip keys moving a selection: to be tried (D258).
