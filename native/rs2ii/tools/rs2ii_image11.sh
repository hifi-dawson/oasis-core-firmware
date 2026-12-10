#!/bin/bash
# The RS2 II's image 11 (docs/OASIS-IN-IMAGE-PLAN.md, "Image 11"): image 10 on HiBy's 1.3 kernel and drivers. From
# image 10, and nothing else:
#   - the kernel's chunks, their list and its lines in ota_update.in: HiBy 1.3's, as HiBy packed them;
#   - in /module_driver, 1.3's axp2101.ko, soc_i2c.ko, volume_nju72315.ko, x1600_hiby_rs2ii_sound_card.ko,
#     sa_sound_switch.ko, soc_aic.ko, fusb302b_add.ko, cw2015.sh and driver_default_init_script.sh, and soc_msc.ko
#     made from 1.3's by rs2ii_msc_patch.py;
#   - system-info.json's build_version;
#   - /usr/oasis/oasis-ui, the Oasis given (the user's decision: a release build that has the volume work);
#   - the ADB serial from the chip's ID (D322): image-r1/adb-serial.sh, so /usr/bin/oasis_adb_serial and one line
#     in /etc/init.d/adb/S440adb.
# The rest of the root filesystem is unpacked and packed again as the packer does (sonix_firmware_packer.sh:
# unsquashfs, mksquashfs -comp lzo -all-root, 512 KiB chunks in an md5 chain, genisoimage -J -r), as for image 10.
# It takes image 10 and HiBy's 1.3 by their md5s, and each of the files it takes from 1.3 by its sha256, and
# refuses anything else. Builds only; it flashes nothing and needs no player. In WSL, as root:
#
#   tools/rs2ii_image11.sh IMAGE10.upt HIBY13.upt OASIS_UI OUT [--trial]
#
# OUT/rs2ii-image11.upt is the image, or OUT/rs2ii-image11-trial.upt with --trial: an Oasis that is not a release
# goes only into an image named as a trial, never into one named for a card. OUT/squashfs-root is its root
# filesystem, for the comparison.
set -euo pipefail
IN=${1:?image 10 rs2ii-image10.upt}
HIBY=${2:?HiBy 1.3 rs2ii.upt}
UI=${3:?the oasis-ui to put in /usr/oasis}
OUT=${4:?an output folder}
TRIAL=${5:-}
HERE=$(cd "$(dirname "$0")" && pwd)
IMAGE10_MD5=14393f533ce57be8c9e00b0072954106
HIBY13_MD5=ddf1362b35e48da97bd27944a90b6cec
SYSTEM_INFO=usr/resource/sonix/components/system-info.json
NAME=rs2ii-image11.upt
case "$TRIAL" in
	--trial) NAME=rs2ii-image11-trial.upt ;;
	'') ;;
	*) echo "the fifth argument can only be --trial" >&2; exit 1 ;;
esac

# The nine files taken from 1.3 as they are, each by its sha256 there; soc_msc.ko comes through the patch.
declare -A TAKEN=(
	[axp2101.ko]=371b0141bd4f467e31c35dab4a73b9ee7de8e940c8bbc950a9b203e3644596ae
	[soc_i2c.ko]=2dc19e6ab9b04160d79317f8534a4fb086a7c5299dad4f9e22eae867f86a2e75
	[volume_nju72315.ko]=0958d1f3e2dc8832e3220b5227387cae1774aad783f0f2205c63edc32a310173
	[x1600_hiby_rs2ii_sound_card.ko]=2be2b40ec80a1576c3ff0acd279a92334c3a9509755fa8074c5046daa2331bab
	[sa_sound_switch.ko]=7fc29fb577be892b8580c971fad9ff21d27848f536e922886e1bc80eb70d0ad3
	[soc_aic.ko]=2b0a1ab8c3beb7bccc9ccb20173b593a6325521f015387d213f2f56c143abbff
	[fusb302b_add.ko]=bed1fe3f96c2447c2e7a142509ad8155ccbbcbde87ff63eb5ad6eaaa7f7684ae
	[cw2015.sh]=caacaa590ea9ae6a9b5aad931179dc50570f5daf7db0a70892e3080a6bf6b30e
	[driver_default_init_script.sh]=f6ff1c5411d3df7f2a46da70b74eed4a32981811421f04c1de86c46cdc5a9a86
)

[ "$(md5sum "$IN" | cut -d' ' -f1)" = "$IMAGE10_MD5" ] || { echo "$IN is not image 10 (md5 $IMAGE10_MD5)" >&2; exit 1; }
[ "$(md5sum "$HIBY" | cut -d' ' -f1)" = "$HIBY13_MD5" ] || { echo "$HIBY is not HiBy's 1.3 (md5 $HIBY13_MD5)" >&2; exit 1; }
[ -f "$UI" ] && [ -s "$UI" ] || { echo "no Oasis at $UI" >&2; exit 1; }
if grep -l $'\r' "$HERE/../image-r1/adb-serial.sh" "$HERE/../image-r1/oasis_adb_serial"; then
	echo "carriage returns in the scripts above" >&2
	exit 1
fi
rm -rf "$OUT"
mkdir -p "$OUT"
W="$OUT/temp"
H="$OUT/hiby13"
O="$W/ota_v0"
SQ="$OUT/squashfs-root"
HQ="$OUT/hiby13-root"

7z x "$IN" -o"$W" -y > /dev/null
7z x "$HIBY" -o"$H" -y > /dev/null
[ -f "$O/ota_update.in" ] && [ -f "$H/ota_v0/ota_update.in" ] || { echo "no ota_v0/ota_update.in in an image" >&2; exit 1; }
entry() { grep -A 3 "img_name=$2" "$1/ota_update.in" | grep "$3" | cut -d= -f2 | tr -d '\r '; }

# Each image's parts joined in chunk order and checked against their own entries.
( cd "$O" && cat rootfs.squashfs.* ) > "$OUT/rootfs-image10.squashfs"
[ "$(md5sum "$OUT/rootfs-image10.squashfs" | cut -d' ' -f1)" = "$(entry "$O" rootfs.squashfs img_md5)" ] ||
	{ echo "image 10's rootfs chunks do not join to its md5" >&2; exit 1; }
( cd "$H/ota_v0" && cat rootfs.squashfs.* ) > "$OUT/rootfs-hiby13.squashfs"
[ "$(md5sum "$OUT/rootfs-hiby13.squashfs" | cut -d' ' -f1)" = "$(entry "$H/ota_v0" rootfs.squashfs img_md5)" ] ||
	{ echo "1.3's rootfs chunks do not join to its md5" >&2; exit 1; }
( cd "$H/ota_v0" && cat xImage.* ) > "$OUT/xImage-hiby13"
X_SIZE=$(entry "$H/ota_v0" xImage img_size)
X_MD5=$(entry "$H/ota_v0" xImage img_md5)
[ "$(md5sum "$OUT/xImage-hiby13" | cut -d' ' -f1)" = "$X_MD5" ] && [ "$(stat -c%s "$OUT/xImage-hiby13")" = "$X_SIZE" ] ||
	{ echo "1.3's kernel chunks do not join to its entry" >&2; exit 1; }
unsquashfs -f -d "$SQ" "$OUT/rootfs-image10.squashfs" > /dev/null
unsquashfs -f -d "$HQ" "$OUT/rootfs-hiby13.squashfs" > /dev/null

# The drivers: each taken file checked in 1.3, written over image 10's so its mode stays.
for f in "${!TAKEN[@]}"; do
	[ -f "$SQ/module_driver/$f" ] || { echo "image 10 has no module_driver/$f" >&2; exit 1; }
	[ "$(sha256sum "$HQ/module_driver/$f" | cut -d' ' -f1)" = "${TAKEN[$f]}" ] ||
		{ echo "1.3's module_driver/$f is not the one read" >&2; exit 1; }
	cat "$HQ/module_driver/$f" > "$SQ/module_driver/$f"
done
python3 "$HERE/rs2ii_msc_patch.py" "$HQ/module_driver/soc_msc.ko" "$OUT/soc_msc.ko"
cat "$OUT/soc_msc.ko" > "$SQ/module_driver/soc_msc.ko"
# Every other driver is the same in 1.3 as in image 10, and the two folders hold the same names.
diff <(cd "$SQ/module_driver" && ls -A) <(cd "$HQ/module_driver" && ls -A) > /dev/null ||
	{ echo "module_driver holds other files in 1.3" >&2; exit 1; }
for f in "$HQ"/module_driver/*; do
	n=$(basename "$f")
	[ "$n" = soc_msc.ko ] && continue
	cmp -s "$f" "$SQ/module_driver/$n" || { echo "module_driver/$n differs from 1.3's after the copy" >&2; exit 1; }
done

# The image's own Oasis, its mode kept.
cat "$UI" > "$SQ/usr/oasis/oasis-ui"

# The ADB serial from the chip's ID, as D322 gives the R1 and the R3 Pro II.
bash "$HERE/../image-r1/adb-serial.sh" "$SQ"

# The build stamp, as the packer writes it (DDMMYYYYHHMM), whatever the key's case.
STAMP=$(date -u +%d%m%Y%H%M)
KEY=$(grep -oE '"[Bb][Uu][Ii][Ll][Dd]_[Vv][Ee][Rr][Ss][Ii][Oo][Nn]"' "$SQ/$SYSTEM_INFO" | head -1)
[ -n "$KEY" ] || { echo "$SYSTEM_INFO has no build_version" >&2; exit 1; }
sed -E -i "s/($KEY[[:space:]]*:[[:space:]]*\")[^\"]*(\")/\\1$STAMP\\2/" "$SQ/$SYSTEM_INFO"
grep -q "\"$STAMP\"" "$SQ/$SYSTEM_INFO" || { echo "build_version was not rewritten" >&2; exit 1; }

# The kernel: 1.3's chunks and their list, as HiBy made them.
rm -f "$O"/xImage.* "$O"/ota_md5_xImage.*
cp "$H"/ota_v0/xImage.* "$H"/ota_v0/ota_md5_xImage.* "$O/"
touch -r "$IN" "$O"/xImage.* "$O"/ota_md5_xImage.* # a time of the image's, not of this build

# The root filesystem packed again.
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

rm -rf "$H" "$OUT/rootfs-hiby13.squashfs"
genisoimage -o "$OUT/$NAME" -J -r "$W" > /dev/null 2>&1
echo "$NAME: $(stat -c%s "$OUT/$NAME") bytes, md5 $(md5sum "$OUT/$NAME" | cut -d' ' -f1)"
echo "kernel: HiBy 1.3's, $X_SIZE bytes, md5 $X_MD5"
echo "rootfs: $SIZE bytes, md5 $SUM, $count chunks; build_version $STAMP"
echo "oasis-ui: sha256 $(sha256sum "$SQ/usr/oasis/oasis-ui" | cut -d' ' -f1)"
