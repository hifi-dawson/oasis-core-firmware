# Time zone by place: design

**Why.** A buyer asked on public issue 21 whether the RS2 II's clock follows daylight saving. It did not: a zone set by hand was a fixed offset. The user decided on 2026-12-18 that a place can be picked by hand on every player, so the clock changes over by itself with no network, and the same day picked A below and this design.

**What was considered.** How a place is picked: **A, one list of cities A to Z with letters at the side (picked)**; B, a region and then a city, a step more and 144 cities in America alone; C, today's wheel with about 90 places, where one has to know which city shares one's time. Where the rule is kept: in Sonix's `clock.c`, a fork change on both lines whose table would still be tzdata 2026a's; by driving Sonix's offset and switch as time passes; or **Oasis's own table, its rule put in `TZ` (built)**, with no fork change.

**The page.** With Set automatically off, or on a player with no Wi-Fi:

- No place chosen: as before, the wheel of offsets and the Daylight saving switch, with a row over them, Choose a place.
- A place chosen: one row, the place, its offset and the next change. No wheel, no switch. A line says new rules come with an update.
- The list: Fixed offset at the top, then every city of the tz database's `zone.tab` and the large cities it leaves out, A to Z, each with its offset now. A tap picks it at once and keeps the moment: the wheels move with it, and Set is still only for the time.
- Fixed offset gives the wheel back at the offset and daylight saving in force, so the clock does not jump.

**Set automatically** uses the same table, so its rules are as new. Turned off, the place the network found is the place chosen.

**The rules.** `tools/zones-gen.py` makes `src/clock_zones.inc` from a tzdata release: each zone's POSIX rule, and the spells a rule cannot say (Cuba's winter of 2026). The players' C libraries cut a change's hour to 24, so a rule past that (Israel, Gaza) is written out as this year's days.

**Not changed.** Nobody's setting by an update: a player with an offset keeps it until a place is picked. City names are not translated (D119); the new words are in all 12 languages. The page fits 480, 360, 320 and Pocket's 240.
