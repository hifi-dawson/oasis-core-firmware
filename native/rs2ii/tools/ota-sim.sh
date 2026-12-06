#!/bin/bash
# What a player's recovery would make of an update image, without the player (D242): the recovery's own
# /etc/ota_bin/local_ota_update.sh, taken from a dump of the player's recovery system (rootfs2, mtd4), run on the
# PC against the image with the flash tools stood in for by files. It says where the recovery would stop, or
# that it would write the image's kernel and system to the byte and set an ordinary start.
#
#   tools/ota-sim.sh ROOTFS2_DUMP IMAGE.upt
#
# Written after the R3 Pro II's first image: Oasis's own check called it ready, the recovery stopped at a file
# the image did not have (ota_config.in), and nothing said so until the player came back unchanged. Run on that
# image this stops at the same place; on the three R1 images that were flashed it passes. It follows the script
# only: the recovery program's own steps before it (mounting the card and the image) are not run, and no flash
# is touched. The partition sizes are the X1600E players' (/proc/mtd on the R1 and the R3 Pro II).
# Run in WSL, as root, with squashfs-tools and either a loop mount or 7z.
set -uo pipefail
DUMP="${1:?usage: $0 ROOTFS2_DUMP IMAGE.upt}"
IMG="${2:?usage: $0 ROOTFS2_DUMP IMAGE.upt}"
SB="$(mktemp -d /tmp/recovery-sim.XXXXXX)" # not a name with /tmp/ota in it: the scripts' own /tmp/ota is moved below
trap 'umount "$SB/site" 2>/dev/null; rm -rf "$SB"' EXIT
unsquashfs -n -d "$SB/recovery" "$DUMP" > /dev/null 2>&1
[ -f "$SB/recovery/etc/ota_bin/local_ota_update.sh" ] || { echo "ota-sim: no local_ota_update.sh in $DUMP" >&2; exit 2; }
mkdir -p "$SB"/{etc,bin,dev,tmp,site}
cp -r "$SB/recovery/etc/ota_bin" "$SB/etc/"
cp "$SB/recovery/etc/ota_info" "$SB/etc/"
# The scripts as they are, but for where they look: this folder for the player's own, and bash for its busybox sh.
sed -i -e "s|/etc/ota_bin/|$SB/etc/ota_bin/|g" -e "s|/etc/ota_info|$SB/etc/ota_info|g" -e "s|/tmp/ota|$SB/tmp/ota|g" \
	-e "s|/proc/mtd|$SB/proc_mtd|g" -e "s|/dev/mtd|$SB/dev/mtd|g" -e '1s|^#!/bin/sh|#!/bin/bash|' "$SB"/etc/ota_bin/*.sh
cat > "$SB/proc_mtd" <<'M'
dev:    size   erasesize  name
mtd0: 00080000 00020000 "uboot"
mtd1: 00500000 00020000 "kernel"
mtd2: 02d00000 00020000 "rootfs"
mtd3: 00500000 00020000 "kernel2"
mtd4: 01800000 00020000 "rootfs2"
mtd5: 00080000 00020000 "ota"
mtd6: 02d00000 00020000 "userdata"
M
for n in 0 1 2 3 4 6; do echo untouched > "$SB/dev/mtd$n"; done
printf '%-256s' 'ota:kernel2' > "$SB/dev/mtd5" # as bootmode.sh Recovery leaves it
cat > "$SB/bin/flash_erase" <<'F'
#!/bin/bash
echo "flash_erase $*" >&2
: > "$1"
F
cat > "$SB/bin/nandwrite" <<'F'
#!/bin/bash
echo "nandwrite $*" >&2
n=
dev=
for a in "$@"; do case "$a" in --input-size=*) n=${a#*=} ;; /*) dev=$a ;; esac; done
if [ -n "$n" ]; then head -c "$n" > "$dev"; cat > /dev/null; else cat > "$dev"; fi
F
cat > "$SB/bin/nanddump" <<'F'
#!/bin/bash
for a in "$@"; do case "$a" in /*) dev=$a ;; esac; done
head -c 256 "$dev"
F
cat > "$SB/bin/mtdinfo" <<'F'
#!/bin/bash
case "$1" in
*/mtd1) echo "Amount of eraseblocks:          40 (5242880 bytes)" ;;
*/mtd2) echo "Amount of eraseblocks:          360 (47185920 bytes)" ;;
*) exit 1 ;;
esac
F
chmod 755 "$SB"/bin/*
mount -o loop,ro -t iso9660 "$IMG" "$SB/site" 2> /dev/null || 7z x -y -o"$SB/site" "$IMG" > /dev/null ||
	{ echo "ota-sim: cannot open $IMG" >&2; exit 2; }
echo "top of the image: $(ls "$SB/site" | tr '\n' ' ')"
PATH="$SB/bin:$PATH" bash "$SB/etc/ota_bin/local_ota_update.sh" "$SB/site" > "$SB/out.log" 2> "$SB/err.log"
rc=$?
grep -v 'data processed' "$SB/err.log" | sed "s|$SB||g" | tail -14
U="$SB/site/ota_v0/ota_update.in"
ok=0
if [ $rc = 0 ] && [ -f "$U" ]; then
	KM="$(grep -A 3 img_name=xImage "$U" | sed -n 's/^img_md5=//p' | tr -d '\r ')"
	RM="$(grep -A 3 img_name=rootfs.squashfs "$U" | sed -n 's/^img_md5=//p' | tr -d '\r ')"
	KW="$(md5sum < "$SB/dev/mtd1" | cut -d' ' -f1)"
	RW="$(md5sum < "$SB/dev/mtd2" | cut -d' ' -f1)"
	echo "kernel written $KW ($(stat -c %s "$SB/dev/mtd1") bytes), the list says $KM"
	echo "system written $RW ($(stat -c %s "$SB/dev/mtd2") bytes), the list says $RM"
	[ "$KW" = "$KM" ] && [ "$RW" = "$RM" ] && [ "$(head -c 11 "$SB/dev/mtd5")" = 'ota:kernel ' ] && ok=1
fi
if [ $ok = 1 ]; then
	echo "ota-sim: the recovery's script would install this image, and set an ordinary start"
	exit 0
fi
echo "ota-sim: the recovery's script would NOT install this image (its exit $rc)"
exit 1
