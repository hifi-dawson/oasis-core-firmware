# Features

Written 2026-11-14. What Oasis Core does today, grouped the way the player is used, with the decisions that settle each part. The full wording of each decision is in [Decisions](DECISIONS.md). How each page looks is in [UI direction](DESIGN.md); which player has what, and what has been tried on each, is in [Players](PLAYERS.md).

How to read it:

- Everything here is in `main`, the one code line for all five players since 2026-11-14 (D235), unless it says otherwise.
- **Not yet in its build** means the code has it but the build now on that player is from before the merge: the RS2 II, R1 and R3 Pro II run `main` as it was at `55d21a7`, and the AP80 Pro Max a build of the old `feature/ap80-line-out`, until the merged build is checked and installed on each ([Players](PLAYERS.md)). The M1 Plus runs the merged code.
- **PC only** means built and passing the offscreen tests on the PC, with stand-ins where a device is needed, but not yet tried on a player.
- The RS2 II has no Wi-Fi and no Bluetooth: nothing that needs a network is offered on it.

[What SonixOS has and Oasis does not](SONIXOS-FEATURES.md) is the list of 2026-11-04 from which the user chose what to build before SonixOS went, with what has been built since marked by its decision.

## Home

- One of three, in Settings, Home: a **cover wall**, on unless changed; a **list**; **tiles** (D102). The wall is the iPod classic's first screen stood on end: the menu beside a column of covers, each with a thin outline and a soft shadow under the menu (D110). Its covers change every 5 s, or as often as chosen on Customize Home, 2 to 30 s (D284; PC only).
- With nothing playing, one cover on the wall changes every 5 s (D228). With music playing, the album playing fills the wall and drifts slowly behind the menu at one speed (D121, D122). The menu over it is frosted unless changed, or see-through, or solid (D123 to D125).
- As a list or tiles, Home is a pinboard: playlists, artists, albums and tracks pinned from their menus, ordered by dragging in Customize Home (D04, D06, D64, D66); an optional player card; the converter at a glance (D27); USB DAC, the equalizers and other sections that can be added (D57, D84). A tip about pinning goes once sent away (D100).
- Search is the button at the top (D59).
- At 360 and 320 wide, Home's rows beside the wall take a smaller size or a second line rather than cutting a word (D184, D203).

## Browsing and the library

- **Music** opens as tiles or a list, its categories ordered and hidden by the user, with counts or without (D08, D66). All artists starts hidden on a fresh setup (D268).
- **Albums** in seven orders: year oldest or newest first, A to Z or Z to A, by artist A to Z or Z to A (D191), and Recently added (D288; PC only). A letter strip beside long lists, decades for the year orders (D48, D50); the place touched is lit on it, and it and the large letter stay 0.7 s after the finger lifts, so a tap shows (D266; tried on the RS2 II). Rows show the year (D64).
- **Numbers in names count as numbers** in every list by name ("Now 9" before "Now 10"): albums, artists, tracks, genres, playlists, books, shows, presets and Files (D412; PC only). A library from before has its order written again once, by itself, at the first start.
- **Sort by pinyin** (Organize): Chinese names among the Latin ones by their pinyin, and at their letter of the strip, in every list by name and Files. On by itself while Oasis Core is in Chinese; at once, without a scan (D498; PC only).
- **An album's page**: the cover, its facts and Play album at the top, the tracks open below (D98, D105); year and genre from the library (D44); albums of several discs as one list with disc headings, or a disc at a time (D46, D47).
- **Artists** (album artists, with album counts, or everyone named on the tracks, by Settings, Albums and artists, Artists, Artists page: D269; tried on the RS2 II), **All artists** (everyone credited, guests too), **Genres** (each with Play and Shuffle for its own tracks: D493; PC only), **Most played**, **History**, **Recently added** (every album, the newest on the card first by its earliest track; hidden until added in Settings, Music page, or to Home with Home's pencil, Customize Home: D323, D415; PC only), **Favorites**, **All tracks** (D43, D113), and **Shuffle all**, a place that plays every track shuffled (D286; PC only). Track details: tags, format, bitrate, replay gain tags, size and file (D113).
- **Artists and albums as covers** (D446): Artists, All artists, Albums and Recently added each as a list, as at first, or as covers side by side, by a button in their heading or in Settings, Albums and artists (**Show artists as** for artists, D452); two, three or four to a line (four not at 240 px wide). A genre's albums and search stay lists.
- **An artist's page** (D447) begins with one of their covers, their name, how many albums and tracks, and Play and Shuffle, a switch in Settings, Albums and artists, Artists, on; their albums as a list, covers or Sleeves, for every artist.
- **Hide bars while scrolling** (D448), in Settings, Display: the heading and the player bar fold away as a list is scrolled down and come back on the way up. On for a new setup, off on a player in use.
- **Track opens Now Playing** (D443): a tapped track opens Now Playing, or with the switch off plays while the page stays.
- What is playing is lit across its row wherever a list has it (D105).
- **Select**: rows ticked together in most lists, then Play, Play next, Add to queue, To playlist, Favorite and more for all of them (D155).
- **Library scan**: look for changes, scan chosen folders at any depth, or the whole card; covers made ahead; progress as "Scanning, n of m" (D60, D61, D90). The covers made after a scan say how far they have got, "Making covers, n of m", on the scan's page, in Settings and on the Library tile or row, and nothing once done (D281; built and tested on the PC, not yet tried on a player). Clear library, with or without a new scan (D61). Library folders chosen on a page of their own (D111); music is read from the card's Music folder until folders are chosen there, and with none the library says to make one (D321; built and tested on the PC, not yet tried on a player). After each scan every album's cover is held against its files: a folder renamed, another picture in the songs, or a `cover.jpg` put there, replaced or taken away shows once the scan is done (D468; on the RS2 II since 2026-12-24, a picture replaced and a folder renamed tried there). A song with no Album tag shows its own picture, the one in it or beside it, wherever an album's would show (D469; on the RS2 II since 2026-12-24, tried there in Files). A cover that is a PNG of 16 bits a colour shows, however large (D473; on the RS2 II since 2026-12-24, tried there by hand; a very large one takes a few seconds to appear in Now Playing the first time). Organize: use track artist, split artists and genres, join albums, ignore articles (D116). Empty and in-between states say so, with Scan the card (D62).
- **Organize** (D116): artists and genres split at the marks chosen, names not to split, albums joined. A new setup splits artists and genres, as the apps do (D431; PC only); a player in use stays as it is.
- **Statistics and Duplicates** (D291; PC only), in Settings › Library › Tools: the library's tracks, albums, files and size, its formats, sample rates and word lengths, and any file no longer on the card; and the tracks that are there more than once (the same title, artist and length), each copy to play or hold for its menu.

## Sleeves

- Sleeves, every cover in a row as the iPod showed them (D190; called Cover Flow until D259, a name that is Apple's): a Sleeves section in Music for every album, and an artist's albums on the artist's page (since D192 a switch, Sleeves on artist pages, in place of a choice on each page). Side covers turned with real perspective and reflections; drag, throw, tap a side cover to bring it to the middle, tap the middle one to turn it over to its tracks.
- The letter or decade it is at shows in a pill while it moves, following the album order (D191). Covers 256 px, four showing each side; Settings, Albums and artists, Sleeves has Immersive Sleeves, covers only (D192).
- **Sleeves slider** (D413): a line along the bottom with the place in the whole row, to press or drag, for rows of 8 albums or more. A switch in Settings, Albums and artists, Sleeves, off unless changed; with Immersive Sleeves on as well, the covers and the slider.
- **Covers in a fast slide of Sleeves** (D418): each is drawn from a packed copy on the card, as sharp as the moving row has it, until its own is read, in place of a grey card.
- **Names under the middle cover** follow Long names (D442), **reflections** are a step brighter (D440), and **a throw** carries further and settles sooner (D441). **Covers keep their shape** (D449), a switch, off: a cover that isn't square shown whole, standing on the row's foot. All PC only.
- Measured on the RS2 II: 55 to 58 frames a second while moving. On the narrower screens its stage is the screen's width (D214). On the M1 Plus, 58.2 frames a second after D232.
- On the AP80 Pro Max: not yet in its build.

## Now Playing

- The art first, then the title, the artist, the album and its year (D414; the year PC only), the seek bar with the stream's format between the times, and five controls (D22, D38). The page and the bottom bar take the album's color, a switch in Display (D96). Covers and colors held across a skip until the next cover is ready (D129). The next track's cover made while one plays, and a cover larger than the 256 px made ahead kept on the card once made (D313; on the PC).
- The format pill between the times has its words in its middle, the times level with them (D437).
- Swipe the art left or right to skip (D128). A held skip key seeks (D42). Next and Previous leave a paused track paused, and Play album turns shuffle off, each a setting (D128). Previous more than 3 seconds into a track starts it again, however it is asked for (D426; PC only).
- **Shuffle albums** (D407; PC only): a switch in Settings, Music playback, and a tile for the pull-down. When an album, or a folder played from Files, ends (or Next on its last track), another starts at random from its first track, each once before any comes round again; with shuffle on too, it plays shuffled. Previous in the first 3 s of its first track goes back to the one before. A podcast show ends where it ends (D451). **Play a random album** in an artist's menu. The engine's code is the randomseasons R1 firmware's ([Shuffle albums](ALBUM-SHUFFLE.md)).
- **Next album in order** (D450): a switch in Settings, Music playback, off, never on with Shuffle albums. When an album ends, the next in the Album order in use; when a folder played from Files ends, the next folder that holds music. It stops after the last.
- **Immersive** (D174): art, words, the seek bar with the place in the queue, and the five controls only. A tap on the art opens the lyrics, a hold the track's menu. A switch in Settings, Now Playing, off unless changed.
- **Larger controls** (D145): bigger buttons, seek bar and bottom bar; on at first on every player but the M1 Plus.
- The **volume bar**: a slim bar up the screen's edge on the wheel's side, which a finger can move too (D132, D158). Under 640 tall it is as long as the art (D231).
- **MQA** (D423; seen on the RS2 II): a FLAC whose tags say it is MQA has MQA in the codec's place between the times, and "FLAC · MQA" on the signal path. It does not say the MQA is unfolded.
- **Signal path** (D289; PC only): a tap on the format opens what happens to the sound: the file, replay gain, the equalizers, balance, crossfade and speed as they are on, the output (jack, line level, USB DAC, Bluetooth and its codec, DSD as PCM or DoP) and the converter with its settings, each a tap from its own page.
- **Sleep timer** in the menu of what is playing (D114): 15 to 60 minutes, or the end of the track (D283; PC only).
- Under 640 tall Now Playing has no card at its foot, and below 360 wide the bottom bar has no Up next button, which stays on Now Playing (D201).

## Up next

- One tap away from Now Playing, the bottom player and the pull-down, even with both optional players hidden (D05, D24). A swipe in from the right edge of Now Playing opens it, following the finger (D24, D133).
- Each row has a grip to drag it by, in its ...'s place; a hold on a row opens the track's whole menu, with Move earlier, Move later and Remove from Up next at its top; a swipe to the left takes a row out; a notice offers Undo for 5 seconds (D429, D435). Each row can say its place in the queue and its length, two switches off at first (D435).
- Add, remove, move and play next, keeping each entry's identity, duplicates included. Add to queue goes to the end, and Play next straight after what plays, an album in its order (D422; tried on the RS2 II), every time it is pressed, so the last pressed plays first (D484; PC only).
- The queue and position come back at the next start, paused (D28).
- **Save as playlist** makes a new playlist of the whole queue, in its order (D285; PC only).

## Playlists

- Oasis's own playlists: add to, make new, rename, delete, remove and move tracks (D30, D41). Seven orders, Manual arranged by dragging (D32, D157). Play in order or shuffled (D128).
- **Kept in step with `.m3u` files** in the card's Playlist folder both ways, on unless changed (D154): a change on the player is written to the file; a file added, changed or removed on a computer is read in at the next look.
- **The stock player's `playlist_data` read too**, one way, with that setting (D351): a file new or changed there is read in at the next look; Oasis never writes or deletes anything in it.
- **Playlist cover**, in each playlist's menu: no cover, the first track's album cover (the default), or a JPEG or PNG chosen through Files and cut to its centre square; shown in the Playlists list and on a pin on Home (D267; tried on the RS2 II).
- Playlists, favourites, plays, history and star ratings follow a song or folder moved with Files (D229, D290).
- **Star ratings** (D290; PC only): five stars in a track's menu, kept by Oasis and carried both ways by DAP sync, a sync's taken in as one write (D439).

## Search

- From Home: a field and the keyboard, with artists, albums, tracks and playlists found as the text changes (D39). Sonix's own matching, with katakana found by hiragana and the other way round, in playlists' names too (D515; a playlist found so on the AP80 Pro Max, the rest PC only).
- The keyboard: nine layouts (D117, D514). Two are Japanese, typing hiragana, katakana with Shift, and Latin letters by a key of their own: 日本語 ローマ字, where romaji on the letter keys becomes kana, and 日本語 かな, a ten-key pad where taps on a key or a slide off it pick the kana. Kana only: no kanji conversion. 日本語 as the language chooses the pad, and Settings' search finds a setting by its name or its reading typed in kana (both keyboards typed on the AP80 Pro Max; the settings' search PC only). Below 360 wide its keys run edge to edge with a letter shown above the finger, and every password field has an eye to show it (D221; the eye seen on the M1 Plus, and not yet in the other players' builds). On 123, Shift opens a second page of signs, so every character a password can have is there; a password can be as long as Wi-Fi allows and has Latin letters in every layout (D491, D492; PC only).

## Audiobooks and podcasts

- **Audiobooks** (D67): the book to continue, all books, authors, series, finished; a book's place, parts and chapters; speed 0.75x to 2x; a sleep timer to the chapter's end.
- **Podcasts from the card** (D68): a computer fills a `Podcast` folder, a folder to a show; new episodes counted; an episode's place kept. An episode heard again on a computer is new again here after a sync, and one an older computer calls finished keeps the place it was heard to (D436; PC only). Nothing is fetched over a network. A show whose every episode has a track number runs first to last, by season and number, and Play starts the first not heard (D427; seen on the RS2 II); any other is newest first.
- **Delete an episode** from its sheet (D280): asked first, as Files asks; Files' own delete takes the file off the card, and the episode leaves its show, the lists, Home's pins and the queue. Built and tested on the PC, not yet tried on a player.
- **Video podcast episodes** (D334): an `.mp4`, `.m4v` or `.mov` in the Podcast folder is an episode whose sound plays, with the episode's own cover (else the show's) and no picture; its rows have a small video mark. PC only.
- **Rewind after a pause**: off, or 3, 5 or 10 seconds, for books and for podcasts apart (D430; PC only).
- Oasis keeps its own places for both. The EPUB reader SonixOS had was let go by the user (2026-11-02).

## Lyrics

- A page from Now Playing, for music only (D81): a `.lrc` beside the track, then what the file carries, then a `.txt`. Timed lyrics light the line being sung and a tap on a line goes there. No lyrics are fetched from the internet.

## Files

- The card as folders, from Home (D82): audio plays with its folder queued; text and pictures open.
- **Delete and move** files and folders, several at once: a hold on a row ticks it and shows a tick box on every row, a tap ticks more, and the bar at the foot moves or deletes those ticked (D358; in a folder below the card's top too since D366, where a tap had opened the row instead). **Play next, Add to queue and To playlist** are in the same bar (D497; PC only): songs, and folders with all the songs in them, up to 2,000 at once. From D229: Delete always asks first, saying what goes; Move walks the same pages to the folder it goes to. Oasis's own folders, its backups among them, are never offered, nor listed unless Settings, Albums and artists says so (D371). Afterwards the library reads only what changed, quietly. Tried on the RS2 II. Since D280 a delete also takes its files out of the queue, and a change in the Podcast folder goes to the episodes' own index rather than a music scan (built and tested on the PC, not yet tried on a player). Move to Music, Audiobooks or Podcasts puts a file or folder in the card's own folder for it in one step, making it if needed (D321; built and tested on the PC, not yet tried on a player).
- **Album covers** on Files' rows: a song the library knows shows its album's cover in its icon's place, and a folder that is one album shows that album's; from the covers the library made ahead, never a picture decoded for a row, and looked up only while the list is still (D406; tried on the AP80 Pro Max).
- **Rows as a track list's**: as tall, the cover at a track list's size, the name in bold cut as Long names cuts a track's, the file's size under it (D438).
- **Lyrics and pictures in Files** (Settings, Albums and artists): on unless changed; off, `.lrc` files and pictures are left out of Files, except while a playlist's picture is chosen (D406; tried on the AP80 Pro Max).

## Settings, the pull-down and the look

- **Settings in seven groups** (D455, D457, D463): Sound, Playback, Library, Appearance, Controls, Connections and System, each of short pages; one short line under a setting where its name doesn't say it all, and the rest behind an "i" beside the section's heading. **A search of its own** (D456), at the top of Settings, finds a setting by its name, its words or others people have for it, in the language chosen or in English, says where it is, and opens there with its row lit (checked on the PC; tried by the user on the M1 Plus, 2026-12-23, and on no other player yet).
- **The pull-down** from the status line: brightness, gain, and shortcut tiles chosen by the user; a tile is a switch (on is tinted and ringed in the accent) or a way somewhere (D11 to D14, D167, D173). Its head has Home and the x; over Home the x alone (D374). Quick controls has a switch that puts them at its foot instead, as wide buttons away from the gain (D391).
- **Notices** stay by what there is to read: 5 s at the shortest, 10 s at the most, a sync's counts 7 s or more (D373; tried on the R3 Pro II), and show over the pull-down too (D383).
- **The status line**: the volume at the left, the time in the middle with the pull-down's handle under it, then tags (USB DAC, Line out, S/PDIF) and the radios, which are left out where a tag leaves them no room before the time (D494); the time can be hidden (D146, D169).
- **Themes**: Day, Oasis Core and Night (true black), with contrast measured for each (D65, D94, D95). Larger text (D37). Reduced motion (D10). **Automatic**: Day from 7:00 to 19:00 by the clock, Oasis Core outside (D282; PC only). **Album color behind pages** (D444), a switch, off: the playing album's color behind the lists for finding music.
- **Screensaver**: off, album art or pictures from a folder on the card; **boot logo** from a picture on the card (D118), or the Oasis Core boot screen built in, on the RS2 II, R1 and R3 Pro II (D270; tried on the RS2 II, and chosen on the R1 and R3 Pro II). New images for the R1, R3 Pro II and AP80 Pro Max carry it (D270, none flashed). While a phone plays over Bluetooth, or a device through DAC mode, it shows that instead, with a mark in the cover's place (D409; tried on the AP80 Pro Max).
- **12 languages**: English, Chinese, Czech, German, Spanish, French, Italian, Japanese, Dutch, Polish, Brazilian Portuguese and Russian (D119). All written by Claude and not yet read by a native speaker. Counts grouped as each language writes them, "11,120", "11.120" or "11 120" (D314), under artists, playlists and albums too (D163, D500), in what is said of a playlist (D501), and on the Music page and an artist's, right with any number (D502). Track details' bits, channels and peak too (D503), and what About says of the cards (D504).
- **Second card** (the RS2 II): read with the first as one library, its songs out of the lists while it is out and back with it; a row of its own in Files; shared with a computer by itself (D411).
- **About**: device, serial number, converter, system version, build, the card, the second slot and its card's use (D411); Licenses (D115, D135). Log to the card and Reset all settings (D115).
- The **compact size** on the M1 Plus: type and the page's frame a step smaller (D204). At 320 wide, list rows have no "...", a hold opens the menu (D233).

## Controls and buttons

- Every button's action chosen in Controls, from one list, with a double click on one of them (D117, D144). Volume buttons repeat when held (D144). The wheel stays the volume.
- **Key lock** on a button, on the Fn slider or in the pull-down turns the others off; the same one turns them on again, and the notice names it (D474; on the RS2 II since 2026-12-24, tried there with a button).
- The RS2 II's **Fn slider**: the stock player's three actions and more, and an action when held (D33, D117).
- On the R1, which has no previous key, Play pressed twice is Previous at first (D167).
- **Lock buttons when dark**, chosen button by button (D52).
- The skip keys as HiBy's guide labels them, where the hardware reports them the other way round (D71, D171).

## Sound

- **Gain**: Low, Mid and High on the RS2 II's Darwin; Low and High on the R1, the AP80 Pro Max and the M1 Plus (D26, D143, D180, D208). In the pull-down too.
- **The converter's own page**, by its maker's names, called DAC where it is not Darwin's (D181, which also saves its choices at once; the R1's build still says Converter and is from before that fix, until it has the merged build):
  - RS2 II: Darwin's eleven filters (Darwin Default, 1 to 9, Ultra), NOS, the Harmonic controller, gain, DSD gain (D26, D27).
  - R1: the CS43131's four filters, NOS, gain, DSD compensation and DRE (D143, D170).
  - AP80 Pro Max: the ES9219C's Fast and Slow roll-off, gain, DSD compensation (D180).
  - M1 Plus: the ES9069Q's eight filters by Shanling's names, gain (D208).
  - R3 Pro II: its two CS43198 with the R1's four filters, NOS, DRE, gain and DSD compensation (D236).
- **DSD output**: DoP or PCM (D170). To a USB-C DAC as DoP only where the DAC can turn it down itself, else as PCM (D483).
- **Line out** (D193): a switch in Settings, Volume and replay gain, and a pull-down tile. It asks first, holds the volume at the line level, ends by itself when the jack changes, and is refused, saying why, with nothing in the jack, on Bluetooth or on USB-C. The 4.4 mm socket too on the RS2 II, R3 Pro II and M1 Plus, as their makers have it; none at all on the F28 (D384). The R3 Pro II was tried on it on 2026-12-14; the M1 Plus has not been. On the AP80 Pro Max it was tried from the old `feature/ap80-line-out`; the unit runs `main`'s code since 2026-11-14, and its own line out has not been tried there yet. The tile was tried by the user on 2026-12-14: on with a 3.5 mm cable, and refused without a word on 4.4 mm, put right in D383.
- **Digital output** (D494): on the M1 Plus alone, a switch in Volume and replay gain that sends the sound out of the 3.5 mm socket as coaxial S/PDIF, kept across starts, as Shanling has it. Both sockets are silent for headphones while it is on, the volume does not change it, and the status line says S/PDIF. It switches on the player and plays to 192 kHz there; no receiver has taken it yet.
- **Replay gain**: off, track, album, or track when shuffled (D114); a page of its own (D149), with a pre-amp of -12 to +12 dB (D287; PC only). Tracks without it are measured on the player, by hand or, when turned on, by itself while it charges (off at first, D378), by ReplayGain 2.0's rules, and kept in Oasis's database or written into FLAC and MP3 tags as chosen (D148, D149, D152, D161).
- **Equalizer, parametric EQ and MSEB** on Sonix's engines, with presets kept by Oasis; parametric presets in Equalizer APO's format, so AutoEq's files load as they are (D78, D79, D84). Every band and value (the Equalizer's and MSEB's bands, the parametric frequency, gain, Q and pre-gain) is typed on a keypad, with no slider (D353 to D355). The user's parametric and graphic presets travel with DAP sync, and a parametric preset of more than ten filters says "Uses 10 of N filters" on the Presets page (D362). The Equalizer's presets are GraphicEQ files in `/.oasis/EQ`: one copied there is an import, each saved one a file to copy off, an AutoEq curve sampled at the ten bands, a half-dB file saying "Rounded to whole dB" (D363). AutoEq's online search is left out.
- **Channel balance** and a **volume limit** for each output (D114), in force on the one in use, as is its own saved volume (D389). Over USB-C both hold everything played, DSD and a phone's music too (D483; PC only).
- **Headphone remote**: the buttons on the headphones' cable, a switch in Controls, on unless turned off; only where the player can read them (D390).
- **Playback**: gapless (on unless turned off, D425), crossfade 1 to 12 s, resume where you left off, volume at start (D168).

## USB

- **USB audio out** to a DAC or USB-C headphones, with the music paused when the output carrying it is unplugged (D55). What is playing moves to it as it is plugged in, from Bluetooth headphones too, and stays there while they are connected (D485, D487; PC only).
- **DAC mode** for a computer: the computer's sound through the player's own converter (D56, D75); on Home if added (D57). Not on the M1 Plus, whose kernel cannot make it (D226). While it is on, playing here is refused wherever it is asked for, a Queue row and a book's Play included, and the page stays where it was (D400).
- **Charge in DAC mode** (D513, D516; tried on the AP80 Pro Max alone, with nothing playing): a switch on the USB DAC page, its name alone on the row, on as it starts. Off, the battery takes nothing from the phone or computer the player plays for, and the player runs on its own battery, by HiBy's own figures for it; "Battery low" and the switch-off at empty come as with no cable. On the RS2 II, R1, AP80 Pro Max, V1 and R3 Pro II; not on the F28.
- **The USB DAC screen** (D397; tried on the RS2 II): the rate the connected computer, phone or tablet chose and PCM or DSD, with Filter, gain and, on the RS2 II, Darwin a tap away. While DAC mode is on it is Now Playing: the bottom player and Home's card say USB DAC and open it. It comes up as DAC mode is turned on.
- **Share the card** with a computer: a sheet asks once per cable; the card goes as a plain drive and comes back on an eject, an unplug or Take the card back, after which the library looks for changes (D73). The port is held for the computer while it has the card, which a Mac needs (D223). A card another program holds is not offered (D209; not yet in the HiBy players' or the AP80's build). On the M1 Plus the card goes in ADB's place (D217).
- The RS2 II's USB-C port is not renegotiated by a charge-state flip (D150).

## Wi-Fi, Bluetooth and network services

Not on the RS2 II, which has no radio. Sonix's own code, compiled in unchanged; only when Oasis runs alone (D138).

- **Wi-Fi**: a page with the networks, joining, a network's facts, Forget; networks shared with the system's `wpa_supplicant.conf` (D139). The clock is set from the network.
- **Bluetooth**: a page with my devices and others, the codec and rate of the link, a choice of codecs, Shared volume (D140). Music goes to connected headphones by itself.
- **Receive from a phone** (D141): a phone's music out of the player's own DAC, the player found by others while the page is open (D369) and once it can take a stream (D375), and phones already paired asked from the player (D376). Leaving the page disconnects the phone, and coming back within a minute asks for it again, in the best codec (D379). On the AP80 Pro Max Wi-Fi is off while a phone plays, and back as the page is left (D420). Tried on the AP80 Pro Max with an Android phone, over LDAC and aptX. **AirPods** with their batteries and modes (D141): PC only.
- **AirPlay** (D142; not on the M1 Plus or the F28): a listener's phone has played to an AP80 Pro Max (hifi-dawson/oasis-core-firmware#31). The page shows the cover the phone sends (D496), and the player comes back to the phone's list by itself after Wi-Fi drops or its address changes (D495); both tried on an AP80 Pro Max with a made-up sender, not yet with a phone. **DLNA** (D142): PC only. **Wi-Fi transfer**: a computer on the same network reads and writes the card through a web page (D142, D147, D227), however long a file takes (D480); one cancelled in the browser is ended and its file removed (D481). On the R1 list, upload and download were tried with a 330 MB file; on the M1 Plus list, create, upload, download and delete were all tried, and Move and Rename are not offered there. Sonix's own lister under Oasis (D227) is not yet in the other players' builds.
- Wi-Fi and Bluetooth tiles in the pull-down: a tap switches, a hold opens the page (D167).
- On the AP80 Pro Max, Oasis uses HiBy's own radio stack and gives it back as it was (D182, D183). On the M1 Plus, Sonix brings up the Realtek radio itself (D212, D213). Sonix's Wi-Fi join fixes (D222) are for every player and not yet in the builds on the R1, R3 Pro II or AP80 Pro Max.
- SonixLink is left out (the user, 2026-11-05). Streaming services (Tidal, Qobuz, internet radio) are not part of Oasis.

## Sync with Oasis Core on a computer

- **DAP sync** (D220): when the card is lent, the player writes who it is and what was played (plays, favourites, star ratings since D290, history, book and episode places) under `.oasis`; when it comes back, it takes in what the computer wrote, each file once, and a play count never goes below the player's own. The file format is in the Mac app's `sync-spec/README.md`.
- **Sync with Oasis** (D224): with a card set up by Oasis Core on a computer, the sheet for a computer on the cable offers Sync with Oasis first. The computer syncs the card and ejects it, and the player reads again only the folders that changed, quietly when they are few (D229).
- **Wi-Fi sync** (D297): on a player with Wi-Fi, Settings › Connections › Wi-Fi sync serves the card to Oasis Core on a Mac or a PC on the same network, which syncs it as a card in a reader, books and podcasts to Audiobooks and Podcasts at its top (D328). Paired once with six digits shown on both; music plays on, and the computer waits while it plays; standby as ever, held off while a sync is under way. Tried against Oasis Core for Windows' engine on the PC, not yet on a player.
- **Pick music on the player** (D327): on a player with Wi-Fi, Settings › Connections › Pick music browses a paired computer's shared library by artists, albums, genres, playlists, books, podcasts and search, with a tick on each; Send writes the ticks to the card as changes to what is chosen and asks the computer for a sync, which copies them. It needs Share my library, Let this player choose its music and Pro on the computer. Tried on the PC only.
- Tried on the RS2 II with Oasis Core Beta on a Mac. On the M1 Plus, which has no serial number to read, the player's ID comes from its Wi-Fi radio's address (D225); its snapshot was written, and no computer's sync has been tried there.

## Updates, settings and backups

- **Software update** from `oasis-update.bin` on the card, with no computer and no flash: checked, kept on trial for a minute, the previous program back after three failed starts, and Go back (D107, D130). Since D315 the file is signed and says its version and program: one unsigned, badly signed, for another player or older is not installed, and About and Software update say the version, "0.9 beta 1", with the build under it. On the M1 Plus it writes the program on the card, the one before kept (D315, not yet tried on the unit). It also takes one a computer's sync brings, in `.oasis-sync/firmware`, the newer of the two offered (D330; no app brings one yet, and it is tried on the PC only).
- **Firmware update** from the player's image on the card, checked against the player first (D109).
- **Settings kept on the card** too, each player in its own folder, and brought back after an erase (D108, D172).
- **Check card**: the card read through for damage with no computer, exFAT by exfatprogs and FAT32 by fsck.fat, built into Oasis; a repair only when you say so, after a warning to copy the music off first, and offered too when the card turns read-only (D402). Tried on the R1 with a spare card: a look, the read-only offer and a repair.
- **Backup and restore**: a folder in Oasis Backups on the card, by hand or every day (keep 7), and before an update (keep 3); settings always, the library if chosen, star ratings with it (D428); offered at a fresh start (D153). A backup an app made under a name is listed by that name (D458), and over Wi-Fi sync the player takes such a one in from a computer (D460); both PC only. One made on another model leaves this player's volume, gain and filter as they are (D477; PC only).
- Brightness and volume kept across starts (D86, D89). A crash leaves its place in the log (D80).

## Power, screen and battery

- **Screen off** after a chosen time in seconds or minutes (D29, D35), the panel powered down as Sonix does it (D34). On the M1 Plus the screen lights only once a frame has reached the panel, so no static shows (D211, D219), and the screen comes on at the power press (D234).
- **Standby**: suspend to RAM when dark and idle, waiting while a scan, a cable or a radio service needs the player (D51, D63, D138); the alarm wakes it to check the battery (D114). Tried on the RS2 II, the R1, the AP80 Pro Max and the M1 Plus.
- **The battery** in the status line; the status light; a charge limit and charging at 500 mA where the charger allows (D53, D54). The status light is the SGM31324's on the RS2 II and R3 Pro II and the R1's red and blue LEDs (D279).
- **Power menu**: Power off and Restart from a one-second hold of power; Oasis's own shutdown at an empty battery; **Auto power-off** after 15 minutes to 6 hours idle (D76, D114). Restart in SonixOS or in HiBy OS where the image keeps one (D166, D186).
- **Date and time** set on a page of wheels, kept across a power off (D77), on a 24-hour clock or a 12-hour one that says AM or PM wherever the time is (D416); on players with Wi-Fi, set automatically from the network, the time zone too, with a switch for it (D393; tried on the R3 Pro II). By hand, the **time zone by a place** from an A to Z list of cities, after which daylight saving changes by itself on the right dates with no network, on every player, or a fixed offset and a switch as before (D410; not yet tried on a player). A place that changes its rules is right from the next firmware on.
- On the R1 the backlight's top level is never used, as it can stay dark there (D165).
- On the M1 Plus, frames are paced to the screen and the player rests when nothing moves (D232, D234; the other players share the code, which is not yet in their builds and not measured there).

## Not in Oasis Core

By the user's choice: the EPUB reader, the metronome, the Game Boy emulator, theme packs, rounded corners and clock position as settings ([SonixOS features](SONIXOS-FEATURES.md)); SonixLink. Not possible on the RS2 II, which has no radio: Wi-Fi, Bluetooth, AirPlay, DLNA, streaming, Last.fm, podcast search, AutoEq and lyrics downloads, firmware by download. Neither chosen nor ruled out, and not built: volume steps, mono, crossfeed, soundfield, random album, double tap to wake, an accent color, ADB as a switch, Japanese typing.

## By player

| | RS2 II | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | Surfans F28 |
| --- | --- | --- | --- | --- | --- | --- |
| Screen | 480x800 | 480x800 | 480x720 | 360x640 | 320x480, compact size | 320x480, compact size |
| Converter page | Darwin | CS43131 | two CS43198, under DAC (D236) | ES9219C | ES9069Q | ES9018K2M: two filters (D261) |
| Gain steps | 3 | 2 | 2, Low and High (D236) | 2 | 2 | 2 |
| NOS / DRE | NOS | NOS, DRE | NOS, DRE (D236) | | | |
| Line out (D384) | 3.5 and 4.4 mm | 3.5 mm | 3.5 and 4.4 mm | 3.5 mm | 3.5 and 4.4 mm | none |
| Digital output (D494) | | | | | 3.5 mm, coaxial; no receiver tried | HiBy has one, not driven |
| Fn slider | yes | | | | | |
| Volume | wheel | buttons | buttons | wheel | wheel | wheel |
| Wi-Fi and Bluetooth | none | yes | yes | yes (HiBy's stack) | yes (Realtek) | Bluetooth written on its BlueZ 4, connection and sound not tried (D278) |
| DAC mode for a computer | yes, tried | offered, not tried | offered, not tried | offered, not tried | no (D226) | yes, tried (D298) |
| Sleeves, DAP sync, Sync with Oasis, Files' delete and move | yes | yes | yes | in `main`, not yet in its build | yes | in its build, not tried |
| Wi-Fi sync (D297) | no radio | built, not tried | built, not tried | built, not tried | built, not tried | no Wi-Fi (D271) |
| Pick music on the player (D327) | no radio | built, not tried | built, not tried | built, not tried | built, not tried | no Wi-Fi (D271) |
| Larger controls at first | on | on | on | on | off |
| Software update from the card | yes, tried | offered, not tried | offered, not tried | offered, not tried | built (D315), not tried |
