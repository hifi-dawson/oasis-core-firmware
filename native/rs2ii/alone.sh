#!/bin/sh
# Oasis on its own (D70, D72), started under sonix_launch: whatever ends this restarts the player.
# The limits are those sonix_player.sh sets. The log is in memory, as the card comes and goes and
# /usr/data writes every line through to flash; the end of it is kept beside Oasis for after the
# restart.
#
# Two places it can run from (D112). The player's own storage holds its settings, and an update if
# one has been installed. An image with Oasis in it holds a copy that never changes and that an
# erase of the storage cannot touch, and its fonts, so that is where it runs from when it is there.
H=/usr/data/oasis
B=${OASIS_IMAGE_DIR:-/usr/oasis}
cd "$B" 2>/dev/null || cd "$H" || exit 1
mkdir -p "$H"
# The lowest side button: the boot script read it before the charging screen,
# and a knob on that screen brings us here, so it is read again now (D93).
if /usr/bin/oasis_boot_key && [ -x /usr/bin/sonix_player ]; then
	rm -f "$H/boot-tries"
	sync
	echo "OASIS_BOOT side button held: SonixOS" >> /tmp/oasis.log
	exec /usr/bin/sonix_player
fi
tries=$(cat "$H/boot-tries" 2>/dev/null)
# A new Oasis that has not stayed up: at its third start, the one before it (D107), or the image's
# if it was the first. This is the last moment to, as the boot script counts these starts.
if [ -f "$H/update-trial" ] && [ "$tries" = 3 ] && { [ -f "$H/oasis-ui.previous" ] || [ -x "$B/oasis-ui" ]; }; then
	if [ -f "$H/oasis-ui.previous" ]; then
		mv -f "$H/oasis-ui.previous" "$H/oasis-ui"
	else
		rm -f "$H/oasis-ui"
	fi
	mv -f "$H/update-trial" "$H/update-failed"
	rm -f "$H/boot-tries" "$H/installed.txt" "$H/previous.txt"
	sync
	echo "OASIS_BOOT update would not start: the one before it" >> /tmp/oasis.log
	tries=0
fi
# The update if there is one. The image's after three failed starts of that, and, with no SonixOS
# to go to, with the side button held.
P=$H/oasis-ui
[ -x "$P" ] || P=$B/oasis-ui
if [ -x "$B/oasis-ui" ]; then
	case "$tries" in
	4 | 5 | 6) P=$B/oasis-ui ;;
	esac
	/usr/bin/oasis_boot_key && P=$B/oasis-ui
fi
ulimit -s 1024
export MALLOC_ARENA_MAX=1 LD_BIND_NOW=1
"$P" --standalone >> /tmp/oasis.log 2>&1
rc=$?
# Ended on purpose: not a failed start, for the boot script's count (D83). A new one on
# trial has to stay up to show that: one that only ends at once would restart for ever (D107).
[ $rc -eq 0 ] && [ ! -f "$H/update-trial" ] && rm -f "$H/boot-tries"
tail -c 200000 /tmp/oasis.log > "$H/last-session.log"
sync
exit $rc
