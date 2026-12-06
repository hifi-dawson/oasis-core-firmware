#!/bin/bash
# The R3 Pro II's image with Oasis in it (D241), as the R1's (D166): SonixOS 1.3.0 as the user's R3 Pro II runs it
# (from-unit.sh makes that image from the unit's own partitions where SonixOS's r3proii.upt is not at hand), with
# Oasis put in /usr/oasis, oasis_boot_key in /usr/bin, this folder's sonix_player.sh for the boot
# choice, its S91adb_always for ADB from boot, the boot screen (D270), and strace and btmon taken out for room. Nothing
# else changes: the kernel is carried across
# as it is, and the system image is unpacked, changed and packed again with the Sonix packer's own
# options and chunks (its write_chunks), so it can be compared file by file with the one it came from.
#
#   image-r3proii/make-image.sh [--oasis-only] SOURCE.upt OUT.upt
#
# --oasis-only (D295) makes the R3 Pro II's image with no SonixOS, as the R1's (D294) and the RS2 II's image 9
# (D134): sonix_player, usr/resource/sonix/gui and fonts/ebook go, and this folder's sonix_player-oasis-only.sh is
# the boot script (no SonixOS to fall back to: a rest for the PC's tools, and a stop after six failed starts). What
# the system layer compiled into Oasis reads stays: sonix_launch, components, language and fonts.
#
# Oasis's program is the one session.py checks (build/sonix/oasis-ui), and it must have passed
# session.py check on the R3 Pro II. Run in WSL, as root, with 7z, squashfs-tools and genisoimage.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
ONLY=0
if [ "${1:-}" = --oasis-only ]; then
	ONLY=1
	shift
fi
SRC="${1:?usage: $0 [--oasis-only] SOURCE.upt OUT.upt}"
OUT="${2:?usage: $0 [--oasis-only] SOURCE.upt OUT.upt}"
BIN="$HERE/build/sonix/oasis-ui"
CROSS="${CROSS:-/root/sonix-rs2ii/sonix-player/rockbox-toolchain/bin/mipsel-rockbox-linux-gnu-}"
PARTITION=47185920 # mtd2, the R3 Pro II's system partition (/proc/mtd: 02d00000)
die() { echo "make-image: $*" >&2; exit 1; }

[ -f "$SRC" ] || die "no $SRC"
[ -f "$BIN" ] || die "build Oasis first: $BIN"
DIGEST="$(sha256sum "$BIN" | cut -d' ' -f1)"
python3 - "$HERE/evidence" "$DIGEST" <<'EOF' || die "this build has not passed session.py check on the R3 Pro II"
import glob, json, sys
ok = any((r := json.load(open(p))).get('passed') and r.get('cleanup_confirmed') and r.get('sha256') == sys.argv[2]
         and r.get('player') == 'R3PROII' for p in glob.glob(sys.argv[1] + '/sonix-check-*.json'))
sys.exit(0 if ok else 1)
EOF
if grep -l $'\r' "$HERE/alone.sh" "$HERE"/image-r3proii/{sonix_player.sh,sonix_player-oasis-only.sh} "$HERE"/image-r1/{S91adb_always,adb-serial.sh,oasis_adb_serial,oasis_boot_key.c}; then
	die "a script has carriage returns"
fi

W="$(mktemp -d /root/oasis-build/r3proii-image.XXXXXX)"
trap 'rm -rf "$W"' EXIT
7z x -y -o"$W/iso" "$SRC" > /dev/null
OTA="$W/iso/ota_v0" # SonixOS's images carry no ota_compatibility.in: which player is read from the system below
[ -f "$OTA/ota_update.in" ] || die "$SRC is not an update image"
# The recovery copies these two first (local_ota_update.sh) and stops without them, before it writes anything.
grep -qx 'current_version=0' "$W/iso/ota_config.in" 2>/dev/null || die "$SRC has no ota_config.in saying current_version=0"
[ -f "$OTA/ota_v0.ok" ] || die "$SRC has no ota_v0/ota_v0.ok"
ROOT_MD5="$(grep -A 3 'img_name=rootfs.squashfs' "$OTA/ota_update.in" | grep img_md5 | cut -d= -f2 | tr -d '\r ')"
X_SIZE="$(grep -A 3 'img_name=xImage' "$OTA/ota_update.in" | grep img_size | cut -d= -f2 | tr -d '\r ')"
X_MD5="$(grep -A 3 'img_name=xImage' "$OTA/ota_update.in" | grep img_md5 | cut -d= -f2 | tr -d '\r ')"
[ -n "$ROOT_MD5" ] && [ -n "$X_SIZE" ] && [ -n "$X_MD5" ] || die "cannot read ota_update.in"
cat $(ls "$OTA"/rootfs.squashfs.* | sort) > "$W/rootfs.old"
[ "$(md5sum < "$W/rootfs.old" | cut -d' ' -f1)" = "$ROOT_MD5" ] || die "the system image's chunks do not make up its sum"
unsquashfs -q -d "$W/root" "$W/rootfs.old" > /dev/null
R="$W/root"
grep -q '"device-name": "HiBy R3 Pro II"' "$R/usr/resource/sonix/components/system-info.json" || die "not the R3 Pro II's system"
[ -f "$R/usr/resource/sonix/fonts/default.otf" ] && [ -f "$R/usr/resource/sonix/fonts/bold.otf" ] ||
	die "the fonts Oasis links to are not in the image"
[ -x "$R/usr/bin/sonix_launch" ] || die "no sonix_launch in the image"

# Oasis: its program and alone.sh, and its fonts by a link to the ones already there.
mkdir -p "$R/usr/oasis"
cp -f "$BIN" "$HERE/alone.sh" "$R/usr/oasis/"
ln -sfn /usr/resource/sonix/fonts "$R/usr/oasis/fonts"
chmod 755 "$R/usr/oasis" "$R/usr/oasis/oasis-ui" "$R/usr/oasis/alone.sh"
# Volume down held at power-on: SonixOS. The R1's oasis_boot_key.c as it is: the same key code on the same
# "jz adc keyboard", at 1115 mV here, outside the loader's 1600 to 1800 mV (D241).
"${CROSS}gcc" -Os -Wall -Wextra -march=mips32r2 -mno-abicalls -fno-pic -G0 -static -nostdlib -ffreestanding \
	-fno-builtin -fno-tree-loop-distribute-patterns -fno-stack-protector -fno-asynchronous-unwind-tables \
	-Wl,-e,__start -o "$R/usr/bin/oasis_boot_key" "$HERE/image-r1/oasis_boot_key.c"
"${CROSS}strip" "$R/usr/bin/oasis_boot_key"
chmod 755 "$R/usr/bin/oasis_boot_key"
# ADB from boot: on this firmware only the player's own setting starts it, and Oasis starts instead.
[ -x "$R/etc/init.d/T90adb" ] || die "no T90adb in the image to start ADB with"
cp -f "$HERE/image-r1/S91adb_always" "$R/etc/init.d/S91adb_always"
chmod 755 "$R/etc/init.d/S91adb_always"
# Its serial there: this unit's own, where the firmware gives every player the same one (D322).
bash "$HERE/image-r1/adb-serial.sh" "$R"
# The boot choice, or with no SonixOS Oasis alone (D295).
if [ $ONLY = 1 ]; then
	cp -f "$HERE/image-r3proii/sonix_player-oasis-only.sh" "$R/usr/bin/sonix_player.sh"
else
	cp -f "$HERE/image-r3proii/sonix_player.sh" "$R/usr/bin/sonix_player.sh"
fi
chmod 755 "$R/usr/bin/sonix_player.sh"
# SonixOS out (D295): Oasis Core is the interface. What stays under usr/resource/sonix is what the system
# layer compiled into Oasis reads: components, language and fonts.
if [ $ONLY = 1 ]; then
	rm -f "$R/usr/bin/sonix_player"
	rm -rf "$R/usr/resource/sonix/gui" "$R/usr/resource/sonix/fonts/ebook"
	[ ! -e "$R/usr/bin/sonix_player" ] && [ ! -e "$R/usr/resource/sonix/gui" ] && [ ! -e "$R/usr/resource/sonix/fonts/ebook" ] ||
		die "SonixOS did not all come out"
	[ -x "$R/usr/bin/sonix_launch" ] && [ -f "$R/usr/resource/sonix/components/system-info.json" ] &&
		[ -d "$R/usr/resource/sonix/language" ] || die "what Oasis's system layer reads went too"
fi
# Room: debugging tools nothing in SonixOS, its scripts or Oasis runs.
rm -f "$R/usr/bin/strace" "$R/usr/bin/btmon"
# The boot screen (D270), in place of every theme's logo.
python3 "$HERE/tools/boot-screen.py" image "$R" 480x720 etc/boot-logo

mksquashfs "$R" "$W/rootfs.squashfs" -comp lzo -all-root > /dev/null
SIZE="$(stat -c %s "$W/rootfs.squashfs")"
[ "$SIZE" -le "$PARTITION" ] || die "the system image is $SIZE bytes, over the partition's $PARTITION"
SUM="$(md5sum < "$W/rootfs.squashfs" | cut -d' ' -f1)"

# The packer's write_chunks: 512 KiB chunks named NAME.NNNN.<md5 of the chunk before, the first after
# the whole image>, and ota_md5_NAME.<md5 of the whole image> listing each chunk's md5 in order.
rm -f "$OTA"/rootfs.squashfs.* "$OTA"/ota_md5_rootfs.squashfs.*
split -b 524288 -a 4 "$W/rootfs.squashfs" "$OTA/temp_chunk_"
list="$OTA/ota_md5_rootfs.squashfs.$SUM"
: > "$list"
count=0
current="$SUM"
for f in "$OTA"/temp_chunk_*; do
	chunk="$OTA/rootfs.squashfs.$(printf %04d $count).$current"
	mv "$f" "$chunk"
	current="$(md5sum < "$chunk" | cut -d' ' -f1)"
	echo "$current" >> "$list"
	count=$((count + 1))
done
cat > "$OTA/ota_update.in" <<EOF
ota_version=0

img_type=kernel
img_name=xImage
img_size=$X_SIZE
img_md5=$X_MD5

img_type=rootfs
img_name=rootfs.squashfs
img_size=$SIZE
img_md5=$SUM
EOF

rm -f "$OUT"
genisoimage -o "$OUT" -J -r "$W/iso" > /dev/null 2>&1
[ -f "$OUT" ] || die "the image was not written"
echo "oasis-ui ${DIGEST:0:8}$([ $ONLY = 1 ] && echo ', no SonixOS'); system image $SIZE bytes of $PARTITION, $count chunks, md5 $SUM"
echo "$(stat -c %s "$OUT") bytes, md5 $(md5sum < "$OUT" | cut -d' ' -f1): $OUT"
