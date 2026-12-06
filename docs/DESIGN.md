# Oasis Core: UI direction

How Oasis Core should look and feel, and why, with the pages as they are drawn today. [Design goals](DESIGN-GOALS.md) holds the earlier requirements (through October 28, 2026) and [Decisions](DECISIONS.md) the reasons for each choice; this page is the picture they add up to.

Every capture here comes from the PC preview with its generated demo library: the artists, albums and covers are made up, and the top line reads DEMO where a player shows its status line. The RS2 II and R3 Pro II pages are from the code `main` carries (`feature/cover-flow`'s checks, D190 to D192); the AP80 Pro Max and Shanling M1 Plus pages from `feature/m1plus-port` (D209), which has since been merged into `main` (D235). The files are in [`design/screens/`](../design/screens/).

## The idea

**An iPod classic you can touch.** The reference is the 7th-generation iPod classic and Apple's way of designing: slick, modern, minimal and fluid. The basics working is not the goal; the UI being right is (from November 3, 2026).

**The music supplies the color.** Covers fill the cover wall, Now Playing and the screensaver's band take the album's color (D118), and the interface itself keeps one accent. Everything else stays quiet so the art can be loud.

**Type, not boxes.** Browsing reads as iPod lists: a name, a quieter line under it, and a chevron. Settings read as iOS's grouped rows. A list stands out through its type, not through cards and borders, and every list of tracks has one style (D105).

**One way to each thing, and the secondary things quiet.** No duplicate actions; a track's "…" is quieter than its name; Back buttons stay beside the gestures; long presses always have a button or menu that does the same.

**Choices are kept, not imposed.** Where more than one look is good, the options are drawn as captures and the user picks; the pick becomes the default and the others stay as settings. Home is a cover wall, a list or tiles (D102); Now Playing is regular or Immersive (D174); Music is tiles or a list; the menu over the wall's album is frosted, see-through or solid (D123); the look is Oasis Core, Day or Night; Larger controls (D145) and Larger text stand by.

**Motion is judged on the player.** Timings are read from the player's own log, not from the PC. Motion that moves only a few pixels a second goes at one speed, because easing it shows each pixel step (D122). Reduced motion keeps direct feedback and drops the animation.

**Only what the player can do.** A control the hardware does not have is absent, not greyed out: no AirPlay where its program is missing, no Bluetooth until the player's radio can be driven. Each converter has its own page, by its maker's own names: Darwin on the RS2 II, the ES9219C on the AP80 Pro Max, the ES9069Q on the M1 Plus.

**One design, every screen.** Each player is a layout profile, not a separate design: 480×800 on the RS2 II and R1, 480×720 on the R3 Pro II, 360×640 on the AP80 Pro Max, 320×480 on the M1 Plus. Where the pixels are larger, type and frame are a step smaller (the compact size, D204). Words are never cut: a name takes a second line or its short form instead (D184, D201, D203). The TempoTec Variations V1's 240×320 is too small for the pages stepped down again; [Pocket](DESIGN-POCKET.md) proposes a layout of its own for it (November 17, 2026, not yet agreed or built).

## Home

The cover wall is the iPod classic's first screen stood on end: the menu beside a column of covers (D102), each with a thin outline and a soft shadow under the menu (D110). With nothing playing, one cover changes every 5 s (D228). With music playing, the album playing fills the wall and drifts slowly behind the menu, which frosts over it (D121 to D125). Home can also be a pinboard: an optional player card, the converter at a glance, and the pins.

<table>
<tr>
<td align="center"><img src="../design/screens/rs2ii-home-wall.png" width="220"><br><sub>Cover wall, nothing playing</sub></td>
<td align="center"><img src="../design/screens/rs2ii-home-wall-playing.png" width="220"><br><sub>Cover wall, the album playing, frosted menu</sub></td>
<td align="center"><img src="../design/screens/rs2ii-home.png" width="220"><br><sub>Home as a list, with the converter and the pins</sub></td>
</tr>
</table>

## Browsing

Music opens on tiles or a list, its categories ordered and hidden by the user. Albums, artists and tracks are iPod lists, the one playing lit in the accent wherever it appears. Sleeves (D190, named in D259) shows every album, or one artist's, in a row as the iPod did, with reflections, and a tap turns the cover over to its tracks. An album's page puts the cover, the facts and Play album at the top and the tracks open below, not on a card.

<table>
<tr>
<td align="center"><img src="../design/screens/rs2ii-music-tiles.png" width="220"><br><sub>Music as tiles</sub></td>
<td align="center"><img src="../design/screens/rs2ii-music-list.png" width="220"><br><sub>Music as a list</sub></td>
<td align="center"><img src="../design/screens/rs2ii-albums-large.png" width="220"><br><sub>Albums, with the years at the edge</sub></td>
</tr>
<tr>
<td align="center"><img src="../design/screens/rs2ii-flow.png" width="220"><br><sub>Sleeves</sub></td>
<td align="center"><img src="../design/screens/rs2ii-flow-tracks.png" width="220"><br><sub>A cover turned over to its tracks</sub></td>
<td align="center"><img src="../design/screens/rs2ii-album.png" width="220"><br><sub>An album</sub></td>
</tr>
</table>

## Now Playing

The art first, then the title, the artist and album, the seek bar, and five controls. The page takes its background from the album. Up next is always one tap away, from Now Playing, the bottom player and the pull-down, even with both optional players hidden. Immersive Now Playing (D174) drops everything but the art, the words and the controls.

<table>
<tr>
<td align="center"><img src="../design/screens/rs2ii-now-playing.png" width="220"><br><sub>Now Playing</sub></td>
<td align="center"><img src="../design/screens/rs2ii-now-playing-immersive.png" width="220"><br><sub>Immersive, in Day</sub></td>
<td align="center"><img src="../design/screens/rs2ii-up-next.png" width="220"><br><sub>Up next</sub></td>
</tr>
<tr>
<td align="center"><img src="../design/screens/rs2ii-lyrics-lit.png" width="220"><br><sub>Lyrics, the line sung lit</sub></td>
<td align="center"><img src="../design/screens/rs2ii-search-results.png" width="220"><br><sub>Search</sub></td>
<td align="center"><img src="../design/screens/rs2ii-home-day.png" width="220"><br><sub>Day: Home with the player card</sub></td>
</tr>
</table>

## Settings, the pull-down and the converter

Settings are grouped rows with an icon, a name and the current choice under it, as on iOS. The pull-down is a compact rounded panel: gain, two shortcut tiles and brightness, closed by a swipe, its handle or ×. The converter's page is the player's own: on the RS2 II, Darwin's filters, NOS, gain, DSD compensation and Harmonic controller, each with a line saying what it does.

<table>
<tr>
<td align="center"><img src="../design/screens/rs2ii-settings.png" width="220"><br><sub>Settings</sub></td>
<td align="center"><img src="../design/screens/rs2ii-shade.png" width="220"><br><sub>The pull-down over Now Playing</sub></td>
<td align="center"><img src="../design/screens/rs2ii-darwin.png" width="220"><br><sub>Darwin, the RS2 II's converter</sub></td>
</tr>
</table>

## One design across the players

The same pages on four screens. HiBy's RS2 II and R3 Pro II are 480 wide, 800 and 720 tall; the Hidizs AP80 Pro Max is 360×640; the Shanling M1 Plus is 320×480 in the compact size. A shorter screen gives Now Playing's art the room left after the words and controls (D171, D201). A narrower one shares its rows and tiles out rather than cutting them, and below 360 wide the bottom bar drops its Up next button, which stays on Now Playing.

<table>
<tr>
<th>RS2 II, 480×800</th><th>R3 Pro II, 480×720</th><th>AP80 Pro Max, 360×640</th><th>M1 Plus, 320×480</th>
</tr>
<tr>
<td align="center"><img src="../design/screens/rs2ii-home-wall.png" width="180"></td>
<td align="center"><img src="../design/screens/r3p2-home.png" width="180"></td>
<td align="center"><img src="../design/screens/ap80-home-wall.png" width="135"></td>
<td align="center"><img src="../design/screens/m1plus-home-wall.png" width="120"></td>
</tr>
<tr>
<td align="center"><img src="../design/screens/rs2ii-now-playing-immersive.png" width="180"></td>
<td align="center"><img src="../design/screens/r3p2-now-playing-immersive.png" width="180"></td>
<td align="center"><img src="../design/screens/ap80-now-playing-immersive.png" width="135"></td>
<td align="center"><img src="../design/screens/m1plus-now-playing.png" width="120"></td>
</tr>
</table>

Each player keeps its own converter page and its own pull-down, at its own size:

<table>
<tr>
<td align="center"><img src="../design/screens/ap80-converter.png" width="180"><br><sub>AP80 Pro Max: the ES9219C's filters and gain</sub></td>
<td align="center"><img src="../design/screens/ap80-settings.png" width="180"><br><sub>AP80 Pro Max: Settings</sub></td>
<td align="center"><img src="../design/screens/ap80-shade.png" width="180"><br><sub>AP80 Pro Max: the pull-down</sub></td>
</tr>
</table>

The M1 Plus at its actual size, 320×480 in the compact size (D204):

<table>
<tr>
<td align="center"><img src="../design/screens/m1plus-home.png" width="160"><br><sub>Home with the player card</sub></td>
<td align="center"><img src="../design/screens/m1plus-albums.png" width="160"><br><sub>Albums</sub></td>
<td align="center"><img src="../design/screens/m1plus-album.png" width="160"><br><sub>An album</sub></td>
<td align="center"><img src="../design/screens/m1plus-settings.png" width="160"><br><sub>Settings</sub></td>
</tr>
<tr>
<td align="center"><img src="../design/screens/m1plus-dac.png" width="160"><br><sub>The ES9069Q, by Shanling's own names (D208)</sub></td>
<td align="center"><img src="../design/screens/m1plus-shade.png" width="160"><br><sub>The pull-down</sub></td>
<td align="center"><img src="../design/screens/m1plus-home-wall.png" width="160"><br><sub>The cover wall</sub></td>
<td align="center"><img src="../design/screens/m1plus-now-playing.png" width="160"><br><sub>Now Playing</sub></td>
</tr>
</table>

## Where to look next

- [Decisions](DECISIONS.md): each choice above, with what was measured or said that settled it.
- [Design goals](DESIGN-GOALS.md): the earlier requirements, among them Home's pinboard, the shade's organization and the device features to keep.
- [`design/oasis-directions.html`](../design/oasis-directions.html): the first concept study (Sleeve, Index and Studio), from which Sleeve was chosen.
- [Test history](TEST-HISTORY.md): how each page looked and behaved on the players themselves.
