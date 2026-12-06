# The one flash: Oasis starts by itself

**Status: approved by the user on November 2, 2026, and stage 0 is done (D83). Stage 1 is done (D85): the image is built and compared, and is on the PC, and the recovery button has been rehearsed with the image already on the player. Stage 2 is done: the new image is flashed, with nothing asking for Oasis yet, so it starts SonixOS as before. Each stage that flashes still waits for the user's word at that moment.**

**Since: stages 3 and 4 were done on 2026-11-03, and Oasis started at every power-on. Images 8 and 9 followed ([OASIS-IN-IMAGE-PLAN.md](OASIS-IN-IMAGE-PLAN.md)): since 2026-11-05 there is no SonixOS on the player, and its ways back are the ones in that plan. This page is the record of the first flash.**

This is step 6 of "Starting by itself" in [ROADMAP.md](ROADMAP.md). SonixOS stays in the image. Taking it out is step 8, a separate decision for much later (done 2026-11-05, image 9).

## The idea

The flash changes almost nothing, and on its own it changes nothing you can see. The new image still starts SonixOS, unless a small file on the player's own storage says otherwise:

| What is in `/usr/data/oasis` | What the next power-on starts |
|---|---|
| Neither file (right after the flash) | SonixOS, as today |
| `boot-once` | Oasis, one time; the file is deleted *before* Oasis starts, so the next power-on is SonixOS again |
| `boot` | Oasis, every time |

So the risky moment is split in two: flashing proves the image is good while the player behaves as it does now, and Oasis's first real cold starts are one-offs that undo themselves. Those files can be added or removed over ADB with no further flash.

## What changes in the image

Exactly two files, against the image now on the player (`rs2ii-1037-open-oasis.upt`, build 011120261037, md5 `f514652c…`):

1. **`usr/bin/sonix_player.sh`** gains the choice, sketched below.
2. **`usr/bin/oasis_boot_key`**, new: a tiny static program, built like `sonix_launch`, that says whether the lowest side button is held. It uses no library that a bad update could break, and reads the pin itself, PC28, through `/dev/gpio` as `jackpins.c` does. On the player it read a real hold (D85).

The kernel, the bootloader, the recovery slot and SonixOS itself are untouched. The image is built from the commit that made the current one (016910c plus the Open Oasis patch), **not** from the tip of the `rs2ii` branch, so SonixOS stays the same program. This needs a change to the Sonix repo (`sonix-packer/assets/RS2II`), which needs your agreement.

```sh
H=/usr/data/oasis
if [ -x $H/oasis-ui ] && [ -f $H/alone.sh ]; then
    if [ -f $H/boot-skip ]; then rm -f $H/boot-skip      # asked for SonixOS, once
    elif /usr/bin/oasis_boot_key; then :                 # the lowest side button held at power-on
    else
        want=
        [ -f $H/boot-once ] && { rm -f $H/boot-once; sync; want=1; }
        [ -f $H/boot ] && want=1
        tries=$(cat $H/boot-tries 2>/dev/null)
        if [ "$want" ] && [ "${tries:-0}" -lt 3 ]; then
            $H/oasis-ui --charge-screen >> /tmp/oasis.log 2>&1   # as sonix_player does first
            echo $(( ${tries:-0} + 1 )) > $H/boot-tries; sync
            exec /usr/bin/sonix_launch $H/alone.sh
        fi
    fi
fi
# ...and on to SonixOS, exactly as today
```

## The ways back

From the most ordinary to the last resort. Oasis has to be working only for the first.

| # | Way back | How | Needs | Status |
|---|---|---|---|---|
| 1 | Power menu | **Restart in SonixOS** | Oasis running | Done, tried at stage 3 |
| 2 | Lowest side button held at power-on | Hold it, and hold the knob until the logo shows; keep holding it until SonixOS appears, about 10 s. From the charging screen, the same (D93) | The new image | Done, tried both ways at stage 3. **Since 2026-11-05: hold the knob first and this button only once the logo shows. Held as the chip started, it put the RS2 II in its USB boot mode with a blank screen** |
| 3 | By itself | Three starts in a row that never stay up 60 s lead to SonixOS, so a bad build cannot become a boot loop | The new image | Done, tried at stage 3 |
| 4 | ADB | `rm /usr/data/oasis/boot`. ADB starts before the player (`S91adb_always`, which stays) | A computer | Used all along |
| 5 | Reflash from ADB | `bootmode.sh Recovery`, with `rs2ii.upt` on the card | A computer | Done five times on this unit |
| 6 | Recovery button | Hold the **Next** key at power-on. Works with no working system at all | A good `rs2ii.upt` on the card | Rehearsed on November 2, 2026 (1b) |

**About 6, found while planning.** The bootloader itself reads the analog key line at power-on, and a reading of 1600–1800 mV boots the recovery slot, whatever the system partitions hold (`adc key:%d`, at 0x80003924 in the SPL). `keyboard_adc.sh` puts key 163, KEY_NEXTSONG, at 1600 mV. That is the button under the knob, confirmed on the player: pressed under Oasis, which swaps it (D71), it went back a track. Recovery then looks for `rs2ii.upt` or `update.upt` on the card, checks it against its checksums, writes the kernel and system partitions, and boots back. I found nothing in it that touches `/usr/data`, unless a factory-reset marker is present.

Two things follow:

- **The lowest side button is the one for way 2.** Play and Next are on the line the bootloader reads, whereas the lowest button, Power and Fn are on pins of their own, and Fn is a slider that stays where it is left, so it would quietly choose what the player boots.
- **`rs2ii.upt` on the card must always be a good image.** Holding that button at power-on reflashes from it. Today it is the running image. Keep it that way, and never leave a test build under that name.

Also on the PC: full partition backups from before any flash (`<path> RS2 II\backup-2026-10-27`), and the current image (`sonix-build-2026-11-01`).

## What could go wrong, and what then

| What happens | What you would see | What then |
|---|---|---|
| The new script has a mistake (this happened once: CRLF line endings) | Boot logo, then black, no player | ADB is already up: reflash, way 5. The check at stage 1 looks for exactly this |
| Oasis crashes at a cold start | Reboots | Way 3 gets to SonixOS by the third try |
| Oasis crashes in use, after 60 s | Reboots into Oasis; the log says where (D80) | Way 1 or 2 if it keeps happening |
| Oasis freezes | Screen stuck; no reboot, as nothing watches for this | Hold power: the hardware powers it off, within 15 s (tried November 2, 2026) |
| Power lost during the flash | Recovery should run again at the next power-on, as it appears to set its flag before writing | Cable in and over 50 % at flash time; way 6 if not. Inferred from recovery's strings, not tried |
| The settings partition will not mount (happened once, November 4, 2026; TEST-HISTORY) | Boot logo, then SonixOS. Oasis, its settings and SonixOS's settings are gone, as `mount_ubifs.sh` erases the partition; the card is untouched | `session.py boot on` reinstalls, no flash, and the settings come back from the card at its first start (D108). With SonixOS out there is nothing to fall to: see step 8 below |
| The system partition itself is broken | No boot, no ADB | Way 6 is the only way. This is why rehearsing it matters |
| The player's bootloader or recovery slot is damaged | Nothing starts | Not touched by this flash. No software way back is known |

## The stages

Each stage needs the one before it to pass. **The only stages that flash are 1b and 2, and each waits for your word at that moment**, even once this plan is approved.

### Stage 0: get Oasis ready. No flash. Done, on build `bc322576` (D83).

Built, each tried on the player the usual way:

1. **Charge screen.** `oasis-ui --charge-screen` runs Sonix's `chargescreen_run_if_wanted()` and marks the start. It runs before the count of tries, so unplugging at the charge screen a few times is not mistaken for crashes. Without it, a player switched off on a cable has nothing to restart into.
2. **The log's limit.** `/tmp/oasis.log` grows in memory for as long as Oasis runs. It restarts when it passes 1 MB; a crash report is always at its end.
3. **The count of tries.** Oasis clears `boot-tries` after 60 s of being up.
4. **Restart in SonixOS** in the power menu, which writes `boot-skip`.
5. **`session.py boot on|off|once|status`**, and `check` working when Oasis is what booted.

The tries that were still open, and that matter more without SonixOS as the fallback:

6. **Done:** the cable pulled while the card is shared, with nothing being copied: Oasis took the card back and came up with the library.
7. **Done:** the next track follows on from a folder in Files.
8. **Done:** holding power for 15 s while Oasis runs powers the player off in hardware.
9. **Done:** the button under the knob is key 163, the recovery key.

### Stage 1: build and compare. No flash, until 1b. Done (D85).

**1a.** Build image 6 with the packer, from an LF checkout in Ubuntu. Unpack it and compare it with image 5: **only** `sonix_player.sh`, `oasis_boot_key`, the build stamp and the rootfs md5 in `ota_update.in` may differ. Look for `\r` in the scripts. Run the new script on the PC against every case above, with stand-ins for the files and the key.

**1b. Done: rehearse way 6.** With the current image as `rs2ii.upt`, cable in and over 50 %, hold the recovery button at power-on. This reflashes what is already there, so nothing should change. It is the one way back that works when everything else is broken, and today it is only theory. Better to learn now whether it works. If recovery stops before writing anything, a power-on without the button should boot as normal, as the flag in `ota` still says so. If it stops partway, it should go back to recovery at the next power-on and try again. Both come from reading the code, not from trying it, and the second rests on recovery's strings rather than on seeing it run. **This is a flash, and needs your word.**

### Stage 2: flash, dormant. Done.

Cable in, over 50 %, screen visible. Copy image 6 to the card under a test name, check its md5 on the player, and only then rename it to `rs2ii.upt`, keeping image 5 as `rs2ii-1037-open-oasis.upt`. Run `bootmode.sh Recovery` in the foreground, check that `head -c 11 /dev/mtd5` reads `ota:kernel2`, then reboot.

It should come back on SonixOS within a few minutes (past flashes took from under a minute to about two), with your settings intact and `/usr/data/oasis` still there. **Pass:** SonixOS plays music as it did, ADB is up, and the Oasis files have not started anything.

Then, in SonixOS: `session.py check`, and Oasis alone as usual.

**Image 7, the same day (D87):** the first cold start showed the logo still saying HiFi Oasis, so image 6 was packed again with the fourteen pictures redrawn, and flashed the same way. It is now `rs2ii.upt` on the card, with image 6 kept as `rs2ii-oasis-boot.upt`. Its rootfs reads `7342f99e…` over its first 43548672 bytes; the kernel, bootloader and recovery slot are as image 6 left them.

### Stage 3: one cold start at a time.

`session.py boot once`, then power off and on. Oasis starts from a real cold boot for the first time, and the next power-on is SonixOS whatever happens. A session has never seen this state, as SonixOS has always run first. Repeat until all of these pass, one step at a time, read from the log:

- [x] The picture and touch, with no flicker from the boot logo
- [x] Sound on 3.5 mm and on 4.4 mm, the volume right, **Darwin audibly working** (the FPGA has only ever been set up by SonixOS first)
- [x] The card mounts, including if it is slow to appear; the library is there. (Both of the user's cards appear at once; one coming after the start was tried with no card in)
- [x] The saved track resumes; brightness, the screen timeout and standby work
- [x] The clock is right; the charge limit and the status light work
- [x] USB: share the card, the DAC, unplugging
- [x] Power off with and without a cable; the charge screen; holding the knob to start
- [x] No card in at all, then one put in
- [x] Another card, with its own library, and the first one back

**Done on November 3, 2026, on `a09587ae`.** Every line here and every way back below has been tried. **Next:** stage 4, at the user's word.

And the ways back, with a real test of each:

- [x] Way 1, the power menu
- [x] Way 2, the lowest side button held at power-on, and from the charging screen (D93)
- [x] Way 3, with a test build that exits at once: three starts, then SonixOS, and `boot-tries` reads 3

### Stage 4: Oasis at every power-on.

`session.py boot on`. Daily use from here. A reboot now means Oasis. `session.py boot off` undoes it with no flash.

Set on November 3, 2026, at the user's word, on `a09587ae`.

### Afterwards, not part of this plan

Step 7 (updating Oasis from the card) is D107. Step 8 (SonixOS out of the image) is what the user wants after this, in their words on November 3, 2026: "ideally, there should be no sonixos after". It is a flash, so it still waits for their word at that moment. Done: image 9, flashed 2026-11-05 at their word. In its way, then:

- **Oasis off the settings partition.** `mount_ubifs.sh` erases `/usr/data` when it will not mount, and that happened once. With SonixOS out the same thing leaves no interface until the recovery button. So Oasis goes in the system partition, an update in `/usr/data` used when it is there and whole. That copy is also an answer for way 3. It fits beside SonixOS, as the fonts are already in the image, so it need not wait for SonixOS to go: the plan is [OASIS-IN-IMAGE-PLAN.md](OASIS-IN-IMAGE-PLAN.md).
- **Settings kept on the card as well:** done (D108).
- **A firmware update from a file, in Oasis:** built (D109), and Install tried at the user's word, image 7 over itself, about 40 s, and then a different image, image 8, on November 4, 2026, back at +44 s.
- **A full or read-only card:** done (D106). It opens and says so.
- **Where ways 1 to 3 lead.** All three end in SonixOS. Way 1's row hides itself with SonixOS gone, way 2 reads as nothing, and way 3 needs somewhere else to go. The Oasis before an update is that for updates (D107), not for a first install.
- **`session.py`,** whose check and stop expect SonixOS on the player, and pin its checksum.
- **Daily use** of stage 4 first, as anything found in it is easier to get out of while SonixOS is there.

## Decisions for you

Settled: the plan was approved on 2026-11-02 and carried out, as the status above says.

1. **Approve this plan,** which starts stage 0. It changes nothing on the player that a reboot does not undo, except Oasis's own files.
2. **The change to the Sonix repo** that stage 1 needs: the script and the small key program, on a new branch from the flashed commit.
3. **Rehearse the recovery button at 1b?** Recommended.
4. **Leave SonixOS exactly as it is in this image?** Recommended. Its next and previous buttons stay as they are (D71), and so do its DAC fault and an hour's difference on its clock. As a way back it does not need them fixed, and every extra change is something more to compare.

## Open questions

- **A freeze.** Answered: holding power for 15 s powers the player off in hardware, whatever Oasis is doing. The black screen during a scan (D63) is still open, but it can be got out of. A watchdog is not needed before stage 4.
- **A real cell run down.** The empty-battery shutdown has only been tried with a simulated reading (D76). It is not a reason to hold the flash back, since SonixOS's own shutdown code is what it follows, but it should be watched for at stage 4.
- **What recovery does with no file on the card.** Not read. Way 6 assumes the file is there, and stage 2 keeps it there.
