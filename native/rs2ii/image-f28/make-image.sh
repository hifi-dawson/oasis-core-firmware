#!/bin/bash
# The Surfans F28 with ADB from boot (D274): Surfans' own firmware V2.5 (update.upt, md5 15fefc6c...) with two
# files added to its system and nothing else changed: /etc/init.d/S90adb (this folder's), which starts the
# firmware's own K90adb before the player, and /etc/oasis-image, which says what this image is. The kernel, the
# loader file, version.txt and the ISO around them are Surfans' bytes; the system image is unpacked, changed and
# packed again with its own UBIFS settings, then put back in the ISO in its place, and update.txt's sum for it
# changed. Oasis is not in it: this image is for reading the player over ADB.
#
#   image-f28/make-image.sh SOURCE.upt OUT.upt
#
# Writes OUT.upt and, beside it, OUT.manifest-diff (the system's entries that differ from the stock one's,
# which must be only the two added and the folders that hold them). Run in WSL, as root, with 7z, mtd-utils
# (mkfs.ubifs) and ubi_reader with python3-lzo (UBI_PY names its python, /root/tools-venv/bin/python3 by default).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="${1:?usage: $0 SOURCE.upt OUT.upt}"
OUT="${2:?usage: $0 SOURCE.upt OUT.upt}"
UBI_PY="${UBI_PY:-/root/tools-venv/bin/python3}"
UBI_BIN="$(dirname "$UBI_PY")"
STOCK_MD5=15fefc6c4d65436713e87e7b70fe0ff5   # F28_V2.5/update.upt as Surfans publish it
ROOTFS_MD5=a2ce2ed36f09aa6421f935924f853804  # its system.ubi, as its update.txt says
die() { echo "make-image: $*" >&2; exit 1; }

[ "$(id -u)" = 0 ] || die "run as root: the system's owners are kept"
[ -f "$SRC" ] || die "no $SRC"
[ "$(md5sum < "$SRC" | cut -d' ' -f1)" = "$STOCK_MD5" ] || die "$SRC is not the F28 V2.5 image this was made for"
grep -l $'\r' "$HERE/S90adb" && die "S90adb has carriage returns"
command -v mkfs.ubifs > /dev/null || die "no mkfs.ubifs (apt install mtd-utils)"

W="$(mktemp -d /root/oasis-build/f28-image.XXXXXX)"
trap 'rm -rf "$W"' EXIT
7z x -y -o"$W/iso" "$SRC" > /dev/null
I="$W/iso"
[ "$(md5sum < "$I/system.ubi" | cut -d' ' -f1)" = "$ROOTFS_MD5" ] || die "system.ubi does not match update.txt"
grep -q "md5=$ROOTFS_MD5" "$I/update.txt" || die "update.txt does not carry the system's sum"
grep -q 'name=k2p' "$I/version.txt" || die "version.txt is not the F28's (k2p)"

# The system, unpacked with its owners and modes kept, and checked to be the F28's.
"$UBI_BIN/ubireader_extract_files" -k -o "$W/root" "$I/system.ubi" > /dev/null
R="$W/root"
grep -q '<model>F28</model>' "$R/usr/resource/model_info.ini" || die "not the F28's system"
[ "$(sha256sum < "$R/etc/init.d/K90adb" | cut -d' ' -f1)" = 12ad20c53300c00cd501383e36bd5ed291283b1ca334380acac4e1458f5e974c ] ||
	die "K90adb is not the one read on 2026-11-17"
[ ! -e "$R/etc/init.d/S90adb" ] || die "the system already has an S90adb"
[ -x "$R/sbin/adbd" ] && [ -x "$R/sbin/adbserver.sh" ] || die "no adbd in the system"

# The two files, owned and moded as their neighbours are.
install -m 0775 -o 1002 -g 1002 "$HERE/S90adb" "$R/etc/init.d/S90adb"
printf 'Surfans F28 V2.5 (k2p 2025-09-08T10:39:00+08:00) with ADB from boot: Oasis Core image-f28 (D274)\n' > "$R/etc/oasis-image"
chown 1002:1002 "$R/etc/oasis-image"
chmod 0664 "$R/etc/oasis-image"

# Packed with the stock system's own settings (its superblock: min I/O 2048, LEB 126976, at most 1024 LEBs,
# LZO, fanout 8, r5 keys, 5 log LEBs, 1 orphan LEB, no space fixup).
mkfs.ubifs -r "$R" -o "$W/system.ubi" -m 2048 -e 126976 -c 1024 -x lzo -f 8 -k r5 -l 5 -p 1
"$UBI_PY" -I "$HERE/ubifs-manifest.py" "$I/system.ubi" > "$W/old.manifest"
"$UBI_PY" -I "$HERE/ubifs-manifest.py" "$W/system.ubi" > "$W/new.manifest" || die "the new system cannot be read back"
diff <(grep '^#super' "$W/old.manifest") <(grep '^#super' "$W/new.manifest") ||
	die "the new system's UBIFS settings differ from the stock one's (above)"
# Entries that differ, without the folders' sizes and link counts, which the two new files change.
diff <(grep -v '^#' "$W/old.manifest") <(grep -v '^#' "$W/new.manifest") > "$W/manifest-diff" || true
CHANGED="$(grep '^[<>]' "$W/manifest-diff" | cut -f1 | sed 's/^[<>] //' | sort -u | tr '\n' ' ')"
[ "$CHANGED" = "/etc /etc/init.d /etc/init.d/S90adb /etc/oasis-image " ] ||
	die "the new system differs from the stock one in more than the two files: $CHANGED"
for d in /etc /etc/init.d; do  # a folder may change only in its size
	diff <(grep -P "^$d\t" "$W/old.manifest" | cut -f1-5) <(grep -P "^$d\t" "$W/new.manifest" | cut -f1-5) > /dev/null ||
		die "$d changed in more than its size"
done

# Back in the ISO in the stock system's place: the same extent, its length and update.txt's sum changed, the
# rest of the old extent zeroed. The stock system is the ISO's first file and fills its extent, so the new one
# must be no longer.
OLD_SIZE="$(stat -c %s "$I/system.ubi")"
NEW_SIZE="$(stat -c %s "$W/system.ubi")"
[ "$NEW_SIZE" -le "$OLD_SIZE" ] || die "the new system ($NEW_SIZE) is longer than the stock one ($OLD_SIZE)"
NEW_MD5="$(md5sum < "$W/system.ubi" | cut -d' ' -f1)"
cp "$SRC" "$W/out.upt"
python3 - "$W/out.upt" "$W/system.ubi" "$ROOTFS_MD5" "$NEW_MD5" <<'EOF'
import struct, sys
path, sysimg, old_md5, new_md5 = sys.argv[1:]
iso = bytearray(open(path, 'rb').read())
new = open(sysimg, 'rb').read()
S = 2048
pvd = iso[16 * S:17 * S]
assert pvd[0:6] == b'\x01CD001', 'no primary volume descriptor'
root = pvd[156:156 + 34]
root_lba, root_len = struct.unpack_from('<I', root, 2)[0], struct.unpack_from('<I', root, 10)[0]
found = {}
off = root_lba * S
end = off + root_len
while off < end:
    n = iso[off]
    if n == 0:
        off = (off // S + 1) * S
        continue
    name = bytes(iso[off + 33:off + 33 + iso[off + 32]]).split(b';')[0].decode()
    found[name] = off
    off += n
for want in ('SYSTEM.UBI', 'UPDATE.TXT'):
    assert want in found, f'no {want} in the ISO root'
rec = found['SYSTEM.UBI']
lba, size = struct.unpack_from('<I', iso, rec + 2)[0], struct.unpack_from('<I', iso, rec + 10)[0]
assert len(new) <= size
iso[lba * S:lba * S + size] = new + bytes(size - len(new))
struct.pack_into('<I', iso, rec + 10, len(new))
struct.pack_into('>I', iso, rec + 14, len(new))
rec = found['UPDATE.TXT']
ulba, usize = struct.unpack_from('<I', iso, rec + 2)[0], struct.unpack_from('<I', iso, rec + 10)[0]
text = bytes(iso[ulba * S:ulba * S + usize])
assert text.count(old_md5.encode()) == 1, 'update.txt does not name the system sum once'
iso[ulba * S:ulba * S + usize] = text.replace(old_md5.encode(), new_md5.encode())
open(path, 'wb').write(iso)
EOF

# The image read back as the recovery would see it: every file but the two the same bytes as Surfans', the
# system matching update.txt.
7z x -y -o"$W/check" "$W/out.upt" > /dev/null
for f in uboot.bin uimage.bin version.txt _gitigno; do
	cmp -s "$I/$f" "$W/check/$f" || die "$f changed"
done
cmp -s "$W/system.ubi" "$W/check/system.ubi" || die "the system read back is not the one packed"
grep -q "md5=$NEW_MD5" "$W/check/update.txt" || die "update.txt does not carry the new system's sum"
grep -q "md5=$(md5sum < "$I/uimage.bin" | cut -d' ' -f1)" "$W/check/update.txt" || die "update.txt lost the kernel's sum"
[ "$(stat -c %s "$W/out.upt")" = "$(stat -c %s "$SRC")" ] || die "the ISO's length changed"

mkdir -p "$(dirname "$OUT")"
cp "$W/out.upt" "$OUT"
cp "$W/manifest-diff" "${OUT%.upt}.manifest-diff"
echo "make-image: $OUT"
echo "  md5 $(md5sum < "$OUT" | cut -d' ' -f1), sha256 $(sha256sum < "$OUT" | cut -d' ' -f1)"
echo "  system $NEW_SIZE bytes (stock $OLD_SIZE), md5 $NEW_MD5"
echo "  differs from the stock system in: $CHANGED"
