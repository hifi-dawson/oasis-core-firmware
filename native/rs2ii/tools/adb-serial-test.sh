#!/bin/bash
# The ADB serial an image gives a unit (D322), without a player: tools/adb-serial-test.sh [ROOT...]
#
# oasis_adb_serial against tools/players.py for the same chip ID text, so the serial is the unit players.py names;
# what it refuses; and, for each unpacked system image ROOT given, image-r1/adb-serial.sh on a copy of its
# S440adb: one line more and nothing else changed, the line run as the script would run it, and a second run
# refused. Run by busybox's sh if there is one, as on the player, and by sh if not.
HERE="$(cd "$(dirname "$0")/.." && pwd)"
SH=sh
command -v busybox > /dev/null && SH="busybox sh"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
FAILED=0
fail() { echo "FAIL: $*"; FAILED=1; }
serial() { OASIS_CHIP_ID_FILE="$T/chip" $SH "$HERE/image-r1/oasis_adb_serial"; }
unit() { # what players.py makes of the same text
	python3 - "$HERE/tools" "$T/chip" <<'EOF'
import os, sys, tempfile
os.environ['OASIS_PLAYERS'] = os.path.join(tempfile.mkdtemp(), 'players.json')
sys.path.insert(0, sys.argv[1])
import players
keys = players.unit_keys(players.parse_probe('@@chip\n' + open(sys.argv[2]).read() + '\n@@end'))
print(next((unit for source, unit in keys if source == 'chip'), ''))
EOF
}

# Made-up IDs, as tools/players-test.py's: no player's own.
for text in 'CHIP_ID: 0123456789abcdef0000000000000001' 'CHIP_ID: 0123456789ABCDEF0000000000000002' \
	'CHIP_ID:0123456789abcdef0000000000000003  ' '0123456789abcdef'; do
	printf '%s\n' "$text" > "$T/chip"
	got="$(serial)" || fail "no serial for '$text'"
	want="$(unit)"
	[ -n "$want" ] && [ "$got" = "$want" ] || fail "'$text': serial '$got', players.py '$want'"
	[[ "$got" =~ ^u-[0-9a-f]{10}$ ]] || fail "'$text': '$got' is not u- and ten hex digits"
done
printf 'CHIP_ID: 0123456789abcdef0000000000000001\n' > "$T/chip"; one="$(serial)"
printf 'CHIP_ID: 0123456789abcdef0000000000000002\n' > "$T/chip"; two="$(serial)"
[ "$one" != "$two" ] || fail "two chips, one serial"
printf 'CHIP_ID: 0123456789abcdef0000000000000001' > "$T/chip" # no newline at its end
[ "$(serial)" = "$one" ] || fail "an ID with no newline reads differently"

for text in '' 'CHIP_ID: ' 'CHIP_ID: 00000000000000000000000000000000' 'CHIP_ID: 0123' 'CHIP_ID: 0123 4567 89ab cdef' \
	'CHIP_ID: not-an-id-at-all' $'CHIP_ID: 0123456789abcdef\nSECOND: 0123456789abcdef'; do
	printf '%s\n' "$text" > "$T/chip"
	got="$(serial)" && fail "a serial for '$text'"
	[ -z "$got" ] || fail "'$text' printed '$got'"
	[ -z "$(unit)" ] || fail "players.py takes '$text' and oasis_adb_serial does not"
done
rm -f "$T/chip"
got="$(serial)" && fail "a serial with no chip ID file"
[ -z "$got" ] || fail "no chip ID file printed '$got'"

for ROOT in "$@"; do
	S="$ROOT/etc/init.d/adb/S440adb"
	[ -f "$S" ] || { fail "$ROOT has no S440adb"; continue; }
	C="$T/root"
	rm -rf "$C"
	mkdir -p "$C/etc/init.d/adb" "$C/usr/bin"
	cp "$S" "$C/etc/init.d/adb/S440adb"
	bash "$HERE/image-r1/adb-serial.sh" "$C" || { fail "adb-serial.sh on $ROOT"; continue; }
	[ -x "$C/usr/bin/oasis_adb_serial" ] || fail "$ROOT: oasis_adb_serial not put in"
	changed="$(diff "$S" "$C/etc/init.d/adb/S440adb")"
	[ "$(printf '%s\n' "$changed" | grep -c '^>')" = 1 ] && ! printf '%s\n' "$changed" | grep -q '^<' ||
		fail "$ROOT: more than one line added to S440adb"
	bash "$HERE/image-r1/adb-serial.sh" "$C" 2> /dev/null && fail "$ROOT: a second run was not refused"
	# The serial lines as the script runs them: from the firmware's own to the write, with the path of
	# oasis_adb_serial and of the gadget's file turned to this folder's.
	printf 'CHIP_ID: 0123456789abcdef0000000000000001\n' > "$T/chip"
	mkdir -p "$T/strings/0x409"
	sed -n '/^\tmac=dev$/,/serialnumber$/p' "$C/etc/init.d/adb/S440adb" |
		sed -e "s|/usr/bin/oasis_adb_serial|$SH $HERE/image-r1/oasis_adb_serial|" -e "s|strings/0x409|$T/strings/0x409|" > "$T/lines"
	grep -q serialnumber "$T/lines" || { fail "$ROOT: the serial lines were not found"; continue; }
	(cd "$T" && env_adb_device_name_prefix=ingenic env_adb_device_use_diffrent_name=y OASIS_CHIP_ID_FILE="$T/chip" $SH "$T/lines") 2> /dev/null
	[ "$(cat "$T/strings/0x409/serialnumber")" = "$one" ] || fail "$ROOT: the script wrote '$(cat "$T/strings/0x409/serialnumber")', not $one"
	(cd "$T" && env_adb_device_name_prefix=ingenic env_adb_device_use_diffrent_name=y OASIS_CHIP_ID_FILE="$T/none" $SH "$T/lines") 2> /dev/null
	case "$(cat "$T/strings/0x409/serialnumber")" in
		ingenic_*) ;;
		*) fail "$ROOT: with no chip ID the script wrote '$(cat "$T/strings/0x409/serialnumber")', not the firmware's" ;;
	esac
done
[ $FAILED = 0 ] && echo "adb-serial-test: passed${*:+, with $# image(s)}"
exit $FAILED
