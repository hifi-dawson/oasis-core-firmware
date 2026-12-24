# The player's own update over Wi-Fi: the design and the plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Written 2026-12-05 against `oasis-core` `3114bfd`, the update service `0662687`, the Mac's `docs/UPDATES.md` of that day and Sonix `17b1835` (`wifi-rfkill`, the pin). It is the third route of 2026-11-26 ([Release plan](RELEASE-PLAN.md), "Firmware", Route 2), which [the delivered-update plan](FIRMWARE-UPDATES-PLAN.md) left out. The user asked for it on 2026-12-05: "Let's build the update over internet into Oasis Core firmware, for WiFi enabled DAPs", beside "I like the wifi and USB sync options for getting updates to the player". **The user answered the four questions at the end the same day** (D336 to D339): all four players with Wi-Fi; check and download by itself by default, "with configurable options"; no way round the access code, "wait for the software update mirror to be up"; Mozilla's whole list built in. Where this document said otherwise before those answers, it has been changed to them.

**Goal:** A player with Wi-Fi finds its own update on `updates.hifioasis.com`, downloads it to the card and offers it in Software update. The listener installs it, as today. The update a computer's sync brings stays exactly as it is.

**Architecture:** The player reads the same signed feed the apps read (`firmware/stable.json` and its `.sig`), checks it with the key its `update_keys.h` already holds, and downloads the newest file for its program into Oasis's own folder on the card, `.oasis/firmware/<program>.bin`, by ranges, so a download cut off goes on where it stopped. Software update then judges that file exactly as it judges the two it knows (D107, D315, D330) and offers the best of the three. Sonix's HTTPS client, already compiled into Oasis, does the fetching; Oasis brings the certificate list.

**Tech Stack:** C (firmware), Sonix's `net/http.c` and `net/tls.c` over the image's own OpenSSL 1.1.1 (opened with `dlopen`), Monocypher's Ed25519, Sonix's `core/json.c`, `sha256.c` and `base64.c`.

## What the players can do today

Read from the source and from the images' root file systems kept in WSL (`/root/r1-stock-root`, `/root/r3p2-stock`, `/root/ap80-rootfs2`, `/root/m1plus/build-L2/work/rootfs`, `/root/oasis-build/image10`) on 2026-12-05. Nothing was read off a player.

| | R1 | R3 Pro II | AP80 Pro Max | M1 Plus | RS2 II | F28 |
|---|---|---|---|---|---|---|
| Wi-Fi in Oasis (`oasis_wifi`) | yes | yes | yes | yes | no radio | no radio |
| `libssl.so.1.1` (OpenSSL 1.1.1) | yes | yes | yes | yes | yes | — |
| `/usr/bin/ntpdate` | yes | yes | yes | yes | yes | — |
| A certificate list | the image's, from Sonix's packer, by the release plan; to read once on the player | the same | **none** (`/etc/ssl/certs` empty, no `cert.pem`) | **none** | Sonix's `cert.pem` (Mozilla, 121 roots) | — |
| Program | `hiby` | `hiby` | `hiby` | `m1plus` | `hiby` | `f28` |

- **An HTTPS client is there.** `Makefile.sonix` compiles all of Sonix's `src/system`, so `net/http.c` (HTTP/1.1, redirects, `http_request` with headers of the caller's, any 2xx) and `net/tls.c` (OpenSSL by `dlopen`, `SSL_VERIFY_PEER`, the name checked with `SSL_set1_host`, an error a person can act on for a wrong clock) are already in `oasis-ui`; nothing in Oasis calls them yet but the clock's zone lookup. A player whose image has no `libssl` would only fail to connect and say so.
- **Certificates.** `tls.c` takes the first of: `[network] ca_bundle` in the settings, `<card>/.local/cacert.pem` (only once `tls_set_card_root` is called, which Oasis never does), `/etc/ssl/cert.pem`, `/etc/ssl/certs/`. HiBy's and Shanling's own systems carry no list, so on the AP80 Pro Max and the M1 Plus every HTTPS connection fails today.
- **The time.** Sonix's `clock.c` runs `ntpdate 0.pool.ntp.org time.windows.com` each time Wi-Fi joins, at most every half hour, when the clock is automatic (Oasis's Date and time page says so on a Wi-Fi player: "sets it from the network whenever Wi-Fi is joined"), and writes the RTC. A player that has never joined, or whose `ntpdate` found no server, may be at 1970 or wherever its RTC drifted, and every certificate then looks expired or not yet valid.
- **The players without Wi-Fi** have `oasis_wifi` NULL, as does a guest session under SonixOS. On them nothing here exists: no row, no words, no thread. Their Software update is byte for byte what it is today, which the captures check.

The brief this was written from took the M1 Plus and the AP80 Pro Max for players with no Wi-Fi. They have it (CYW43438, RTL8733BS) and Oasis drives it there (Wi-Fi sync, Pick music); only the RS2 II and the F28 have none. **All four players with Wi-Fi get it** (question 1, the user's answer).

## The design

### Trust: the signature decides, HTTPS carries

A file fetched over Wi-Fi is judged by the very code that judges the other two: `update.c`'s `judged()`, its own lines, its Ed25519 signature by a key `update_keys.h` holds (the production key alone in a release, the development key beside it in a development build), its program, and not older than this version. Before that, the download is held to the feed's `size` and `sha256`, and the feed itself to its `.sig` (base64 of a raw Ed25519 signature over the feed's exact bytes) by the same keys, as the apps check it (the Mac's `docs/UPDATES.md`, "Firmware"). The two signed things can't be confused: a file starts `OASIS-UPDATE 1`, a feed `{`.

**HTTPS is required, with the certificate and the name verified, and never relied on for trust.** A connection that verifies never makes a file acceptable; a file that checks out would be acceptable from anywhere. HTTPS is still required, for three reasons the signature does not cover:

1. **An address may carry an access code** (`/a/<code>/firmware/…`) while the folder is closed: over plain HTTP anyone on the network reads it.
2. **Holding an update back.** Someone on the network can't forge a feed, but over plain HTTP they can replay an old signed one, so the player never hears of a fix. HTTPS stops that between the player and Cloudflare; the player also remembers the highest `build` it has seen for each address and takes no feed below it, as the apps do.
3. **The service sends HTTP to HTTPS** (`HTTPS_ONLY`), so plain HTTP would need a service change, and would show every player's checks to the network it is on.

There is no fall-back to plain HTTP. `http://` addresses are taken only by a development build, for a stand-in service on the PC (`npm run dev` answers plain HTTP).

**The certificate list comes with Oasis.** Mozilla's list as curl publishes it (`cacert.pem`, about 190 KB, the same list Sonix's packer puts in its images; the Mozilla data is under MPL 2.0, whose text goes in `licenses/`) is compiled into the program, written once to `/usr/data/oasis/cacert.pem` when it differs, and named by `[network] ca_bundle`. Every Wi-Fi player then trusts the same roots, whichever image it has, and an update brings a newer list. A list of only Cloudflare's present issuers would be a tenth of the size but would break the day Cloudflare changes its certificate authority, which it has done before. Question 4 below.

**The clock.** Before a check the player needs a time no earlier than its own program's (`OASIS_BUILT`, the build's commit time, added to `version.h` beside `OASIS_VERSION`). If its clock is earlier, it asks Sonix's clock for a network sync now (`clock_network_sync_now`) and waits for it, 15 seconds at most. If the clock is still wrong, it doesn't connect, and says why: "The player's date is wrong, so it can't check safely. Set it in Settings, Date and time."

### Where it reads: one feed, the plain address

- **The feed is `https://updates.hifioasis.com/firmware/stable.json`.** Firmware has one line of releases, "only prod" (the user, 2026-12-05; D335 in the session making the first releases), and each release goes on both feeds from the same signed files. The stable one is what the public testers' apps read and what Part E step 7 opens, so the player reads that. Its files are named relative to the feed (`Oasis-Core-Firmware-<version>-<program>.bin` beside it), so an address with a code carries it to the download.
- **No code is in the firmware, in a repository or on a player, and nothing goes round one** (question 3, the user's answer: "wait for the software update mirror to be up"). Every build reads the plain address. Until the `firmware` folder answers there (the mirror's first release and Part E step 7), it answers 404, and the player says only "No update online" after a check, with a log line naming the 404. Nothing on the screen speaks of codes.
- **Trials before then are against a stand-in.** A development build reads another address from `/usr/data/oasis/update-address.txt` instead: the player's own storage, never the card, never in Git, put there over ADB by `session.py update-address <address>`, for the update service' `npm run dev` on the PC (open, no code) or a scratch folder served by `python3 -m http.server`. A release build ignores the file. Should an address ever hold a code, it is never written to the log or the screen with it: `/a/<code>/` and a `user:password@` are masked, in every form Windows' PR 169 found.
- **After the folder opens,** nothing changes on the player: the plain address starts answering. The service needs nothing beyond Part E step 7's `OPEN_FILES` (`firmware/stable.json` and `firmware/Oasis-Core-Firmware-`, which D335 already adds). It answers ranges (206) and `HEAD` today. **No change to `the update service` is proposed, and nothing is deployed.**

### The list's install images

Since D459 a release in the list may name, beside its update files, the install image of each player, for an app to put on a card (the design is `docs/superpowers/specs/2026-12-22-player-software-card-design.md`). `tools/firmware_feed.py make --image KEY=PATH` adds them after the update files:

```json
{"arch": "r1", "kind": "image", "name": "Oasis-Core-Firmware-0.9.0-beta.21-r1-install.upt",
 "size": 45262848, "sha256": "<64 hex>"}
```

`arch` is the player's key (`rs2ii`, `r1`, `r3proii`, `ap80max`, `m1plus`), not a program, and the name is `Oasis-Core-Firmware-<version>-<key>-install.upt`, `.bin` for the M1 Plus, with `Beta-` before the version in the beta list. The image itself is not in the private release with the list and is not stored by the service: it is the public release's own file (`rs2ii.upt`, `r1.upt`, `r3proii.upt`, `ap80max.upt`, `update.bin` of `hifi-dawson/oasis-core-firmware`, tag `v<version>`), and the service answers the name in the list with a redirect to it. **The list's signature over the size and SHA-256 is the only check an image gets**, since it has none of its own as an update file has.

**The players do nothing with images.** A player takes only a `firmware` file for its own program, so it reads a list that names them and passes them over. That holds for the M1 Plus, whose image has `arch` `m1plus`, the same word as its program. The list still has to be 65,536 bytes at most (`FEED_LONGEST`), and the tool writes no longer one; ten releases with the longest note, two update files and five images each come to about 31,000 bytes, for notes in plain English letters.

The reader first appears at `v0.9.0-beta.3`, and `update_feed.c`, `update_feed.h` and `ws_json.c` have not changed since (`git diff`, 2026-12-23).
So `tools/update-feed-test.c`, which reads lists with images by those files (`imageNeverTheUpdate`, `tenFullReleases`), has checked every reader released.

No app does this yet. One that does is to download an image only when asked to, hold it to the list's size and SHA-256, and take it from the newest release that isn't withdrawn and names one for that player. No app is to install or flash it.

**The order:** the update service that passes images over and sends an app on is deployed before any list names one (the service before it refuses such a list), and a version's public release is published before its lists are.

### When it checks, and what it costs

- **On the listener's word.** Software update on a Wi-Fi player has **Check for updates** whenever no update is ready. It needs Wi-Fi joined; with Wi-Fi off or not joined the sheet says "Join Wi-Fi to check for updates online" and has no such row. **The player never switches Wi-Fi on, and never joins a network, by itself.**
- **By itself, quietly, only while Wi-Fi is already joined:** the first time Wi-Fi joins after 24 hours since the last check (by the clock, or since the start when the clock was wrong then), after `ntpdate` has had its say, and once a day after that while it stays joined. A check is two small reads, the feed and its `.sig`, a few KB.
- **The listener chooses how much it does by itself** (question 2, the user's answer: "default is to check and download itself, with configurable options"). Software update's sheet has a row **Over Wi-Fi**, its value the choice, which opens three:
  - **Check and download** (at first): it checks once a day and downloads what it finds, then tells once "An update is on the card: Settings, Software update".
  - **Check only:** it checks once a day; what it finds is told once, "An update is online: Settings, Software update", and downloads when the listener taps **Download** in the sheet.
  - **Only when I ask:** nothing by itself; Check for updates in the sheet does it all, the download included.
  
  It is a setting of Oasis's (`prefs.txt`, `update_online`), kept across updates, copied with the player's settings to its own folder on the card as the others are, and never read on a player with no Wi-Fi.
- **A download needs:** Wi-Fi joined, the card there and not lent (no cable sync, Take the card back not pending, no Wi-Fi sync under way), the battery at 20 % or more or the cable in, and free space on the card of the file's size and 16 MB more (the apps' `Spare`). Short of any of these it doesn't start, and the sheet says which.
- **It runs on a thread of its own, never the interface's,** in pieces of 256 KB, each a `GET` with `Range: bytes=<from>-<to>`, 20 seconds each at most. It stops at once when Wi-Fi drops or parks (the screen dark, D51), when the card is to be lent or a Wi-Fi sync starts (the session waits for it to let go of the card before lending it), or at Stop. It holds nothing awake: with the screen dark it stops and goes on next time.
- **A download cut off** goes on where it stopped: what came is in `.oasis/firmware/<program>.bin.part`, with `.oasis/firmware/<program>.part.txt` naming the release's `sha256`, `size` and version. If the feed's newest is another file by then, the part is deleted and the new one begun.
- **A file half-written is never under its own name.** When the part is whole, its size and SHA-256 are checked against the feed and it is judged as `update.c` judges a file (signature, program, not older). Only then is it renamed to `<program>.bin`, after an `fsync`. A part that fails is deleted and the failure logged; three failures of one release in a day and it waits for the next day.

### Where the file is kept

**In Oasis's own folder on the card: `.oasis/firmware/<program>.bin`** (D21). `.oasis-sync` is the computer's: the player never writes or deletes there (D330), and a downloaded file there would be one the next sync deletes as its own. The card, not the player's storage, because an install already needs the program's size free beside the program in `/usr/data/oasis`, and a second copy there would double that; and one name for each program serves a card moved between an R1 and an M1 Plus, as the delivered file does.

The player tidies its own folder, and only that:

- Its downloaded file goes once this version is not older than it (it was installed, or something newer was), once the feed says its release is withdrawn, and once a sync's file or the one at the card's top is the same file by SHA-256 (the computer's copy is then the one offered).
- A part with no `.part.txt`, or older than 30 days, goes at the next check.

### Software update with three files

`update.c`'s `choose()` takes a third place, `DOWNLOADED`, beside the top's `oasis-update.bin` and the delivered `.oasis-sync/firmware/<program>.bin`, with its own judged-signature note (`update-checked-downloaded`):

- Of the files that are good, the newest version; level, the top's, then the delivered one, then the downloaded one.
- A downloaded file that can't be offered is said nowhere but in the log (the listener didn't put it there), and is deleted, as it is the player's own.
- `OasisUpdateState` says which place it is (`where`: top, delivered or downloaded) where it says `delivered` today; the install takes the file the last look offered, by its sum, as it does now.
- "An update is on the card: Settings, Software update" is told once for a downloaded file too: the downloaded file is on the card, so the words are true as they are.

**The rule stands: a player installs nothing by itself.** It may check, fetch and offer. Install update, the one-minute trial, the fall-back after failed starts and Go back are as they are.

### What the apps need to know

Nothing, for this to work. A player that downloaded a release and has not installed it still says its old version, so the next sync with Bring the player's updates on writes the same file to `.oasis-sync/firmware/`: one copy of about 6 MB, once. The player then sees two files with one SHA-256 and deletes its own. Telling the apps what was fetched (a key such as `"fetched"` in `device.json`) would save that copy, at the price of a change to the sync spec and both apps; it is not proposed now.

### The words and the pages

All in Software update's sheet and its row in Settings, System, in plain words, in each of the twelve languages (machine-written, as D119 and D259 have them, unread by a native speaker), captured at 480x800, 480x720, 360x640 and 320x480. New words, English:

| Where | When | Words |
|---|---|---|
| Sheet, the note's second line | nothing ready, Wi-Fi joined | "It checks for updates online once a day while Wi-Fi is joined. Last checked: today, 6:37 PM." (or "Not checked yet."); with Only when I ask, "Last checked: …" alone |
| Sheet, a row | always, on a Wi-Fi player | **Over Wi-Fi**, its value **Check and download**, **Check only** or **Only when I ask**; it opens the three as a sheet of choices, the one chosen ticked |
| Sheet, the note | Check only, one found | "Oasis Core 0.9 beta 2 is online (5.9 MB). You have beta 1." and a row **Download** |
| Notice, once | Check only, one found | "An update is online: Settings, Software update" |
| Sheet, the note's second line | nothing ready, Wi-Fi not joined | "Join Wi-Fi to check for updates online." |
| Sheet, a row | nothing ready, Wi-Fi joined, not checking | **Check for updates** |
| Sheet, the row while it works | checking | **Checking…** (not pressable) |
| Sheet, the row while it works | downloading | **Downloading: 2.1 of 5.9 MB** (pressing it stops it: **Stop download** on the sheet beneath) |
| Sheet, the note | after a check, nothing newer | "No update online. Last checked: today, 6:37 PM." |
| Sheet, the note | the service couldn't be reached | "Couldn't reach the update service. Try again later." |
| Sheet, the note | clock wrong | "The player's date is wrong, so it can't check safely. Set it in Settings, Date and time." |
| Sheet, the note | no room | "There isn't room on the card for the update (5.9 MB). Make some room, then check again." |
| Sheet, the note | battery | "Charge the player to download the update." |
| Sheet, the note | cut off | "The download stopped. It goes on next time Wi-Fi is joined." |
| Sheet, the note | ready, downloaded | today's ready words, with "downloaded" for "on the card": "Oasis Core 0.9 beta 2 was downloaded. You have beta 1. The player restarts to install it. If it won't start, Oasis goes back to this one by itself." |
| Sheet, under the ready words | ready, downloaded, the feed has notes | the release's notes, their first 400 characters, as the feed gives them (English) |
| Settings row value | checking / downloading | "Checking…" / "Downloading 36 %" |
| Notice, once | the file whole and good | "An update is on the card: Settings, Software update" (as now) |

The sheet keeps its order: the note, Install update when one is ready, Check for updates, Download or Stop download, Over Wi-Fi, Firmware update, Go back, Not now or Close. On the M1 Plus's 320x480 the note's lines are counted with the rows by the sheet's height as it is today (`note_overrun`).

## Global Constraints

- A file is trusted by its own signature, a feed by its `.sig`, by the keys in `update_keys.h` only. HTTPS verifies the service and is never a reason to take a file.
- The firmware's private key is never read, copied or used by a session. Signing with it is the user's, at their word at that moment.
- No access code in the firmware, in a repository or in a log. Tests use made-up codes; `production/update-access-codes.txt` is never read.
- A player installs nothing by itself, never switches Wi-Fi on, never joins a network by itself.
- The player writes only under `.oasis` on the card and `/usr/data/oasis` (D21, D72); never in `.oasis-sync`.
- No Wi-Fi, no change: the RS2 II, the F28 and a guest session look and behave exactly as before.
- Sonix is not changed: Oasis uses `http.c`, `tls.c`, `clock.c`, `json.c`, `sha256.c` and `base64.c` as they are at the pin.
- Checks use stand-ins, development keys and scratch folders, never `updates.hifioasis.com` (except the open `robots.txt` to try HTTPS on a player, at the user's word) and never a real card. Real players at the user's word.

## Review Focus

Each has its test in the task named.

- A feed replayed: an older signed feed after a newer one is taken as nothing new (Task 1, `rollback`).
- A cut download: never a file under its own name until whole and judged; resumed where it stopped; a part for another release thrown away (Task 2, `cut`, `resume`, `otherRelease`).
- A card lent mid-download: the thread lets go before the card goes, and nothing half-written is left under the real name (Task 4, `lendWaits`).
- A development build level with the release: not offered again (Task 1, `levelDevelopment`).
- The three files: a downloaded file never hides a better one, and a bad one is never spoken of (Task 3).
- No Wi-Fi: the RS2 II's captures unchanged byte for byte (Task 6).

## Tasks

Branch `feature/update-over-internet`. **Tasks 1 to 6 were built on 2026-12-05**, test first, each failing before it passed; the HiBy players' program builds and passes `check-abi` with them (6.3 MB). Seven things came out other than as written above:

1. **A download that would not install or start is kept, never offered,** rather than deleted (`update.c`'s `choose()`): `update-refused` holds the program's sum, which the feed doesn't give, so the file itself is the mark that stops the same release being downloaded again every day. Another release replaces it.
2. **The two network calls are a file of their own,** `update_online_http.c`, so that the PC's test drives Sonix's real `net/http.c` with them (`update-online-http-test.sh`, against `tools/range-server.py`, which honours ranges and can cut a connection part-way; Python's own `http.server` answers no ranges). The player's host is `update_online_sonix.c`. Task 5's step 1 is that test, not `python3 -m http.server`.
3. **A check by itself waits 30 seconds after Wi-Fi joins** (`ONLINE_SETTLE`, so `ntpdate` has had its say), an hour after one that couldn't finish (`ONLINE_RETRY`), and a day after three files in one day that came whole but weren't taken.
4. **Check for updates with Wi-Fi not joined** says "Join Wi-Fi first" and starts nothing; with Check only, Check for updates finds and Download fetches, as the setting says.
5. **The Over Wi-Fi row at 360 wide says "Over Wi-Fi" alone** where its choice would be cut short (the AP80 Pro Max's pass found "Over Wi-Fi: Check and downl…"); the choice is ticked on the next sheet. At 320 the row takes two lines, as rows there do.
6. **`OASIS_BUILT` is the commit's time**, in a header of its own (`oasis_built.h`) so that only `update_online_sonix.c` is built again when it moves, or the build's own time where git can't read the tree (a worktree from WSL).
7. **The words**, thirty of them, are in all twelve languages (machine-written, D119, D259). The captures are in the test's own theme only, not also Night; `session.py check` on a player with this build has not been run.


### Task 1: The feed read and checked on the player

**Files:** Create `native/rs2ii/src/update_feed.c`, `update_feed.h`. Test: `native/rs2ii/tools/update-feed-test.c`, run by `tools/asan-check.sh`.

**Interfaces:**

```c
typedef struct { char version[68], name[200], sha256[65], notes[401]; unsigned long size; unsigned long long build; } OasisOnlineRelease;
enum { FEED_NEWER, FEED_NOTHING, FEED_UNSIGNED, FEED_UNREADABLE, FEED_OTHER_APP, FEED_ROLLED_BACK };
/* The feed's bytes and its .sig's, checked by the keys update_keys.h trusts; the newest release that isn't withdrawn,
 * has a file for this program, and is newer than this version. `seen` is the highest build taken before, updated. */
int update_feed_judge(const char *feed, size_t n, const char *sig, unsigned long long *seen, OasisOnlineRelease *out);
```

- [x] **Step 1: Failing tests**, feeds made by `firmware_feed.py make --trial` with the development key: `newer`; `nothing` (same version); `levelDevelopment` (`0.9.0-beta.2+development` running, `0.9.0-beta.2` in the feed); `older`; `withdrawn` (the newest withdrawn, the one below it older than this: nothing); `otherProgram` (an `m1plus` file only); `unsigned` (no `.sig`), `changed` (a byte), `otherKey`; `otherApp`; `rollback` (`seen` above the feed's newest build); `notJson`; `huge` (over 64 KB: refused before parsing); `badName` (`../x.bin`, `a/b.bin`: refused).
- [x] **Step 2:** `tools/asan-check.sh` fails at them. **Step 3: Implement**, with Sonix's `json.c`, `base64.c` and Monocypher. **Step 4:** it passes.
- [x] **Step 5: Commit** "The player reads and checks the firmware feed".

### Task 2: The download, by ranges, into Oasis's folder

**Files:** Create `native/rs2ii/src/update_fetch.c`, `update_fetch.h`. Test: `native/rs2ii/tools/update-fetch-test.c`.

**Interfaces:**

```c
typedef struct { /* the network, a stand-in in the tests: Sonix's http_request in the player */
    bool (*get)(void *ctx, const char *url, unsigned long from, unsigned long to, char **body, size_t *n, int *status);
    bool (*go_on)(void *ctx); /* false: stop now (Wi-Fi gone, the card wanted, Stop) */
    void *ctx;
} OasisFetchNet;
enum { FETCH_DONE, FETCH_STOPPED, FETCH_FAILED, FETCH_NO_ROOM, FETCH_BAD_FILE };
int update_fetch(const char *card, const char *feed_url, const OasisOnlineRelease *r, const OasisFetchNet *net,
                 void (*progress)(unsigned long got, unsigned long of));
```

- [x] **Step 1: Failing tests** against an in-process stand-in serving a file made by `update_file.py` with the development key: `whole`; `cut` (the stand-in stops half-way: only `.part` and `.part.txt`, nothing under the name); `resume` (the next call asks from where it stopped and finishes; the stand-in counts the bytes sent twice: none); `otherRelease` (a part of another SHA-256 is deleted and begun again); `wrongSha`, `wrongSize`, `badSignature`, `otherProgram`, `older` (each: no file, no part, `FETCH_BAD_FILE`); `noRoom` (one byte short of size + 16 MB); `stopped` (`go_on` false mid-way: the part kept); `status404`, `status500`, `ignoresRange` (a 200 with the whole file to a ranged ask: taken only from 0); `relative` (the file's address beside the feed's, the code carried); `masked` (a log line of an address with `/a/<code>/` and `user:pass@` shows neither).
- [x] **Step 2:** fails. **Step 3: Implement.** The SHA-256 with Sonix's `sha256.c`, as the part grows; the judging by `update.c`'s own `judged()` through a new `update_judge_file(path)`. **Step 4:** passes.
- [x] **Step 5: Commit** "The player downloads its update by ranges".

### Task 3: Software update offers the downloaded file

**Files:** Modify `native/rs2ii/src/update.c`, `update.h`, `update_state.h`, `ui.c` (where it reads `delivered`). Test: `native/rs2ii/tools/update-test.c`.

- [x] **Step 1: Failing tests**, as D330's were: `downloaded-only`; `downloaded-newer` than delivered and top; `delivered-newer`; `level-three` (the top's offered); `downloaded-bad-is-quiet-and-goes` (each of damaged, unsigned, another key, other program, older: `UPDATE_NONE`, the file deleted, the others untouched); `same-as-delivered` (one SHA-256: the delivered offered, the downloaded deleted); `installed-tidies` (after `update_proven` at that version the downloaded file goes); `told-once`; `note-each` (three notes, none read through twice); `install-takes-downloaded`.
- [x] **Step 2:** fails. **Step 3: Implement.** **Step 4:** passes, D330's cases unchanged.
- [x] **Step 5: Commit** "Software update takes the file the player downloaded".

### Task 4: When it runs

**Files:** Create `native/rs2ii/src/update_online.c`, `update_online.h` (the thread, its state for the interface, the daily rule, the clock). Modify `session.c` (Wi-Fi joined, the card lent, Wi-Fi sync, the notice), `version.h` and `Makefile.sonix` (`OASIS_BUILT`). Test: `native/rs2ii/tools/update-online-test.c`.

**Interfaces:**

```c
enum { ONLINE_IDLE, ONLINE_CHECKING, ONLINE_DOWNLOADING, ONLINE_READY, ONLINE_NOTHING, ONLINE_NO_NETWORK, ONLINE_FAILED,
       ONLINE_CLOCK, ONLINE_NO_ROOM, ONLINE_BATTERY, ONLINE_STOPPED };
typedef struct { int state; unsigned long got, of; long long last_checked; char version[68], notes[401]; } OasisOnline;
void update_online_get(OasisOnline *out);        /* the interface's snapshot, never blocking */
enum { ONLINE_AUTO_DOWNLOAD, ONLINE_AUTO_CHECK, ONLINE_AUTO_NONE }; /* the Over Wi-Fi setting, the first at first */
void update_online_set_auto(int how);
bool update_online_check(bool by_hand);          /* false: one is running, or nothing can run now */
bool update_online_download(void);               /* what Check only found */
void update_online_stop(void);
void update_online_release_card(void);           /* returns once the thread has let go of the card */
void update_online_wifi_joined(void);            /* the daily rule */
```

- [x] **Step 1: Failing tests** with the stand-in network and a clock of the test's: `daily` (joined twice in an hour: one check; after 24 hours: another); `checkAndDownload` (the default: found, downloaded, told "on the card" once); `checkOnly` (found, nothing downloaded, told "online" once; `update_online_download` then fetches it); `onlyWhenAsked` (joined for days: no check; by hand: check and download); `byHandAnyTime`; `clockWrong` (before `OASIS_BUILT`: a sync asked for, then `ONLINE_CLOCK`, no connection); `battery` (19 % on battery: `ONLINE_BATTERY`; 19 % on the cable: goes on); `lendWaits` (`update_online_release_card` during a download returns only once the thread is out, the part intact); `wifiSyncWaits`; `wifiDrops` (`ONLINE_STOPPED`, the part kept); `noWifiNoThread` (with `oasis_wifi` NULL nothing starts, ever); `notice` (whole and good: `update_relook` and the notice once).
- [x] **Step 2:** fails. **Step 3: Implement.** **Step 4:** passes.
- [x] **Step 5: Commit** "The player checks for its update when Wi-Fi is joined".

### Task 5: HTTPS on the player

**Files:** Create `native/rs2ii/src/cacert.inc` (generated), `native/rs2ii/vendor/cacert/cacert.pem` (curl's, its date in its first lines), `licenses/MPL-2.0.txt`. Modify `update_online.c` (the network ops: `http_request` with a `Range` header, `allow_empty_body`, any 2xx), `session.c` (the list written and named once at the start, `[network] ca_bundle`), `docs/BUILD-AND-TEST.md`. Test: `tools/update-online-http-test.sh`.

- [x] **Step 1: Failing test:** the PC build fetches a feed and a file by ranges from a stand-in (`python3 -m http.server` on 127.0.0.1, plain HTTP, which only a development build takes) through Sonix's own `http.c`.
- [x] **Step 2:** fails. **Step 3: Implement**; a release build refuses an `http://` address (test: `releaseRefusesHttp`). **Step 4:** passes, and `session.py check` on a player still passes.
- [x] **Step 5: Commit** "The player fetches over HTTPS, with a certificate list of its own".

### Task 6: The pages and the words

**Files:** Modify `native/rs2ii/src/ui.c` (the sheet, the row's value, the Over Wi-Fi choices, the offscreen tests), `prefs.c` (`update_online`), `words_tables.inc` (twelve languages, through `tools/words-gen.py`). Test: the offscreen test's update pages, captures in the four sizes.

- [x] **Step 1: Failing tests:** each row of the words' table, by `find_text`, with the stand-in's `OasisOnline`; on a player with no Wi-Fi none of them, and the sheet as before.
- [x] **Step 2:** fails. **Step 3: Implement.** **Step 4:** `asan-check.sh` passes; the RS2 II's update captures are byte for byte what `main`'s are; the new ones are looked at in each size, nothing clipped, Day and Night.
- [x] **Step 5: Commit** "Software update checks online on a Wi-Fi player".

### Task 7: Trying it, and the record

**Files:** Modify `native/rs2ii/session.py` (`update-address`, `update-address --clear`), `docs/DECISIONS.md` (the decisions below), `docs/PLAYERS.md`, `docs/FIRMWARE-UPDATES-PLAN.md` ("Left out"), `docs/TEST-HISTORY.md`.

- [x] **Step 1: On the PC, end to end:** the firmware's development key, `firmware_feed.py make --trial`, the update service' `npm run dev` (open, no code), the PC build of Oasis reading `http://127.0.0.1:8790/firmware/stable.json`, the file downloaded, cut, resumed, judged and offered; and once more with `ACCESS=codes` and a made-up code, to see the code masked in every log line. *Done as `update-online-http-test.sh` (Sonix's own `net/http.c` against `tools/range-server.py`) and `update-fetch-test`'s masking cases, not against `npm run dev`.*
- [x] **Step 2: On one player, at the user's word:** the R1 or R3 Pro II on this build (`session.py check`, then `boot on`), its address set to the PC's stand-in, a higher `+development` file downloaded over Wi-Fi and installed from the sheet; then a cut (Wi-Fi off mid-way) and the resume; then the three bad files refused. HTTPS itself tried by fetching `https://updates.hifioasis.com/robots.txt`, which is open. What puts the player back: its build before (`session.py boot` to the one kept as `oasis-ui.previous`, or Go back), recorded with its SHA-256 in `docs/TEST-HISTORY.md`. *Done on the R1 on 2026-12-05 (`docs/TEST-HISTORY.md`, "The player's own update over Wi-Fi, on the R1"): downloaded by itself over Wi-Fi from a stand-in on the PC (`tools/range-server.mjs` under Windows' Node), cut and resumed from the very byte, installed by the user from the sheet and kept; then `updates.hifioasis.com` over real HTTPS, answering 404; then the R1 put back on `b56b1160`. The three bad files were not tried there: the PC's tests have them.*
- [x] **Step 3: Commit** the record. The pull request waits for the user.

## The decisions to record

As D336 to D339 (D335 is the first releases' "one line of releases"): the route and where the file is kept; trust (the signature decides, HTTPS required, no fall-back, the list carried); the access before and after the folder opens; when it checks and the download's limits.

## Questions for the user

Put to the user once, together, on 2026-12-05. **Answered the same day:** 1, all four with Wi-Fi; 2, "default is to check and download itself, with configurable options" (the Over Wi-Fi setting above); 3, "wait for the software update mirror to be up" (no code on a player, no way round it; stand-ins until then); 4, Mozilla's whole list built in. The questions as they were put:

1. **Which players.** The R1 and the R3 Pro II, as asked; or **all four with Wi-Fi**, the AP80 Pro Max and the M1 Plus too (recommended: the same code decides by `oasis_wifi`, and the certificate list Oasis carries is what those two lack). Either way it is tried first on the R1 or the R3 Pro II.
2. **Ask before downloading?** (a) **Check and download by itself while Wi-Fi is joined, then tell once** "An update is on the card", installing only on a tap (recommended: the file is about 6 MB, and it is the same promise a sync makes); (b) check by itself, but download only when the listener taps Download; (c) nothing by itself: only Check for updates.
3. **Before the folder opens.** (a) **Releases read only the plain address, and say "No update online" until it opens; the owner tries it with an address put on the player over ADB** (recommended: no code leaves the computer it is on); (b) the apps pass their Updates from address, code and all, to the card at a sync, so testers' players check before the opening (a change to the sync spec and both apps, and a code on every tester's card).
4. **The certificate list.** (a) **Mozilla's whole list compiled in (about 190 KB), the same on every player** (recommended); (b) only the few roots Cloudflare uses today, smaller but broken by a change of issuer; (c) use the image's list and leave out the players without one.
