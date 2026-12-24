# Settings, in every product: one layout, fewer words, an "i" for the rest

2026-12-22. The layout and the place of the "i" were chosen by the user that day ("Write it up"), from a proposal in chat. Lines marked **(call)** were settled while writing, and are for the user to check.

## Why

The user: "I want to redesign the Settings page for all Oasis Core products, to make it more logical and easier to navigate (especially on smaller screens)", with "lots of long wordings that are not needed", such as the one about Bit-perfect on Android, and "like an 'i' that can be tapped for more info".

Read in the code of all six products on 2026-12-22:

- **One page holds too much.** Music settings is one scroll of about 40 rows on the firmware and on Android. The iPhone's is built the same way. Mac and Windows have no such page.
- **Related settings are apart.** Immersive Now Playing is not on the Now Playing page. Android has list or covers under Home and the number of columns under Music settings. Mac and Windows have the sidebar's switch on two pages, and Remotes and Network players inside Sound.
- **The notes are long.** Android: 103 words under Sound, 94 under Direct output, 105 under Accessibility. Mac: 233 under Network players. The iPhone has a sentence under nearly every setting.

## Goals

1. Any setting is found by its topic, in two taps from Settings, three at most.
2. The same groups, order and page names in every product, less what a product hasn't got.
3. No paragraph on a settings page. What needs explaining is one tap away.
4. It works at 240x320 by touch and by the V1's keys, and with an Android player's wheel.
5. A setting can be searched for, by its name or by a word people have for it, apart from the library's search (the user, 2026-12-22, while Android was being built).

## Not part of this

- No setting is added, removed or renamed (pages are), and no default, saved value or behavior changes.
- No new look: rows, colors, icons, switches and sheets are the ones each product has.
- The Quick controls menu itself, and pages reached from elsewhere (a track's menu, a player's sync page), stay as they are.
- Not in the separate Sonix port.

It would have failed if a setting could no longer be found, if a warning were hidden behind the "i", or if one long page had only become another.

## Approaches

**Layout**

| | | |
|---|---|---|
| **Seven groups, no Music settings page** | Every topic is on the first page. That page is a few rows longer. | **Chosen** |
| Keep Music settings, split into pages inside | Smallest change, but every music setting is a tap further away, and Mac and Windows stay different. | |
| Leave the layout, cut the words | Quick, but doesn't answer "more logical". | |

**The "i"**

| | | |
|---|---|---|
| **On each section heading** | Takes no room from the settings. One tap explains the section. | **Chosen** |
| On each setting | More direct, but beside a switch a name has 162 px at 360 wide and about 122 at 320, and names already wrap there. | |

This replaces the part of D126 that made a Music settings page. D126's reasons stay: by topic, each option in the one place it is looked for, About last, a row named as the page it opens.

## The first page

```
SOUND        Output and DAC · Equalizers · Volume and replay gain
PLAYBACK     Music playback · Audiobooks and podcasts
LIBRARY      Scan and folders · Organize · Playlists and lyrics
APPEARANCE   Display · Now Playing · Home · Music page · Albums and artists
CONTROLS     Buttons · Quick controls
CONNECTIONS  Wi-Fi · Bluetooth · Sync · Network players · Play from other apps · Remotes · USB
SYSTEM       Battery and power · Language · Backup and restore · Software update · ... · About
```

Rules for it, in every product:

- **One line a row:** the icon, the name and, at the right, how it stands now where a word or two says it ("On", "Day", "Album"). No sentence under a name. A value with no room at the right goes under the name, as D247 has it.
- **No empty pages.** A page a product or player has nothing for isn't there. **(call)** Where it would hold one thing only, that thing's own row stands in its place, under its own name: on a player without USB DAC, "USB transfer" and not "USB". If that thing needs an "i", it keeps a page, so nothing on the first page ever needs explaining.
- **(call)** No "i" on the first page. Its rows are pages, and their names must do.
- On Mac and Windows this is the list at the left, by name alone as the user asked on 2026-11-15; only System's rows keep the few words they have today. The sentence under each page's title goes.

A few more rows than now: one more than first planned in every product that has a Music page, and 27 to 29 on Android (20 to 24 before).

**Changed on 2026-12-23**, after the user tried Android's on a FiiO M21 ("Overall looks good"): Playing and skipping is named **Music playback**, beside Audiobooks and podcasts; **Music page** is a row of its own beside Home, no longer inside Albums and artists, whose name didn't say it was there; and **Software update** is a page of its own just above About wherever a product updates itself, which Android had inside About.

## Where each setting goes

Every row that exists today is in one of these tables, or stays on the page it is on. A page inside a page (an equalizer, Statistics, Split at) moves with the row that opens it. Sections are in the order given.

### Sound

**Output and DAC**

| Product | Sections and rows | Comes from |
|---|---|---|
| Firmware | Output: Darwin or DAC, DSD output | Music settings, Sound |
| Android | Output: Bit-perfect, USB DAC bit-perfect, Signal path, Advanced (Direct output, Smooth rate changes). DSD: DSD output, Level of converted DSD | Music settings, Sound; DSD from Advanced |
| iPhone | Output: how music is sent to network players; Output, Rate and Bit-perfect as read now | Music settings, Sound |
| Mac, Windows | Output; DSD | Sound |

**(call)** Android's Advanced page keeps the two wired headphone settings, which were put a step down on purpose, and goes where the firmware makes the direct output itself.

**Equalizers:** Equalizer, Parametric EQ, and MSEB where there is one. Each opens the page it opens now.

**Volume and replay gain**

| Product | Sections and rows |
|---|---|
| Firmware | Volume: Volume limit, Volume at start, Channel balance, Line out. Replay gain: the row that opens its page |
| Android | Volume: both volume limits, Channel balance with its slider. Replay gain: Replay gain, Pre-amp |
| iPhone | As Android. Replay gain also has the row that opens its measuring page, from Library |
| Mac, Windows | Volume, as in Sound now. Replay gain: a row that opens today's Replay gain page, which leaves the list at the left |

### Playback

**Music playback**, the same everywhere:

- Between tracks: Gapless playback, Crossfade.
- Albums: Albums play in order, Shuffle albums, Next album in order.
- Starting and skipping: Resume where you left off, Stay paused when skipping.

**Audiobooks and podcasts:** two sections, Audiobooks and Podcasts, on one page, with the rows of today's two pages.

### Library

| Page | Firmware | Android | iPhone | Mac, Windows |
|---|---|---|---|---|
| Scan and folders | Library scan's page, and Keep M3U files in step under Options | Library scan's page | Library's page, with Adding music, less Replay gain | Library, less what is below |
| Organize | as now | as now | as now | as now |
| Playlists and lyrics | none (one row, above) | Playlists: Keep M3U files in step, Show other apps' playlists. Lyrics: all of Lyrics | Playlists: Keep M3U files in step. Lyrics: all of Lyrics | Playlists as files, from Library. Lyrics, from Tags and details |
| Tags and details | | | | as now, less Lyrics |
| Share my library | | | | Share my library and One library on two computers, from Library |

**(call)** The place called Library scan (on Home, in Music, in the desktop sidebar) keeps its name and opens Scan and folders. On Mac and Windows, playlists as files and sharing are then reached from Settings only.

Sharing stays in the Library group, so "Settings › Library › Share my library", which apps already in use say, still leads there.

### Appearance

**Display:** each product's Display or Appearance page as it is, with these additions:

- Android: App icon, from System.
- Mac: a Window section with Controls in the menu bar.
- Windows: a Window section with Play controls in the notification area and Show Oasis in the Start menu; and Long names, from Browsing, where the other products have it.

**Home:** each product's Home page as it is, except:

- Android: gains Use Oasis as and Home app, from System, as its first section, whose "i" says what being a music player alone hides. Loses Albums and Show artists as (list or covers), which go to Albums and artists, and Customize Music, which goes to Music page.
- Mac, Windows: named Home; the sidebar's settings stay here, and this is the sidebar switch's one place. Loses the Music page section.
- iPhone: loses anything about the Music page.

**Now Playing**, in one section, less what a product hasn't got: Bottom player bar, Next track on Now Playing, Track opens Now Playing, Immersive Now Playing, Volume slider, Artwork background. The Window page on Mac and Windows is then empty, and goes.

**Music page**, a page of its own beside Home: Tiles or List, Categories (Android's Customize Music is the same page, so the two rows become this one), Show category counts. Home and Music page stay two pages: Home alone has up to five sections.

**Albums and artists.** This would be the next long page, so on the firmware, Android and the iPhone it opens pages of its own:

| Row or page | Holds |
|---|---|
| Albums › | Album order, list or covers, Columns of covers, Show year, Detailed album pages, Show genre, Show track numbers, Multi-disc albums |
| Artists › | Artists page, Show artists as, Album counts for artists, Artist page header, Albums on artist pages, Show this choice on artist pages |
| Sleeves › | Its three switches |
| Lists (a section here) | Playlist order, Show track lengths, Show numbers in Up next |
| Files (a section here, firmware only) | Oasis's folders in Files, Lyrics and pictures in Files |

Mac and Windows have room, and keep it as one page with those headings (Music page is a page of its own there too), plus the rows only they have, where they are now under Browsing.

### Controls

| Page | Holds |
|---|---|
| Buttons | The firmware's and Android's Controls page: buttons, Fn slider, wheel, headphone remote, locks |
| Quick controls | As now: firmware, Mac, Windows |

### Connections

| Row | Firmware | Android | iPhone | Mac, Windows |
|---|---|---|---|---|
| Wi-Fi, Bluetooth | as now | | | |
| Sync | a page: Wi-Fi sync, Pick music, Wi-Fi transfer | Sync over Wi-Fi; Sync to a player (two rows, as now) | Sync with a computer | |
| Network players | | Network player | | Network players, from Sound |
| Play from other apps | a page: AirPlay, DLNA | a page, as the iPhone's: the switch, which is on the first page today | as now | |
| Remotes | | Remotes; Control a computer | | Remotes, from Sound |
| USB | a page: USB DAC, USB transfer | a page, USB and Bluetooth DAC, with the player maker's two rows; on Shanling's and iBasso's players only | | |

On these new pages each row keeps its state at the right. The first page's row says "On" when anything inside is on; USB says what is going on ("Syncing with Oasis", "On, waiting"), as its rows do now.

### System

| Product | Rows, in order |
|---|---|
| Firmware | Battery and power, Language, Keyboard, Date and time, Backup and restore, Card (a page: Check card, Format card), Software update, About |
| Android | Permissions, Android settings, Backup and restore, Format card, Pro, Send feedback, Software update (not in the Google Play build, whose one switch for What's new stays in About), About |
| iPhone | Backup and restore, Pro, Getting started, About |
| Mac, Windows | Software update, Backup and restore, Pro, Shortcuts and guide, Send feedback, About |

- **(call)** Reset all settings is the last section of Backup and restore everywhere, as on Mac and Windows today, so a backup is offered beside it. On a firmware player with no backups it stays a row of System.
- The iPhone's System page goes: its log joins About, where the other products have it.

### Apple TV

Stays one page: Audiobooks, Podcasts, Lists, Appearance, About. Its three notes are cut to a short sentence each. No "i": the page is short, and a heading can't be reached well with the remote.

## The words

1. **A name alone** when it says what the setting does.
2. **One short line under it** when it doesn't: up to 40 characters in English, no full stop. It says what happens, not how. It doesn't change with the switch unless the two states would otherwise be unclear.
3. **On screen, never behind the "i":**
   - why a setting can't be used or has no effect now ("Off while Bit-perfect is on");
   - what is missing and the way to fix it ("Needs All files access");
   - what is under way, and anything that failed;
   - what an empty page needs;
   - what can't be undone, in the question asked before it is done.
4. **Everything else goes behind the "i"**, and there is no note under a section any more.
5. In the "i": the setting's name in bold, then up to 40 words. Plain words first; a limit or a list of models last.
6. A fact true today isn't dropped to meet a length. If it doesn't fit rule 5, it takes a second paragraph.
7. The same setting has the same line and the same explanation in every product, apart from what differs there.

**Android's Sound section, before:** two switches with a 103-word note under them. **After:**

```
OUTPUT ⓘ
Bit-perfect                          [on]
Plays files unchanged
USB DAC bit-perfect                  [on]
Uses Oasis's own USB driver
Signal path                             ›
Advanced                                ›
```

and behind the "i":

> **Bit-perfect**
> Each file plays at its own rate with its samples untouched. Channel balance and Crossfade stay off. An equalizer or Replay gain still works, and Signal path then says Not bit-perfect.
>
> Wired headphones get each file past Android's mixer on the Surfans F20 Pro and Pro+, Hiiiman H10, Sony NW-A306 and NW-ZX707.
>
> **USB DAC bit-perfect**
> Plays to a USB DAC with Oasis's own driver, at each file's rate. Oasis holds the DAC only while it plays.
>
> **Signal path**
> What this player does with the file playing, step by step.

Crossfade and Channel balance each say "Off while Bit-perfect is on" while it is.

## The "i"

- A small ⓘ right after a section's heading, in the heading's color. It is there only when something in the section needs explaining. A section with no heading gets one if it needs the "i".
- It opens the product's own sheet (a popover on Mac and Windows) titled with the section's name. The settings explained are in the page's order. It scrolls, and closes as other sheets do. Nothing can be set in it.
- **Touch:** the target is at least 40 px high and wide on the firmware and 44 points in the apps, though the mark is smaller, and it doesn't overlap the row below.
- **Keys and wheel:** it is a stop in the order, before the section's first row, and opens with the same press as a row.
- **On the V1** the short line of rule 2 isn't drawn under the name, as its design has it (DESIGN-POCKET.md; today it is drawn): it is the first sentence in the "i" there. What rule 3 keeps on screen is still drawn under the name.
- Its name for screen readers is "About" and the section's name.
- Reduced motion, Larger text and Larger controls apply as in any sheet and row.

## The search

The user, 2026-12-22: "you should be able to search settings (a separate search from the library)". Built on Android first; the ways below are calls made there, for the user to change.

- **Where it is.** A search button at the top right of Settings' first page, where Home has the library's, opens a page of its own with the keyboard up. Android has Search on every page (its own setting, on at first): with it on, the button is on every page of Settings too, and there it is this one, so no page has two. Mac and Windows have room for the field itself at the top of Settings, and ⌘F or Ctrl+F while Settings is open goes to it. Apple TV has a row that opens the system's keyboard page.
- **Apart from the library's.** Settings' search finds only settings, and the library's finds none.
- **What finds a setting:** its name, the line under it, other words people have for it ("dark" for Theme, "bass" for Equalizer, "dongle" for USB DAC), then what its "i" says of it. Every word typed must fit, in any order, from the start of a word; capitals and accents don't count, and "wifi" is Wi-Fi. The page or section narrows ("podcast skip") but finds nothing by itself. Those with the words in their names come first.
- **What it shows:** each setting's icon and name, and where it is ("Display", "Albums and artists › Albums"). Only what this player has. A page and its one switch of the same name are one result.
- **What a result does:** it opens the setting's page with the row in the middle, lit for a moment. It changes nothing itself. A setting that shows only while a switch is on leads to the switch while that is off. Back returns to the results; opening the search anew starts empty.
- **Small screens:** the list reaches the keyboard, and the keyboard's own Done puts it away. The V1 types as it does in the library's search.
- **The firmware's languages:** it finds by the words of the language chosen, and by the English names too. The other words are given for each language with its translation.

## What else points at Settings

- **Words that name a path** ("Settings › Music settings › Library") are changed with the product they are about. They name the page and the setting, not the group: "Settings › Scan and folders › Folders". Share my library keeps its longer path, for the reason above.
- **Words in one product about another** (Android and the iPhone on where Remotes is on a computer) change only once that other product has shipped its new layout.
- **The firmware's Music page button**, two sliders, opens Music page.
- **(call) The firmware's Home row "Music settings"**, there from the start on every player, is no longer offered. Where someone has it, on the player or in a backup restored later, it becomes Settings in the same place, or goes if Settings is on Home already. No other place on Home moves.
- **Pages remembered or opened by name** (the Mac's last page, Android's links to a page) lead to the page that now holds the same settings.
- **The docs:** FEATURES.md, the lists in docs/parity, PARITY.md and a new decision in DECISIONS.md, each with its product. The guides site and its pictures follow the products that have shipped; putting it live waits for the user's word.

## Languages

The firmware's new and changed words are translated into its 11 other languages, and page names reuse words it already has where they fit. The apps' words are in English.

## Order

One change for each product, whole: no release has half of the new Settings.

1. **Android**, where the user noticed the words. The user tries it before the next begins, and what they change goes into this document.
2. **Firmware**
3. **iPhone and Apple TV**
4. **Mac**
5. **Windows**, from the Mac's

Each waits for the user's word to merge and to release, and its release note is shown first.

## How it is known to be right

For each product:

- **Nothing lost:** a list of every setting before, checked against where it is after. Each is there once, and opens or switches what it did.
- **Nothing changed:** the saved settings are the same after the update and after opening every page. A backup made before it restores after it.
- **The words:** a list of every line and explanation, before and after, for the user to read. No paragraph is left on a page, except what rule 3 keeps.
- **It fits:** captures of every settings page and every "i", on the firmware at 480x800, 480x720, 360x640, 320x480 and 240x320 and in all 12 languages, with nothing cut; on Android at its smallest and square screens, with Larger text and Larger controls on.
- **The search** finds every setting there is by its name, and each result opens where the setting is: a test over the whole list, and on a player by touch, by keys and by wheel.
- **Reach:** every row and every "i" by the V1's keys and by an Android wheel.
- **The firmware's own rules:** each new binary passes its offscreen checks before it is seen on a player. Nothing is flashed.

## Left to the builder

- The code's structure, and whether pages keep their old names inside.
- The exact words within the rules above, which the user reads before each release.
- The ⓘ's drawing and exact size, within the target sizes.
- Icons for the new pages, from each product's own set.
- Which rows of the first page say how they stand, where the tables don't.
