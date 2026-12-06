#!/bin/bash
# Video podcast episodes' sound on the host (D334), in WSL as root: tools/video-episode-test.c on Sonix's backend as an
# x86 build of Makefile.sonix made it (tools/pc-timing/timing.sh build), against files ffmpeg makes here.
#
#   video-episode-test.sh BUILD WORK    BUILD: the build's OUT folder (its libsonix-system.a); WORK: a folder of the test's
#
# Each file has an H.264 picture (640x360, 25 a second, 1.5 Mbit/s of noise, so the picture's chunks are large between
# the sound's) and AAC sound, 40 s of a tone that changes each second, and is checked beside its sound alone, copied out
# of it with -c copy as an .m4a, in a show's folder of its own with an audio episode:
#   - an .mp4 as ffmpeg writes one, its index at the end, with a cover of its own (an attached picture, MP4's covr);
#   - an .m4v with its index at the front (+faststart), as a podcast's is to stream, and no cover;
#   - a .mov, QuickTime's own (`qt  `, a data handler in each track and a version 1 sound description), no cover.
# Needs ffmpeg (with libx264) and libfdk-aac2, Sonix's AAC decoder, which it opens at run time as the players do.
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
BUILD=$1 WORK=$2
SONIX=${SONIX:-/root/oasis-build/sonix-settings/sonix-player}
command -v ffmpeg > /dev/null || { echo "video episodes: no ffmpeg (apt-get install ffmpeg)"; exit 1; }
rm -rf "$WORK" && mkdir -p "$WORK/card/Podcasts" "$WORK/alone"
cd "$WORK"
f() { ffmpeg -hide_banner -loglevel error -y "$@"; }
f -f lavfi -i "color=c=orange:size=300x300" -frames:v 1 cover.jpg
f -f lavfi -t 40 -i "testsrc2=size=640x360:rate=25,noise=alls=40:allf=t" -f lavfi -t 40 \
  -i "aevalsrc='0.4*sin(2*PI*(300+50*floor(t))*t)|0.4*sin(2*PI*(310+50*floor(t))*t)':s=44100" -i cover.jpg \
  -map 0:v -map 1:a -map 2:v -c:v:0 libx264 -b:v:0 1500k -pix_fmt yuv420p -c:v:1 copy -disposition:v:1 attached_pic \
  -c:a aac -b:a 128k -metadata title="Video episode" source.mp4
f -f lavfi -t 20 -i "sine=frequency=500:sample_rate=44100" -c:a aac -b:a 96k -metadata title="Talk" talk.m4a
episode() { # NAME EXT FFMPEG-ARGS...: the show's folder, its video file, its sound alone
    local name=$1 ext=$2; shift 2
    mkdir -p "card/Podcasts/$name"
    f -i source.mp4 "$@" "card/Podcasts/$name/Episode.$ext"
    f -i "card/Podcasts/$name/Episode.$ext" -map 0:a -c copy "alone/$name.m4a"
    cp talk.m4a "card/Podcasts/$name/Talk.m4a"
}
episode "MP4 show" mp4 -map 0 -c copy
episode "M4V show" m4v -map 0:v:0 -map 0:a -c copy -movflags +faststart -f mp4
episode "MOV show" mov -map 0:v:0 -map 0:a -c copy -f mov
python3 - "card/Podcasts/MOV show/Episode.mov" <<'EOF' || { echo "video episodes: the .mov is not QuickTime's own form"; exit 1; }
import struct, sys
d = open(sys.argv[1], 'rb').read()
assert d[4:12] == b'ftypqt  '
assert d.find(b'dhlr') > 0, 'no data handler'
s = d.find(b'mp4a')
assert struct.unpack('>H', d[s + 12:s + 14])[0] == 1, 'sound description not version 1'
EOF
gcc -std=gnu11 -g -O1 -Wall -Wextra -Werror -I "$HERE/src" -I "$SONIX" "$HERE/tools/video-episode-test.c" "$HERE/src/podcast_index.c" \
    "$BUILD/libsonix-system.a" -lfreetype -lopusfile -lopus -logg -lwavpack -lasound -lpthread -lm -ldl -o video-episode-test
rc=0
for show in "MP4 show:mp4:1" "M4V show:m4v:0" "MOV show:mov:0"; do
    IFS=: read -r name ext cover <<< "$show"
    ./video-episode-test "$WORK/card/Podcasts" "$WORK/card/Podcasts/$name" "$WORK/card/Podcasts/$name/Episode.$ext" \
        "$WORK/alone/$name.m4a" "$cover" || rc=1
done

# The build's own backend check (main.c --backend-check), its podcast part handed the three files (OASIS_CHECK_VIDEO):
# on tools/pc-timing/card.py's card at /mnt/sd_0, in a mount namespace whose /mnt is an empty tmpfs, as timing.sh runs it.
# About 25 s.
if [ -x "$BUILD/oasis-ui" ]; then
    mkdir -p handed check-run
    cp "card/Podcasts/MP4 show/Episode.mp4" handed/One.mp4
    cp "card/Podcasts/M4V show/Episode.m4v" handed/Two.m4v
    cp "card/Podcasts/MOV show/Episode.mov" handed/Three.mov
    python3 "$HERE/tools/pc-timing/card.py" check-card > /dev/null # the timing card (D308), which the whole check passes on
    cp -r "$HERE/package/fonts" "$HERE/package/art" check-run/
    run() {
        unshare -m --propagation private bash -c "mount -t tmpfs tmpfs /mnt && mkdir /mnt/sd_0 &&
            mount --bind '$WORK/check-card' /mnt/sd_0 && cd '$WORK/check-run' &&
            OASIS_CHECK_VIDEO='$WORK/handed' ASAN_OPTIONS=detect_leaks=0 timeout 600 '$BUILD/oasis-ui' $*"
    }
    run --library-scan 600 > scan.log 2>&1 || true
    run --backend-check > check.log 2>&1 || true
    grep -E "OASIS_PODCASTS|OASIS_BACKEND" check.log
    grep -q "OASIS_PODCASTS_VIDEO files=3 episodes=3 videos=3 own_covers=1 queued=3 ok=1" check.log &&
        grep -q 'OASIS_PODCASTS_VIDEO_FILE One.mp4 episode=1 video=1 own_cover=1 title="Video episode" queued=1' check.log &&
        grep -q 'OASIS_PODCASTS_VIDEO_FILE Two.m4v episode=1 video=1 own_cover=0 title="Video episode" queued=1' check.log &&
        grep -q 'OASIS_PODCASTS_VIDEO_FILE Three.mov episode=1 video=1 own_cover=0 title="Three" queued=1' check.log &&
        grep -q "OASIS_PODCASTS no sound to play in .*/No sound.mp4" check.log && grep -q "OASIS_PODCASTS_OK 1" check.log &&
        echo "video episodes: the backend check indexed all three" || { echo "video episodes: the backend check: $WORK/check.log"; rc=1; }
else
    echo "video episodes: no $BUILD/oasis-ui, so the backend check was not tried"
fi
exit $rc
