#!/bin/bash
# tidy-card.sh DIR: a card for tidy-time.c, shaped as the RS2 II's where the tidy looks (D293, D311): its top, .oasis
# with two players' settings copies, five backups of five folders each (26 with Oasis Backups), and some music.
set -eu
C=$1
rm -rf "$C"
mkdir -p "$C/.oasis/settings" "$C/.oasis/settings-ap80max" "$C/Playlist"
for f in library.db queue.txt replaygain.txt prefs.txt; do echo x > "$C/.oasis/$f"; done
for f in prefs.txt config.ini; do echo x > "$C/.oasis/settings/$f"; echo x > "$C/.oasis/settings-ap80max/$f"; done
for b in "2026-11-01 0900 daily" "2026-11-05 1200 manual" "2026-11-10 0900 daily" "2026-11-15 0900 daily" "2026-11-20 1800 manual"; do
    B="$C/Oasis Backups/$b"
    mkdir -p "$B/card/.oasis/settings" "$B/player/oasis"
    echo made > "$B/backup.txt"
    for f in a b c d; do echo x > "$B/card/.oasis/$f"; echo x > "$B/card/.oasis/settings/$f"; echo x > "$B/player/oasis/$f"; done
done
for a in $(seq 1 40); do mkdir -p "$C/Music/Artist $a/Album"; echo x > "$C/Music/Artist $a/Album/01.flac"; done
