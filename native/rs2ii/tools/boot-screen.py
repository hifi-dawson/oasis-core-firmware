#!/usr/bin/env python3
"""The Oasis Core boot screen (D270), from the pictures in boot-screen/.

  boot-screen.py embed                  writes src/boot_screen.inc: the 480-wide pictures, for Boot logo's built-in choice
  boot-screen.py check                  the pictures are whole, at their sizes, and the .inc is made from them
  boot-screen.py image ROOT WxH PATH... in a system image unpacked at ROOT, each PATH (a JPEG, or a folder of them) becomes
                                        the picture for that screen. For the image scripts. Needs Pillow.

embed and check need only Python. Nothing here touches a player.
"""
import io
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
ART = HERE / 'boot-screen'
INC = HERE / 'src/boot_screen.inc'
SIZES = ((480, 800), (480, 720), (360, 640), (320, 480))
EMBEDDED = ((480, 800), (480, 720))  # the screens whose boot script can show a logo made on the player
PNG = b'\x89PNG\r\n\x1a\n'


def picture(w, h):
    return ART / f'boot-{w}x{h}.png'


def png_size(data):
    if data[:8] != PNG or data[12:16] != b'IHDR':
        raise SystemExit('not a PNG')
    return struct.unpack('>II', data[16:24])


def inc_text():
    out = ['/* Made by tools/boot-screen.py from boot-screen/: do not edit. */']
    for w, h in EMBEDDED:
        data = picture(w, h).read_bytes()
        out.append(f'static const unsigned char BOOT_SCREEN_{w}X{h}[{len(data)}] = {{')
        out += [''.join(f'{b},' for b in data[i:i + 32]) for i in range(0, len(data), 32)]
        out.append('};')
    return '\n'.join(out) + '\n'


def check():
    for w, h in SIZES:
        data = picture(w, h).read_bytes()
        if png_size(data) != (w, h) or data[-8:-4] != b'IEND':
            raise SystemExit(f'{picture(w, h).name} is not a whole {w}x{h} PNG')
    if not INC.is_file() or INC.read_text(encoding='ascii') != inc_text():
        raise SystemExit('src/boot_screen.inc is not made from boot-screen/: run tools/boot-screen.py embed')
    print('boot screen: all as it should be')


def image(root, size, paths):
    from PIL import Image
    w, h = (int(v) for v in size.split('x'))
    if (w, h) not in SIZES:
        raise SystemExit(f'no boot screen for {size}')
    # Baseline, with the colour at full resolution, as every boot picture these players ship is.
    out = io.BytesIO()
    Image.open(picture(w, h)).convert('RGB').save(out, 'JPEG', quality=95, subsampling=0, progressive=False, optimize=False)
    files = []
    for name in paths:
        p = Path(root) / name
        files += sorted(p.glob('*.jpeg')) if p.is_dir() else [p]
    if not files or any(not f.is_file() for f in files):
        raise SystemExit(f'boot pictures not found in the image: {paths}')
    for f in files:
        f.write_bytes(out.getvalue())
    print(f'boot screen {w}x{h}: {len(out.getvalue())} bytes, in {len(files)} files')


def main():
    a = sys.argv[1:]
    if a == ['embed']:
        INC.write_text(inc_text(), encoding='ascii', newline='\n')
    elif a == ['check']:
        check()
    elif len(a) >= 4 and a[0] == 'image':
        image(a[1], a[2], a[3:])
    else:
        raise SystemExit(__doc__)


main()
