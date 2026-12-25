#!/bin/bash
# Wi-Fi transfer started and stopped on the PC with Sonix's own wifitransfer.c (D480): which server it runs, and what is
# left on the card (transfer-server-e2e.c). As root, in Linux: it is given mounts and processes of its own, with SonixOS's
# thttpd at /usr/bin/thttpd over a copy of /usr that goes when it ends. Nothing of the machine's own is written.
#
#   tools/transfer-server-e2e.sh SONIX_PLAYER_DIR OUT_DIR
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
SONIX=$(cd "$1" && pwd)
mkdir -p "$2"
OUT=$(cd "$2" && pwd)
case $OUT/ in /tmp/*) echo "transfer-server-e2e: OUT_DIR cannot be in /tmp, which the test has its own of"; exit 2 ;; esac
THTTPD=${THTTPD:-$SONIX/../sonix-packer/assets/R1/usr/bin/thttpd}
SERVER=
[ ! -f "$SONIX/src/system/net/transferserver.c" ] || SERVER=$SONIX/src/system/net/transferserver.c
gcc -std=gnu11 -g -O1 -Wall -Wextra -Wno-format-truncation -fsanitize=address,undefined -Dexecv=e2e_execv -I "$SONIX" \
  "$HERE/tools/transfer-server-e2e.c" "$SONIX/src/system/net/wifitransfer.c" $SERVER -lpthread -o "$OUT/transfer-server-e2e"
rm -rf "$OUT/transfer-e2e"
mkdir -p "$OUT/transfer-e2e"/{upper,work,run}
export OUT THTTPD
unshare -mpf --propagation private --mount-proc bash -euc '
  W=$OUT/transfer-e2e
  mount -t overlay overlay -o "lowerdir=/usr,upperdir=$W/upper,workdir=$W/work" /usr
  mkdir -p /usr/share/web/cgi-bin
  cp "$THTTPD" /usr/bin/thttpd
  chmod 755 /usr/bin/thttpd
  rm -f /usr/bin/cgic_disable /usr/bin/udp_server
  mkdir "$W/tmp"
  mount --bind "$W/tmp" /tmp
  ASAN_OPTIONS=detect_leaks=0 timeout 50 "$OUT/transfer-server-e2e" "$W/run"'
