#!/bin/bash
# MQA told with the track that plays, through gapless changes (D423), in WSL: tools/mqa-gapless-test.c on Oasis's library
# and Sonix's backend as an x86 build of Makefile.sonix made them (tools/pc-timing/timing.sh build), on a made-up card.
#
#   mqa-gapless-test.sh BUILD WORK    BUILD: the build's OUT folder; WORK: a folder of the test's
#
# About 25 s, in real time. Needs ffmpeg. SONIX is the checkout BUILD was made from.
set -eu -o pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
BUILD=$(readlink -f "$1")
SONIX=${SONIX:-/root/oasis-build/sonix/sonix-player}
rm -rf "$2" && mkdir -p "$2/card/Files" && cd "$2"
WORK=$PWD
printf 'pcm.!default { type null }\n' > asound.conf
tone() { # NAME LEVEL TITLE TAG...
    local name=$1 level=$2 title=$3; shift 3
    ffmpeg -hide_banner -loglevel error -y -f lavfi -i "aevalsrc=$level|$level:s=44100:d=5" -sample_fmt s32 -bits_per_raw_sample 24 \
        -c:a flac -metadata title="$title" "$@" "card/Files/$name.flac"
}
tone 1 0.05 One -metadata MQAENCODER="MQAEncode v1.1"
tone 2 0.1 Two
tone 3 0.2 Three -metadata mqaencoder="MQAEncode v1.1"
printf 'TITLE "Disc"\nFILE "3.flac" WAVE\n  TRACK 01 AUDIO\n    TITLE "From the sheet"\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    TITLE "Second"\n    INDEX 01 00:04:00\n' > card/Files/disc.cue
wraps="-Wl,--wrap=replaygain_load -Wl,--wrap=metadata_read"
for w in hw_params prepare drop start drain close state avail_update delay writei; do wraps+=" -Wl,--wrap=snd_pcm_$w"; done
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -DOASIS_SONIX -DLV_CONF_INCLUDE_SIMPLE=1 -I "$HERE/src" -I "$SONIX" -I "$SONIX/lvgl" -I "$SONIX/lvgl/src" \
    -c "$HERE/tools/mqa-gapless-test.c" -o test.o
# main.c's own names are the program's: nothing here calls them.
g++ -o mqa-gapless-test test.o $(ls "$BUILD"/oasis/*.o | grep -v '/main\.o$') "$BUILD"/monocypher/*.o "$BUILD"/vendor/*.o \
    "$BUILD/libsonix-system.a" "$BUILD/liblvgl.a" $wraps -no-pie -Wl,--gc-sections -Wl,--unresolved-symbols=ignore-all \
    -lfreetype -lopusfile -lopus -logg -lwavpack -lasound -lpthread -lm -ldl
ALSA_CONFIG_PATH=$WORK/asound.conf timeout 90 ./mqa-gapless-test "$WORK/card" 2> log.txt | grep -E "^(ok|FAIL|  heard|the card|OASIS_MQA)"
