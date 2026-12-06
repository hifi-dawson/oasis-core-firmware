#!/bin/bash
# The Surfans F28 from the PC over ADB, while Oasis runs alone on it (D276, D261), as m1remote.sh is for the M1 Plus.
# In WSL, through /root/oasis-build/adbw (ADB_PLAYER=F28), whose Windows adb.exe reads and writes files only under
# /mnt/<drive>: they go through the Windows temp folder.
#
#   f28remote.sh key CODE              a key press and release on gpio-keys (116 power, 164 play, 163 next, 165 previous)
#   f28remote.sh hold CODE [MS]        a key held for MS (1500): power held a second opens the power menu (D76)
#   f28remote.sh wheel up|down [N]     the volume ring, N detents (sa-ring-keys, 106 and 105)
#   f28remote.sh tap X Y [MS] | drag X Y DX DY [STEPS]   tools/touch.py, in the screen's own pixels
#   f28remote.sh regs                  the ES9018K2M's registers 0 to 16 as its driver last wrote them
#   f28remote.sh page [OUT.png] [DIR]  the screen, read from the framebuffer (RGB565 in each pixel's low half), and
#                                      the offscreen renders in DIR (f28-*.png) it is nearest to, by numbers alone
#   f28remote.sh log [N]               the last N lines of Oasis's log
#
# Taps reach Oasis only with the screen on. Keys and taps are written into their input devices, which Oasis holds, so
# they reach Oasis and nothing else. The F28 has no /dev/i2c-*: the converter's registers are read from the driver's
# own copy of them in memory, pairs of (register, value) words from physical 0x68e720 (D261); each pair's register
# number is checked, so a kernel where the copy is elsewhere says so rather than reading something else.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
A=${OASIS_ADBW:-/root/oasis-build/adbw}
export ADB_PLAYER=F28
WT=${OASIS_WIN_TMP:-$(wslpath "$(cmd.exe /c echo %TEMP% 2> /dev/null | tr -d '\r')")}/oasis-f28remote
mkdir -p "$WT"
ev() { python3 -I -c "import struct,sys; sys.stdout.buffer.write(b''.join(struct.pack('<IIHHi',0,0,*map(int,e.split(','))) for e in sys.argv[1:]))" "$@"; }
send() { # DEVICE_NAME FILE: written into the input device of that name on the player
  $A push "$2" /tmp/f28remote.bin > /dev/null
  $A shell "for e in /sys/class/input/event*; do [ \"\$(cat \$e/device/name)\" = '$1' ] && cat /tmp/f28remote.bin > /dev/input/\${e##*/}; done; rm -f /tmp/f28remote.bin"
}
key() { ev "1,$2,1" "0,0,0" "1,$2,0" "0,0,0" > "$WT/key.bin"; send "$1" "$WT/key.bin"; }
hold() { # DEVICE CODE MS: pressed, held on the player itself for MS, released
  ev "1,$2,1" "0,0,0" > "$WT/down.bin"
  ev "1,$2,0" "0,0,0" > "$WT/up.bin"
  $A push "$WT/down.bin" /tmp/f28down.bin > /dev/null
  $A push "$WT/up.bin" /tmp/f28up.bin > /dev/null
  $A shell "for e in /sys/class/input/event*; do [ \"\$(cat \$e/device/name)\" = '$1' ] && D=/dev/input/\${e##*/}; done; cat /tmp/f28down.bin > \$D; usleep $(($3 * 1000)); cat /tmp/f28up.bin > \$D; rm -f /tmp/f28down.bin /tmp/f28up.bin"
}
case "${1:-}" in
key) key gpio-keys "$2" ;;
hold) hold gpio-keys "$2" "${3:-1500}" ;;
wheel)
  code=$([ "$2" = up ] && echo 106 || echo 105)
  for _ in $(seq "${3:-1}"); do key sa-ring-keys "$code"; done ;;
tap | drag) TMPDIR=$WT OASIS_ADB=$A python3 -I "$HERE/touch.py" "$@" ;;
regs)
  $A shell 'dd if=/dev/mem bs=8 skip=$((0x68e720/8)) count=17 2>/dev/null | hexdump -v -e "2/4 \"%u \" \"\n\""' |
    tr -d '\r' | awk '$1 != NR - 1 { print "register copy not where expected: pair " NR - 1 " says " $1; bad = 1; exit 1 }
      { printf "%s%d=0x%02x", (NR > 1 ? " " : ""), $1, $2 } END { if (!bad) print "" }' ;;
page)
  out=${2:-$WT/page.png}
  dir=${3:-$(ls -d "$HERE"/../evidence/sonix-screens-* | sort | tail -n 1)}
  $A shell 'dd if=/dev/fb0 of=/tmp/f28page.raw bs=614400 count=1 2>/dev/null' > /dev/null
  $A pull /tmp/f28page.raw "$WT/page.raw" > /dev/null
  $A shell 'rm -f /tmp/f28page.raw' > /dev/null
  python3 -I - "$WT/page.raw" "$out" "$dir" <<'EOF'
import sys, glob, os
from PIL import Image
raw = open(sys.argv[1], "rb").read()
w, h = 320, 480
px = bytearray()
for i in range(0, w * h * 4, 4):
    v = raw[i] | raw[i + 1] << 8
    px += bytes(((v >> 11 & 31) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
page = Image.frombytes("RGB", (w, h), bytes(px))
page.save(sys.argv[2])
# By the page's edges, not its colours: the renders are in the day colours, and the player may be in the night's.
# Edges at half size, then the share of edge pixels in each 8x8 block, compared block by block (0 the same, 1 none).
def edges(im):
    g = im.convert("L").resize((160, 240), Image.BILINEAR).tobytes()
    e = [0] * (160 * 240)
    for y in range(239):
        for x in range(159):
            i = y * 160 + x
            e[i] = abs(g[i + 1] - g[i]) + abs(g[i + 160] - g[i]) > 24
    return [sum(e[(by * 8 + y) * 160 + bx * 8 + x] for y in range(8) for x in range(8)) / 64
            for by in range(30) for bx in range(20)]
def apart(a, b):
    return sum(abs(p - q) for p, q in zip(a, b)) / max(sum(a) + sum(b), 1e-9)
here = edges(page)
near = sorted((apart(here, edges(Image.open(f))), os.path.basename(f)[:-4])
              for f in glob.glob(os.path.join(sys.argv[3], "f28-*.png")))
mean = sum(page.convert("L").tobytes()) / (w * h)
print("page mean=%.0f nearest: %s" % (mean, ", ".join("%s %.2f" % (n, d) for d, n in near[:3])))
EOF
  ;;
log) $A shell "tail -n ${2:-40} /tmp/oasis.log" ;;
*) sed -n '2,17p' "$0"; exit 2 ;;
esac
