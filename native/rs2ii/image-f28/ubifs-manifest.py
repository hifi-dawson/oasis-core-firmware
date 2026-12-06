"""Every entry of a UBIFS image, read from the image itself (not from an unpacked copy), one line each:

  path  type  mode  uid:gid  nlink  size  sha256-or-link-target

and the superblock's settings first, so two images can be compared line by line (diff). Read only.

  ubifs-manifest.py IMAGE.ubifs

Needs ubi_reader (pip install ubi_reader) and, for LZO, python3-lzo.
"""
import hashlib
import stat
import sys

from ubireader.ubi_io import ubi_file
from ubireader.ubifs import ubifs as Ubifs, walk
from ubireader.ubifs.misc import process_reg_file
from ubireader.utils import guess_leb_size
from ubireader import settings

settings.logging_on = False
settings.warn_only_block_read_errors = False


def main(path):
    leb = guess_leb_size(path)
    with open(path, 'rb') as f:
        f.seek(0, 2)
        end = f.tell()
    fs = Ubifs(ubi_file(path, leb, 0, end))
    sb = fs.superblock_node
    for k in ('fmt_version', 'min_io_size', 'leb_size', 'max_leb_cnt', 'default_compr', 'key_hash', 'key_fmt',
              'fanout', 'log_lebs', 'lpt_lebs', 'orph_lebs', 'jhead_cnt', 'lsave_cnt', 'max_bud_bytes', 'rp_size',
              'flags', 'time_gran', 'ro_compat_version'):
        print(f'#super {k} {getattr(sb, k)}')
    inodes, bad = {}, []
    walk.index(fs, fs.master_node.root_lnum, fs.master_node.root_offs, inodes, bad)
    if bad:
        print(f'#bad-blocks {bad}')
    errors = []

    def line(p, ino_num):
        i = inodes[ino_num]
        n = i['ino']
        m = n.mode
        if stat.S_ISDIR(m):
            kind, what = 'dir', '-'
        elif stat.S_ISLNK(m):
            kind, what = 'link', bytes(n.data).decode(errors='replace')
        elif stat.S_ISREG(m):
            kind = 'file'
            try:
                what = hashlib.sha256(process_reg_file(fs, i, p, inodes)).hexdigest()
            except Exception as e:  # noqa: BLE001 - reported, not hidden
                what = f'UNREADABLE({e})'
                errors.append(p)
        elif stat.S_ISCHR(m) or stat.S_ISBLK(m):
            kind, what = ('chr' if stat.S_ISCHR(m) else 'blk'), bytes(n.data).hex()
        else:
            kind, what = 'other', '-'
        print(f'{p}\t{kind}\t{stat.S_IMODE(m):04o}\t{n.uid}:{n.gid}\t{n.nlink}\t{n.size}\t{what}')

    def walk_dir(p, ino_num):
        for d in sorted(inodes[ino_num].get('dent', []), key=lambda d: d.name):
            child = (p.rstrip('/') + '/' + d.name)
            if d.inum not in inodes:
                print(f'{child}\tMISSING-INODE {d.inum}')
                errors.append(child)
                continue
            line(child, d.inum)
            if stat.S_ISDIR(inodes[d.inum]['ino'].mode):
                walk_dir(child, d.inum)

    line('/', 1)
    walk_dir('/', 1)
    if errors:
        print(f'#errors {len(errors)}', file=sys.stderr)
        sys.exit(1)


if __name__ == '__main__':
    main(sys.argv[1])
