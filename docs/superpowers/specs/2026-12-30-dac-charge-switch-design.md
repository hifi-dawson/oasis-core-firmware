# A switch for charging in DAC mode

2026-12-30. Approved by the user the same day ("Build as designed").

## What it is for

A listener on head-fi, on 1.1.0 on an RS2 II, asked for a way to turn charging off while the player is a USB DAC, so
that it does not charge from the phone or computer it plays for.

## What is there now

- D56 left the switch out: Sonix's own stops a charge through the MP2731's node, which the RS2 II does not have.
- Since D341 and D464 Oasis sets the charger itself on the players HiBy's `axp2101.ko` charges, and on the RS2 II
  already stops a charge at 50 degrees: 100 from the cable, which that driver takes as "no charging", and 0 into the
  battery (`charger.c`).
- HiBy's own program has this setting on the RS2 II (1.3), R1 (2.0), AP80 Pro Max (1.2), V1 (1.2) and R3 Pro II (1.4):
  `dac_charge_disable`, "USB current limited" in its English, off as shipped. Its menu's file shows the row on the AP80
  Pro Max only. With the setting on, in DAC mode, a computer on the cable gets 100 from the cable and 0 into the
  battery, where it otherwise gets 500 and 500. On the R3 Pro II the same call also gives the MP2731 10,000 µA from the
  cable, the chip taking 100 mA as its least. Read from each program's disassembly, the RS2 II's by hand at `0x481860`.
- Sonix's switch (`usbdac_set_charging`) works on the R3 Pro II only, by another node that stops the charge and leaves
  the cable running the player. Elsewhere it writes nothing and still takes the charging sign away.
- Shanling's program on the M1 Plus has "USB DAC Charging", off as shipped. Oasis has no DAC mode there (D226).
- The F28's stock program writes 100 from the cable for this choice. Whether its kernel then stops the charge is not
  known, and Oasis sets nothing on that charger (D271).

## The design

- **The switch.** "Charge in DAC mode", on the USB DAC page under the state and the converter's rows, on as it starts.
  Under it: "Off: takes almost nothing from the phone or computer, and plays on its own battery." Settings' search
  finds it.
- **Where.** The RS2 II, R1, AP80 Pro Max and V1, by HiBy's two figures; the R3 Pro II, by HiBy's figure for its
  charger. Not on the M1 Plus, which has no DAC mode, nor on the F28 until a trial there shows its kernel stops the
  charge. A player whose charger Oasis finds it cannot set does not show it.
- **When it holds.** Off, DAC mode on, and a cable in that is not a wall charger: a phone or computer, or a cable not
  yet told apart, which in DAC mode is one of those. A wall charger charges as always, as with HiBy's.
- **Coming back.** Within a second of DAC mode ending, the cable coming out or the switch going on (and five seconds
  after a wall charger goes in, the time every cable is given before it is told apart), the cable's own figures are back, and "Stop at about 80%" is asserted again as after the stop at 50
  degrees. "Charge at 500 mA" and the temperature's steps are as they were.
- **What shows.** While it holds, the status line has the battery without its bolt, as for a charge held at 80%, and
  the light has the stream's colour, not a charge's red. The stop at 50 degrees shows the same from now on: it showed a
  bolt with nothing going in.
- **If Oasis ends in DAC mode,** the guardian writes the driver's own figures back, as it already does.
- **The cost,** said in the line under the switch: with it off the battery runs down while the player is a DAC, as on
  HiBy's firmware.

## Approaches

1. **HiBy's figures on each player** (chosen): the user's rule that charging does as the stock firmware does (D464).
2. Sonix's way on the R3 Pro II, the charge off and the cable still running the player: kinder to the battery's level,
   but it takes about 250 mA from the phone, and is not what HiBy's firmware does.
3. Only the charge bit cleared on the AXP2101, the cable left at 500 mA: the same objection.

## Left out

- The F28, as above.
- A row on the battery page as well: one place for a setting, and Settings' search finds it.
- The other products: none has a DAC mode.

## Not tried

Nothing here has been tried on a player. What a player takes from the cable at 100 mA while it plays, and how fast its
battery then goes down, has not been measured.

## Calls made while building

The decision is D513 in `docs/DECISIONS.md`; main took the numbers before it while this was built.

- **On the R3 Pro II the switch is only where the guardian queued the driver's 2 A back.** `mp2731_charge.c` already never leaves 10,000 µA behind without that, and the hold is another way of writing 10,000. Cost if wrong: no switch on an R3 Pro II whose guardian refused the restore, which no player has shown.
- **The switch is the USB DAC action's third value,** not an action of its own: the actions are one byte and all 256 are taken.
- **The line under the switch is short** ("Off: plays on its own battery") and the approved sentence is behind the page's "i", as on every other row. Cost if wrong: one line to move.
- **The switch is under the Start/Stop button,** not above it as sketched: above, it pushed the button under the mini player on the RS2 II. Cost if wrong: one block to move.
- **The checks' own USB DAC page.** The offscreen checks had the demo's one-line page, with no switch to find; a pretended DAC backend now stands in where pages are measured, searched and drawn in every variation, and not where rows are compared with the lists kept from before.
- **A held charge counts as the battery alone** for "Battery low" and the switch-off at empty, at DAC mode's hold and at the stop for heat: found by the review, where the cable being in kept both away. The hold itself is not let go at empty. Cost if wrong: a player that switches off at empty with a cable in, where turning the switch on would have charged it; the notice says so first.

Nothing here was tried on a player.
