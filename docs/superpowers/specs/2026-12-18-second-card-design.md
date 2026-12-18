# Music from the RS2 II's second card: design

Approved by the user on 2026-12-18 ("Build it"), after a buyer asked whether the second microSD card is detected. Until
now only its state was shown, in About (D115).

## What it is for

More room: two cards that behave as one library. Every other player behaves as it did.

## What was agreed

- **One library.** A scan and a look for changes read both cards. Albums, artists, search, shuffle and playlists mix them.
- **The second card out.** Its music leaves the lists and its library entries are kept, by which card it was, so they
  come back without a full scan. A different card has entries of its own. Playlists, favourites, play counts and pins
  are kept; a playlist leaves out what is not there, as the engine stops at a file it cannot open.
- **In or out while on.** Oasis starts its interface again, as for the first card (D72).
- **Files.** The second card is a row of its own at the top. A move from one card to the other is refused, saying why.
- **USB.** Share the card asks which, one at a time. Sync with Oasis Core stays on the first card.
- **About.** The space used, Empty, or Cannot be read.
- **Updates, Format card and Check card** stay on the first card. A firmware install asks for the second card to be
  taken out first, as which slot the RS2 II's recovery reads has not been established.

## Not in it

- The second card alone: the library is kept on the first.
- Audiobooks and podcasts on the second card, and choosing folders on it: all of it but `Audiobooks`, `Podcasts` and
  `Podcast` is read as music.

## Constraints

- An update file carries it. `/mnt` is in the read-only image and has no `sd_1`, so the card is mounted at
  `/data/mnt/sd_1`, the path in HiBy's own player, its folder made in the player's storage.
- Both slots share one power switch (PC27). Both cards in, and a sleep with them, are to be tried on the player at the
  user's word.
- The scanner is Sonix's: its change is on `second-card`, a branch of `the Sonix fork` made for it with the user's agreement.
  Oasis still builds against a Sonix without it, where nothing of the second card shows but what About said before.

## Approaches

1. **A second root for Sonix's scan (chosen).** One library, each song by its full path. Needs the fork.
2. The second card mounted as a folder inside the first. No change to Sonix, but an empty folder left on the first card,
   and a look for changes with the card out would take its music out of the library.
3. A library for each card. Simpler, with no search, shuffle or playlists across the two.

## How

- **Entries set aside** are tables beside the library's own in the same `library.db`, moved in one transaction before
  Sonix opens it (`second_card.c`). They are keyed by the card: its CID with the file system's serial number, so a card
  formatted again counts as another. A card 1 moved to another player has them set aside there too.
- **Pins** that cannot be found while a card's entries are set aside are written back as they were.
- **Left to the builder:** words, the order of rows, and limits such as how many cards' entries are kept (8).
