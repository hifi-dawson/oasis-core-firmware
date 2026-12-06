#!/bin/bash
# The M1 Plus's launcher with Oasis in the image (image-m1plus/oasis_launch.sh), with stand-ins for the player: what
# each power-on starts, with no card, a card of any kind, Play/Pause held, and the recovery asked for by a marker.
# tools/m1plus-launch-test.sh [LAUNCHER]. Run by busybox's sh if there is one, as on the player, and by sh if not.
HERE="$(cd "$(dirname "$0")/.." && pwd)"
LAUNCHER="${1:-$HERE/image-m1plus/oasis_launch.sh}"
SH=sh
command -v busybox > /dev/null && SH="busybox sh"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
FAILED=0
export T
mkdir -p "$T/bin"
C=$T/card
O=$C/oasis
stub() { cat > "$T/bin/$1"; chmod +x "$T/bin/$1"; }
stub demo <<'EOF'
#!/bin/sh
echo demo >> "$T/out"
EOF
stub cmd_gpio <<'EOF'
#!/bin/sh
cat "$T/play"
EOF
stub flash_erase <<'EOF'
#!/bin/sh
echo "flash_erase $*" >> "$T/flash"
EOF
stub nandwrite <<'EOF'
#!/bin/sh
echo "nandwrite $* <$(cat)>" >> "$T/flash"
EOF
stub reboot <<'EOF'
#!/bin/sh
echo reboot >> "$T/out"
EOF
for c in mtdinfo amixer fbset dmesg ifconfig; do stub $c <<< '#!/bin/sh'; done
# Both run scripts say which they are.
run_script() { printf '#!/bin/sh\necho "%s image=${OASIS_FROM_IMAGE:-}" >> "$T/out"\n' "$1"; }
if [ -f "$LAUNCHER" ]; then
	sed -e "s#^CARD=.*#CARD=\$T/card#" -e "s#^DEMO=.*#DEMO=\$T/bin/demo#" -e "s#^LOG=/tmp/#LOG=\$T/tmp/#" -e "s#^IMAGE=.*#IMAGE=\$T/image#" \
	    -e "s#^MOUNTS=.*#MOUNTS=\$T/mounts#" -e "s#^MTD=.*#MTD=\$T/mtd#" -e "s#^BLOCKS=.*#BLOCKS=\$T/block#" -e "s#^RUN=/tmp/#RUN=\$T/tmp/#" \
	    -e "s#of=\"\$out\" bs=65536#of=\"\$out\" bs=1#; s#if=\"/dev/\$dev\"#if=\"\$T/dev/\$dev\"#" -e 's#/tmp/oasis-#$T/tmp/oasis-#g' \
	    -e 's#"/tmp/$out"#"$T/tmp/$out"#g' -e "s#sleep 0.2#sleep 0.02#g" "$LAUNCHER" > "$T/launch.sh"
else
	echo "FAIL  no $LAUNCHER"
	exit 1
fi
grep -v '^[[:space:]]*#' "$T/launch.sh" | grep -Eq '(^|[^T])/(mnt/mmc|usr/oasis|tmp/oasis)' && { echo "FAIL  a real path left in the launcher"; FAILED=1; }

package() { # a package as the packer makes it, in $C/update.bin; $1: what to spoil
	rm -rf "$T/pkg" && mkdir -p "$T/pkg/recovery-update"
	echo kernel > "$T/pkg/recovery-update/xImage"
	echo rootfs > "$T/pkg/recovery-update/rootfs.squashfs"
	model="Shanling M1 Plus"
	[ "$1" = model ] && model="Shanling Q2"
	k=$(md5sum < "$T/pkg/recovery-update/xImage" | cut -c1-32)
	r=$(md5sum < "$T/pkg/recovery-update/rootfs.squashfs" | cut -c1-32)
	[ "$1" = md5 ] && r=00000000000000000000000000000000
	[ "$1" = kernelmd5 ] && k=00000000000000000000000000000000
	printf '%s\nV2.1-X\n%s  recovery-update/xImage\n%s  recovery-update/rootfs.squashfs\n' "$model" "$k" "$r" > "$T/pkg/firmware_v20.info"
	[ "$1" = part ] && rm "$T/pkg/recovery-update/xImage"
	( cd "$T/pkg" && tar cf "$C/update.bin" firmware_v20.info recovery-update )
	[ "$1" = cut ] && head -c 2000 "$C/update.bin" > "$C/u" && mv "$C/u" "$C/update.bin"
	[ "$1" = big ] && head -c 60000 /dev/zero >> "$T/pkg/recovery-update/rootfs.squashfs"
	return 0
}
# case NAME "setup" "what ran, joined by |" "what must hold after"
case_() {
	rm -rf "$C" "$T/image" "$T/tmp" "$T/out" "$T/flash" "$T/block" "$T/mounts" "$T/dev"
	mkdir -p "$C" "$T/image" "$T/tmp" "$T/block/mmcblk4" "$T/dev"
	echo "/dev/mmcblk4p1 $C exfat rw 0 0" > "$T/mounts"
	printf 'dev:    size   erasesize  name\nmtd0: 00100000 00020000 "uboot"\nmtd6: 00020000 00020000 "ota"\n' > "$T/mtd"
	echo boot > "$T/dev/mtd0"; echo ota > "$T/dev/mtd6"
	echo 1 > "$T/play"
	run_script image > "$T/image/run-oasis.sh"
	echo program > "$T/image/oasis-ui"
	eval "$2"
	began=$(date +%s%N)
	PATH="$T/bin:$PATH" timeout 60 $SH "$T/launch.sh" > "$T/log.out" 2>&1
	TOOK=$((($(date +%s%N) - began) / 1000000))
	got="$(tr '\n' '|' < "$T/out" 2>/dev/null)"
	if [ "$got" = "$3" ] && eval "$4"; then
		echo "ok    $1"
	else
		echo "FAIL  $1: ran [$got], wanted [$3] and: $4"
		cat "$T/log.out" "$T/tmp/oasis_launch.log" "$O/launch.log" 2>/dev/null | tail -8 | sed 's/^/        /'
		FAILED=1
	fi
}
nocard='rm -rf "$T/block/mmcblk4"; : > "$T/mounts"'
oncard='mkdir -p "$O/oasis-core"; run_script card > "$O/oasis-core/run-oasis.sh"; echo program > "$O/oasis-core/oasis-ui"'
untouched='[ -z "$(ls -A "$C")" ]'
noflash='[ ! -e "$T/flash" ]'

case_ "no card: the image's Oasis, then stock" "$nocard" "image image=1|demo|" "$noflash"
case_ "no card: not the whole twenty seconds' wait (a hundred looks) for it" "$nocard" "image image=1|demo|" '[ $TOOK -lt 1500 ]'
case_ "no card, Play held: stock alone" "$nocard; echo 0 > \"\$T/play\"" "demo|" "$noflash"
case_ "a card with no oasis folder: the image's Oasis, nothing written on the card" ':' "image image=1|demo|" "$untouched"
case_ "a card with no oasis folder, Play held: stock alone" 'echo 0 > "$T/play"' "demo|" "$untouched"
case_ "a card with Oasis on it: that one, not the image's" "$oncard" "card image=|demo|" "$noflash"
case_ "a card with Oasis on it, Play held: stock alone" "$oncard; echo 0 > \"\$T/play\"" "demo|" "$noflash"
case_ "a card with Oasis on it and boot-off: neither" "$oncard; : > \"\$O/oasis-core/boot-off\"" "demo|" "$noflash"
case_ "boot-off with no Oasis beside it: neither" 'mkdir -p "$O/oasis-core"; : > "$O/oasis-core/boot-off"' "demo|" "$noflash"
case_ "an oasis folder with no Oasis in it: the image's" 'mkdir -p "$O"' "image image=1|demo|" '[ -f "$O/launch.log" ] && [ -f "$O/snapshot/boot-001.txt" ]'
case_ "a card's Oasis with its program gone: the image's" "$oncard; rm \"\$O/oasis-core/oasis-ui\"" "image image=1|demo|" "$noflash"
case_ "a card's Oasis with its run script gone: the image's" "$oncard; rm \"\$O/oasis-core/run-oasis.sh\"" "image image=1|demo|" "$noflash"
case_ "a program caught between the two renames of an update: still the card's, whose run puts it right" \
	"$oncard; mv \"\$O/oasis-core/oasis-ui\" \"\$O/oasis-core/oasis-ui.previous\"" "card image=|demo|" "$noflash"
case_ "a card slow to mount: waited for, its Oasis" "$oncard; : > \"\$T/mounts\"; (sleep 0.8; echo \"/dev/mmcblk4p1 \$C exfat rw 0 0\" > \"\$T/mounts\") &" \
	"card image=|demo|" "$noflash"
case_ "a card slow to be seen: waited for, its Oasis" \
	"$oncard; $nocard; (sleep 0.2; mkdir -p \"\$T/block/mmcblk4\"; sleep 0.4; echo \"/dev/mmcblk4p1 \$C exfat rw 0 0\" > \"\$T/mounts\") &" "card image=|demo|" "$noflash"
case_ "a card that never mounts: the image's Oasis in the end" ': > "$T/mounts"' "image image=1|demo|" "$noflash"
case_ "an image with no Oasis in it, no card: stock" "$nocard; rm -rf \"\$T/image\"" "demo|" "$noflash"
case_ "an image with no Oasis in it, a card with one: that" "$oncard; rm -rf \"\$T/image\"" "card image=|demo|" "$noflash"
case_ "the image's Oasis failing: stock" "$nocard; echo 'exit 1' > \"\$T/image/run-oasis.sh\"" "demo|" "$noflash"
case_ "a pin that cannot be read is not Play held" "$nocard; : > \"\$T/play\"" "image image=1|demo|" "$noflash"

marker='mkdir -p "$O"; : > "$O/recovery"; package'
case_ "recovery asked for: the package unpacked where the recovery looks, the flag written, a restart" "$marker" "reboot|" \
	'[ "$(cat "$C/recovery-update/rootfs.squashfs")" = rootfs ] && [ "$(cat "$C/recovery-update/xImage")" = kernel ] && [ ! -e "$O/recovery" ] &&
	 grep -q "^flash_erase /dev/mtd6 0 1" "$T/flash" && grep -q "nandwrite -s 0 -p /dev/mtd6 - <ota:kernel2" "$T/flash" && [ -f "$C/update.bin" ]'
case_ "recovery with no package: an ordinary start" 'mkdir -p "$O"; : > "$O/recovery"' "image image=1|demo|" "$noflash"
for spoil in md5 kernelmd5 model part cut; do
	case_ "recovery with a package that is not right ($spoil): nothing written, an ordinary start, not asked again" "$marker $spoil" \
		"image image=1|demo|" "$noflash && [ ! -e \"\$O/recovery\" ] && [ -e \"\$O/recovery-failed\" ] && [ ! -e \"\$C/recovery-update\" ]"
done
case_ "recovery with no partition named ota: nothing written" "$marker; echo > \"\$T/mtd\"" "image image=1|demo|" "$noflash"
case_ "an unpacked package left from before is not what is used" "mkdir -p \"\$C/recovery-update\"; echo old > \"\$C/recovery-update/rootfs.squashfs\"; $marker" "reboot|" \
	'[ "$(cat "$C/recovery-update/rootfs.squashfs")" = rootfs ]'
case_ "Previous held at power-on is the loader's: a package left unpacked is not ours to write by itself" \
	'mkdir -p "$C/recovery-update"; echo r > "$C/recovery-update/rootfs.squashfs"' "image image=1|demo|" "$noflash"
if [ $FAILED = 0 ]; then echo "M1PLUS_LAUNCH_OK ($SH)"; else exit 1; fi
