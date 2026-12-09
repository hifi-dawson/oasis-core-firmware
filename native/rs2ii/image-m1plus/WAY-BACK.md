# Shanling M1 Plus: the way back

**To go back on purpose, with a player that starts, these kits aren't needed:** Play/Pause held at power-on starts Shanling's player, and its System update, TF card update, installs Shanling's own V2.1 `update.bin` from the top of the card, checked by Shanling's updater first. Tried by the user on 2026-12-08, from the I1 image: it worked. The kits below are for a player that won't start, as the recovery key works whatever the system does.

The image was flashed on 2026-12-03 and starts; this is how to go back from it. Each kit is one folder, `recovery-update`, holding a kernel and a system. Checked on the PC; **no kit has been written to the player this way yet**. The key itself has been tried (2026-12-03): Previous held at power-on starts the recovery.

| Kit | What the player is afterwards |
| --- | --- |
| `1-as-it-is-now-L3` | As it was on 2026-12-03 before the flash: Oasis from the card, byte for byte |
| `2-shanling-stock` | Shanling's own V2.1. No Oasis at all, from the card or otherwise |

Neither touches the card's music, the player's settings or Oasis's own settings.

## Make the card, before anything is flashed

1. Take a **spare** microSD card, FAT32 or exFAT, 1 GB or more. Not the music card.
2. Copy kit 1's `recovery-update` folder to the top of it, and its `SHA256SUMS` beside it. Nothing else.
3. On the PC, check the copy: `way-back.sh check` and the card's folder. It must say `good`.
4. Eject it on the PC. **Keep it out of the player.** Label it.

Keep kit 2 on the PC, or on a second spare card.

## Use it, only if the player will not start or you want to go back

1. Battery above half. Cable out.
2. Player off. If it is stuck, hold power until it is off.
3. Put the way-back card in.
4. Hold **Previous**, press power as usual, and keep Previous held for about five seconds.
5. It says "Updating". **Leave it alone**: no keys, the card in. It takes a minute or two.
6. "Update Success", and it restarts by itself. The recovery takes the `recovery-update` folder off the card when it is done.
7. Player off, the music card back in, player on.

| It says | What to do |
| --- | --- |
| Update Failed | Nothing to lose by trying again: the same card, the same key. If the folder is gone from the card, copy it again first |
| Fw. Not Found | The folder is not at the top of the card, or is named otherwise. It changed nothing |
| No TF Card Found | Push the card in and try again. It changed nothing |
| Nothing, a black screen | Hold power until it is off. Check that Previous was held before power. Try again |

## Never

- Previous at power-on with a `recovery-update` folder on the card, unless you mean to write it. It asks nothing and checks nothing.
- Power off, or the card out, while it says "Updating".
- A `recovery-update` folder left on the music card.
