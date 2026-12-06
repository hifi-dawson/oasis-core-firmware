#!/bin/sh

ulimit -s 1024
export MALLOC_ARENA_MAX=1

killall    sonix_player    &>/dev/null
killall -9 sonix_player    &>/dev/null

if [ -f "/usr/bin/batd" ]; then
killall    batd    &>/dev/null
killall -9 batd    &>/dev/null
#/usr/bin/batd -v -s -t5 -o /mnt/sd_0/batlog.txt &
fi

# Oasis or SonixOS (oasis-core's D241, as the R1's image of D166). Oasis, from its copy in this
# image, which an erase of the player's own storage cannot touch. alone.sh runs an update from
# that storage if there is one, and goes past it if it will not start. SonixOS when a file in
# Oasis's folder there says so:
#
#   boot-skip   this one time
#   boot-off    until told otherwise (session.py boot off)
#   boot-tries  starts since Oasis last stayed up a minute: at six, SonixOS, so a
#               bad build cannot become a boot loop
#
# Volume down held at power-on is SonixOS too (oasis_boot_key), and so is a storage that will
# not take the count, as then nothing could stop a loop. Never Volume up, which starts the
# recovery, nor the lower skip key, the chip's USB boot pin. Oasis's charging screen comes ahead of the count,
# as a charge is not a failed start, and is always the image's, as a bad update must not stand
# in the way of a start.
H=/usr/data/oasis
B=/usr/oasis
if [ -x $B/oasis-ui ] && [ -f $B/alone.sh ]; then
	mkdir -p $H 2>/dev/null
	if [ -f $H/boot-skip ]; then
		rm -f $H/boot-skip
		sync
	elif /usr/bin/oasis_boot_key; then
		:
	elif [ ! -f $H/boot-off ]; then
		tries=$(cat $H/boot-tries 2>/dev/null)
		case "$tries" in
		'' | *[!0-9]*) tries=0 ;;
		esac
		if [ "$tries" -lt 6 ]; then
			$B/oasis-ui --charge-screen >> /tmp/oasis.log 2>&1
			if echo $((tries + 1)) > $H/boot-tries; then
				sync
				exec /usr/bin/sonix_launch $B/alone.sh
			fi
		fi
	fi
fi

#/usr/bin/sonix_player &>/dev/null
[ -x /usr/bin/sonix_launch ] && exec /usr/bin/sonix_launch /usr/bin/sonix_player
/usr/bin/sonix_player
sleep 1
reboot
