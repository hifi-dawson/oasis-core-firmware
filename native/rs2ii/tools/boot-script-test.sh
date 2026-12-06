#!/bin/bash
# The boot script and alone.sh together, with stand-ins for the player, through each way a start can
# go (docs/OASIS-IN-IMAGE-PLAN.md): tools/boot-script-test.sh SONIX_PLAYER_SH [no-sonixos]. It is run by
# busybox's sh if there is one, as on the player, and by sh if not. With no-sonixos, the image 9 script
# and an image with no SonixOS in it.
HERE="$(cd "$(dirname "$0")/.." && pwd)"
SCRIPT="$1"
KIND="${2:-with-sonixos}"
[ -f "$SCRIPT" ] || { echo "usage: $0 SONIX_PLAYER_SH [no-sonixos]"; exit 2; }
SH=sh
command -v busybox > /dev/null && SH="busybox sh"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
FAILED=0
mkdir -p "$T/bin" "$T/usr-oasis"
cat > "$T/bin/key" <<'EOF'
#!/bin/sh
[ -f "$T/held" ]
EOF
cat > "$T/bin/launch" <<'EOF'
#!/bin/sh
echo "LAUNCH $1" >> "$T/out"
"$1"
EOF
cat > "$T/bin/player" <<'EOF'
#!/bin/sh
echo SONIXOS >> "$T/out"
EOF
for name in image update previous; do
	cat > "$T/bin/$name" <<EOF
#!/bin/sh
case "\$1" in
--charge-screen) echo "CHARGE $name" >> "\$T/out" ;;
--card-up) echo "CARD $name" >> "\$T/out" ;;
--power-off) echo "OFF $name" >> "$T/out" ;;
*) echo "RAN $name" >> "\$T/out"; exit \$(cat "\$T/rc" 2>/dev/null || echo 1) ;;
esac
EOF
done
chmod +x "$T"/bin/*
[ "$KIND" = no-sonixos ] && rm -f "$T/bin/player" # as on the image: nothing there to start
cp "$T/bin/image" "$T/usr-oasis/oasis-ui"
sed -e "s#H=/usr/data/oasis#H=\$T/h#" -e "s#B=\${OASIS_IMAGE_DIR:-/usr/oasis}#B=\$T/usr-oasis#" -e "s#/usr/bin/oasis_boot_key#\$T/bin/key#g" \
    -e "s#/usr/bin/sonix_player#\$T/bin/player#g" -e "s#/tmp/oasis.log#\$T/log#g" "$HERE/alone.sh" > "$T/usr-oasis/alone.sh"
chmod +x "$T/usr-oasis/alone.sh"
sed -e "s#^\[ -x /usr/bin/sonix_launch.*#\$T/bin/player; exit 0#" -e "s#^H=/usr/data/oasis#H=\$T/h#" -e "s#^B=/usr/oasis#B=\$T/usr-oasis#" \
    -e "s#/usr/bin/oasis_boot_key#\$T/bin/key#g" -e "s#/usr/bin/sonix_launch#\$T/bin/launch#g" -e "s#^/usr/bin/sonix_player\$#\$T/bin/player#" \
    -e "s#^killall.*#:#" -e "s#^ulimit.*#:#" -e "s#/tmp/oasis.log#\$T/log#g" -e "s#^reboot\$#:#" -e "s#^sleep 1\$#:#" \
    -e "s#/tmp/oasis-at-rest#\$T/at-rest#g" -e "s#/tmp/oasis-stay#\$T/stay#g" \
    -e "s#^\([[:space:]]*\)while :; do sleep 3600; done#\1echo RESTING >> \$T/out; exit 0#" \
    -e "s#^\([[:space:]]*\)sleep 600\$#\1echo WAITED >> \$T/out#" \
    -e "s#^\([[:space:]]*\)while \[ -e \$T/stay \]; do sleep 60; done#\1:#" "$SCRIPT" > "$T/script"
export T
# case NAME "setup commands" "what must have happened, joined by |" tries-after
case_() {
	rm -rf "$T/h" "$T/out" "$T/held" "$T/rc"
	mkdir -p "$T/h"
	eval "$2"
	$SH "$T/script" > /dev/null 2>&1
	got="$(tr '\n' '|' < "$T/out" 2>/dev/null)"
	tries="$(cat "$T/h/boot-tries" 2>/dev/null || echo -)"
	if [ "$got" = "$3" ] && [ "$tries" = "$4" ]; then
		echo "ok    $1"
	else
		echo "FAIL  $1: got [$got] tries $tries, wanted [$3] tries $4"
		FAILED=1
	fi
}
L="LAUNCH $T/usr-oasis/alone.sh"
update='cp "$T/bin/update" "$T/h/oasis-ui"'
previous='cp "$T/bin/previous" "$T/h/oasis-ui.previous"'
if [ "$KIND" = no-sonixos ]; then
	case_ "an ordinary start: the image's, none in the folder" ":" "CHARGE image|$L|RAN image|" 1
	case_ "after an erase: no folder at all" 'rm -rf "$T/h"' "CHARGE image|$L|RAN image|" 1
	case_ "an update in the folder" "$update" "CHARGE image|$L|RAN update|" 1
	case_ "ended on purpose: the count is cleared" "$update; echo 0 > \"\$T/rc\"" "CHARGE image|$L|RAN update|" -
	case_ "the side button: the image's, past the update" "$update; touch \"\$T/held\"" "CHARGE image|$L|RAN image|" 1
	case_ "the side button after six: starts afresh" "$update; echo 6 > \"\$T/h/boot-tries\"; touch \"\$T/held\"" "CHARGE image|$L|RAN image|" 1
	case_ "second failed start: the update still" "$update; echo 1 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN update|" 2
	case_ "third failed start: the update still" "$update; echo 2 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN update|" 3
	case_ "fourth failed start: past the update" "$update; echo 3 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN image|" 4
	case_ "sixth failed start: past the update" "$update; echo 5 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN image|" 6
	case_ "after six: stopped, nothing run, the count cleared for next time" "$update; echo 6 > \"\$T/h/boot-tries\"" "CARD image|WAITED|OFF image|" -
	case_ "after six, the power-on after: afresh" "$update" "CHARGE image|$L|RAN update|" 1
	case_ "at rest for the PC: nothing run, once, the count left alone" "$update; touch \"\$T/h/boot-rest\"; echo 2 > \"\$T/h/boot-tries\"" "CARD image|RESTING|" 2
	case_ "a count that makes no sense reads as none" "echo x7 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN image|" 1
	case_ "storage that takes no writes: the image's all the same" 'rm -rf "$T/h"; touch "$T/h"' "CHARGE image|$L|RAN image|" -
	case_ "a new update, third start: the one before it" "$update; $previous; touch \"\$T/h/update-trial\"; echo 2 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN previous|" -
	case_ "a first update, third start: the image's" "$update; touch \"\$T/h/update-trial\"; echo 2 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN image|" -
	[ -e "$T/h/boot-rest" ] && { echo "FAIL  boot-rest left behind"; FAILED=1; }
	if [ $FAILED = 0 ]; then echo "BOOT_SCRIPT_OK no SonixOS ($SH)"; else exit 1; fi
	exit 0
fi
case_ "an ordinary start: the image's, none in the folder" ":" "CHARGE image|$L|RAN image|" 1
case_ "after an erase: no folder at all" 'rm -rf "$T/h"' "CHARGE image|$L|RAN image|" 1
case_ "an update in the folder" "$update" "CHARGE image|$L|RAN update|" 1
case_ "ended on purpose: the count is cleared" "$update; echo 0 > \"\$T/rc\"" "CHARGE image|$L|RAN update|" -
case_ "boot-skip: SonixOS, once" "touch \"\$T/h/boot-skip\"" "SONIXOS|" -
case_ "the side button: SonixOS" "touch \"\$T/held\"" "SONIXOS|" -
case_ "boot-off: SonixOS" "touch \"\$T/h/boot-off\"" "SONIXOS|" -
case_ "second failed start: the update still" "$update; echo 1 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN update|" 2
case_ "third failed start: the update still" "$update; echo 2 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN update|" 3
case_ "fourth failed start: past the update" "$update; echo 3 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN image|" 4
case_ "sixth failed start: past the update" "$update; echo 5 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN image|" 6
case_ "after six: SonixOS" "$update; echo 6 > \"\$T/h/boot-tries\"" "SONIXOS|" 6
case_ "a count that makes no sense reads as none" "echo x7 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN image|" 1
case_ "storage that takes no writes: SonixOS" 'rm -rf "$T/h"; touch "$T/h"' "CHARGE image|SONIXOS|" -
case_ "a new update, third start: the one before it" "$update; $previous; touch \"\$T/h/update-trial\"; echo 2 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN previous|" -
case_ "a first update, third start: the image's" "$update; touch \"\$T/h/update-trial\"; echo 2 > \"\$T/h/boot-tries\"" "CHARGE image|$L|RAN image|" -
if [ $FAILED = 0 ]; then echo "BOOT_SCRIPT_OK ($SH)"; else exit 1; fi
