#!/usr/bin/env python3
"""The RS2 II's 1.3 volume law as Sonix's darwinvol.c compiles it (volume-law-test --dump), held against HiBy's own
files (D357): ot_devices.json's HDB list and ANALOG_VOLUME_TRIM_DB10 for every volume, and the chip's level at each
index from the two stages of nju72315_2stages_* in volume_nju72315.ko, 1.2's and 1.3's, at all three gains.

    volume-law-test --dump | python3 tools/volume-law-check.py HIBY12_ROOT HIBY13_ROOT

where each ROOT is an unpacked system image (module_driver/, usr/resource/ot_devices.json).
"""
import hashlib, json, struct, subprocess, sys

KO = {'1.2': 'b0fb73ef9c3db07bbb736aa39dc50a21bceed336cc6affa5546b53c772476ce9',
      '1.3': '0958d1f3e2dc8832e3220b5227387cae1774aad783f0f2205c63edc32a310173'}


def chip_tables(path, version):
    """{gain: [tenths of a dB at each index]}, the two stages added, read through the driver's own symbols."""
    data = open(path, 'rb').read()
    assert hashlib.sha256(data).hexdigest() == KO[version], '%s is not HiBy %s\'s volume_nju72315.ko' % (path, version)
    # .rodata's place in the file, from the section headers (32-bit little-endian ELF)
    shoff, = struct.unpack_from('<I', data, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from('<HHH', data, 0x2e)
    def section(i):
        return struct.unpack_from('<IIIIIIIIII', data, shoff + i * shentsize)
    names = section(shstrndx)[4]
    def name(i):
        off = names + section(i)[0]
        return data[off:data.index(b'\0', off)].decode()
    secs = {name(i): section(i) for i in range(shnum)}
    rodata = secs['.rodata'][4]
    symtab, strtab = secs['.symtab'], secs['.strtab'][4]
    tables = {}
    for i in range(symtab[5] // 16):
        st_name, value, size, info, other, shndx = struct.unpack_from('<IIIBBH', data, symtab[4] + i * 16)
        sym = data[strtab + st_name:data.index(b'\0', strtab + st_name)].decode()
        if sym.startswith('nju72315_2stages_'):
            tables[sym] = struct.unpack_from('<%di' % (size // 4), data, rodata + value)
    out = {}
    for gain, suffix in (('high', ''), ('middle', '_mg'), ('low', '_lg')):
        a, b = tables['nju72315_2stages_1' + suffix], tables['nju72315_2stages_2' + suffix]
        out[gain] = [x + y for x, y in zip(a, b)]
    return out


def main(old_root, new_root):
    old = chip_tables(old_root + '/module_driver/volume_nju72315.ko', '1.2')
    new = chip_tables(new_root + '/module_driver/volume_nju72315.ko', '1.3')
    assert len(old['high']) == 51 and len(new['high']) == 53, 'the tables are not 51 and 53 long'
    j = json.load(open(new_root + '/usr/resource/ot_devices.json'))
    hw = next(v for v in j['VOLUMES'] if v['Name'] == 'HW')
    hdb = {g['Name']: g['Values'] for g in hw['Gains']}
    assert hdb['HDB'] == hdb['MDB'] == hdb['LDB'], 'the three gains\' lists differ'
    trim = j['ANALOG_VOLUME_TRIM_DB10']
    fine, half = {}, {}
    for line in sys.stdin:
        p = line.split()
        if p[0] == 'volume':
            fine[int(p[1])] = (int(p[3]), int(p[5]), int(p[7]))
        elif p[0] == 'half':
            half[int(p[1])] = int(p[3])
    assert len(fine) == 101 and len(half) == 101, 'not a whole dump'
    bad = 0
    for v in range(101):
        chip, t, db10 = fine[v]
        want = new['high'][hdb['HDB'][v]] + trim[v] if v else -100000
        if (chip, t, db10) != (hdb['HDB'][v], trim[v], want):
            print('volume %d: compiled chip %d trim %d %d, HiBy chip %d trim %d %d' %
                  (v, chip, t, db10, hdb['HDB'][v], trim[v], want))
            bad += 1
    for p in range(101):
        raw = (p + 1) // 2
        want = old['high'][raw] if raw else -100000
        if half[p] != want:
            print('1.2 percent %d: compiled %d, HiBy %d' % (p, half[p], want))
            bad += 1
    # The conversion is by the high-gain level; it holds at the other two gains only if both drivers agree there
    # on which old index is which new one. Each old index's level at each gain is found at one new index.
    for gain in ('high', 'middle', 'low'):
        for i, level in enumerate(old[gain]):
            j = i if i <= 10 else (12 if i == 11 else i + 2)
            if new[gain][j] != level:
                print('%s gain: 1.2 index %d (%d) is not 1.3 index %d (%d)' % (gain, i, level, j, new[gain][j]))
                bad += 1
    if bad:
        sys.exit('volume-law-check: %d differ' % bad)
    print('volume-law-check: every volume\'s chip index and trim are HiBy 1.3\'s, both chip tables are the drivers\', '
          'and each 1.2 index is one 1.3 index at all three gains')


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
