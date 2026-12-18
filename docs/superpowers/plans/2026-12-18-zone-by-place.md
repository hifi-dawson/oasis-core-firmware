# Time zone by place: plan

**Goal:** pick a place by hand and have the clock follow its daylight saving with no network.
**Spec:** [the design](../specs/2026-12-18-zone-by-place-design.md). Built in one session, in this order.

1. `tools/zones-gen.py` writes `src/clock_zones.inc`; `zones-gen.py check` says it is what that tzdata makes. `src/clock_zone.c` looks a zone up, works out its offset at a moment, its next change and the `TZ` to set. Test: `tools/clock-zone-test.c`, every zone against the PC's C library, by rule and by zone file, and every `TZ` string inside what the players' C libraries read.
2. `src/clock_place.c`, called by `src/session.c`: the place in Sonix's settings file (`clock.place`, `clock.place_name`), its rule put in `TZ` after each call of Sonix's that writes it, and at each minute's look at the clock. Kept by a settings reset. Test: `tools/clock-place-test.c` with Sonix's own `clock.c`.
3. `src/ui.c`: the row, the list (`ROWS_PLACES` in the pooled rows) and its letters, in 12 languages. Test: the offscreen checks, every size and language.
4. `tools/asan-check.sh`, the three programs built, docs, decision, pull request.

**Review focus:** a moment inside the hour skipped or said twice; an update from a player with an offset; a wheel half turned when a place is picked; a zone the table does not know; a sleep across a change.
