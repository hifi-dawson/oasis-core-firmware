"""Two M1 Plus packages compared file by file, with their owners, modes, links and device nodes: what a new image changes.

    compare.py OLD_UPDATE.BIN NEW_UPDATE.BIN

Reads the packages and nothing else. Run as root in WSL (unsquashfs makes the device nodes), with squashfs-tools.
"""
import hashlib
import os
import stat
import subprocess
import sys
import tempfile


def tree(root):
    out = {}
    for base, dirs, files in os.walk(root):
        for name in dirs + files:
            path = os.path.join(base, name)
            st = os.lstat(path)
            kind = stat.S_IFMT(st.st_mode)
            what = ''
            if stat.S_ISLNK(st.st_mode):
                what = os.readlink(path)
            elif stat.S_ISREG(st.st_mode):
                with open(path, 'rb') as f:
                    what = hashlib.sha256(f.read()).hexdigest()
            elif stat.S_ISCHR(st.st_mode) or stat.S_ISBLK(st.st_mode):
                what = str(st.st_rdev)
            out['/' + os.path.relpath(path, root)] = (kind, stat.S_IMODE(st.st_mode), st.st_uid, st.st_gid, what)
    return out


def unpack(package, into):
    subprocess.run(['tar', '-xf', package, '-C', into], check=True)
    subprocess.run(['unsquashfs', '-q', '-n', '-d', into + '/root', into + '/recovery-update/rootfs.squashfs'], check=True,
                   stdout=subprocess.DEVNULL)
    with open(into + '/recovery-update/xImage', 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest(), tree(into + '/root')


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    with tempfile.TemporaryDirectory(dir='/root/oasis-build') as w:
        os.mkdir(w + '/a')
        os.mkdir(w + '/b')
        kernel_a, a = unpack(sys.argv[1], w + '/a')
        kernel_b, b = unpack(sys.argv[2], w + '/b')
    print('kernel: ' + ('the same' if kernel_a == kernel_b else 'DIFFERENT'))
    gone, new, changed = sorted(set(a) - set(b)), sorted(set(b) - set(a)), sorted(p for p in a if p in b and a[p] != b[p])
    print(f'{len(a)} entries, {len(b)} after: {len(gone)} gone, {len(new)} new, {len(changed)} changed')
    for title, paths in (('gone', gone), ('new', new), ('changed', changed)):
        for p in paths:
            print(f'  {title:8}{p}' + (f'  mode {a[p][1]:o}->{b[p][1]:o} owner {a[p][2:4]}->{b[p][2:4]}' if title == 'changed' and a[p][1:4] != b[p][1:4] else ''))


if __name__ == '__main__':
    main()
