#!/bin/bash
# Oasis Core, built from this repository alone. On Linux or WSL (Ubuntu), from a checkout with LF line
# endings. See docs/BUILDING.md.
#
#   ./build.sh            the HiBy players' program (the RS2 II, R1, R3 Pro II and AP80 Pro Max), into
#                         native/rs2ii/build/sonix/oasis-ui
#   ./build.sh m1plus     the Shanling M1 Plus's program, into native/rs2ii/build/sonix-m1plus/oasis-ui, with
#                         the Codescape GNU Tools 2020.06-01 unpacked under CODESCAPE
#   ./build.sh f28        the Surfans F28's program, into native/rs2ii/build/sonix-f28/oasis-ui, from
#                         sonix-player-f28 with the HiBy players' toolchain and libraries
#   ./build.sh image      the HiBy players' program and an RS2 II firmware image, sonix-packer/rs2ii.upt, from
#                         the stock firmware placed beside the packer as sonix-packer/rs2ii_original.upt
#
# TOOLS, if set, is a Sonix tree that already holds the built toolchain and libraries, and is only read.
# Without it, sonix-player builds its own the first time.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
SONIX="$HERE/sonix-player"
WHAT="${1:-}"
case "$WHAT" in
'' | image) TOOLCHAIN=rockbox SUFFIX= DEST=sonix OUT="${OUT:-$HERE/build-out}" ;;
m1plus)
	TOOLCHAIN=codescape SUFFIX=-x2000 DEST=sonix-m1plus OUT="${OUT:-$HERE/build-out-m1plus}"
	CODESCAPE="${CODESCAPE:-/root/toolchains/mips-mti-linux-gnu/2020.06-01}"
	[ -x "$CODESCAPE/bin/mips-mti-linux-gnu-gcc" ] ||
		{ echo "Unpack the Codescape GNU Tools 2020.06-01 under $CODESCAPE first (docs/BUILDING.md)."; exit 2; }
	;;
f28) TOOLCHAIN=rockbox SUFFIX= DEST=sonix-f28 OUT="${OUT:-$HERE/build-out-f28}" GLIBC=2.16 ;;
*) echo "usage: $0 [m1plus|f28|image]"; exit 2 ;;
esac
# An image carries Sonix's own sonix_launch, so for one everything is built here from sonix-player.
[ "$WHAT" != image ] || TOOLS=
if [ -z "${TOOLS:-}" ]; then
	TOOLS="$SONIX"
	# The toolchain (the HiBy players'; the M1 Plus's is Codescape's), FreeType and the audio libraries, with
	# Sonix's own build, the first time: it takes a while.
	if [ ! -f "$SONIX/freetype-target$SUFFIX/lib/libfreetype.a" ] || [ ! -x "$SONIX/sonix_launch$SUFFIX" ]; then
		make -C "$SONIX" target -j"$(nproc)" TOOLCHAIN=$TOOLCHAIN ${CODESCAPE:+CODESCAPE_DIR="$CODESCAPE"}
	fi
fi
# The F28's engine is its own Sonix, built with the HiBy players' toolchain and libraries from sonix-player, and
# the same LVGL.
if [ "$WHAT" = f28 ]; then
	SONIX="$HERE/sonix-player-f28"
	[ -e "$SONIX/lvgl" ] || ln -s ../sonix-player/lvgl "$SONIX/lvgl"
fi
make -C "$HERE/native/rs2ii" -f Makefile.sonix -j"$(nproc)" TOOLCHAIN=$TOOLCHAIN ${CODESCAPE:+CODESCAPE="$CODESCAPE"} \
	SONIX="$SONIX" TOOLS="$TOOLS" OUT="$OUT" ${GLIBC:+GLIBC=$GLIBC}
mkdir -p "$HERE/native/rs2ii/build/$DEST"
cp -f "$OUT/oasis-ui" "$HERE/native/rs2ii/build/$DEST/oasis-ui"
echo "native/rs2ii/build/$DEST/oasis-ui: $(sha256sum "$OUT/oasis-ui" | cut -c1-8)"
if [ "$WHAT" = image ]; then
	[ -f "$HERE/sonix-packer/rs2ii_original.upt" ] || { echo "Put the stock RS2 II firmware at sonix-packer/rs2ii_original.upt first."; exit 2; }
	cp -f "$SONIX/sonix_player" "$SONIX/sonix_launch" "$HERE/sonix-packer/"
	bash "$HERE/native/rs2ii/tools/image-pack.sh" "$HERE"
fi
