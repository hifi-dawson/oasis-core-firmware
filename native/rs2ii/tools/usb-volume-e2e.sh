#!/bin/bash
# The volume over USB-C (D483), and what plays following the output (D485 to D487), through the whole engine, in WSL as root:
# tools/usb-volume-e2e.c on Sonix's backend as an x86 build of Makefile.sonix made it (tools/pc-timing/timing.sh build),
# on made-up USB DACs and headphones. No real sound device is opened: ALSA is given a configuration with nothing in it
# but null ones.
#
#   usb-volume-e2e.sh BUILD WORK    BUILD: the build's OUT folder (libsonix-system.a, liblvgl.a); WORK: a folder of the test's
#
# About 25 s: its seven parts run at the same time. SONIX is the checkout BUILD was made from.
# BLUEZ4=1 for the F28's branch built with -DSONIX_BLUEZ4=1 (as its ARCH), as its own program is: its level over
# Bluetooth is on the samples too.
set -eu -o pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
BUILD=$(readlink -f "$1") WORK=$2
SONIX=${SONIX:-/root/oasis-build/sonix/sonix-player}
mkdir -p "$WORK" && cd "$WORK"
cat > asound.conf <<'EOF'
pcm.!default { type null }
pcm.plughw {
    @args [ CARD DEV ]
    @args.CARD { type string }
    @args.DEV { type integer }
    type null
}
pcm.bluealsa_sonix { type null }
pcm.bluealsa {
    @args [ DEV PROFILE ]
    @args.DEV { type string }
    @args.PROFILE { type string }
    type null
}
EOF
python3 -I - <<'EOF'
import struct
# DSD64, stereo, 60 s: three bits of four set, half of full level once it is PCM
secs, rate, block = 60, 2822400, 4096
blocks = secs * rate // 8 // block
data = bytes([0x77]) * (blocks * block * 2)
with open('dsd.dsf', 'wb') as f:
    f.write(b'DSD ' + struct.pack('<QQQ', 28, 28 + 52 + 12 + len(data), 0))
    f.write(b'fmt ' + struct.pack('<QIIIIIIQII', 52, 1, 0, 2, 2, rate, 1, blocks * block * 8, block, 0))
    f.write(b'data' + struct.pack('<Q', 12 + len(data)) + data)
# a square wave at full level, 60 s
frames = struct.pack('<hh', 32767, 32767) * 50 + struct.pack('<hh', -32767, -32767) * 50
frames *= 60 * 44100 // 100
with open('loud.wav', 'wb') as f:
    f.write(b'RIFF' + struct.pack('<I', 36 + len(frames)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 2, 44100, 176400, 4, 16))
    f.write(b'data' + struct.pack('<I', len(frames)) + frames)
EOF
wraps="-Wl,--wrap=sysinfo_model,--wrap=decoder_dsd_to_pcm,--wrap=decoder_seek_to_frame,--wrap=alsa_board_is_es9018k2m,--wrap=snd_ctl_open,--wrap=bluetooth_audio_active,--wrap=bluetooth_output_generation,--wrap=bluetooth_output_pcm,--wrap=bluetooth_notify_volume"
for w in open open_lconf hw_params prepare drop start drain close state avail_update delay writei; do wraps+=" -Wl,--wrap=snd_pcm_$w"; done
# usb_release.c is what our build has usbaudio.c ask; the interface's hooks are Oasis's to give, and nothing here calls them.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -I "$SONIX" -I "$HERE/src" "$HERE/tools/usb-volume-e2e.c" "$HERE/src/usb_release.c" "$HERE/src/output_follow.c" "$HERE/src/volume_output.c" "$BUILD/libsonix-system.a" "$BUILD/liblvgl.a" $wraps ${BLUEZ4:+-DSONIX_BLUEZ4=1} \
    -no-pie -Wl,--unresolved-symbols=ignore-all -lfreetype -lopusfile -lopus -logg -lwavpack -lasound -lpthread -lm -ldl -o usb-volume-e2e
export ALSA_CONFIG_PATH=$PWD/asound.conf
for part in 1 2 3 4 5 6 7; do
    printf '[audio]\n' > settings$part.ini
    timeout 60 ./usb-volume-e2e $part settings$part.ini dsd.dsf loud.wav 2> log$part.txt > said$part.txt || true &
done
wait
# The engine's own lines are left out; a part that never came to its end has no last line, and is a failure.
rc=0
for part in 1 2 3 4 5 6 7; do
    grep -E "^  (ok|FAIL)|^       (for a|heard|the interface)|^[A-Z].*[a-zA-Z]$|wrong=" said$part.txt || true
    grep -q "^OASIS_USB_VOLUME_ENGINE_OK part=$part wrong=0" said$part.txt || rc=1
done
exit $rc
