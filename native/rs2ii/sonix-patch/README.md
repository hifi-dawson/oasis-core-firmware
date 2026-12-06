# SonixOS patches

Two changes to Sonix that Oasis needs. Both are on the Sonix repo's `rs2ii`
branch, and Oasis's backend is built from it. The patches are kept here for a
Sonix tree that does not have them.

## Open Oasis (D58): `open-oasis.patch`

On `rs2ii` as 8703c89 and flashed (build 011120261037).

`open-oasis.patch` adds one key action to SonixOS: **Open Oasis**. It goes on
any button in Sonix's button settings, the Fn key's short or long press
included, or on the double click. Pressing it starts the Oasis copy that
`session.py install` put on the card.

What the action does, in `system.c`:

- Oasis needs the audio output free. A playing track is paused, then taken down
  the way Sonix's own standby does it (`audio_suspend_freeze`). Back in Sonix,
  play carries on from the same point.
- It runs `/mnt/sd_0/.oasis/launch.sh <its own pid>` detached and returns at
  once. The script starts the session. The session pauses Sonix while it runs
  and hands it back when it ends.
- If no `launch.sh` is on the card, it shows "Oasis is not on the card" and
  does nothing else.
- A second press within 3 s starts nothing.

The patch also adds two strings, `keymap_oasis` and `oasis_not_installed`, to
all 12 languages of the R1, R3 Pro II and RS2 II asset sets. The changes are
in `keymap.h`, `keymap.c` and `system.c`, and nothing else in Sonix changes.

## Folders read again, faster Detect changes, clearing (D60, D61): `rescan-folders.patch`

On `rs2ii` as 41e8c95; Oasis's backend is built from it. SonixOS itself has no
page that uses it yet, so it need not be flashed.

In `library.c` and `library.h`:

- `library_rescan_folders()` reads chosen folders again from scratch, at any
  depth, named by their full paths: every file in them is read anew, what is
  gone is taken out, and the rest of the index stays as it is.
- `library_detect_changes_now()` runs Detect changes when asked, whatever the
  automatic setting says.
- Detect changes looks at retagged files during the walk, each right after its
  folder is read, instead of in a pass of its own afterwards that read every
  folder a second time. On the RS2 II (1,080 folders, 11,107 tracks, nothing
  changed) a run went from 18.9 s to 10.2 s.
- `library_clear()` empties the index as a scan does before it reads the card, and
  leaves it empty; favourites, play counts, history and the playlists stay (D61).

## Applying them

From the root of the Sonix repo, on the branch the RS2 II firmware is built
from:

```sh
git apply --check /path/to/oasis-core/native/rs2ii/sonix-patch/rescan-folders.patch
git am /path/to/oasis-core/native/rs2ii/sonix-patch/rescan-folders.patch
```

`rescan-folders.patch` is a commit (`git am` keeps its message);
`open-oasis.patch` is a plain diff for `git apply`. The changed files compile
without warnings using the RS2 II toolchain and Sonix's target flags.

## After flashing

`session.py` only works with the Sonix build it was verified against
(`SONIX_SHA256`). After a patched SonixOS is flashed, that pin has to move to
the new build's hash before `check`, `start`, `install` or `launch` will run.
