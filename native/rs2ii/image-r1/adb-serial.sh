#!/bin/bash
# The unit's own ADB serial in an image (D322), for the R1's and the R3 Pro II's make-image.sh:
#
#   image-r1/adb-serial.sh ROOT
#
# puts oasis_adb_serial in ROOT/usr/bin and has the firmware's ADB start ask it. S440adb makes its serial in one
# line, the prefix and what it read of the Wi-Fi address or the chip; one line goes in after it, taking the unit's
# serial where oasis_adb_serial gives one and leaving the firmware's where it does not. Nothing else in the script
# changes. It stops if the line is not there exactly once, or if the script was changed before.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
R="${1:?usage: $0 ROOT}"
die() { echo "adb-serial: $*" >&2; exit 1; }
S="$R/etc/init.d/adb/S440adb"
[ -f "$S" ] || die "no etc/init.d/adb/S440adb in the image"
if grep -q $'\r' "$HERE/oasis_adb_serial"; then
	die "oasis_adb_serial has carriage returns"
fi
LINE='	mac=$env_adb_device_name_prefix"_"${mac}'
ASK='	unit=$(/usr/bin/oasis_adb_serial 2>/dev/null) && [ -n "$unit" ] && mac=$unit'
[ "$(grep -cxF -e "$LINE" "$S")" = 1 ] || die "S440adb does not make its serial as expected"
! grep -q oasis_adb_serial "$S" || die "S440adb asks oasis_adb_serial already"
cp -f "$HERE/oasis_adb_serial" "$R/usr/bin/oasis_adb_serial"
chmod 755 "$R/usr/bin/oasis_adb_serial"
python3 - "$S" "$LINE" "$ASK" <<'EOF'
import sys
path, line, ask = sys.argv[1:]
data = open(path, 'rb').read()
old = (line + '\n').encode()
assert data.count(old) == 1
open(path, 'wb').write(data.replace(old, old + (ask + '\n').encode()))
EOF
[ "$(grep -cxF -e "$ASK" "$S")" = 1 ] || die "the line did not go into S440adb"
sh -n "$S" || die "S440adb no longer reads as a script"
