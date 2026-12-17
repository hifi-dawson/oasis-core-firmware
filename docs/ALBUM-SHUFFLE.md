# Shuffle albums: one design for every Oasis Core product

Agreed by the user on 2026-12-17, as written below, for every Oasis Core product. This is a copy of it; in the firmware it is D407 in [Decisions](DECISIONS.md), which also says where the firmware made a call the design does not settle.

## What it is for

Listening to whole albums, one after another, in an order nobody picked. Each album plays as its artist arranged it, first track to last; what comes next is a surprise, and nothing comes round again until everything has had its turn. The user asked for it in all five products (Oasis Core Player for Mac, Windows, Android and iPhone, and the Oasis Core firmware), and asked that it match the R1 firmware (randomseasons-dev/random-hibyR1-sonix-firmware, read at commit 03f9212) on the finer points as well as the basics. Everything under "How it behaves" comes from that firmware's code; where a rule below is ours, it says so.

Success: someone who knows the feature on one Oasis Core product finds it working the same on the others, and the same as on the R1 firmware.

Not a goal: shuffling the songs inside an album (that is "Shuffle songs", which already exists), smart or weighted picks, remembering the order between launches.

Would be a failure even if it worked: turning it on interrupts what is playing; an album comes back before every other album has played; the next album opens part-way through or out of order (unless Shuffle songs is also on, rule 9).

## How it behaves (the same in every product)

**The switch**

1. "Shuffle albums" is an on/off switch of its own, next to "Shuffle songs" and separate from it. Both can be on. It is remembered across launches and restarts, like any setting. Its note, as in the reference: "Next album or folder plays at random."
2. Turning it on or off never touches what is playing or what is queued. It only decides what happens when the queue reaches the end of an album or folder.

**Which queues it applies to**

3. An *album queue* is one started from an album: an album's Play or Shuffle, a track tapped on an album page, Sleeves or Cover Flow. A queue started from a list of albums (an artist's Play) counts as an album queue that ends on the last album in it.
4. A *folder queue* is one started from a folder on the Files page (all four apps and the firmware have one). A folder means the folder a track sits in directly: its subfolders are folders of their own, and a folder queue holds only the tracks directly inside it.
5. Anything else (a playlist, Shuffle all, an artist's or genre's songs, search results, a queue the user built) is neither, and plays exactly as it does today.
6. Adding songs to an album queue (Play next, Add to queue) keeps it an album queue: the next album comes after the added songs. Adding songs to a folder queue makes it a hand-made queue, which is no longer a folder queue.

**Going forward**

"First track" and "last track" below mean first and last in the order the queue is playing, so on a shuffled queue the last track is the last one of the shuffle, not the album's last.

7. When an album queue plays to its end with the switch on, another album is picked at random and starts at its first track, its tracks in their order. The queue then holds that album.
8. Pressing Next on the last track does the same.
9. If Shuffle songs is also on, the album that comes next plays its own songs shuffled, starting on a random one of them. (Going back never does this: rule 13 always opens in order.)
10. Repeat one wins when a track ends by itself: the track plays again, as it does today. Next still moves on to another album.
11. Repeat all does not wrap an album queue back to its first track: the next album comes instead.

**Rounds**

12. No album comes round again until every album in the pool has played once. Then a new round begins, and its first album is never the one that has just played. As far as it can, a new round also keeps away from the most recently played albums: the last half of the pool, at most 16.

**Going back**

13. Previous, within the first 3 seconds of the first track, goes back to the album played before this one and opens on its *last* track (as Previous from track 1 of a track list goes to the end of the track before). Later than 3 seconds, Previous restarts the track, as today.
14. Up to 16 albums are remembered for going back. Back past the oldest one remembered (or past the album the run started from) opens a random album of the pool on its last track, and the history starts again from there. That album is picked the ordinary way (rule 12: never the one playing, not one already played this round, away from the recent ones where it can) and counts as played this round. Right after "Play a random album" there is nothing before it, so Previous in the first 3 seconds of track 1 does exactly this.
15. With no run going (the switch is on, but the album playing was started normally and nothing has followed it yet), Previous works as it does today.

**The pool**

16. For an album started normally, the pool is the whole music library (not audiobooks or podcasts).
17. "Play a random album" is a separate action on a list of albums: all albums, an artist's albums, a genre's albums. It turns Shuffle songs off, starts a random album of *that list* at track 1 (never the one already playing), and with the switch on keeps to that list for every album after it. With the switch off it plays that one album and stops.
18. A run keeps going only while the queue is the album it last started. Playing anything else ends the run; if that is an album and the switch is on, a new run begins from it when it ends, over the whole library, with a new round.

**Folders**

19. A folder queue gets the same treatment by folder. The pool is every folder holding at least one track of the music library. When the folder ends (or Next on its last track), a folder not yet played this round starts at its first track (a random one if Shuffle songs is on). Previous in the first 3 seconds of its first track goes back to the folder before, on its last track, up to 16 remembered. Back past the oldest folder remembered: Previous works as today (folders have no random step back, unlike albums).
20. The folders' round lasts until every folder has played, or until the library changes (a scan that adds or removes tracks), and is not reset by the user starting a folder themselves; only the history for going back starts again from that folder.
21. With fewer than two folders, or a library of a single album, there is nothing else to go to. A single album plays again; a single folder stops at its end, as today.

**Memory**

22. The switch is a setting and is saved. The run, the round and the history are held in memory only: quitting the app or restarting the player forgets them. The queue's own "this is an album / folder queue" mark is saved with the queue, so the switch still works on a queue that came back after a restart; it begins a new run.

## The shared logic

Every product implements one small, self-contained piece (no audio, no UI), so it can be tested on its own:

```
AlbumShuffle (in memory)
  run:     active, pool (all albums, or the list "Play a random album" came from),
           history (album ids, at most 16, the playing one last),
           round (album ids played this round)
  folders: pool (built from the library, rebuilt when its track count changes),
           round (played flags), history (at most 16)

  nextAlbum(current):              // queue end, or Next on the last track
    if run.active and history.last == current: pick from run.pool
    else: begin a run over the whole library: history = [current], round = {current}, pick
    push the pick (history, dropping the oldest past 16; round)
  previousAlbum(current):          // Previous in the first 3 s of track 1
    if not (run.active and history.last == current): nothing (normal Previous)
    if history has 2+: drop the last, return the new last (open on its last track)
    else: p = pick(run.pool, avoid current); history = []; push p (open on its last track)
  playRandomAlbum(list, playing):  // the action
    run = { active, pool: list, history: [], round: {} }; pick avoiding playing; push
  pick(pool, avoid):
    if round holds the whole pool: clear round (a new round)
    candidates = pool - round - avoid - (last min(n/2, 16) of history)
    if none: pool - round - avoid;   if none: pool - avoid;   if none (one album): pool
    uniform random among candidates
  nextFolder / previousFolder: as rule 19-20
```

Pick is ours in one detail: the reference draws at random up to 8 times and then walks from a random place, which gives the same "which albums are allowed" but slightly uneven odds. The apps pick evenly among the allowed albums. The firmware keeps the reference's own code (see Licence).

Wiring that every product needs around it:

- **A mark on the queue** saying what it came from: an album (its id), a list of albums (the last one's id), a folder (its path), or nothing. Set where album and folder queues start; cleared by every other way of starting a queue; kept by Play next / Add to queue on an album queue; turned to nothing by those on a folder queue. Saved with the queue.
- **The three hooks**: track end (not repeat one), Next on the last track, Previous within 3 s on the first track. Each asks AlbumShuffle and, if it answers, replaces the queue with that album or folder (in order, or shuffled on a random track for rule 9) and plays.
- **Smooth hand-over** (ours): where the app lines up the next track early for gapless playback (Mac and Windows 10 s ahead, iPhone's decoder, Android's player), the next album is picked when that look-ahead asks, and its first track is what gets lined up; the queue is swapped to the new album as it starts. If the switch is turned off or the queue changes before then, the pick is dropped and not counted.

## Shared checks

Each product gets these as tests in its own style (unit tests where it has them, self-tests where that is its way), on a made-up library of six albums in three artists plus four folders:

1. Switch off: an album queue ends and stops, as today.
2. Switch on mid-album: the playing track and queue are untouched.
3. Album end: another album, track 1, in order.
4. Six albums in a row are six different ones; the seventh is not the sixth (new round).
5. Repeat one: the track repeats at its end; Next moves to another album.
6. Repeat all: next album instead of wrapping.
7. Next on the last track: next album.
8. Previous within 3 s of track 1: the album before, on its last track; after 3 s: the track restarts.
9. Back through 16 albums, then a random album on its last track.
10. Switch on, album started normally, Previous on track 1: today's Previous.
11. Play a random album from one artist's albums: every album after it is that artist's; with the switch off it stops after one.
12. Playing an album mid-run: the next pick can be any album of the library again (new run, new round).
13. Shuffle songs and Shuffle albums both on: the next album is shuffled and starts on a random track.
14. Folder queue: next folder; after Add to queue, no next folder.
15. One album in the library: it plays again; one folder: it stops.
16. After a restart the switch is still on, the queue still chains, and nothing from before is remembered for Previous.

## Each product

**Firmware (oasis-core, engine in the Sonix fork).** The engine Oasis builds on (the Sonix fork at 904fd93, and cd0025a for the F28) already has most of this from Sonix: album runs with a 16-album history, "Play a random album", and chaining at the queue's end, on Next and on Previous. It lacks the switch itself, the once-per-round deck, starting a run from an ordinary album, folders at random, and the Shuffle-songs-inside rule. Those are in the reference's `device_state.c`, which is GPL-3.0 like Oasis, so they can be brought across as they are, with the reference's notices kept. That has to happen in the engine: a new branch of the Sonix fork made for it (from 904fd93, and the same commit on top of cd0025a for the F28), then the pins moved, with a decision recorded. On the Oasis side: Oasis never marks a queue as an album today and starts every queue as a hand-made one, so none of the engine's chaining can fire; album and Files folder queues have to be started the way the engine recognises. Then the switch in Music settings › Playback, a tile in the pull-down's quick items, "Play a random album" on album lists, and words for the translations. Built and checked in WSL (offscreen test, host tests, and the engine's PC check against a made-up card); not tried on a player here.

**Mac and iPhone (the Mac app).** AlbumShuffle goes in OasisKit, shared by both apps, as plain Foundation code. The Mac's Player and the iPhone's PhonePlayer each get the queue mark and the three hooks. Settings: the Mac's Settings › Playback; the iPhone's Settings gets a Playback section. Self-tests in each app's own style. Nothing in this repository can be built or run on this Windows computer: the code would be written and reviewed here, and needs building and testing on the Mac.

**Windows (the Windows app).** The Mac is the spec here, so it follows the Mac's code: AlbumShuffle in OasisCore's player code, the queue mark, the three hooks, Settings › Listening › Playback, the ⋯ Controls menu and a Quick controls tile. A self-test of the logic that needs no music or sound device, plus the hooks checked with made-up music. Built and tested here.

**Android (the Launcher).** AlbumShuffle as a plain Kotlin class with JVM unit tests (these run here); the queue mark on PlayerConnection and the service; the hooks around Media3's own advance and the existing Previous code, which a source-reading test guards, so that test is updated on purpose. The switch in Music settings › Playback. Built and unit-tested here; not run on a device.

## Where the switch goes

The reference has it in music settings and the quick panel. Only the firmware has a quick panel. Proposed:

| Product | Settings | Where Shuffle and Repeat already are |
|---|---|---|
| Firmware | Music settings › Playback | Pull-down quick items tile |
| Mac | Settings › Playback | Controls menu item, and a Shuffle albums button on Now Playing beside Shuffle and Repeat |
| Windows | Settings › Listening › Playback | ⋯ Controls menu, Quick controls tile, and the same Now Playing button |
| iPhone | Settings › Playback (new) | The Now Playing button, in each Now Playing style |
| Android | Music settings › Playback | The Now Playing button |

"Play a random album": in the menu of each list of albums (Albums, an artist's albums, a genre's albums) wherever that list has one.

## Licence

The reference is GPL-3.0. The firmware is GPL-3.0 too and takes the reference's code with its notices. The Mac, iPhone, Windows and Android apps get our own code written from this document, not from the reference's source.

## Left out on purpose (our calls)

- The reference's "Add a random album to the queue" (a different, one-off feature).
- Queues from media servers and shared libraries, which are not the app's own library.
- The Remote protocol: the switch is not added to it in this round, so the Remote can't flip it yet.
- No keyboard shortcut of its own.

## Order of work

1. Windows: built and tested here, so its version of the shared logic is the first one proven against the checks.
2. Android: likewise built and unit-tested here.
3. Mac and iPhone (one branch, shared code), written to the same checks; built and tested on the Mac afterwards. Windows normally follows the Mac's code; for this feature both follow this document instead, and Windows records that in its decisions.
4. Firmware: the engine branch, then Oasis.

Each on its own branch from that repository's current main; nothing pushed, no pull requests and no releases without the user's word.
