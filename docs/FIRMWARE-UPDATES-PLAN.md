# Firmware updates at a sync: the plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Written 2026-12-02 at the user's word ("Yes, write the plan"), against `oasis-core` `0ae01857`, the Windows app `2ca6270`, the update service `2626b2b` and the Mac's `docs/UPDATES.md` of that day. **Every task, 1 to 9, is built and merged as of 2026-12-03 — the player's side (1 to 4), the service's folder (5), the spec on the Mac (6), and Tasks 7 to 9 on both the Mac and Windows. Of Part E, steps 1 to 3 are done (2026-12-03 and 2026-12-04), and the R1 and RS2 II have each installed a development-signed file a Windows sync delivered. The firmware's production key was made by the user on 2026-12-04; its public half is in all four places (step 4; the Mac's PR still to be built and merged there), and the Worker carrying the firmware folder was deployed the same day. The four decisions below were the user's, made the same day as recommended ("Yes, agree to all four").** It is the second of the routes agreed on 2026-11-26 ([Release plan](RELEASE-PLAN.md), "Firmware"). The third, a player downloading over Wi-Fi by itself, is left out.

**Goal:** Oasis Core for Mac and Windows fetch signed firmware from `updates.hifioasis.com` and put it on the player's card at a sync. The listener installs it on the player.

**Architecture:** The player says its version and program on the card. The update service serves a signed firmware feed, mirrored from GitHub releases as the apps' feeds are. The apps read that feed once a day, keep the newest file for each program, and a sync copies it to `.oasis-sync/firmware/<program>.bin`. The player's Software update offers it beside `oasis-update.bin`, with every check it makes today.

**Tech Stack:** C (firmware), Python 3 with `cryptography` (release tools), TypeScript Worker and R2 (service), C#/.NET 10 (Windows), Swift (Mac).

**Spec:** "The design" in this document; the Mac's `docs/UPDATES.md` and `sync-spec/README.md`, which Task 6 adds to.

## The user's decisions (2026-12-02)

1. **Does a sync put an update on the card without being asked?** Yes, with a switch on the player's Sync page, **Bring the player's updates**, on at first. It only puts a file there: nothing installs until Install update is pressed on the player.
2. **Free or Pro?** Free. A fix should reach every player.
3. **Who gets beta firmware?** Versions such as `0.9.0-beta.2` go on the beta feed only, which the beta apps read. From `1.0.0`, each release goes on both feeds. *Replaced on 2026-12-05 (D335): firmware has one line of releases, "only prod", free and as-is. Every release, beta-numbered or not, goes on both feeds from the same signed files, so the stable apps (the public testers') and the Beta apps bring the same firmware.*
4. **Which key signs the feed?** The firmware's production key signs both the files and the feed. It is one purpose, and it is needed at each release anyway. The two can't be confused: a file starts `OASIS-UPDATE 1`, a feed `{`.

## What has to be yours

- **Make the firmware's production key** offline (`native/rs2ii/tools/update_file.py keygen`), with a backup. Until then no release compiles (D315) and Tasks 1 to 9 can be tried with test keys only. *Made by the user on 2026-12-04, kept with the other production keys (`<the key folder>\production\firmware-update.private`); its public half is `MCBgqO2bc9j1pUgY1Pxk5/CBDHV139I7Xq/VW13lUO0=`.*
- **Add `oasis-core` to the mirror's GitHub token** (Contents, read-only). The token then reads the firmware's private source too. If you'd rather it didn't, releases can go in a repository of their own. *The user chose that on 2026-12-04: releases go in `the firmware's releases repository` (private, releases and no source), and the token reads it instead of oasis-core.*
- **The public source copy** before anyone else gets firmware (GPLv3; PR 120, merged 2026-12-02, readied its scan and licences; it is not published). Until then the firmware folder stays behind the access codes. *Published on 2026-12-06 at the user's word: [hifi-dawson/oasis-core-firmware](https://github.com/hifi-dawson/oasis-core-firmware), GPL-3.0, tags `v0.9.0-beta.1` and `v0.9.0-beta.2`; the firmware's feeds and files were opened the same day (Part E step 7).*
- **Deploying the Worker**, and each install on a player, at your word each time.

## The design

**One install by hand first.** Today's builds can't be brought up to date this way: `device.json` says only "Oasis Core on 1.3.0" (SonixOS's version), and they don't know the production key. So the first release goes on each player over ADB, or from the card as a development-signed file. From that one on, a sync can bring the next.

**What the player says.** `.oasis/device.json`, each `.oasis/sync/<player ID>-listening.json` and Wi-Fi sync's `info` gain two keys beside `firmware`, which stays as it is:

```json
{"model":"HiBy R1","playerID":"R1-0123456789","firmware":"Oasis Core on 1.3.0","version":"0.9.0-beta.2","program":"hiby"}
```

`version` and `program` are `OASIS_VERSION` and `OASIS_PROGRAM` (D315). A player without them is offered nothing.

**The feed.** `firmware/beta.json` and `firmware/stable.json`, each with its `.sig`, in Windows' schema 1. `app` is `com.hifioasis.firmware`. `build` is the tagged commit's UTC time as `yyyyMMddHHmm`, so it only goes up. `arch` is the program and `kind` is `firmware`. A release may say `"withdrawn": true`, and is then never offered.

```json
{"schema": 1, "app": "com.hifioasis.firmware", "channel": "beta",
 "releases": [{"version": "0.9.0-beta.2", "build": 202612101500, "date": "2026-12-10T15:00:00Z", "notes": "…",
               "files": [{"arch": "hiby", "kind": "firmware", "name": "Oasis-Core-Firmware-Beta-0.9.0-beta.2-hiby.bin",
                          "size": 6196804, "sha256": "…"}]}]}
```

Stable's files are named `Oasis-Core-Firmware-<version>-<program>.bin`. Each is an `oasis-update.bin` (D315) under another name.

**Releases and tags.** A release is built from the commit tagged `v<VERSION>`, as D315 has it. The GitHub releases the mirror reads are tagged `firmware-<version>` and `firmware-beta-<version>` (a pre-release), on that same commit. Neither starts with `v`, so `Makefile.sonix` doesn't take it for a version tag. Both can be on one commit, which `1.0.0` needs. *Changed 2026-12-04 at the user's choice: those releases are made in `the firmware's releases repository`, a private repository of releases alone, so the mirror's token never reads the firmware's source. Their tags are the same, on that repository's own `main`, and each release's notes name the oasis-core commit tagged `v<version>` it was built from (`docs/BUILD-AND-TEST.md`).* *Since 2026-12-05 (D335) every version has both: `firmware-0.9.0-beta.1` with `stable.json`, and `firmware-beta-0.9.0-beta.1`, a pre-release, with `beta.json`, the same files under each feed's names.*

**Where an app finds it.** From Updates from: its last two parts (`windows/beta.json`, `mac/stable.json`) become `firmware/<channel>.json`, so an access code carries. An address that doesn't end so gives no firmware feed.

**When an app looks.** With its daily update check and with Check now, never during a sync. It keeps the newest file of each program in its data folder (`Firmware/`), checked by the feed's signature, then size and SHA-256, then the file's own lines and signature. A sync uses only what is kept there, so no network is needed and none is waited for.

**What a sync does.** At the end of a sync that wasn't stopped, after its record is written and before any eject (over Wi-Fi before `done`, which is when the player looks, D330), for each program the players of this card say they run (every `<player ID>-listening.json` with both keys):

- If the kept file's version is newer than that of any player with that program, it is written to `.oasis-sync/firmware/<program>.bin`: beside its place, its SHA-256 read back, then renamed, as a backup is put back. One there with that SHA-256 already is left.
- Otherwise one that is there is deleted, as it is when its release is withdrawn.
- It needs its size and 16 MB free. Short of that it is left out, and the page says so.
- A failure here never fails the sync.

`.oasis-sync` is the computer's folder by D21, and Wi-Fi sync already lets a computer write there (`may_change`), so cable, reader and Wi-Fi all work. One file for each program means a card moved between an R1 and an M1 Plus serves both. A hand-copied `oasis-update.bin` at the card's top is never touched.

**What the player does.** Software update looks at both files. Each is judged exactly as today: signature, program, not older, answers `--abi-check`.

- Both ready: the newer version, and level, the one at the top.
- One ready: that one.
- Neither: what it says now of the one at the top. The delivered one says nothing (the listener didn't put it there), but a log line does.

It is told once, "An update is on the card: Settings, Software update". Install, the one-minute trial, the fall back and Go back stay as they are. The player never deletes the delivered file, since it doesn't write in `.oasis-sync`. The next sync does.

**What the app says.** The Sync tab, under Options: **Bring the player's updates**, with "A new Oasis Core firmware for the player is left on its card as a sync ends. Nothing is installed until you choose Install update on the player (Settings, Software update)", and "Oasis Core 0.9 beta 2 is on the card. On the player: Settings, Software update, Install update" once it is there (the words changed on 2026-12-04, after the first look at the switch: "firmware", since plain "Oasis Core" is the computer app's name too, and where Install update is; no full stops, as in every other row). The sync's notification adds "An update for the player is on the card." to what it says. Notes are the feed's.

## Global Constraints

- The feed and files are trusted by signature only, whichever way they came. No app trusts a test key in a release.
- The firmware's private key is never on a player, in a repository or in an app; Claude makes, copies or uses the production key only at the user's word at that moment.
- A player installs nothing by itself. No app ejects because of an update.
- A computer writes only under `.oasis-sync`, its music and playlist folders, as `may_change` has it; the player writes only under `.oasis` (D21).
- Checks use stand-ins and test keys, never `updates.hifioasis.com`, and scratch cards, never a real one. Real players at the user's word.
- The Mac is the spec: Task 6 is agreed there before Tasks 7 to 9 are merged.
- App wording says "Oasis Core 0.9 beta 2", as the player's `version_words` does.
- `firmware` keeps beginning "Oasis Core on ", with no `launcher` beside it: the apps tell a firmware player by that (Windows PR 157, the Mac PR 208, the Launcher PR 89, all 2026-12-02).

## Review Focus

Each has its test in the task named.

- A card that came back from another player: one player's old version must not decide for another's (Task 8, `twoProgramsOneCard`).
- The card pulled while the file is written: no half file under its own name (Task 8, `cutShort`; Task 2, `delivered-cut`).
- A development build level with the release: it isn't offered the same version again at every sync (Task 7, `levelDevelopment`).
- A feed changed, unsigned, older than the last one seen, or with a release the app can't read: nothing offered, nothing already on the card lost to a network fault (Task 7, `badFeedKeepsWhatIsKept`).
- A player set up before this, with no `version`: the sync goes exactly as before (Task 8, `playerThatDoesntSay`).

## Part A: the firmware (`oasis-core`)

Branch `feature/delivered-updates`. **Tasks 1 to 3 were built on 2026-12-02 (D330), and Task 4 on 2026-12-03** (branch `feature/firmware-feed`, with one addition: HEAD must carry the tag `v<version>` the files say, not merely be tagged, so a feed cannot claim a version built from another commit). Tasks 1 to 3 came with three changes: the notice waits for anything else told (Task 3); telling how an install went is `update_outcome`, apart from `update_news`; and Software update's page is the one there was, so it was not captured again.

### Task 1: The player says its version and program

**Files:** Modify `native/rs2ii/src/oasis_sync.h`, `oasis_sync.c` (`oasis_sync_write`), `lib_sonix.c` (`sync_who`), `wifi_sync.h`, `wifi_sync.c` (the `info` answer, and the fields' list beside `setup.firmware`), `session.c` (where it fills `WifiSyncSetup`). Test: `native/rs2ii/tools/oasis-sync-test.c`, `wifi-sync-test.c`.

**Interfaces:** Produces `OasisSyncPlayer.version`, `OasisSyncPlayer.program` and `WifiSyncSetup`'s `version` and `program`, all `const char *`; NULL or "" leaves the key out.

- [x] **Step 1: Failing tests.** `oasis-sync-test.c`: with `.version = "0.9.0-beta.2", .program = "hiby"`, both files contain `"version":"0.9.0-beta.2","program":"hiby"` directly after `firmware`; with both NULL, neither contains `"version"` nor `"program"`. `wifi-sync-test.c`: `info`'s `device` has the same two values.
- [x] **Step 2:** `tools/asan-check.sh` fails at those two tests.
- [x] **Step 3: Write them**, `sync_who` and `session.c`'s setup giving `OASIS_VERSION` and `OASIS_PROGRAM` from `version.h`. `lib_sonix_sync_who` stays as it is.
- [x] **Step 4:** `tools/asan-check.sh` exits 0.
- [x] **Step 5: Commit** "The player says its version and program on the card".

### Task 2: Software update looks at the delivered file

**Files:** Modify `native/rs2ii/src/update.c`, `update.h`, `update_state.h`. Test: `native/rs2ii/tools/update-test.c`.

**Interfaces:** `update_look`, `update_news` and `update_install` keep their signatures. Produces `OasisUpdateState.delivered` (`bool`: the file offered is the delivered one). Inside `update.c`: `static bool choose(const char *card_root, bool *delivered)`, which all three use, and `static void file_path(const char *card_root, bool delivered, char *out, size_t size)`, the delivered path being `<card>/.oasis-sync/firmware/<this_program()>.bin`.

Each place has its own judged-signature note (`update-checked`, `update-checked-delivered`). With one note the two files would be read through in turn at every look.

- [x] **Step 1: Failing tests**, files made and signed as the existing cases do:

| Case | Top | Delivered | Expected |
|---|---|---|---|
| `delivered-only` | none | beta.2, good | `UPDATE_READY`, version beta.2, `delivered` true; install installs it |
| `delivered-newer` | beta.2 | beta.3 | READY beta.3, `delivered` |
| `top-newer` | beta.3 | beta.2 | READY beta.3, not `delivered` |
| `level` | beta.2 | beta.2, another build | READY, not `delivered` |
| `delivered-wins-over-bad` | damaged | beta.2 | READY beta.2, `delivered` |
| `delivered-bad-is-quiet` | none | each of damaged, unsigned, another key, other program, older, same build | `UPDATE_NONE`, `delivered` false |
| `top-bad-still-said` | unsigned | older | `UPDATE_UNSIGNED` |
| `delivered-cut` | none | the first half of a good file | `UPDATE_NONE` |
| `told-once` | none | beta.2 | `update_news` says it once, and nothing the second time |
| `note-each` | good | good | a second `update_look` reads neither file through (as the present test of the note does) |

- [x] **Step 2:** `tools/asan-check.sh` fails at those.
- [x] **Step 3: Implement.** `card_tidy` needs no change: the computer writes here and tidies here.
- [x] **Step 4:** exits 0, the existing update cases unchanged.
- [x] **Step 5: Commit** "Software update takes the file a computer's sync brings".

### Task 3: The card coming back

**Files:** Modify `native/rs2ii/src/session.c` (where a card comes back without Oasis starting afresh, if it does on any path, and after Wi-Fi sync's done). Test: the offscreen test's update pages in `ui.c`.

- [x] **Step 1: Find** each way a sync ends (the cable, Take the card back, Wi-Fi sync's done) and write down in `docs/DECISIONS.md` which call `update_look` and `update_news` today.
- [x] **Step 2:** For each that doesn't, call `update_relook()` and say `update_news`'s line once, by the same code the session's start uses. The notice waits until the card is back.
- [x] **Step 3:** `tools/asan-check.sh` exits 0; the capture of Software update with a delivered file is looked at in all three sizes. No new words are needed: it is the line and the sheet there are.
- [x] **Step 4: Commit** "A delivered update is told when the card is back".

### Task 4: Making a release's feed

**Files:** Create `native/rs2ii/tools/firmware_feed.py`, `native/rs2ii/tools/firmware_feed_test.py`. Modify `tools/asan-check.sh`, `docs/RELEASE-PLAN.md`, `docs/BUILD-AND-TEST.md`.

**Interfaces:** `firmware_feed.py make --channel stable|beta --out DIR --key PRIVATE [--earlier FEED] [--notes FILE] [--trial] UPDATE.bin…` writes `<channel>.json`, `<channel>.json.sig` and the named copies. `firmware_feed.py withdraw FEED VERSION --key PRIVATE --out DIR`. `firmware_feed.py check FEED --public KEY`. It uses `update_file.py`'s `read_private`, `public_of` and `read_public`.

- [x] **Step 1: Failing tests:** a feed of three programs' files has the design's fields, and `check` passes it; a changed byte fails; `--earlier` keeps ten releases, newest first, and refuses one signed by another key; a `+development` file is refused; files of two versions are refused; two files of one program are refused; `--channel stable` refuses a version with a pre-release part; a file not signed by the same key is refused; a `build` not above the earlier feed's is refused; `withdraw` marks the one release and leaves every other field as it was; `--trial` with any key but the development key is refused.
- [x] **Step 2:** Run `python3 tools/firmware_feed_test.py`: FAIL, no such module.
- [x] **Step 3: Implement.** `build` and `date` are HEAD's commit time (`git show -s --format=%ct HEAD`) in UTC; the script refuses an untagged HEAD. `--trial`, for Part E's first three steps, takes an untagged HEAD and `+development` files, and refuses any key but one whose public half is `update_keys.h`'s development key.
- [x] **Step 4:** PASS, and `asan-check.sh` runs it.
- [x] **Step 5: Commit** "The firmware's feed, made and signed on the PC".

## Part B: the service (`the update service`)

**Task 5 was built on 2026-12-03** (the update service PR 2, merge `a5250d6`, branch `claude/firmware-folder-and-mirror`; `npm test` 75 passed, was 64). Two things came out other than as written here: the tag mismatch's message had to be reworded, since "the feed's newest build is N" says nothing for a version tag; and one existing Launcher case did change, the one that runs the whole of production's `MIRRORS` through `mirrorAll` and asserts the complete result, which now carries the firmware's two channels, both "waiting for its key". **Nothing is deployed:** that waits for the user, as does the production key and oasis-core's place on the mirror's GitHub token.

### Task 5: The firmware folder

**Files:** Modify `src/index.ts` (`KINDS`), `src/mirror.ts` (`FEED_FILES`, the tag, the `tags` check in `mirrors`), `wrangler.jsonc`, `README.md`. Test: `test/serve.test.ts`, `test/feed-mirror.test.ts`.

**Interfaces:** `KINDS.bin` and `FEED_FILES.bin` are `application/octet-stream`, a download. A `tags` entry must hold `{build}` or `{version}`; `{version}` is the newest release's `version`, which must be a string of letters, digits, dots and dashes. Configuration: `FOLDERS` gains `firmware`; `MIRRORS` gains

```json
"firmware": {"kind": "feed", "repo": "oasis-core", "keys": [],
  "apps": {"stable": "com.hifioasis.firmware", "beta": "com.hifioasis.firmware"},
  "tags": {"stable": "firmware-{version}", "beta": "firmware-beta-{version}"}}
```

`keys` is empty until the production key exists, and the mirror then says "waiting for its key". Nothing goes in `OPEN_FILES`. *Since 2026-12-04 (the update service, step 4) `keys` holds the production key's public half, and the firmware's development key is among the `TEST_KEYS` no mirror may trust.*

- [x] **Step 1: Failing tests:** `/firmware/beta.json` answers 404 with no code and 200 with one (the test at `serve.test.ts:112` now expects 404 for a missing file only); a `.bin` is served as a download kept a day; the mirror copies a feed whose release is tagged `firmware-beta-0.9.0-beta.2` and its three files; it refuses one tagged for another version, one with a version such as `../x`, and one signed by another key; a feed changed only by `"withdrawn": true` is copied again; a `tags` entry with neither placeholder throws.
- [x] **Step 2:** `npm test`: those fail.
- [x] **Step 3: Implement.**
- [x] **Step 4:** `npm test` passes, the Mac's, Windows' and Launcher's cases unchanged.
- [x] **Step 5: Commit** "The firmware's folder and its mirror". Deploying waits for the user.

## Part C: the spec and the Mac (`the Mac app`)

**Task 6 was agreed and merged on 2026-12-03** (the Mac's PR 219, `e64d230`, the three documents; PR 218 was closed, and its seven `firmware-*` cases landed with the engine that passes them, so the Mac's suite never sat red). Two Mac sessions reviewed the spec first and found four points **this plan has wrong** — they are listed under "How to apply" below and the spec wins over this prose wherever they differ. PR 220 fixed two contradictions and a backwards claim in the spec itself, and PR 226 added a case for what is kept belonging to its feed. **Tasks 7M to 9M followed the same evening** (GitHub dates them 2026-12-04, UTC): PR 221 (the feed read and kept, and the sync that puts it on the card) and PR 227 (the app's half). **PR 230 has merged too** (`ac6bc64`), "one flag decides both feeds" — the Mac's counterpart to Windows' PR 167: a Mac session built it, broke it three ways to watch it fail for the right reason, and ran the full pre-merge pass on the branch and on `main` one after the other, with every one of the 60 release suites passing on both and the iPhone and Apple TV apps building either way (`--selftest-firmware` 221, `--selftest-conformance` 453). The Mac's own steps, `docs/FIRMWARE-MAC-TASKS.md`, were brought up to the same moment by PR 231. **None of the Mac's firmware work is released, where Windows' is:** `b202612031622` and `beta202612031625` were tagged before PR 221 merged and neither tree holds `FirmwareShelf.swift`, so a Mac and a Windows computer on each platform's newest release do not behave alike here, and nothing has gone from a Mac to a real player.

### Task 6: The spec, on the Mac's `main`

**Files:** Modify `docs/UPDATES.md` (a "Firmware" section: the design's feed, names, tags, address and checks), `sync-spec/README.md` (`device.json` and the listening file's two keys; `.oasis-sync/firmware/`; `options.firmwareUpdates`), `sync-spec/WIFI.md` (`info`). Create `sync-spec/cases/firmware-*`.

**Interfaces:** `options.firmwareUpdates` in `card.json`, a boolean; missing, or not a boolean, is **true** (decision 1). The cases, each a feed's newest release, the card's listening files and what is at `.oasis-sync/firmware/`, with what the sync leaves there:

| Case | Says |
|---|---|
| `firmware-newer` | written for the one program |
| `firmware-same` | nothing there, and one that was is deleted |
| `firmware-two-programs` | an R1 at beta.2 and an M1 Plus at beta.1, newest beta.2: the M1 Plus's alone |
| `firmware-two-players` | two HiBys, one behind: written |
| `firmware-silent` | no `version`: nothing written, nothing deleted |
| `firmware-withdrawn` | the newest withdrawn: the newest of the rest decides |
| `firmware-off` | switch off: nothing written, one that was is deleted |

- [x] **Step 1:** Write the sections and cases. **Step 2:** The Mac session and the user agree them. **Step 3: Commit.**

### Task 7M, 8M, 9M: the Mac's engine, sync and page

The Mac session writes its own steps from Task 6 and Tasks 7 to 9 below: the same behaviors and test names in Swift, with its own file names. They are not repeated here.

## Part D: Windows (`the Windows app`)

Branch `feature/firmware-updates`.

**Tasks 7 to 9 were built and merged on 2026-12-03** (PR 165 for Task 7, PR 166 for Tasks 8 and 9 with Part E step 1), **released in `b202612031904` and `beta202612031907`**, both unsigned. Two changes followed, each released as a pair of its own:

- **PR 167** (`b202612032117` / `beta202612032120`): what is kept belongs to **the feed it came from**, keyed by the feed's **address**, and a feed's channel is the one its address names rather than the app's edition. Keying by channel was a one-way door — a local trial feed's higher build locked production out for ever — and an app using its own edition's channel collapsed both lists onto one firmware address.
- **PR 169** (`b202612032136` / `beta202612032139`): an access code in Software update's check log masked in **every form an address is written in**. The old rule matched only `/a/<code>/` with forward slashes and a trailing one, so a folder on this computer, an address ending at the code, a path with a part of its own named `a`, and a `user:password@host` sign-in all reached a log that Send feedback uploads.

`--selftest-firmware` is 227 checks and the 17 `firmware-*` cases pass. **Task 9's step 5, the screenshots, was done on 2026-12-04** (Windows PR 174, `docs/screenshots/2026-12-04-firmware-switch/`): the switch is the last row of Options, nothing clipped in Day or Night; the PR lists what reads badly, unchanged until the user says. The same day an independent check found the access code still reaching the log through Windows' own error words, which name the path (`…\a\<code>\…` for a folder on this computer); Windows PR 172 masks them, open for the user to merge. Three things the plan did not foresee are in `docs/DECISIONS.md` on the Windows side: a withdrawn release stayed on when nothing newer downloaded; a failed download deleted another computer's delivery; and masking an access code into a shelf file needed three attempts before the code stopped leaking.

### Task 7: Reading and keeping firmware

**Files:** Create `src/OasisCore.Core/Updating/FirmwareFeed.cs`, `FirmwareVersion.cs`, `FirmwareShelf.cs`; `src/OasisCore.SelfTest/Tests/FirmwareTests.cs` (`--selftest-firmware`). Modify `UpdateFeed.cs` (`Release` gains `bool Withdrawn`; the writer keeps it), `UpdateClient.cs` (`Read` and `Download` usable with an app ID and keys of the caller's).

**Interfaces:**

```csharp
public sealed record FirmwareVersion(ulong Major, ulong Minor, ulong Patch, string Pre, bool Development) : IComparable<FirmwareVersion>
{ public static FirmwareVersion? Parse(string s); public string Words { get; } } // "0.9 beta 2"
public static class FirmwareFeed
{
    public const string AppId = "com.hifioasis.firmware", Kind = "firmware";
    public static IReadOnlyList<byte[]> TrustedKeys { get; }                      // the production key, when made; where Licensing.TrustsTestKey, the firmware's development key too
    public static string? Address(string updatesFrom, string channel);            // null: no firmware feed there
    public static UpdateFeed.Choice? Newest(UpdateFeed feed, string program);     // never withdrawn
    public static bool IsGoodFile(string file, string program, string version, IReadOnlyList<byte[]> keys);
}
public sealed class FirmwareShelf(string folder)                                   // <data>\Firmware
{
    public sealed record Kept(string Program, string Version, string File, long Size, string Sha256, string? Notes);
    public Task Refresh(string updatesFrom, string channel, IReadOnlyList<byte[]> keys, CancellationToken ct);
    public Kept? For(string program);
    public bool Known { get; }                                                     // a feed has been read and checked
}
```

`FirmwareVersion` orders as `oasis_version_compare` (`version.h`), what is after `+` not counting.

- [x] **Step 1: Failing tests.** `versions`: the C test's own list of pairs, each way round. `levelDevelopment`: `0.9.0-beta.2+development` and `0.9.0-beta.2` compare equal. `address`: `https://updates.hifioasis.com/a/<code>/windows/beta.json` gives `…/a/<code>/firmware/beta.json`; a folder on this computer gives its sibling; `https://example.com/list.json` gives null. `goodFile`: a file from `update_file.py`'s form passes; one byte changed in the program, another program, another version and another key each fail. `withdrawn`: never chosen. `badFeedKeepsWhatIsKept`: unsigned, unreadable, for another app, with a lower newest build than last time, or the service not answering, leaves `For` as it was. `badDownload`: a wrong size, SHA-256 or file signature keeps nothing and leaves no file. `releaseTrustsNoTestKey`.
- [x] **Step 2:** `OasisSelfTest.exe --selftest-firmware` fails.
- [x] **Step 3: Implement**, with stand-ins as `UpdateFeedTests` has them.
- [x] **Step 4:** `--selftest-firmware` and `--selftest-update-feed` pass.
- [x] **Step 5: Commit** "The firmware's feed read, checked and kept".

### Task 8: Putting it on the card

**Files:** Create `src/OasisCore.Core/Sync/FirmwareDelivery.cs`. Modify `SyncListening.cs` (`PlayerListening` gains `Version`, `Program`), `SyncSpec.cs` (`OasisDeviceInfo` the same; `SyncOptions.FirmwareUpdates`, on unless it is `false`). Test: `FirmwareTests.cs`, and the `firmware-*` cases in the conformance test.

**Interfaces:**

```csharp
public static class FirmwareDelivery
{
    public const string Folder = ".oasis-sync/firmware";
    public const long Spare = 16 << 20;
    public sealed record Outcome(string? Version, bool OnCard, bool NoRoom);
    public static Outcome Deliver(ICardFS card, bool on, FirmwareShelf shelf, IReadOnlyList<PlayerListening> players, long free, Action<string> note);
}
```

It writes with `PlayerBackups.WriteChecked`. It never throws for a card's fault: it notes it and says `OnCard` false. While `shelf.Known` is false it writes and deletes nothing, so a computer that never reached the feed leaves another's delivery alone.

- [x] **Step 1: Failing tests:** `newer`, `same`, `twoPlayers`, `switchOff`, `playerThatDoesntSay` (the card byte for byte as it was), `twoProgramsOneCard` (the R1's version never decides for the M1 Plus), `programThatIsntAName` (`program` of `../x`, `a/b` or empty writes nothing), `alreadyThere` (its modified time unchanged), `noRoom` (one byte short of size + `Spare`), `cutShort` (the card gone part-way: nothing under the file's name, and the next sync finishes it and takes the `.oasis-partial` away), `spoiledCopy` (read back wrong: nothing there), `cardReadOnly` (the sync's result unchanged), `unknownFeed`, `topFileUntouched` (`oasis-update.bin` as it was), and the seven `firmware-*` cases.
- [x] **Step 2:** fails. **Step 3: Implement.** **Step 4:** `--selftest-firmware`, `-conformance`, `-sync`, `-card-paths`, `-player-backup` pass.
- [x] **Step 5: Commit** "A sync puts the player's update on its card".

### Task 9: The app

**Files:** Modify `AppModel.Update.cs` (the daily check and Check now refresh the shelf), `AppModel.Devices.cs` and `AppModel.Storages.cs` (deliver after `TakeInListening`, before any eject and, over Wi-Fi, before `done`, off the UI thread; each storage of a player by itself), `Pages/Devices/DeviceSyncView.cs` (the switch and its line), `docs/DECISIONS.md`.

**Interfaces:** Consumes `FirmwareShelf.Refresh/For/Known` and `FirmwareDelivery.Deliver`. Strings exactly: **Bring the player's updates**; "Oasis Core {words} is on the card. On the player: Settings, Software update, Install update"; "There is no room on the card for the player's update" (both changed 2026-12-04, Windows PR 178, and asked of the Mac); in the notification, "An update for the player is on the card."

- [x] **Step 1: Failing tests** in `--selftest-sync`, through the app's own model where the others are: delivered before an eject when Eject after syncing is on; not when the sync was stopped; nothing said when nothing was delivered; a sync never waits on the network (the stand-in held open, the sync ends).
- [x] **Step 2:** fails. **Step 3: Implement.** **Step 4:** all sync suites pass, and both projects build.
- [x] **Step 5:** Screenshots of the Sync tab, Day and Night, with `--no-devices` (2026-12-04, Windows PR 174). **Step 6: Commit** "Bring the player's updates".

## Part E: trying it, then the first release

**Step 1 was run twice on 2026-12-03** (`the Windows app`, `docs/test-rounds/2026-12-03-desktop-firmware-e2e.md`): once with the card step by hand, then again once Task 8 was built, with the real `FirmwareDelivery`. Four of the five links were the real code; only the service's mirror stood in, since its `keys` is empty until the production key exists. **Steps 2 and 3 were run on the R1 on 2026-12-04** (`docs/TEST-HISTORY.md`, "A sync bringing the player's own update"). It ran `0ad343bd` (`main` at `a9cfa3a`, which carries Tasks 1 to 3 and the D330 review's fixes), so it needed no flashing first. A real player's `update.c` has now installed a file a computer's sync wrote, both over the cable and over Wi-Fi, and has refused the three bad files. The RS2 II over the cable followed the same day, so step 2 is done. Step 4 (the production key) is next, at the user's word.

**Step 4, the production key, must stay after steps 2 and 3.** Until 2026-12-04 nothing had tested a real player's `update.c` accepting a file an app produced, since both apps' readers are reimplementations of that parser from reading its source. Windows' reader and the R1 have now agreed on one, over the cable and over Wi-Fi; the Mac's reader has not yet been tried against a player. Making the key first would mean signing real firmware with a real key before anyone knows players take the format. `firmware/<channel>.json` answered 404 for two reasons, not one — the Worker carrying the firmware folder has never been deployed, and its `keys` was `[]`, so the mirror would only say "waiting for its key". Step 4 filled `keys` and deployed the Worker (2026-12-04); the mirror's GitHub token was given the firmware's releases repository on 2026-12-05 (step 4's note), so a release's feed can be copied.

In this order, each at the user's word:

- [x] 1. **Stand-in, end to end on the PC:** test keys, `npm run dev`'s service, a scratch card with a stand-in player's files, and Task 2's test reading what Windows wrote.
- [x] 2. **One real player, development key:** the R1 or R3 Pro II on a build of this, a higher `VERSION`'s file delivered by a debug app over the cable, installed on the player. Then the same over Wi-Fi sync, and the RS2 II over the cable. *The R1 over the cable and over Wi-Fi sync both passed on 2026-12-04 (`docs/TEST-HISTORY.md`): Windows' debug app delivered `0.9.0-beta.2+development` at a cable sync and `0.9.0-beta.3+development` at a Wi-Fi sync, and the R1 installed each and kept it. The RS2 II over the cable passed the same day. It was first given `main`'s build by hand, since its own predated Task 1. A cable sync then delivered `0.9.0-beta.3+development`, which it installed and kept, and Go back took it back to the build before.*
- [x] 3. **Must be refused there too:** a changed file, another program's, an older one. *On the R1, 2026-12-04: a changed file (one byte), the M1 Plus's file and the R1's own older build, each at `.oasis-sync/firmware/hiby.bin` and signed with the development key, were judged at each start and not offered (states 5, 6 and 7), and nothing was installed.*
- [x] 4. The production key made (the user), its public half in `update_keys.h`, `FirmwareFeed.TrustedKeys`, the Mac's, and the mirror's `keys`; the Worker deployed. *2026-12-04: the user made the key with `update_file.py keygen` (no session read its private half), and its public half, `MCBgqO2bc9j1pUgY1Pxk5/CBDHV139I7Xq/VW13lUO0=`, went in `update_keys.h` (`asan-check.sh` passed, now checking that a release trusts the production key alone and a development build both, and that the header without it still doesn't compile for a release), Windows' `FirmwareFeed.ProductionKeysBase64` (`--selftest-firmware` and `--selftest-conformance` passed in Debug and Release), the Mac's `productionKeysBase64` (written on the PC, not compiled: a Mac session builds it) and the mirror's `keys` (`npm test` 76 passed; the firmware's development key added to `TEST_KEYS`), each in a PR of its own. oasis-core 149, Windows 184 and the update service 3 were merged the same day at the user's word. **The Worker was deployed** the same day at the user's word ("deploy the Worker"), from the update service `main` at `7ee9156`, version `d3d118ed`. It is the first deploy carrying the firmware folder; the one before was `2cab0257`, PR 1's of 2026-11-27. Before and after, `mac/beta.json`, `windows/beta.json`, `launcher/stable.json` and `launcher/beta.json` answered 200, and `mac/stable.json`, `windows/stable.json` and `firmware/beta.json` 404 without a code. The first scheduled mirror run after it (20:45 UTC) ended "ok", logging only `mirror firmware/stable` and `mirror firmware/beta`: "GitHub answered 404 for the releases", since the token does not reach oasis-core yet. Each mirror runs on its own, the firmware's last, so the Launcher's and Windows' went on as before (a mirror logs only a failure). The Mac's PR 239 was built and merged in a Mac session the same day (`87bb3d6`). Then, at the user's choice, the releases moved to a repository of their own, `the firmware's releases repository` (private, releases and no source; the update service PR 4), so the mirror's token reads that and never oasis-core. The Worker was deployed with PR 4 the same day (`16c59ce6`; `2ee1c579`, PR 5's, is live since). **2026-12-05: the user swapped the token's repositories on GitHub** (Edit, not Regenerate, so its value is unchanged and the Worker's secret was not touched): it now covers `the Launcher`, `the Windows app` and `the firmware's releases repository`, Contents read-only, and no longer `oasis-core`. The next scheduled mirror run (14:15 UTC), watched with `wrangler tail`, ended "Ok" and logged nothing, where the runs before had logged "GitHub answered 404 for the releases" for `firmware/stable` and `firmware/beta` (a mirror logs only a failure). Before and after, `windows/stable.json` and `launcher/stable.json` answered 200 and `firmware/stable.json` 404 (behind the access codes, and no release yet). Not yet seen: the mirror copying a release, since none exists (step 5). Until the apps carrying the key are released, no released app trusts a firmware feed.*
- [x] 5. The first release (`v0.9.0-beta.1`), checked on each player and installed by hand. *Published on both feeds (D335).* *Done on 2026-12-05 (`docs/TEST-HISTORY.md`, "The first firmware release"). `v0.9.0-beta.1` is `main` at `7054d69` (PR 152). Built in a WSL clone of the tag against Sonix `17b1835` (the F28's against `cd0025a`), each saying `0.9.0-beta.1` with `OASIS_RELEASE 1`: `hiby` `b56b1160`, `m1plus` `395464a3`, `f28` `a8a83d2c`. `asan-check.sh` passed on that tree. Each player got it at the user's word, one at a time. The R1 (14:28 UTC), the R3 Pro II (14:37), the RS2 II (14:50) and the AP80 Pro Max (15:02) each passed `session.py check` with `b56b1160` on its own card, got it from `session.py boot on`, and was up past its one-minute trial with `boot-tries` cleared. The M1 Plus, which has no `session.py check` and no music on its card, ran `395464a3` from `/tmp` first, then got it by hand in `/mnt/data/oasis-program` (15:09), with `59fcdca6` as `oasis-ui.previous`, and started it after a reboot. At the user's word the three files and both feeds were signed with the production key (`build` `202612051420`, each checked against its public half) and published as `firmware-0.9.0-beta.1` and the pre-release `firmware-beta-0.9.0-beta.1` in `the firmware's releases repository` (14:44 UTC). The mirror had fetched every file of both by 15:10.*
- [x] 6. The second release through the feed, behind the access codes, on the owner's players. *Published, not yet delivered (2026-12-05 and 2026-12-06). `v0.9.0-beta.2` is `main` at `1355caa` (PR 155). Built as release 1 was: `hiby` `2568df5c`, `m1plus` `4ae395a4`, `f28` `e5eb3e5a`. `2568df5c` passed `session.py check` on the R1, which was then started on `0.9.0-beta.1` again. At the user's word it was signed with each feed's beta.1 carried over by `--earlier` (`build` `202612051514`, two releases kept), published as `firmware-0.9.0-beta.2` and the pre-release `firmware-beta-0.9.0-beta.2` (15:22 UTC), and mirrored by 15:41. The user's installed Windows app reads the open `windows/stable.json` with no access code, so its firmware address answers 404 and its R1 page said "Updates not known" after Look now. The user chose to wait for step 7 rather than put a code in. Found on the way: the app's "Use this library and sync", taking over the R1's card from the Mac's library before any firmware was known, rewrote the card's 10 Mac playlists as empty files. Copied 0 and removed 0, but a loss all the same. They and the Mac's `.oasis-sync` were put back byte for byte from the sync's own history and a copy taken first. The Windows fault has a session of its own. Left: once step 7 opens the folder, Look now, a cable sync with the PC's playlists unticked for the R1, and Install update on the R1.* *Done on 2026-12-06 (`docs/TEST-HISTORY.md`, "The second firmware release through a sync"). With step 7's feeds open, the user's Windows app read `firmware/stable.json` and kept beta.2. Two cable syncs of the R1 at 17:45 UTC left `.oasis-sync/firmware/hiby.bin` on its card, byte for byte the signed file (SHA-256 `1049ea11`). The R1 offered it in Software update, and the user installed it: "OASIS_UPDATE 0.9.0-beta.2 for hiby, signed with the production key", "installed 2568df5c over b56b1160". It runs `2568df5c` and has stayed up past its trial. Two things came out of it. The R1 had been switching off when its cable was pulled. The cause was its 80 % charge limit: with the target lowered to 4.20 V (`REG64` 0x03) and the battery full at 4.34 V, the AXP2101 cuts the battery off from the system. With both charge switches off the R1 keeps running. And the takeover syncs again emptied the card's 10 Mac playlists (Windows' fix, PR 207, was released a minute after). They and the Mac's `.oasis-sync` were put back byte for byte.*
- [x] 7. The public source copy up, then `firmware/beta.json` and `firmware/Oasis-Core-Firmware-Beta-` in `OPEN_FILES` for testers. *Changed by D335 (2026-12-05): testers run the stable apps (prod is the public test channel), and firmware has one line of releases on both feeds, so `firmware/stable.json`, its `.sig` and `firmware/Oasis-Core-Firmware-` files are opened as well as the beta ones.* *Done on 2026-12-06, each at the user's word. `tools/make_public_copy.py` was first brought up to the Sonix the releases build with: it still took `settings-pass` `4b230fa` and had no F28 Sonix, though `f28.bin` is in each release. It now takes `sonix-player` at `wifi-rfkill` `17b1835` and the F28's at `f28-oasis` `cd0025a` as `sonix-player-f28` (`./build.sh f28`). In the documents alone, the private repositories are named by what they are and the key folder is not named (the user's choice); a computer's name is softened anywhere. The scan then stopped on one line, the owner's Mac by name in `docs/PLAYERS.md`, now changed here too. Copies of both tags were clean, and a check of every file, binaries included, found no name, address or path of the owner's. From `v0.9.0-beta.2`'s copy alone, all three programs built as release `0.9.0-beta.2` (`hiby` `ea07fbc7`, `m1plus` `b296b763`, `f28` `160b3a38`, each passing its glibc check; other hashes than the published files only for the build paths compiled in, as in D307). Its Sonix folders are byte for byte `17b1835`, `cd0025a` and `b44d2db` (less the two faces left out), and no compiled source differs from the tag. The copies went up as the public [hifi-dawson/oasis-core-firmware](https://github.com/hifi-dawson/oasis-core-firmware) (GPL-3.0; owner, name and author the user's choice), two commits by `hifi-dawson` with GitHub's no-reply address, tagged `v0.9.0-beta.1` (`90bd2b7`) and `v0.9.0-beta.2` (`748fd31`): beta.1's differs from beta.2's only in `VERSION` and one line of this plan. Then the update service PR 7 (merge `91abc03`, `npm test` 76 passed) put `firmware/stable.json`, `firmware/beta.json`, `firmware/Oasis-Core-Firmware-` and `firmware/Oasis-Core-Firmware-Beta-` in `OPEN_FILES`, and the Worker was deployed (version `99c217bb`; `2ee1c579` before). With no code, both feeds and their `.sig`s answer 200, `Oasis-Core-Firmware-0.9.0-beta.2-hiby.bin` downloads with the feed's SHA-256, and `firmware/releases/…` still answers 404; `windows/`, `mac/` and `launcher/stable.json` answer 200 as before. Left: About's Licenses page on the player does not yet say where the source is (decision 8's step 3); upstream Sonix's GitHub address, which the copy's credits link to, answers 404.*

Since D459 a release's lists name its install images too, which changes a release's steps: they are in the [Release plan](RELEASE-PLAN.md), "Firmware".

## Order and size

Tasks 1 to 3, 4, 5 and 6 don't wait for each other. Tasks 7 to 9 wait for 6, and the Mac's go alongside Windows'. Part E waits for all. Tasks 1 to 3 are worth having in the next build put on any player, since only a build with them can be brought up to date.

## Left out

The player downloading by itself over Wi-Fi (designed and agreed on 2026-12-05 in [its own plan](FIRMWARE-UPDATES-ONLINE.md), D336 to D339); firmware images (`.upt`), so a change to the kernel or a driver still needs one by hand; staged rollout; the Launcher and the iPhone app, which only have to leave `.oasis-sync/firmware/` and `options.firmwareUpdates` as they find them (Task 6 says so).
