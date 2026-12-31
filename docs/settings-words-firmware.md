# Settings' words on the players, before and after

Every line under a setting's name and everything behind an "i" in the new Settings (D463), in English, beside what the page said before. Made from `native/rs2ii/tools/settings-before` and `native/rs2ii/src/settings_words.c`, 2026-12-23. Settings that say nothing more than their name, before and after, are left out. A player is named where the words are only its own. The V1 shows no line under a name: its "i" says it.

The other eleven languages' words are Claude's translations, not read by a native speaker.

## Darwin

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Filter | NOS | Non-oversampling: the filter steps aside | Non-oversampling: the filter steps aside |  |
| Harmonic controller | *the section* |  |  | Adds even harmonics by easing the negative half of the wave, on the headphone and line outputs only. Subtle by design. |

## DAC

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Filter | *the section* |  |  | The CS43131's own filter. It changes the highest frequencies and the delay a little; fast roll-off, low latency is the factory setting. *(R1)*<br>The CS43198's own filter. It changes the highest frequencies and the delay a little; fast roll-off, low latency is the factory setting. *(R3 Pro II, V1)*<br>The ES9219C's own filter. HiBy's slow roll-off and minimum phase are the same setting here; fast roll-off is the factory setting. *(AP80 Pro Max)*<br>The ES9069Q's own filter, as Shanling names it. Linear phase fast roll-off low ripple is the factory setting. *(M1 Plus)*<br>The ES9018K2M's own filter. Its driver offers fast and slow roll-off; fast roll-off is the factory setting. *(F28)* |
| Gain | *the section* |  |  | High gain lifts the whole volume scale by 6 dB, for headphones that need more. |

## Filter

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Filter | *the section* |  |  | The oversampling filter the Darwin FPGA runs. A file of the same name in the card's filter folder replaces the built-in one. |

## Replay gain

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Replay gain | *the section* |  |  | Track evens out every track. Album keeps an album's loud and quiet parts as they were made. Track when shuffled is Track while shuffle is on and Album while it is off. |
| Replay gain | Pre-amp |  |  | Added to every track's replay gain, before its peak keeps it from clipping. Tracks without replay gain are left as they are. |
| Tracks without replay gain | Measure while charging | By itself, at the lowest priority | By itself, at the lowest priority |  |
| Tracks without replay gain | Save measured values |  |  | Kept beside the library and used as the tags would be. Your music files are not changed. |
| Rescan | Redo what's missing |  | Measures what has no replay gain | Every track is read again, and what has none is measured. |
| Rescan | Measure everything |  | In place of the tags' own | Every track is measured, and Oasis's figures take the place of the tags'. |
| Rescan | *the section* |  |  | A rescan starts at once, on battery too, and waits for a charge under 20%. It takes time: measuring everything takes about a day for 10,000 tracks. |

## Channel balance

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Channel balance | *the section* |  |  | Leaning one way turns the other side down, so nothing clips. |

## Volume limit

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Volume limit | *the section* |  |  | The volume can't be raised past these, from the wheel or the screen. *(RS2 II, AP80 Pro Max, M1 Plus, F28)*<br>The volume can't be raised past these, from the buttons or the screen. *(R1, R3 Pro II, V1)* |

## Volume and replay gain

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Volume | Line out | The jack at a fixed full level, for an amplifier *(RS2 II, R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus)*<br>No line out on this player *(F28)* | Fixed full level, for an amplifier | Puts the jack at a fixed full level, for an amplifier. |
| Volume | Digital output *(M1 Plus, D494)* |  | 3.5 mm jack as coaxial S/PDIF | Sends the sound out of the 3.5 mm jack as coaxial S/PDIF, for an amplifier or DAC with a coaxial input.<br>Headphones are silent in both jacks while it is on, and the volume doesn't change it.<br>DSD needs a DAC that takes DoP, or DSD output set to PCM. |

## Music playback

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Between tracks | Gapless playback |  | No silence between tracks | Runs one track straight into the next where both have the same format. Off, each track plays to its end and the next starts afresh, with a short silence between them. |
| Between tracks | Crossfade |  |  | Fades each track in and out over its first and last seconds. |
| Albums | Albums play in order | Starting an album turns shuffle off | Turns shuffle off as an album starts | Turns shuffle off as an album starts, so its tracks play in order. |
| Albums | Shuffle albums | Next album or folder plays at random. | The next album is picked at random | At the end of an album or folder, the next one is picked at random. It and Next album in order are never both on. |
| Albums | Next album in order | At an album's end the next one, or the next folder in Files | Goes on to the next album or folder | At the end of an album, the next in the album order plays; in Files, the next folder. It and Shuffle albums are never both on. |
| Starting and skipping | Resume where you left off | Off: the last track starts again from the beginning |  | The last track goes on from where it stopped. Off, it starts from its beginning. |
| Starting and skipping | Stay paused when skipping | Next and previous don't start the music | Skipping doesn't start the music | Next and previous don't start the music while it is paused. |

## Audiobooks and podcasts

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Audiobooks | Audiobooks |  |  | Books go in an Audiobooks folder at the top of the card, each in a folder of its own. In Now Playing the skips take the place of previous and next, the keys too; speed and the sleep timer sit either side. |
| Audiobooks | Rewind after a pause |  |  | Goes back a little as a paused book plays again. |
| Podcasts | Podcasts |  |  | Shows go in a Podcasts folder at the top of the card, each in a folder of its own. In Now Playing the skips take the place of previous and next, the keys too; speed and the sleep timer sit either side. |
| Podcasts | Rewind after a pause |  |  | Goes back a little as a paused episode plays again. |

## Scan and folders

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Scan | Look for changes |  | New, removed and retagged files |  |
| Scan | Scan folders |  | Read chosen folders again |  |
| Scan | Scan the card |  | All your library folders, from scratch |  |
| Tools | Statistics |  | Formats, sample rates and missing files |  |
| Tools | Duplicates |  | Tracks that are here more than once |  |
| Options | When Oasis opens | Look for changes, a few seconds in | Look for changes, a few seconds in |  |
| Options | Notice retagged files | Read again when edited | Read again when edited |  |
| Options | Keep M3U files in step | Playlists as .m3u files in the Playlist folder, both ways | Each playlist as a file, both ways | Keeps each playlist as an .m3u file in the card's Playlist folder. One changed on a computer is read in at the next scan. |
| Options | Same song check | When adding to a playlist | When adding to a playlist | Asks before a song goes in a playlist that has it from another album, by its title and artist. A live version or a remix is another song. Album artist suits a library whose track artists also name guests. On compilations, the track's artist is compared. |
| Reset | Clear library |  | Empty it, then scan to fill it again |  |

## Organize

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Artists | Use track artist | In Now Playing, not the album's | In Now Playing, not the album's | Names the track's own artist in Now Playing. Off, it names the album's, though a compilation's tracks keep their own. |
| Artists | Split artists | Each artist lists the track | “A feat. B” is listed under both | Lists “A feat. B” under both in All artists. |
| Artists | Split album artists | A record by two artists, under each | Files an album under each artist | Files an album by “A & B” under each in Artists. |
| Genres | Split genres | Each genre lists the track | “Rock; Blues” is listed under both | Lists a track tagged “Rock; Blues” under both. |
| Albums | Join albums | Same name and folder, one album | By name and folder, whatever the artist | Groups tracks by album name and folder, whatever their artists. |
| Albums | Ignore articles | The Beatles under B | The Beatles is filed under B | Files The Beatles under B, after the next card scan. |
| Albums | *the section* |  |  | Your files aren't changed by anything on this page: the lists are made again from their tags when you leave it. |
| Chinese names | Sort by pinyin *(D498)* |  | 周杰伦 is filed under Z | Puts Chinese names among the others by their pinyin, at once and in Files too.<br>On by itself while Oasis Core is in Chinese, until you switch it.<br>A character read in more than one way goes by its commonest reading. |

## Split at (artists)

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Split at | *the section* |  |  | An artist tag is split wherever one of these appears. Words count only on their own, so “x” splits “A x B” but not “Max”. Names in Artists not to split stay whole. |

## Artists not to split

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Artists not to split | *the section* |  |  | These names stay whole wherever they appear, marks and all. |

## Split at (genres)

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Split at | *the section* |  |  | A genre tag is split wherever one of these appears. |

## Display

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Appearance | Automatic | Day from 7:00 to 19:00, Oasis Core at night | Day from 7 AM to 7 PM | By the player's clock: Day from 7 AM to 7 PM, Oasis Core at night. |
| Appearance | Album color | Color from the album playing | Behind Now Playing | Puts the color of the album playing behind Now Playing. |
| Appearance | Album color behind pages | In lists and on albums and artists | Music, albums, artists and playlists | Puts it behind Music and its lists, albums, artists and playlists too. |
| Appearance | Volume in the status bar | On the left | On the left |  |
| Appearance | Time in the status bar | In the middle | In the middle |  |
| Screen | Hide bars while scrolling | The heading and the player bar, in lists of music | In lists of music | Folds the page's heading and the player bar away as you scroll down a list of music, so more of it shows, and brings them back as you scroll up. Not with Reduced motion. |
| Screen | Vertical flip (180°) | The picture and the touch turn over | The picture and the touch turn over |  |
| Accessibility | Larger text | A step up for every size of type | A step up for every size of type |  |
| Accessibility | Long names |  |  | Wrap gives a name two lines, and one still too long is cut in the middle so its end shows. Scroll keeps one line, and the name playing moves to show it whole. |
| Accessibility | Larger controls | Bigger buttons and seek bar on Now Playing | Bigger buttons on Now Playing | Makes Now Playing's buttons and seek bar bigger, and the player bar taller; the cover makes room. |
| Accessibility | Reduced motion | Pages change without sliding | Pages change without sliding | Changes pages, Now Playing and menus at once, keeps Home's covers still (no playing album across it) and lands Sleeves where it is thrown. |

## Screen off after

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Screen off after | Turn the screen off | After a while left alone | After a while left alone |  |
| Screen off after | *the section* |  |  | The screen stays on until you press power or slide Fn. *(RS2 II, with Fn set to Screen on/off)*<br>The screen stays on until you press power. *(every player else, and the RS2 II as it comes; D471)* |

## Screensaver

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Screensaver | *the section* |  |  | Shown when the screen wakes, with the time and what is playing. Swipe up or tap to carry on. Pictures come from a folder called Screensaver at the top of the card, JPEG or PNG, one at random each time. |

## Boot logo

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Boot logo | *the section* |  |  | Shown as the player starts, fitted to the screen. Put JPEG or PNG pictures in a folder called Bootlogo at the top of the card, and they show here. |

## Now Playing

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Now Playing | Bottom player bar |  | Not on Now Playing or Up next | The track playing along the foot of every page but Now Playing and Up next. A tap or a swipe up opens Now Playing. |
| Now Playing | Next track on Now Playing |  |  | Names the next track on the Up next row at its foot; off, the row just says Up next. |
| Now Playing | Track opens Now Playing | Off: the page stays when you tap a track to play it | When you tap a track in a list | Goes to Now Playing when you tap a track to play it; off, the page stays. |
| Now Playing | Immersive Now Playing | The art, the track and the controls. Tap the art for lyrics | Only the art, the track and controls | Shows only the art, the track and the controls; tap the art for the lyrics. |

## Albums and artists

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Lists | Show track lengths | In track lists, on album pages and in Up next | In lists, albums and Up next |  |
| Lists | Show numbers in Up next | Each track's place in the queue | Each track's place in the queue |  |
| Files | Oasis's folders in Files | Its library, sync record and backups on the card | Its library, sync record and backups | Shows the folders Oasis keeps on the card: its library, sync record and backups. |
| Files | Lyrics and pictures in Files | .lrc files and JPEG, PNG and GIF pictures | .lrc files and pictures | Shows .lrc files, and JPEG, PNG and GIF pictures. |

## Albums

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Albums | Albums |  |  | As a list or as covers. The button on the Albums page switches it too. |
| Albums | Columns of covers |  |  | How many stand side by side where albums or artists show as covers; Automatic is two. |
| Albums | Show year | In album lists | In album lists | Puts the year after the artist in album lists. |
| Albums | Detailed album pages |  | Year, genre, tracks and format | An album page has the year, the genre, the tracks and the format under its title. |
| Albums | Multi-disc albums |  |  | Pick a disc shows one disc of an album at a time. |

## Artists

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Artists | Show artists as |  |  | As a list or as covers. The button on the Artists page switches it too. |
| Artists | Artist page header | A cover, the name, Play and Shuffle at the top | Cover, name, Play and Shuffle on top |  |
| Artists | Show this choice on artist pages | List, Covers and Sleeves above the albums | List, Covers or Sleeves, on the page |  |

## Sleeves

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Sleeves | Immersive Sleeves | The covers alone: no names, letters or years | The covers alone, and larger | The covers alone: no names, letters or years, so the covers are larger. A tap on the middle one still turns it round to its tracks. |
| Sleeves | Sleeves slider | Along the bottom, to move through the albums quickly |  | Puts a slider along the bottom, to move through the albums quickly. |
| Sleeves | Covers keep their shape | One that isn't square is shown whole, not cut square | Not cut square | Shows a cover that isn't square as it is, standing on the floor, rather than cut square; other pages keep them square. |

## Playlist order

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Playlist order | *the section* |  |  | Oasis keeps when each playlist was made and changed. One made before takes the date of its backup in the Playlist folder, or the day Oasis first saw it. |

## Buttons

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Buttons | Fn slider | What each slide does | What each slide does |  |
| Buttons | Touch the volume bar | Drag it as well as turning the wheel *(RS2 II, AP80 Pro Max, M1 Plus, F28)*<br>Drag it as well as pressing the buttons *(R1, R3 Pro II, V1)* | Drag it as well as turning the wheel<br>Drag it as well as pressing the buttons |  |
| Buttons | Lock buttons when dark | Power always works | Power always works |  |
| Buttons | Key lock |  |  | Key lock on the Fn slider turns the other buttons off until the slider is moved again. Holding power still opens the power menu. *(RS2 II)*<br>Key lock on a button turns the others off until it is pressed again. Holding power still opens the power menu. *(R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus, F28)* |

## Double click

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Double click | *the section* |  |  | A second press soon after the first does something else. That button's own action then waits a moment, to see if one comes. |

## Quick controls

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Quick controls | Home and Close at the bottom | Large buttons, away from the gain | Large buttons, away from the gain |  |
| Quick controls | *the section* |  |  | Pull down from the top of the screen to open the menu. A tile for one of the equalizers opens its page, and is lit while it is on. |

## Wi-Fi

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Wi-Fi | *the section* |  |  | Wi-Fi joins a network for AirPlay, Wi-Fi transfer and the clock. It goes off by itself while the screen is dark and nothing is using it, to save the battery. *(R1, R3 Pro II, AP80 Pro Max, V1)*<br>Wi-Fi joins a network for Wi-Fi transfer and the clock. It goes off by itself while the screen is dark and nothing is using it, to save the battery. *(M1 Plus, which has no AirPlay; D471)* |

## Bluetooth

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Bluetooth | *the section* |  |  | Bluetooth sends the music to headphones and speakers. It goes off by itself while the screen is dark and nothing is connected, to save the battery. While this page is open, other devices can find this player. |
| Bluetooth | Shared volume | The headphones' buttons and this player's move one level | The headphones and player move one level | The headphones' buttons and this player's move one level. |
| Bluetooth | Receive from a phone |  | For a phone's or a computer's music | This player as headphones for a phone or computer. |

## A Bluetooth device

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Codec | *the section* |  |  | For this connection. The next one starts from the best both ends have. |
| Press and hold | *the section* |  |  | Holding a stem moves between the modes checked, two or more. |
| Receive from a phone | *the section* |  |  | A phone or computer plays to this player: open Receive from a phone, then choose this player on it. |

## Receive from a phone

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Receive from a phone | *the section* |  |  | The music plays out of this player's own DAC, and its buttons control the phone. Leaving this page ends it. Wi-Fi is off while a phone plays here, as it can make the sound break up. It comes back when you leave this page. *(the Wi-Fi words on the AP80 Pro Max alone)* |

## Wi-Fi sync

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Computers | *the section* |  |  | Oasis Core on a Mac or a PC on the same network syncs this player's card as it does a card in a reader. Pair once, from the player's page in its Devices. Music here plays on: the computer waits while it plays. Wi-Fi rests with the screen dark, as ever, unless a sync is under way or the player is charging. |

## Sync details

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Last sync | *the section* |  |  | No sync is running. A Wi-Fi sync from Oasis Core on a Mac or a PC shows here as it runs. The last sync shows here however it was done: over Wi-Fi, by cable or in a card reader. |

## A paired computer

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Computer | *the section* |  |  | Disconnected, it doesn't sync this player until Reconnect, here or on the computer. Forgotten, it pairs again with a new code. |

## Pick music

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Libraries | *the section* |  |  | Browse a computer's library here, tick the music this card should have, and send it: Oasis Core there then syncs the card. On the computer, turn on Share my library, and Let this player choose its music in the player's Sync page. A computer paired for Wi-Fi sync needs no code here. Any other pairs once, with a code of its own. |

## Send picks

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Send | *the section* |  |  | Wi-Fi sync is off, or no computer is paired for it: what is sent is kept on the card, and the next sync takes it in. |

## Wi-Fi transfer

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Wi-Fi transfer | *the section* |  |  | On a computer on the same network, open the address in a browser to add music and files to the card. Music here stops while it is on, and leaving this page stops it. |

## AirPlay

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| AirPlay | *the section* |  |  | A phone or a computer on the same network plays out of this player's own DAC. It stays on until switched off, and what plays here stops when a phone starts. |

## DLNA

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| DLNA | *the section* |  |  | A controller app on a phone or computer on the same network plays its music here, out of this player's own DAC. The queue stays on the controller: next and previous are its. |

## USB DAC

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| USB DAC | *the section* |  |  | Music here stops while it is on, and the wheel sets the volume. *(RS2 II, AP80 Pro Max, F28)*<br>Music here stops while it is on, and the volume buttons set the volume. *(R1, R3 Pro II, V1)* |
| USB DAC | Charge in DAC mode *(D513, D516)* |  |  | Off: takes almost nothing from the phone or computer, and plays on its own battery. *(RS2 II, R1, R3 Pro II, AP80 Pro Max, V1)* |

## Battery and power

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Battery | Stop at about 80% | The charge ends at 4.20 V *(RS2 II, R1, AP80 Pro Max, V1, M1 Plus)*<br>Charging stops there and starts again a little below *(R3 Pro II)* |  | The charge ends at 4.20 V. |
| Battery | Charge at 500 mA | Slower and cooler | Slower and cooler |  |
| Power saving | Auto power-off |  |  | Only when nothing is playing and the player has been left alone. |
| Status light | *the section* |  |  | The light still shows red while charging. |

## Date and time

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Time zone | Choose a place |  | Daylight saving then changes by itself |  |
| Time zone | Daylight saving | An hour on top of the zone | An hour on top of the zone |  |
| Time zone | *the section* |  |  | There is no network on this player, so it keeps this time itself, and across a power off. *(RS2 II, F28)*<br>You set the time yourself, and Wi-Fi leaves it alone. The player keeps it, also when it's off. *(R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus)* |

## Backup and restore

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Backups | Include the library | Its index, plays, favorites, playlists and replay gain | Plays, favorites, playlists and more | Its index, plays, favorites, playlists and replay gain. |
| Backups | Back up every day | The last 7 kept, and one before each update | Keeps the last 7 | The last 7 are kept, and one before each update. |
| Backups | *the section* |  |  | Backups are in the Oasis Backups folder on the card. Copy one to a computer or another card to keep it safe from this one. |
| Reset | Reset all settings |  | Your library and playlists stay |  |

## About

| Section | Setting | The line before | The line now | Behind the "i" |
| --- | --- | --- | --- | --- |
| Troubleshooting | Log to the card | Copied every 30 seconds | Copied every 30 seconds |  |
| Troubleshooting | *the section* |  |  | Logs and screenshots go in the .oasis folder on the card. To take a screenshot, set the Fn slider to Screenshot in Settings › Buttons. *(RS2 II)*<br>Logs and screenshots go in the .oasis folder on the card. *(R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus, F28)* |

## The notes the pages had

The longer text that stood on each page before, all of it now behind an "i" or gone where a line or the name says it.

| Page | Its note | On |
| --- | --- | --- |
| Now Playing | With both players off, Now Playing and Up next can be added to the pull-down menu, from Settings, Quick controls. | every player |
| Home | Your pins come first on the wall, after what is playing. | every player |
| Quick controls | Pull down from the top of the screen to open the menu. A tile for one of the equalizers opens its page, and is lit while it is on. | every player |
| Controls | Key lock on the Fn slider turns the other buttons off until the slider is moved again. Holding power still opens the power menu. | RS2 II |
| USB DAC | The demo cannot be a USB DAC; a session on the player can. | RS2 II, R1, R3 Pro II, AP80 Pro Max, V1, F28 |
| Battery and power | Only when nothing is playing and the player has been left alone. | every player |
| Date and time | There is no network on this player, so it keeps this time itself, and across a power off. | every player |
| Backup and restore | Backups are in the Oasis Backups folder on the card. Copy one to a computer or another card to keep it safe from this one. | every player |
| About | Logs and screenshots go in the .oasis folder on the card. To take a screenshot, set the Fn slider to Screenshot in Controls. | RS2 II |
| Darwin | Adds even harmonics by easing the negative half of the wave, on the headphone and line outputs only. Subtle by design. | RS2 II |
| Replay gain | Track evens out every track. Album keeps an album's loud and quiet parts as they were made. | every player |
| Replay gain | Added to every track's replay gain, before its peak keeps it from clipping. Tracks without replay gain are left as they are. | every player |
| Replay gain | Kept beside the library and used as the tags would be. Your music files are not changed. | every player |
| Replay gain | A rescan starts at once, on battery too, and waits for a charge under 20%. It takes time: measuring everything takes about a day for 10,000 tracks. | every player |
| Channel balance | Leaning one way turns the other side down, so nothing clips. | every player |
| Volume limit | The volume can't be raised past these, from the wheel or the screen. | RS2 II, AP80 Pro Max, M1 Plus, F28 |
| Library scan | Scan everything, chosen folders, or only what changed. | RS2 II, R1 |
| Organize | Your files aren't changed. The lists are made again from their tags when you leave this page. Ignore articles shows after the next card scan. | every player |
| Screen off after | From 1 to 30 minutes. Playback and the buttons keep working while it is dark. | every player |
| Screensaver | Shown when the screen wakes, with the time and what is playing. Swipe up or tap to carry on. Pictures come from a folder called Screensaver at the top of the card, JPEG or PNG, one at random each tim | every player |
| Boot logo | Shown as the player starts, fitted to the screen. It stays on the player, so the picture can leave the card. | RS2 II, R1, R3 Pro II |
| Double click | A second press soon after the first does something else. That button's own action then waits a moment, to see if one comes. | every player |
| Filter | The oversampling filter the Darwin FPGA runs. A file of the same name in the card's filter folder replaces the built-in one. | RS2 II |
| Scan folders | Tick the folders to read again; the rest of the library stays as it is. The arrow opens a folder. | every player |
| Library folders | Scans read the ticked folders. Anything else on the card stays out of the library. | every player |
| Sync details | The last sync from Oasis Core on a Mac or a PC shows here, by cable or in a card reader. | RS2 II, F28 |
| Split at | An artist tag is split wherever one of these appears. Words count only on their own. | every player |
| Split at | A genre tag is split wherever one of these appears. | every player |
| Controls | Key lock on a button turns the others off until it is pressed again. Holding power still opens the power menu. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus, F28 |
| Wi-Fi | Wi-Fi joins a network for AirPlay, Wi-Fi transfer and the clock. It goes off by itself while the screen is dark and nothing is using it, to save the battery. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus |
| Bluetooth | Bluetooth sends the music to headphones and speakers. It goes off by itself while the screen is dark and nothing is connected, to save the battery. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus, F28 |
| Wi-Fi sync | Oasis Core on a Mac or a PC on the same network syncs this player's card as it does a card in a reader. Pair once, from the player's page in its Devices. Music here plays on: the computer waits while | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus |
| Pick music | Browse a computer's library here, tick the music this card should have, and send it: Oasis Core there then syncs the card. On the computer, turn on Share my library, and Let this player choose its mu | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus |
| About | Logs and screenshots go in the .oasis folder on the card. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus, F28 |
| DAC | The CS43131's own filter. It changes the highest frequencies and the delay a little; fast roll-off, low latency is the factory setting. | R1 |
| DAC | High gain lifts the whole volume scale by 6 dB, for headphones that need more. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus, F28 |
| Volume limit | The volume can't be raised past these, from the buttons or the screen. | R1, R3 Pro II, V1 |
| Sync details | No sync is running. A sync from Oasis Core on a Mac or a PC shows here as it runs, and what it did once it ends. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus |
| Studio Mac | Disconnected, it doesn't sync this player until Reconnect, here or on the computer. Forgotten, it pairs again with a new code. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus |
| Bluetooth | While this page is open, other devices can find this player as HiBy R1. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus, F28 |
| AirPlay | A phone or a computer on the same network plays out of this player's own DAC. It stays on until switched off, and what plays here stops when a phone starts. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus |
| Wi-Fi transfer | On a computer on the same network, open the address in a browser to add music and files to the card. Music here stops while it is on, and leaving this page stops it. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus |
| DLNA | A controller app on a phone or computer on the same network plays its music here, out of this player's own DAC. The queue stays on the controller: next and previous are its. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus |
| Home | Forgotten, it asks for its password again next time. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus |
| Sennheiser Momentum 4 | A phone or computer plays to this player: open Receive from a phone, then choose this player on it. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus |
| Receive from a phone | A few seconds. Phones can find this player once it is ready. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus |
| Receive from a phone | The music plays out of this player's own DAC, and its buttons control the phone. Leaving this page ends it. | R1, R3 Pro II, AP80 Pro Max, V1, M1 Plus |
| DAC | The CS43198's own filter. It changes the highest frequencies and the delay a little; fast roll-off, low latency is the factory setting. | R3 Pro II, V1 |
| DAC | The ES9219C's own filter. HiBy's slow roll-off and minimum phase are the same setting here; fast roll-off is the factory setting. | AP80 Pro Max |
| DAC | The ES9069Q's own filter, as Shanling names it. Linear phase fast roll-off low ripple is the factory setting. | M1 Plus |
| DAC | The ES9018K2M's own filter. Its driver offers fast and slow roll-off; fast roll-off is the factory setting. | F28 |
