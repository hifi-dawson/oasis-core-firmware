#!/bin/bash
# The RS2 II's image 10 (docs/OASIS-IN-IMAGE-PLAN.md): image 9 with /module_driver/soc_msc.ko replaced by the copy
# rs2ii_msc_patch.py makes from image 9's own file, and system-info.json's build_version with it. Nothing else: the
# kernel's chunks are image 9's, and the rest of the root filesystem is unpacked and packed again as the packer does
# (sonix_firmware_packer.sh: 7z, unsquashfs, mksquashfs -comp lzo -all-root, 512 KiB chunks in an md5 chain,
# genisoimage -J -r). Builds only; it flashes nothing and needs no player. In WSL, as root:
#
#   tools/rs2ii_image10.sh /root/oasis-build/image9-sonix/sonix-packer/rs2ii.upt /root/oasis-build/image10
#
# OUT/rs2ii-image10.upt is the image; OUT/squashfs-root its root filesystem, for the comparison.
set -euo pipefail
IN=${1:?image 9 rs2ii.upt}
OUT=${2:?an output folder}
HERE=$(cd "$(dirname "$0")" && pwd)
IMAGE9_MD5=a74df9f30e1e8829e9fdcb31a351be09
SYSTEM_INFO=usr/resource/sonix/components/system-info.json

[ "$(md5sum "$IN" | cut -d' ' -f1)" = "$IMAGE9_MD5" ] || { echo "$IN is not image 9 (md5 $IMAGE9_MD5)" >&2; exit 1; }
rm -rf "$OUT"
mkdir -p "$OUT"
W="$OUT/temp"
O="$W/ota_v0"
SQ="$OUT/squashfs-root"

7z x "$IN" -o"$W" -y > /dev/null
[ -f "$O/ota_update.in" ] || { echo "no ota_v0/ota_update.in in the image" >&2; exit 1; }
entry() { grep -A 3 "img_name=$1" "$O/ota_update.in" | grep "$2" | cut -d= -f2 | tr -d '\r '; }

# Image 9's root filesystem, joined in chunk order, checked against its own entry.
( cd "$O" && cat rootfs.squashfs.* ) > "$OUT/rootfs-image9.squashfs"
[ "$(md5sum "$OUT/rootfs-image9.squashfs" | cut -d' ' -f1)" = "$(entry rootfs.squashfs img_md5)" ] ||
	{ echo "image 9's rootfs chunks do not join to its md5" >&2; exit 1; }
unsquashfs -f -d "$SQ" "$OUT/rootfs-image9.squashfs" > /dev/null

# The one file, made from image 9's own, its mode kept.
python3 "$HERE/rs2ii_msc_patch.py" "$SQ/module_driver/soc_msc.ko" "$OUT/soc_msc.ko"
cat "$OUT/soc_msc.ko" > "$SQ/module_driver/soc_msc.ko"

# The build stamp, as the packer writes it (DDMMYYYYHHMM), whatever the key's case.
STAMP=$(date -u +%d%m%Y%H%M)
KEY=$(grep -oE '"[Bb][Uu][Ii][Ll][Dd]_[Vv][Ee][Rr][Ss][Ii][Oo][Nn]"' "$SQ/$SYSTEM_INFO" | head -1)
[ -n "$KEY" ] || { echo "$SYSTEM_INFO has no build_version" >&2; exit 1; }
sed -E -i "s/($KEY[[:space:]]*:[[:space:]]*\")[^\"]*(\")/\\1$STAMP\\2/" "$SQ/$SYSTEM_INFO"
grep -q "\"$STAMP\"" "$SQ/$SYSTEM_INFO" || { echo "build_version was not rewritten" >&2; exit 1; }

# Packed again, with the kernel's two lines carried over exactly.
X_SIZE=$(entry xImage img_size)
X_MD5=$(entry xImage img_md5)
[ -n "$X_SIZE" ] && [ -n "$X_MD5" ] || { echo "cannot read the kernel's entry" >&2; exit 1; }
rm -f "$O"/rootfs.squashfs.* "$O"/ota_md5_rootfs.squashfs.*
mksquashfs "$SQ" "$O/rootfs.squashfs" -comp lzo -all-root > /dev/null
SIZE=$(stat -c%s "$O/rootfs.squashfs")
SUM=$(md5sum "$O/rootfs.squashfs" | cut -d' ' -f1)
cat > "$O/ota_update.in" <<EOF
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

# The packer's write_chunks: NAME.NNNN.<md5 of the chunk before, the whole image's for the first>, and the list.
current=$SUM
split -b 524288 -a 4 "$O/rootfs.squashfs" "$O/temp_chunk_"
rm -f "$O/rootfs.squashfs"
list="$O/ota_md5_rootfs.squashfs.$SUM"
: > "$list"
count=0
for f in "$O"/temp_chunk_*; do
	chunk="$O/rootfs.squashfs.$(printf %04d $count).$current"
	mv "$f" "$chunk"
	current=$(md5sum "$chunk" | cut -d' ' -f1)
	echo "$current" >> "$list"
	count=$((count + 1))
done

genisoimage -o "$OUT/rs2ii-image10.upt" -J -r "$W" > /dev/null 2>&1
echo "rs2ii-image10.upt: $(stat -c%s "$OUT/rs2ii-image10.upt") bytes, md5 $(md5sum "$OUT/rs2ii-image10.upt" | cut -d' ' -f1)"
echo "rootfs: $SIZE bytes, md5 $SUM, $count chunks; build_version $STAMP"
