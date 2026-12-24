#!/usr/bin/env python3
"""Letters as the same song check compares them (src/same_song.c, D461): each character of the basic plane as its
compatibility decomposition in lower case, without U+0300 to U+036F, and only its letters, digits and other marks.
Writes src/fold_table.inc: those left out, as ranges, and those that become something else. Hangul syllables are taken
apart by same_song.c itself, by their rule. The other products do the same with their own Unicode tables."""
import sys
import unicodedata
from pathlib import Path

KEPT = {'Lu', 'Ll', 'Lt', 'Lm', 'Lo', 'Nd', 'Nl', 'No', 'Mn', 'Mc', 'Me'}


def folded(c):
    s = ''.join(x for x in unicodedata.normalize('NFKD', c) if not 0x300 <= ord(x) <= 0x36F)
    s = unicodedata.normalize('NFKD', s.lower())
    s = ''.join(x for x in s if not 0x300 <= ord(x) <= 0x36F).replace('ς', 'σ')
    return ''.join(x for x in s if unicodedata.category(x) in KEPT)


out, maps, pool = [], [], []
for cp in range(0x80, 0x10000):
    if 0xAC00 <= cp <= 0xD7A3 or 0xD800 <= cp <= 0xF8FF:
        continue
    if unicodedata.category(chr(cp)) == 'Cn':
        continue  # not a character yet: as it is
    f = folded(chr(cp))
    if not f:
        if out and out[-1][1] == cp - 1:
            out[-1][1] = cp
        else:
            out.append([cp, cp])
    elif f != chr(cp):
        units = [ord(x) for x in f]
        if max(units) > 0xFFFF:
            continue  # three old forms of rare Chinese characters: as they are
        maps.append((cp, len(pool), len(units)))
        pool.extend(units)
assert len(pool) < 1 << 16


def lines(items, per):
    return ''.join('    ' + ' '.join(items[i:i + per]) + '\n' for i in range(0, len(items), per))


text = (f'/* Made by tools/fold-gen.py (Unicode {unicodedata.unidata_version}): do not edit. */\n'
        'static const uint16_t FOLD_OUT[][2] = {\n' + lines([f'{{0x{a:04X}, 0x{b:04X}}},' for a, b in out], 6) + '};\n'
        'static const struct {\n    uint16_t from, at;\n    uint8_t count;\n} FOLD_TO[] = {\n' +
        lines([f'{{0x{c:04X}, {a}, {n}}},' for c, a, n in maps], 6) + '};\n'
        'static const uint16_t FOLD_POOL[] = {\n' + lines([f'0x{u:04X},' for u in pool], 14) + '};\n')
path = Path(__file__).resolve().parent.parent / 'src/fold_table.inc'
path.write_text(text, encoding='utf-8', newline='\n')
print(f'{len(out)} ranges out, {len(maps)} changed, {len(pool)} units, {len(out) * 4 + len(maps) * 6 + len(pool) * 2} bytes', file=sys.stderr)
