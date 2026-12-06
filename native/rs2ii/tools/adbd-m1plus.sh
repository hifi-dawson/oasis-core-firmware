#!/bin/bash
# adbd for the Shanling M1 Plus (D206), built in WSL: the adbd HiBy ships on its players is Buildroot's android-tools
# (Android 4.2.2, FunctionFS), but linked for their FP32 / legacy-NaN glibc; the M1 Plus's X2000 runs FP64 / NaN2008
# (ld-linux-mipsn8.so.1). This builds the same sources, with Debian's and Buildroot's patches applied as Buildroot
# applies them, with the vendor's Codescape toolchain and the flags Oasis has (Makefile.sonix TOOLCHAIN=codescape).
# adbd's key check is off on Linux (adb.c: auth_enabled = 0), so its four auth calls are stubs and neither OpenSSL
# nor zlib is linked; libzipfile serves the host's adb only and is left out.
#
#   tools/adbd-m1plus.sh [WORK_DIR]       -> WORK_DIR/out/adbd (default /root/oasis-build/adbd-m1plus)
#
# The tarballs come from Buildroot's mirror of its sources and are checked against Buildroot's own hashes.
set -eu
D=${1:-/root/oasis-build/adbd-m1plus}
CS=${CODESCAPE:-/root/toolchains/mips-mti-linux-gnu/2020.06-01}/bin/mips-mti-linux-gnu-
ARCH="-EL -mips32r2 -mabi=32 -mhard-float -mfp64 -mnan=2008"
V=4.2.2+git20130218
SITE=https://sources.buildroot.net/android-tools
mkdir -p "$D" && cd "$D"
if [ ! -d buildroot ]; then
  git clone -q --depth 1 --filter=blob:none --sparse https://gitlab.com/buildroot.org/buildroot.git buildroot
  git -C buildroot sparse-checkout set package/android-tools
fi
for f in android-tools_$V.orig.tar.xz android-tools_$V-3ubuntu41.debian.tar.gz; do
  [ -f "$f" ] || curl -sSLf -o "$f" "$SITE/$f"
done
sha256sum -c <(grep -E 'orig.tar.xz|debian.tar.gz' buildroot/package/android-tools/android-tools.hash | awk '{print $2"  "$3}')
rm -rf src && mkdir src && tar -xJf android-tools_$V.orig.tar.xz -C src --strip-components=1
tar -xzf android-tools_$V-3ubuntu41.debian.tar.gz -C src
(cd src
 for p in $(grep -v '^#' debian/patches/series); do patch -p1 -s < "debian/patches/$p"; done
 for p in ../buildroot/package/android-tools/0*.patch; do patch -p1 -s < "$p"; done)
SRC=$D/src/core
OUT=$D/out
rm -rf "$OUT" && mkdir -p "$OUT"
cat > "$OUT/adb_auth_stub.c" <<'EOF'
/* adbd's key check, off on Linux (adb.c: auth_enabled = 0): nothing to verify, nothing to listen for. */
#include <stddef.h>
typedef struct atransport atransport;
void adb_auth_init(void) {}
int adb_auth_generate_token(void *token, size_t token_size) { (void)token; (void)token_size; return 0; }
int adb_auth_verify(void *token, void *sig, int siglen) { (void)token; (void)sig; (void)siglen; return 0; }
void adb_auth_confirm_key(unsigned char *data, size_t len, atransport *t) { (void)data; (void)len; (void)t; }
void adb_auth_reload_keys(void) {}
EOF
SRCS="adbd/adb.c adbd/backup_service.c adbd/fdevent.c adbd/transport.c adbd/transport_local.c adbd/transport_usb.c
adbd/sockets.c adbd/services.c adbd/file_sync_service.c adbd/jdwp_service.c adbd/framebuffer_service.c
adbd/remount_service.c adbd/usb_linux_client.c adbd/log_service.c adbd/utils.c adbd/base64.c
libcutils/abort_socket.c libcutils/socket_inaddr_any_server.c libcutils/socket_local_client.c
libcutils/socket_local_server.c libcutils/socket_loopback_client.c libcutils/socket_loopback_server.c
libcutils/socket_network_client.c libcutils/list.c libcutils/load_file.c libcutils/android_reboot.c"
CPPFLAGS="-O2 -g -Wall -Wno-unused-parameter -DADB_HOST=0 -DHAVE_FORKEXEC=1 -D_XOPEN_SOURCE -D_GNU_SOURCE
 -DALLOW_ADBD_ROOT=1 -DHAVE_SYMLINKS -DBOARD_ALWAYS_INSECURE -DHAVE_TERMIO_H -DADBD_NON_ANDROID
 -I$SRC/adbd -I$SRC/include"
objs=""
for s in $SRCS; do
  o="$OUT/$(echo "$s" | tr / _).o"
  ${CS}gcc $ARCH $CPPFLAGS -c "$SRC/$s" -o "$o" 2>> "$OUT/build.log"
  objs="$objs $o"
done
${CS}gcc $ARCH -O2 -c "$OUT/adb_auth_stub.c" -o "$OUT/adb_auth_stub.o"
${CS}gcc $ARCH -o "$OUT/adbd" $objs "$OUT/adb_auth_stub.o" -lpthread 2>> "$OUT/build.log"
${CS}strip "$OUT/adbd"
bad=$(${CS}readelf --dyn-syms -W "$OUT/adbd" | grep -oE '@GLIBC_[0-9.]+' | sort -u | awk -F'[_.]' '$2 > 2 || ($2 == 2 && $3 > 28)')
[ -z "$bad" ] || { echo "adbd needs a newer glibc than the M1 Plus's 2.28: $bad"; exit 1; }
echo "adbd: $OUT/adbd, $(du -h "$OUT/adbd" | cut -f1), sha256 $(sha256sum "$OUT/adbd" | cut -d' ' -f1)"
