#!/bin/bash
# The player's update over Wi-Fi through Sonix's own HTTP client, on the PC (D336, D337; docs/FIRMWARE-UPDATES-ONLINE.md
# Task 5): update_online.c and update_online_http.c with net/http.c, net/tls.c and core/config.c as the player builds them,
# against tools/range-server.py on 127.0.0.1: a download cut off part-way and taken up again, a feed that isn't there,
# and nothing listening. Plain HTTP, which only a development build takes; HTTPS itself is tried on a player.
#
#   tools/update-online-http-test.sh [SONIX_PLAYER_DIR] [OUT_DIR]
set -u
HERE=$(cd "$(dirname "$0")/.." && pwd)
SONIX=${1:-/root/oasis-build/sonix/sonix-player}
OUT=${2:-/root/oasis-build/asan}
S=$SONIX/src/system
mkdir -p "$OUT"
rm -f "$OUT/update-online-http-test"
gcc -std=gnu11 -g -O1 -pthread -Wall -fsanitize=address,undefined -DOASIS_SONIX -DOASIS_UPDATE_TEST -I "$HERE/src" -I "$SONIX" \
  -I "$HERE/vendor/monocypher" "$HERE/tools/update-online-http-test.c" "$HERE/src/update_online.c" "$HERE/src/update_online_http.c" \
  "$HERE/src/update_fetch.c" "$HERE/src/update_feed.c" "$HERE/src/update.c" "$HERE/src/ws_json.c" "$S/net/http.c" "$S/net/tls.c" \
  "$S/core/config.c" "$S/core/sha256.c" "$HERE/vendor/monocypher/monocypher.c" "$HERE/vendor/monocypher/monocypher-ed25519.c" -ldl \
  -o "$OUT/update-online-http-test" || exit 1
rm -rf "$OUT/update-online-http" && mkdir -p "$OUT/update-online-http/www"
PORT=$((18000 + $$ % 2000))
python3 -I "$HERE/tools/range-server.py" "$OUT/update-online-http/www" "$PORT" 2> "$OUT/update-online-http/server.log" &
SERVER=$!
for _ in $(seq 50); do (echo > "/dev/tcp/127.0.0.1/$PORT") 2> /dev/null && break; sleep 0.1; done
"$OUT/update-online-http-test" "$OUT/update-online-http" "$PORT"
rc=$?
kill "$SERVER" 2> /dev/null
wait "$SERVER" 2> /dev/null
exit $rc
