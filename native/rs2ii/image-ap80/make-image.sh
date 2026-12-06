#!/bin/bash
# The AP80 Pro Max's image with the choice of Oasis (oasis-core's D186): Hidizs' own ap80max.upt, HiBy OS 1.2, with
# this folder's hiby_player.sh in place of HiBy's, oasis_boot_key in /usr/bin and the boot screen (D270). Nothing else changes: the kernel is
# carried across as it is, and the system image is unpacked, changed and packed again with the stock image's own
# compression and Hidizs' chunks (as the Sonix packer's write_chunks), so it can be compared file by file with the
# one it came from. Oasis is not in it: there is no room beside HiBy in the system partition (6.7 MB free; Oasis and
# its two fonts take 18 MB), so session.py install puts it in the player's own storage, where the boot script looks.
#
#   image-ap80/make-image.sh SOURCE.upt OUT.upt
#
# Run in WSL, as root, with 7z, squashfs-tools and genisoimage.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
SRC="${1:?usage: $0 SOURCE.upt OUT.upt}"
OUT="${2:?usage: $0 SOURCE.upt OUT.upt}"
CROSS="${CROSS:-/root/sonix-rs2ii/sonix-player/rockbox-toolchain/bin/mipsel-rockbox-linux-gnu-}"
PARTITION=47185920 # mtd2, the AP80's system partition, as the R1's
STOCK_MD5=c863aa7210a16d52369e2d225f6019d2 # Hidizs' ap80max.upt, HiBy OS 1.2, the one the user's AP80 runs
die() { echo "make-image: $*" >&2; exit 1; }

[ -f "$SRC" ] || die "no $SRC"
[ "$(md5sum < "$SRC" | cut -d' ' -f1)" = "$STOCK_MD5" ] || die "$SRC is not Hidizs' ap80max.upt 1.2"
if grep -l $'\r' "$HERE"/image-ap80/{hiby_player.sh,ap80-boot.sh,oasis_boot_key.c}; then
	die "a script has carriage returns"
fi

W="$(mktemp -d /root/oasis-build/ap80-image.XXXXXX)"
trap 'rm -rf "$W"' EXIT
7z x -y -o"$W/iso" "$SRC" > /dev/null
OTA="$W/iso/ota_v0"
[ -f "$OTA/ota_update.in" ] || die "$SRC is not an update image"
ROOT_MD5="$(grep -A 3 'img_name=rootfs.squashfs' "$OTA/ota_update.in" | grep img_md5 | cut -d= -f2 | tr -d '\r ')"
ROOT_SIZE="$(grep -A 3 'img_name=rootfs.squashfs' "$OTA/ota_update.in" | grep img_size | cut -d= -f2 | tr -d '\r ')"
[ -n "$ROOT_MD5" ] && [ -n "$ROOT_SIZE" ] || die "cannot read ota_update.in"
cat $(ls "$OTA"/rootfs.squashfs.* | sort) > "$W/rootfs.old"
[ "$(md5sum < "$W/rootfs.old" | cut -d' ' -f1)" = "$ROOT_MD5" ] || die "the system image's chunks do not make up its sum"
unsquashfs -s "$W/rootfs.old" | grep -q 'Compression lzo' || die "the stock system image is not lzo, as expected"
unsquashfs -q -d "$W/root" "$W/rootfs.old" > /dev/null
R="$W/root"
grep -q '"device":"AP80 PRO MAX"' "$R/usr/resource/config.json" || grep -q '"device": *"AP80 PRO MAX"' "$R/usr/resource/config.json" ||
	die "not the AP80 Pro Max's system"
[ "$(md5sum < "$R/usr/bin/hiby_player.sh" | cut -d' ' -f1)" = bb80d0f80bf45f6213244ab2e4ff7123 ] ||
	die "HiBy's hiby_player.sh is not the one this was written against"
[ -x "$R/etc/init.d/T90adb" ] || die "no T90adb in the image for ap80-boot.sh to start ADB with"

# Play held at power-on: HiBy OS (oasis_boot_key.c).
"${CROSS}gcc" -Os -Wall -Wextra -march=mips32r2 -mno-abicalls -fno-pic -G0 -static -nostdlib -ffreestanding \
	-fno-builtin -fno-tree-loop-distribute-patterns -fno-stack-protector -fno-asynchronous-unwind-tables \
	-Wl,-e,__start -o "$R/usr/bin/oasis_boot_key" "$HERE/image-ap80/oasis_boot_key.c"
"${CROSS}strip" "$R/usr/bin/oasis_boot_key"
chmod 755 "$R/usr/bin/oasis_boot_key"
# The boot choice.
cp -f "$HERE/image-ap80/hiby_player.sh" "$R/usr/bin/hiby_player.sh"
chmod 775 "$R/usr/bin/hiby_player.sh"
# The boot screen (D270), for each of the three logos HiBy's S11jpeg_display_shell can show by its theme marker.
python3 "$HERE/tools/boot-screen.py" image "$R" 360x640 etc/logo.jpeg etc/logo1.jpeg etc/logo2.jpeg

# Owners as unpacked, as root: not -all-root, as the R1's, since two of the stock image's directories are not root's
# (/run/dbus, uid 1000, and /var/www, www-data).
mksquashfs "$R" "$W/rootfs.squashfs" -comp lzo -b 131072 > /dev/null
SIZE="$(stat -c %s "$W/rootfs.squashfs")"
[ "$SIZE" -le "$PARTITION" ] || die "the system image is $SIZE bytes, over the partition's $PARTITION"
SUM="$(md5sum < "$W/rootfs.squashfs" | cut -d' ' -f1)"

# The packer's write_chunks: 512 KiB chunks named NAME.NNNN.<md5 of the chunk before, the first after the whole
# image>, and ota_md5_NAME.<md5 of the whole image> listing each chunk's md5 in order.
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
# ota_update.in as it was but for the system image's size and sum.
sed -i "/img_name=rootfs.squashfs/,/img_md5/{s/^img_size=$ROOT_SIZE/img_size=$SIZE/;s/^img_md5=$ROOT_MD5/img_md5=$SUM/}" "$OTA/ota_update.in"
grep -q "img_md5=$SUM" "$OTA/ota_update.in" && grep -q "img_size=$SIZE" "$OTA/ota_update.in" || die "ota_update.in was not rewritten"

rm -f "$OUT"
genisoimage -o "$OUT" -J -r "$W/iso" > /dev/null 2>&1
[ -f "$OUT" ] || die "the image was not written"
echo "system image $SIZE bytes of $PARTITION, $count chunks, md5 $SUM"
echo "$(stat -c %s "$OUT") bytes, md5 $(md5sum < "$OUT" | cut -d' ' -f1): $OUT"
