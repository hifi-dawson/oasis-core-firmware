"""A finger on the player from the PC: writes touch events into its input device (D80).
A small drag is a tap, and a tap lands on whatever is there: use it on a screen you
have just looked at, one step at a time.

touch.py tap X Y [hold_ms]
touch.py drag X Y DX DY [steps]
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ADB = __import__('os').environ.get('OASIS_ADB', 'adb')
EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
BTN_TOUCH, MT_X, MT_Y, MT_ID = 0x14a, 0x35, 0x36, 0x39
ABS_X, ABS_Y, ABS_PRESSURE = 0x00, 0x01, 0x18
# The touch panel, found on the player by its name (src/device.c): event4 on the RS2 II, event1 on the R1
# and the R3 Pro II, with the most each reports across and down, and the screen's height. Taps are given in
# screen pixels and scaled to it. The R1's says 720x1280 but reports screen pixels (src/device.c); the
# R3 Pro II's screen is 720 tall and its panel reports its pixels (D171). The AP80 Pro Max's is the R1's hyn_ts and
# reports its 360x640 screen's pixels the same way (D177): its taps map one to one, given in its own pixels.
# The M1 Plus's Goodix-CTP reports its 320x480 screen's pixels and says a finger by ABS_PRESSURE alone, with no
# BTN_TOUCH or multi-touch positions (D200): its taps are given in its own pixels and sent as it sends them (D206).
# The Surfans F28's cst3xxx is single touch: ABS_X and ABS_Y in its 320x480 screen's pixels, and BTN_TOUCH for the
# finger, with no multi-touch positions (D275): its taps are given in its own pixels and sent so.
PANELS = {'sitronix_ts_i2c': (479, 799, 800), 'hyn_ts': (479, 799, 800), 'goodix-ts': (479, 719, 720),
          'Goodix-CTP': (479, 799, 800), 'cst3xxx': (479, 799, 800)}
PRESSURE_ONLY = {'Goodix-CTP'}
SINGLE = {'cst3xxx'}
FIND = ('D=$(for e in /sys/class/input/event*; do case "$(cat $e/device/name)" in '
        + '|'.join(PANELS) + ') echo /dev/input/${e##*/};; esac; done | head -n 1); [ -n "$D" ] || exit 1')
HERE = '/tmp/oasis-touch'


def ev(kind, code, value):
    return struct.pack('<IIHHi', 0, 0, kind, code, value)


SYN = ev(EV_SYN, 0, 0)


def panel():
    """The most the player's panel reports across and down; whether it says a finger by pressure alone."""
    global PRESSURE, ONE
    names = subprocess.run([ADB, 'shell', 'cat /sys/class/input/event*/device/name'], capture_output=True,
                           text=True).stdout.split()
    name = next(n for n in names if n in PANELS)
    PRESSURE = name in PRESSURE_ONLY
    ONE = name in SINGLE
    return PANELS[name]


SCALE = None
PRESSURE = None
ONE = None


def raw(x, y):
    global SCALE
    SCALE = SCALE or panel()
    return x * SCALE[0] // 479, y * SCALE[1] // (SCALE[2] - 1)


def press(x, y):
    x, y = raw(x, y)
    if PRESSURE:
        return ev(EV_ABS, ABS_X, x) + ev(EV_ABS, ABS_Y, y) + ev(EV_ABS, ABS_PRESSURE, 1) + SYN
    if ONE:
        return ev(EV_ABS, ABS_X, x) + ev(EV_ABS, ABS_Y, y) + ev(EV_KEY, BTN_TOUCH, 1) + SYN
    return ev(EV_ABS, MT_ID, 1) + ev(EV_ABS, MT_X, x) + ev(EV_ABS, MT_Y, y) + ev(EV_KEY, BTN_TOUCH, 1) + SYN


def move(x, y):
    x, y = raw(x, y)
    if PRESSURE or ONE:
        return ev(EV_ABS, ABS_X, x) + ev(EV_ABS, ABS_Y, y) + SYN
    return ev(EV_ABS, MT_X, x) + ev(EV_ABS, MT_Y, y) + SYN


def release():
    if PRESSURE:
        return ev(EV_ABS, ABS_PRESSURE, 0) + SYN
    if ONE:
        return ev(EV_KEY, BTN_TOUCH, 0) + SYN
    return ev(EV_ABS, MT_ID, -1) + ev(EV_KEY, BTN_TOUCH, 0) + SYN


def run(steps):
    """steps: (bytes, wait in ms afterwards)."""
    with tempfile.TemporaryDirectory() as d:
        script = [f'mkdir -p {HERE}']
        for i, (data, _) in enumerate(steps):
            (Path(d) / f'{i}.bin').write_bytes(data)
        lines = ['#!/bin/sh', FIND]
        for i, (_, wait) in enumerate(steps):
            lines.append(f'cat {HERE}/{i}.bin > "$D"')
            if wait:
                lines.append(f'usleep {wait * 1000}')
        (Path(d) / 'go.sh').write_text('\n'.join(lines) + '\n', newline='\n')
        subprocess.run([ADB, 'shell', f'mkdir -p {HERE}'], check=True)
        subprocess.run([ADB, 'push', f'{d}/.', HERE], check=True, capture_output=True,
                       env={**__import__('os').environ, 'MSYS_NO_PATHCONV': '1'})
        subprocess.run([ADB, 'shell', f'sh {HERE}/go.sh; rm -rf {HERE}'], check=True)


def main():
    a = sys.argv[1:]
    if a[0] == 'tap':
        x, y = int(a[1]), int(a[2])
        hold = int(a[3]) if len(a) > 3 else 60
        run([(press(x, y), hold), (release(), 0)])
    elif a[0] == 'drag':
        x, y, dx, dy = (int(v) for v in a[1:5])
        n = int(a[5]) if len(a) > 5 else 12
        steps = [(press(x, y), 40)]
        for i in range(1, n + 1):
            steps.append((move(x + dx * i // n, y + dy * i // n), 24))
        steps.append((release(), 0))
        run(steps)
    else:
        sys.exit(__doc__)


main()
