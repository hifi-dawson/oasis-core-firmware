# Project decisions

Written 2026-11-14. [Decisions](DECISIONS.md) records choices about what Oasis Core does, one numbered row each. This page records the decisions about the project itself, and the working rules the user set, that are not rows there: what Oasis Core is for, how it is designed, how players are treated, and how the work is done and checked. Each has its date and its reason. They come from the repository's own pages where those mention them, and otherwise from notes kept during the work.

Where a numbered decision already says it, it is linked rather than repeated. Decisions about one player are in [Players](PLAYERS.md).

## What Oasis Core is

**Oasis Core is the only interface on the player, not a guest beside SonixOS (the user, 2026-11-01).** The goal was Oasis Core as the one thing installed on the RS2 II, SonixOS gone, with Sonix's system layer kept as Oasis's backend. Reached on 2026-11-05 with image 9 ([Roadmap](ROADMAP.md), [Oasis in the image](OASIS-IN-IMAGE-PLAN.md)). *Why:* Oasis Core is the interface the user wants to live with; SonixOS was only ever the host. So features are planned as Oasis owning the device.

**Whatever Oasis relies on in SonixOS is built into Oasis (the user, 2026-11-04).** In the user's words: "For anything that Oasis Core relies on in SonixOS, we need to build it into Oasis Core, that is the whole point of this project." Do not plan around keeping or sharing a SonixOS page, file or setting. Sonix's system layer stays as the compiled-in backend; what SonixOS adds on top does not (D111, [SonixOS features](SONIXOS-FEATURES.md)).

**Two products for the RS2 II (the user, 2026-11-03).** A port of SonixOS that other people can use, public as `hifi-dawson/sonixos-rs2ii`, and Oasis Core as the user's own firmware (D88). This replaced the earlier plan of one "HiFi Oasis" firmware across the user's players. *Why:* the public port should read as SonixOS, so it carries no HiFi Oasis or Oasis Core name, look or hooks in its code, strings, file names, commit messages or binary. The user's own player still ends up on Oasis Core alone.

**On Sonix's engine, open source when distributed (the user, 2026-11-05).** No engine of Oasis's own: GPLv3, crediting Sonix, from a clean public copy (D135). *Why:* an engine of its own was estimated at 3 to 6 weeks of sessions plus weeks of listening, for no better sound, only to avoid a credit; "Open source is fine."

**Manufacturer files are accepted, and are not to be raised as blockers again (the user, 2026-11-05).** The Darwin emblem, MiSans, and full per-device firmware images carrying HiBy's or Shanling's files stay in, the user knowingly accepting the risk (D135). In the user's words: "HiBy, Shanling, etc seem to tolerate, and in some cases are actually encouraged, by these types of developments."

**Nothing is published until the user says so at that moment (2026-11-05).** The public repository is a clean copy with fresh history made by `tools/make_public_copy.py`, never this repository, whose `native/rs2ii/evidence` and old commits hold pictures of the user's library and a device serial number (D135). The Oasis repositories (`oasis-core`, `the Sonix fork`) stay private until then.

## Design

**The iPod classic and Apple's way of designing are the reference (the user, 2026-11-03).** Slick, modern, minimal and fluid, and the UI "perfect", not just working: polish is the work. *How it shows:* the music supplies the color, one accent, lists that stand out by their type rather than boxes, browsing as iPod lists and settings as iOS groups ([UI direction](DESIGN.md)).

**Show options as captures and let the user pick; keep the others as settings.** Where more than one look is good, several are drawn and the user chooses; the choice becomes the default and the rest stay as settings (Home as a wall, a list or tiles, D102; Now Playing regular or Immersive, D174; the menu over the wall, D123). *Why:* the user often wants a choice kept rather than imposed.

**Motion is judged on the player, by feel, with timings from the player's log (from 2026-11-04).** The PC and the check's demo library can hide what the player does: the demo hid a 232 ms stall. Motion that moves only a few pixels a second goes at one speed, as easing it shows each pixel step (D122).

**Screenshots for documents come only from the PC preview's demo library (2026-11-11).** Made-up artists and drawn covers, never the user's library or real album art, so the pictures are safe if the repository goes public. They are in [`design/screens/`](../design/screens/). Pictures in `native/rs2ii/evidence/` are working evidence and can show the user's library: they are not used in documents.

## Players

**Check a feature against the hardware before proposing it (2026-11-02).** The RS2 II has no Wi-Fi and no Bluetooth. A recommendation of podcasts over Wi-Fi was made there without checking, and withdrawn: podcasts come from a folder on the card (D68). Similar screens never imply the same audio, USB or radios (D16, [Design goals](DESIGN-GOALS.md)).

**Which players, in which order (2026-11-05).** Asked whether Oasis could go on the R1, R3 Pro II, AP80 Pro Max, Variations V1, M1 Plus, Q2 and XM2, the answer from their stock images was that all look possible. The order recommended was R1, R3 Pro II, AP80 Pro Max, M1 Plus, V1, XM2, Q2, so the layouts step down from 480 wide to 360, 320 and 240 ([Players](PLAYERS.md), "Looked at, not ported"). *Why:* each port then builds on the one before. Prefer the stock kernel and modules on a new port, as on the RS2 II. One program serves every player, a player being a row (D136), and since 2026-11-14 they are all built from one code line, `main` (D235).

**No button is held at power-on until that player's loader has been read (2026-11-05, 2026-11-09).** On the RS2 II the lowest side button held as the chip started gave its USB boot mode and a blank screen (2026-11-05). On the R1 and the AP80 the loader was then read: a key line reading of 1600 to 1800 mV reflashes from the card, and PC28 is the USB boot pin. For the AP80 the user decided on 2026-11-09 that its loader be read before any image was built or any button held. Never ask for a long power hold on the R1: 6 s cuts the power. Each player's keys are in [Players](PLAYERS.md).

**Every flash waits for the user's word at that moment.** An approved plan covers its stages, not the flash itself ([Flash plan](FLASH-PLAN.md), [Oasis in the image](OASIS-IN-IMAGE-PLAN.md)). Installing a checked build as an update is not a flash.

**Every player runs the latest build (the user, 2026-11-09).** "We should always be working with the latest version on each player." Once a build passes `session.py check` on a player, it is installed there, and the user is told the interface restarts; players that are behind are brought up when next plugged in. *Why:* a check runs the build offscreen and installs nothing, so the user looked for Immersive Now Playing on the RS2 II and it was not there.

## How the work is checked

**Verify on the player, not by replies (2026-11-02).** After each try on the player, read the result from the player itself (its log and settings file) and compare it value by value with what the step should have left, before moving on; say plainly when it disagrees with the reply. One short step at a time: long test lists do not get done. *Why:* on 2026-11-02 a tapped "Yes, both did" was a mis-tap, which the settings file showed; following it up found a real crash. Passing tests do not clear a stale pointer, which works until the memory is reused.

**Look at the screen before each tap sent from the PC.** A tap lands on whatever is showing, and a blind nudge once flipped one of the user's settings. Do not send taps while the user is at the player: a touch that is not in the list sent is theirs.

**A page is tested in every variation (2026-12-25).** "When we do UI testing, we need to test all variations (larger controls off/on, larger text off/on, immersive off/on, combinations of these enabled, etc)." `asan-check.sh` does so for every player (D482), and the pictures of a changed page are looked at.

**Every new binary passes its own checks before it is run on a screen.** The offscreen checks of the exact binary, then `session.py check` on the player it is for ([AGENTS.md](../AGENTS.md), [Build and test](BUILD-AND-TEST.md)).

## How the repositories are kept

**Decision numbers are claimed by whichever branch commits first.** Before committing a decision, fetch and look for the highest number on every branch, on `origin` and local. Ranges were set aside for long branches (D190 to D194 for Cover Flow, D200 on for the M1 Plus), which left gaps ([Decisions that came from branches](DECISIONS-ON-BRANCHES.md)).

**Sonix changes go only to the private `the Sonix fork`.** Branches of Sonix made for Oasis (`album-orders`, `ap80-es9219`, `m1plus-oasis` and the rest) are pushed to `the Sonix fork`, never to Sonix's upstream. Nothing of Oasis's goes to the public `sonixos-rs2ii`.

**Evidence is cleaned before it is committed.** Logs from a player alone can carry the player's network address, the headphones' Bluetooth address (in colon and underscore forms), the network's name and an ADB serial made from the Wi-Fi address: each is redacted before a commit. Diffs are scanned for network names, keys, addresses and serial numbers before a push.

**The checks' old screens are kept in Git's history, not in the tree (2026-12-25).** 42,852 pictures in 407 sets made every checkout 1.1 GB larger, and nothing reads them: the image makers and `session.py` read the checks' JSON reports, which stay. The newest set stays too, as `tools/f28remote.sh page` compares with it. The old ones are in every commit up to 70689cea.

**Commits and pushes at the user's word.** Branches are pushed and pull requests opened or merged when the user says so; merged branches are kept, not deleted.

**Donations go through Ko-fi and GitHub Sponsors (the user, 2026-12-26).** People had written asking to support the work. Ko-fi is the main way, as anyone with a card or PayPal can use it; GitHub Sponsors stands beside it on the public repository. Advised with it: give nothing in return for a donation, and keep them apart from selling Pro, as Polar's rules (read 2026-12-26), like Paddle's, leave donations and sponsorship out. The public repository's button is [`public/github/FUNDING.yml`](../public/github/FUNDING.yml), as `tools/make_public_copy.py` writes `.github` from that folder at each release. On the website the link reads "Donate", since "Support" is the help page. The Ko-fi page is [ko-fi.com/hifioasis](https://ko-fi.com/hifioasis), opened 2026-12-26; the button, the public README and the website link to it. *Still to do:* GitHub Sponsors' approval, and Sponsorships ticked in the public repository's settings.

## Releases

**A GitHub release's notes are the note alone, on every platform (the user, 2026-12-16).** The user's words, on the
Windows app's card-names release: "I think the github release notes should match the other ones. For all platforms",
then "Same as the app's note" over one layout shared by the GitHub releases. A firmware release's GitHub text is the
note the feed carries, with no Details: no reasons, pull-request numbers, test counts or "same code as" lines. The
standing parts stay: the public Release's tables of files and source line, and the feeds release's line naming its
commit. *Why:* the GitHub releases should read as the apps and the site do. Reasons and checks belong in
[Decisions](DECISIONS.md), [Test history](TEST-HISTORY.md) and the pull requests. The shared guide,
[Writing release notes](RELEASE-NOTES.md), says so in "The GitHub release", the same text in every Oasis Core
repository.

## Choices recorded elsewhere

- Kept before SonixOS went: EQ, PEQ and MSEB, Files and Lyrics (2026-11-02); languages, keyboard layouts, screensaver, boot logo, system details, the second slot, button remapping and library settings (2026-11-04). Let go: the EPUB reader (2026-11-02). Not built by choice: metronome, the Game Boy emulator, theme packs, rounded corners and clock position. See [SonixOS features](SONIXOS-FEATURES.md).
- Files read-only (D82, 2026-11-02) was changed by the user on 2026-11-13: Files deletes and moves (D229).
- Wireless on players with radios: every wireless feature but SonixLink, which the user left out on 2026-11-05 (D142); streaming services skipped.
- Per-player settings copies (D172), the R1's image keeping SonixOS 1.3.0 (D166), the AP80's image keeping HiBy OS 1.2 (D186), the M1 Plus's Sonix interface set aside (D216).
- The AP80 Pro Max port's own decisions of 2026-11-09 (the plan, Now Playing regular at first, Sonix's branch, the loader first): section 9 of [The AP80 Pro Max port](AP80-PORT.md).
