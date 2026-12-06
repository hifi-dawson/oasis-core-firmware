#!/bin/sh

ulimit -s 1024
export MALLOC_ARENA_MAX=1

if [ -f "/usr/bin/batd" ]; then
killall    batd    &>/dev/null
killall -9 batd    &>/dev/null
#/usr/bin/batd -v -s -t5 -o /mnt/sd_0/batlog.txt &
fi

# Oasis Core, the one interface on this image (oasis-core's D295, as the R1's of D294 and the RS2 II's
# image 9 of D134), from its copy here, which an erase of the player's own storage cannot touch.
# alone.sh runs an update from that storage if there is one, and goes past it if it will not start.
#
#   boot-rest   this one time, for the PC's tools (session.py stop): nothing started, the logo
#               up, ADB and the card, until a reboot
#   boot-tries  starts since Oasis last stayed up a minute. At six it stops, the same as at rest,
#               so a bad build cannot become a boot loop, and clears the count, so the next
#               power-on tries afresh, perhaps with the card out
#
# Volume down held at power-on (oasis_boot_key) clears the count too, and alone.sh then runs the
# image's own copy, past any update. Never Volume up, which starts the recovery, nor the lower skip
# key, the chip's USB boot pin. Oasis's charging screen comes ahead of the count, as a charge is not a
# failed start, and is always the image's, as a bad update must not stand in the way of a start.
H=/usr/data/oasis
B=/usr/oasis
mkdir -p $H 2>/dev/null
if [ -f $H/boot-rest ]; then
	rm -f $H/boot-rest
	sync
	$B/oasis-ui --card-up >> /tmp/oasis.log 2>&1
	touch /tmp/oasis-at-rest
	while :; do sleep 3600; done
fi
tries=$(cat $H/boot-tries 2>/dev/null)
case "$tries" in
'' | *[!0-9]*) tries=0 ;;
esac
/usr/bin/oasis_boot_key && tries=0
if [ "$tries" -ge 6 ]; then
	rm -f $H/boot-tries
	sync
	echo "OASIS_BOOT six failed starts: stopped" >> /tmp/oasis.log
	$B/oasis-ui --card-up >> /tmp/oasis.log 2>&1
	# Off in ten minutes, so a player left like this does not run its battery down with the
	# screen lit, unless the PC has asked it to stay.
	sleep 600
	while [ -e /tmp/oasis-stay ]; do sleep 60; done
	exec $B/oasis-ui --power-off >> /tmp/oasis.log 2>&1
fi
$B/oasis-ui --charge-screen >> /tmp/oasis.log 2>&1
# With a storage that will not take the count, it starts all the same: there is nothing else on
# this image to start instead.
echo $((tries + 1)) > $H/boot-tries 2>/dev/null
sync
exec /usr/bin/sonix_launch $B/alone.sh
sleep 1
reboot
