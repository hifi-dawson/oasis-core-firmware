#!/bin/bash
# The demo UI and its offscreen test, built for the host (x86, in WSL) with
# AddressSanitizer: a use-after-free that only corrupts memory on the device
# is reported here with the line that did it.
#
#   tools/asan-check.sh [SONIX_PLAYER_DIR] [OUT_DIR]
#
# SONIX_PLAYER_DIR supplies LVGL and lv_conf.h (the pinned checkout used by
# Makefile.sonix); freetype2 comes from the host (libfreetype-dev).
set -u
HERE=$(cd "$(dirname "$0")/.." && pwd)
SONIX=${1:-/root/oasis-build/sonix/sonix-player}
OUT=${2:-/root/oasis-build/asan}
mkdir -p "$OUT/obj" "$OUT/run"
# Settings' map, words and search on their own: needs nothing of Sonix's.
gcc -std=gnu11 -O1 -g -Wall -Wextra -fsanitize=address,undefined -o "$OUT/settings-map-test" "$HERE"/tools/settings-map-test.c "$HERE"/src/settings_*.c \
  && (cd "$HERE" && ASAN_OPTIONS=detect_leaks=0 "$OUT/settings-map-test") || exit 1
CFLAGS="-O1 -g -fsanitize=address -fno-omit-frame-pointer -D_FILE_OFFSET_BITS=64 -DLV_CONF_INCLUDE_SIMPLE=1
 -DRS2II_DISPLAY_LEASE_LIBRARY=1 -I$SONIX -I$SONIX/lvgl -I$SONIX/lvgl/src $(pkg-config --cflags freetype2)"
if [ ! -f "$OUT/liblvgl.a" ]; then
  find -L "$SONIX/lvgl/src" -name '*.c' | while read -r src; do
    echo "gcc $(echo $CFLAGS) -c $src -o $OUT/obj/$(echo "$src" | md5sum | cut -c1-16).o"
  done | xargs -P "$(nproc)" -I{} sh -c '{}'
  ar rcs "$OUT/liblvgl.a" "$OUT"/obj/*.o
fi
gcc $CFLAGS -o "$OUT/oasis-asan" "$HERE"/src/main.c "$HERE"/src/ui.c "$HERE"/src/model.c "$HERE"/src/menu_art.c "$HERE"/src/lib_demo.c "$HERE"/src/pinyin.c "$HERE"/src/flow.c "$HERE"/src/prefs.c "$HERE"/src/files.c "$HERE"/src/card_layout.c "$HERE"/src/clock_zone.c \
  "$HERE"/src/display_lease.c "$HERE"/src/device.c "$HERE"/src/touch_pressure.c "$HERE"/src/wireless_demo.c "$HERE"/src/wifi_rest.c "$HERE"/src/loudness.c "$HERE"/src/lib_tools.c "$HERE"/src/same_song.c "$HERE"/src/picks.c "$HERE"/src/last_sync.c "$HERE"/src/ws_json.c "$HERE"/src/settings_map.c "$HERE"/src/settings_words.c "$HERE"/src/settings_find.c "$SONIX"/src/system/input/kana.c "$OUT/liblvgl.a" $(pkg-config --libs freetype2) -lpthread -lm || exit 1
cp -r "$HERE/package/fonts" "$HERE/package/art" "$OUT/run/"
# The longest checks of words, each in every language, size and variation, in processes of their own beside the main test
# (D506). It says which it left to them, and each says that it ran.
APART="list-news plurals counts about details tile-names titles notice-edges undo-words queue-line row-names folder-rows statistics"
for n in $APART; do
  mkdir -p "$OUT/run-$n" && rm -f "$OUT/run-$n/run.log" && cp -r "$HERE/package/fonts" "$HERE/package/art" "$OUT/run-$n/"
  (cd "$OUT/run-$n" && OASIS_TEST_ALL_WORDS=1 OASIS_PARITY_ONLY=$n ASAN_OPTIONS=detect_leaks=0 timeout 300 "$OUT/oasis-asan" --offscreen-test > run.log 2>&1) &
done
# The limit is for a test that hangs: a whole one takes 300 s, and more on a busy computer (D503).
cd "$OUT/run" && OASIS_PARITY_APART=${APART// /,} OASIS_TEST_ALL_WORDS=1 ASAN_OPTIONS=detect_leaks=0 timeout 600 "$OUT/oasis-asan" --offscreen-test > "$OUT/run.log" 2>&1
rc=$?
grep -A30 "ERROR: AddressSanitizer" "$OUT/run.log" | head -40
grep -E "OASIS_UI_TEST_OK|OASIS_GESTURES_OK" "$OUT/run.log"
wait
for n in $APART; do
  grep -qx "OASIS_PARITY_APART $n" "$OUT/run.log" && grep -qx "OASIS_PARITY_DONE $n" "$OUT/run-$n/run.log" && grep -q "^OASIS_PARITY_OK" "$OUT/run-$n/run.log" ||
    { echo "Check $n:"; grep -E "^OASIS_|Assertion|ERROR: Addr" "$OUT/run-$n/run.log" | tail -20; rc=1; }
done
# Settings in each language, side by side: nothing cut, past the right edge or under the foot on any page of any player,
# nor in an "i", plain, with Larger text and with Larger controls (D463).
for l in en cs de es fr it ja nl pl pt ru zh; do
  mkdir -p "$OUT/run-$l" && cp -r "$HERE/package/fonts" "$HERE/package/art" "$OUT/run-$l/"
  (cd "$OUT/run-$l" && OASIS_PARITY_ONLY=settings OASIS_SETTINGS_FIT=$l ASAN_OPTIONS=detect_leaks=0 timeout 300 "$OUT/oasis-asan" --offscreen-test > run.log 2>&1) &
done
wait
for l in en cs de es fr it ja nl pl pt ru zh; do
  grep -q "^OASIS_SETTINGS_FIT .* 0 cut" "$OUT/run-$l/run.log" && grep -q "^OASIS_PARITY_OK" "$OUT/run-$l/run.log" ||
    { echo "Settings in $l:"; grep -E "^OASIS_(CUT|NARROW|LOW)|Assertion|ERROR: Addr" "$OUT/run-$l/run.log" | head -20; rc=1; }
done
# Each player's pages, sheets and services in every combination of Larger controls, Larger text and Immersive, side by
# side: none of Oasis's words cut, nothing past an edge or out of its card (D482).
for p in rs2ii r1 r3proii ap80promax m1plus f28 v1; do
  mkdir -p "$OUT/run-$p" && cp -r "$HERE/package/fonts" "$HERE/package/art" "$OUT/run-$p/"
  (cd "$OUT/run-$p" && OASIS_PARITY_ONLY=variations OASIS_VARIATIONS=$p ASAN_OPTIONS=detect_leaks=0 timeout 300 "$OUT/oasis-asan" --offscreen-test > run.log 2>&1) &
done
wait
for p in rs2ii r1 r3proii ap80promax m1plus f28 v1; do
  grep -q "^OASIS_VARIATIONS .* 0 faults" "$OUT/run-$p/run.log" && grep -q "^OASIS_PARITY_OK" "$OUT/run-$p/run.log" ||
    { echo "Variations on $p:"; grep -E "^OASIS_VARIATION_|Assertion|ERROR: Addr" "$OUT/run-$p/run.log" | head -40; rc=1; }
done
# flow.c on its own (D190): the row's shape, taps, ends, reflections and throws.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/flow-test.c" "$HERE/src/flow.c" -lm \
  -o "$OUT/flow-test" && "$OUT/flow-test" "$HERE/package/art" > "$OUT/flow-test.log" 2>&1 || { cat "$OUT/flow-test.log"; rc=1; }
tail -1 "$OUT/flow-test.log"
# wifi_rest.c on its own (D420).
gcc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/wifi-rest-test.c" "$HERE/src/wifi_rest.c" -o "$OUT/wifi-rest-test" && "$OUT/wifi-rest-test" || rc=1
# clock_ask.c on its own (D393).
gcc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/clock-ask-test.c" "$HERE/src/clock_ask.c" -o "$OUT/clock-ask-test" && "$OUT/clock-ask-test" || rc=1
# clock_zone.c on its own (D410): every time zone against this computer's C library and tz database, and clock_place.c
# over Sonix's own clock.c with a clock of the test's; and is the table what tools/zones-gen.py makes.
gcc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/clock-zone-test.c" "$HERE/src/clock_zone.c" \
  -o "$OUT/clock-zone-test" && "$OUT/clock-zone-test" || rc=1
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/clock-place-test.c" "$HERE/src/clock_place.c" \
  "$HERE/src/clock_zone.c" "$SONIX/src/system/device/clock.c" "$SONIX/src/system/device/tzrules.c" "$SONIX/src/system/core/config.c" \
  "$SONIX/src/system/core/json.c" -lpthread -Wl,--wrap=time,--wrap=settimeofday,--wrap=open,--wrap=system,--wrap=access -o "$OUT/clock-place-test" &&
  rm -rf "$OUT/clock-place" && mkdir -p "$OUT/clock-place" && "$OUT/clock-place-test" "$OUT/clock-place" > "$OUT/clock-place-test.log" 2>&1 || rc=1
tail -1 "$OUT/clock-place-test.log"
python3 "$HERE/tools/zones-gen.py" check || rc=1
# settings_copy.c on its own (D108).
gcc -g -O1 -Wall -Wextra -fsanitize=address,undefined -DOASIS_SONIX '-DSETTINGS_ROOT="/tmp/oasis-settings-test/usr"' -I "$HERE/src" "$HERE/tools/settings-copy-test.c" -o "$OUT/settings-copy-test" && "$OUT/settings-copy-test" || rc=1
# firmware_file.c on its own (D109).
gcc -g -O1 -Wall -Wextra -fsanitize=address,undefined -D_GNU_SOURCE -DOASIS_SONIX -pthread -I "$HERE/src" "$HERE/tools/firmware-file-test.c" -o "$OUT/firmware-file-test" -lm && "$OUT/firmware-file-test" || rc=1
# tagwrite.c on its own (D149).
gcc -g -O1 -Wall -Wextra -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/tagwrite-test.c" "$HERE/src/tagwrite.c" -o "$OUT/tagwrite-test" && "$OUT/tagwrite-test" || rc=1
# backup.c on its own (D153), with the shared spec's worked example of a named backup (D458), one taken in too (D460).
gcc -g -O1 -Wall -Wextra -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/backup-test.c" "$HERE/src/backup.c" -Wl,--wrap=rename,--wrap=readdir,--wrap=lstat,--wrap=fsync,--wrap=syncfs -o "$OUT/backup-test" &&
  "$OUT/backup-test" "$HERE/tools/fixtures/named-backup-r1" > "$OUT/backup-test.log" 2>&1 || rc=1
grep -v '^OASIS_BACKUP' "$OUT/backup-test.log"
# The player table the apps make named backups by (the spec's players.json, D458) against src/device.c.
python3 "$HERE/tools/sync-players-test.py" || rc=1
# DAP sync's files on the card (oasis_sync.c, D220): the snapshot and device.json, what a computer wrote taken in.
gcc -std=c11 -D_DEFAULT_SOURCE -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/oasis-sync-test.c"   "$HERE/src/oasis_sync.c" -o "$OUT/oasis-sync-test" && rm -rf "$OUT/oasis-sync" && mkdir -p "$OUT/oasis-sync" &&
  "$OUT/oasis-sync-test" "$OUT/oasis-sync" > "$OUT/oasis-sync-test.log" 2>&1 || { cat "$OUT/oasis-sync-test.log"; rc=1; }
tail -1 "$OUT/oasis-sync-test.log"
# Equalizer presets in DAP sync (oasis_presets.c, D362): this player's presets file, presets.json taken in, a PEQ file's
# filters counted as the engine counts them, and every row of the spec's graphic-eq-text.json.
gcc -std=c11 -D_DEFAULT_SOURCE -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/oasis-presets-test.c" \
  "$HERE/src/oasis_presets.c" "$HERE/src/ws_json.c" -lm -o "$OUT/oasis-presets-test" && rm -rf "$OUT/oasis-presets" && mkdir -p "$OUT/oasis-presets" &&
  "$OUT/oasis-presets-test" "$OUT/oasis-presets" "$HERE/tools/graphic-eq-text.json" > "$OUT/oasis-presets-test.log" 2>&1 ||
  { cat "$OUT/oasis-presets-test.log"; rc=1; }
tail -1 "$OUT/oasis-presets-test.log"
# m3u_sync.c on its own (D154).
gcc -g -O1 -Wall -Wextra -Wno-format-truncation -fsanitize=address,undefined -pthread -I "$HERE/src" "$HERE/tools/m3u-sync-test.c" "$HERE/src/m3u_sync.c" \
  -o "$OUT/m3u-sync-test" && "$OUT/m3u-sync-test" || rc=1
# playlist_art.c on its own (D267).
gcc -g -O1 -Wall -Wextra -Wno-unused-result -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/playlist-art-test.c" "$HERE/src/playlist_art.c"   -o "$OUT/playlist-art-test" && "$OUT/playlist-art-test" || rc=1
# card_layout.c on its own (D321): the music folder from card.json or Music, Podcasts or Podcast, on a made-up card.
gcc -std=c11 -D_DEFAULT_SOURCE -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/card-layout-test.c" \
  "$HERE/src/card_layout.c" -o "$OUT/card-layout-test" && rm -rf "$OUT/layout-card" && mkdir -p "$OUT/layout-card" &&
  "$OUT/card-layout-test" "$OUT/layout-card" || rc=1
# files.c's deletes and moves (D229), and a podcast episode deleted from the player (D280): Files' delete, Oasis's
# index of the Podcast folder (podcast_index.c, on the SQLite Sonix's checkout carries) and the queue, on made-up cards.
gcc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/files-test.c" "$HERE/src/files.c" \
  -o "$OUT/files-test" && rm -rf "$OUT/files-card" && mkdir -p "$OUT/files-card" && "$OUT/files-test" "$OUT/files-card" > "$OUT/files-test.log" 2>&1 ||
  { cat "$OUT/files-test.log"; rc=1; }
tail -1 "$OUT/files-test.log"
[ -f "$OUT/sqlite3.o" ] || gcc -g -O1 -fsanitize=address,undefined -I "$SONIX" -c "$SONIX/src/system/db/sqlite3_impl.c" -o "$OUT/sqlite3.o"
gcc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/podcast-index-test.c" \
  "$HERE/src/podcast_index.c" "$HERE/src/files.c" "$OUT/sqlite3.o" -lpthread -ldl -lm -o "$OUT/podcast-index-test" &&
  rm -rf "$OUT/podcast-card" && mkdir -p "$OUT/podcast-card" && "$OUT/podcast-index-test" "$OUT/podcast-card" > "$OUT/podcast-index-test.log" 2>&1 ||
  { cat "$OUT/podcast-index-test.log"; rc=1; }
tail -1 "$OUT/podcast-index-test.log"
# The books in the snapshot a computer reads (sync_books.c, D220), on Sonix's own index of them, whose lock a callback
# must not ask for again.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/sync-books-test.c" \
  "$HERE/src/sync_books.c" "$SONIX/src/system/library/audiobookdb.c" "$OUT/sqlite3.o" -lpthread -ldl -lm -o "$OUT/sync-books-test" &&
  mkdir -p "$OUT/sync-books" && "$OUT/sync-books-test" "$OUT/sync-books" > "$OUT/sync-books-test.log" 2>&1 ||
  { cat "$OUT/sync-books-test.log"; rc=1; }
tail -1 "$OUT/sync-books-test.log"
# Format card (D292) and the card after a put-back (D293): the guards against a made-up /sys, the formatter on disk
# images from 64 MB to 2 TB, checked by fsck.exfat and fsck.vfat where installed and, run as root, mounted through a
# loop device with the kernel's own drivers. Never a real block device.
gcc -std=c11 -D_GNU_SOURCE -DCARD_FORMAT_TEST -g -O1 -Wall -Wextra -Werror -Wno-format-truncation -fsanitize=address,undefined \
  -I "$HERE/src" "$HERE/tools/card-format-test.c" "$HERE/src/card_format.c" "$HERE/src/card_tidy.c" -o "$OUT/card-format-test" &&
  rm -rf "$OUT/card-format" && mkdir -p "$OUT/card-format" && "$OUT/card-format-test" "$OUT/card-format" > "$OUT/card-format-test.log" 2>&1 ||
  { cat "$OUT/card-format-test.log"; rc=1; }
tail -1 "$OUT/card-format-test.log"
# Check card: exfatprogs' fsck and dosfstools' fsck.fat as vendored (docs/THIRD-PARTY.md), each built as Oasis links it,
# one object whose only global is its renamed main, with card_check_child.c as the child Oasis runs: with ASan, and
# plain and static for card-check-test's memory limits. A clean image of each, made by the host's mkfs, looked at by the
# ASan one. Never a real block device.
CC_OUT="$OUT/card-check"
rm -rf "$CC_OUT" && mkdir -p "$CC_OUT" && for kind in asan plain; do
  [ $kind = asan ] && CC_FLAGS="-std=gnu11 -g -O1 -fsanitize=address,undefined -D_FILE_OFFSET_BITS=64" CC_LINK="-fsanitize=address,undefined" ||
    CC_FLAGS="-std=gnu11 -g -O1 -D_FILE_OFFSET_BITS=64" CC_LINK="-static"
  mkdir -p "$CC_OUT/$kind/exfat" "$CC_OUT/$kind/fat" &&
  (cd "$CC_OUT/$kind/exfat" && gcc $CC_FLAGS -w -include "$HERE/vendor/exfatprogs/config.h" -I "$HERE/vendor/exfatprogs/include" \
    -Dmain=card_check_exfat_main -c "$HERE"/vendor/exfatprogs/fsck/*.c "$HERE"/vendor/exfatprogs/lib/*.c) &&
  (cd "$CC_OUT/$kind/fat" && gcc $CC_FLAGS -w -include "$HERE/vendor/dosfstools/config.h" -I "$HERE/vendor/dosfstools" \
    -Dmain=card_check_fat_main -c "$HERE"/vendor/dosfstools/src/*.c) &&
  ld -r "$CC_OUT/$kind"/exfat/*.o -o "$CC_OUT/$kind/exfat-fsck.o" &&
  objcopy --keep-global-symbol=card_check_exfat_main "$CC_OUT/$kind/exfat-fsck.o" &&
  ld -r "$CC_OUT/$kind"/fat/*.o -o "$CC_OUT/$kind/fat-fsck.o" && objcopy --keep-global-symbol=card_check_fat_main "$CC_OUT/$kind/fat-fsck.o" &&
  gcc $CC_FLAGS -Wall -Wextra -Werror -I "$HERE/src" "$HERE/tools/card-check-main-test.c" "$HERE/src/card_check_child.c" \
    "$CC_OUT/$kind/exfat-fsck.o" "$CC_OUT/$kind/fat-fsck.o" $CC_LINK -o "$CC_OUT/card-check-$kind" || { echo "CARD_CHECK_LINK $kind failed"; rc=1; }
done
truncate -s 64M "$CC_OUT/exfat.img" && mkfs.exfat -q "$CC_OUT/exfat.img" > /dev/null &&
  truncate -s 64M "$CC_OUT/fat.img" && mkfs.fat -F 32 "$CC_OUT/fat.img" > /dev/null &&
  "$CC_OUT/card-check-asan" --card-check exfat look "$CC_OUT/exfat.img" > "$CC_OUT/exfat.log" 2>&1 &&
  "$CC_OUT/card-check-asan" --card-check fat look "$CC_OUT/fat.img" > "$CC_OUT/fat.log" 2>&1 &&
  echo "CARD_CHECK_LINK_OK exfat and fat clean" || { cat "$CC_OUT"/*.log 2>/dev/null; echo "CARD_CHECK_LINK failed"; rc=1; }
# Check card's guards, estimate, marker and read-only rule (card_check.c), against a made-up /sys and disk images.
gcc -std=c11 -D_GNU_SOURCE -DCARD_FORMAT_TEST -g -O1 -Wall -Wextra -Werror -Wno-format-truncation -fsanitize=address,undefined \
  -I "$HERE/src" "$HERE/tools/card-check-test.c" "$HERE/src/card_check.c" "$HERE/src/card_format.c" -lrt -o "$OUT/card-check-test" &&
  rm -rf "$OUT/card-check-run" && mkdir -p "$OUT/card-check-run" &&
  "$OUT/card-check-test" "$OUT/card-check-run" "$CC_OUT/card-check-plain" > "$OUT/card-check-test.log" 2>&1 || { cat "$OUT/card-check-test.log"; rc=1; }
tail -1 "$OUT/card-check-test.log"
python3 "$HERE/tools/upcase-gen.py" check || rc=1
# The boot screen's pictures and what is built from them (D270).
python3 "$HERE/tools/boot-screen.py" check || rc=1
# fds.c on its own (D160).
gcc -g -O1 -Wall -Wextra -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/fds-test.c" "$HERE/src/fds.c" \
  -o "$OUT/fds-test" && "$OUT/fds-test" || rc=1
# pd_watch.c on its own (D272), against a folder standing in for the kernel's I2C drivers.
gcc -g -O1 -Wall -Wextra -Wno-missing-field-initializers -fsanitize=address,undefined '-DPD_SYSFS="/tmp/oasis-pd-test"' \
  '-DPD_PORT_TYPE="/tmp/oasis-pd-test/port_type"' \
  -I "$HERE/src" "$HERE/tools/pd-watch-test.c" "$HERE/src/pd_watch.c" "$HERE/src/device.c" \
  -o "$OUT/pd-watch-test" && "$OUT/pd-watch-test" || rc=1
# ratings.c on its own (D290), a sync's take-in written once (D439).
gcc -g -O1 -Wall -Wextra -fsanitize=address,undefined -pthread -Wl,--wrap=fsync,--wrap=rename -I "$HERE/src" "$HERE/tools/ratings-test.c" "$HERE/src/ratings.c" \
  -o "$OUT/ratings-test" && mkdir -p "$OUT/ratings-dir" && "$OUT/ratings-test" "$OUT/ratings-dir" || rc=1
# Statistics and Duplicates (D291): lib_tools.c and lib_tools_db.c, on a made-up library and card.
[ -f "$OUT/sqlite3.o" ] || gcc -g -O1 -fsanitize=address,undefined -I "$SONIX" -c "$SONIX/src/system/db/sqlite3_impl.c" -o "$OUT/sqlite3.o"
# How long each track is (track_lengths.c, D429): read once, kept, on a made-up library.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/track-lengths-test.c" \
  "$HERE/src/track_lengths.c" "$OUT/sqlite3.o" -lpthread -ldl -lm -o "$OUT/track-lengths-test" &&
  rm -rf "$OUT/track-lengths" && mkdir -p "$OUT/track-lengths" && "$OUT/track-lengths-test" "$OUT/track-lengths" > "$OUT/track-lengths-test.log" 2>&1 ||
  { cat "$OUT/track-lengths-test.log"; rc=1; }
tail -1 "$OUT/track-lengths-test.log"
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/lib-tools-test.c" \
  "$HERE/src/lib_tools.c" "$HERE/src/lib_tools_db.c" "$OUT/sqlite3.o" -lpthread -ldl -lm -o "$OUT/lib-tools-test" &&
  rm -rf "$OUT/lib-tools-dir" && mkdir -p "$OUT/lib-tools-dir" && "$OUT/lib-tools-test" "$OUT/lib-tools-dir" || rc=1
# Same song check (D461): the list every Oasis Core product passes, and a made-up library's playlists.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/same-song-test.c" \
  "$HERE/src/same_song.c" "$HERE/src/same_song_db.c" "$OUT/sqlite3.o" -lpthread -ldl -lm -o "$OUT/same-song-test" &&
  rm -rf "$OUT/same-song" && mkdir -p "$OUT/same-song" && "$OUT/same-song-test" "$HERE/tests/same-song.tsv" "$OUT/same-song" || rc=1
# status_light.c with Sonix's led.c, against a made-up /sys/class/leds (D279).
gcc -g -O1 -Wall -Wextra -Wno-missing-field-initializers -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/status-light-test.c" \
  "$HERE/src/status_light.c" "$HERE/src/device.c" "$SONIX/src/system/device/led.c" -Wl,--wrap=fopen -Wl,--wrap=access \
  -o "$OUT/status-light-test" && "$OUT/status-light-test" "$OUT/status-light" || rc=1
# The battery's level from its voltage (D365): battery_voltage.c's curve and the level through readings. Needs nothing
# of Sonix's.
gcc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/battery-voltage-test.c" \
  "$HERE/src/battery_voltage.c" -lm -o "$OUT/battery-voltage-test" && "$OUT/battery-voltage-test" || rc=1
# The power menu's hold (src/power_hold.h, D385): opened again at once after it was closed by hand, once for each hold.
gcc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/power-hold-test.c" \
  -o "$OUT/power-hold-test" && "$OUT/power-hold-test" || rc=1
# The charge limit on the AXP2101 players (D341): Sonix's own axpcharge.c against a made-up PMIC and power_supply
# node. Only where the Sonix checkout has the limit that never puts the target below the battery (the fork's
# axp-charge-limit, from bdd0d60): an older one sets the cap over a full battery, which this test refuses.
if grep -q CAP_SET_MV "$SONIX/src/system/device/axpcharge.c"; then
  gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$SONIX" "$HERE/tools/axp-charge-test.c" \
    "$SONIX/src/system/device/axpcharge.c" -Wl,--wrap=open -Wl,--wrap=ioctl -Wl,--wrap=close -Wl,--wrap=fopen \
    -o "$OUT/axp-charge-test" && rm -rf "$OUT/axp-charge" &&
    "$OUT/axp-charge-test" "$OUT/axp-charge" > "$OUT/axp-charge-test.log" 2>&1 || { cat "$OUT/axp-charge-test.log"; rc=1; }
  tail -1 "$OUT/axp-charge-test.log"
else
  echo "axp-charge-test: skipped, $SONIX has no charge limit of D341"
fi
# The charger's figures (D464, D467): charger.c with Sonix's own axpcharge.c, against a made-up PMIC and axp2101.ko, and
# mp2731_charge.c against the R3 Pro II's made-up files. It writes afresh every file it reads.
if grep -q CAP_SET_MV "$SONIX/src/system/device/axpcharge.c"; then
  gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/charger-test.c" \
    "$HERE/src/charger.c" "$HERE/src/mp2731_charge.c" "$HERE/src/usb_release.c" "$SONIX/src/system/device/axpcharge.c" \
    -Wl,--wrap=open,--wrap=ioctl,--wrap=close,--wrap=fopen,--wrap=fclose,--wrap=clock_gettime \
    -o "$OUT/charger-test" &&
    "$OUT/charger-test" "$OUT/charger" > "$OUT/charger-test.log" 2>&1 || { cat "$OUT/charger-test.log"; rc=1; }
  tail -1 "$OUT/charger-test.log"
else
  echo "charger-test: skipped, $SONIX has no charge limit of D341"
fi
# The M1 Plus's two sockets (D388) and its digital output (D494): Sonix's own es9069q.c against a made-up driver that does what Shanling's does with
# each command. Only where the Sonix checkout has the fork's m1plus-balanced: an older one has no sound at 4.4 mm.
if grep -q DAC_HEADSET "$SONIX/src/system/audio/es9069q.c"; then
  gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$SONIX" "$HERE/tools/es9069q-socket-test.c" \
    "$SONIX/src/system/audio/es9069q.c" -lpthread -Wl,--wrap=open,--wrap=ioctl,--wrap=fopen,--wrap=opendir \
    -o "$OUT/es9069q-socket-test" && "$OUT/es9069q-socket-test" > "$OUT/es9069q-socket-test.log" 2>&1 ||
    { cat "$OUT/es9069q-socket-test.log"; rc=1; }
  tail -1 "$OUT/es9069q-socket-test.log"
else
  echo "es9069q-socket-test: skipped, $SONIX sends the digital output for the 4.4 mm socket (D388)"
fi
# The RS2 II's two volume laws (D357): Sonix's own darwinvol.c, with its config.c on a stand-in config, as a start
# with a card topping at 52 (HiBy 1.3) and one at 100 (1.2) would convert it; then the law it compiles in held
# against HiBy's own ot_devices.json and volume_nju72315.ko, where the unpacked 1.2 and 1.3 are on this PC.
if [ -f "$SONIX/src/system/audio/darwinvol.c" ]; then
  gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$SONIX" "$HERE/tools/volume-law-test.c" \
    "$SONIX/src/system/audio/darwinvol.c" "$SONIX/src/system/core/config.c" -lm -o "$OUT/volume-law-test" &&
    rm -rf "$OUT/volume-law" && mkdir -p "$OUT/volume-law" &&
    "$OUT/volume-law-test" "$OUT/volume-law" > "$OUT/volume-law-test.log" 2> "$OUT/volume-law-test.err" ||
    { cat "$OUT/volume-law-test.log" "$OUT/volume-law-test.err"; rc=1; }
  tail -1 "$OUT/volume-law-test.log"
  HIBY12=${OASIS_HIBY12_ROOT:-/root/rs2ii-13/old/root}
  HIBY13=${OASIS_HIBY13_ROOT:-/root/rs2ii-13/new/root}
  if [ -f "$HIBY12/module_driver/volume_nju72315.ko" ] && [ -f "$HIBY13/usr/resource/ot_devices.json" ]; then
    "$OUT/volume-law-test" --dump 2> /dev/null | python3 "$HERE/tools/volume-law-check.py" "$HIBY12" "$HIBY13" || rc=1
  else
    echo "volume-law-check: skipped, HiBy's 1.2 and 1.3 are not unpacked at $HIBY12 and $HIBY13"
  fi
else
  echo "volume-law-test: skipped, $SONIX has no darwinvol.c of D357"
fi
# The volume and its limit those of the way out in use (D389): Oasis's volume_output.c on Sonix's own alsa-controls.c, the
# plug moved between the two sockets, USB-C and Bluetooth; and a start on 4.4 mm.
if [ -f "$SONIX/src/system/audio/filterhold.h" ]; then
  gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/volume-output-test.c" \
    "$HERE/src/volume_output.c" "$SONIX/src/system/audio/alsa-controls.c" -lasound -lpthread -Wl,--wrap=snd_ctl_open \
    -o "$OUT/volume-output-test" && "$OUT/volume-output-test" balanced > "$OUT/volume-output-test.log" 2>&1 &&
    "$OUT/volume-output-test" fixed >> "$OUT/volume-output-test.log" 2>&1 &&
    "$OUT/volume-output-test" >> "$OUT/volume-output-test.log" 2>&1 || { cat "$OUT/volume-output-test.log"; rc=1; }
  tail -1 "$OUT/volume-output-test.log"
else
  echo "volume-output-test: skipped, $SONIX has no filterhold.h, which its alsa-controls.c is tried with"
fi
# What plays moved to the way out in use as it changes (D485): the old one closed before the volume is the new one's.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/output-follow-test.c" \
  "$HERE/src/output_follow.c" -o "$OUT/output-follow-test" && "$OUT/output-follow-test" > "$OUT/output-follow-test.log" 2>&1 ||
  { cat "$OUT/output-follow-test.log"; rc=1; }
tail -1 "$OUT/output-follow-test.log"
# The volume over USB-C (D483): Sonix's own usbaudio.c and swvolume.c on made-up DACs, with and without a volume control;
# where the level is for music and for DSD as DoP, that DoP goes only to a DAC that can turn it down, and that a DAC comes
# before Bluetooth headphones (D487).
if [ "$(id -u)" != 0 ]; then
  echo "usb-volume-test: not run, it needs root"
elif grep -q USBAUDIO_ROUTES_OUTPUT "$SONIX/src/system/audio/usbaudio.h"; then
  gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$SONIX" "$HERE/tools/usb-volume-test.c" \
    "$SONIX/src/system/audio/usbaudio.c" "$SONIX/src/system/audio/swvolume.c" -lasound -lpthread -lm -Wl,--wrap=snd_ctl_open \
    -o "$OUT/usb-volume-test" && ASAN_OPTIONS=detect_leaks=0 "$OUT/usb-volume-test" > "$OUT/usb-volume-test.log" 2>&1 ||
    { grep -v "^usbaudio:" "$OUT/usb-volume-test.log"; rc=1; }
  tail -1 "$OUT/usb-volume-test.log"
else
  echo "usb-volume-test: skipped, $SONIX has no USBAUDIO_ROUTES_OUTPUT of D487"
fi
# The headphones' own volume while the music is on a USB-C DAC (D487): Sonix's own btvolume.c on a made-up bus.
if grep -q USBAUDIO_ROUTES_OUTPUT "$SONIX/src/system/audio/usbaudio.h"; then
  gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -DLV_CONF_INCLUDE_SIMPLE=1 -I "$SONIX" -I "$SONIX/lvgl" \
    "$HERE/tools/bt-volume-test.c" -lpthread -o "$OUT/bt-volume-test" && "$OUT/bt-volume-test" > "$OUT/bt-volume-test.log" 2>&1 ||
    { grep -v "^btvolume:" "$OUT/bt-volume-test.log"; rc=1; }
  tail -1 "$OUT/bt-volume-test.log"
else
  echo "bt-volume-test: skipped, $SONIX has no USBAUDIO_ROUTES_OUTPUT of D487"
fi
# The end of a DSD file (D488): Sonix's own dsd.c on made files of every rate, with an even and an odd number of bytes.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$SONIX" "$HERE/tools/dsd-end-test.c" \
  "$SONIX/src/system/decode/dsd.c" -lpthread -o "$OUT/dsd-end-test" && "$OUT/dsd-end-test" "$OUT" > "$OUT/dsd-end-test.log" 2>&1 ||
  { cat "$OUT/dsd-end-test.log"; rc=1; }
tail -1 "$OUT/dsd-end-test.log"
# The headphone remote on unless it was turned off (D390), with Sonix's own headset.c and config.c.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/remote-default-test.c" \
  "$HERE/src/remote_default.c" "$SONIX/src/system/audio/headset.c" "$SONIX/src/system/core/config.c" -o "$OUT/remote-default-test" &&
  mkdir -p "$OUT/remote-default" && "$OUT/remote-default-test" "$OUT/remote-default" > "$OUT/remote-default-test.log" 2>&1 ||
  { cat "$OUT/remote-default-test.log"; rc=1; }
tail -1 "$OUT/remote-default-test.log"
# Gapless playback on unless it was turned off (D425), with Sonix's own config.c.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/gapless-default-test.c" \
  "$HERE/src/gapless_default.c" "$SONIX/src/system/core/config.c" -o "$OUT/gapless-default-test" &&
  mkdir -p "$OUT/gapless-default" && "$OUT/gapless-default-test" "$OUT/gapless-default" || rc=1
# PNGs of 16 bits a channel shrunk as they are read (D473): Sonix's own png_scaled.c, changed as Makefile.sonix changes it.
sed -f "$HERE/src/png_scaled_oasis.sed" "$SONIX/src/system/image/png_scaled.c" > "$OUT/png-scaled-oasis.c" &&
  gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$SONIX" -I "$SONIX/src/system/image" \
    "$HERE/tools/png-wide-test.c" "$OUT/png-scaled-oasis.c" -o "$OUT/png-wide-test" && "$OUT/png-wide-test" || rc=1
# How a new setup files the library (D431), on Sonix's own library.c and config.c and a made-up card.
[ -f "$OUT/sqlite3.o" ] || gcc -g -O1 -fsanitize=address,undefined -I "$SONIX" -c "$SONIX/src/system/db/sqlite3_impl.c" -o "$OUT/sqlite3.o"
gcc -std=gnu11 -g -O1 -Wall -Wextra -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/organize-start-test.c" \
  "$HERE/src/organize_start.c" "$SONIX/src/system/library/library.c" "$SONIX/src/system/core/utils.c" "$SONIX/src/system/core/config.c" \
  "$OUT/sqlite3.o" -lpthread -ldl -lm -o "$OUT/organize-start-test" && rm -rf "$OUT/organize-start" && mkdir -p "$OUT/organize-start" &&
  "$OUT/organize-start-test" "$OUT/organize-start" > "$OUT/organize-start-test.log" 2>&1 || { cat "$OUT/organize-start-test.log"; rc=1; }
tail -1 "$OUT/organize-start-test.log"
# Slow roll-off kept on the AP80 Pro Max (D387): Sonix's own filterhold.c and alsa-controls.c against a converter whose
# driver puts it back on Fast 100 ms into every stream. Only where the Sonix checkout has it (the fork's filter-hold).
if [ -f "$SONIX/src/system/audio/filterhold.c" ]; then
  gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$SONIX" "$HERE/tools/filter-hold-test.c" \
    "$SONIX/src/system/audio/filterhold.c" "$SONIX/src/system/audio/alsa-controls.c" -lasound -lpthread \
    -Wl,--wrap=snd_ctl_open,--wrap=snd_ctl_close,--wrap=snd_ctl_elem_write,--wrap=snd_pcm_state,--wrap=snd_pcm_name \
    -o "$OUT/filter-hold-test" && "$OUT/filter-hold-test" other > "$OUT/filter-hold-test.log" 2>&1 &&
    "$OUT/filter-hold-test" >> "$OUT/filter-hold-test.log" 2>&1 || { cat "$OUT/filter-hold-test.log"; rc=1; }
  tail -1 "$OUT/filter-hold-test.log"
else
  echo "filter-hold-test: skipped, $SONIX has no filterhold.c of D387"
fi
# A network's password and name as they were typed, quotes and backslashes too (D491): Sonix's own wifi.c, with the test as
# wpa_cli. Where the checkout escapes nothing (the fork's wifi-password).
if grep -q "Nothing inside is escaped" "$SONIX/src/system/net/wifi.c"; then
  gcc -std=gnu11 -D_GNU_SOURCE -g -O1 -Wall -Wextra -Werror -Wno-format-truncation -Wno-unused-function -fsanitize=address,undefined -I "$SONIX" \
    "$HERE/tools/wifi-password-test.c" -lpthread -o "$OUT/wifi-password-test" && rm -rf "$OUT/wifi-password" && mkdir -p "$OUT/wifi-password" &&
    "$OUT/wifi-password-test" "$OUT/wifi-password" > "$OUT/wifi-password-test.log" 2>&1 || { cat "$OUT/wifi-password-test.log"; rc=1; }
  tail -1 "$OUT/wifi-password-test.log"
else
  echo "wifi-password-test: skipped, $SONIX escapes a password's quotes (D491)"
fi
# Numbers in names ordered as numbers (D412): Sonix's own library.c on the SQLite its checkout carries, the stored key held
# against the order, and a library from before having its keys written again. Where the checkout has it (the fork's
# natural-order).
if grep -q LIBRARY_HAS_NUMBER_ORDER "$SONIX/src/system/library/library.h"; then
  [ -f "$OUT/sqlite3.o" ] || gcc -g -O1 -fsanitize=address,undefined -I "$SONIX" -c "$SONIX/src/system/db/sqlite3_impl.c" -o "$OUT/sqlite3.o"
  gcc -std=gnu11 -g -O1 -Wall -Wextra -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/number-order-test.c" \
    "$SONIX/src/system/library/library.c" "$SONIX/src/system/core/utils.c" "$OUT/sqlite3.o" -lpthread -ldl -lm -o "$OUT/number-order-test" &&
    rm -rf "$OUT/number-order" && mkdir -p "$OUT/number-order" &&
    "$OUT/number-order-test" "$OUT/number-order" > "$OUT/number-order-test.log" 2>&1 || { cat "$OUT/number-order-test.log"; rc=1; }
  grep OASIS_NUMBER_ORDER_TEST "$OUT/number-order-test.log"
else
  echo "number-order-test: skipped, $SONIX does not order numbers as numbers (D412)"
fi
# The engine's romaji and kana pad (D514), which build.py takes from vendor/: the same two files.
cmp -s "$SONIX/src/system/input/kana.c" "$HERE/vendor/src/system/input/kana.c" && cmp -s "$SONIX/src/system/input/kana.h" "$HERE/vendor/src/system/input/kana.h" &&
  echo "KANA_VENDOR_OK" || { echo "vendor/src/system/input/kana.c or kana.h is not the engine's"; rc=1; }
# Search finding katakana by hiragana and the other way round (D515): Sonix's own library.c again, its lists, their
# order and the key that tells two albums apart as they were. Where the checkout has it (the fork's kana-search).
if grep -q LIBRARY_HAS_KANA_SEARCH "$SONIX/src/system/library/library.h"; then
  [ -f "$OUT/sqlite3.o" ] || gcc -g -O1 -fsanitize=address,undefined -I "$SONIX" -c "$SONIX/src/system/db/sqlite3_impl.c" -o "$OUT/sqlite3.o"
  gcc -std=gnu11 -g -O1 -Wall -Wextra -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/kana-search-test.c" \
    "$SONIX/src/system/library/library.c" "$SONIX/src/system/core/utils.c" "$OUT/sqlite3.o" -lpthread -ldl -lm -o "$OUT/kana-search-test" &&
    rm -rf "$OUT/kana-search" && mkdir -p "$OUT/kana-search" &&
    "$OUT/kana-search-test" "$OUT/kana-search" > "$OUT/kana-search-test.log" 2>&1 || { cat "$OUT/kana-search-test.log"; rc=1; }
  grep OASIS_KANA_SEARCH_TEST "$OUT/kana-search-test.log"
else
  echo "kana-search-test: skipped, $SONIX does not match hiragana with katakana (D515)"
fi
# Chinese names by their pinyin (D498), the same way, on Sonix's library with Oasis's table of readings: on, off, and
# switched with a library open, closed and being scanned. Where the checkout has it (the fork's pinyin-order).
if grep -q LIBRARY_HAS_READINGS "$SONIX/src/system/library/library.h"; then
  [ -f "$OUT/sqlite3.o" ] || gcc -g -O1 -fsanitize=address,undefined -I "$SONIX" -c "$SONIX/src/system/db/sqlite3_impl.c" -o "$OUT/sqlite3.o"
  gcc -std=gnu11 -g -O1 -Wall -Wextra -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/pinyin-order-test.c" "$HERE/src/pinyin.c" \
    "$SONIX/src/system/library/library.c" "$SONIX/src/system/core/utils.c" "$OUT/sqlite3.o" -lpthread -ldl -lm -o "$OUT/pinyin-order-test" &&
    rm -rf "$OUT/pinyin-order" && mkdir -p "$OUT/pinyin-order" &&
    "$OUT/pinyin-order-test" "$OUT/pinyin-order" > "$OUT/pinyin-order-test.log" 2>&1 || { cat "$OUT/pinyin-order-test.log"; rc=1; }
  grep OASIS_PINYIN_ORDER_TEST "$OUT/pinyin-order-test.log"
else
  echo "pinyin-order-test: skipped, $SONIX does not order names by their reading (D498)"
fi
# A phone's stream read as bluealsa hands it over, aptX HD's 24 bits each in a 32-bit word (Sonix's btformat.h, D398).
if [ -f "$SONIX/src/system/bluetooth/btformat.h" ]; then
  gcc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$SONIX" "$HERE/tools/bt-format-test.c" \
    -o "$OUT/bt-format-test" && "$OUT/bt-format-test" || rc=1
else
  echo "bt-format-test: skipped, $SONIX has no btformat.h of D398"
fi
# AirPlay's covers, and AirPlay back after a network went (D495, D496): Sonix's own airplay.c and sysserver.c with a
# made-up sys_server and shairport on their sockets, each half in half a minute; and the cover made into the page's picture.
if grep -q AIRPLAY_COVER_PATH "$SONIX/src/system/remote/airplay.h"; then
  gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$SONIX" "$HERE/tools/airplay-returns-test.c" -lpthread \
    -o "$OUT/airplay-returns-test" && {
    for half in network cover; do
      ("$OUT/airplay-returns-test" "$OUT/airplay-$half" $half > "$OUT/airplay-$half.log" 2>&1 || echo "FAILED: airplay-returns-test $half" >> "$OUT/airplay-$half.log") &
    done
    wait
  } || rc=1
  for half in network cover; do
    tail -1 "$OUT/airplay-$half.log" | grep 'checks passed' || { cat "$OUT/airplay-$half.log"; rc=1; }
  done
else
  echo "airplay-returns-test: skipped, $SONIX keeps no cover from AirPlay (D496)"
fi
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -DLV_CONF_INCLUDE_SIMPLE=1 -I "$HERE/src" -I "$SONIX" -I "$SONIX/lvgl" \
  "$HERE/tools/phone-cover-test.c" "$HERE/src/phone_cover.c" -lpthread -o "$OUT/phone-cover-test" && "$OUT/phone-cover-test" || rc=1
# Bluetooth's radio put down when nothing uses it (bt_radio.c, D296), against a made-up rfkill switch and /proc.
gcc -std=c11 -D_DEFAULT_SOURCE -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/bt-radio-test.c" \
  "$HERE/src/bt_radio.c" -Wl,--wrap=fopen -o "$OUT/bt-radio-test" && "$OUT/bt-radio-test" "$OUT/bt-radio" || rc=1
# Receiving from a phone (D375, D376): Sonix's own bluetooth.c on a made-up bluez, with stand-ins for the daemons it
# starts. Only where the Sonix checkout says when the receiver is ready (the fork's bt-receiver-ready).
if grep -q BLUETOOTH_HAS_RECEIVER_STATE "$SONIX/src/system/bluetooth/bluetooth.h"; then
  gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -DLV_CONF_INCLUDE_SIMPLE=1 -DASK_BACK_MS=2500 '-DBT_STORAGE_DIR="bt-storage"' -I "$SONIX" \
    -I "$SONIX/lvgl" \
    "$HERE/tools/bt-receiver-test.c" "$SONIX/src/system/bluetooth/bluetooth.c" -lpthread \
    -Wl,--wrap=execv,--wrap=kill,--wrap=ioctl,--wrap=fopen,--wrap=mknod,--wrap=mkdir,--wrap=unlink,--wrap=socket,--wrap=bind -o "$OUT/bt-receiver-test" &&
    mkdir -p "$OUT/bt-receiver" && "$OUT/bt-receiver-test" "$OUT/bt-receiver" > "$OUT/bt-receiver-test.log" 2> "$OUT/bt-receiver-test.err" ||
    { cat "$OUT/bt-receiver-test.log"; tail -40 "$OUT/bt-receiver-test.err"; rc=1; }
  tail -1 "$OUT/bt-receiver-test.log"
else
  echo "bt-receiver-test: skipped, $SONIX does not say when the receiver is ready (D375)"
fi
# The last start's log kept on the card (log_card.c, D299).
gcc -std=c11 -D_DEFAULT_SOURCE -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/log-card-test.c" \
  "$HERE/src/log_card.c" -o "$OUT/log-card-test" && "$OUT/log-card-test" "$OUT/log-card" || rc=1
# What the power chip says of the last power-off and power-on, in words (power_reason.c, D386).
gcc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/power-reason-test.c" \
  "$HERE/src/power_reason.c" -o "$OUT/power-reason-test" && "$OUT/power-reason-test" || rc=1
# The look a card is owed, kept on it across restarts (look_owed.c, D325).
gcc -std=c11 -D_DEFAULT_SOURCE -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/look-owed-test.c" \
  "$HERE/src/look_owed.c" -o "$OUT/look-owed-test" && "$OUT/look-owed-test" "$OUT/look-owed" > "$OUT/look-owed-test.log" 2>&1 ||
  { cat "$OUT/look-owed-test.log"; rc=1; }
tail -1 "$OUT/look-owed-test.log"
# ADB's gadget off the controller while the port is quiet, for USB audio out (usb_release.c, D317), against a made-up
# configfs and /sys/class/udc.
gcc -std=c11 -D_DEFAULT_SOURCE -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" "$HERE/tools/usb-release-test.c" \
  "$HERE/src/usb_release.c" -o "$OUT/usb-release-test" && "$OUT/usb-release-test" "$OUT/usb-release" > "$OUT/usb-release-test.log" 2>&1 ||
  { cat "$OUT/usb-release-test.log"; rc=1; }
# Software update's signed file (D107, D315): its form, Ed25519 by Monocypher against RFC 8032, files signed by
# tools/update_file.py through OpenSSL, what installs and what is refused, and the M1 Plus's install on its card; then
# the M1 Plus's run-oasis.sh, falling back after failed starts; and no release built without the production key.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -DOASIS_SONIX -DOASIS_UPDATE_TEST -I "$HERE/src" \
  -I "$HERE/vendor/monocypher" "$HERE/tools/update-test.c" "$HERE/src/update.c" "$HERE/vendor/monocypher/monocypher.c" \
  "$HERE/vendor/monocypher/monocypher-ed25519.c" -Wl,--wrap=fread,--wrap=open,--wrap=write,--wrap=fsync,--wrap=close,--wrap=rename -o "$OUT/update-test" && rm -rf "$OUT/update" &&
  "$OUT/update-test" "$OUT/update" "$HERE/tools/update_file.py" > "$OUT/update-test.log" 2>&1 || { cat "$OUT/update-test.log"; rc=1; }
grep -E "^note|OASIS_UPDATE_TEST" "$OUT/update-test.log"
# The firmware's feed, made and signed on the PC (D330, Task 4): what it says, what it refuses, and withdrawing a
# release. It makes its own keys and its own git repository, so it needs neither the build PC's key nor a built Oasis.
rm -rf "$OUT/firmware-feed" &&
  python3 "$HERE/tools/firmware_feed_test.py" "$OUT/firmware-feed" > "$OUT/firmware-feed-test.log" 2>&1 ||
  { cat "$OUT/firmware-feed-test.log"; rc=1; }
tail -1 "$OUT/firmware-feed-test.log"
# The firmware's feed as the player reads it (D336, docs/FIRMWARE-UPDATES-ONLINE.md Task 1): signed by a key it trusts,
# judged as Windows' reader judges it, never an older one again; and the feed firmware_feed.py --trial makes, taken.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -DOASIS_UPDATE_TEST -I "$HERE/src" -I "$HERE/vendor/monocypher" \
  "$HERE/tools/update-feed-test.c" "$HERE/src/update_feed.c" "$HERE/src/ws_json.c" "$HERE/vendor/monocypher/monocypher.c" \
  "$HERE/vendor/monocypher/monocypher-ed25519.c" -o "$OUT/update-feed-test" && rm -rf "$OUT/update-feed" &&
  "$OUT/update-feed-test" "$OUT/update-feed" "$HERE/tools" > "$OUT/update-feed-test.log" 2>&1 || { cat "$OUT/update-feed-test.log"; rc=1; }
tail -1 "$OUT/update-feed-test.log"
# The player's update downloaded by ranges into .oasis/firmware (D336, Task 2), from a stand-in that is cut off, stops,
# refuses ranges and answers wrongly: never a file under its own name until whole and judged by update.c.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -DOASIS_SONIX -DOASIS_UPDATE_TEST \
  -I "$HERE/src" -I "$SONIX" -I "$HERE/vendor/monocypher" "$HERE/tools/update-fetch-test.c" "$HERE/src/update_fetch.c" "$HERE/src/update.c" \
  "$SONIX/src/system/core/sha256.c" "$HERE/vendor/monocypher/monocypher.c" "$HERE/vendor/monocypher/monocypher-ed25519.c" \
  -o "$OUT/update-fetch-test" && rm -rf "$OUT/update-fetch" &&
  "$OUT/update-fetch-test" "$OUT/update-fetch" > "$OUT/update-fetch-test.log" 2>&1 || { cat "$OUT/update-fetch-test.log"; rc=1; }
tail -1 "$OUT/update-fetch-test.log"
# When the player checks and downloads by itself (D336 to D339, Task 4): once a day while Wi-Fi is joined, as the Over
# Wi-Fi setting says; the clock, the battery, a feed that's gone or older; and the card taken back from the thread.
gcc -std=gnu11 -g -O1 -pthread -Wall -Wextra -Werror -fsanitize=address,undefined -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -DOASIS_SONIX -DOASIS_UPDATE_TEST \
  -I "$HERE/src" -I "$SONIX" -I "$HERE/vendor/monocypher" "$HERE/tools/update-online-test.c" "$HERE/src/update_online.c" \
  "$HERE/src/update_fetch.c" "$HERE/src/update_feed.c" "$HERE/src/update.c" "$HERE/src/ws_json.c" "$SONIX/src/system/core/sha256.c" \
  "$HERE/vendor/monocypher/monocypher.c" "$HERE/vendor/monocypher/monocypher-ed25519.c" -o "$OUT/update-online-test" &&
  rm -rf "$OUT/update-online" && "$OUT/update-online-test" "$OUT/update-online" > "$OUT/update-online-test.log" 2>&1 ||
  { cat "$OUT/update-online-test.log"; rc=1; }
tail -1 "$OUT/update-online-test.log"
# The same through Sonix's own HTTP client against a stand-in on 127.0.0.1 (Task 5), and the certificate list compiled
# in being Mozilla's file byte for byte (D337).
bash "$HERE/tools/update-online-http-test.sh" "$SONIX" "$OUT" > "$OUT/update-online-http-test.log" 2>&1 ||
  { cat "$OUT/update-online-http-test.log"; rc=1; }
tail -1 "$OUT/update-online-http-test.log"
python3 "$HERE/tools/cacert_gen.py" --check || rc=1
bash "$HERE/tools/m1plus-run-test.sh" > "$OUT/m1plus-run-test.log" 2>&1 || { cat "$OUT/m1plus-run-test.log"; rc=1; }
tail -1 "$OUT/m1plus-run-test.log"
# The M1 Plus's launcher with Oasis in the image (D331): what each power-on starts.
bash "$HERE/tools/m1plus-launch-test.sh" > "$OUT/m1plus-launch-test.log" 2>&1 || { cat "$OUT/m1plus-launch-test.log"; rc=1; }
tail -1 "$OUT/m1plus-launch-test.log"
if command -v mksquashfs > /dev/null && [ "$(id -u)" = 0 ]; then
  bash "$HERE/tools/m1plus-way-back-test.sh" > "$OUT/m1plus-way-back-test.log" 2>&1 || { cat "$OUT/m1plus-way-back-test.log"; rc=1; }
  tail -1 "$OUT/m1plus-way-back-test.log"
else
  echo "m1plus-way-back-test.sh: not run, it needs root and squashfs-tools"
fi
# The keys each build trusts: a release the production key alone, a development build it and the development key; and
# the same header with the production key taken out does not compile for a release.
if printf '#include "update_keys.h"\n_Static_assert(OASIS_UPDATE_KEY_COUNT == 1, "release");\n' |
     gcc -std=c11 -DOASIS_RELEASE=1 -I "$HERE/src" -fsyntax-only -x c - &&
   printf '#include "update_keys.h"\n_Static_assert(OASIS_UPDATE_KEY_COUNT == 2, "development");\n' |
     gcc -std=c11 -DOASIS_RELEASE=0 -I "$HERE/src" -fsyntax-only -x c -; then
  echo "update_keys.h: a release trusts the production key alone, a development build both"
else
  echo "update_keys.h: the wrong keys trusted"; rc=1
fi
mkdir -p "$OUT/no-production-key" && cp "$HERE/src/version.h" "$OUT/no-production-key/" &&
  sed '/^#define OASIS_PRODUCTION_KEY/,/}$/d' "$HERE/src/update_keys.h" > "$OUT/no-production-key/update_keys.h"
if echo '#include "update_keys.h"' | gcc -DOASIS_RELEASE=1 -I "$OUT/no-production-key" -fsyntax-only -x c - 2> /dev/null; then
  echo "a release build compiled with no production key"; rc=1
else
  echo "update_keys.h: no release without the production key"
fi
# What the library keeps by a song's path following Files' moves and deletes (D229, paths_follow.c), on the SQLite
# Sonix's checkout carries, with names that are not ASCII.
[ -f "$OUT/sqlite3.o" ] || gcc -g -O1 -fsanitize=address,undefined -I "$SONIX" -c "$SONIX/src/system/db/sqlite3_impl.c" -o "$OUT/sqlite3.o"
gcc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" "$HERE/tools/paths-follow-test.c" \
  "$HERE/src/paths_follow.c" "$OUT/sqlite3.o" -lpthread -ldl -lm -o "$OUT/paths-follow-test" &&
  "$OUT/paths-follow-test" > "$OUT/paths-follow-test.log" 2>&1 || { cat "$OUT/paths-follow-test.log"; rc=1; }
tail -1 "$OUT/paths-follow-test.log"
# A card from a player that mounts it somewhere else (D329, card_paths.c): its library, books and lists made this
# player's, and a card that was doubled put right.
gcc -std=c11 -D_DEFAULT_SOURCE -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" \
  "$HERE/tools/card-paths-test.c" "$HERE/src/card_paths.c" "$OUT/sqlite3.o" -lpthread -ldl -lm -o "$OUT/card-paths-test" &&
  "$OUT/card-paths-test" "$OUT/card-paths" > "$OUT/card-paths-test.log" 2>&1 || { cat "$OUT/card-paths-test.log"; rc=1; }
tail -1 "$OUT/card-paths-test.log"
# Wi-Fi sync's player end (D297): sync-spec/WIFI.md's test values, RFC 5869, the mDNS answers, and a computer written in
# C against the service on 127.0.0.1, with the PC's libcrypto opened as the players open theirs.
gcc -std=c11 -D_GNU_SOURCE -g -O1 -Wall -Wextra -Werror -Wno-format-truncation -fsanitize=address,undefined -I "$HERE/src" \
  "$HERE/tools/wifi-sync-test.c" "$HERE/src/wifi_sync.c" "$HERE/src/wifi_sync_crypto.c" "$HERE/src/wifi_sync_mdns.c" "$HERE/src/ws_json.c" "$HERE/src/backup.c" "$HERE/src/card_layout.c" \
  -ldl -lpthread -Wl,--wrap=lstat,--wrap=fsync -o "$OUT/wifi-sync-test" && rm -rf "$OUT/wifi-sync" && mkdir -p "$OUT/wifi-sync" &&
  "$OUT/wifi-sync-test" "$OUT/wifi-sync" "$HERE/tools/fixtures/named-backup-r1" > "$OUT/wifi-sync-test.log" 2>&1 || { cat "$OUT/wifi-sync-test.log"; rc=1; }
tail -1 "$OUT/wifi-sync-test.log"
# A shared library's listener (D327): SHARING.md's test values, libraries found by mDNS, and a stand-in library of 40,000
# tracks on 127.0.0.1.
gcc -std=c11 -D_GNU_SOURCE -g -O1 -Wall -Wextra -Werror -Wno-format-truncation -fsanitize=address,undefined -I "$HERE/src" \
  "$HERE/tools/shared-library-test.c" "$HERE/src/shared_library.c" "$HERE/src/shared_link.c" "$HERE/src/shared_find.c" \
  "$HERE/src/wifi_sync_crypto.c" "$HERE/src/ws_json.c" -ldl -lpthread -o "$OUT/shared-library-test" && rm -rf "$OUT/shared" &&
  mkdir -p "$OUT/shared" && "$OUT/shared-library-test" "$OUT/shared" > "$OUT/shared-library-test.log" 2>&1 ||
  { cat "$OUT/shared-library-test.log"; rc=1; }
tail -1 "$OUT/shared-library-test.log"
# Music from a second card (D411): Sonix's scan of two cards, and the entries of one that is out set aside.
if grep -q LIBRARY_HAS_SECOND_ROOT "$SONIX/src/system/library/library.h"; then
  gcc -std=c11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I "$HERE/src" -I "$SONIX" -c "$HERE/src/second_card.c" \
    -o "$OUT/second_card.o" &&
  gcc -std=gnu11 -D_FILE_OFFSET_BITS=64 -g -O1 -Wall -Wextra -Wno-format-truncation -fsanitize=address,undefined -I "$HERE/src" \
    -I "$SONIX" "$HERE/tools/second-card-test.c" "$OUT/second_card.o" "$SONIX/src/system/library/library.c" \
    "$SONIX/src/system/library/cue.c" "$SONIX/src/system/library/playlists.c" "$SONIX/src/system/core/config.c" "$OUT/sqlite3.o" \
    -lpthread -ldl -lm -o "$OUT/second-card-test" && rm -rf "$OUT/second-card" && mkdir -p "$OUT/second-card" &&
    "$OUT/second-card-test" "$OUT/second-card" > "$OUT/second-card-test.log" 2>&1 || { cat "$OUT/second-card-test.log"; rc=1; }
  tail -1 "$OUT/second-card-test.log"
else
  echo "second-card-test: skipped, $SONIX scans one card (D411)"
fi
# Wi-Fi transfer's server without its 30 seconds, and what cut-off uploads leave on the card (D480): a made-up program and
# SonixOS's own lifted, ones that are not quite it refused, and which names at the card's root go.
if [ -f "$SONIX/src/system/net/transferserver.c" ]; then
  gcc -std=gnu11 -D_GNU_SOURCE -g -O1 -Wall -Wextra -Werror -Wno-format-truncation -fsanitize=address,undefined -I "$SONIX" \
    "$HERE/tools/transfer-server-test.c" "$SONIX/src/system/net/transferserver.c" -o "$OUT/transfer-server-test" &&
    rm -rf "$OUT/transfer-server" && "$OUT/transfer-server-test" "$OUT/transfer-server" \
      "$SONIX"/../sonix-packer/assets/{R1,R3PII,RS2II}/usr/bin/thttpd > "$OUT/transfer-server-test.log" 2>&1 ||
    { cat "$OUT/transfer-server-test.log"; rc=1; }
  tail -1 "$OUT/transfer-server-test.log"
else
  echo "transfer-server-test: skipped, $SONIX runs the firmware's server as it is (D480)"
fi
# Music picked on the player, the files on the card (D327): what is chosen and what is on the card read, the picks file
# written and taken in by a computer written as sync-spec's README has it, with the picks-* cases' inputs.
gcc -std=c11 -D_GNU_SOURCE -g -O1 -Wall -Wextra -Werror -Wno-format-truncation -fsanitize=address,undefined -I "$HERE/src" \
  "$HERE/tools/picks-test.c" "$HERE/src/picks.c" "$HERE/src/ws_json.c" -o "$OUT/picks-test" && rm -rf "$OUT/picks" &&
  mkdir -p "$OUT/picks" && "$OUT/picks-test" "$OUT/picks" > "$OUT/picks-test.log" 2>&1 || { cat "$OUT/picks-test.log"; rc=1; }
tail -1 "$OUT/picks-test.log"
# The last sync, however it was done (D462): the computer's record on a made-up card in each state, whole, cut short and
# not to be trusted; whose it was, by the marks Wi-Fi syncs leave and whether the card was lent; and the player's own file.
gcc -std=c11 -D_GNU_SOURCE -g -O1 -Wall -Wextra -Werror -Wno-format-truncation -fsanitize=address,undefined -I "$HERE/src" \
  "$HERE/tools/last-sync-test.c" "$HERE/src/last_sync.c" "$HERE/src/ws_json.c" -lpthread -o "$OUT/last-sync-test" && rm -rf "$OUT/last-sync" &&
  mkdir -p "$OUT/last-sync" && "$OUT/last-sync-test" "$OUT/last-sync" > "$OUT/last-sync-test.log" 2>&1 || { cat "$OUT/last-sync-test.log"; rc=1; }
tail -1 "$OUT/last-sync-test.log"
echo "asan-check exit: $rc"
exit $rc
