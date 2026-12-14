# Oasis Core for Mac (the Player): feature and setting inventory

Source: the Mac app, origin/main 8fb9eb2 (2026-11-14). Read from the Swift source (`Prefs.swift`, the
Settings pages, `OasisApp.swift` menus, `DeviceViews.swift`, `SyncSpec.swift`), with README, DESIGN.md and ROADMAP.md
for state.

**State:** used = in the main app, nothing says untried. built = in the code, but the roadmap says not yet tried live
or with a player. beta = README still labels it beta (in the main app since 2026-11-12). partly = part is missing.
**Paths:** `S/` = `Sources/OasisMac/`, `K/` = `Sources/OasisKit/`. Settings page names are as shown in the app.

# Part A. Inventory

## Home

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Home view | setting | Cover wall / Pins and recently added; default Pins | used | `homeView`; Settings › Home, sidebar and Music. `S/UI/Pages/HomePage.swift`. D102, D110, D121, D122 |
| Wall movement | setting | on/off; on (cover wall only) | used | `wallMovement`. Playing album drifts; covers change. D122 |
| Behind Home's panel | setting | Glass over the art / Solid; Glass (cover wall only) | used | `wallMenu`. D110, D123 |
| Player card | setting | on/off; off | used | `homePlayerCard`. D04 |
| Pins as tiles | setting | on/off (off lists them); on | used | `pinsAsTiles` |
| Pins (order, remove) | setting | drag to order, remove | used | Albums, artists, playlists, books, shows pin to Home. D66 |
| Recently added on Home | feature | — | used | In Home's panel |
| Places on Home | setting | Tiles / List; List (only with sidebar hidden and Home = Pins) | used | `homePlacesLayout` |
| Covers change | setting | Automatic (3 s, 5 s in one column), 1, 2, 3, 5, 10, 15 s; Automatic | used | `wallSwapEvery`. Firmware D122 was 15 s; 3 s at the user's word 2026-11-13 (D228 in the firmware) |
| Three covers change at a time; cover under pointer never changes | feature | — | used | d81b42b, ba31074 |
| Wall fades back 10 s after pause | feature | — | used | D122 |
| Fullscreen Cover Wall | feature | View menu, ⌥⌘F | used | `S/UI/Pages/FullCoverWall.swift` |
| Player on the Fullscreen Cover Wall | setting | Static / Moving / Off; Static | used | `wallPlayer`, `wallPlayerSpot` (dragged place kept) |
| Low Power Mode: walls every 10 s at most, drift held | feature | automatic | used | d0588f3 |

## Browsing and library

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Sidebar | setting | Show the sidebar on/off (⌃⌘S); on | used | `sidebarVisible`. Also Settings › Window › Sidebar |
| Sidebar › Places | setting | Order and show/hide each. Default order: Music, Albums, Cover Flow, Artists, Playlists, All tracks, Favorites, Genres, Most played, History, Shuffle all, Audiobooks, Podcasts, Library scan, All artists, Up next, Files, Equalizer, Parametric EQ. Hidden by default: All artists, Up next, Files, Equalizer, Parametric EQ | used | `sidebarPlaces`, `sidebarHidden`. 6c10967 |
| Sidebar sections fold (Pinned, Playlists, Devices) | setting | each folded or not; open | used | `pinsCollapsed`, `playlistsCollapsed`, `devicesCollapsed`, `closedFolders` |
| Music page layout | setting | Tiles / List; Tiles | used | `musicLayout`. D08 |
| Music page › Categories | setting | Order and show/hide. Default: Albums, Cover Flow, Artists, Playlists, All tracks, Favorites, Up next, Genres, Most played, History, All artists, Shuffle all, Audiobooks, Podcasts, Files, Library scan. Hidden: All artists, Files | used | `musicCategories`, `musicHidden` |
| Show counts | setting | on/off; on | used | `showCounts`. Settings › Browsing › Lists. D08 |
| Albums (browser: list left, album page right) | feature | — | used | Since 67ec07f. `S/UI/Pages/Browser.swift` |
| Album order | setting | Year oldest first / Year newest first / A to Z / Z to A / Artist A to Z / Artist Z to A / Recently added; Year oldest first | used | `albumOrder`. D23, D191 |
| Show year | setting | on/off; on | used | `showYear` |
| Letter strip / decade strip | feature | — | used | D48, D50 |
| Detailed album pages | setting | on/off; on | used | `detailedAlbums`. D98 |
| Show genre | setting | on/off; on (with Detailed) | used | `showGenre` |
| Show track numbers | setting | on/off; on | used | `showTrackNumbers` |
| Albums of more than one disc | setting | One list / Pick a disc; One list | used | `multiDisc`. D46, D47 |
| Artists and All artists (browsers) | feature | — | used | All artists includes guests. D113 |
| Album counts for artists | setting | on/off; on | used | `artistAlbumCounts` |
| Tracks on artist pages | setting | on/off; off | used | `artistTracks` |
| Albums open in place | setting | on/off; off | used | `albumsInPlace`. Mac addition (as iTunes 11) |
| Genres (browser) | feature | — | used | |
| All tracks, column-name sorting | feature | Title, Artist, Album, Year, Time, plays, rating, added | used | `trackOrder` default Artist |
| Track list columns | setting | Album, Year, Genre, Composer, Format, Rate, Bits, Bitrate, Rating, Plays, Added, Size; default Album, Year, Format | used | `trackColumns`. Mac addition |
| Column widths | setting | drag; "Usual column widths" | used | `trackColumnWidths` |
| Track page filter | feature | words + quality (lossless, hi-res, DSD, lossy) | used | Mac addition |
| Favorites, Most played, History, Shuffle all | feature | — | used | |
| Play counts | feature | half the track or 4 min, never under 30 s | used | D113 |
| What is playing lit in every list | feature | — | used | D105 |
| Choosing several (tracks, albums, artists, playlists) | feature | ⌘/⇧-click, Select, ⌘A; bar: Play, Play next, Add to queue, To playlist, Favorite, Remove, Delete | built | D155. Roadmap: ⌘-clicking albums and artists not yet tried live |
| Item sheet ("⋯") and right-click menus | feature | Play, Play next, Add to Up next, Add to playlist, Go to album/artist, Favorite, Pin, Details, Edit info, Find lyrics/details online, Send to, Show in Finder | used | D31 |
| Keyboard ring, type to jump, Tab to sidebar | feature | — | used | `S/UI/Keyboard.swift` |
| Back / Forward history, clickable path | feature | ⌘[ ⌘], mouse side buttons, two-finger swipe, ⇧⌘↑ | used | D10, D36 |

## Cover Flow

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Cover Flow (own place, ⌘7), real 3D with reflections, tracks below | feature | swipe, wheel, drag, ← → (⇧ ×10), Return opens, ⌥Return plays | used | `S/UI/Pages/CoverFlow.swift`. D190 |
| Cover Flow order | setting | the seven album orders; Artist A to Z | used | `coverFlowOrder`. D191 |
| Cover Flow on artist pages | setting | on/off; off | used | `coverFlowOnArtistPages` |
| Immersive Cover Flow | setting | on/off; off | used | `immersiveCoverFlow`. D192 |

## Now Playing

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Now Playing (cover, titles, heart, seek bar, signal-path pill, five buttons) | feature | ⌘P; side by side in wide windows | used | `S/UI/NowPlaying.swift` |
| Artwork background | setting | on/off; on | used | `artworkBackdrop`. Settings › Window |
| Immersive Now Playing | setting | on/off; off | used | `immersive` |
| Next track on Now Playing | setting | on/off; on | used | `nextTrackOnNowPlaying`. D24 |
| Album colour | setting | on/off; on | used | `albumColor`. D96 |
| Use track artist on Now Playing | setting | on/off; on | used | `useTrackArtist`. Settings › Organize. D116 |
| Lyrics panel (timed, click a line to seek) | feature | ⌘L | used | D81 |
| Chapters panel and chapter between the times | feature | — | built | D67. Roadmap: M4B chapters not yet tried live |
| "⋯" menu | feature | Sleep timer, Go to album, Go to artist, Add to playlist, Signal path, Details, Show in Finder | used | |
| Swipe / drag cover to skip, cover slides | feature | — | used | D129 |
| Bottom player | setting | on/off; on | used | `bottomPlayer`. Three-part bar: track, transport + seek, format/Lyrics/Up next/volume |
| Volume with level number and Mute | feature | ⌘↑ ⌘↓, ⌥⌘↓ | used | 930b491 |

## Up next and queue

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Up next drawer over any page | feature | ⌘U; drop tracks on it | used | Mac form of D24 |
| Up next panel beside Now Playing | feature | — | used | |
| Reorder by dragging, Clear upcoming | feature | — | used | |
| Row menu | feature | Play now, Play next, Remove from Up next, Go to album, Go to artist | used | |
| Save the queue as a playlist | feature | — | used | c1ba6cc |
| Play next / Add to Up next everywhere | feature | — | used | |
| Queue and position restored | feature | see Resume | used | D28 |

## Playlists and ratings

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Playlists (make, rename, delete, reorder by grips) | feature | ⌘N | used | |
| Playlist order | setting | Name A to Z / Z to A, Created newest / oldest, Modified newest / oldest, Manual; Name A to Z | used | `playlistOrder`. D32 |
| Playlist folders | feature | ⇧⌘N; drag onto folder | used | Mac addition |
| Smart playlists | feature | Fields: title, artist, album artist, album, genre, composer, year, plays, rating, favorite, last played, date added, duration, format. Any/all, limit, sort. ⌥⌘N | used | Mac addition |
| Keep M3U files in step | setting | on/off; off. Folder chosen | used | `m3uSync`, `m3uFolder`. D154 |
| Import playlists… / Export every playlist… | feature | File menu and Settings › Library | used | D154 |
| Export M3U (one playlist) | feature | — | used | |
| Star ratings | feature | Rating column, track menu, ⌥1–⌥5, ⌥0 | used | Sort and smart-playlist field. Come back from players in DAP sync |
| Favorites (heart) | feature | — | used | |
| Add to playlist adds only what isn't there | feature | — | used | D31 |

## Audiobooks and podcasts

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Audiobooks (All, Authors, Series, Finished; Continue; parts; chapters) | feature | `Audiobooks` folder or `.m4b` | used | D67. `S/UI/Pages/MorePages.swift` |
| Audiobooks › Skip back | setting | 10 s / 15 s / 30 s / 1 min; 30 s | used | `bookSkipBack` |
| Audiobooks › Skip ahead | setting | same; 30 s | used | `bookSkipAhead` |
| Audiobooks › Rewind after a pause | setting | on/off; on (5 s back) | used | `bookRewind` |
| Audiobooks › Speed | setting | 0.75×, 1×, 1.25×, 1.5×, 1.75×, 2×; 1× | used | `bookSpeed` |
| Podcasts (Continue, Shows, Latest; Play latest; Mark all played/new; Start over) | feature | `Podcasts` folder, one per show | used | D68 |
| Podcasts › Skip back | setting | 10/15/30 s, 1 min; 15 s | used | `podcastSkipBack` |
| Podcasts › Skip ahead | setting | same; 30 s | used | `podcastSkipAhead` |
| Podcasts › Rewind after a pause | setting | on/off; on | used | `podcastRewind` |
| Podcasts › Speed | setting | 0.75×–2×; 1× | used | `podcastSpeed` |
| Places kept for books and episodes | feature | — | used | Sync both ways with Oasis Core players |
| Books and shows pinned to Home | feature | — | used | |

## Playback

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Albums play in order | setting | on/off; on | used | `albumsPlayInOrder`. Settings › Playback |
| Stay paused when skipping | setting | on/off; on | used | `stayPausedWhenSkipping` |
| Resume where you left off | setting | on/off; on | used | `resume`. D28 |
| Gapless playback | setting | on/off; on | used | `gapless` |
| Crossfade | setting | Off, 1, 2, 3, 5, 8, 12 s; Off | used | `crossfade`. Turns Bit-perfect off |
| Shuffle | feature | on/off (⌘S); current track first, new order each time | used | |
| Repeat | feature | Off / All / One (⌘R) | used | |
| Shuffle all | feature | Controls menu, place, quick tile | used | |
| Replay gain | setting | Off / Track / Album / Track when shuffled; Off | used | `replayGain`. D114. Turns Bit-perfect off |
| Replay gain › Pre-amp | setting | −12 to +12 dB, 0.5 steps; 0 | used | `replayGainPreamp` |
| Sleep timer | feature | Off, 15, 30, 45, 60 min, End of track, End of chapter | used | D114, D67. Not kept as a setting |
| Speed (books and podcasts only) | setting | see above | used | No speed for music |
| Media keys, Control Center, AirPods | feature | — | used | Now Playing info |

## Sound and output

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Bit-perfect | setting | on/off; on | used | `bitPerfect`. Settings › Sound › Output. `S/Audio/AudioEngine.swift` |
| Exclusive access (hog mode) | setting | on/off; off | used | `exclusive`. Chosen device only |
| Silence when the rate changes | setting | None, 0.15, 0.3, 0.6, 1, 2 s; 0.3 s | used | `rateSwitchPause` |
| Output device | setting | System output, or any Core Audio output; System output | used | `outputDeviceUID`. Goes back to it when replugged |
| USB DACs (rate and deepest integer format per file, hardware volume) | feature | 44.1–384 kHz as offered | used | Tested on MUSE HiFi M7 |
| Signal path (pill and popover) | feature | BIT-PERFECT / EQ ON / what changes the sound | used | D55 idea carried |
| DSD output | setting | PCM 176.4 kHz / PCM 88.2 kHz / DoP; PCM 176.4 | used | `dsdOutput` |
| Level of converted DSD | setting | 0 / +3 / +6 dB; 0 | used | `dsdGain` (PCM only) |
| DST and SACD ISO decoding | feature | — | partly | Not yet checked with a commercial disc |
| Equalizer (10 bands, 31 Hz–16 kHz, ±12 dB) | setting | on/off; off. Presets: Flat, Bass boost, Treble boost, Vocal, Rock, Pop, Jazz, Classical, Loudness, your own (rename, delete) | used | `eqOn`, `eqBands`, `eqPreset`, `eqCustom`. D78 |
| Parametric EQ | setting | on/off; off. Up to 20 filters (peak, low/high shelf, low/high pass), pre-gain, presets, AutoEq / Equalizer APO import and export | used | `peqOn`, `peqFilters`, `peqPreGain`, `peqPresets`. D79. Own biquads |
| EQ with Bit-perfect on | feature | device stays at file's rate | used | Mac change to D78/D79 |
| MSEB | — | none | — | Left out on purpose |
| Channel balance | setting | switch on/off (on), slider L–R (centre), Back to the centre | used | `balanceOn`, `balance`. Works with Bit-perfect off |
| Volume limit, this device | setting | 20–100% (None); None | built | `deviceVolumeLimits`. D114. Roadmap: not tried on a real USB DAC |
| Volume limit, other devices | setting | 20–100%; None | used | `volumeLimit` |
| Volume at start | setting | Where it was left, 10–50%; Where it was left | built | `volumeAtStart`. D168. Not yet tried live |
| Gain, DAC filters, Darwin, NOS, DRE, line out | — | none | — | Player hardware, left out |
| Output rests after 15 s paused | feature | automatic | used | d0588f3 |

## Connectivity

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Network players (DLNA / UPnP AV sending) › Play to | setting | This Mac, or a player found; This Mac | beta | `networkPlayer`. `S/Network/`. Tried with Fosi S3 |
| Send the music | setting | As the file is / As Oasis plays it (24-bit WAV, replay gain + EQs); As the file is | beta | `networkSend`. Unsupported or refused files skipped, never WAV (f9f28c0) |
| Look for players | feature | SSDP | beta | |
| Gapless to network players | feature | SetNextAVTransportURI 20 s ahead | beta | Where the player allows |
| Network player's own volume, mute, volume limit; follows the player | feature | — | beta | |
| AirPlay | feature | as a macOS output device | used | No AirPlay code of Oasis's own |
| DLNA receiver (Mac as streamer) | — | none | — | On hold (roadmap) |
| Media servers (browse DLNA servers) | — | none | — | On hold |
| Share the library (DLNA server) | — | none | — | On hold |
| Bluetooth | feature | as a macOS output device | used | Nothing of Oasis's own |

## Sync with players

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Devices in the sidebar (drives, cards, Wi-Fi and MTP players) | feature | — | beta | `S/Sync/Devices.swift`, `DeviceViews.swift` |
| Device page tabs: Library, Files, Sync / Set Up | feature | — | beta | b83f300. Library: play from device, Copy to Library |
| What are you syncing to? | setting | HiBy OS, MTouch OS, SnowSky OS, Android, Oasis Core firmware, Oasis Core Launcher, Just a card (several allowed); name; model | beta | `sync-spec/profiles`. All "to check" but the firmware's |
| Sync Now, summary first, Stop | feature | — | beta | |
| Undo Last Sync | feature | — | beta | Last three syncs kept on the card |
| Recent syncs | feature | — | beta | |
| Checking playlists (test playlist) | feature | for non-Oasis players | built | Not recorded as tried on a player |
| Copy music to it | setting | on/off; on | beta | `copyMusic`. Off: only playlists, plays, favorites, places |
| All music | setting | on/off; on | beta | `everything` |
| Every playlist as a playlist file | setting | on/off; on | beta | `allPlaylists` |
| Favorites | setting | on/off; off | beta | |
| Audiobooks / Podcasts | setting | on/off each; off | beta | |
| Playlists, Artists, Albums, Genres pick lists | setting | tick, with search; none | beta | |
| Fill the rest (Autofill) | setting | on/off; off. Fill it with: what you play most / random. Leave free: just the usual, 2, 5, 10, 25, 50 GB. New selection | built | 67ec07f. To try with a player |
| Where music goes › Folder on the player | setting | text; profile's (`Music`) | built | 01eed64 |
| Where music goes › Folders inside it | setting | As in the library / Artist and album; library | built | `layout` |
| Sync when connected (Wi-Fi: when it's on this network) | setting | on/off; off | beta | `syncWhenConnected` |
| Eject after syncing | setting | on/off; on | beta | `ejectAfter` |
| Oasis's details in the copies | setting | on/off; on | beta | Edits, replay gain, covers, lyrics |
| Playlists both ways | setting | on/off; on | beta | `playlistsBack` |
| Smaller copies › Lossless music as AAC or MP3 | setting | Never / When it's short of room / Always; Never. As: AAC / MP3. Bit rate: 128, 192, 256, 320 kbps (256) | built | c4d3c4b. LAME bundled |
| Converting what a player can't play | feature | to FLAC/ALAC/AAC 256, by profile | beta | Automatic |
| Send to (right-click, selection bar, drag onto a player) | feature | — | beta | Wi-Fi sends tried; drag built |
| Sync with Oasis (player asks, Mac answers) | feature | automatic | beta | Firmware D224. Tried with RS2 II |
| Plays, history, favorites, ratings, places back from Oasis Core players | feature | automatic | beta | Firmware D220 |
| Wi-Fi sync to Oasis Core Launcher | feature | Pair (six digits), Disconnect, Connect, Unpair | beta | `sync-spec/WIFI.md`. Sends tried with F20 Pro+ and H10 |
| Android over MTP | feature | Eject lets it go | built | libmtp. Link tried with H10; no full sync recorded |
| Sync progress over every page | feature | — | beta | 14c157e |
| iPod classic, Zune | — | none | — | Roadmap 6b |

## Library management

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Library folders (add, remove) | setting | none at first | used | `folders`. Settings › Library. D60 |
| Folders inside (leave a folder out; Read again one folder) | setting | tree of ticks | built | `excludedFolders`. D111. Leaving out not tried on the real library |
| Look for changes | feature | ⇧⌘R | used | |
| Read every file again | feature | asks first | used | |
| Watch folders for changes | setting | on/off; on | used | `watchFolders` |
| Look for changes on start | setting | on/off; on | used | `lookOnStart` |
| Group albums by album artist | setting | on/off; on | used | `useAlbumArtist`. Settings › Organize. D116 |
| Split artists (and marks) | setting | on/off; on. Marks default `;` `/` `&` feat (more offered) | used | `splitArtists`, `artistMarks` |
| Artists not to split | setting | editable list; Oasis's list | used | `noSplit` |
| Split album artists | setting | on/off; off | used | `splitAlbumArtists` |
| Split genres (and marks) | setting | on/off; on. Marks default `;` | used | `splitGenres`, `genreMarks` |
| Join albums | setting | on/off; off | used | `joinAlbums` |
| Ignore articles when sorting | setting | on/off; on | used | `ignoreArticles` |
| Edit info | feature | title, artist, album, album artist, genre, year, track, disc | used | |
| Write edits into the files | setting | on/off; off | used | `writeTags`. FLAC, MP3, M4A |
| Details found online | setting | In Oasis's database / In the music files; database | used | `detailsSaveTo`. MusicBrainz, Cover Art Archive, iTunes |
| Find Album Details Online (review sheet) | feature | Track info, Cover, Lyrics ticks | used | Mac addition |
| Find Missing Lyrics / Find Lyrics Online | feature | LRCLIB | used | |
| Keep lyrics found | setting | In Oasis's database / In the music files' tags / As .lrc files beside the music; database | used | `lyricsSaveTo` |
| Lyrics with album details | setting | on/off; on | used | `detailsLyrics` |
| Lyrics sources when playing | feature | .lrc, then tags, then .txt | used | D81 |
| Contact for MusicBrainz | setting | text; empty | used | `musicBrainzContact` |
| Tag backups (list, undo) | feature | — | used | |
| Replay gain › Measure Now / Stop | feature | — | used | D148, D149 |
| Measure on its own | setting | When plugged in / Always / Off; Off (decided 2026-12-13, not merged yet: `main` at a944948 still has When plugged in) | used | `rgMeasure` |
| Save measured values | setting | In Oasis's database / In the music files; database | used | `rgSaveTo` |
| Redo what's missing / Measure everything | feature | asks first | used | D161 |
| Statistics | feature | totals, formats, rates, word lengths, missing files | used | Mac addition |
| Duplicates | feature | — | used | Mac addition |
| Import from Apple Music… / Import a Library.xml… | feature | File menu | built | Reading Music.app itself not yet tried |
| Back up now | feature | — | used | D153 |
| Include the library | setting | on/off; on | used | `backupLibrary` |
| Back up every day | setting | on/off; on (last 7 kept) | used | `backupDaily` |
| Backup folder | setting | Documents › Oasis Backups | used | `backupFolder` |
| Restore (settings and library, or settings only), Delete | feature | — | used | |
| Reset all settings | feature | asks first | used | D115 |
| Clear library | feature | scan again or not; playlists too or not | used | |
| Converted copies cache | feature | `~/Library/Caches/Oasis Core/Converted for players/` | beta | For DAP sync; no setting |

## Appearance

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Theme | setting | Automatic / Oasis Core / Day / Night; Oasis Core | used | `theme`. D127. `S/Theme/Theme.swift` |
| Album colour | setting | on/off; on | used | D96 |
| Larger text | setting | on/off; off | used | `largerText`. D37 |
| Larger controls | setting | on/off; off | used | `largerControls`. D145 |
| Reduced motion | setting | on/off; off | used | `reducedMotion`. D09, D10 |
| Artwork behind pages | setting | on/off; off | used | `frostedPages`. Mac option |
| Glass | setting | Clear to Heavy frost (0–1); 0.35, Light frost | used | `glass`. After D123 |
| Accent colour | — | none | — | Fixed per theme |
| Place hues | feature | fixed | used | D99 |
| Typeface | feature | MiSans if installed, else SF Pro | used | No setting |
| Languages | — | English only | — | Firmware has twelve (D119) |
| Smallest window 960 × 620 | feature | — | used | 0418fdd |

## System

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Software update › Check Now / Install and Restart | feature | — | built | D107, D130. No release published yet |
| Look every day | setting | on/off; on | built | `updateDaily` |
| Repository and access token | setting | the Mac app; token in keychain | built | `updateRepository` |
| Install from a file… / Go back to the build you had | feature | — | built | |
| Oasis Core Beta (separate app, own data and channel) | feature | — | used | Beta branch idle since 2026-11-13 |
| Controls in the menu bar | setting | on/off; off | used | `menuBarControls` |
| Dock menu | feature | — | used | |
| Quick controls (⌘J) | feature | volume, output device, bit-perfect, exclusive access, tiles | used | Takes the shade's place (D11, D12) |
| Quick controls › Tiles | setting | up to six of: Now Playing, Up next, Appearance, Settings, Equalizer, Parametric EQ, Search, Lyrics, Shuffle all, Sleep timer, Files. Default: Now Playing, Up next, Appearance, Settings, Equalizer, Search | used | `quickTiles` |
| Keyboard shortcuts | feature | Space; ⌘← ⌘→; ⌘↑ ⌘↓; ⌥⌘↓; ⌘S; ⌘R; ⌘1–⌘7; ⌘P ⌘U ⌘L ⌘J; ⌘F; ⌘[ ⌘]; ⇧⌘↑; ⌃⌘S; ⌥⌘F; ⌘N ⌥⌘N ⇧⌘N; ⌘O; ⇧⌘R; ⌘,; ⇧⌘/; ⌘A; ⌥0–⌥5; Tab; Return; ⌥Return; Esc | used | Not rebindable |
| Shortcuts and guide page | feature | ⇧⌘/ | used | |
| Media keys, Control Center, AirPods | feature | — | used | |
| Battery: output rests, walls only while seen, Low Power Mode | feature | automatic | used | No battery setting |
| Write a log / Show the log | setting | on/off; off | used | `logToFile`. D115 |
| Licenses | feature | — | partly | D135. Lists only WavPack; libmtp, libusb, LAME, mpg123 missing |
| About (version, counts, Oasis's own files, formats) | feature | — | used | |
| Self-tests (`--selftest-*`) | feature | command line | used | Mac only |

## Search

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Search field in the toolbar | feature | ⌘F, Esc clears | used | D39 |
| Results by kind (artists, albums, tracks, playlists), "Show all n" | feature | updates 250 ms after typing | used | |
| Search quick tile | feature | — | used | |

## Files

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Files (library folders as folders; play a track with the rest of its folder) | feature | read-only | used | D82. Hidden in sidebar and Music by default |
| Files quick tile | feature | — | used | |
| A device's Files tab | feature | read-only; click plays | beta | b83f300 |
| Delete, move, rename files | — | none | — | Firmware has delete and move (D229) |

# Part B

## 1. Taken from the firmware, and where it knowingly differs

Taken (D-numbers named in the source or DESIGN.md): D04 player card, D08 counts and layout, D09/D10 reduced motion and
swipe back, D23 album order, D24 Up next, D28 resume, D31 item sheet, D32 playlist orders, D37 larger text, D39
search, D46/D47 multi-disc, D48/D50 strips, D60/D111 scanning and folders, D66 words in full, D67 audiobooks and
chapters, D68 podcasts, D78 EQ, D79 PEQ, D81 lyrics, D82 Files, D96 album colour, D98 album page, D99 place hues,
D102/D110/D121/D122 cover wall, D105 playing lit, D107/D130 software update, D113 All artists and play counts, D114
replay gain modes, sleep timer and per-output volume limit, D115 reset and log, D116 Organize, D123 glass, D126
settings grouping, D127 themes, D129 skip slide, D135 licenses, D145 larger controls, D148/D149/D161 replay gain
measuring, D153 backup, D154 M3U files, D155 choosing several, D168 volume at start, D190/D191/D192 Cover Flow and
orders.

Differs on purpose:
- Sidebar, toolbar, browsers, right-click menus and the arrow-key ring in place of one page at a time, the status
  line, the shade, long press and the wheel.
- Quick controls in place of the pull-down shade; volume and output in place of brightness and gain.
- Real perspective Cover Flow in place of the scaled one.
- An EQ no longer turns Bit-perfect off (D78/D79 changed).
- Cover wall every 3 s, three covers at a time (D122 was 15 s, one cover).
- Glass is one slider, not See-through / Frosted (D123).
- Files is read-only.
- English only; MiSans not carried.

## 2. Only this app has (as far as this repo shows)

- Tag writing into FLAC, MP3 and M4A with backups and exact undo; Tag backups page.
- Find Album Details Online (MusicBrainz, Cover Art Archive, iTunes) with a review sheet.
- Statistics, Duplicates, track columns, column widths, the track filter, All-tracks column sorting.
- Smart playlists and playlist folders (Android has smart playlists per Claude's notes; not checked here).
- Import from Apple Music / Library.xml.
- The computer's side of DAP sync: device pages, profiles, Autofill, Smaller copies, Where music goes, Send to,
  Undo Last Sync, the playlist check, MTP, pairing as the computer.
- Exclusive access (hog mode), Silence when the rate changes, DoP with checks, DST and SACD ISO decoding, the
  self-tests.
- Parametric EQ import and export of AutoEq / Equalizer APO files.
- Fullscreen Cover Wall with its frosted player; Artwork behind pages; Albums open in place.
- Menu bar controls, Dock menu, Oasis Core Beta as a separate app.
- Keep lyrics found as tags or .lrc; Find Missing Lyrics for the whole library.

## 3. Firmware or Android features this app lacks (as far as known from here)

- MSEB (left out on purpose).
- The eleven other languages (D119).
- Files delete and move (firmware D229).
- DLNA receiver ("Play from other apps") and browsing media servers: on hold here; Claude's notes say the Launcher
  built both on 2026-11-14.
- Wi-Fi sync with the firmware itself: built in the firmware (D297, 2026-11-21). The Mac takes a Wi-Fi player as a
  Launcher unless it says `app: ios`, so a card not set up yet is set up with the Launcher's profile: it should take
  `device.firmware` as `oasis-core-firmware`.
- Screensaver (D118): the Fullscreen Cover Wall is the nearest thing.
- Hardware features: gain, DAC filters and modes, Darwin, NOS, DRE, line out (D193), USB DAC mode, Bluetooth
  settings, radios (D167), battery and charge limit, standby, brightness, button remapping, Fn slider, wheel.
- Launcher parts: apps, recent apps, music-player mode.
- A speed setting for music; an accent colour choice; rebindable shortcuts: none here (whether the others have them
  is not known from this repo).
- Not determined from this repo: the firmware's and Launcher's full settings lists, so this section is incomplete by
  nature; the comparison should use their own inventories.
