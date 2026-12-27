#!/bin/bash
# DSD tracks of one format on one open stream (oasis-core-firmware issue 27), in WSL as root: tools/dsd-stream-test.c on
# Sonix's backend as an x86 build of Makefile.sonix made it (tools/pc-timing/timing.sh build), on a made-up card. No real
# sound device is opened: ALSA is given a configuration with nothing in it but a null one.
#
#   dsd-stream-test.sh BUILD WORK    BUILD: the build's OUT folder (libsonix-system.a, liblvgl.a); WORK: a folder of the test's
#
# About 12 s: its 17 parts run at the same time. SONIX is the checkout BUILD was made from.
# ASAN=1 for a BUILD made with timing.sh's asan.
set -eu -o pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
BUILD=$(readlink -f "$1") WORK=$2
SONIX=${SONIX:-/root/oasis-build/sonix/sonix-player}
mkdir -p "$WORK" && cd "$WORK"
printf 'pcm.!default { type null }\n' > asound.conf
wraps="-Wl,--wrap=sysinfo_model,--wrap=set_dac_dop,--wrap=dsd_open,--wrap=dsd_seek,--wrap=dsd_read"
for w in open hw_params prepare drop start drain close state avail_update delay rewind writei; do wraps+=" -Wl,--wrap=snd_pcm_$w"; done
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror ${ASAN:+-fsanitize=address} -I "$SONIX" "$HERE/tools/dsd-stream-test.c" "$HERE/src/usb_release.c" "$BUILD/libsonix-system.a" "$BUILD/liblvgl.a" $wraps \
    -no-pie -Wl,--unresolved-symbols=ignore-all -lfreetype -lopusfile -lopus -logg -lwavpack -lasound -lpthread -lm -ldl -o dsd-stream-test
export ALSA_CONFIG_PATH=$PWD/asound.conf
PARTS=${PARTS:-$(seq 17)}
for part in $PARTS; do
    printf '[audio]\n' > settings$part.ini
    mkdir -p files$part
    (timeout 40 ./dsd-stream-test $part settings$part.ini files$part 2> log$part.txt > said$part.txt || true; rm -rf files$part) &
done
wait
# A part that never came to its end has no last line, and is a failure.
rc=0
for part in $PARTS; do
    grep -E "^  (ok|FAIL)|^       opened|^[A-Z].*[a-z0-9]$|failed=" said$part.txt || true
    grep -q "^OASIS_DSD_STREAM_OK part=$part failed=0" said$part.txt || rc=1
done
exit $rc
