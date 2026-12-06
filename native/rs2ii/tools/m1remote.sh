#!/bin/bash
# The M1 Plus from the PC over ADB, while Oasis runs from its card (D206). In WSL, through /root/oasis-build/adbw
# (ADB_PLAYER=M1PLUS), whose Windows adb.exe reads and writes files only under /mnt/<drive>: they go through the
# Windows temp folder.
#
#   m1remote.sh shot OUT.png          the page the screen shows (tools/fbgrab.c, built and pushed when needed)
#   m1remote.sh wake                  the knob's press (key 116 on md-gpio-keys): the screen on, or off if it is on
#   m1remote.sh key CODE              a key press and release on md-gpio-keys (164 play, 163 next, 165 previous)
#   m1remote.sh wheel up|down [N]     the volume wheel, N detents (md-rotary-knob, 115 and 114)
#   m1remote.sh tap X Y [MS] | drag X Y DX DY [STEPS]   tools/touch.py, in the screen's own pixels
#   m1remote.sh log [N]               the last N lines of Oasis's log
#
# Taps reach Oasis only with the screen on: in the dark it does not read the panel (wake first). Keys are written
# into their input devices, which Oasis holds, so they reach Oasis and nothing else.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
A=${OASIS_ADBW:-/root/oasis-build/adbw}
export ADB_PLAYER=M1PLUS
WT=${OASIS_WIN_TMP:-$(wslpath "$(cmd.exe /c echo %TEMP% 2> /dev/null | tr -d '\r')")}/oasis-m1remote
mkdir -p "$WT"
CC=${CODESCAPE:-/root/toolchains/mips-mti-linux-gnu/2020.06-01}/bin/mips-mti-linux-gnu-gcc
ev() { python3 -I -c "import struct,sys; sys.stdout.buffer.write(b''.join(struct.pack('<IIHHi',0,0,*map(int,e.split(','))) for e in sys.argv[1:]))" "$@"; }
send() { # DEVICE_NAME FILE: written into the input device of that name on the player
  $A push "$2" /tmp/m1remote.bin > /dev/null
  $A shell "for e in /sys/class/input/event*; do [ \"\$(cat \$e/device/name)\" = '$1' ] && cat /tmp/m1remote.bin > /dev/input/\${e##*/}; done; rm -f /tmp/m1remote.bin"
}
key() { ev "1,$2,1" "0,0,0" "1,$2,0" "0,0,0" > "$WT/key.bin"; send "$1" "$WT/key.bin"; }
case "${1:-}" in
shot)
  out=$2
  if [ ! -f "$WT/fbgrab" ] || [ "$HERE/fbgrab.c" -nt "$WT/fbgrab" ]; then
    $CC -EL -mips32r2 -mabi=32 -mhard-float -mfp64 -mnan=2008 -O2 -Wall -o "$WT/fbgrab" "$HERE/fbgrab.c"
  fi
  $A shell '[ -x /tmp/fbgrab ] && echo there' | grep -q there || { $A push "$WT/fbgrab" /tmp/fbgrab > /dev/null; $A shell 'chmod 755 /tmp/fbgrab'; }
  $A shell '/tmp/fbgrab /tmp/fb.page' > /dev/null
  $A pull /tmp/fb.page "$WT/fb.page" > /dev/null
  $A shell 'rm -f /tmp/fb.page' > /dev/null
  python3 -I - "$WT/fb.page" "$out" <<'EOF'
import sys
from PIL import Image
head, body = open(sys.argv[1], "rb").read().split(b"\n", 1)
w, h, bpp, stride, yoff = (int(v) for v in head.split())
Image.frombuffer("RGB", (w, h), body, "raw", "BGRX", stride, 1).save(sys.argv[2])
print(sys.argv[2])
EOF
  ;;
wake) key md-gpio-keys 116 ;;
key) key md-gpio-keys "$2" ;;
wheel)
  code=$([ "$2" = up ] && echo 115 || echo 114)
  for _ in $(seq "${3:-1}"); do key md-rotary-knob "$code"; done ;;
tap | drag) TMPDIR=$WT OASIS_ADB=$A python3 -I "$HERE/touch.py" "$@" ;;
log) $A shell "tail -n ${2:-40} /tmp/oasis.log" ;;
*) sed -n '2,16p' "$0"; exit 2 ;;
esac
