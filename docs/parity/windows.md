# Oasis Core for Windows (the Player): feature and setting inventory

Source: `the Windows app` at origin/main `0c1316a` (2026-11-14), read from the source, not only the
docs. Compared in Part B with `the Mac app` at origin/main `8fb9eb2`.

- **Paths** are under `src/OasisCore.App/` unless they start with `Core/` (`src/OasisCore.Core/`) or `Audio/`
  (`src/OasisCore.Audio/`). Settings pages are in `Pages/Settings/`. Preference keys are in `Core/Model/Prefs.cs`
  (saved as camelCase in `prefs.json`).
- **State:** verified = checked on hardware or real files (`docs/test-rounds/`); built = in the code, self-tests or
  screenshots only, hand checks pending; not playable = listed but can't play; planned = not in the code.
- **Kind:** feature or setting. A setting's row gives its options and default, then the Settings page it is on.
- Nearly every setting has the Mac's name, options and default (the prefs were ported key for key). Notes say
  "differs from Mac" only where it does.

## Part A: inventory

### Home

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Home view (segmented) | setting | Cover wall / Pins and recently added; **Pins** | built | Home, sidebar and Music. `homeView`. BrowsingSettings.cs (HomeSettings) |
| Wall movement | setting | on/off; **on** | built | Home, sidebar and Music (cover wall only). `wallMovement` |
| Behind Home's panel | setting | Glass over the art / Solid; **Glass** | built | Home, sidebar and Music (cover wall only). `wallMenu` |
| Player card | setting | on/off; **off** | built | Home, sidebar and Music. `homePlayerCard`. Pages/Home/PlayerCard.cs |
| Pins as tiles | setting | on/off; **on** (off lists them) | built | Home, sidebar and Music. `pinsAsTiles` |
| Pins (list) | setting | drag to order, remove | built | Home, sidebar and Music › Pins |
| Covers change | setting | Automatic (3 s, 5 s in one column), every 1, 2, 3, 5, 10, 15 s; **Automatic** | built | Home, sidebar and Music › Cover walls. `wallSwapEvery` (0 = Automatic) |
| Player on the full-screen cover wall | setting | Static / Moving / Off; **Static** | built | Home, sidebar and Music › Cover walls; also ⋯ › View. `wallPlayer`, `wallPlayerSpot` [0.5, 0.86] |
| Pins | feature | album, artist, playlist, track, place, book, show; "Pin to Home" in menus; shown on Home and in the sidebar | built | Core/Model/Models.cs (PinKind) |
| Recently added | feature | a shelf of albums; "All albums" | built | Pages/Home/HomePage.cs |
| Cover wall | feature | covers edge to edge; three change at a time, 0.35 s apart, 0.6 s fade; the playing album drifts; the wall returns 10 s after a pause | built | Pages/Home/CoverWall.cs. Rests while minimized; every 10 s at most with energy saver |
| Full-screen cover wall | feature | Shift+F11; its own window; frosted player; Esc, Space, ←, →; bar and pointer hide after 2.5 s | built | Pages/Home/FullCoverWall.cs. Mac: ⌥⌘F |
| Home with the sidebar hidden | feature | lists the sidebar's places plus Settings, as tiles or a list | built | see Places on Home |
| Welcome card | feature | first run, with the tips | built | Model/AppModel.Tips.cs. Not on the Mac yet |

### Browsing and library

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Places (sidebar) | setting | every place in order, each on/off. Default order: Music, Albums, Cover Flow, Artists, Playlists, All tracks, Favorites, Genres, Most played, History, Shuffle all, Audiobooks, Podcasts, Library scan, All artists, Up next, Files, Equalizer, Parametric EQ. **Hidden:** All artists, Up next, Files, Equalizer, Parametric EQ | built | Home, sidebar and Music › Sidebar › Places (Pages/Home/CustomizePage.cs). `sidebarPlaces`, `sidebarHidden` |
| Show the sidebar | setting | on/off; **on** (Ctrl+B) | built | Home, sidebar and Music; same key as Window › Sidebar. `sidebarVisible` |
| Places on Home | setting | Tiles / List; **List** | built | Home, sidebar and Music (sidebar hidden, Home on pins). `homePlacesLayout` |
| Music page layout (segmented) | setting | Tiles / List; **Tiles** | built | Home, sidebar and Music › Music page. `musicLayout` |
| Categories | setting | order and on/off. Default: Albums, Cover Flow, Artists, Playlists, All tracks, Favorites, Up next, Genres, Most played, History, All artists, Shuffle all, Audiobooks, Podcasts, Files, Library scan. **Hidden:** All artists, Files | built | Home, sidebar and Music › Music page. `musicCategories`, `musicHidden` |
| Show counts | setting | on/off; **on** | built | Browsing › Lists. `showCounts` |
| Album order | setting | Year, oldest first / Year, newest first / A to Z / Z to A / Artist, A to Z / Artist, Z to A / Recently added; **Year, oldest first** | built | Browsing › Albums. `albumOrder` |
| Show year | setting | on/off; **on** | built | Browsing › Albums. `showYear` |
| Detailed album pages | setting | on/off; **on** | built | Browsing › Album pages. `detailedAlbums` |
| Show genre | setting | on/off; **on** (with Detailed album pages) | built | Browsing › Album pages. `showGenre` |
| Show track numbers | setting | on/off; **on** | built | Browsing › Album pages. `showTrackNumbers` |
| Albums of more than one disc | setting | One list / Pick a disc; **One list** | built | Browsing › Album pages. `multiDisc` |
| Album counts for artists | setting | on/off; **on** | built | Browsing › Artists. `artistAlbumCounts` |
| Tracks on artist pages | setting | on/off; **off** | built | Browsing › Artists. `artistTracks` |
| Albums open in place | setting | on/off; **off** | built | Browsing › Artists. `albumsInPlace` |
| Playlist order | setting | Name, A to Z / Name, Z to A / Created, newest first / oldest first / Modified, newest first / oldest first / Manual; **Name, A to Z** | built | Browsing › Playlists. `playlistOrder` |
| Split artists | setting | on/off; **on** | built | Organize › Artists. `splitArtists` |
| Split at (artists) | setting | chips: `;` `/` `&` `,` feat./ft./featuring, vs./versus, x, +, with, and; **; / & feat** | built | Organize › Artists. `artistMarks` |
| Artists not to split | setting | list of names, add/remove; 26 defaults (AC/DC, Simon & Garfunkel…) | built | Organize › Artists. `noSplit` |
| Split album artists | setting | on/off; **off** | built | Organize › Artists. `splitAlbumArtists` |
| Group albums by album artist | setting | on/off; **on** | built | Organize › Artists. `useAlbumArtist` |
| Use track artist on Now Playing | setting | on/off; **on** | built | Organize › Artists. `useTrackArtist` |
| Split genres | setting | on/off; **on** | built | Organize › Genres. `splitGenres` |
| Split at (genres) | setting | chips: `;` `/` `,`; **;** | built | Organize › Genres. `genreMarks` |
| Join albums | setting | on/off; **off** | built | Organize › Albums. `joinAlbums` |
| Ignore articles when sorting | setting | on/off; **on** | built | Organize › Albums. `ignoreArticles` |
| Track columns | setting | Album, Year, Genre, Composer, Format, Sample rate, Bit depth, Bitrate, Rating, Plays, Added, Size; **Album, Year, Format**; "Album, year and format only" | built | column menu in any track list (Pages/Tracks/TrackList.cs). `trackColumns` |
| Column widths | setting | drag an edge; "Usual column widths" | built | `trackColumnWidths` |
| Track order | setting | Title, Artist, Album, Year, Time, Plays, Rating, Added; **Artist** | built | Sort button and column names. `trackOrder` |
| Sidebar | feature | Home, places, Pinned, Playlists with folders (sections fold); switches and help at its foot | built | Shell/Sidebar.cs. `playlistsCollapsed`, `pinsCollapsed`, `closedFolders`. No Devices section yet (differs from Mac) |
| Toolbar | feature | Back, Forward, the path, Search, ⋯ menu; in the title bar | built | Shell/Toolbar.cs. Mac: menu bar instead of ⋯ |
| Music page | feature | categories as tiles or a list, with counts | built | Pages/Home/MusicPage.cs |
| Albums browser | feature | list on the left (order button, letter or decade strip), album page on the right; double-click or Ctrl+Enter plays | built | Pages/Albums/AlbumsBrowser.cs |
| Album page | feature | cover, title, artist, year, genre, format pill, Play, Shuffle, discs, More by | built | Pages/Albums/AlbumPage.cs |
| Artists, All artists, Genres browsers | feature | list with letter strip; artist page: albums oldest first, appears on, tracks | built | Pages/Artists/ |
| All tracks, Favorites, Most played, History | feature | Play, Shuffle, Sort, Filter (words; quality: Any / Lossless / Hi-res (beyond CD) / Lossy), letter strip; History: Clear history | built | Pages/Tracks/TrackPages.cs, TrackKit.cs |
| Track list | feature | virtualised; ratings and heart in rows; Ctrl/Shift-click, Shift+arrows, Ctrl+A; drag to a playlist or Up next | built | Pages/Tracks/TrackList.cs. Smooth over 11,108 tracks (2026-11-14 round) |
| Selection bar | feature | All, Play, Play next, Add to queue, To playlist, Lyrics, Favorite/Unfavorite, Remove, Delete | built | Pages/NowPlaying/SelectionBar.cs. No "Send to" yet (slot kept) |
| Track menu | feature | Play, Play next, Add to Up next, Go to album, Go to artist, Add to/Remove from favorites, Rating, Add to playlist, Pin to Home, Details…, Edit info…, Show in File Explorer, Find lyrics online, Remove from this playlist | built | Pages/Tracks/TrackMenus.cs. No "Send to" (differs from Mac) |
| Album, artist, genre, playlist menus | feature | Select, Play, Shuffle, Play next, Add to Up next, Add to playlist, favorites, Go to artist, Pin to Home, Find album details online…, Find lyrics online, Edit info…, Show in File Explorer; playlists: Edit rules…, Rename…, Export as M3U…, Move to folder, Delete… | built | Pages/Tracks/TrackMenus.cs |
| Keyboard ring and type-to-find | feature | arrows, Enter, Ctrl+Enter, Tab to the sidebar, typing a name (articles skipped) | built | Input/KeyRing.cs |
| Back, Forward, Enclosing page | feature | Alt+←/→, Ctrl+[ / ], mouse side buttons, touchpad swipe; Alt+↑ | built | Shell/PageHost.cs, Model/AppModel.Navigation.cs |

### Cover Flow

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Cover Flow (place) | feature | Ctrl+7; covers with reflections, caption, scrubber, count, Play, Open; the album's tracks under it; ←/→ (Shift further), Home, End, Enter, Ctrl+Enter; touchpad and touch fling | built | Pages/Albums/CoverFlowPage.cs, CoverFlowView.cs. 120 fps on the Surface (spike 3). No letter strip (as the Mac) |
| Cover Flow order | setting | the seven album orders; **Artist, A to Z** | built | Browsing › Cover Flow; also the page's order button. `coverFlowOrder`; a place kept per order |
| Cover Flow on artist pages | setting | on/off; **off** | built | Browsing › Cover Flow. `coverFlowOnArtistPages` |
| Immersive Cover Flow | setting | on/off; **off** | built | Browsing › Cover Flow. `immersiveCoverFlow` |

### Now Playing

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Now Playing | feature | Ctrl+P or the bottom player's cover; fills the window, header in the title bar; cover, titles (go to artist/album), heart, seek bar, format pill, Shuffle, Previous, Play, Next, Repeat, volume, next track; three layouts by window size; drag down to close; drag the cover to skip | built | Pages/NowPlaying/NowPlayingView.cs |
| Artwork background | setting | on/off; **on** | built | Window › Now Playing. `artworkBackdrop` |
| Immersive Now Playing | setting | on/off; **off** | built | Window › Now Playing. `immersive` |
| Next track on Now Playing | setting | on/off; **on** | built | Window › Now Playing. `nextTrackOnNowPlaying` |
| Album colour | setting | on/off; **on** | built | Appearance. `albumColor` |
| Lyrics panel | feature | Ctrl+L; timed lines lit and centred, or plain words | built | Pages/NowPlaying/LyricsPanel.cs |
| Chapters / Parts panel | feature | a book's chapters or parts; the chapter in the bar | built | LyricsPanel.cs, NowPlayingView.cs |
| ⋯ menu on Now Playing | feature | Add to playlist, Go to album, Go to artist, Details…, Show in File Explorer, Signal path…, Sleep timer, Speed (books and podcasts) | built | NowPlayingParts.cs |
| Output button | feature | names the device; opens Quick controls | built | NowPlayingParts.cs |
| Bottom player | feature | cover, title, heart, transport, seek bar, format pill, lyrics, Up next, Quick controls (speaker), volume; drops its quieter parts in a narrow window | built | Shell/MiniPlayer.cs |
| Bottom player (switch) | setting | on/off; **on** | built | Window. `bottomPlayer` |
| Quick controls | feature | Ctrl+J, the speaker button or the sidebar's switches button: volume, mute, output menu, Bit-perfect, up to six tiles | built | Pages/NowPlaying/QuickControls.cs. Mac opens it from a toolbar output button |
| Quick controls tiles | setting | up to six, in order, from: Now Playing, Up next, Appearance, Settings, Equalizer, Parametric EQ, Search, Lyrics, Shuffle all, Sleep timer, Files; **Now Playing, Up next, Appearance, Settings, Equalizer, Search** | built | Quick controls (Tiles; Add). `quickTiles` |
| Signal path | feature | the format pill (popover) or ⋯ › Controls (sheet): File, Decoded, Processing, Output, Volume; "Bit-perfect" or what changes the sound | built | Pages/NowPlaying/SignalPath.cs. Verified against the engine by `--selftest-path` |

### Up next and queue

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Up next drawer | feature | Ctrl+U; drag to reorder; Play now, Play next, Remove from Up next, take everything after out, Go to album/artist; Clear upcoming; Save the queue as a playlist; drop tracks, albums, artists | built | Pages/NowPlaying/UpNext.cs |
| Up next panel on Now Playing | feature | the same list beside the cover | built | UpNext.cs |
| Play next / Add to Up next | feature | in every menu, the selection bar and item sheets | built | Core/Playback/Player.cs |
| Up next (place) | feature | a page; hidden in the sidebar by default, shown on the Music page | built | Routes.cs |
| Queue kept | feature | `queue.json`: entries, index, position, shuffle, repeat; back paused at start | built | see Resume where you left off |

### Playlists and ratings

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Playlists | feature | New (Ctrl+N), Rename…, Delete…, folders (Ctrl+Shift+N; Move to folder), seven orders, manual order by dragging, Arrange and remove | built | Pages/Tracks/PlaylistPages.cs, PlaylistSheets.cs |
| Smart playlists | feature | Ctrl+Shift+S; rules on Title, Artist, Album artist, Album, Genre, Composer, Year, Plays, Rating, Favorite, Last played, Date added, Duration, Format; contains, does not contain, is, is not, starts with, is more than, is less than, is on, is off; order; Limit to 1–5,000 | built | Core/Model/Models.cs (SmartField, SmartOp). Mac key: ⌥⌘N |
| Add to playlist | feature | submenu and item sheet; New playlist… | built | TrackMenus.cs |
| M3U import and export | feature | Import playlists…, Export every playlist…, Export as M3U… | built | Core/Playlists/. Drive letters, UNC, `\` or `/`, case-insensitive |
| Keep M3U files in step | setting | on/off; **off**; Folder (Show in File Explorer) | built | Library › Playlists as files. `m3uSync`, `m3uFolder` |
| Ratings | feature | 0–5 stars: Alt+1…5, Alt+0; Rating submenu; stars in rows; Rating column; smart rules | built | Mac keys: ⌥1…5, ⌥0 |
| Favorites | feature | heart in rows, bottom player, Now Playing; Favorites page | built | |
| Plays, Most played, History | feature | plays counted by the Mac's rule; history by day; Clear history | built | Core/Playback/Player.cs |

### Audiobooks and podcasts

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Audiobooks | feature | tabs All, Authors, Series, Finished; author page; book page with chapters and parts; place kept, finished | built | Pages/Spoken/AudiobooksPage.cs. No audiobook tried by ear yet |
| Podcasts | feature | Shows, Latest, a Continue card; show page; Play latest, Mark all as played, Mark all as new | built | Pages/Spoken/PodcastsPage.cs |
| Skip back (audiobooks) | setting | 10, 15, 30 s, 1 minute; **30 s** | built | Audiobooks and podcasts. `bookSkipBack` |
| Skip ahead (audiobooks) | setting | same; **30 s** | built | `bookSkipAhead` |
| Rewind after a pause (audiobooks) | setting | on/off; **on** (5 s back) | built | `bookRewind` |
| Speed (audiobooks) | setting | 0.75, 1, 1.25, 1.5, 1.75, 2×; **1×** | built | `bookSpeed`. Oasis's own WSOLA time-stretch |
| Skip back (podcasts) | setting | 10, 15, 30 s, 1 minute; **15 s** | built | `podcastSkipBack` |
| Skip ahead (podcasts) | setting | same; **30 s** | built | `podcastSkipAhead` |
| Rewind after a pause (podcasts) | setting | on/off; **on** | built | `podcastRewind` |
| Speed (podcasts) | setting | 0.75–2×; **1×** | built | `podcastSpeed` |
| Chapters | feature | M4B chapter track or Nero list, Vorbis CHAPTERnnn, ID3 CHAP; go to a chapter; chapter in the title | built | Core/Tagging/ |

### Playback (gapless, crossfade, replay gain, resume, modes, sleep timer, speed)

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Albums play in order | setting | on/off; **on** | built | Playback › Starting and skipping. `albumsPlayInOrder` |
| Stay paused when skipping | setting | on/off; **on** | built | Playback. `stayPausedWhenSkipping` |
| Resume where you left off | setting | on/off; **on** | built | Playback. `resume` |
| Gapless playback | setting | on/off; **on** | verified | Playback › Between tracks. `gapless`. FLAC, MP3, AAC joins on the M7 |
| Crossfade | setting | Off, 1, 2, 3, 5, 8, 12 s; **Off** | built | Playback. `crossfade`. Turns Bit-perfect off |
| Replay gain | setting | Off / Track / Album / Track when shuffled; **Off** | built | Replay gain › Playback. `replayGain`. Works with Bit-perfect off |
| Pre-amp | setting | −12 to +12 dB, step 0.5; **0** | built | Replay gain (when not Off). `replayGainPreamp` |
| Tracks without replay gain | feature | count; Measure now, Stop | built | Replay gain. Core/ReplayGain/ReplayGainPass.cs. BS.1770-4; median 0.003 dB from the files' tags |
| Measure on its own | setting | When plugged in / Always / Off; **Off** | built | Replay gain › Measuring. `rgMeasure`. Off since PR 242 (merged 2026-12-13, not released then); a saved setting kept |
| Save measured values | setting | In Oasis's database / In the music files; **database** | built | Replay gain › Measuring. `rgSaveTo` |
| Redo what's missing | feature | action | built | Replay gain › Rescan |
| Measure everything | feature | action, asked first | built | Replay gain › Rescan |
| Shuffle, Repeat, Shuffle all | feature | Ctrl+S; Ctrl+T (off, all, one); Shuffle all as a place, tile, menu and Jump List task | built | Mac: ⌘S, ⌘R |
| Previous | feature | back to the start of the track, then the one before | built | |
| Sleep timer | feature | Off, 15, 30, 45, 60 minutes, End of chapter, End of track / episode / part | built | ⋯ › Controls, Now Playing's menu, a Quick controls tile. Shell/Menus.cs |
| Volume | feature | slider, Ctrl+↑/↓, mute (Ctrl+M) | built | `volume` 0.7. Mac mute: ⌥⌘↓ |

### Sound and output

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Bit-perfect | setting | on/off; **on** | verified | Sound › Output. `bitPerfect`. **Differs from Mac:** it is WASAPI exclusive mode, so the Mac's separate "Exclusive access" switch is folded in (`exclusive` is kept only for the import) |
| Silence when the rate changes | setting | None, 0.15, 0.3, 0.6, 1, 2 s; **0.3 s** | verified | Sound › Output (Bit-perfect on). `rateSwitchPause` |
| Let go of the DAC after | setting | 3 s, 10 s, 30 s, 1 minute, 5 minutes paused; **10 s** | built | Sound › Output (Bit-perfect on). `releaseDeviceAfter`. **Windows only** |
| Output device | setting | System output, or any output Windows lists; **System output** | verified | Sound › Output; also Quick controls. `outputDeviceId` |
| DSD output | setting | PCM 176.4 kHz / PCM 88.2 kHz / DoP; **PCM 176.4 kHz** | verified | Sound › DSD. `dsdOutput`. DoP needs Bit-perfect on (differs from Mac) |
| Level of converted DSD | setting | 0, +3, +6 dB; **0 dB** | built | Sound › DSD (not DoP). `dsdGain` |
| Equalizer | setting | on/off (**off**); 10 bands 31 Hz–16 kHz, ±12 dB; presets Flat, Bass boost, Treble boost, Vocal, Rock, Pop, Jazz, Classical, Loudness; your presets (save, rename, delete); Reset to flat | built | Sound › Equalizers › Equalizer (EqPages.cs). `eqOn`, `eqBands`, `eqPreset`, `eqCustom`. Ten one-octave peaks; Apple's own filters on the Mac, so the curve may differ a little |
| Parametric EQ | setting | on/off (**off**); up to 20 filters: Peak, Low shelf, High shelf, Low pass, High pass, each with frequency, gain, Q; Pre-gain (and "Set the pre-gain to…"); presets; import and export AutoEq / Equalizer APO text | built | Sound › Equalizers › Parametric EQ. `peqOn`, `peqPreGain`, `peqFilters`, `peqPresets`, `peqPresetId` |
| Channel balance | setting | on/off (**on**) and a slider (**centre**); Back to the centre | built | Sound › Volume. `balanceOn`, `balance`. Works with Bit-perfect off |
| Volume limit, <device> | setting | 20–100%, step 5; **100%** | built | Sound › Volume. `deviceVolumeLimits`, keyed by the device's ID |
| Volume limit, other devices | setting | 20–100%; **100%** | built | Sound › Volume. `volumeLimit` |
| Volume at start | setting | Where it was left, 10, 20, 30, 40, 50%; **Where it was left** | built | Sound › Volume. `volumeAtStart` |
| Three ways to play | feature | bit-perfect exclusive; processed exclusive at the file's rate (EQ with Bit-perfect on, or a book at speed; dither only to 16-bit); processed shared through Oasis's resampler | verified | Audio/Engine/AudioEngine.cs |
| Exclusive mode | feature | only for the chosen device; refused or lost: shared, with a notice; back to the DAC when it returns | verified | M7 unplug and replug (2026-11-13) |
| Hardware volume | feature | the device's own where it has one; software volume on the processed exclusive way when not | built | Audio/AudioDevices.cs |
| USB DACs | feature | any WASAPI output; deepest integer format (32, 24 in 32, packed 24, 16) | verified | MuseHiFi M7 to 24/192, DoP. FiiO K11, desktop outputs and Bluetooth not tested |
| MSEB, DAC filters, gain, line out | feature | none | — | Left out on purpose, as on the Mac (its DESIGN.md §7) |
| Native DSD (ASIO) | feature | none; DoP only | — | Out of scope, as on the Mac |

### Connectivity (DLNA, network players, media servers)

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| DLNA sending (Play to a network player) | feature | — | planned | Phase 7. No `Network/` code. Mac has it (Play to, Send the music) |
| BluOS players (Bluesound Node) | feature | — | planned | docs/NETWORK-PLAYERS.md (the user, 2026-11-14) |
| AirPlay 1 | feature | — | planned | docs/NETWORK-PLAYERS.md. The Mac reaches AirPlay through the system output |
| Media servers (browsing a DLNA server) | feature | — | not recorded | Nothing in the code or the plan |
| Receiving (playing from other apps) | feature | — | not recorded | Nothing in the code or the plan |
| Online services | feature | MusicBrainz, Cover Art Archive, iTunes Search, LRCLIB, GitHub releases | built | see Library management, System |

### Sync with players (DAP sync, Wi-Fi, MTP, devices page)

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| DAP sync to drives and cards | feature | — | planned | Phase 7; PLAN.md. To port the Mac's `Sync/` and `sync-spec` |
| Wi-Fi sync with the Launcher | feature | — | planned | Phase 7 (mDNS) |
| Android players over MTP | feature | — | planned | Phase 7 (Windows Portable Devices) |
| Devices in the sidebar; a device's page (Library, Files, Sync) | feature | — | planned | A `Device` route and placeholder exist (Model/Routes.cs) |
| Send to (a player or card) | feature | — | planned | Slots kept in TrackMenus.cs and SelectionBar.cs |
| Autofill, Smaller copies (AAC/MP3), card folders | setting | — | planned | Specified in PLAN.md phase 7 |
| Audio identity of each track | feature | FLAC's MD5, else a hash of the audio without tags | built | Core/Scanning/. Ready for sync and imports |

### Library management (scan, tags, online details, lyrics sources, duplicates, statistics, import, backup, converted copies)

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Folders | setting | Add folders… (several at once), Remove; **none** | built | Library › Folders. `folders`. Ctrl+O |
| Folders inside | setting | untick a folder to leave it out; Read again | built | Library › Folders › Library folders page. `excludedFolders` |
| Look for changes | feature | action; F5 or Ctrl+Shift+R | built | Library › Scanning. Core/Scanning/Scanner.cs (2–4 workers, below normal priority) |
| Read every file again | feature | action, asked first | built | Library › Scanning |
| Watch folders for changes | setting | on/off; **on** | built | Library › Scanning. `watchFolders` |
| Look for changes on start | setting | on/off; **on** | built | Library › Scanning. `lookOnStart` |
| Import playlists… | feature | action | built | Library › Playlists as files |
| Export every playlist… | feature | action | built | Library › Playlists as files |
| Statistics | feature | page: sizes, formats, sample rates, word lengths, missing files | built | Library › Tools. LibraryTools.cs |
| Duplicates | feature | page: same title, artist and length; Play this copy, Show in File Explorer | built | Library › Tools |
| Clear library | feature | action; scan again or not; playlists too or not | built | Library › Start over |
| Library scan (place) | feature | size, progress with Stop, last scan's summary, the same rows as Settings › Library | built | Pages/Home/LibraryScanPage.cs |
| Write edits into the files | setting | on/off; **off** | built | Tags and details. `writeTags`. FLAC, MP3, M4A, each backed up |
| Details found online | setting | In Oasis's database / In the music files; **database** | built | Tags and details. `detailsSaveTo` |
| Find missing lyrics | feature | count; Find missing lyrics, Stop | built | Tags and details › Lyrics. Core/Online/LyricsWork.cs |
| Keep lyrics found | setting | In Oasis's database / In the music files' tags / As .lrc files beside the music; **database** | built | Tags and details › Lyrics. `lyricsSaveTo` |
| Lyrics with album details | setting | on/off; **on** | built | Tags and details › Lyrics. `detailsLyrics` |
| Contact for MusicBrainz | setting | text; **none** | built | Tags and details › Finding details online. `musicBrainzContact` |
| Tag backups | feature | page: each write, Undo this change | built | Tags and details › Undo |
| Edit info | feature | sheet: Title, Artist, Album artist, Album, Genre, Composer, Year, Track, Disc; Write to the files; Use the file's tags again | built | Pages/Sheets/TrackSheets.cs |
| Details | feature | sheet: file, format, sample rate, bit depth, bitrate, channels, size, plays, last played, added, replay gain (tags and measured) | built | TrackSheets.cs |
| Find album details online | feature | sheet: MusicBrainz releases, covers from the Cover Art Archive and iTunes, tick the fields, lyrics | built | Pages/Sheets/AlbumDetailsSheet.cs |
| Lyrics sources | feature | an `.lrc` beside the track, then Oasis's, then the tags', then a `.txt`; online from LRCLIB | built | Core/Online/Lyrics.cs |
| Formats read | feature | FLAC (in Ogg too), ALAC, MP3, AAC/M4A/M4B, WAV, AIFF, CAF, DSF, DSDIFF (DST too) | verified (FLAC, MP3, AAC, DSF), else built | Audio/Decoding/ |
| WavPack, Ogg Vorbis, Opus | feature | listed in the library | not playable | Differs from Mac, which plays all three |
| SACD ISO | feature | decoder ported | not playable | The scan lists no tracks for `.iso` (Core/Tagging/TagReader.cs). The Mac lists them |
| Back up now | feature | action | built | Backup and restore |
| Backup folder | setting | a folder; **Documents\Oasis Backups** | built | Backup and restore. `backupFolder` |
| Include the library | setting | on/off; **on** | built | Backup and restore. `backupLibrary` |
| Back up every day | setting | on/off; **on** (last 7 kept) | built | Backup and restore. `backupDaily` |
| Backups (list) | feature | Restore…, Restore settings and library…, Restore settings only…, Show in File Explorer, Delete… | built | Backup and restore. Core/Backups/Backup.cs |
| Import from the Mac… | feature | sheet: plan first, backup first | built | Backup and restore › From the Mac. Not tried on real Mac data. **Windows only** |
| Reset all settings | feature | action | built | Backup and restore › Reset |
| Import from iTunes and Apple Music | feature | — | planned | Phase 8; docs/MUSIC-IMPORT.md. Mac has it |
| Converted copies | feature | — | planned | Part of DAP sync (Smaller copies) |

### Appearance (themes, colours, sizes, motion, wall, languages, typeface)

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Theme | setting | Automatic / Oasis Core / Day / Night; **Oasis Core** | built | Appearance. `theme`. Automatic follows Windows' app mode |
| Album colour | setting | on/off; **on** | built | Appearance. `albumColor` |
| Larger text | setting | on/off; **off** | built | Appearance. `largerText` |
| Larger controls | setting | on/off; **off** (×1.22) | built | Appearance. `largerControls` |
| Reduced motion | setting | on/off; **off** | built | Appearance. `reducedMotion` |
| Artwork behind pages | setting | on/off; **off** | built | Appearance › Glass. `frostedPages` |
| Glass | setting | slider 0–1 (Clear, Light frost, Frosted, Heavy frost); **0.35** | built | Appearance › Glass. `glass` |
| Cover wall settings | setting | see Home | built | |
| Window material | feature | Mica, tinted with the palette; in-app acrylic for menus and the wall's player | built | Ui/Glass.cs |
| Typeface | feature | MiSans, else Segoe UI Variable | built | Ui/Fonts.cs. Mac: MiSans, else SF Pro |
| Icons | feature | Segoe Fluent Icons for the Mac's SF Symbols | built | Ui/Icons.cs (`NoFairMatch` lists stand-ins) |
| Languages | feature | English only | built | As the Mac |

### System (updates, battery, tray, shortcuts, media keys, first-run tips)

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Software update | feature | this build and architecture; Check now; Install and restart; progress | verified | Software update. Updating through the setup worked on the Surface (2026-11-14) |
| Releases from | setting | a GitHub repository; **the Windows app** | built | Software update › Checking. `updateRepository` |
| Look every day | setting | on/off; **on** | built | Software update › Checking. `updateDaily` |
| Access token | setting | Save, Remove, Make a token… | built | Software update. Windows' Credential Locker (Mac: Keychain) |
| Install from a file… | feature | a release's zip, or its setup when installed for all users | built | Software update › By hand |
| Go back to the build you had | feature | action (not when installed for all users) | built | Software update › By hand |
| Sidebar | setting | on/off; **on** | built | Window. `sidebarVisible` |
| Play controls in the notification area | setting | on/off; **off** | built | Window. `trayControls`. On: closing the window hides it and music plays on. Mac: "Controls in the menu bar" |
| Show Oasis in the Start menu | setting | on/off; **on** (release builds) | built | Window. `startMenuShortcut`. **Windows only** |
| Notification-area player and menu | feature | left click: small player; right click: Play or pause, Next, Previous, Shuffle all, Open Oasis, Quit Oasis | built | Shell/Tray.cs, TrayPlayer.cs |
| Media keys and media flyout | feature | System Media Transport Controls: title, artist, cover, timeline, Play/Pause, Next, Previous, Rewind and Fast-forward (book skips), seek, shuffle, repeat | built | Platform/MediaControls.cs |
| Taskbar buttons and Jump List | feature | Previous, Play/Pause, Next on the thumbnail; tasks Play or pause, Next, Previous, Shuffle all | built | Platform/Taskbar.cs, JumpList.cs. Mac: Dock menu |
| One Oasis at a time | feature | a second launch passes `--command play-pause/next/previous/shuffle-all` | built | Platform/SingleInstance.cs |
| Show tips | setting | on/off; **on** for a fresh start, off for settings from before tips | built | Shortcuts and guide › Tips. `showTips`, `tipsSeen`. **Not on the Mac yet** |
| Show tips again | feature | action | built | Shortcuts and guide › Tips |
| First-run tips | feature | welcome card, then one bubble each: Start here (add music), Your library (sidebar), Search everything, More for each track and album, The signal path, Now Playing, Quick controls | built | Model/AppModel.Tips.cs, Ui/TipBubble.cs, docs/TIPS.md |
| Where things are | feature | six notes: Quick controls, Now Playing, Signal path, More for anything, Choosing several, Pins | built | Shortcuts and guide |
| Shortcuts | feature | Space; Ctrl+←/→/↑/↓; Ctrl+M, S, T; Alt+0–5; Ctrl+1–7; Alt+←/→/↑; Ctrl+F; Ctrl+,; Ctrl+B; F11; Shift+F11; Esc; F1; Ctrl+P, U, L, J; Ctrl+Enter; Ctrl+A; Ctrl+N, Ctrl+Shift+S, Ctrl+Shift+N; Ctrl+O; F5 | built | Input/KeyMap.cs; docs/KEYMAP.md. Not rebindable (nor on the Mac) |
| ⋯ menu | feature | File, Edit, Controls (with Sleep timer, Bit-perfect, equalizer, Signal path…), View, Help, Settings, Exit | built | Shell/Menus.cs. Mac: the menu bar |
| About | feature | version and build, library counts, Oasis's own files, Formats, Shortcuts and guide, Licenses | built | About |
| Write a log | setting | on/off; **off**; Show the log | built | About › Help and troubleshooting. `logToFile` |
| Battery | feature | walls rest when minimized and sleep between changes; a paused Oasis doesn't wake; Windows' energy saver slows walls and stills moving artwork; replay gain measured when plugged in | built | 2026-11-14 round (6a44ce4) |
| Installer | feature | one setup for x64 and ARM64; for me or for all users; uninstall asks before removing the library | verified | installer/OasisCore.iss |
| Screen readers | feature | buttons and rows named; Invoke and Toggle | built | Ui/ (PressArea) |
| Full screen | feature | F11 | built | Mac: ⌃⌘F |

### Search

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Search | feature | Ctrl+F or the toolbar field; artists, albums, playlists and tracks in cards, 250 ms after typing; Show all N / Show fewer | built | Pages/Tracks/SearchPage.cs |
| Filter in a track list | feature | words and quality | built | see Browsing |
| Search tile | feature | Quick controls tile | built | |

### Files

| Item | Kind | Options and default | State | Notes |
|---|---|---|---|---|
| Files (place) | feature | the library folders as folders, read-only; a file not yet scanned says so; hidden in the sidebar and Music by default | built | Pages/Tracks/FilesPage.cs |
| Show in File Explorer | feature | on tracks, albums, backups, the log, the M3U and data folders | built | Mac: Show in Finder |
| Files tile | feature | Quick controls tile | built | |
| Delete or move files | feature | none | — | As on the Mac: music files are never moved, renamed or deleted |

## Part B: differences from the Mac app

Reason: **constraint** = Windows makes it so; **not ported** = the Mac has it and Windows hasn't yet; **decided** = a
recorded choice (docs/DECISIONS.md); **Windows first** = built here before the Mac.

### Missing on Windows

| Mac feature or setting | Reason | Notes |
|---|---|---|
| Network players: Sound › Network players › Play to; Send the music (As the file is / As Oasis plays it); a network player in the output menu | not ported | Phase 7. Mac prefs `networkPlayer`, `networkPlayerName`, `networkSend` have no Windows keys |
| AirPlay speakers through the system output | constraint | macOS does it; Windows needs its own AirPlay 1 sender (planned, with BluOS) |
| DAP sync: Devices in the sidebar, device pages (Library, Files, Sync / Set Up), Sync Now, Undo Last Sync, Eject, recent syncs | not ported | Phase 7. Mac prefs `syncLibraryID`, `devicesCollapsed` |
| Sync choices: Copy music to it, Every playlist as a playlist file, Favorites, Fill the rest / Fill it with / Leave free / New selection, Audiobooks, Podcasts, Playlists, Artists, Albums, Genres pick lists, Folders inside it, Eject after syncing, Oasis's details in the copies, Playlists both ways, Smaller copies (Lossless music as AAC or MP3, As, Bit rate) | not ported | Phase 7; specified in PLAN.md |
| Wi-Fi sync with the Launcher (Pair, Connect, Disconnect, Unpair) | not ported | Phase 7 |
| Android players over MTP | not ported | Phase 7; Windows Portable Devices in place of libmtp |
| Send to (track, album, selection) | not ported | Slots kept in the menus and selection bar |
| Import from Apple Music…; Import a Library.xml… (File menu, sheet) | not ported | Phase 8. No Music library framework on Windows, so XML only (constraint for the direct import) |
| WavPack playback | not ported | Needs the WavPack library (a download to ask about) |
| Ogg Vorbis and Opus playback | constraint | Windows has no decoder; FFmpeg is the agreed fallback (decided) |
| SACD ISO tracks in the library | not ported | Decoder is ported; the scan returns none for `.iso` |
| Exclusive access as its own switch (hog mode) | constraint, decided | Bit-perfect needs exclusive mode on Windows, so one switch |
| Oasis Core Beta (a second app and release channel) | not ported | Not recorded for Windows |
| Licenses › WavPack | not ported | Follows WavPack |

### Extra on Windows

| Windows feature or setting | Reason | Notes |
|---|---|---|
| Let go of the DAC after (3 s to 5 minutes; 10 s) | constraint, decided | Exclusive mode silences other apps, so Oasis lets go while paused; the Mac holds the device |
| Show Oasis in the Start menu | constraint | Gives Windows Oasis's name and icon for its media controls |
| Closing the window hides to the notification area (with Play controls in the notification area on); otherwise closing quits | constraint, decided | The Mac never quits on close |
| Taskbar thumbnail buttons, Jump List, `--command` to the Oasis running | constraint | The Dock menu's counterpart |
| First-run tips: Show tips, Show tips again, the welcome card and seven tips | Windows first | docs/TIPS.md is one plan for the Mac, Windows and the Launcher; not in the Mac's source at `8fb9eb2` |
| Import from the Mac… | decided | The Mac is to get "Import from Windows" (asked, not built) |
| Installer: for me or for all users; updates through the setup when in Program Files | constraint, decided | The user asked for it |
| Ctrl+Shift+R as well as F5; Ctrl+[ and ] as well as Alt+←/→; mouse side buttons | decided | docs/KEYMAP.md |
| Exit in the ⋯ menu; "Arrow keys to the sidebar" in View | constraint | No menu bar |

### Behaving differently

| What | Mac | Windows | Reason |
|---|---|---|---|
| Bit-perfect | follows the file's rate while sharing the device | WASAPI exclusive mode; other apps quiet on that DAC | constraint |
| DoP | with or without Bit-perfect | needs Bit-perfect on | constraint (exclusive only) |
| EQ or speed with Bit-perfect on | device stays at the file's rate | exclusive at the file's rate, Oasis converting to integers, dither only to 16-bit; software volume if the device has none | decided |
| 10-band EQ | Apple's AVAudioUnitEQ | ten one-octave cookbook peaks; headroom applied inside | constraint |
| Resampler, time-stretch, mixer | AVAudioEngine | Oasis's own (sinc resampler, WSOLA) | constraint |
| Replay gain at a gapless join | not at the exact sample | changes at the exact sample | decided |
| DSD to PCM | — | last bits can differ (≤ −135 dBFS) | constraint (summing order) |
| Menus | menu bar | ⋯ menu in the toolbar, same items | constraint |
| Menu bar controls | menu bar extra | notification-area icon, small player and menu | constraint |
| Quick controls opens from | an output button in the toolbar | the speaker button in the bottom player | decided |
| Keys | ⌘, ⌥ | Ctrl; chosen keys: Ctrl+Enter, Alt+0–5, Ctrl+B, Alt+↑, F1, Ctrl+T, F5, Ctrl+Shift+S, Ctrl+M, F11, Shift+F11 | decided |
| Words | Title Case, Finder, Trash | sentence case, File Explorer, Recycle Bin | decided |
| Icons, type | SF Symbols, SF Pro | Segoe Fluent Icons, Segoe UI Variable | constraint |
| Settings store | UserDefaults | `prefs.json` | constraint |
| Data files | the Mac's JSON | Windows' own JSON (not interchangeable; import instead) | decided |
| Update token | Keychain | Credential Locker | constraint |
| Software update | signed app, zip | unsigned zips and a setup, SHA-256 | decided |
| Media controls | Control Center; skip lengths per kind | SMTC; book skips as Rewind and Fast-forward | constraint |
| Names sort | localizedStandardCompare | as File Explorer (StrCmpLogicalW) | constraint |
| Formats note in About | plays WavPack, Vorbis, Opus | says they are listed but don't play yet | not ported |
| Add a folder | "Add a Folder…" | "Add folders…", several at once | same behaviour; words differ |
| Holding the only output | never taken in exclusive (hog) mode | may be held, since that only quiets other apps; for the user to confirm | decided |
| Scan | — | 2–4 workers below normal priority | decided (2026-11-14, after the desktop's first scan) |

### The same on both (checked in the source)

Every Settings page and row not listed above (Sound, Replay gain, Playback, Audiobooks and podcasts, Library,
Organize, Tags and details, Browsing, Home, sidebar and Music, Appearance, Window, Quick controls, Software update,
Backup and restore, Shortcuts and guide, About) has the same name, options and default; so do the album, track and
playlist orders, the track columns, the smart playlist fields, the Quick controls tiles, the sleep timer's choices, the
EQ presets and the parametric EQ's limits, the sidebar's and Music's places and their defaults, and the track,
album, playlist, Up next and podcast menus.
