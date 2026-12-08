#!/bin/sh
#
# Oasis Core, the one interface on the AP80 Pro Max's image (oasis-core's D340), as on the R1 and the R3 Pro II (D294,
# D295): HiBy OS's own init (/etc/init.d/S92_03_start_music_player) starts this at every boot, where it started HiBy's
# player, which is not in this image. Oasis runs from its copy here (/usr/oasis), which an erase of the player's own
# storage cannot touch, or from an update in that storage (/usr/data/oasis) when there is one and it starts.
#
#   boot-rest   this one time, for the PC's tools (session.py stop): nothing started, ADB and the card up,
#               /tmp/oasis-at-rest, until a reboot
#   boot-tries  starts since Oasis last stayed up a minute. At six it stops, as at rest, with the screen dark, so a
#               bad build cannot become a boot loop; the count is cleared, so the next power-on tries afresh, and
#               the player powers off after ten minutes unless the PC has asked it to stay (/tmp/oasis-stay)
#   update-trial  a new Oasis from Software update that has not stayed up a minute: at its third start, the one
#               before it, or the image's if it was the first (D107)
#
# Play held at power-on (oasis_boot_key, 0 mV on the analog key line) clears the count and runs the image's own
# Oasis, past any update. Never the button marked Next, whose 1650 mV starts the recovery, nor the one marked
# Previous, the chip's USB-boot pin (PC28).
#
# HiBy OS's init still brings up everything below its player: the radios' firmware, its system server, Bluetooth's
# bt_init, the network. Whatever ends Oasis restarts the player, as HiBy's own script did when HiBy ended.
H=/usr/data/oasis
B=${OASIS_IMAGE_DIR:-/usr/oasis} # another folder only for a trial by hand on an image without Oasis in it
LOG=/tmp/oasis.log
CARD=/mnt/sd_0
DONE=/tmp/oasis-charge-done
mkdir -p $H 2>/dev/null
echo "OASIS_BOOT $(date) the image's start, Oasis alone" >> $LOG

# ADB from boot (as ap80-boot.sh, D186): on this firmware only HiBy's USB mode started it. Beside the rest of the
# start, not ahead of it (D254).
[ -f /usr/data/disableadb ] || /etc/init.d/T90adb start >> $LOG 2>&1 &

# The card, where mdev has made its node: a partitioned card's first partition, or a card formatted whole. HiBy's
# player had its system server mount it; Oasis reads it at /mnt/sd_0.
card_up() {
	mkdir -p $CARD
	n=0
	while [ $n -lt 50 ] && [ ! -b /dev/mmcblk0p1 ] && [ ! -b /dev/mmcblk0 ]; do
		usleep 100000
		n=$((n + 1))
	done
	if ! grep -q " $CARD " /proc/mounts; then
		for d in /dev/mmcblk0p1 /dev/mmcblk0; do
			[ -b $d ] && mount $d $CARD 2>> $LOG && echo "OASIS_BOOT card $d on $CARD" >> $LOG && break
		done
	fi
}

if [ -f $H/boot-rest ]; then
	rm -f $H/boot-rest
	sync
	card_up
	echo "OASIS_BOOT at rest for the PC" >> $LOG
	touch /tmp/oasis-at-rest
	while :; do sleep 3600; done
fi

tries=$(cat $H/boot-tries 2>/dev/null)
case "$tries" in
'' | *[!0-9]*) tries=0 ;;
esac
key=0
if /usr/bin/oasis_boot_key; then
	key=1
	tries=0
	echo "OASIS_BOOT Play held: the image's own Oasis" >> $LOG
fi
if [ "$tries" -ge 6 ]; then
	rm -f $H/boot-tries
	sync
	card_up
	echo "OASIS_BOOT six failed starts: stopped" >> $LOG
	touch /tmp/oasis-at-rest
	sleep 600
	while [ -e /tmp/oasis-stay ]; do sleep 60; done
	cd $B && exec ./oasis-ui --power-off >> $LOG 2>&1
fi

# A new Oasis that has not stayed up: at its third start, the one before it, or the image's if it was the first
# (D107). The count is of the starts before this one (alone.sh's is after it), so the third is at 2.
if [ -f $H/update-trial ] && [ "$tries" = 2 ]; then
	if [ -f $H/oasis-ui.previous ]; then
		mv -f $H/oasis-ui.previous $H/oasis-ui
	else
		rm -f $H/oasis-ui
	fi
	mv -f $H/update-trial $H/update-failed
	rm -f $H/boot-tries $H/installed.txt $H/previous.txt
	sync
	echo "OASIS_BOOT update would not start: the one before it" >> $LOG
	tries=0
fi

# The charging screen (D250), the image's, as a bad update must not stand in the way of a start; a charge is not a
# failed start (D83), so it comes before the count. It stays until the power key is held (then the start goes on)
# or the cable is pulled (then it powers the player off); any other start it leaves at once.
cd $B || exit 1
rm -f $DONE
(
	./oasis-ui --charge-screen >> $LOG 2>&1
	: > $DONE
) &
charge=$!
n=0
while [ ! -f $DONE ] && [ $n -lt 40 ]; do
	usleep 50000
	n=$((n + 1))
done
wait $charge
rm -f $DONE

# Counted, so six that never stay up a minute stop. With a storage that will not take the count it starts all the
# same: there is nothing else on this image to start instead.
echo $((tries + 1)) > $H/boot-tries 2>/dev/null
sync
card_up

# The update if there is one; the image's after three failed starts of it (the fourth to sixth), or with Play held.
P=$H/oasis-ui
[ -x "$P" ] || P=$B/oasis-ui
case "$tries" in
3 | 4 | 5) P=$B/oasis-ui ;;
esac
[ $key = 1 ] && P=$B/oasis-ui
echo "OASIS_BOOT starts $P" >> $LOG
(
	ulimit -s 1024
	export MALLOC_ARENA_MAX=1 LD_BIND_NOW=1
	exec "$P" --standalone
) >> $LOG 2>&1
rc=$?
# Ended on purpose: not a failed start (D83). A new one on trial has to stay up to show that (D107).
[ $rc -eq 0 ] && [ ! -f $H/update-trial ] && rm -f $H/boot-tries
tail -c 200000 $LOG > $H/last-session.log
cd /
echo "OASIS_BOOT ended rc=$rc: the player restarts" >> $LOG
grep -q " $CARD " /proc/mounts && umount $CARD 2>/dev/null
sync
reboot
