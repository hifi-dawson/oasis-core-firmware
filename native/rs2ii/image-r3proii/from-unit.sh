#!/bin/bash
# SonixOS as a unit runs it, made back into an update image from that unit's own partitions (D241): for a player
# whose SonixOS .upt is not at hand. The kernel partition holds the image's xImage at its head, as long as its
# uImage header says; the system partition holds rootfs.squashfs, as long as its superblock says, rounded up to
# 4 KiB as mksquashfs pads it. Checked on the R1, whose backup of 2026-11-07 gives SonixOS 1.3.0's r1.upt's two
# files back byte for byte this way. Packed as the Sonix packer's write_chunks does.
#
#   image-r3proii/from-unit.sh KERNEL_DUMP ROOTFS_DUMP OUT.upt
#
# Run in WSL, as root, with squashfs-tools and genisoimage.
set -euo pipefail
K="${1:?usage: $0 KERNEL_DUMP ROOTFS_DUMP OUT.upt}"
S="${2:?usage: $0 KERNEL_DUMP ROOTFS_DUMP OUT.upt}"
OUT="${3:?usage: $0 KERNEL_DUMP ROOTFS_DUMP OUT.upt}"
die() { echo "from-unit: $*" >&2; exit 1; }
W="$(mktemp -d /root/oasis-build/from-unit.XXXXXX)"
trap 'rm -rf "$W"' EXIT
read -r KSIZE SSIZE < <(python3 - "$K" "$S" <<'PY'
import struct, sys
k = open(sys.argv[1], 'rb').read(64)
s = open(sys.argv[2], 'rb').read(96)
assert struct.unpack('>I', k[:4])[0] == 0x27051956, 'the kernel dump does not begin with a uImage'
assert s[:4] == b'hsqs', 'the system dump does not begin with a squashfs'
used = struct.unpack('<Q', s[40:48])[0]
print(64 + struct.unpack('>I', k[12:16])[0], (used + 4095) // 4096 * 4096)
PY
)
head -c "$KSIZE" "$K" > "$W/xImage"
head -c "$SSIZE" "$S" > "$W/rootfs.squashfs"
[ "$(stat -c %s "$W/xImage")" = "$KSIZE" ] && [ "$(stat -c %s "$W/rootfs.squashfs")" = "$SSIZE" ] || die "a dump is shorter than its image"
unsquashfs -s "$W/rootfs.squashfs" > /dev/null || die "the system image does not read as a squashfs"
OTA="$W/iso/ota_v0"
mkdir -p "$OTA"
chunks() { # NAME: 512 KiB chunks named NAME.NNNN.<md5 of the chunk before, the first after the whole image>
	local name="$1" sum current count=0 list
	sum="$(md5sum < "$W/$name" | cut -d' ' -f1)"
	split -b 524288 -a 4 "$W/$name" "$OTA/temp_chunk_"
	list="$OTA/ota_md5_$name.$sum"
	: > "$list"
	current="$sum"
	for f in "$OTA"/temp_chunk_*; do
		local chunk="$OTA/$name.$(printf %04d $count).$current"
		mv "$f" "$chunk"
		current="$(md5sum < "$chunk" | cut -d' ' -f1)"
		echo "$current" >> "$list"
		count=$((count + 1))
	done
	echo "$sum"
}
KSUM="$(chunks xImage)"
SSUM="$(chunks rootfs.squashfs)"
cat > "$OTA/ota_update.in" <<IN
ota_version=0

img_type=kernel
img_name=xImage
img_size=$KSIZE
img_md5=$KSUM

img_type=rootfs
img_name=rootfs.squashfs
img_size=$SSIZE
img_md5=$SSUM
IN
# The two small files SonixOS's own images carry, as its r1.upt has them. The recovery copies ota_config.in before
# anything else and stops without it: an image made here without one was refused on 2026-11-15, nothing written.
echo 'current_version=0' > "$W/iso/ota_config.in"
echo > "$OTA/ota_v0.ok"
rm -f "$OUT"
genisoimage -o "$OUT" -J -r "$W/iso" > /dev/null 2>&1
[ -f "$OUT" ] || die "the image was not written"
echo "xImage $KSIZE bytes md5 $KSUM; rootfs.squashfs $SSIZE bytes md5 $SSUM"
echo "$(stat -c %s "$OUT") bytes, md5 $(md5sum < "$OUT" | cut -d' ' -f1): $OUT"
