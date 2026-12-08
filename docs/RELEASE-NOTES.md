# Writing release notes

This is the same guide in every Oasis Core repository (the Windows and Mac apps, Oasis Core for Android, the firmware
and the site). A release's note is read by listeners: in Software update in the apps, in What's new on Android, and on
the site's release-notes pages. The user chose this look and style on 2026-12-05 because the old notes, one dense
paragraph each, were "visually hard … to see an actual changelog".

## The form

A note is plain text: a headline, a blank line, then one line for each change.

```
Updates no longer stop at the backup

- Fixed: An update could stop with "Access to the path … is denied" while Windows was still reading the backup. Oasis now waits a moment and tries again.
```

```
A simpler Software update

- Improved: Settings › Software update no longer asks for an address. Updates come from HiFi Oasis; an address you saved before keeps working.
- Fixed: A backup from Oasis Core Player Beta restored here now gets this app's updates, not the Beta's.
```

- **Headline:** one line, at most 60 characters, no full stop at the end. The one thing a listener would tell a
  friend about this release.
- **Changes:** one to five lines, each `- New: …`, `- Improved: …` or `- Fixed: …`, in that order (every New before
  any Improved, every Improved before any Fixed). Each is one sentence, or two when the second says what to do. At
  most 240 characters.
  - **New:** something a listener could not do before.
  - **Improved:** something that was there and is now better, simpler or faster.
  - **Fixed:** something that went wrong and no longer does.

The release scripts refuse a note that does not fit this form.

## The words

- Lead with the listener: what you can now do, or what no longer goes wrong. Quote an error in the words the app
  showed.
- Say where it is, in the app's own names: Settings › Software update, Smaller covers, Choose music.
- Plain words in full, as in the apps' own text. Sentence case. No Markdown: no `**bold**`, no backticks, no links.
- Leave out: why it happened and how it was fixed, pull-request and issue numbers (`#191`), commit hashes, test
  counts, file names and hashes, launch options for testers, and anything about another product's release.
- Nothing standing goes in a note. That a Windows build is unsigned, how to install, what is known not to work yet:
  these are said once, by the app or the site, not in every release.
- If a release changes nothing a listener would notice, say so in one line: `- Improved: Small changes behind the
  scenes.` Do not describe the internals.

## Details, for GitHub only

Reasons, internals, what was checked and how, known items, and pull-request numbers go in a separate Details text.
The release script puts it below the note in the GitHub release's body and nowhere else. It is Markdown and has no
form to follow. A listener never has to read it.

## Where a note goes

| Place | What it holds |
|---|---|
| The update list (`stable.json`, `beta.json`), `notes` | The note, exactly as written. One string. |
| GitHub release body | The note (headline as a heading, changes as a list), then Details, then any standing lines the script adds. |
| The site's release-notes pages | The same headline and changes, added to the product's list in `oasis-core-site`'s `build.py`. |
| The apps | Drawn from the update list: every release newer than the one installed, then earlier ones. |

The update lists are signed whole and keep the last ten releases. A published note cannot be changed without signing
and publishing the list again, so read it twice before releasing.

## How the apps read a note

Apps already installed show `notes` as plain text, so the form has to read well as it is. Newer apps read it like
this, and every product's reader follows the same rules:

1. Line endings are made `\n` and the text trimmed.
2. A first paragraph beginning `Unsigned:` (Windows notes before this form) is taken off and the release counted as
   unsigned.
3. The first line that is not empty is the headline. Every later line that is not empty must be a change:
   `-`, `•` or `*`, then `New:`, `Improved:` or `Fixed:` (any letter case), then the text.
4. If there is a headline and at least one change, and nothing else, the note is drawn with its headline and a
   coloured tag before each change.
5. Anything else is an older note. It is drawn as plain paragraphs with no headline, with pull-request numbers in
   brackets (` (#191)`, ` (#186, #188)`) taken off. A note that is only `Build <number>` counts as no note.

A Windows release that is not code-signed carries `"unsigned": true` beside its `notes` in the update list. Older apps
pass over fields they do not know.

## On the firmware

A firmware release's note goes into its feed with `tools/firmware_feed.py make … --notes FILE` (`native/rs2ii`). `make`
refuses a release with no note or a note of another form, and says what is wrong; `firmware_feed.py notes FILE` checks
a file by itself before a release. A `--trial` feed, which is no release, may have any note or none.
`tools/firmware_feed_test.py` (run by `asan-check.sh`) checks each refusal.

A firmware release reaches several players at once, so say which when a change is for some of them: "On the R1 and the
R3 Pro II, Wi-Fi comes back after Bluetooth is switched off." Name players as the site does.

The feed's note is what a listener will read. The GitHub release in `the firmware's releases repository` keeps its own short
body naming the commit; reasons and what was checked stay in `docs/DECISIONS.md` and `docs/TEST-HISTORY.md` here.

Nothing draws a firmware note yet: the desktop apps keep it with the update they bring to a player
(`FirmwareShelf`), and the player's own Software update shows none. Where it is shown is to be decided before the
first firmware release; the site's release-notes pages have no firmware page until then.
