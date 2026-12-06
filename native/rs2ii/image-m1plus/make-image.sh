#!/bin/bash
# The Shanling M1 Plus's image with Oasis Core in it (D331, docs/M1PLUS-IMAGE.md): Shanling's V2.1 as the L3 launcher
# image has it (the hifi-oasis fork's sonix-packer/assets/M1PLUS: S90play, and Sonix's system-info.json), with this
# folder's launcher in L3's place, and /usr/oasis: the program, its fonts, Sonix's words, adbd and the card's run
# script. Nothing else changes, and the kernel is carried across as it is.
#
#   image-m1plus/make-image.sh STOCK_UPDATE.BIN SONIX_PACKER OUT_DIR [TAG]
#
#   STOCK_UPDATE.BIN  Shanling's V2.1 package, checked by its sha256
#   SONIX_PACKER      the fork's sonix-packer folder, read only (the pinned checkout's)
#
#   TAG               the version the package says (V2.1-OASIS-I1): the updater refuses the one installed
#
# The program is build/sonix-m1plus/oasis-ui, adbd tools/adbd-m1plus.sh's (ADBD, or /root/oasis-build/adbd-m1plus/out/adbd).
# Makes files only: it flashes nothing and needs no player. Run in WSL as root, with squashfs-tools.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
STOCK="${1:?usage: $0 STOCK_UPDATE.BIN SONIX_PACKER OUT_DIR [TAG]}"
PACKER="${2:?SONIX_PACKER}"
OUT="${3:?OUT_DIR}"
TAG="${4:-V2.1-OASIS-I1}"
MODEL="Shanling M1 Plus"
STOCK_SHA256=1ccb4667e3e9bdf9a35be4dc58d09b898ca53c5fd58396b7667fb91fe895f925
PARTITION=78643200 # mtd2, the system partition (/proc/mtd: 04b00000), read on the unit
BLOCK=131072
SPARE_BLOCKS=32 # kept free for blocks gone bad: the unit had none on 2026-12-03, and the kernel's driver skips them
BIN="$HERE/build/sonix-m1plus/oasis-ui"
ADBD="${ADBD:-/root/oasis-build/adbd-m1plus/out/adbd}"
ADBD_SHA256=c7676f65493c0f556c29cbeffc654a55c0dd9cf0156de5bb1c9bcd6b095d4df1 # the one the unit has run since D206
WORDS="$PACKER/assets/R1/usr/resource/sonix/language"
OVERLAY="$PACKER/assets/M1PLUS"
die() { echo "make-image: $*" >&2; exit 1; }
sum() { sha256sum < "$1" | cut -c1-64; }

[ "$(id -u)" = 0 ] || die "run as root: unsquashfs makes the device nodes"
case "$TAG" in V2.1) die "V2.1 is stock's own tag" ;; *V*) ;; *) die "the updater wants a V in the tag" ;; esac
for f in "$STOCK" "$BIN" "$ADBD" "$OVERLAY/etc/init.d/S90play" "$OVERLAY/usr/resource/sonix/components/system-info.json" "$WORDS/English.ini"; do
	[ -f "$f" ] || die "no $f"
done
[ "$(sum "$STOCK")" = $STOCK_SHA256 ] || die "not Shanling's V2.1 update.bin"
[ "$(sum "$ADBD")" = $ADBD_SHA256 ] || die "not the adbd the M1 Plus has run"
grep -aqE 'OASIS-PROGRAM-ID version=[^ ]+ program=m1plus' "$BIN" || die "$BIN is not the M1 Plus's program"
for f in "$HERE/image-m1plus/oasis_launch.sh" "$HERE/card-m1plus/run-oasis.sh" "$OVERLAY/etc/init.d/S90play"; do
	if grep -q $'\r' "$f"; then die "carriage returns in $f"; fi
	sh -n "$f" || die "$f does not parse"
done

W="$(mktemp -d /root/oasis-build/m1plus-image.XXXXXX)"
trap 'rm -rf "$W"' EXIT
mkdir -p "$W/stock" "$W/stage/recovery-update"
tar -xf "$STOCK" -C "$W/stock"
[ "$(sed -n 1p "$W/stock/firmware_v20.info")" = "$MODEL" ] || die "the package is not the $MODEL's"
for f in xImage rootfs.squashfs; do
	[ "$(grep " recovery-update/$f\$" "$W/stock/firmware_v20.info" | cut -c1-32)" = "$(md5sum < "$W/stock/recovery-update/$f" | cut -c1-32)" ] ||
		die "stock's $f is not what its package says"
done
unsquashfs -q -n -d "$W/root" "$W/stock/recovery-update/rootfs.squashfs" > /dev/null
R="$W/root"
[ -f "$R/release/bin/demo" ] && [ -f "$R/etc/init.d/S90play" ] || die "not the system expected"
[ ! -e "$R/usr/oasis" ] || die "the system has a /usr/oasis already"

install -D -m 755 "$OVERLAY/etc/init.d/S90play" "$R/etc/init.d/S90play"
install -D -m 644 "$OVERLAY/usr/resource/sonix/components/system-info.json" "$R/usr/resource/sonix/components/system-info.json"
install -D -m 755 "$HERE/image-m1plus/oasis_launch.sh" "$R/usr/bin/oasis_launch.sh"
install -D -m 755 "$BIN" "$R/usr/oasis/oasis-ui"
install -D -m 755 "$ADBD" "$R/usr/oasis/adbd"
install -D -m 755 "$HERE/card-m1plus/run-oasis.sh" "$R/usr/oasis/run-oasis.sh"
for f in default bold; do install -D -m 644 "$HERE/package/fonts/$f.otf" "$R/usr/oasis/fonts/$f.otf"; done
for f in "$WORDS"/*.ini; do install -D -m 644 "$f" "$R/usr/oasis/language/$(basename "$f")"; done
chown -R 0:0 "$R/usr/oasis" "$R/usr/bin/oasis_launch.sh" "$R/usr/resource/sonix" "$R/etc/init.d/S90play"
grep -q oasis_launch "$R/etc/init.d/S90play" || die "S90play does not start the launcher"

# As stock's and the fork's packer: squashfs 4, LZO, 128 KiB blocks, no xattrs.
mksquashfs "$R" "$W/stage/recovery-update/rootfs.squashfs" -comp lzo -Xalgorithm lzo1x_999 -Xcompression-level 9 -b $BLOCK \
	-no-xattrs -noappend -no-progress > /dev/null
cp "$W/stock/recovery-update/xImage" "$W/stage/recovery-update/xImage"
chmod 775 "$W"/stage/recovery-update/*
SIZE=$(stat -c %s "$W/stage/recovery-update/rootfs.squashfs")
BLOCKS=$(((SIZE + BLOCK - 1) / BLOCK))
FREE=$((PARTITION / BLOCK - BLOCKS))
[ $FREE -ge $SPARE_BLOCKS ] || die "the system is $SIZE bytes: $FREE blocks of the partition left, and $SPARE_BLOCKS are kept for bad ones"
{
	echo "$MODEL"
	echo "$TAG"
	for f in xImage rootfs.squashfs; do echo "$(md5sum < "$W/stage/recovery-update/$f" | cut -c1-32)  recovery-update/$f"; done
} > "$W/stage/firmware_v20.info"

rm -rf "$OUT"
mkdir -p "$OUT"
( cd "$W/stage" && tar --format=ustar --owner=chenyou:1004 --group=chenyou:1004 --no-recursion -cf "$OUT/update.bin" \
	firmware_v20.info recovery-update recovery-update/xImage recovery-update/rootfs.squashfs )
cp "$W/stage/firmware_v20.info" "$OUT/"

# What was written, read back and unpacked again.
mkdir -p "$W/check"
tar -xf "$OUT/update.bin" -C "$W/check"
for f in xImage rootfs.squashfs; do
	[ "$(grep " recovery-update/$f\$" "$W/check/firmware_v20.info" | cut -c1-32)" = "$(md5sum < "$W/check/recovery-update/$f" | cut -c1-32)" ] ||
		die "$f in the package is not what the package says"
done
cmp -s "$W/check/recovery-update/xImage" "$W/stock/recovery-update/xImage" || die "the kernel is not stock's"
unsquashfs -q -n -d "$W/unpacked" "$W/check/recovery-update/rootfs.squashfs" > /dev/null
[ "$(sum "$W/unpacked/usr/oasis/oasis-ui")" = "$(sum "$BIN")" ] || die "the program in the package is not the one given"
{
	echo "model       $MODEL"
	echo "version     $TAG"
	echo "program     $(sum "$BIN") ($(grep -aoE 'OASIS-PROGRAM-ID version=[^ ]+ program=m1plus' "$BIN"))"
	echo "launcher    $(sum "$HERE/image-m1plus/oasis_launch.sh")"
	echo "run script  $(sum "$HERE/card-m1plus/run-oasis.sh")"
	echo "system      $SIZE bytes, $BLOCKS of $((PARTITION / BLOCK)) blocks, $FREE left"
	echo "update.bin  $(stat -c %s "$OUT/update.bin") bytes, sha256 $(sum "$OUT/update.bin"), md5 $(md5sum < "$OUT/update.bin" | cut -c1-32)"
	echo "made        $(date)"
	echo "NOT FLASHED, NOT TRIED ON A PLAYER"
} > "$OUT/BUILD.txt"
cat "$OUT/BUILD.txt"
