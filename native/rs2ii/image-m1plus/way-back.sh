#!/bin/bash
# A way back for the M1 Plus's recovery (D331, docs/M1PLUS-IMAGE.md): a package unpacked as the recovery takes it, a
# folder named recovery-update with the kernel and the system in it, every check made that the recovery does not make.
#
#   image-m1plus/way-back.sh make UPDATE.BIN OUT_DIR   OUT_DIR/recovery-update and OUT_DIR/SHA256SUMS
#   image-m1plus/way-back.sh check DIR                 a kit, or a copy of one on a card, against its own sums
#
# Makes and reads files only. Previous held as the player powers on writes the recovery-update folder at the top of its
# card to the player, with no question and no check, and takes the folder away when it is done: keep it off a card in the
# player until it is wanted.
set -euo pipefail
MODEL="Shanling M1 Plus"
KERNEL_PARTITION=6291456 # mtd1
SYSTEM_PARTITION=78643200 # mtd2
die() { echo "way-back: $*" >&2; exit 1; }

judge() { # DIR: its recovery-update is a kernel and a system that fit
	local u="$1/recovery-update" f
	for f in xImage rootfs.squashfs; do [ -s "$u/$f" ] || die "no $u/$f"; done
	[ "$(ls -A "$u" | sort | tr '\n' ' ')" = "rootfs.squashfs xImage " ] || die "something else in $u: $(ls -A "$u" | tr '\n' ' ')"
	[ "$(stat -c %s "$u/xImage")" -le $KERNEL_PARTITION ] || die "the kernel is larger than its partition"
	[ "$(stat -c %s "$u/rootfs.squashfs")" -le $SYSTEM_PARTITION ] || die "the system is larger than its partition"
	[ "$(head -c 4 "$u/xImage" | od -An -tx1 | tr -d ' ')" = 27051956 ] || die "xImage is not a U-Boot image"
	[ "$(head -c 4 "$u/rootfs.squashfs")" = hsqs ] || die "rootfs.squashfs is not a squashfs"
}

case "${1:-}" in
make)
	package="${2:?usage: $0 make UPDATE.BIN OUT_DIR}"
	out="${3:?OUT_DIR}"
	[ -f "$package" ] || die "no $package"
	[ ! -e "$out" ] || die "$out is there already"
	w="$(mktemp -d)"
	trap 'rm -rf "$w"' EXIT
	tar -xf "$package" -C "$w" 2> /dev/null || die "$package cannot be unpacked"
	[ -f "$w/firmware_v20.info" ] || die "no firmware_v20.info in $package"
	[ "$(sed -n 1p "$w/firmware_v20.info")" = "$MODEL" ] || die "not the $MODEL's"
	for f in xImage rootfs.squashfs; do
		want="$(sed -n "s#^\([0-9a-f]\{32\}\)  recovery-update/$f\$#\1#p" "$w/firmware_v20.info")"
		[ -n "$want" ] && [ -f "$w/recovery-update/$f" ] || die "no $f in $package"
		[ "$(md5sum < "$w/recovery-update/$f" | cut -c1-32)" = "$want" ] || die "$f is not what the package says"
	done
	judge "$w"
	if command -v unsquashfs > /dev/null; then # every file of the system read, not only its sum
		unsquashfs -q -n -d "$w/root" "$w/recovery-update/rootfs.squashfs" > /dev/null 2>&1 || die "the system cannot be unpacked whole (run as root)"
		[ -f "$w/root/release/bin/demo" ] || die "no Shanling player in the system"
	fi
	mkdir -p "$out/recovery-update"
	cp "$w/recovery-update/xImage" "$w/recovery-update/rootfs.squashfs" "$out/recovery-update/"
	{
		echo "# $(sed -n 2p "$w/firmware_v20.info"), from $(basename "$package") $(sha256sum < "$package" | cut -c1-64)"
		( cd "$out" && sha256sum recovery-update/xImage recovery-update/rootfs.squashfs )
	} > "$out/SHA256SUMS"
	bash "$0" check "$out"
	;;
check)
	dir="${2:?usage: $0 check DIR}"
	[ -f "$dir/SHA256SUMS" ] || die "no SHA256SUMS in $dir"
	judge "$dir"
	( cd "$dir" && grep -v '^#' SHA256SUMS | sha256sum -c --quiet --strict - ) || die "$dir is not what its sums say"
	[ "$(grep -vc '^#' "$dir/SHA256SUMS")" = 2 ] || die "SHA256SUMS does not name the two files"
	echo "good: $dir, $(sed -n '1s/^# //;1s/,.*//;1p' "$dir/SHA256SUMS")"
	;;
*)
	sed -n '2,12p' "$0"
	exit 64
	;;
esac
