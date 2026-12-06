"""A button on the player from the PC: writes key presses into its input device, as touch.py does
touches. For a session that holds the buttons, so nothing else on the player sees them.

keys.py DEVICE_NAME CODE [times] [gap_ms]

DEVICE_NAME is the input's name ("jz adc keyboard", "md-gpio-keys"); CODE a Linux key code
(114 volume down, 115 volume up, 163 next, 164 play/pause, 116 power). Each time is a press and a
release, 40 ms apart.
"""
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ADB = os.environ.get('OASIS_ADB', 'adb')
EV_SYN, EV_KEY = 0, 1
HERE = '/tmp/oasis-keys'


def ev(kind, code, value):
    return struct.pack('<IIHHi', 0, 0, kind, code, value)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    name, code = sys.argv[1], int(sys.argv[2])
    times = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    gap = int(sys.argv[4]) if len(sys.argv) > 4 else 120
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / 'down.bin').write_bytes(ev(EV_KEY, code, 1) + ev(EV_SYN, 0, 0))
        (Path(d) / 'up.bin').write_bytes(ev(EV_KEY, code, 0) + ev(EV_SYN, 0, 0))
        find = (f'D=$(for e in /sys/class/input/event*; do [ "$(cat $e/device/name)" = "{name}" ] && '
                'echo /dev/input/${e##*/}; done | head -n 1); [ -n "$D" ] || { echo "no input named ' + name + '"; exit 1; }')
        lines = ['#!/bin/sh', find, f'i=0; while [ $i -lt {times} ]; do',
                 f'  cat {HERE}/down.bin > "$D"; usleep 40000; cat {HERE}/up.bin > "$D"; usleep {gap * 1000}',
                 '  i=$((i + 1)); done', 'echo "sent $i to $D"']
        (Path(d) / 'go.sh').write_text('\n'.join(lines) + '\n', newline='\n')
        subprocess.run([ADB, 'shell', f'mkdir -p {HERE}'], check=True)
        for f in ('down.bin', 'up.bin', 'go.sh'):  # one at a time: a folder's "/." does not cross from WSL
            subprocess.run([ADB, 'push', str(Path(d) / f), f'{HERE}/{f}'], check=True, capture_output=True,
                           env={**os.environ, 'MSYS_NO_PATHCONV': '1'})
        print(subprocess.run([ADB, 'shell', f'sh {HERE}/go.sh; rm -rf {HERE}'], capture_output=True,
                             text=True).stdout.strip())


main()
