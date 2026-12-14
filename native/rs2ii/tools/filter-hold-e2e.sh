#!/bin/bash
# Slow roll-off kept on the AP80 Pro Max (D387) through the whole engine, in WSL: tools/filter-hold-e2e.c on Sonix's
# backend as an x86 build of Makefile.sonix made it (tools/pc-timing/timing.sh build), on a made-up card and converter.
#
#   filter-hold-e2e.sh BUILD WORK    BUILD: the build's OUT folder (libsonix-system.a, liblvgl.a); WORK: a folder of the test's
#
# About 35 s, in real time. Needs ffmpeg. SONIX is the checkout BUILD was made from.
set -eu -o pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
BUILD=$(readlink -f "$1") WORK=$2
SONIX=${SONIX:-/root/oasis-build/sonix/sonix-player}
mkdir -p "$WORK" && cd "$WORK"
printf 'pcm.!default { type null }\n' > asound.conf
printf '[audio]\n' > settings.ini
f() { ffmpeg -hide_banner -loglevel error -y "$@"; }
f -f lavfi -i "aevalsrc=0.25|0.25:s=44100:d=2" -c:a pcm_s16le a.wav && cp a.wav b.wav
f -f lavfi -i "aevalsrc=0.25|0.25:s=96000:d=20" -sample_fmt s32 -c:a flac c.flac
f -f lavfi -i "aevalsrc=0.25|0.25:s=44100:d=0.5" -c:a pcm_s16le d.wav
wraps="-Wl,--wrap=sysinfo_model,--wrap=snd_ctl_open,--wrap=snd_ctl_close,--wrap=snd_ctl_elem_write"
for w in hw_params prepare drop start drain close state avail_update delay writei; do wraps+=" -Wl,--wrap=snd_pcm_$w"; done
# The interface's hooks are Oasis's to give, and nothing here calls them.
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -I "$SONIX" "$HERE/tools/filter-hold-e2e.c" "$BUILD/libsonix-system.a" "$BUILD/liblvgl.a" $wraps \
    -no-pie -Wl,--unresolved-symbols=ignore-all -lfreetype -lopusfile -lopus -logg -lwavpack -lasound -lpthread -lm -ldl -o filter-hold-e2e
ALSA_CONFIG_PATH=$PWD/asound.conf timeout 90 ./filter-hold-e2e settings.ini a.wav b.wav c.flac d.wav 2> log.txt |
    grep -E "^  (ok|FAIL)|^[a-zA-Z].*[a-z]$|starts="
