# Oasis Core for Android (the Launcher): feature and setting inventory

Source: the Launcher, origin/main ef6ea16 (app code = e16117e, 0.1.44), read 2026-11-14. Settings rows from `ui/SettingsScreen.kt` and `ui/VolumeSettings.kt`, keys and defaults from `Prefs.kt`, places from `ui/Places.kt`, menus from `ui/Menus.kt` and the screens. What was checked on which player: `docs/DEVICES.md` and the README.

**State**: *verified* = seen working on at least one player (which, in Notes); *built* = in the code, unit-tested or emulator only; *partly* = built with a stated limit. Players: F20 = Surfans F20 Pro+, H10 = Hiiiman H10, DX = iBasso DX180, M3 = Shanling M3 Plus / Master, Fold = Galaxy Z Fold 7.

Settings tree: **Settings** → Music settings (Sound, Volume, Playback, Library → Library scan page, Lyrics, Browsing → Music page, Albums pages, Audiobooks and podcasts → Audiobooks, Podcasts pages) · Now Playing · Display · Home · Controls · Sync over Wi-Fi · Network player · Play from other apps · Connections (Shanling, iBasso only) · System.

## Part A: inventory

### Home

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Home (Settings > Home > Home style) | setting | Cover wall / List / Tiles; **Cover wall** | verified (F20, H10, DX) | `home_view`; D110 |
| Apps (Settings > Home > On Home) | setting | Apps as a section / Apps on Home; **Apps as a section** | built; the default in use on F20 | `home_layout`; hidden in Music player mode |
| Player card on Home | setting | on/off; **on** | verified (F20) | `player_card`; list and tiles views only |
| Playing album on Home | setting | on/off; **on** | verified (F20, H10, DX) | `playing_on_home`; look C, D121 |
| Wall movement | setting | on/off; **on** | verified (F20, H10, DX) | `album_drift`; drift one px per 80 ms (D121) and look A cover changes (D122) |
| Menu over the album | setting | Frosted / Darker see-through / Solid; **Frosted** | verified (F20) | `menu_over`; D123 to D125 |
| Cover wall look A: a cover changes | feature | fixed: every 5 s (3 s on a wide wall), 600 ms fade | built (emulator), wide on Fold | D122 said 15 s; changed 2026-11-13 |
| Look C stays after a pause | feature | fixed: 10 s; fades in 350 ms | verified (F20) | D121 |
| Customize Home | feature | drag by grip, tap hides. Places: Cover Wall (wide only), Music, Playlists, Albums, Artists, Audiobooks, Podcasts, Apps, Recent apps (F20 only), Files, Equalizer, Parametric EQ, Settings (never hidden), Now Playing. **Hidden at first: Equalizer, Parametric EQ** | built (emulator) | `home_order`, `home_hidden`; D64, D66, D84; `ui/Places.kt` |
| Pinned items | feature | apps, albums, artists, playlists, books, shows; reordered in Customize Home; hold on Home opens menu on Unpin | verified (F20) | `pins` |
| "Now Playing" row on Home | feature | last row while something is loaded | verified (F20) | |
| Pull down on Home | feature | opens Android's notifications and quick settings | verified (DX, emulator) | stands in for D11 |
| Home button in the page header | feature | on pages 2+ steps from Home; long press on a back arrow also goes Home | verified (F20, H10, M3) | user's pick over a pull-down |
| Wide screens (two panes) | feature | from 690 dp: menu 340 dp at left, pages beside; cover wall beside the menu; Cover Wall row | verified (Fold) | not on any DAP |
| "Make Oasis your home screen" row | feature | Home's first line until Oasis is home | built | hidden in Music player mode |
| Back | feature | Android's Back (edge swipe, key, header arrow), 240 ms slide; page does not follow the finger | verified (DX) | differs from D10, D36 |

### Browsing and library

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Music page (view) | setting | List / Tiles; **Tiles** | verified (F20) | `music_view`; also the header button |
| Categories (Customize Music) | feature | drag, hide. Albums, Cover Flow, Artists, Playlists, All tracks, Favorites, Up next, Audiobooks, Podcasts, Genres, Most played, History, Shuffle all, Files, Media servers, Library scan. **Hidden at first: Files** | built (emulator) | `music_order`, `music_hidden`; D64, D66 |
| Show category counts | setting | on/off; **on** | verified (H10) | `music_counts` |
| Albums (view; Settings > Home > Home style) | setting | List / Covers; **List** | verified (F20, DX) | `album_style` |
| Album order | setting | Year, oldest first / Year, newest first / A to Z / Z to A / Artist, A to Z / Artist, Z to A; **A to Z** | verified (F20) | `album_sort`; D50, D191; also the sort button on Albums |
| Show year | setting | on/off; **on** | verified (H10) | `album_year` |
| Detailed album pages | setting | on/off; **on** | verified (H10) | `album_detailed` |
| Show genre | setting | on/off; **on** (shown only with Detailed on) | verified (H10) | `album_genre` |
| Show track numbers | setting | on/off; **off** | verified (H10) | `track_numbers` |
| Multi-disc albums | setting | One list / Pick a disc; **One list** | verified (H10) | `disc_view`; Oasis Core's `disc_picker` |
| Album counts for artists | setting | on/off; **on** | verified (H10) | `artist_counts` |
| Ignore articles | setting | on/off; **on** | verified (DX) | `ignore_articles`; D116 |
| Name order (leading marks skipped) | feature | fixed | verified (DX) | D48 |
| Letter strip | feature | #, A to Z, dot; decades by year; lists of 30+ rows | verified (DX, F20) | D48, D50 |
| Albums, album page | feature | cover, title, artist, year / genre, format, Play album, tracks with disc headings, "⋯" per row | verified | D105 (playing item lit) |
| Artists, artist page | feature | cover per artist; albums as List or Cover Flow | verified (F20) | `flow_artist` (**List**); D190 |
| All tracks, Favorites, Genres, Most played, History, Shuffle all | feature | | verified (F20, H10) | D113 (a play = half the track or 4 min, min 30 s) |
| Album menu | feature | Play next, Add to queue, Pin/Unpin, Shuffle album, Add to playlist, Find Lyrics Online, View artist | verified | `ui/Menus.kt` |
| Track menu | feature | Play next, Add to queue, View album, Add/Remove favorites, Rate this track, Add to playlist, Find Lyrics Online, (in a playlist: Remove, Move up, Move down), View artist, format line | verified | |
| Artist menu | feature | Shuffle, Add to queue, Pin/Unpin, Add to playlist | verified | |
| Multi-select | feature | **none** | not built | firmware D154 to D158 has it |

### Cover Flow

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Cover Flow section in Music | feature | after Albums; hideable in Customize Music | verified (F20, M3, H10) | D190; `ui/CoverFlow.kt`, ported from `flow.c` |
| Artist page: List / Cover Flow | setting | **List**; one choice for every artist | verified (emulator, F20 partly) | `flow_artist` |
| Look | feature | fixed: side covers 76°, reflection 0.42, shade, letter/decade pill | verified (F20) | D190 numbers |
| Drag, throw, tap side cover, tap middle = track card, hold = album menu | feature | fixed | verified (F20) | |
| Wheel: turn moves, press turns the cover, card rows lit | feature | F20 only | verified (F20) | |
| Covers made ahead on first open | feature | two sizes per album | verified (F20) | |
| Cover Flow settings of its own | setting | **none** (follows Album order) | n/a | |

### Now Playing

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Regular Now Playing | feature | album colour, cover, title, heart, artist / album, bar, signal pill, shuffle, previous, play, next, repeat, "n of m" | verified (all) | D66 |
| Immersive Now Playing | setting | on/off; **off** | verified (F20) | `immersive`; D174 |
| Bottom player bar | setting | on/off; **on** | verified | `player_bar`; Settings > Now Playing (its only row) |
| Signal path pill and sheet | feature | format; EQ ON, BALANCE, CROSSFADE, RESAMPLED TO n, DIRECT, USB DAC, TO <player>; sheet: Play on, File, Sent to, Going to, Volume | verified (F20, H10, M3, DX) | `player/OutputPath.kt`; "Sent intact" only in the sheet |
| Lyrics button and page | feature | timed line lit, tap to seek; sources below | verified (H10 looked at) | D81 |
| "⋯" track menu | feature | as the track menu, with Rate this track | verified (H10) | |
| Up next card / slim line | feature | card, or a line on short screens | verified (F20) | |
| Play on (speaker button) | feature | shown once a network player answers | verified (Fold, H10) | `ui/PlayOn.kt` |
| Swipe up from the bar, pull down to leave | feature | | verified (DX, F20) | D66 |
| Swipe the cover or the bar for next / previous | feature | | verified | D128, D129 |
| Previous / next: press skips, hold winds | feature | | verified (F20, H10) | |
| Shuffle | feature | on/off; current track first, new order each time | verified (DX) | |
| Repeat | feature | off / all / one | built | no setting |
| Speech player (books, episodes) | feature | skips, speed, sleep timer, chapter/part or time left, Chapters and Parts | verified (emulator); chapters built | D67, D68 |

### Up next and queue

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Up next page | feature | from the playing track; "n tracks"; Clear upcoming; row menu: Play now, Play next, Remove, View album, View artist | verified (F20, H10) | |
| Up next from Now Playing's right edge | feature | opens at 48 px or a flick | verified (F20) | D23, D24 |
| Play next / Add to queue | feature | in track, album, artist, playlist, episode menus | verified | |
| Queue comes back after a restart | feature | saved on change; place every 15 s | verified (DX, H10) | |
| Play button starts a stopped player | feature | with the saved queue | verified (DX, F20, H10) | |
| Reorder Up next by dragging | feature | **none** | not built | |
| Up next as a Music category | feature | shown at first | built | |

### Playlists and ratings

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Playlists: New, Add to playlist, Play, Shuffle, Add to queue, Rename, Delete, Pin | feature | adds only what is not there | verified (emulator, H10) | D30, D41, D128 |
| Playlist order | setting | Name A to Z / Z to A, Made newest / oldest, Changed newest / oldest, Manual; **Name, A to Z** | verified (emulator) | `playlist_sort`; D32 |
| Drag tracks and playlists by a grip | feature | own playlists; Manual order | verified (emulator) | D64 |
| M3U / M3U8 import | feature | read-only at each scan | verified (H10) | |
| Make an editable copy | feature | imported and smart playlists | built | |
| Keep M3U files in step | setting | on/off; **on**, works only with All files access | verified (H10) | `playlist_files`; D154 |
| Favorites | feature | heart in Now Playing, track menu, Music > Favorites | verified | |
| Ratings (1 to 5 stars, No rating) | feature | track menu, Now Playing menu, Up next row | built; menu seen on H10 | `ui/Ratings.kt`; from the Mac |
| Smart playlists | feature | rules (15 fields), All/Any, 8 orders, Limit 10 to 1,000 | built; editor seen on H10 | `library/SmartRules.kt`; from the Mac |

### Audiobooks and podcasts

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Audiobooks: All, Authors, Series, Finished | feature | books from an Audiobooks folder, .m4b or Android's flag | built (emulator; authors/series JVM tests only) | D67 |
| Book page | feature | where the listener is, Resume/Play/Play again, summary, chapters, parts; mark finished, start over, pin | built | |
| Chapters (M4B/M4A, MP3 CHAP, Vorbis) | feature | books only | built (JVM tests) | from the Mac; not for podcasts |
| Podcasts | feature | a folder per show; Continue; New / time left / Played; Mark all played | built (emulator) | D68 |
| Audiobooks: Skip back | setting | 10/15/30/45/60 s; **30** | built | `book_back` |
| Audiobooks: Skip ahead | setting | 10/15/30/45/60 s; **30** | built | `book_ahead` |
| Podcasts: Skip back | setting | 10/15/30/45/60 s; **15** | built | `podcast_back` |
| Podcasts: Skip ahead | setting | 10/15/30/45/60 s; **30** | built | `podcast_ahead` |
| Rewind after a pause | setting | Off/3/5/10 s; **5** (one setting for both) | built | `resume_rewind` |
| Speed | setting (in Now Playing) | 0.75/1/1.25/1.5/1.75/2×; **1×**, each kind its own | built (1.5× measured on emulator) | `book_speed`, `podcast_speed` |
| Sleep timer | feature (in Now Playing) | Off, 15/30/45/60 min, End of chapter, End of the part / episode | built | speech only |

### Playback

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Gapless | feature | always on; **no switch** | verified (H10, by log) | Media3; firmware has a switch |
| Crossfade | setting | Off/1/2/3/5/8/12 s; **Off**; disabled with Bit-perfect | built (log on emulator; not heard) | `crossfade`; D168 |
| Replay gain | setting | Off / Track / Album; **Off**; disabled with Bit-perfect | built | `replay_gain`; no preamp or scan setting |
| Resume where you left off | setting | on/off; **on** | verified (DX) | `resume_position`; D168 |
| Albums play in order | setting | on/off; **on** | verified (H10) | `albums_in_order` |
| Stay paused when skipping | setting | on/off; **on** | verified (H10) | `skip_stays_paused` |
| Shuffle, repeat | feature | see Now Playing | verified | |
| Sleep timer for music | feature | **none** | not built | speech only |
| Speed for music | feature | **none** | not built | |
| Volume at start | setting | **none** | left out | Android owns the volume |
| Headphones back in: play on | feature | within 15 min, only if unplugging paused it | verified (F20) | |
| Play counting | feature | half the track or 4 min, min 30 s | built | D113 |

### Sound and output

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Bit-perfect | setting | on/off; **on** | verified (DX, M3, F20, H10) | `bit_perfect`; keeps EQ, Replay gain, balance, Crossfade off |
| Direct output | setting | on/off; **on on Surfans and Blueshark firmware, else off** | verified (F20, H10) | `direct_output`; native DIRECT track, `cpp/direct.cpp` |
| USB DAC bit-perfect | setting | on/off; **on** | partly: verified by log on F20; not heard; UAC2 only | `usb_dac`; own driver, `cpp/usb.cpp` |
| Equalizer | setting | on/off, 10 bands 31 Hz to 16 kHz, ±12 dB; presets Flat, Bass boost, Treble boost, Vocal, Rock, Pop, Jazz, Classical, Loudness, own; **off, Flat** | verified (DX; 24-bit on Fold, H10) | `eq_on`, `eq_gains`, `eq_preset`; D78 |
| Parametric EQ | setting | on/off, 10 filters (peak, shelves, passes), pre-gain, presets, AutoEq / APO import; **off** | built (DX page; JVM tests) | `peq_on`, `peq_text`, `peq_preset`; D79 |
| Equalizer / Parametric EQ on Home | feature | hidden at first; say On or Off | built | D84 |
| Signal path (Settings row) | feature | opens the sheet while something is loaded | verified | |
| Volume limit, <output in use> | setting | None / 90…20 %; **None** | built; rows seen on H10 | `volume_limits`; from the Mac |
| Volume limit, other outputs | setting | None / 90…20 %; **None** | built | |
| Channel balance | setting | on/off + slider + Back to the centre; **off, centre**; disabled with Bit-perfect | built (JVM tests) | `balance_on`, `balance` |
| Own FLAC (C++) and MP3 decoders | feature | Android's as fallback; AAC, ALAC via Android | verified (DX, H10) | |
| Output at each file's own rate, 32-bit float | feature | fixed | verified (DX, M3, F20, H10) | |
| DSD | feature | **none** | not built | |
| MSEB | feature | **none** | not built | |
| DAC filters, gain, DRE | setting | **none** (the maker's own apps) | not built | |
| Line out | setting | **none** (only a volume-limit key where Android reports one) | not built | firmware D193 |
| Player as a USB DAC / Bluetooth receiver | feature | only the maker rows under Connectivity | partly | |

### Connectivity

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Network player (Play on) | setting | This player / each DLNA player found / Look again; **This player**, not remembered when the player ends | verified (Fold, with a Fosi S3) | `network/`; from the Mac |
| Send | setting | As the file is / As Oasis plays it; **As the file is** | verified file; processed built | `network_processed` |
| Network player's page | feature | Model, Volume limit, Gapless, Formats it lists, Address | verified (Fold) | |
| Volume limit (network player) | setting | None / 90…20 %; **None** | built | `dlna:<UDN>` |
| Play from other apps | setting | on/off; **off** | verified (Fold, from a PC) | `receiver_on`; DLNA renderer |
| Media servers (Music) | feature | browse DLNA servers, play, pass on to a network player | verified (Fold, Plex) | `network/ContentDirectory.kt` |
| Connections: USB DAC mode (Shanling) | feature | opens Shanling's page | verified (M3 Plus) | `apps/PlayerModes.kt` |
| Connections: Bluetooth receiver (Shanling) | feature | opens Quick Settings | verified (M3 Plus) | |
| Connections: USB DAC (iBasso) | feature | opens Mango Player | verified (DX) | |
| Connections: Bluetooth DAC (iBasso) | feature | asks, then opens iBasso's page | partly: asked, never turned on | |
| Wi-Fi and Bluetooth settings | setting | **none in the app** (Android's) | n/a | |
| AirPlay | feature | **none** | not built | |
| Wi-Fi file transfer page | feature | **none** (sync only) | not built | firmware D227 |

### Sync with a computer

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Sync over Wi-Fi | setting | on/off; **off**; needs All files access | verified (F20, H10 with the Mac) | `sync_on`; Mac's sync-spec/WIFI.md format 1 |
| Storage | setting | the player's own / card; **player** | verified (F20, H10 serve cards) | `sync_storage` |
| Music folder | setting | a top folder; **Music** | verified | `sync_music_folder` |
| Playlist folder | setting | a top folder; **Playlists** | verified | `sync_playlist_folder` |
| Sync now | feature | asks the paired computer | built (no computer answered yet) | |
| Sync on the charger | setting | on/off; **off** | built | `sync_on_charger` |
| Paired computers | feature | Disconnect / Reconnect / Forget | pairing verified; Disconnect built | |
| Pairing prompt | feature | six digits, sheet and notice | verified (F20, H10) | |
| Progress banner and notice | feature | stages, plan, Waiting | verified (H10 first banner; stages emulator) | |
| What syncs | feature | music, playlists (M3U8), plays, favourites, ratings, book and episode places | verified but ratings | |
| Sync over a cable / card shared with a computer | feature | **none** (Android's USB file transfer) | n/a | firmware D223, D224 |

### Library management

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Scan the library | feature | reads changed files, 4 at a time | verified (all DAPs) | Settings > Music settings > Library scan |
| Read every file again | feature | | verified (DX) | |
| Music access | setting (Android) | Allowed / Not yet | verified | |
| All files access | setting (Android) | Allowed / Not yet; **not asked at install** | verified (F20, H10) | Files, .lrc lyrics, M3U files, sync |
| Folders | feature | leave a folder out, bring it back, Read again | built; page seen on H10 | `left_out_folders`; from the Mac |
| Statistics | feature | counts, formats, rates, depths, missing files | verified (H10) | from the Mac |
| Duplicates | feature | list only, nothing deleted | verified (H10) | from the Mac |
| Find Missing Lyrics (+ Stop) | feature | LRCLIB | built | `library/LyricsWork.kt`; from the Mac |
| Keep lyrics found | setting | In Oasis / As .lrc files; **In Oasis** | built | `lyrics_keep` |
| Find Lyrics Online | feature | track, album, playlist menus; lyrics page; Remove these lyrics | built; menu seen on H10 | |
| Lyrics sources | feature | kept in Oasis, .lrc beside, tags (FLAC, ID3 SYLT/USLT), .txt | built (emulator) | D81 |
| Own tag readers | feature | FLAC, ID3, MP4 and Vorbis chapters and series | verified (DX: FLAC, MP3) | |
| Tag editing | feature | **none** | not built | |
| Backup and restore of settings | feature | **none** | not built | firmware D148 to D153 |
| Replay gain scan / tagging | feature | **none** (reads tags only) | not built | |

### Appearance

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Theme | setting | Automatic / Oasis Core / Day / Night; **Oasis Core** | verified | `theme`; Oasis Core's colours |
| App icons | setting | Original / Accent; **Original** | built | `icon_style`; launcher only |
| Accent colour | setting | **none** (fixed per theme) | not built | |
| Text or control size ("Larger controls") | setting | **none** (scaled by screen class) | not built | firmware D145 |
| Language | setting | **none**: English, words in the code | not built | firmware has language files |
| Motion | feature | fixed timings; only Wall movement switches | n/a | |
| Screen classes | feature | 320x320, 480x640, phone, wide (690 dp+) | verified but 320x320 (emulator only) | |

### System

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Use Oasis as | setting | Home screen / Music player; asked at first open | verified (emulator, Fold) | `use_as`; user, 2026-11-13 |
| Home app | setting (Android) | Oasis Core / Another app | verified (F20, H10, DX) | hidden in Music player mode |
| Version | feature | `0.1.<commits> (<commit>)` | verified | |
| Software update | feature | **none** | left out (user) | |
| Screensaver | setting | Off / Album art / Pictures; **Off** | verified (DX, Album art); Pictures built | `screensaver`; D118 |
| Show it now | feature | | built | |
| Wheel moves through menus | setting | on/off; **on**; F20 Pro and Pro+ only | verified (F20) | `wheel_scrolls` |
| Holding the press | setting | Back / The item's menu; **Back**; Pro+ only | verified (F20) | `wheel_hold` |
| Double press opens Recent apps | setting | on/off; **on**; Pro+ only | partly: inside Oasis only on Android 12 | `wheel_double_recent` |
| Learn the wheel | feature | records down, up, press keys | built | `key_next`, `key_prev`, `key_click` |
| Wheel hold timing | feature | fixed: back at 0.6 s, then every 0.8 s from 1.8 s | built (not confirmed by hand) | user's pick |
| Buttons follow the app in front | setting (Android accessibility) | on/off; **off** | verified (F20) | `FrontKeysService`; no key filter on Android 12 |
| Reach every music app | setting (Android notification access) | Allowed / Not yet; **not yet** | verified (F20) | `SessionsListener` |
| Apps page | feature | list or tiles; menu: Pin, App info, Uninstall, the app's shortcuts | verified (F20) | `apps_view` (**List**) |
| Recent apps | feature | cards; Close, Close all, App info; F20 Pro+ only | verified (F20) | needs Usage access |
| Also show closed apps | setting | None / 2 / 3; **None** | verified (F20) | `switcher_recent` |
| Standby, clock, backlight, status line | setting | **none** (Android's) | n/a | |

### Search

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Search | feature | apps, artists, albums, tracks; a card of three per kind, Show all, clear button | verified (F20, DX) | `ui/AppsScreen.kt`; no playlists, genres, books or episodes |
| Typing narrows smart-playlist value pages | feature | | built | |

### Files

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Files | feature | storage and cards as folders; a track plays with its folder; text and pictures open | built (emulator); list seen on H10 | D82; hidden in Music at first |
| Without All files access | feature | a tree of the library's folders | built | |
| Delete, move, rename | feature | **none**: read-only | not built | firmware D229 |

## Part B

### 1. Taken from the firmware, and where it knowingly differs

- **Taken, with their D-numbers**: Home's views and cover wall (D110, D121 to D125), Customize Home/Music and grips (D64, D66), name order and letter strip (D48, D116), album orders (D50, D191), Cover Flow (D190), playlists and their sorts (D30, D32, D41, D128), M3U files in step (D154), audiobooks and podcasts (D67, D68), lyrics page (D81), Files (D82), equalizers and their Home rows (D78, D79, D84), playing item lit (D105), play counting (D113), screensaver (D118), Up next from the edge (D23, D24), cover swipe (D128, D129), Crossfade and Resume (D168), Immersive Now Playing (D174), its icons (D169); Settings laid out as the HiBy build.
- **Differs on purpose**: Android's shade for the pull-down (D11); Back does not follow the finger (D10, D36); no Gapless switch; no Volume at start; no radio tiles (D167, D173), Android has them; wall cover change 5 s, not D122's 15 s; Home button in the header, not the pull-down; D171, D172 HiBy-only, not taken; Files is read-only.

### 2. Only this app has

- Launcher role: Use Oasis as, Home app, Apps page and app menu, App icons, apps on Home, app pins, apps in search.
- Recent apps (F20 Pro+), wheel double press, Learn the wheel, Buttons follow the app in front, Reach every music app.
- Direct output (native DIRECT track) and USB DAC bit-perfect (own UAC2 driver); in-app FLAC and MP3 decoders; the signal path sheet's Android lines.
- Maker modes: Shanling USB DAC mode and Bluetooth receiver, iBasso USB DAC and Bluetooth DAC.
- Wide-screen two-pane layout; Day/Night by Android's dark mode (Automatic).
- Per-kind speed for books and podcasts with Android's speed change; Android permissions rows (Music access, All files access).

### 3. Known to be missing here

From the firmware: multi-select (D154 to D158); settings backup (D148 to D153); line out (D193); DSD output and DRE (the D167 to D170 round); larger controls (D145); languages; the Gapless switch and Volume at start; Files delete and move (D229); sharing the card with a computer and cable sync (D223, D224); Wi-Fi transfer page (D227); its own Wi-Fi, Bluetooth, standby and DAC pages (Android's or the maker's here).

From the Mac: software update (left out by the user); lyrics written into tags; podcast chapters; WAV sent in place of a format a network player can't take (dropped on both).

Not in this app at all: MSEB, AirPlay, DSD playback, tag editing, Replay gain scanning or preamp, a sleep timer or speed for music, dragging Up next into order, accent colour choice, search over playlists, genres, books and episodes.

## Could not determine from this repository

- What exactly the firmware's D146, D148 to D153, D156 to D166 and D167's "Play twice" cover; named above only where the launcher's README or notes name them.
- Whether Repeat one/all and the Pictures screensaver were ever tried on a player (no record).
- Which of the Mac's features exist beyond those the launcher's README names as ported.
