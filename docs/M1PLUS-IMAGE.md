# Oasis Core in the M1 Plus's image

Written 2026-12-03 (D331). **Flashed on 2026-12-03, at the user's word and by the user's hand, and started from** ([below](#the-flash)). Any flash after it waits for the user's word at that moment too ([Project decisions](PROJECT-DECISIONS.md)).

Before it the M1 Plus ran Oasis from its card alone: the L3 launcher image (D216) is Shanling's system with one script changed, and a card without the `oasis` folder starts Shanling's player. This image holds Oasis as well.

## What it is

Shanling's V2.1, its kernel as it is, with `S90play` and Sonix's `system-info.json` as L3 has them, the launcher below in L3's place, and `/usr/oasis`: the program, its two fonts, Sonix's words, `adbd` and the run script. `native/rs2ii/image-m1plus/make-image.sh` makes it and `compare.py` compares it with another package file by file.

| | Bytes |
| --- | --- |
| System partition (mtd2, `04b00000`, read on the unit) | 78,643,200 (600 blocks) |
| L3's system, flashed November 12 | 55,730,176 |
| This one, with `233c1c00` | 71,487,488 (546 blocks, 54 left) |

The packer's limit, Shanling's own 55,738,368, was written before the partition's size was known. `make-image.sh` keeps 32 blocks for ones gone bad; the unit had none on 2026-12-03 (`/sys/class/mtd/mtd2/bad_blocks`). Against L3: no file gone, 20 new, the launcher changed, and five modes back to Shanling's own (L3's packer had set every script in `/usr/bin` to 755).

## What each power-on starts

`image-m1plus/oasis_launch.sh`, from L3's:

1. Play/Pause held: Shanling's player, for that boot.
2. `oasis/oasis-core` on the card: that Oasis, as now. `boot-off` there: no Oasis at all.
3. Otherwise the image's Oasis: no card, a card with no `oasis` folder (nothing is written on it), or a folder with no Oasis in it.
4. Oasis ended, or none: Sonix where `oasis/sonix/enable` is, else Shanling's player.

With no card it waits three seconds for one to be seen, where L3 waited twenty.

**Updates.** The image cannot be written, so run from it the program's home is the player's own storage, `/mnt/data/oasis-program` (about 16 MB free): the image's program is copied there once, and Software update writes there with its trial and its fall back as on the card (D315). An image flashed with another program takes its place, and a spoiled copy is made again. Three copies are there for a moment during an update: 10.9 MB compressed as UBIFS does by default, so they should fit; not tried.

## What the recovery does, read from its code

From the unit's own backup of October 27 (`mtd0`, `mtd4`), disassembled on 2026-12-03. Reading, not trying.

- **There is no size check.** The recovery's `demo` waits up to ten seconds for the card, asks that `/mnt/mmc/recovery-update/xImage` and `rootfs.squashfs` can be read, then runs `flash_erase` and `nandwrite -m -p` for mtd1 and mtd2. It checks no sum and no model.
- **It does not unpack `update.bin`.** Nothing in it names that file or runs `tar`. Shanling's own System update unpacks and checks the package before it writes the flag. Sonix's `M1PLUS.md` says the recovery unpacks it, and L3's `oasis/recovery` marker counts on that, so L3's marker would most likely have found no firmware and started again as before. This launcher unpacks and checks the package itself before it writes the flag.
- **A write that fails keeps the flag** (`update_err_flag`), so the next start is the recovery again. With no card or no firmware it says so, clears the flag and starts as before.

## A way back that needs nothing installed to work

The loader is 22,920 bytes of Ingenic's SPL, with no second stage. Before it chooses a kernel it reads GPIO 35, PB03, at `b240385c`; **low starts the recovery kernel, whatever the flag says**. High, it reads the `ota` partition for `ota:kernel2`. PB03 is **Previous**, active low (`keyboard_gpio_add.sh`).

So Previous held as the player powers on should start the recovery, which would write `recovery-update/` from the card even when the installed kernel or system does not start. It takes the risk this image was held back for: a system that fails before it can write the flag.

**Tried on 2026-12-03, by the user, with no `recovery-update` folder on the card: "Fw. Not Found", then Oasis again.** Before it, read only: the loader on the unit byte for byte the one read, the flag empty, no bad block, no package on the card, the eight partitions as the launcher had saved them copied to the PC. After it: the flag empty, the kernel and the system (mtd1, mtd2) the same byte for byte as that copy, the settings the same, Oasis `233c1c00` ready in 2.7 s with its 6,913 songs. So the recovery starts by the key; that it writes a package started this way has not been tried. **Never with a `recovery-update` folder on the card unless that is what is to be flashed.**

## Before it was flashed

1. ~~Previous at power-on seen to start the recovery, with no `recovery-update` on the card.~~ Done, 2026-12-03.
2. `recovery-update/` of the L3 image on a spare card, checked: the way back, ready beside the player, with its steps ([WAY-BACK.md](../native/rs2ii/image-m1plus/WAY-BACK.md)). The kits are made on the PC (2026-12-03) by `image-m1plus/way-back.sh`: L3's, its kernel and system byte for byte the start of mtd1 and mtd2 as the player saved them that day, the rest of mtd2 erased; and Shanling's stock (`V2.1-RESTORE`), byte for byte its own V2.1 package's. No spare card: the user lent the R1's, and L3's kit was put on it over ADB and read back by its sums on the day of the flash.
3. ~~The unit's partitions backed up again, and its bad blocks read again.~~ Done, 2026-12-03: mtd0 to mtd6 byte for byte the copy on the PC minutes before the flash, no bad block.
4. ~~The flash through Shanling's System update, the battery full; the user's word at that moment.~~ Done, the cable out.
5. After it: started with today's card (the card's Oasis), then with no card (Oasis with the card pulled is seen to work, below), with a card with no `oasis` folder, and with Play/Pause held. Done.

**Oasis with the card out, tried by the user on 2026-12-03** on today's run (L3, `233c1c00`, from the player's memory): the card pulled while idle, "It worked". In its log: the card gone, Oasis again in 1.4 s with no card, the volume taken by its wheel, and with the card back 6,913 songs in 2.0 s, the queue resumed, nothing added at the look; the run never restarted. With the card out `/sys/class/block` has no `mmcblk`, which is what the launcher goes by.

## The flash

2026-12-03, about 16:12 UTC, `V2.1-OASIS-I1` (`update.bin` 76,902,400 bytes, sha256 `608a9423...`), the card with 480 MB free, battery 100 %, through System update, TF card update. Read off the player after it: the kernel as it was, the system's 71,487,488 bytes byte for byte the package's, the loader, the recovery, `userid` and the flag (mtd0, mtd3 to mtd6) as the copy, no bad block, no ECC failure, the recovery's own `recovery-update` gone from the card. So the recovery takes a file this large.

| Start | What was seen |
| --- | --- |
| The music card in | The card's Oasis: `233c1c00`, ready in 2.75 s, 6,913 songs, nothing added or removed |
| No card | The launcher: "no card mounted", "starting Oasis Core from the image"; `233c1c00` with `OASIS_FROM_IMAGE`, ready in 1.9 s; the program copied to `/mnt/data/oasis-program` once, 12 MB of userdata left; ADB up |
| Play/Pause held, the music card in | Shanling's player (the user); its `config.ini` and `repeatinfo` stamped, but for the hour, between Oasis's power off and its next start |
| As usual after it | The card's Oasis, `233c1c00`, 6,913 songs |

Afterwards, at the user's word, `update.bin` was taken off the music card and the kit off the R1's. **The card's copy and the player's own are updated apart**: Software update writes the one that runs.

A card with no `oasis` folder was tried the same evening, as Format card left it (D333): the player's own Oasis, with an update in its storage.

**Tried by the user on 2026-12-08:** Software update of the player's own copy, from an update file at the top of the card, and the image installed again after going back to Shanling's firmware. **Not tried.** The recovery writing anything by the key; L3's kit put back. **Tried by the user on 2026-12-08:** from the I1 image, Shanling's own V2.1 `update.bin` at the top of the card, Play/Pause held at power-on for the stock player, then its System update, TF card update: back to Shanling's firmware, "it worked". No way-back folder was needed. The public guide leads with this way since then.
