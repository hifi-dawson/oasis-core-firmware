#!/bin/bash
# The library's side of the interface timed on the PC (D308), in WSL as root: Oasis on Sonix's backend built for x86
# with the host's gcc and libraries (nothing of it goes on a player), run on a made-up card (card.py) at /mnt/sd_0 in
# a mount namespace of its own, where /mnt is an empty tmpfs: no Windows drive is in reach by that path.
#
#   timing.sh build NATIVE OUT [asan]   build NATIVE (a native/rs2ii tree) into OUT/oasis-ui
#   timing.sh card BIN NATIVE           a fresh card: made, scanned, its 14 playlists read in by two checks, kept
#   timing.sh check BIN NATIVE LOG      the backend check of BIN on the card as kept, its output in LOG
#
# The card and the runs are under $TIMING (/root/oasis-build/perf by default); SONIX is the pinned Sonix checkout
# (settings-pass, 4b230fa). The check's lines to compare: OASIS_PAGE_TIMES (each page's first build and the four after,
# in microseconds, with what the library did), OASIS_SCROLL, OASIS_NOW_COVER, OASIS_AHEAD. A PC is 50 to 120 times
# faster than the X1600E: compare its figures with each other, before and after, never with a player's.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
TIMING=${TIMING:-/root/oasis-build/perf}
SONIX=${SONIX:-/root/oasis-build/sonix-settings/sonix-player}
mkdir -p "$TIMING/data-root"
run() { # BIN NATIVE ARGS...: BIN on the card at /mnt/sd_0, from a folder with the package's fonts and art
    local bin=$1 native=$2 dir="$TIMING/run-$(basename "$(dirname "$1")")"; shift 2
    rm -rf "$dir" && mkdir -p "$dir" && cp -r "$native/package/fonts" "$native/package/art" "$dir/"
    unshare -m --propagation private bash -c "mount -t tmpfs tmpfs /mnt && mkdir /mnt/sd_0 &&
        mount --bind '$TIMING/card' /mnt/sd_0 && cd '$dir' && ASAN_OPTIONS=detect_leaks=0 timeout 1900 '$bin' $*"
}
case "${1:-}" in
build)
    # -no-pie: the host's gcc makes position-independent programs by default, and the checkers' one object each (D402)
    # is made with -r, which ld refuses beside -pie.
    native=$2 out=$3 arch=-no-pie
    [ "${4:-}" = asan ] && arch="$arch -fsanitize=address -fno-sanitize-address-use-after-scope -fno-omit-frame-pointer"
    mkdir -p "$out"
    make -C "$native" -f Makefile.sonix -j"$(nproc)" SONIX="$SONIX" TOOLS=/nonexistent OUT="$out" \
        CROSS= ARCH="$arch" GLIBC_COMPAT= ALSA= ALSA_LIB= FREETYPE=/usr AUDIO=/usr \
        LIBS="-lfreetype -lopusfile -lopus -logg -lwavpack -lpthread -lm -ldl -lasound" \
        GATE_CFLAGS="-DOASIS_DATA_ROOT='\"$TIMING/data-root\"'" "$out/oasis-ui" > "$out.build.log" 2>&1 ||
        { echo "build failed: $out.build.log"; exit 1; }
    echo "built $out/oasis-ui" ;;
card)
    bin=$(readlink -f "$2") native=$3
    rm -rf "$TIMING/card" "$TIMING/card-ready" && mkdir -p "$TIMING/card" && python3 "$HERE/card.py" "$TIMING/card" || exit 1
    run "$bin" "$native" --library-scan 600 | tail -1
    for i in 1 2; do run "$bin" "$native" --backend-check > "$TIMING/card-warm$i.log" 2>&1; done
    grep OASIS_LIBRARY "$TIMING/card-warm2.log" | head -1
    cp -a "$TIMING/card" "$TIMING/card-ready" ;;
check)
    bin=$(readlink -f "$2") native=$3 log=$4
    rm -rf "$TIMING/card" && cp -a "$TIMING/card-ready" "$TIMING/card" && sync
    run "$bin" "$native" --backend-check > "$log" 2>&1
    echo "rc=$? $(grep -c OASIS_BACKEND_OK "$log") $log" ;;
*)
    sed -n 2,13p "$0"; exit 64 ;;
esac
