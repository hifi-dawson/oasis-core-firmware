#!/bin/bash
# The AP80 Pro Max's image with the choice of Oasis (oasis-core's D186): Hidizs' own ap80max.upt, HiBy OS 1.2, with
# this folder's hiby_player.sh in place of HiBy's, oasis_boot_key in /usr/bin and the boot screen (D270). Nothing else changes: the kernel is
# carried across as it is, and the system image is unpacked, changed and packed again with the stock image's own
# compression and Hidizs' chunks (as the Sonix packer's write_chunks), so it can be compared file by file with the
# one it came from. Oasis is not in it: there is no room beside HiBy in the system partition (6.7 MB free; Oasis and
# its two fonts take 18 MB), so session.py install puts it in the player's own storage, where the boot script looks.
#
#   image-ap80/make-image.sh [--oasis-only] SOURCE.upt OUT.upt
#
# --oasis-only (D340) makes the AP80's image with no HiBy OS, as the R1's and the R3 Pro II's (D294, D295): HiBy's
# player, its interface (usr/resource/litegui) and its fonts (usr/resource/fonts), which nothing else reads, go, and
# Oasis goes in /usr/oasis: the program that passed session.py check on the AP80 (build/sonix/oasis-ui), its two fonts
# (package/fonts), and Sonix's words in /usr/resource/sonix/language (OASIS_SONIX_LANGUAGE, the folder of .ini files the
# build's Sonix checkout carries for the R1, which is what the AP80 has run them from). hiby_player-oasis-only.sh is
# the boot script. Everything below HiBy's player stays: the kernel, the init scripts, the system server, the radios'
# firmware and HiBy's config.json, which says what player this is, but for bluealsa: Sonix's 4.3.1 and its ALSA plugin
# (D399), from the build's Sonix checkout (OASIS_SONIX_BLUEALSA, its sonix-packer/assets/R1/usr), in place of HiBy's
# 4.1.1, which decodes a phone's aptX packets one by one and loses its place in those that end inside a codeword.
#
# Run in WSL, as root, with 7z, squashfs-tools and genisoimage.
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
PARTITION=47185920 # mtd2, the AP80's system partition, as the R1's
# Sonix's bluealsa 4.3.1 and its PCM plugin (D399), the files the R1's and the R3 Pro II's images carry.
BLUEALSA_MD5=9500aec906f574888f8c3f0032bd0c36
BLUEALSA_PLUGIN_MD5=8215e6c7328ea8683b1d98eb16aa977b
STOCK_MD5=c863aa7210a16d52369e2d225f6019d2 # Hidizs' ap80max.upt, HiBy OS 1.2, the one the user's AP80 runs
die() { echo "make-image: $*" >&2; exit 1; }

[ -f "$SRC" ] || die "no $SRC"
[ "$(md5sum < "$SRC" | cut -d' ' -f1)" = "$STOCK_MD5" ] || die "$SRC is not Hidizs' ap80max.upt 1.2"
if grep -l $'\r' "$HERE"/image-ap80/{hiby_player.sh,hiby_player-oasis-only.sh,ap80-boot.sh,oasis_boot_key.c}; then
	die "a script has carriage returns"
fi
if [ $ONLY = 1 ]; then
	[ -f "$BIN" ] || die "build Oasis first: $BIN"
	DIGEST="$(sha256sum "$BIN" | cut -d' ' -f1)"
	python3 - "$HERE/evidence" "$DIGEST" <<'EOF' || die "this build has not passed session.py check on the AP80 Pro Max"
import glob, json, sys
ok = any((r := json.load(open(p))).get('passed') and r.get('cleanup_confirmed') and r.get('sha256') == sys.argv[2]
         and r.get('player') == 'AP80 PRO MAX' for p in glob.glob(sys.argv[1] + '/sonix-check-*.json'))
sys.exit(0 if ok else 1)
EOF
	LANGUAGE="${OASIS_SONIX_LANGUAGE:-}"
	[ -n "$LANGUAGE" ] || die "name the folder of the language files of Sonix: OASIS_SONIX_LANGUAGE"
	[ -f "$LANGUAGE/English.ini" ] || die "no English.ini in $LANGUAGE"
	[ -f "$HERE/package/fonts/default.otf" ] && [ -f "$HERE/package/fonts/bold.otf" ] || die "Oasis's fonts are not in package/fonts"
	SONIX_USR="${OASIS_SONIX_BLUEALSA:-}"
	[ -n "$SONIX_USR" ] || die "name the Sonix checkout's sonix-packer/assets/R1/usr, for its bluealsa: OASIS_SONIX_BLUEALSA"
	[ "$(md5sum < "$SONIX_USR/bin/bluealsa" | cut -d' ' -f1)" = "$BLUEALSA_MD5" ] ||
		die "$SONIX_USR/bin/bluealsa is not Sonix's bluealsa 4.3.1"
	[ "$(md5sum < "$SONIX_USR/lib/alsa-lib/libasound_module_pcm_bluealsa.so" | cut -d' ' -f1)" = "$BLUEALSA_PLUGIN_MD5" ] ||
		die "$SONIX_USR/lib/alsa-lib/libasound_module_pcm_bluealsa.so is not Sonix's 4.3.1 plugin"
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
if [ $ONLY = 1 ]; then
	# HiBy OS out (D340): its player, its interface and its fonts, which nothing but its player reads.
	rm -f "$R/usr/bin/hiby_player"
	rm -rf "$R/usr/resource/litegui" "$R/usr/resource/fonts"
	[ ! -e "$R/usr/bin/hiby_player" ] && [ ! -e "$R/usr/resource/litegui" ] && [ ! -e "$R/usr/resource/fonts" ] ||
		die "HiBy OS did not all come out"
	[ -f "$R/usr/resource/config.json" ] && [ -x "$R/etc/init.d/S50sys_server" ] && [ -x "$R/etc/init.d/S80_bt_init" ] ||
		die "what Oasis and the system under it read went too"
	# Oasis: its program, its fonts beside it (it opens fonts/ from where it starts), and Sonix's words where Sonix's
	# layer looks first (LANG_DIR), so that an update in /usr/data/oasis finds them as well.
	mkdir -p "$R/usr/oasis/fonts" "$R/usr/resource/sonix/language"
	cp -f "$BIN" "$R/usr/oasis/oasis-ui"
	cp -f "$HERE/package/fonts/default.otf" "$HERE/package/fonts/bold.otf" "$R/usr/oasis/fonts/"
	cp -f "$LANGUAGE"/*.ini "$R/usr/resource/sonix/language/"
	chmod 755 "$R/usr/oasis" "$R/usr/oasis/fonts" "$R/usr/oasis/oasis-ui" "$R/usr/resource/sonix" "$R/usr/resource/sonix/language"
	chmod 644 "$R/usr/oasis/fonts/"* "$R/usr/resource/sonix/language/"*
	# bluealsa 4.3.1 (D399) where HiBy's 4.1.1 was. HiBy's ALSA configuration stays: it names the same arguments.
	[ -f "$R/usr/bin/bluealsa" ] && [ -f "$R/usr/lib/alsa-lib/libasound_module_pcm_bluealsa.so" ] ||
		die "HiBy's bluealsa is not where it was"
	grep -q 'softvol \$SOFTVOL' "$R/etc/alsa/conf.d/20-bluealsa.conf" || die "HiBy's 20-bluealsa.conf is not the one expected"
	# Written into HiBy's files, which keep their owners and modes.
	cat "$SONIX_USR/bin/bluealsa" > "$R/usr/bin/bluealsa"
	cat "$SONIX_USR/lib/alsa-lib/libasound_module_pcm_bluealsa.so" > "$R/usr/lib/alsa-lib/libasound_module_pcm_bluealsa.so"
	# Oasis alone, the boot script where HiBy's was.
	cp -f "$HERE/image-ap80/hiby_player-oasis-only.sh" "$R/usr/bin/hiby_player.sh"
else
	# The boot choice.
	cp -f "$HERE/image-ap80/hiby_player.sh" "$R/usr/bin/hiby_player.sh"
fi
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
echo "$([ $ONLY = 1 ] && echo "oasis-ui ${DIGEST:0:8}, no HiBy OS; ")system image $SIZE bytes of $PARTITION, $count chunks, md5 $SUM"
echo "$(stat -c %s "$OUT") bytes, md5 $(md5sum < "$OUT" | cut -d' ' -f1): $OUT"
