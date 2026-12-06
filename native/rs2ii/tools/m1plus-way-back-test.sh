#!/bin/bash
# image-m1plus/way-back.sh on made-up packages: a right one made and checked, each kind of wrong one refused and nothing
# left, and a kit spoiled after it was made found out. tools/m1plus-way-back-test.sh. Needs squashfs-tools.
HERE="$(cd "$(dirname "$0")/.." && pwd)"
WB="$HERE/image-m1plus/way-back.sh"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
FAILED=0
mkdir -p "$T/sys/release/bin" "$T/nodemo/bin"
echo player > "$T/sys/release/bin/demo"
head -c 300000 /dev/urandom > "$T/sys/filler"
echo x > "$T/nodemo/bin/x"
mksquashfs "$T/sys" "$T/good.sq" -noappend -quiet > /dev/null 2>&1
mksquashfs "$T/nodemo" "$T/nodemo.sq" -noappend -quiet > /dev/null 2>&1
{ printf '\x27\x05\x19\x56'; head -c 5000 /dev/urandom; } > "$T/kernel"
package() { # $1 what is wrong
	rm -rf "$T/p" "$T/out" && mkdir -p "$T/p/recovery-update"
	cp "$T/kernel" "$T/p/recovery-update/xImage"
	cp "$T/good.sq" "$T/p/recovery-update/rootfs.squashfs"
	model="Shanling M1 Plus"
	case "$1" in
	nodemo) cp "$T/nodemo.sq" "$T/p/recovery-update/rootfs.squashfs" ;;
	notsquash) head -c 9000 /dev/urandom > "$T/p/recovery-update/rootfs.squashfs" ;;
	notkernel) head -c 9000 /dev/urandom > "$T/p/recovery-update/xImage" ;;
	damaged) printf 'spoiled' | dd of="$T/p/recovery-update/rootfs.squashfs" bs=1 seek=150000 conv=notrunc 2> /dev/null
		truncate -s 200000 "$T/p/recovery-update/rootfs.squashfs" ;;
	bigkernel) head -c 6300000 /dev/zero >> "$T/p/recovery-update/xImage" ;;
	bigsystem) truncate -s 78643201 "$T/p/recovery-update/rootfs.squashfs" ;;
	model) model="Shanling Q2" ;;
	extra) echo x > "$T/p/recovery-update/more" ;;
	esac
	k=$(md5sum < "$T/p/recovery-update/xImage" | cut -c1-32)
	r=$(md5sum < "$T/p/recovery-update/rootfs.squashfs" | cut -c1-32)
	[ "$1" = md5 ] && r=00000000000000000000000000000000
	printf '%s\nV2.1-T\n%s  recovery-update/xImage\n%s  recovery-update/rootfs.squashfs\n' "$model" "$k" "$r" > "$T/p/firmware_v20.info"
	[ "$1" = noinfo ] && rm "$T/p/firmware_v20.info"
	[ "$1" = nokernel ] && rm "$T/p/recovery-update/xImage"
	( cd "$T/p" && tar cf "$T/update.bin" * )
	if [ "$1" = cut ]; then truncate -s 100000 "$T/update.bin"; fi
}
ok() { if eval "$2"; then echo "ok    $1"; else echo "FAIL  $1"; FAILED=1; fi; }
make_() { bash "$WB" make "$T/update.bin" "$T/out" > "$T/said" 2>&1; }
package right
ok "a right package is made into a kit" 'make_ && grep -q "^good: .*V2.1-T" "$T/said"'
ok "with the two files and nothing else" '[ "$(ls -A "$T/out/recovery-update" | sort | tr "\n" " ")" = "rootfs.squashfs xImage " ] && cmp -s "$T/good.sq" "$T/out/recovery-update/rootfs.squashfs"'
ok "a kit there already is not written over" '! make_'
ok "checked again" 'bash "$WB" check "$T/out" > /dev/null'
cp -r "$T/out" "$T/card" && printf x | dd of="$T/card/recovery-update/rootfs.squashfs" bs=1 seek=9000 conv=notrunc 2> /dev/null
ok "a copy with one byte changed is found out" '! bash "$WB" check "$T/card" > "$T/said" 2>&1'
rm -rf "$T/card" && cp -r "$T/out" "$T/card" && truncate -s 100 "$T/card/recovery-update/xImage"
ok "a copy cut short is found out" '! bash "$WB" check "$T/card" > "$T/said" 2>&1'
rm -rf "$T/card" && cp -r "$T/out" "$T/card" && rm "$T/card/recovery-update/xImage"
ok "a copy with a file missing is found out" '! bash "$WB" check "$T/card" > "$T/said" 2>&1'
rm -rf "$T/card" && cp -r "$T/out" "$T/card" && echo > "$T/card/SHA256SUMS"
ok "sums that name nothing are no sums" '! bash "$WB" check "$T/card" > "$T/said" 2>&1'
for spoil in md5 model noinfo nokernel notkernel notsquash damaged nodemo bigkernel bigsystem extra cut; do
	package $spoil
	ok "refused, and nothing made: $spoil" '! make_ && [ ! -e "$T/out" ] && grep -q "^way-back: " "$T/said"'
done
if [ $FAILED = 0 ]; then echo "M1PLUS_WAY_BACK_OK"; else exit 1; fi
