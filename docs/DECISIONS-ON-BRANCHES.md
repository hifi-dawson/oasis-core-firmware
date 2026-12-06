# Decisions that came from branches

Every decision is now in [Decisions](DECISIONS.md). Until 2026-11-14 the ports to the Hidizs AP80 Pro Max (D175 to D187) and the Shanling M1 Plus (D200 to D234) were on branches not yet merged, and this page carried copies of their rows so they could be read from `main`. `feature/m1plus-port` was merged into `main` that day (D235), the rows came with it, and the copies were taken out. What is left here is what the table itself does not say: which branch each number came from, why some numbers are missing or moved, and one row as an unmerged branch worded it.

## Where each number came from

| Numbers | Came to `main` by | What |
| --- | --- | --- |
| D01 to D174 | Directly, and PR #1 to #8 | Up to the R3 Pro II port and Immersive Now Playing |
| D175 to D187 | `feature/ap80-port`, inside `feature/m1plus-port` (merged into it as `3d61817`); D235 | The AP80 Pro Max port |
| D188, D189 | nowhere | Never used |
| D190 to D193 | PR #9; PR #11 | Cover Flow, album orders, larger covers; line out |
| D194 to D199 | nowhere | Never used |
| D200 to D219 | `feature/m1plus-port`; D235 | The M1 Plus port |
| D220 | PR #13 | DAP sync with Oasis Core on a computer |
| D221, D222 | `feature/m1plus-port`; D235 | The keyboard at 320 and the password's eye; Wi-Fi joins in Sonix |
| D223, D224 | PR #12; PR #16 | Share the card with a Mac; Sync with Oasis |
| D225 to D227 | `feature/m1plus-port`; D235 | `main` merged in, DAP sync's ID; no DAC mode; Wi-Fi transfer |
| D228, D229 | PR #15; PR #17 | The wall every 5 s; Files deletes and moves |
| D230 to D234 | `feature/m1plus-port`; D235 | `main` merged in a third time; the M1 Plus's UI and speed passes |
| D235 | The merge of `feature/m1plus-port` into `main` | One code line for all five players |

**The gaps.** D188, D189 and D194 to D199 are in no branch on `origin`, no local branch, and no commit's `docs/DECISIONS.md` in the history (`git log --all -S`). They were left free on purpose: when the M1 Plus port began on 2026-11-10 it started at D200, leaving D185 to D199 to the AP80 port and to Cover Flow, which had D190 to D194 set aside; the AP80 port stopped at D187, and Cover Flow and line out used D190 to D193.

**Numbers that moved.** A number is taken by whichever branch commits it first, so some were changed before they were merged:

- D156, the R1's fix of the lease's pipes, was D154 until `fix/playlists` took D154 and D155 (2026-11-06).
- D220, DAP sync, was D218 in its first commit (`aef30ea` on the local `feature/dap-sync`), as D218 and D219 were the M1 Plus port's.
- D221 and D222 were D220 and D221 on `feature/m1plus-port` until DAP sync took D220 (renumbered in `5872c76`). The messages of `18973cd` and Sonix `c7b6409` still say D220 and D221.

Before a new decision is committed, fetch and look for the highest number on every branch, on `origin` and local.

## Branches the merge left behind

`feature/ap80-port` (`b30af6f`) and `feature/ap80-line-out` (`01906c3`) were never merged by themselves and are superseded (D235): everything on `feature/ap80-port` reached `main` inside `feature/m1plus-port`, and line out on the AP80 Pro Max is `main`'s own (D193) with the AP80's row in `src/device.c`. They are kept, as merged branches are.

## D193 as `feature/ap80-line-out` had it

`feature/ap80-line-out` at `01906c3` carried its own copy of the D193 row, which adds the AP80 Pro Max to `main`'s: 3.5 mm only, as stock 1.2 has `lineout` alone at level 100, route 1 in its engine. It also leaves out `main`'s sentence on `lib_sonix_age_one`, as that branch kept its own wait. It is the record of line out as it was tried on the AP80 Pro Max on 2026-11-12, on build `a68d3458`; `main`'s D193 is the row that stands.

| ID | Decision | Reason / evidence |
| --- | --- | --- |
| D193 | Line out, on every player: a Line out tile for the pull-down and a switch in Music settings, Volume. On asks first (the jack goes to full level, for an amplifier; take the headphones off); off needs no question. It is refused, with the reason said, when nothing is in the jack or the sound is on Bluetooth. While it is on the status line has a Line out tag, as it has USB DAC (D56), no wider than the room before the time in the middle, a longer word cut with an ellipsis (found on the AP80's 360), the volume buttons and the bar say the volume is held, and it ends by itself, said, when the jack changes. It is the engine's own mode (`lineout_set`, `lineout_check_jack` once a second from the backend's poll), so each board does what Sonix does on it: route 1 on the 3.5 mm socket and route 7 on the balanced one on the RS2 II's Darwin, route 1 or the balanced flag with route 3 on the R3 Pro II's board, and on the R1's one socket the fixed level alone. The 4.4 mm socket has it only where stock offers it, a `balanced_lineout` in the player's row: the RS2 II; on the R3 Pro II and the AP80 Pro Max a tap with the 4.4 mm socket in use says "Line out: 3.5 mm only". The level is index 100 of the gain table in force, the top, as stock's `LO_VOLUME_INDEX`. Nothing is kept: a start is never at full level. | The user asked for it on November 12, 2026, after learning that stock HiBy OS has Line out but its output table for the R1 leaves it out (only the one for a model it calls the R1PRO has it), and that SonixOS 1.3.0 offers it on the R1 as a quick panel button. Oasis had no control for it on any player, though its engine had the mode. Its rules, the warning, the refusals and nothing kept, are SonixOS's. Each stock firmware's output table, read November 12: the RS2 II (1.2) has `lineout` and `balance_lineout` with `LO_VOLUME_INDEX` 50, the top of its 0 to 50; the R3 Pro II (1.4) has `lineout` but no `balance_lineout`, though its driver has the switch, with 100; the R1 (2.0) has neither; the AP80 Pro Max (Hidizs 1.2) has `lineout` alone with 100, as the R3 Pro II, and its engine (`sonix-ap80`) takes route 1 for it on the 3.5 mm socket. None has a line level to set, and all three have the same warning. |
