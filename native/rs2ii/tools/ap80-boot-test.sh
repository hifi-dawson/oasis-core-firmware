#!/bin/bash
# The AP80 Pro Max's two boot scripts together (image-ap80/hiby_player.sh, which is in its image, and
# image-ap80/ap80-boot.sh, which is beside Oasis), with stand-ins for the player, through each way a start can go:
# tools/ap80-boot-test.sh. Run by busybox's sh if there is one, as on the player, and by sh if not.
HERE="$(cd "$(dirname "$0")/.." && pwd)"
SH=sh
command -v busybox > /dev/null && SH="busybox sh"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
FAILED=0
mkdir -p "$T/bin"
cat > "$T/bin/key" <<'EOF'
#!/bin/sh
[ -f "$T/held" ]
EOF
cat > "$T/bin/usleep" <<'EOF'
#!/bin/sh
sleep 0.02
EOF
# Oasis: its charging screen as $T/charge says (none: not a charge, it leaves at once; cable: its line, up for a
# while, then the power key; hang: up for a while with no line), and the program itself.
for name in update previous; do
	cat > "$T/bin/$name" <<EOF
#!/bin/sh
case "\$1" in
--charge-screen)
	echo "CHARGE $name" >> "\$T/out"
	case "\$(cat "\$T/charge" 2>/dev/null)" in
	cable) echo "charge: power-on status 0x00, cable in, lit by the cable"; sleep 2.5; echo "DURING \$(cat "\$T/h/boot-tries" 2>/dev/null || echo -)" >> "\$T/out" ;;
	off) echo "charge: powered off with the cable in, still in"; sleep 2.5; echo "DURING \$(cat "\$T/h/boot-tries" 2>/dev/null || echo -)" >> "\$T/out" ;;
	hang) sleep 2.5; echo "DURING \$(cat "\$T/h/boot-tries" 2>/dev/null || echo -)" >> "\$T/out" ;;
	*) echo "charge: power-on status 0x01, cable in, not a charge" ;;
	esac ;;
*) echo "RAN $name" >> "\$T/out"; exit \$(cat "\$T/rc" 2>/dev/null || echo 1) ;;
esac
EOF
done
cat > "$T/bin/hiby" <<'EOF'
#!/bin/sh
echo HIBY >> "$T/out"
EOF
chmod +x "$T"/bin/*
sed -e "s#^H=/usr/data/oasis#H=\$T/h#" -e "s#^LOG=/tmp/oasis.log#LOG=\$T/log#" -e "s#^CARD=/mnt/sd_0#CARD=\$T/card#" \
    -e "s#^DONE=/tmp/oasis-charge-done#DONE=\$T/done#" -e "s#^\[ -f /usr/data/disableadb \].*#:#" \
    -e "s#while \[ \$n -lt 50 \]#while [ \$n -lt 0 ]#" -e "s#^\([[:space:]]*\)ulimit -s 1024#\1:#" \
    -e "s#/tmp/oasis-hold#\$T/hold#" -e "s#^reboot\$#echo REBOOT >> \$T/out#" "$HERE/image-ap80/ap80-boot.sh" > "$T/ap80-boot.sh"
sed -e "s#^H=/usr/data/oasis#H=\$T/h#" -e "s#/usr/bin/oasis_boot_key#\$T/bin/key#g" -e "s#^killall.*#:#" \
    -e "s#^if \[ -f \"/usr/bin/batd\" \]; then#if false; then#" -e "s#^/usr/bin/hiby_player\$#\$T/bin/hiby; exit 0#" \
    -e "s#exec /bin/sh \$H/ap80-boot.sh#exec $SH \$H/ap80-boot.sh#" "$HERE/image-ap80/hiby_player.sh" > "$T/script"
for f in "$T/ap80-boot.sh" "$T/script"; do
	# outside the comments and HiBy's own battery log, which the stand-in never reaches
	grep -v '^[[:space:]]*#' "$f" | grep -v batd | grep -q "/usr/data/oasis\|/tmp/oasis\|/mnt/sd_0" && { echo "FAIL  a real path left in $(basename "$f")"; FAILED=1; }
done
export T
export PATH="$T/bin:$PATH"
# case NAME "setup commands" "what must have happened, joined by |" tries-after
case_() {
	rm -rf "$T/h" "$T/out" "$T/held" "$T/rc" "$T/charge" "$T/hold" "$T/log" "$T/done"
	mkdir -p "$T/h/fonts"
	cp "$T/bin/update" "$T/h/oasis-ui"
	cp "$T/ap80-boot.sh" "$T/h/ap80-boot.sh"
	: > "$T/h/fonts/default.otf"
	: > "$T/h/fonts/bold.otf"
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
previous='cp "$T/bin/previous" "$T/h/oasis-ui.previous"'
case_ "an ordinary start" ":" "CHARGE update|RAN update|REBOOT|" 1
case_ "ended on purpose: the count is cleared" 'echo 0 > "$T/rc"' "CHARGE update|RAN update|REBOOT|" -
case_ "held for the PC: no restart" 'echo 0 > "$T/rc"; touch "$T/hold"' "CHARGE update|RAN update|" -
case_ "no Oasis installed: HiBy OS" 'rm -f "$T/h/oasis-ui"' "HIBY|" -
case_ "boot-skip: HiBy OS, once" 'touch "$T/h/boot-skip"' "HIBY|" -
case_ "Play held: HiBy OS" 'touch "$T/held"' "HIBY|" -
case_ "boot-off: HiBy OS" 'touch "$T/h/boot-off"' "HIBY|" -
case_ "sixth failed start: Oasis still" 'echo 5 > "$T/h/boot-tries"' "CHARGE update|RAN update|REBOOT|" 6
case_ "after six: HiBy OS" 'echo 6 > "$T/h/boot-tries"' "HIBY|" 6
case_ "a count that makes no sense reads as none" 'echo x7 > "$T/h/boot-tries"' "CHARGE update|RAN update|REBOOT|" 1
case_ "a start by the cable: not counted while it charges, counted when the key starts it" 'echo cable > "$T/charge"' "CHARGE update|DURING -|RAN update|REBOOT|" 1
case_ "Power off with the cable in, after failed starts: their count kept" 'echo off > "$T/charge"; echo 3 > "$T/h/boot-tries"' "CHARGE update|DURING 3|RAN update|REBOOT|" 4
case_ "a program that hangs there with no line: its count stands" 'echo hang > "$T/charge"; echo 2 > "$T/h/boot-tries"' "CHARGE update|DURING 3|RAN update|REBOOT|" 3
case_ "a new update, second start: itself still" "$previous; touch \"\$T/h/update-trial\"; echo 1 > \"\$T/h/boot-tries\"" "CHARGE update|RAN update|REBOOT|" 2
case_ "a new update, third start: the one before it" "$previous; touch \"\$T/h/update-trial\"; echo 2 > \"\$T/h/boot-tries\"" "CHARGE previous|RAN previous|REBOOT|" -
case_ "a new update that ends at once with no error: still on trial, still counted" "$previous; touch \"\$T/h/update-trial\"; echo 0 > \"\$T/rc\"" "CHARGE update|RAN update|REBOOT|" 1
[ -f "$T/h/update-trial" ] || { echo "FAIL  the trial's mark went"; FAILED=1; }
if [ $FAILED = 0 ]; then echo "AP80_BOOT_SCRIPT_OK ($SH)"; else exit 1; fi
