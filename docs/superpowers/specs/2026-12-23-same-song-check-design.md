# Same song check: asked before a playlist gets a song it has from another album

2026-12-23. Approved by the user that day ("Build it"), from a design in chat. Lines marked **(call)** were settled while writing.

## Why

A beta tester with a large library and many compilation albums asked for it: the same song by the same artist can be added from a different album with no warning, because only the exact same track is looked for. The user, 2026-12-22: match on title and artist whatever the album; a setting compares album artist instead; different versions are not the same song.

## What counts as the same song

Title and artist both match a music track in the playlist, whatever the album.

- **Set aside:** capitals, accents, spaces and punctuation; and guest credits (`feat.`, `ft.`, `feat`, `ft`, `featuring`), in brackets or not, in the title and the artist.
- **Not set aside:** every other word. Live, Remix, Acoustic, Demo and "2011 Remaster" each make another version.
- **(call)** A credit without brackets ends at the next bracket, at " - " or at the end. It needs a name after it and something before it, so the band Little Feat keeps its name.
- **(call)** A title with no letter or digit in it ("+", "÷") is compared as it is written.
- Never matched: a track with no title or no artist, one whose artist is only "Unknown Artist" or "Various Artists", an episode or a book.
- **Album artist:** where the album artist is empty, "Various Artists", "Various" or "VA", the track's artist is compared instead. Otherwise two different songs of one name on two compilations would match, and a compilation's song would never match the artist's own album.

Every product passes the same list, `same-song.tsv`.

## What is shown

Asked wherever tracks are added to a playlist there already. Not for a new playlist, an import, a sync or a restore. The tracks being added are not compared with each other.

| Adding | Title | Words |
|---|---|---|
| One | "Crazy" is already in "Road trip" | From the album St. Elsewhere. Add this one too? |
| One, whose match has no album | the same | The same song is in this playlist. Add this one too? |
| Several, some there | 14 of 200 tracks are already in "Road trip" | 5 are the same tracks, 9 are the same songs from other albums. Add them all, or only the 186 tracks not there yet? |
| Several, same songs only | 9 of 195 tracks are already in "Road trip" | They are the same songs from other albums. Add them all, or only the 186 tracks not there yet? |
| Several, all there | All 12 tracks are already in "Road trip" | the first sentence as above, then: Add them anyway? |

Answers: Cancel, Add anyway, Add only new ones (not where all are there). A question about exact tracks alone keeps the words it has on Windows and Mac.

- **Windows, Mac:** one question for both kinds.
- **Android, firmware, iPhone:** exact tracks are left out first, as today, and only the rest are counted and asked about. Nothing left: "Already in Road trip", which the iPhone now says too (closes G27).

## The setting

**Same song check**, with the line "When adding to a playlist", and the choices **Artist** (at first) and **Album artist**. Beside Keep M3U files in step in every product. No Off.

## Large playlists

The playlist's names are read once for each add, not once per track, and off the interface's thread on Android and the firmware. Tried with 10,000 tracks in the playlist and 2,000 going in.

## Approaches

| | | |
|---|---|---|
| **Ask before adding** | One more tap, only when there is a match. What Windows and Mac do for exact tracks. | **Chosen** |
| Add, then say so with Undo | Quicker, but easily missed, and Android and the firmware have no Undo. | |
| Leave same songs out by themselves | Drops songs the listener wanted. | |

## Left out

The firmware takes at most 2,000 tracks in one add and doesn't say so (`PLAYLIST_ADD_MAX`); left as it is.
