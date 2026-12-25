#!/bin/bash
# The M1 Plus's card run (card-m1plus/run-oasis.sh) with stand-ins for the player, through each way an update's start
# can go (D315): an update on trial counted at each start and put back at the third, as alone.sh does on the HiBys;
# Software update's ask to start the card's program again; power gone between the renames that put a program in place;
# Play held, and Play held while Check card repairs the card (D478). tools/m1plus-run-test.sh. Run by busybox's sh if there is one, as on the player, and by sh if not.
HERE="$(cd "$(dirname "$0")/.." && pwd)"
SH=sh
command -v busybox > /dev/null && SH="busybox sh"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
FAILED=0
mkdir -p "$T/bin"
C=$T/card/oasis/oasis-core
# Two programs, the one before and the new one. Each says it ran, with what it was told, then does what $T/do-<name>
# says: ok (ends, 0), crash (ends, 1), held (Play held, then ends, 1), or update (installs the new one as update.c does
# on the card and asks for it to be started, then ends, 0).
for name in old new; do
	cat > "$T/bin/$name" <<EOF
#!/bin/sh
echo "RAN $name" >> "\$T/out"
[ "\$OASIS_PROGRAM_HOME" = "$C" ] && [ "\$OASIS_RUN_DIR" = "\$T/tmp/oasis-core" ] && [ "\$OASIS_RESTART_MARK" = "\$T/tmp/oasis-updated" ] ||
	echo "TOLD wrong: \$OASIS_PROGRAM_HOME \$OASIS_RUN_DIR \$OASIS_RESTART_MARK" >> "\$T/out"
case "\$(cat "\$T/do-$name" 2>/dev/null)" in
ok) exit 0 ;;
held) touch "\$T/tmp/oasis-play-held"; exit 1 ;;
play)
	echo \$\$ > "\$T/tmp/pid-oasis-ui"
	trap 'echo "TOLD \$(cat "\$T/now" 2>/dev/null)" >> "\$T/out"; exit 1' TERM
	. "\$T/play.sh"
	echo "NEVER TOLD" >> "\$T/out"
	exit 1 ;;
update)
	cp "\$T/bin/new" "$C/oasis-ui.new"
	rm -f "$C/oasis-ui.previous"
	mv "$C/oasis-ui" "$C/oasis-ui.previous"
	echo new > "$C/update-trial"
	mv "$C/oasis-ui.new" "$C/oasis-ui"
	touch "\$T/tmp/oasis-updated"
	echo ok > "\$T/do-$name" # once
	exit 0 ;;
*) exit 1 ;;
esac
EOF
done
chmod +x "$T"/bin/*
sed -e "s#^O=/mnt/mmc/oasis#O=\$T/card/oasis#" -e "s#^H=/tmp/oasis-core#H=\$T/tmp/oasis-core#" -e "s#^LOG=/tmp/#LOG=\$T/tmp/#" \
    -e "s#^RUNNING=/tmp/#RUNNING=\$T/tmp/#" -e "s#^AGAIN=/tmp/#AGAIN=\$T/tmp/#" -e "s#^UPDATED=/tmp/#UPDATED=\$T/tmp/#" \
    -e "s#^HELD=/tmp/#HELD=\$T/tmp/#" -e "s#^REPAIR=/usr/data/oasis/#REPAIR=\$T/data/oasis/#" \
    -e "s#sleep 0.5\$#sleep 0.05#" -e "s#sleep 8\$#sleep 0.4#" -e "s#^BEFORE=/tmp/#BEFORE=\$T/tmp/#" -e "s#/tmp/oasis-run.out#\$T/tmp/oasis-run.out#g" \
    -e "s#^\[ -f /mnt/data/shanlingmcu \].*#:#" -e "s#^\[ -d /mnt/data/dmrdata \].*#:#" -e "s#^grep -q \" /usr/data \".*#:#" \
    -e "s#^mkdir -p /usr/data/oasis#:#" -e "s#sleep 60#sleep 0#" -e "s#sleep 5\$#sleep 0.2#" -e "s#sleep 1\$#sleep 0.2#" \
    -e "s#sleep 1.5 #sleep 0.3 #" -e "s#^\([[:space:]]*\)ulimit -s 1024#\1:#" -e "s#^IMAGE=/usr/oasis#IMAGE=\$T/image#" \
    -e "s#^OWN=/mnt/data/oasis-program#OWN=\$T/data/oasis-program#" "$HERE/card-m1plus/run-oasis.sh" > "$T/run-oasis.sh"
# outside the comments, and what only reads where the card is mounted
grep -v '^[[:space:]]*#' "$T/run-oasis.sh" | grep -v '/proc/mounts\|^df ' | grep -Eq '(^|[^T])/(mnt/mmc|tmp/oasis|usr/data/oasis)' &&
	{ echo "FAIL  a real path left in run-oasis.sh"; FAILED=1; }
export T
# case NAME "setup commands" "what ran, joined by |" "tries after" "what must hold after"
case_() {
	rm -rf "$T/card" "$T/tmp" "$T/out" "$T"/do-*
	mkdir -p "$C/fonts" "$T/tmp"
	: > "$C/fonts/default.otf"
	: > "$C/fonts/bold.otf"
	cp "$T/bin/old" "$C/oasis-ui"
	eval "$2"
	$SH "$T/run-oasis.sh" > /dev/null 2>&1
	sleep 0.4 # the run's own loops see it has ended
	got="$(tr '\n' '|' < "$T/out" 2>/dev/null)"
	tries="$(cat "$C/boot-tries" 2>/dev/null || echo -)"
	if [ "$got" = "$3" ] && [ "$tries" = "$4" ] && eval "$5"; then
		echo "ok    $1"
	else
		echo "FAIL  $1: ran [$got] tries $tries, wanted [$3] tries $4 and: $5"
		FAILED=1
	fi
}
is() { cmp -s "$C/oasis-ui${2:+.$2}" "$T/bin/$1"; }
trial='cp "$T/bin/old" "$C/oasis-ui.previous"; cp "$T/bin/new" "$C/oasis-ui"; echo new > "$C/update-trial"'
case_ "an ordinary start" 'echo ok > "$T/do-old"' "RAN old|" - 'is old && [ ! -f "$C/update-trial" ]'
case_ "an update on trial that starts: counted once, still on trial" "$trial; echo ok > \"\$T/do-new\"" "RAN new|" 1 \
	'is new && is old previous && [ -f "$C/update-trial" ]'
case_ "an update that fails each start: twice, then the one before it, said" "$trial; echo ok > \"\$T/do-old\"" \
	"RAN new|RAN new|RAN old|" - 'is old && [ ! -f "$C/oasis-ui.previous" ] && [ ! -f "$C/update-trial" ] && [ -f "$C/update-failed" ]'
case_ "the third power-on of an update: the one before it" "$trial; echo 2 > \"\$C/boot-tries\"; echo ok > \"\$T/do-old\"" "RAN old|" - \
	'is old && [ -f "$C/update-failed" ]'
case_ "a count that makes no sense reads as none" "$trial; echo x7 > \"\$C/boot-tries\"; echo ok > \"\$T/do-new\"" "RAN new|" 1 'is new'
case_ "Software update in the run: the card's new one started, on trial" 'echo update > "$T/do-old"; echo ok > "$T/do-new"' \
	"RAN old|RAN new|" 1 'is new && is old previous && [ -f "$C/update-trial" ] && [ ! -f "$T/tmp/oasis-updated" ]'
case_ "Software update in the run, the new one failing: back to the one before" 'echo update > "$T/do-old"' \
	"RAN old|RAN new|RAN new|RAN old|" - 'is old && [ -f "$C/update-failed" ]'
case_ "power gone between update.c's renames: the one before it" \
	'cp "$T/bin/old" "$C/oasis-ui.previous"; mv "$C/oasis-ui" "$C/gone"; cp "$T/bin/new" "$C/oasis-ui.new"; echo new > "$C/update-trial"; echo ok > "$T/do-old"' \
	"RAN old|" - 'is old && [ ! -f "$C/oasis-ui.new" ] && [ ! -f "$C/update-trial" ] && [ ! -f "$C/oasis-ui.previous" ]'
case_ "power gone in the middle of Go back: Go back done" \
	'mv "$C/oasis-ui" "$C/oasis-ui.previous"; cp "$T/bin/new" "$C/oasis-ui.swap"; echo ok > "$T/do-old"' \
	"RAN old|" - 'is old && is new previous && [ ! -f "$C/oasis-ui.swap" ]'
case_ "power gone at the end of Go back: Go back done" \
	'cp "$T/bin/new" "$C/oasis-ui.swap"; echo ok > "$T/do-old"' \
	"RAN old|" - 'is old && is new previous && [ ! -f "$C/oasis-ui.swap" ]'
case_ "Play held, on trial: the run ends" "$trial; echo held > \"\$T/do-new\"" "RAN new|" 1 'is new && [ -f "$C/update-trial" ]'
case_ "an update with nothing before it, failing: two starts in the run, then it ends, its third counted" \
	'cp "$T/bin/new" "$C/oasis-ui"; echo new > "$C/update-trial"' "RAN new|RAN new|" 3 'is new && [ -f "$C/update-trial" ]'
case_ "an ordinary program that fails: not started again" ':' "RAN old|" - 'is old'
case_ "proven, the count is cleared" 'echo 2 > "$C/boot-tries"; echo ok > "$T/do-old"' "RAN old|" - 'is old'
# Play held, read at the pin as on the player (D478): stand-ins for cmd_gpio (what $T/pin says: 1 up, 0 down) and for
# pidof (the program's own note of itself), and a checker that is any program run with --card-check, as Check card's is.
# The program does what $T/play.sh says and writes when it was told to end; the hold is ten reads of the pin, here
# half a second or so. The marker is session.c's CHECK_MARKER: "cid fs when pid start".
mkdir -p "$T/fake"
printf '#!/bin/sh\ncat "$T/pin" 2>/dev/null\n' > "$T/fake/cmd_gpio"
printf '#!/bin/sh\ncat "$T/tmp/pid-$1" 2>/dev/null\n' > "$T/fake/pidof"
printf '#!/bin/sh\nsleep "$1"\n' > "$T/fake/checker"
chmod +x "$T"/fake/*
M=$T/data/oasis/card-repair
hold_case() { # NAME "what the program does" "what ran and was said, joined by |" "what must hold after"
	rm -rf "$T/card" "$T/tmp" "$T/out" "$T/data" "$T/pin" "$T/now" "$T"/do-*
	mkdir -p "$C/fonts" "$T/tmp" "$T/data/oasis"
	: > "$C/fonts/default.otf"
	: > "$C/fonts/bold.otf"
	cp "$T/bin/old" "$C/oasis-ui"
	echo play > "$T/do-old"
	printf '%s\n' "$2" > "$T/play.sh"
	M="$M" PATH="$T/fake:$PATH" $SH "$T/run-oasis.sh" > /dev/null 2>&1
	sleep 0.4
	got="$(tr '\n' '|' < "$T/out" 2>/dev/null)"
	if [ "$got" = "$3" ] && eval "$4"; then
		echo "ok    $1"
	else
		echo "FAIL  $1: [$got], wanted [$3] and: $4"
		grep "OASIS_RUN.*Play" "$T/tmp/oasis-run.out" 2>/dev/null | sed 's/^/        /'
		FAILED=1
	fi
}
up='echo 1 > "$T/pin"; sleep 0.3'                       # the key seen up, as the watch needs before it counts
down='echo 0 > "$T/pin"'                                # and held from here on
stay='sleep 6 & wait $!'                                # the program going on, until it is told to end
checker='sh "$T/fake/checker" 2.5 --card-check & c=$!'  # a repair several holds long
ended='[ -f "$T/tmp/oasis-play-held" ]'
hold_case "Play held: Oasis ended" "$up; echo held > \"\$T/now\"; $down; $stay" "RAN old|TOLD held|" "$ended"
hold_case "Play held while the card is repaired: not until the repair has ended" \
	"$up; $checker; echo \"cid 1 \$(date +%s) \$c 77\" > \"\$M\"; echo 'in the repair' > \"\$T/now\"; $down; wait \$c; rm \"\$M\"; echo 'after the repair' > \"\$T/now\"; $stay" \
	"RAN old|TOLD after the repair|" "$ended"
hold_case "held as a repair begins, its checker not yet started: not then either" \
	"$up; echo \"cid 1 \$(date +%s) 0 0\" > \"\$M\"; echo 'before the checker' > \"\$T/now\"; $down; sleep 1.5 & wait \$!; $checker; echo \"cid 1 \$(date +%s) \$c 77\" > \"\$M\"; echo 'in the repair' > \"\$T/now\"; wait \$c; rm \"\$M\"; echo 'after the repair' > \"\$T/now\"; $stay" \
	"RAN old|TOLD after the repair|" "$ended"
hold_case "a marker whose checker is gone (a repair cut short, or another card's): Play held ends Oasis" \
	"$up; sh -c : & g=\$!; wait \$g; echo \"cid 1 \$(date +%s) \$g 77\" > \"\$M\"; echo 'a marker left behind' > \"\$T/now\"; $down; $stay" \
	"RAN old|TOLD a marker left behind|" "$ended"
hold_case "a marker whose number is now another program's: Play held ends Oasis" \
	"$up; echo \"cid 1 \$(date +%s) \$\$ 77\" > \"\$M\"; echo 'not a checker' > \"\$T/now\"; $down; $stay" \
	"RAN old|TOLD not a checker|" "$ended"
hold_case "a marker with no checker, from long before: Play held ends Oasis" \
	"$up; echo \"cid 1 \$((\$(date +%s) - 3600)) 0 0\" > \"\$M\"; echo 'an old marker' > \"\$T/now\"; $down; $stay" \
	"RAN old|TOLD an old marker|" "$ended"
hold_case "a marker that cannot be read: Play held ends Oasis" \
	"$up; echo 'not a marker' > \"\$M\"; echo 'no marker to read' > \"\$T/now\"; $down; $stay" "RAN old|TOLD no marker to read|" "$ended"
# Told to end, Oasis starts a repair before it has gone: it is not stopped under it. Without the wait, the repair's end is never said.
hold_case "told to end, then a repair begun before it has gone: not stopped under it" \
	"trap 'echo TOLD >> \"\$T/out\"; $checker; echo \"cid 1 \$(date +%s) \$c 77\" > \"\$M\"; wait \$c; rm \"\$M\"; echo \"REPAIR ENDED\" >> \"\$T/out\"; sleep 6' TERM; $up; $down; $stay" \
	"RAN old|TOLD|REPAIR ENDED|" "$ended"
# Started by the launcher from the image (D331): the program's home is the player's own storage, where Software update
# writes, seeded from the image's and kept until an image with another program is flashed.
H=$T/data/oasis-program
image_case() { # NAME "setup commands" "what ran" "what must hold after"
	rm -rf "$T/card" "$T/tmp" "$T/out" "$T/data" "$T/image" "$T"/do-*
	mkdir -p "$T/tmp" "$T/data" "$T/image/fonts" "$T/image/language" "$T/card"
	: > "$T/image/fonts/default.otf"; : > "$T/image/fonts/bold.otf"; : > "$T/image/language/English.ini"
	cp "$T/bin/old" "$T/image/oasis-ui"
	eval "$2"
	OASIS_FROM_IMAGE=1 $SH "$T/run-oasis.sh" > /dev/null 2>&1
	sleep 0.4
	got="$(tr '\n' '|' < "$T/out" 2>/dev/null)"
	if [ "$got" = "$3" ] && eval "$4"; then
		echo "ok    $1"
	else
		echo "FAIL  $1: ran [$got], wanted [$3] and: $4"
		tail -6 "$T/tmp/oasis-run.out" 2>/dev/null | sed 's/^/        /'
		FAILED=1
	fi
}
same() { cmp -s "$T/bin/$1" "$2"; }
sed -i "s#= \"$C\" \]#= \"\${WANT_HOME:-$C}\" ]#" "$T"/bin/*
export WANT_HOME=$H
kept='[ -f "$H/image.txt" ]'
image_case "the image's, no card: its program in the player's storage, run" 'echo ok > "$T/do-old"' "RAN old|" 'same old "$H/oasis-ui" && '"$kept"
image_case "the image's: the fonts and words come from the image" 'echo ok > "$T/do-old"' "RAN old|" \
	'[ -f "$T/tmp/oasis-core/fonts/default.otf" ] && [ -f "$T/tmp/oasis-core/language/English.ini" ]'
image_case "the image's: nothing is written on a card with no oasis folder" 'echo ok > "$T/do-old"' "RAN old|" '[ -z "$(ls -A "$T/card")" ]'
seeded='mkdir -p "$H"; cp "$T/bin/old" "$H/oasis-ui"; sha256sum < "$T/image/oasis-ui" | cut -d" " -f1 > "$H/image.txt"'
image_case "an update to it: that is run, the image's being the one it updated" \
	"$seeded; cp \"\$T/bin/old\" \"\$H/oasis-ui.previous\"; cp \"\$T/bin/new\" \"\$H/oasis-ui\"; echo ok > \"\$T/do-new\"" "RAN new|" 'same new "$H/oasis-ui"'
image_case "an image with another program: that one, the update to the one before gone" \
	"$seeded; cp \"\$T/bin/old\" \"\$H/oasis-ui\"; cp \"\$T/bin/old\" \"\$H/oasis-ui.previous\"; echo x > \"\$H/update-trial\"; cp \"\$T/bin/new\" \"\$T/image/oasis-ui\"; echo ok > \"\$T/do-new\"" \
	"RAN new|" 'same new "$H/oasis-ui" && [ ! -e "$H/oasis-ui.previous" ] && [ ! -e "$H/update-trial" ]'
image_case "Software update in the run" \
	"$seeded; sed -i 's#$C#$H#g' \"\$T/bin/old\"; cp \"\$T/bin/old\" \"\$T/image/oasis-ui\"; echo update > \"\$T/do-old\"; echo ok > \"\$T/do-new\"" \
	"RAN old|RAN new|" 'same new "$H/oasis-ui" && same old "$H/oasis-ui.previous" && [ -f "$H/update-trial" ]'
image_case "an update that fails each start: the one before it" \
	"$seeded; cp \"\$T/bin/old\" \"\$H/oasis-ui.previous\"; cp \"\$T/bin/new\" \"\$H/oasis-ui\"; echo new > \"\$H/update-trial\"; echo ok > \"\$T/do-old\"" \
	"RAN new|RAN new|RAN old|" 'same old "$H/oasis-ui" && [ -f "$H/update-failed" ]'
image_case "its copy half written, the power gone: made again" \
	'mkdir -p "$H"; echo half > "$H/oasis-ui.part"; echo ok > "$T/do-old"' "RAN old|" 'same old "$H/oasis-ui" && [ ! -e "$H/oasis-ui.part" ]'
image_case "its copy spoiled, no update to it: the image's again" \
	"$seeded; echo spoiled > \"\$H/oasis-ui\"; echo ok > \"\$T/do-old\"" "RAN old|" 'same old "$H/oasis-ui"'
image_case "storage that cannot be written: the image's, run from it all the same" 'rm -rf "$T/data"; : > "$T/data"; export WANT_HOME=$T/image; echo ok > "$T/do-old"' "RAN old|" ':'
if [ $FAILED = 0 ]; then echo "M1PLUS_RUN_SCRIPT_OK ($SH)"; else exit 1; fi
