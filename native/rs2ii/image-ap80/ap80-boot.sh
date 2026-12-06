#!/bin/sh
# Oasis at power-on on the AP80 Pro Max (oasis-core's D186), from the image's hiby_player.sh. Kept beside Oasis in
# the player's own storage, not in the image, so it changes with Oasis and not with a flash.
#
# HiBy OS is not started, so nothing that HiBy does at its start is done here unless it is done below: ADB, by the
# firmware's own script (T90adb), and the card, which HiBy has its sys_server mount on request and Oasis reads at
# /mnt/sd_0. Whatever ends Oasis restarts the player, as HiBy's own script does when HiBy ends, and the image's
# script then chooses again (boot-skip for HiBy OS once; boot-tries to give up on a build that will not stay up).
H=/usr/data/oasis
LOG=/tmp/oasis.log
CARD=/mnt/sd_0
DONE=/tmp/oasis-charge-done
echo "OASIS_BOOT $(date) the image's start" >> $LOG

# ADB from boot, as the R1's image (S91adb_always): on this firmware only HiBy's USB mode starts it otherwise.
# Beside the rest of the start, not ahead of it (D254): the firmware's script takes 0.6 s to bring the USB port up,
# and Oasis was waiting for it.
[ -f /usr/data/disableadb ] || /etc/init.d/T90adb start >> $LOG 2>&1 &

cd $H || exit 1

# A new Oasis from the card's update file that has not stayed up (D107): at its third start, the one before it,
# as alone.sh does on the players with Oasis in their image. The image's script has counted this start already.
tries=$(cat $H/boot-tries 2>/dev/null)
case "$tries" in
'' | *[!0-9]*) tries=0 ;;
esac
if [ -f $H/update-trial ] && [ $tries -eq 3 ] && [ -f $H/oasis-ui.previous ]; then
	mv -f $H/oasis-ui.previous $H/oasis-ui
	mv -f $H/update-trial $H/update-failed
	rm -f $H/boot-tries $H/installed.txt $H/previous.txt
	sync
	echo "OASIS_BOOT update would not start: the one before it" >> $LOG
	tries=0
fi

# The charging screen (D250), when this start is the cable's and not the power key's, or follows Power off with
# the cable in: Sonix's, which stays until the power key is held (then the start goes on) or the cable is pulled
# (then it powers the player off and never comes back here). Any other start it leaves at once. A charge is not a
# failed start (D83), and the image's script counted this one before it could know: once the screen is up, which
# its own line in the log says, the count is taken back, and made again if the start goes on. The line is asked
# for so that a program that only hangs here keeps its count, and the sixth start is still HiBy OS.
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
if [ ! -f $DONE ] && grep -q '^charge: .*\(still in\|lit by the cable\|, a charge\)$' $LOG; then
	if [ $tries -gt 1 ]; then
		echo $((tries - 1)) > $H/boot-tries
	else
		rm -f $H/boot-tries
	fi
	sync
	echo "OASIS_BOOT charging: not counted as a start" >> $LOG
	wait $charge
	[ $tries -gt 0 ] && echo $tries > $H/boot-tries && sync
	echo "OASIS_BOOT the power key: the start goes on" >> $LOG
else
	wait $charge
fi
rm -f $DONE

# The card, where mdev has made its node: a partitioned card's first partition, or a card formatted whole.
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

(
	ulimit -s 1024
	export MALLOC_ARENA_MAX=1 LD_BIND_NOW=1
	exec ./oasis-ui --standalone
) >> $LOG 2>&1
rc=$?
# Ended on purpose: not a failed start, for the image's count (D83). A new one on trial has to stay up to show
# that: one that only ends at once would restart for ever (D107).
[ $rc -eq 0 ] && [ ! -f $H/update-trial ] && rm -f $H/boot-tries
tail -c 200000 $LOG > $H/last-session.log
cd /
# Held for the PC (session.py check or install, D187): the player stays up with ADB and the card, and the PC
# restarts it when it is done.
if [ -f /tmp/oasis-hold ]; then
	echo "OASIS_BOOT ended rc=$rc: held for the PC" >> $LOG
	sync
	exit 0
fi
echo "OASIS_BOOT ended rc=$rc: the player restarts" >> $LOG
grep -q " $CARD " /proc/mounts && umount $CARD 2>/dev/null
sync
reboot
