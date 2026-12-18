# Oasis Core firmware (HiBy and Shanling players): feature and setting inventory

**Since this was read:** `feature/m1plus-port` was merged into `main` on 2026-11-14 (D235), so every "lag" below is closed in the code, though not on a player until the merged build is checked and installed there, and D175 to D187 and D200 on are now in `docs/DECISIONS.md`. The page is left as read, but for **the R3 Pro II's column and its items in Part B, brought up to 2026-11-15**: its DAC page (D236), its speed (D237), its charge limit (D238), what was tried on it on 2026-11-14, its image (D242) and its slower charge (D243). **The AP80 Pro Max's column and its items in Part B, brought up to 2026-11-15** in the same way: its "lag" rows as the merge left them, "yes" or "untested"; its charging screen (D250), Sonix's words beside Oasis (D251), no Boot logo row (D252, the M1 Plus's too), its pages at 360 (D253) and its speed (D254).

Source: oasis-core, read 2026-11-14 from the C source, not only the docs.

| Player | Code read | Sonix engine |
|---|---|---|
| RS2 II, R1, R3 Pro II | `origin/main` 5328b61 (code as 55d21a7; docs-only since) | `album-orders` c01a3ff |
| AP80 Pro Max | `origin/feature/ap80-line-out` 01906c3 (what the unit runs; `feature/ap80-port` b30af6f is the same without line out) | `ap80-es9219` fa0eaa3 |
| M1 Plus | `origin/feature/m1plus-port` 6bf23a3 (has main at 55d21a7 and ap80-port merged in) | `m1plus-oasis` ef4bd79 |

**Paths:** `S/` = `native/rs2ii/src/`. Settings rows are the `grow()`/`dropdown()` calls in `S/ui.c` and its `.inc` pages; defaults are `model_init()` in `S/model.c` and `player_defaults()`/`oasis_init()` in `S/ui.c`; per-player facts are the rows of `S/device.c` and Sonix's `sysinfo.c`. Decisions D175 to D187 and D200+ are in `docs/DECISIONS-ON-BRANCHES.md`.

**Player columns:** **yes** = in that player's code, nothing says untried. **untested** = in its code, but depends on that unit's hardware and is not recorded as tried there. **lag** = not in that player's branch yet (a "no" that a merge fixes). **no** = left out on purpose or not built. **n-a** = the hardware cannot.

**The row count of settings is the same on all three code lines** (184 rows on main and on m1plus-port, 183 on ap80-line-out): the M1 Plus branch adds no settings row and removes none; what differs is which rows a player's hardware or `device.c` row shows.

# Part A. Inventory

## Home

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Home style | setting | Cover wall / List / Tiles; Cover wall | yes | yes | yes | yes | yes | Settings › Home (`customize()`). D102 |
| Cover wall: column of covers, one changes every 5 s, or as chosen | feature | — | yes | yes | yes | yes | yes | D110, D122, D228 (15 s before); the pace a setting since D284 |
| Cover wall: playing album fills the wall and drifts | feature | — | yes | yes | yes | yes | yes | D121, D122 |
| Menu while playing | setting | Frosted / See-through / Solid; Frosted | yes | yes | yes | yes | yes | Wall only. D123 to D125 |
| Player card on Home | setting | on/off; off | yes | yes | yes | yes | yes | List/Tiles only. D04, D05 |
| Darwin card on Home | setting | on/off; on | yes | n-a | n-a | n-a | n-a | Darwin board only. D27 |
| Pins (view) | setting | Tiles / List; Tiles | yes | yes | yes | yes | yes | List/Tiles only. D66 |
| Your pins: add, remove, drag to order | feature | up to 32 | yes | yes | yes | yes | yes | Albums, artists, tracks, playlists, books, shows. D06, D64 |
| Sections: show, hide, drag to order | setting | default Music, Playlists, Albums, Artists, Audiobooks, Podcasts, Darwin, Music settings, Files, Settings | yes | yes | yes | yes | yes | Hidden ones addable: All tracks, Favorites, Up next, USB DAC, Library scan, Equalizer, Parametric EQ, MSEB, All artists, Genres, Most played, History, Sleeves. D66, D57, D84 |
| USB DAC as a Home section | setting | hidden unless added | yes | yes | yes | yes | no | `no_dac_mode` (D226) |
| Sleeves as a Home section | setting | hidden unless added | yes | yes | yes | yes | yes | NAV_COVER_FLOW (D190) |
| Continue card (book or episode last heard) | feature | — | yes | yes | yes | yes | yes | D67, D68 |
| Pinning tip, dismissable | feature | — | yes | yes | yes | yes | yes | D100; shorter words at 320 (D234) |
| Search button in the header | feature | — | yes | yes | yes | yes | yes | D59 |
| Empty-library and scanning cards | feature | — | yes | yes | yes | yes | yes | D62, D90 |

## Browsing and library

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Music page | setting | Tiles / List; Tiles | yes | yes | yes | yes | yes | Music settings › Music page. D08 |
| Categories: show, hide, order | setting | default Albums, Sleeves, Artists, Playlists, All tracks, Favorites, Up next, Audiobooks, Podcasts, All artists, Genres, Most played, History, Library scan | yes | yes | yes | yes | yes | D66, D113 |
| Show category counts | setting | on/off; on | yes | yes | yes | yes | yes | D08 |
| Album order | setting | Year oldest first / Year newest first / A to Z / Z to A / Artist A to Z / Artist Z to A / Recently added; Year oldest first | yes | yes | yes | yes | yes | D191, D288; Sonix `LIBRARY_ORDER_ARTIST`, `LIBRARY_ORDER_ADDED` |
| Show year (album rows) | setting | on/off; on | yes | yes | yes | yes | yes | D64 |
| Detailed album pages | setting | on/off; on | yes | yes | yes | yes | yes | D07 |
| Show genre (album page) | setting | on/off; on | yes | yes | yes | yes | yes | Only with detailed pages. D45 |
| Show track numbers | setting | on/off; off | yes | yes | yes | yes | yes | D45, D47 |
| Multi-disc albums | setting | One list / Pick a disc; One list | yes | yes | yes | yes | yes | D46 |
| Album counts for artists | setting | on/off; on | yes | yes | yes | yes | yes | D43 |
| Albums, Artists (album artists), All artists, All tracks, Favorites, Genres | feature | — | yes | yes | yes | yes | yes | D113 |
| Most played, History (with the day) | feature | — | yes | yes | yes | yes | yes | Plays counted at half the track or 4 min. D113 |
| Letter strip / decade picker on long lists | feature | — | yes | yes | yes | yes | yes | D48, D50 |
| Playing row lit in every list | feature | — | yes | yes | yes | yes | yes | D105 |
| Row menu ("...") and hold | feature | Play next, Add to queue, Add to playlist, View album/Open, favourite, Track details, Sleep timer, Pin, Select | yes | yes | yes | yes | yes, by hold only | At 320 rows have no "...", a hold opens the same menu (D233) |
| Select (many rows) | feature | Play, Play next, Add to queue, To playlist, Favorite/Unfavorite, Remove, Delete playlists | yes | yes | yes | yes | yes | D155 |
| Track details | feature | tags, format, bitrate, length, replay gain, size, file | yes | yes | yes | yes | yes | D113 |
| Play / Play shuffled on album, playlist | feature | — | yes | yes | yes | yes | yes | D98, D128 |

## Sleeves

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Sleeves (Music category): drag, throw, tap to turn to tracks | feature | — | yes | untested | yes (58 fps moving, D237) | yes (61 fps moving, D254) | yes | `S/flow.c`, `S/flow_page.inc`. D190. Frame rate measured on RS2 II (55-58), M1 Plus (58.2), R3 Pro II (58) and AP80 Pro Max (61, its panel at 62 Hz) |
| Sleeves on artist pages | setting | on/off; off | yes | yes | yes | yes | yes | D192 |
| Immersive Sleeves | setting | on/off; off | yes | yes | yes | yes | yes | Covers alone. D192 |
| Letter / decade pill while moving | feature | follows album order | yes | yes | yes | yes | yes | D190, D191 |
| Covers made ahead at 256 px | feature | — | yes | yes | yes | yes | yes | D192; Sonix c01a3ff |

## Now Playing

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Art, title, artist and album, seek bar, five controls | feature | — | yes | yes | yes | yes | yes | D22, D38 |
| Favourite (heart) | feature | — | yes | yes | yes | yes | yes | |
| Format chip (codec, bits, rate) | feature | opens the signal path (D289), the converter's page a tap on | yes | yes | yes (D236) | yes, short form (D253) | yes, short form | `A_PAGE` → SIGNAL_PATH (D289); before it `A_DARWIN`. Short form where the long one would be cut: below 360 (D204), and at 360 (D253) |
| Shuffle | feature | on/off | yes | yes | yes | yes | yes | |
| Repeat | feature | Off / All / One | yes | yes | yes | yes | yes | `REPEAT_*` in `S/lib.h` |
| Swipe the art to skip | feature | — | yes | yes | yes | yes | yes | D128 |
| Held skip key seeks | feature | — | yes | yes | yes | yes | yes | D42 |
| Lyrics button | feature | — | yes | yes | yes | yes | yes | D81 |
| Bottom player bar | setting | on/off; on | yes | yes | yes | yes | yes, no Up next button | Settings › Now Playing. Below 360 wide the bar has no Up next button (D201) |
| Next track on Now Playing (foot card) | setting | on/off; on | yes | yes | yes | yes | no card | Under 640 tall there is no foot card; Up next is the heading's button and the swipe (D201) |
| Immersive Now Playing | setting | on/off; off | yes | yes | yes | yes | yes | Music settings › Playback. D174 |
| Album color | setting | on/off; on | yes | yes | yes | yes | yes | Display. D96 |
| Larger controls | setting | on/off; on (off on M1 Plus) | yes | yes | yes | yes | yes, off at first | Display › Accessibility. `large_controls` in `device.c`. D145 |
| Covers and color held across a skip | feature | — | yes | yes | yes | yes | yes | D129 |
| Volume bar at the screen's edge | feature | follows wheel/buttons | yes | yes | yes | yes | yes, art's length | D132, D158; under 640 tall as long as the art (D231) |
| Touch the volume bar | setting | on/off; on | yes | yes | yes | yes | yes | Controls. D132 |
| Sleep timer (music) | feature | Off, 15, 30, 45, 60 min, End of track | yes | yes | yes | yes | yes | In the playing track's menu. D114, D283 |
| Pull-down to Home, Home drawn ahead | feature | — | yes | yes | yes | yes | yes | D104 |

## Up next and queue

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Up next page (swipe in from the right, button, pull-down tile, Home/Music entry) | feature | — | yes | yes | yes | yes | yes | D24, D103, D133 |
| Play next, Add to queue | feature | — | yes | yes | yes | yes | yes | |
| Move earlier/later, remove, Clear upcoming | feature | — | yes | yes | yes | yes | yes | Queue's own "..." kept at 320 (D233) |
| Queue and position restored at start, paused | feature | — | yes | yes | yes | yes | yes | D28; see Resume in Playback |

## Playlists and ratings

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| New playlist, Add to playlist, rename, delete, remove and move tracks | feature | — | yes | yes | yes | yes | yes | D30, D41 |
| Playlist order | setting | Name A-Z / Z-A, Created newest / oldest, Modified newest / oldest, Manual; Name A to Z | yes | yes | yes | yes | yes | D32 |
| Arrange playlists (Manual) by dragging | feature | — | yes | yes | yes | yes | yes | D157 |
| Keep M3U files in step | setting | on/off; on | yes | yes | yes | yes | yes | Music settings › Library. Both ways with the card's Playlist folder; `playlist_data` read one way (D351). D154 |
| Import a playlist (.m3u at the card's top, Playlist folder, stock player's) / Export | feature | — | yes | yes | yes | yes | yes | `playlist_import_page()`; one list with tick boxes, Select all and one Import for those ticked, those already there marked Already imported (D356, after D352); its Import ended Oasis until D367; Select all for the new ones, and a count of those imported and skipped (D368). D154 |
| Playlists follow files moved with Files | feature | — | yes | yes | yes | yes | untested | D229 |
| Favorites (`favorites.txt` kept) | feature | — | yes | yes | yes | yes | yes | D61 |
| Ratings (stars) | feature | 0 to 5 | yes | yes | yes | yes | yes | A track's menu; kept in `ratings.txt`, carried by DAP sync (D290). Not tried on a player |
| Smart playlists | feature | — | no | no | no | no | no | Not built |

## Audiobooks and podcasts

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Audiobooks: All, Authors, Series, Finished; Continue | feature | from the card's Audiobooks folder | yes | yes | yes | yes | yes | D67 |
| Book page: place, Resume/Play/Play again, summary, parts, chapters | feature | — | yes | yes | yes | yes | yes | D67 |
| Mark as finished, Start over, Pin | feature | — | yes | yes | yes | yes | yes | |
| Audiobook skip back / ahead | setting | 10, 15, 30, 60 s; 30 / 30 | yes | yes | yes | yes | yes | Music settings › Audiobooks |
| Audiobook rewind after a pause | setting | on/off; on (5 s) | yes | yes | yes | yes | yes | |
| Podcasts from the card's Podcast folder: Shows, Latest; new counts | feature | no downloads | yes | yes | yes | yes | yes | D68. No subscribe/download on any player, radios or not |
| Episode: Resume, Mark as played/not played, Start over, Go to the show, Play latest | feature | — | yes | yes | yes | yes | yes | |
| Podcast skip back / ahead | setting | 10, 15, 30, 60 s; 15 / 30 | yes | yes | yes | yes | yes | Music settings › Podcasts |
| Podcast rewind after a pause | setting | on/off; on | yes | yes | yes | yes | yes | |
| Video episodes (`.mp4`, `.m4v`, `.mov`): their sound, the episode's cover, a camera mark | feature | no picture | built | built | built | built | built | D334. Tried on the PC only, not on a player |
| Look for new episodes / Scan audiobooks | feature | — | yes | yes | yes | yes | yes | Library scan page |
| EPUB reader | feature | — | no | no | no | no | no | Let go by the user, 2026-11-02 |

## Playback (gapless, crossfade, replay gain, resume, modes, sleep timer, speed)

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Gapless playback | setting | on/off; engine's default (on) | yes | yes | yes | yes | yes | Music settings › Playback. D168 |
| Crossfade | setting | Off, 1, 2, 3, 5, 8, 12 s; engine's default | yes | yes | yes | yes | yes | D168 |
| Resume where you left off | setting | on/off; on | yes | yes | yes | yes | yes | D168 |
| Albums play in order | setting | on/off; on | yes | yes | yes | yes | yes | D128 |
| Stay paused when skipping | setting | on/off; on | yes | yes | yes | yes | yes | D128 |
| Shuffle albums | setting | on/off; off | untested | untested | untested | untested | untested | Music settings › Playback, "Next album or folder plays at random."; the engine's `player.shuffle_albums`. An album's or a Files folder's end, or Next on its last track, starts another at random, each once a round; Previous in the first 3 s of its first track goes back. A pull-down tile too. D407, not yet on a player |
| Play a random album | feature | — | untested | untested | untested | untested | untested | In an artist's menu (the Albums list and a genre have none). D407 |
| Volume at start | setting | Last used, 10, 20, 30, 40, 50 %; Last used | yes | yes | yes | yes | yes | Music settings › Volume; Oasis alone only. D168 |
| Replay gain mode | setting | Off / Track / Album / Track when shuffled; engine's default | yes | yes | yes | yes | yes | Replay gain page, with a Pre-amp of -12 to +12 dB. D114, D149, D287 |
| Measure while charging | setting | on/off; off | yes | yes | yes (a WAV too, D239) | untested | untested | D148; tried on RS2 II and R1. Off at first since D378 (2026-12-13), a saved setting kept; the new default not tried on a player |
| Save measured values | setting | In Oasis's database / In the music files (FLAC, MP3); database | yes | yes | untested | untested | untested | D149 |
| Redo what's missing / Measure everything / Stop the rescan | feature | — | yes | yes | untested | untested | untested | D149 |
| Shuffle, Repeat (Off/All/One) | feature | — | yes | yes | yes | yes | yes | |
| Sleep timer (music) | feature | Off, 15, 30, 45, 60 min, End of track | yes | yes | yes | yes | yes | D114, D283 |
| Sleep timer (books, episodes) | feature | Off, 15, 30, 45, 60 min, end of chapter/episode | yes | yes | yes | yes | yes | D67, D68 |
| Speed (books, episodes) | feature | 0.75, 1, 1.25, 1.5, 1.75, 2x; 1x | yes | yes | yes | yes | yes | `BOOK_SPEEDS`. No speed for music |

## Sound and output

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Converter page (row in Music settings › Sound) | feature | "Darwin" / "Converter" on main / "DAC" on branches | yes (Darwin) | yes ("Converter") | yes ("DAC", D236) | yes ("DAC") | yes ("DAC") | `lib->darwin()` or `lib->dac()` (`S/lib_sonix.c` 1633, 1671). R3 Pro II's CS43198 board answers neither (D171). "DAC" name is D181, not on main yet |
| Gain | setting | Low/Mid/High (Darwin); Low/High (others) | yes, 3 | yes, 2 | yes, 2 (D236) | yes, 2 | yes, 2 | `quick_controls()`, `A_PREVIEW_GAIN` (`ui.c` 10393): only acts on a Darwin or DAC board. Sonix has the R3 Pro II's High Gain |
| Digital filter | setting | 11 (Darwin) / 4 (CS43131) / 2 (ES9219C) / 8 (ES9069Q) | yes | yes | yes, 4 (D236) | yes | yes | D26, D143, D180, D208 |
| NOS | setting | on/off | yes | yes | yes (D236) | n-a | n-a | `has_nos` |
| DRE | setting | on/off; on | n-a | yes | yes (D236) | n-a | n-a | D170. Sonix says the R3 Pro II's board has `DRE_EN` |
| DSD gain compensation | setting | 0-3 (Darwin); Off, +1..+6 (CS43131, ES9219C) | yes | yes | yes (D236) | yes | n-a | `has_dsd_gain` false on ES9069Q |
| Harmonic controller | setting | on/off + level | yes | n-a | n-a | n-a | n-a | Darwin only |
| DAC choices saved at once | feature | — | yes | **lag** | yes | yes | yes | `config_save()` in `set_dac` (D180/D181 row: "the R1 had lost choices too"); on ap80/m1plus branches only |
| DSD output | setting | DoP / PCM; DoP | yes | yes | untested | untested | untested | Music settings › Sound. D170. No native DSD on any player |
| Equalizer (10 bands, built-in curves, own presets) | setting | on/off; off | yes | yes | yes | yes | yes | D78. Bands typed on a keypad, with no slider (D355). Presets are GraphicEQ files in `/.oasis/EQ`, import and export by card (D363) |
| Parametric EQ (10 filters, pre-gain, curve, APO presets from the card) | setting | on/off; off. Types Peak, Low/High shelf, Low/High-pass | yes | yes | yes | yes | yes | D79. Values typed on a keypad, with no slider (D353, D354). No AutoEq download |
| MSEB (10 bands, presets) | setting | on/off; Range 20/40/100 | yes | yes | yes | yes | yes | D78. Bands typed on a keypad, with no slider (D355) |
| Channel balance | setting | on/off; slider, 0.5 dB steps; off | yes | yes | yes | yes | yes | D114 |
| Volume limit | setting | on/off; per output 3.5 mm / 4.4 mm / USB-C | yes (3) | yes (no 4.4 row) | yes (3) | yes (3) | yes (3) | `volume_limit_page()`. D114 |
| Line out | setting | on/off (asks first); off, never kept across a start | yes, 3.5 + 4.4 | yes, 3.5 | yes, 3.5 | untested on `main`, 3.5 | untested, 3.5 | D193. `balanced_lineout` RS2 II only, as stock. AP80 Pro Max: tried on `feature/ap80-line-out` only. M1 Plus: only the empty-jack refusal seen |
| Line out tile, status tag | feature | — | untested | untested | untested | untested | untested | Tile not tried on any player |
| USB audio out (USB DAC or USB-C headphones), pause on unplug | feature | — | yes | yes (D319) | yes (the user) | yes (D317) | untested | D55, D150. AP80 Pro Max: ADB's gadget off the controller while the port is quiet (D317), the Kiwi Ears at once, twice, 2026-11-27. R3 Pro II: worked for the user (2026-11-27). R1: the same release turned on (D319), the Kiwi Ears played for the user, 2026-11-27. M1 Plus has no `/sys/class/typec` (D225 note): not determined |
| USB DAC mode (player as a computer's DAC) | feature | Start/Stop; rate shown | yes | untested | untested | untested | **no** | D56, D75; M1 Plus D226 (kernel has one gadget, no `uac_sa`) |
| Signal path / bit-perfect indicator | feature | — | yes | yes | yes | yes | yes | The signal path page from the format chip (D289); not tried on a player. No bit-perfect switch (the engine has no resampling option exposed) |
| Volume steps, mono, crossfeed, soundfield | setting | — | no | no | no | no | no | In SonixOS, not built (`docs/SONIXOS-FEATURES.md`) |

## Connectivity

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Wi-Fi: switch, networks, join with password, Leave, Forget, status/signal/addresses | feature | off at first | n-a | yes | yes | yes | yes | `S/wireless_pages.inc`. D139, D182, D212 |
| Password eye (show what is typed) | feature | — | n-a | lag | yes (D235) | yes | yes | D221 |
| Wi-Fi join fixes (gives up when switched off; failed handshake asks password) | feature | — | n-a | lag | yes (D235) | untested | yes | D222, Sonix `m1plus-oasis` |
| Clock set from the network | feature | — | n-a | yes | yes | untested | untested | D144 |
| Bluetooth: switch, My devices, Other devices, pair, connect, Forget | feature | off at first | n-a | yes | yes | untested (stack up; no headphones tried) | untested (up, search; no pairing tried) | `S/bluetooth_pages.inc`. D140, D182, D213 |
| Bluetooth codec choice per connection | setting | codecs both ends have | n-a | yes | yes | untested | untested | D140 |
| Shared volume | setting | on/off; on | n-a | yes | yes | untested | untested | D140 |
| Receive from a phone (player as headphones) | feature | — | n-a | untested | untested | yes | untested | D141; found by others while its page is open (D369) |
| AirPods page (batteries, noise control, press-and-hold modes) | feature | — | n-a | untested | untested | untested | untested | D141; PC only |
| AirPlay | feature | switch; stays on | n-a | untested | starts and stops; no phone tried | untested | **no (hidden)** | D142. Needs `/usr/bin/shairport` + scripts: in SonixOS and in the AP80's HiBy image, not in Shanling's (D212 row) |
| DLNA | feature | switch | n-a | untested | starts and stops; no phone tried | untested | **no (hidden)** | D142. Needs `/usr/bin/dmrd` + `sys_server` |
| Wi-Fi transfer (web page over the network) | feature | switch; ends when its page is left | n-a | partly: listing worked, uploads not shown to work | yes: list, create, upload, download, rename, move, delete | untested | yes: list, create, upload, download, delete; **no Move/Rename** | D142, D147, D227. Shanling has no `move` program |
| Lister `sonix-list` linked into Oasis | feature | — | n-a | lag | yes (D235) | untested | yes | D227: before it the page's own list got an empty answer on every player; HiBys not rechecked |
| SonixLink | feature | — | no | no | no | no | no | Left out by the user, 2026-11-05 (D142) |
| Streaming (Tidal, Qobuz, internet radio), Last.fm | feature | — | no | no | no | no | no | Not built |
| Wi-Fi / Bluetooth tiles in the pull-down | setting | tap switches, hold opens page | n-a | yes, there at first | yes, there at first | yes, there at first | yes, **not there at first** | `radios` false in the M1 Plus row (written when it had no radios, D205); D167 |
| Radio icons in the status line | feature | — | n-a | yes | yes | yes | yes | D169 |
| USB transfer: Share the card with a computer | feature | asked once per cable; Take the card back | yes | yes | untested | untested | yes (in ADB's place) | D73, D217 |
| Port held for the computer while lent (Mac) | feature | — | yes | n-a (no `port_type`) | untested | untested | n-a (no typec) | D223 |
| Card another program holds is not offered | feature | — | lag | lag | yes (D235) | untested | yes | D209; looked at every 5 s, not every second (D254) |

## Sync with a computer

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| DAP sync: snapshot of plays, favourites, history, book and episode places written when the card is lent | feature | — | yes | untested | untested | untested | yes (snapshot seen) | `S/oasis_sync.c`. D220 |
| DAP sync: take-in of the computer's counts, favourites, places | feature | — | yes | untested | untested | untested | untested | D220 |
| Player ID | feature | name + serial; M1 Plus "W" + Wi-Fi address | yes | yes | yes | untested | yes | D225 |
| Sync with Oasis (one tap; computer syncs and ejects) | feature | offered first when the card has `.oasis-sync/card.json` | yes | untested | untested | untested | untested | D224. Tried with Oasis Core Beta on a Mac |
| Quiet folder scan after a small sync | feature | 8 folders or fewer | yes | yes | yes | untested | yes | D229 |
| Ratings, presets, measured replay gain back to the computer | feature | — | no | no | no | no | no | ROADMAP: not recorded as done. EQ presets both ways built (D362), untested on any player |
| Wi-Fi sync | feature | off; Settings › Connections | n-a | untested | untested | untested | untested | `S/wifi_sync.c`, `S/wifi_sync_pages.inc`. D297. Passed Windows' whole sync test from the PC; not tried on a player |
| Pick music on the player | feature | Settings › Connections, beside Wi-Fi sync | n-a | untested | untested | untested | untested | `S/shared_*.c`, `S/picks.c`, `S/picks_pages.inc`. D327. Host tests, and the wire against Windows' stand-in library; not tried on a player |

## Library management

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Look for changes | feature | — | yes | yes | yes | yes | yes | Library scan page. D60 |
| Scan folders (pick at any depth) | feature | — | yes | yes | yes | yes | yes | D60 |
| Scan the card (from scratch), progress n of m | feature | — | yes | yes | yes | yes | yes | D60, D90 |
| Library folders | setting | folders ticked; whole card | yes | yes | yes | yes | yes | D111 |
| When Oasis opens (look for changes) | setting | on/off; on | yes | yes | yes | yes | yes | D60 |
| Notice retagged files | setting | on/off; on | yes | yes | yes | yes | yes | D60 |
| Clear library (Clear and scan / Clear only / Clear playlists too) | feature | — | yes | yes | yes | yes | yes | D61, D154 |
| Covers made ahead; cover cache | feature | — | yes | yes | yes | yes | yes | D60, D61 |
| Organize: Use track artist | setting | on/off | yes | yes | yes | yes | yes | D116 |
| Organize: Split artists, Split at (10 marks), Artists not to split, Split album artists | setting | on/off + lists | yes | yes | yes | yes | yes | D116 |
| Organize: Split genres, Split at | setting | on/off | yes | yes | yes | yes | yes | D116 |
| Organize: Join albums, Ignore articles | setting | on/off | yes | yes | yes | yes | yes | D116 |
| Tag editing | feature | — | no | no | no | no | no | Only replay gain tags are written (D149) |
| Lyrics sources | feature | `.lrc` beside the track, then tags, then `.txt` | yes | yes | yes | yes | yes | D81. No download on any player |
| Duplicates finder, library statistics | feature | — | yes | yes | yes | yes | yes | D291: Settings › Library › Tools. PC-tested only |
| Backup and restore: Back up now | feature | — | yes | yes | yes | untested | untested | D153 |
| Include the library | setting | on/off; on | yes | yes | yes | yes | yes | D153 |
| Back up every day | setting | on/off; on (keep 7; 3 before updates) | yes | yes | yes | yes | yes | D153 |
| Restore (settings / settings and library), delete a backup, offer at a fresh start | feature | — | yes | yes | a restore of settings; the rest untested | untested | untested | D153, D172 |
| Settings copy on the card, per player | feature | every 30 s | yes | yes | yes | yes | yes | `settings`, `settings-r1`, `settings-r3proii`, `settings-ap80max`, `settings-m1plus`. D108, D172 |

## Appearance

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Theme | setting | Day / Oasis Core / Night, or Automatic (Day 7:00 to 19:00, Oasis Core outside); Oasis Core | yes | yes | yes | yes | yes | Display. D94, D95, D282 |
| Accent colour | setting | — | no | no | no | no | no | One fixed accent per theme |
| Album color | setting | on/off; on | yes | yes | yes | yes | yes | D96 |
| Larger text | setting | on/off; off | yes | yes | yes | yes | yes | D37 |
| Larger controls | setting | on/off | on | on | on | on | off | D145; `device.c` |
| Compact size (type and frame a step smaller) | feature | fixed by player | no | no | no | no | yes | `compact` in the row; not a setting. D204 |
| Reduced motion | setting | on/off; off | yes | yes | yes | yes | yes | D10 |
| Vertical flip (180°) | setting | on/off; off | yes | yes | yes | yes | untested | D33 |
| Volume in the status bar | setting | on/off; on | yes | yes | yes | yes | yes | D146 |
| Time in the status bar | setting | on/off; on | yes | yes | yes | yes | yes | D146 |
| Battery display | setting | Icon and percent / Icon / Percent / Hidden; Icon and percent | yes | yes | yes | yes | yes | Battery and power. D66 |
| Quick controls (pull-down tiles) | setting | up to 6 of: Now Playing, Up next, Theme, Settings, Equalizer, PEQ, MSEB, Key lock, USB DAC, Share the card, Search, Darwin, Files, Power menu, Wi-Fi, Bluetooth, Line out, Shuffle albums (D407); default Theme, Settings (+ Wi-Fi, Bluetooth where `radios`) | yes | yes | yes | yes | yes (no USB DAC tile works) | `QUICK_ITEMS`, `quick_works()`. D84, D167, D173 |
| Brightness and gain in the pull-down | feature | — | yes | yes | yes (D236) | yes | yes | D11 to D14 |
| Cover wall settings | setting | see Home | yes | yes | yes | yes | yes | Covers change: Automatic (5 s), 2 to 30 s, on Customize Home. D284 |
| Language | setting | English + 中文, Čeština, Deutsch, Español, Français, Italiano, 日本語, Nederlands, Polski, Português (Brasil), Русский; English | yes | yes | yes | yes | yes | D119. Machine-written, unread by native speakers |
| Sonix's own words (engine notices) in the language | feature | — | yes | yes | yes | yes, beside Oasis (D251) | yes, from the card | Neither image has Sonix's language files: copied beside Oasis on the M1 Plus (D227) and the AP80 Pro Max (D251) |
| Words never cut on narrow screens | feature | — | n-a | n-a | n-a | yes | yes | D184, D201, D203, D215 |

## System

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Oasis at power-on | feature | — | yes (image 9) | yes (image, SonixOS kept) | yes (image, SonixOS kept; D242) | yes (HiBy image + boot choice) | yes (L3 launcher, from the card) | D134, D166, D186, D216 |
| Software update from `oasis-update.bin` on the card, Go back | feature | — | yes | untested | installs (D240); Go back untested | untested; falls back after three failed starts (D250) | **no: row shows, cannot replace the card's program** | D107, D130. `S/update.c` installs to `/usr/data/oasis`; also from `.oasis-sync/firmware/<program>.bin`, a computer's sync's (D330, untested) |
| Firmware update from the card | feature | `<model>.upt`, checked first | yes | yes | yes (D242) | untested | n-a (Shanling's `update.bin` goes through the stock player) | D109 |
| Reset all settings | feature | — | yes | yes | yes | yes | yes | D115 |
| Brightness | setting | 5 to 100 % | yes | yes (top level never used) | yes (same cap) | yes (same cap) | yes | D86, D165 `backlight_pulsed` |
| Screen off after | setting | on/off; Seconds 10-90 / Minutes 1-30; 5 min | yes | yes | yes | yes | yes | D29, D35 |
| Standby | setting | on/off; on (after the engine's wait, dark and idle) | yes | yes | untested | yes | yes | D51, D183 |
| Auto power-off | setting | Never, 15, 30 min, 1, 2, 3, 6 h; Never | yes | yes | untested | yes | untested | D114 |
| Stop at about 80% | setting | on/off | yes | yes | yes (the charger's driver, D238) | yes (its PMIC's registers seen, 2026-11-15) | untested | Sonix `axpcharge_applies()`. D54 |
| Charge at 500 mA | setting | on/off | yes | yes | yes (the charger's driver, D243; not tried) | yes (its PMIC's registers seen, 2026-11-15) | untested | D54 |
| Status light | setting | On / Off when dark / Off | yes | yes (D279): each setting reaches its LEDs, read from their nodes | yes: the setting reaches its driver; colours not seen | untested | yes in the code (D305): not yet seen | The row's `status_light` (`S/device.c`, `S/status_light.c`): `sgm31324-leds`, or the R1's red and blue PWM LEDs (D279). M1 Plus: its KTD2026 through Shanling's `led_ktd2026.ko`, one colour Oasis writes (D305), not yet seen |
| Power menu (hold power 1 s): Power off, Restart | feature | — | yes | yes | yes | yes | yes | D76 |
| Restart in SonixOS / HiBy OS | feature | — | n-a | yes | yes | yes | **no row** | `oasis_sonixos_there` (`session.c` 1821). On the M1 Plus only Play held 5 s ends Oasis into the stock player |
| Shutdown at an empty battery | feature | — | yes | yes | yes | yes | yes | D76; tried with a simulated reading |
| Charging screen when powered on by a cable | feature | — | yes | yes | untested (Sonix reads its MP2731; in its image since D242) | yes (D250): Power off with the cable and the key held tried; a start by plugging in not tried | not determined | D83, D186 |
| Date and time (wheels), 24-hour clock, time zone, Daylight saving | setting | — | yes | yes | yes | yes | yes | D77 |
| Screensaver | setting | Off / Album art / Pictures (card's Screensaver folder); Off | yes | yes | yes | untested | untested | D118 |
| Boot logo | setting | Standard / a picture from the card's Bootlogo folder | yes | untested | untested | no row (D252) | no row (D252) | D118. Sonix's logo goes where SonixOS's boot script reads it; neither the AP80's HiBy image nor the M1 Plus's reads it, so the row is not shown there |
| Controls: Fn slider, Fn slider held | setting | 17 actions; Key lock / Nothing | yes | n-a | n-a | n-a | n-a | D33, D117 |
| Controls: Previous / Play / Next buttons | setting | 17 actions each (Nothing, Key lock, Screen on/off, Flip, Play/pause, Next, Previous, Now Playing, Up next, Home, Darwin/DAC, Next filter, NOS, Harmonic, Screenshot, Volume up/down) | yes | Play, Next | yes | yes | yes | `fn_names`, `player_buttons()`. D117, D144. On the R3 Pro II "Darwin", "Next Darwin filter", "NOS on/off" are offered and do nothing |
| Controls: Volume up / Volume down buttons | setting | same actions | n-a (wheel) | yes | yes | n-a (wheel) | n-a (wheel) | D144 |
| Double click | setting | Off or one button + second-press action; Off (R1: Play twice = Previous) | yes | yes | yes | yes | yes | D117, D167 |
| Lock buttons when dark + per-button switches | setting | off; wheel/volume, play, previous, next on; Fn, remote off | yes | yes | yes | yes | yes | D52 |
| Key lock (Fn slider, a button action, or the pull-down tile) | feature | — | yes | yes | yes | yes | yes | D33, D84 |
| Skip keys as labelled | feature | — | yes | yes | yes | yes | yes | `skip_keys_swapped`. D71, D171, D177 |
| Keyboard layout | setting | English, Deutsch, Español, Français, Português, Čeština, Русский; English | yes | yes | yes | yes | yes | D117. No Japanese input |
| Keyboard edge to edge with letter preview | feature | below 360 wide | n-a | n-a | n-a | n-a | yes | D221 |
| About: device, serial, DAC, system version, build, card, second slot | feature | — | yes (second slot too) | yes | yes | yes | yes (no serial to read) | D115 |
| Music from a second card, one library with the first | feature | — | yes | n-a | n-a | n-a | n-a | One slot on the others. D411 |
| Licenses | feature | — | yes | yes | yes | yes | yes | D135 |
| Log to the card | setting | on/off; off | yes | yes | yes | yes | yes | D115 |
| Screenshot (as a button action) | feature | — | yes | yes | yes | yes | yes | D115; 32-bit on the M1 Plus (D202) |
| Frames paced to the screen; idle loop; wake at the power press | feature | — | lag | lag | yes (D235; 55 fps lists) | yes (57.3 fps lists, D254) | yes | D232, D234; measured on the M1 Plus, R3 Pro II and AP80 Pro Max |
| ADB while Oasis runs | feature | — | yes | yes | yes | yes | yes (own `adbd`) | D206, D218 |

## Search

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Search artists, albums, tracks, playlists as you type; Show all | feature | — | yes | yes | yes | yes | yes | D39. From Home's header or a pull-down tile |
| Search audiobooks, podcasts, genres, files | feature | — | no | no | no | no | no | Not in `search_results_fill()`'s four kinds |
| Search history / filters | feature | — | no | no | no | no | no | Not built |

## Files

| Item | Kind | Options and default | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Notes |
|---|---|---|---|---|---|---|---|---|
| Browse the card's folders; play a file with its folder queued | feature | — | yes | yes | yes | yes | yes | D82 |
| Open text (UTF-8/16, Windows-1252) and pictures (JPEG, PNG, GIF) | feature | — | yes | yes | yes | yes | yes | D82 |
| Delete a file or folder (asks first) | feature | — | yes | untested | yes | yes | untested | D229; tried on the RS2 II and R3 Pro II |
| Tick several files and folders (a hold), then Move or Delete them together | feature | — | untested | untested | untested | untested | untested | `files_pick_bar()`, D358, D366 |
| Move a file or folder (walk to the target, Move here) | feature | — | yes | untested | yes | yes | untested | D229 |
| Rename, copy, new folder | feature | — | no | no | no | no | no | Left to a computer |

# Part B. HiBy and Shanling parity

Classes: **(1)** hardware reason, leave. **(2)** branch lag, arrives with a merge. **(3)** changed on purpose by a decision. **(4)** a real gap that could be closed.

## B1. HiBy-system players against the Shanling M1 Plus

| # | Difference | Class | Detail |
|---|---|---|---|
| 1 | No USB DAC mode on the M1 Plus (row, tile, Home entry all gone) | 3 → 4 large | **After the first beta (the user, 2026-11-26, D306).** D226: missing kernel pieces (one gadget, standard UAC2, not HiBy's `uac_sa`). Closing it needs a UAC2 function put in ADB's gadget as the card is (D217) and a path from it to the ES9069Q. Not attempted |
| 2 | AirPlay and DLNA hidden on the M1 Plus | 4 large | **After the first beta (the user, 2026-11-26, D306).** Sonix drives HiBy's `shairport` and `dmrd` through `sys_server`; Shanling's image has neither. Needs both built for the X2000 and carried on the card, and a start path without `sys_server`. Untested on every HiBy too, so the HiBys' "have" is on paper |
| 3 | Wi-Fi transfer has no Move or Rename on the M1 Plus | 4 small | Shanling ships five CGI programs, no `move` (D227). Oasis already answers `sonix-list` itself: a `sonix-move` the same way would do it |
| 4 | Software update from the card does not work on the M1 Plus (the row shows) | 4 small-medium | `update.c` swaps `/usr/data/oasis/oasis-ui`; the M1 Plus runs the card's `oasis/oasis-core/oasis-ui` from `/tmp`. Needs the install to write the card's copy with the previous kept, and `run-oasis.sh` to fall back after failed starts |
| 5 | Firmware update page | 1 | Shanling's `update.bin` installs through the stock player's System update; HiBy's `.upt` route does not exist there |
| 6 | No "Restart in the stock player" in the power menu on the M1 Plus: **not wanted** (the user, 2026-11-26, D306) | none | HiBys with an image have Restart in SonixOS / HiBy OS. On the M1 Plus ending Oasis already hands the boot to the stock player (Play held 5 s): the same as a menu row |
| 7 | ~~Wi-Fi and Bluetooth tiles not in the pull-down at first on the M1 Plus~~ **done (D305)** | done | `radios` is false in its `device.c` row, written when it had no radios (D205); both work since D212/D213 |
| 8 | ~~Status light setting missing on the M1 Plus~~ **done in the code (D305)** | done | Shanling's own `led_ktd2026.ko` takes one colour at `/sys/class/led_ktd2026/led_config_rgb`; Oasis writes it as the stock player does. The colours on the unit not yet seen |
| 9 | ~~Boot logo row shows on the M1 Plus but the engine leaves its flash alone~~ | done | D252, 2026-11-15: no row on the M1 Plus or the AP80 Pro Max, whose firmware's boot script never shows Oasis's logo |
| 10 | Larger controls off at first; compact size; rows without "..."; no Up next button in the bottom bar; no foot card on Now Playing; keyboard edge to edge | 3 | Small screen (320x480, about 180 ppi): D201, D204, D231, D233, D221. Every action still has a way (hold, swipe, heading button) |
| 11 | Card lent in ADB's place; no port hold for a Mac; player ID from the Wi-Fi address | 1 | One-gadget kernel, no Type-C class, no serial to read: D217, D225 |
| 12 | DSD gain compensation, NOS, DRE absent on the M1 Plus | 1 | Converter-specific (ES9069Q has none in Shanling's driver) |
| 13 | Line out on the M1 Plus | not determined | In the code (3.5 mm only); only the empty-jack refusal has been seen |
| 14 | USB audio out on the M1 Plus | not determined | Sonix's poll needs the Type-C class the M1 Plus lacks |
| 15 | Charging screen at a cabled power-on on the M1 Plus | not determined | The launcher and stock decide before Oasis starts |
| 16 | Password eye, Wi-Fi join fixes, `sonix-list`, held-card check, frame pacing and idle loop are on the M1 Plus only | 2 | D221, D222, D227, D209, D232, D234: reach the HiBys when `feature/m1plus-port` merges into `main` (with Sonix `m1plus-oasis` ef4bd79 as the engine pin) |

## B2. Between the HiBy-system players

| # | Difference | Class | Detail |
|---|---|---|---|
| 17 | ~~AP80 Pro Max lacks Sleeves, the six album orders, DAP sync, Sync with Oasis, Files' delete and move, the Mac share fix, quiet scans~~ | done | D235 merged them; on the player since `db5bf092`. Sleeves timed there on 2026-11-15 (D254); sync and the share fix not tried there |
| 18 | ~~Line out on the AP80 Pro Max only on `feature/ap80-line-out`~~ | done | D235: `main`'s line out with the AP80's row, 3.5 mm only; not yet tried on the player from `main` |
| 19 | The converter page is "Converter" on `main` (R1), "DAC" on the branches; R1's choices not saved at once on `main` | 2 | D180, D181: arrive with the same merge |
| 20 | ~~R3 Pro II has no converter page, and its pull-down gain buttons, Now Playing chip and three button actions lead nowhere~~ | done (D236, 2026-11-14) | D171 left it "no Converter page yet". Sonix already drives its board (High Gain, Digital Filter, `NOS_EN`, `DRE_EN`). Needs `lib_sonix.c`'s `dac()`/`set_dac()` to answer for the CS43198/HBC3000 board, the filter names, and the page pass at 720 |
| 21 | ~~R3 Pro II does not start Oasis by itself~~ | done | Its image, the R1's recipe, flashed on 2026-11-15 (D241, D242) |
| 22 | RS2 II has no Wi-Fi, Bluetooth, AirPlay, DLNA, Wi-Fi transfer | 1 | No radio |
| 23 | Fn slider (RS2 II only); no Previous key and no 4.4 mm socket (R1); volume wheel against buttons; second card slot (RS2 II) | 1 | Hardware; the R1's Play twice = Previous stands in (D167) |
| 24 | Line out on the 4.4 mm socket on the RS2 II only | 3 | As each stock firmware's output table has it (D193) |
| 25 | ~~Status light setting missing on the R1~~ | done (D279, 2026-11-19), tried on the R1 by its nodes | R1 has PWM red and blue LEDs; Oasis's switch only found `sgm31324-leds`. Its row now names them and Sonix's `led.c`, which already drove them, is set going; tested on the PC against a made-up `/sys/class/leds` |
| 26 | ~~Charge limit and 500 mA switches missing on the R3 Pro II~~ | done | Its charger is an MP2731, whose open driver keeps a limit itself (D238) and takes a charge current (D243); the slower charge is not tried on the player yet |
| 27 | ~~Charging screen at a cabled power-on missing on the AP80 Pro Max~~ | done | D250, 2026-11-15: Sonix's screen from `ap80-boot.sh`, with the player's own charge switches; Power off with the cable and the key held tried on the player |
| 28 | Radios on the AP80 Pro Max use HiBy's own stack and are handed back | 3 | D182, D183: no feature difference |
| 29 | Restart in SonixOS (R1, R3 Pro II) / in HiBy OS (AP80) / none (RS2 II) | 3 | Follows what is in each image (D134, D166, D186) |
| 30 | Verification is uneven: AirPlay, DLNA, receiver, AirPods untried anywhere; Bluetooth headphones untried on the AP80 Pro Max and M1 Plus; Files' delete/move, sync and Software update tried on the RS2 II only | 4 (testing, not code) | See the "untested" cells in Part A |

## B3. Gaps worth closing, ranked

1. ~~**Merge `feature/m1plus-port` into `main`**~~ Done (D235, 2026-11-14); every player runs the merged code.
2. ~~**R3 Pro II converter page and real gain**~~ (item 20): done, D236.
3. **Software update from the card on the M1 Plus** (item 4, small-medium). The only player that needs a computer to update.
4. **Small M1 Plus fixes in one pass** (items 3, 6, 7, 9; small each): Move/Rename in Wi-Fi transfer, a Restart-in-stock row, radio tiles at first, the boot logo row. The boot logo row is done (D252).
5. **Status light on the M1 Plus** (item 8, small-medium; the R1's is done, D279).
6. ~~**R3 Pro II image with Oasis at power-on**~~ (item 21): flashed on 2026-11-15 (D242).
7. ~~**AP80 Pro Max charging screen**~~ (item 27): done, D250.
8. **AirPlay and DLNA on the M1 Plus** (item 2, large) and **USB DAC mode on the M1 Plus** (item 1, large): worth deciding rather than doing; both are untested even where they exist.

## Could not determine

- Line out with a cable, USB audio out and the charging screen on the M1 Plus (items 13 to 15).
- Default values the engine owns (gapless, crossfade, replay gain mode): read from Sonix's config at run time, not set in Oasis's source.
- Whether AirPlay, DLNA and Wi-Fi transfer actually run on the AP80 Pro Max: its HiBy image has `shairport`, `dmrd` and `thttpd` (read from the unpacked stock image), so the rows show; none tried.
- Whether Boot logo, Screensaver and Vertical flip work on the M1 Plus's panel: rows show, not tried.
