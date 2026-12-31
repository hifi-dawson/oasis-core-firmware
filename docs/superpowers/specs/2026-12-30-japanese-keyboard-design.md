# A Japanese keyboard

2026-12-30. Approved by the user the same day ("Build as designed"), with the search change in the engine's fork.

## What it is for

A listener on head-fi, on 1.1.0 on an RS2 II, asked for a Japanese keyboard. Japanese is one of the 12 languages (D119),
and D117 left its keyboard out as needing "its kana input as well as its letters". This adds typing in hiragana and
katakana, for Search, playlist names and every other field. Kanji are not typed: that needs candidates from a
dictionary, and is left for later.

## What is there now

- The keyboard (D40, D117, D221, D492) has seven layouts, each three rows of letters with capitals, a page of signs and
  a second one behind Shift. A password and a computer's address get Latin letters whatever the layout.
- The engine Oasis links already types Japanese, from upstream Sonix's commit `0021bac`: `src/system/input/kana.c`
  turns romaji into kana a key at a time, and holds a ten-key pad's rows, its flicks and its key for the voiced and
  small forms. It has no LVGL in it and is linked into Oasis as the rest of the system layer is.
- The fonts have every hiragana and katakana, the small ones, ゛ and ゜, ー, 、 and 。. They lack ・ and 〜.
- Search is the engine's, and folds case and accents only: ひかる does not find ヒカル.

## The design

Two more entries in Settings, Keyboard, as the iPhone has its two:

**日本語 ローマ字.** The English letter keys. `k` then `a` types か, with every spelling the engine's table takes
(`shi` and `si`, `nn`, a doubled consonant for っ, `-` for ー, `x` or `l` before a small one). A letter still waiting
shows as typed until the next settles it; a lone `n` becomes ん at a space, Done, or a change of keys.

**日本語 かな.** Ten keys as a Japanese phone has them, in a grid of five columns and four rows:

```
  →    あ   か   さ   ⌫
  ⇧    た   な   は   space
 あ/A  ま   や   ら   Done
 123  ゛゜小 わ  、。  (Done is two rows tall)
```

- A key tapped again within a second steps through its row: あ い う え お. Another key, →, or a second's wait ends
  the letter, so → lets the same key type twice.
- A finger that slides off a key picks by direction: left い, up う, right え, down お; や has ゆ up and よ down; わ has
  を, ん and ー; the last key 、 。 ? !. The kana a slide will type shows above the key while the finger is down.
- ゛゜小 changes the kana before it: か が, は ば ぱ, つ っ づ, や ゃ.

On both:

- **Shift is katakana.** It stays lit until tapped again, where a capital's goes out after one letter, and the pad's
  keys read in katakana while it is.
- **あ/A swaps kana and Latin letters.** The key says what the keys type now: あ, ア or A. With A, both layouts are the
  English keys, Shift a capital's again. On the letter keys it sits between 123 and the space bar.
- **123** is the page of signs as it is. `-` there types ー while kana are being typed.
- **A password and a computer's address** get Latin letters, as with the Russian layout (D492).
- **Language:** choosing 日本語 sets the keyboard to 日本語 かな; it can still be changed.
- **Length:** a name holds 60 bytes as before, which is 20 kana.

**Search.** Hiragana typed finds katakana in a name and the other way round. One commit in the fork, on a branch
`kana-search` (and `kana-search-f28`): the fold that Search's rows and its pattern both go through takes katakana to
hiragana. Sort order and the letters at a list's edge are not changed.

## Screen sizes

The letter keys are English's, so they fit as English's do on every screen. The pad's keys are a fifth of the
keyboard's width and a quarter of its height: about 88 by 68 px at 480 wide, 64 by 68 at 360, 60 by 50 at 320, and 45
by 37 at 240, where a letter's key is 21 wide. Checked on every player in every language with Larger text and Larger
controls off and on, as each page is (D482).

## Approaches

1. **Both, as two entries** (chosen). Romaji is how Japanese is typed on a computer and costs little, as the keys are
   there; the pad is what a phone has, and has the large keys a small screen wants. The pad needs the letter keys anyway
   for Latin letters.
2. Romaji alone: the least work, but 21 px keys at 240 wide and nothing a phone's owner knows.
3. The pad alone: no way for those who type romaji.

Dropped: the fifty sounds as a table over two pages of the present three rows (slow, and nobody's habit); the JIS kana
rows of a computer's keyboard (four rows of twelve, 17 px keys at 240 wide).

## Left out

- Kanji. The engine also carries a small dictionary (`jpdict.c`, 3,375 readings from SKK-JISYO.S), so candidates above
  the keys could be a later step.
- ・ and 〜, which the fonts lack: the pad's last key has four marks, not the engine's five.
- Half-width katakana in Search's fold.
- The other products: the apps type with their system's keyboard. Whether their own Search matches hiragana with
  katakana has not been looked at.

## Calls made while building

The decisions are D514 (the keyboards) and D515 (kana in Search) in `docs/DECISIONS.md`; main took the numbers before them while this was built.

- **ー on the pad is a slide right on わ,** as the engine's rows have it (わ: を left, ん up, ー right), not a slide down as the plan had it.
- **The pad's keys are in the keyboard's own panel,** over the letters' rows, with no panel of their own: Back, the shade and the bubble above a key work as they did.
- **The pad's space key reads 空白.** The key is a fifth of the keyboard wide, and "space" is as wide as the key at 240. Cost if wrong: one word.
- **The signs' key types 、 。 ? !** and not ・, which the players' fonts lack; 〜 is left out for the same reason.
- **Settings' line for the keyboard breaks at the name's space on the 240-wide screen.** LVGL breaks kana anywhere, and left 字 alone on a line; found in the pictures, checked, then put right.
- **The romaji rules and the pad's rows are the engine's two files, unchanged,** compiled from the pinned checkout; the old PC build takes copies kept in `vendor/`, which `asan-check.sh` compares with the engine's. Their hashes are in `docs/THIRD-PARTY.md`, not in `provenance/dependencies.json`, which lists the original vendor files. Cost if wrong: two lines to add there.
- **The two layouts were added to `tools/settings-before/*.txt`,** the lists Settings' rows are compared with, as D498 added its row.
- **In the engine, the fold is `fold_kana` inside a `fold_search`** beside `fold_text`, one pass over the text; the test ends `OASIS_KANA_SEARCH_TEST_OK` and the checks look for `LIBRARY_HAS_KANA_SEARCH`, the repository's own way with such tests. The two branches are local and not pushed.
- **Settings' search reads kana,** as itself with the two scripts as one, and as the romaji the names' sounds are written in (Hepburn, ん as n, っ a doubled letter, ー nothing): found by the review, where the romaji keys left Settings' search finding nothing in Japanese. Cost if wrong: a reading spelt another way (おう for ō) is not found by its kana.
- **Playlists are found across the two kana too,** in Oasis's own search of their names, which the engine's change did not reach: found by the review.
- **`snapshot_route` keeps every key of the keyboard,** not only the letters: found by the review, older than this work.

Nothing here was tried on a player: the slide's distance and the second between taps are as designed, not felt under a finger.
