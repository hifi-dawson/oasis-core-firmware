#!/bin/bash
# Two RS2 II images compared from their .upt files alone (image 10's stage 1, done again for image 11): each part's
# chunks checked as the recovery reads them (each chunk named after the md5 of the one before, the whole part's for
# the first, and listed in its ota_md5_ file; the joined part matching ota_update.in), then every entry of the two
# root filesystems compared by type, mode, owner, link target and contents, and the kernels by md5. Prints what
# differs and the vermagic of every driver in the second. Nothing is written outside a folder of its own in /tmp.
# In WSL, as root:
#
#   tools/rs2ii_image_compare.sh OLD.upt NEW.upt
set -euo pipefail
A=${1:?the image to compare against}
B=${2:?the new image}
T=$(mktemp -d /tmp/image-compare.XXXXXX)
trap 'rm -rf "$T"' EXIT
MODINFO=$(command -v modinfo || echo /sbin/modinfo)

unpack() { # $1 image, $2 name
	local d="$T/$2"
	7z x "$1" -o"$d/iso" -y > /dev/null
	python3 - "$d/iso/ota_v0" "$d" <<'EOF'
import glob, hashlib, os, re, sys
o, out = sys.argv[1:]
text = open(os.path.join(o, 'ota_update.in')).read().replace('\r', '')
entries = {}
for block in text.split('\n\n'):
    kv = dict(l.split('=', 1) for l in block.strip().splitlines() if '=' in l)
    if 'img_name' in kv:
        entries[kv['img_name']] = (int(kv['img_size']), kv['img_md5'])
for name, (size, md5) in entries.items():
    chunks = sorted(glob.glob(os.path.join(o, name + '.[0-9][0-9][0-9][0-9].*')))
    listed = open(os.path.join(o, 'ota_md5_%s.%s' % (name, md5))).read().split()
    before, joined = md5, b''
    for i, c in enumerate(chunks):
        n, want = re.match(r'.*\.(\d{4})\.([0-9a-f]{32})$', c).groups()
        assert int(n) == i, '%s: chunk %d out of order' % (name, i)
        assert want == before, '%s: chunk %d is not named after the one before' % (name, i)
        data = open(c, 'rb').read()
        before = hashlib.md5(data).hexdigest()
        assert listed[i] == before, '%s: chunk %d is not the md5 its list has' % (name, i)
        joined += data
    assert len(listed) == len(chunks), '%s: the list has %d, there are %d chunks' % (name, len(listed), len(chunks))
    assert len(joined) == size and hashlib.md5(joined).hexdigest() == md5, '%s: joined, not ota_update.in' % name
    open(os.path.join(out, name), 'wb').write(joined)
    print('  %s: %d chunks, %d bytes, md5 %s: whole' % (name, len(chunks), size, md5))
EOF
	unsquashfs -n -d "$d/root" "$d/rootfs.squashfs" > /dev/null
	unsquashfs -lln "$d/rootfs.squashfs" | sed -n 's|^\([^ ]*\) *\([0-9]*\)/\([0-9]*\) .*squashfs-root\(.*\)$|\4 \1 \2 \3|p' | sort > "$d/list"
}
echo "$A"; unpack "$A" a
echo "$B"; unpack "$B" b
echo "kernel: $(md5sum < "$T/a/xImage" | cut -c1-32) -> $(md5sum < "$T/b/xImage" | cut -c1-32)"
echo "outside ota_v0:"; diff <(cd "$T/a/iso" && find . -path ./ota_v0 -prune -o -type f -print | sort | xargs md5sum) \
	<(cd "$T/b/iso" && find . -path ./ota_v0 -prune -o -type f -print | sort | xargs md5sum) && echo "  the same"
python3 - "$T/a" "$T/b" <<'EOF'
import hashlib, os, sys
a, b = sys.argv[1:]
def listing(d):
    out = {}
    for line in open(os.path.join(d, 'list')):
        path, mode, uid, gid = line.rstrip('\n').rsplit(' ', 3)
        out[path or '/'] = (mode, uid, gid)
    return out
def what(root, path):
    p = root + path
    if os.path.islink(p):
        return 'link ' + os.readlink(p)
    if os.path.isfile(p):
        return hashlib.sha256(open(p, 'rb').read()).hexdigest()
    return 'dir' if os.path.isdir(p) else 'other'
la, lb = listing(a), listing(b)
print('entries: %d -> %d' % (len(la), len(lb)))
kept = 0
for path in sorted(set(la) | set(lb)):
    if path not in lb:
        print('  gone:    %s' % path); continue
    if path not in la:
        print('  new:     %s %s %s/%s %s' % (path, lb[path][0], lb[path][1], lb[path][2], what(b + '/root', path)[:8])); continue
    if la[path] != lb[path]:
        print('  mode/owner: %s %s -> %s' % (path, la[path], lb[path])); continue
    x, y = what(a + '/root', path), what(b + '/root', path)
    if x != y:
        print('  changed: %s %s -> %s' % (path, x[:8], y[:8]))
    else:
        kept += 1
print('the same in type, mode, owner, link and contents: %d' % kept)
EOF
echo "vermagic, the second image's drivers:"
for k in "$T"/b/root/module_driver/*.ko; do
	"$MODINFO" -F vermagic "$k" 2> /dev/null || strings "$k" | sed -n 's/^vermagic=//p'
done | sort | uniq -c
echo "drivers: $(ls "$T"/b/root/module_driver/*.ko | wc -l)"
echo "kernel header (uImage name): $(dd if="$T/b/xImage" bs=1 skip=32 count=32 2> /dev/null | tr -d "\0")"
