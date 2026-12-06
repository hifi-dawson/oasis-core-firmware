"""What the player's screen shows, to shot.png beside this file, and the end of its log.
Only the first page of the framebuffer can be read: the first line printed is the page
shown, and at 0,800 (0,720 on the R3 Pro II) the picture is the frame before.
"""
import subprocess
import sys
import zlib
import struct
from pathlib import Path

ADB = __import__('os').environ.get('OASIS_ADB', 'adb')
here = Path(__file__).parent
name = sys.argv[1] if len(sys.argv) > 1 else 'shot'
out = subprocess.run([ADB, 'shell',
                      'cat /sys/class/graphics/fb0/pan; dd if=/dev/fb0 of=/tmp/fb.raw bs=65536 2>/dev/null; '
                      'ls -la /tmp/fb.raw >/dev/null; grep -c . /tmp/oasis.log; '
                      'grep -E "OASIS_CRASH|Segmentation|OASIS_TOUCH" /tmp/oasis.log | tail -n 3 | cut -c1-110'],
                     capture_output=True, text=True).stdout
print(out.strip())
subprocess.run([ADB, 'pull', '/tmp/fb.raw', str(here / 'fb.raw')], capture_output=True)
subprocess.run([ADB, 'shell', 'rm -f /tmp/fb.raw; true'], capture_output=True)
raw = (here / 'fb.raw').read_bytes()
# 480x800, or 480x720 on the R3 Pro II (D171): half the framebuffer's virtual height, its two pages. A 640-tall one is
# the AP80 Pro Max's 360x640, at columns 60..419 of its 480 (D177): only those are kept.
size = subprocess.run([ADB, 'shell', 'cat /sys/class/graphics/fb0/virtual_size'], capture_output=True, text=True).stdout
w, h = 480, int(size.strip().split(',')[1]) // 2 if ',' in size else 800
x0, cw = (60, 360) if h == 640 else (0, w)
assert len(raw) >= w * h * 2, len(raw)
rows = []
for y in range(h):
    row = bytearray(b'\0')
    for x in range(x0, x0 + cw):
        v = raw[(y * w + x) * 2] | raw[(y * w + x) * 2 + 1] << 8
        row += bytes(((v >> 11 & 31) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
    rows.append(bytes(row))


def chunk(t, d):
    return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))


(here / f'{name}.png').write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', cw, h, 8, 2, 0, 0, 0))
                                   + chunk(b'IDAT', zlib.compress(b''.join(rows), 6)) + chunk(b'IEND', b''))
print('saved', name)
