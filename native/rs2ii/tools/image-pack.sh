#!/bin/bash
# An image with Oasis in it (docs/OASIS-IN-IMAGE-PLAN.md), from a clone of the Sonix repo on its
# oasis-in-image branch, holding the sonix_player, sonix_launch and rs2ii_original.upt the last image
# was made with: tools/image-pack.sh SONIX_CLONE. The same SonixOS, so the program is not built again;
# touched, as the image's build stamp is the time on it. Oasis's program is the one session.py checks.
set -e
HERE="$(cd "$(dirname "$0")/.." && pwd)"
CLONE="$1"
[ -d "$CLONE/sonix-packer" ] || { echo "usage: $0 SONIX_CLONE"; exit 2; }
BIN="$HERE/build/sonix/oasis-ui"
[ -x "$BIN" ] || [ -f "$BIN" ] || { echo "build Oasis first"; exit 2; }
PACK="$CLONE/sonix-packer"
if grep -l $'\r' "$HERE/alone.sh" "$PACK/assets/RS2II/usr/bin/sonix_player.sh" "$PACK/sonix_firmware_packer.sh" 2>/dev/null; then
	echo "a script has carriage returns"; exit 1
fi
mkdir -p "$PACK/oasis"
cp -f "$BIN" "$PACK/oasis/oasis-ui"
cp -f "$HERE/alone.sh" "$PACK/oasis/alone.sh"
touch "$PACK/sonix_player"
cd "$PACK"
rm -f rs2ii.upt
./sonix_firmware_packer.sh > "$CLONE/pack.log" 2>&1 || { tail -n 30 "$CLONE/pack.log"; exit 1; }
sed 's/\x1b\[[0-9;]*m//g' "$CLONE/pack.log" | grep -E 'usr/oasis|rootfs.squashfs:|build_version|WARN|warning' | cut -c1-120
ls -l rs2ii.upt | awk '{print $5, "bytes"}'
md5sum rs2ii.upt | cut -c1-32
sha256sum "$PACK/oasis/oasis-ui" | cut -c1-8
