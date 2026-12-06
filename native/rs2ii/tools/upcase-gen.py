#!/usr/bin/env python3
"""exFAT's up-case table for Format card (D292): writes src/exfat_upcase.inc.

Each character of the Basic Multilingual Plane maps to its capital by Unicode's simple mapping (one character to one;
a character whose capital is more than one, as the German sharp s, stays itself; surrogates stay themselves), the
rule Oasis Core for Windows' formatter uses (.NET's ToUpperInvariant). Compressed as the exFAT specification allows:
each run of characters that are their own capitals is 0xFFFF and the run's length.

    python3 tools/upcase-gen.py          # write it
    python3 tools/upcase-gen.py check    # say whether the file is what this makes
"""
import sys
import unicodedata
from pathlib import Path

here = Path(__file__).resolve().parent.parent


def up(c):
    if 0xD800 <= c <= 0xDFFF:
        return c
    u = chr(c).upper()
    return ord(u) if len(u) == 1 and ord(u) <= 0xFFFF else c


def table():
    out, c = [], 0
    while c <= 0xFFFF:
        if up(c) == c:
            run = 0
            while c + run <= 0xFFFF and up(c + run) == c + run and run < 0xFFFF:
                run += 1
            out += [0xFFFF, run]
            c += run
        else:
            out.append(up(c))
            c += 1
    return out


def text():
    t = table()
    lines = [f'/* Made by tools/upcase-gen.py (Unicode {unicodedata.unidata_version}): do not edit. {len(t)} entries. */']
    for i in range(0, len(t), 12):
        lines.append(' '.join(f'0x{v:04X},' for v in t[i:i + 12]))
    return '\n'.join(lines) + '\n'


path = here / 'src/exfat_upcase.inc'
if sys.argv[1:] == ['check']:
    have = path.read_text(encoding='utf-8') if path.exists() else ''
    # The Unicode version in the first line is the maker's: only the table itself is compared.
    same = have.split('\n', 1)[-1] == text().split('\n', 1)[-1]
    print('exfat_upcase.inc', 'matches' if same else 'differs')
    sys.exit(0 if same else 1)
path.write_text(text(), encoding='utf-8', newline='\n')
print('wrote', path, len(table()), 'entries')
