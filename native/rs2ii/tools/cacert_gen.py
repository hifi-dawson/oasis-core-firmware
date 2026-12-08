#!/usr/bin/env python3
"""The certificate list Oasis carries (D337), as C: vendor/cacert/cacert.pem into src/cacert.inc.

  cacert_gen.py            writes src/cacert.inc
  cacert_gen.py --check    says whether src/cacert.inc is what the list makes (tools/asan-check.sh runs it)

The list is Mozilla's, as curl extracts it (https://curl.se/docs/caextract.html), the same file Sonix's packer puts in
its images at /etc/ssl/cert.pem. Its data is under the MPL 2.0 (licenses/MPL-2.0.txt). To bring it up to date, put the
new cacert.pem in vendor/cacert/, run this, and say which in docs/THIRD-PARTY.md.
"""
from pathlib import Path
import hashlib, sys

HERE = Path(__file__).resolve().parent.parent
PEM = HERE / 'vendor' / 'cacert' / 'cacert.pem'
INC = HERE / 'src' / 'cacert.inc'


def made():
    data = PEM.read_bytes()
    text = data.decode('latin-1')  # byte for byte: the names in its comments are UTF-8, written below as octal
    dated = next((l[len('## Certificate data from Mozilla as of: '):] for l in text.splitlines()
                  if l.startswith('## Certificate data from Mozilla as of: ')), 'an unknown date')
    out = ['/* Mozilla\'s certificate list as curl extracts it, of ' + dated + ', for HTTPS on a player whose own system has',
           ' * none (D337). Made by tools/cacert_gen.py from vendor/cacert/cacert.pem, SHA-256',
           ' * ' + hashlib.sha256(data).hexdigest() + ', ' + str(text.count('BEGIN CERTIFICATE')) + ' roots.',
           ' * Do not change it here: change the list and run the tool. MPL 2.0 (licenses/MPL-2.0.txt). */',
           'static const char oasis_cacert[] =']
    lines = text.split('\n')
    if lines and lines[-1] == '':
        lines.pop()
    for line in lines:
        if any(ord(c) < 32 for c in line):
            raise SystemExit(f'cacert_gen.py: a line it cannot write as C: {line!r}')
        c = ''.join('\\' + c if c in '\\"' else c if ord(c) < 127 else f'\\{ord(c):03o}' for c in line)
        out.append('    "' + c + '\\n"')
    out[-1] += ';'
    return '\n'.join(out) + '\n'


def main():
    want = made()
    if '--check' in sys.argv[1:]:
        have = INC.read_text(encoding='ascii') if INC.exists() else ''
        if have != want:
            raise SystemExit('cacert_gen.py: src/cacert.inc is not what vendor/cacert/cacert.pem makes: run tools/cacert_gen.py')
        print('cacert_gen.py: src/cacert.inc is the list')
        return
    INC.write_text(want, encoding='ascii', newline='\n')
    print(f'cacert_gen.py: wrote {INC}')


if __name__ == '__main__':
    main()
