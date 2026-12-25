#!/bin/sh
# Oasis Core on the Shanling M1 Plus from the card: at every power-on under the L3 launcher image, which copies this
# to /tmp and runs it from / (D216), or once under L2, started by oasis/run.sh from /tmp (D202).
#
# Oasis and its fonts are copied into /tmp (about 18.5 MB of the 93 MB free at boot; userdata has 17 MB) and run
# from there, so that nothing of Oasis's holds the card and it can lend it to a computer as on the HiBys. Its
# settings go where they go on the HiBys, /usr/data/oasis, with userdata bound over /usr/data as the launcher does
# for Sonix; its library and the rest are the card's .oasis. Its log is /tmp/oasis.log, copied with this script's
# own output to oasis/oasis-run.log every five seconds while the card is mounted here.
#
# Ways out: Play held for five seconds ends Oasis (read at the pin, as the launcher's Play/Pause check reads it, so it
# works whatever Oasis does with its keys); Oasis's own power off; the power key held until the player is off. When
# Oasis ends, the launcher goes on as on any boot: Sonix where oasis/sonix/enable is, else the stock player. Under L3,
# Play held while the player powers on starts the stock player alone, Oasis not at all.
#
# Not while Check card repairs the card (D478): Oasis ended then leaves its checker writing to a card that the next
# player mounts under it. Play held is not counted until the repair has ended, and Oasis told to end is not stopped
# under one. The power key held is the way out of a repair that never ends.
#
# ADB for the length of the run (D206), where oasis-core/ has an adbd: the gadget Sonix's device/adb.c builds on the
# HiBys (Google's 18d1:d002, the PC's ADB driver already knows it), serial m1plus, FunctionFS at /dev/usb-ffs/adb.
# Whatever gadget had the port is unbound for it and bound again at the end, ADB taken down first in the order
# Sonix's adb.c learned (the port, then adbd, then the descriptors), so Sonix starts as on any boot. While it is up,
# a computer can push a new oasis-ui to /tmp/oasis-core and start it again: touch /tmp/oasis-again, then end the
# running one (kill -TERM). Play held for five seconds still ends the whole run.
#
# Software update (D107, D315) writes the card's oasis-ui, the one before kept beside it as oasis-ui.previous, marks
# the new one on trial (update-trial) and asks for the card's program to be started again (/tmp/oasis-updated), which
# this does without a restart. A program on trial has its starts counted on the card (boot-tries), at each power-on and
# each time it ends with an error; at the third the one before it is put back and started, as alone.sh does on the
# HiBys, and Oasis says so. Up a minute, Oasis takes its trial away. If power went in the middle of the renames that
# put a program in place, the one before it is put back first.
#
# From the image (D331), where the launcher says so (OASIS_FROM_IMAGE): the fonts, the words and adbd are the image's,
# /usr/oasis, which cannot be written, so the program's home is the player's own storage, as on the HiBys: the image's
# program copied there once and Software update's after it. An image flashed with another program takes their place.
# Nothing is written on a card with no oasis folder.
O=/mnt/mmc/oasis
SRC=$O/oasis-core
PARTS=$SRC
IMAGE=/usr/oasis
OWN=/mnt/data/oasis-program
H=/tmp/oasis-core
LOG=/tmp/oasis.log
OUT=$O/oasis-run.log
RUNNING=/tmp/oasis-running
AGAIN=/tmp/oasis-again
UPDATED=/tmp/oasis-updated
HELD=/tmp/oasis-play-held
REPAIR=/usr/data/oasis/card-repair
GADGETS=/sys/kernel/config/usb_gadget
ADBG=$GADGETS/adb_demo
FFS=/dev/usb-ffs/adb
BEFORE=/tmp/oasis-gadget-before

# A repair of the card under way: Check card's marker (session.c's CHECK_MARKER, "cid fs when pid start") with its
# checker running, which is the program run with --card-check, as session.c itself tells one (card_check_marker_live).
# With no checker yet, the marker is under a minute old: written, the card is unmounted and the checker started at
# once. A marker left by a repair cut short, or kept for another card, is not a repair under way.
repairing() {
	[ -f $REPAIR ] || return 1
	when= pid=
	read -r cid fs when pid start < $REPAIR 2> /dev/null
	case "$when$pid" in '' | *[!0-9]*) return 1 ;; esac
	if [ "$pid" -gt 0 ]; then
		tr '\000' '\n' < /proc/$pid/cmdline 2> /dev/null | grep -qx -e --card-check
	else
		age=$(($(date +%s) - when))
		[ $age -gt -60 ] && [ $age -lt 60 ]
	fi
}

adb_up() {
	[ -f $H/adbd ] || return 0
	chmod 755 $H/adbd
	[ -d $GADGETS ] || mount -t configfs none /sys/kernel/config || { echo "OASIS_ADB no configfs"; return 1; }
	rm -f $BEFORE
	for g in $GADGETS/*; do
		[ "$g" = "$ADBG" ] && continue
		u=$(cat $g/UDC 2> /dev/null)
		if [ -n "$u" ]; then
			echo "$g" > $BEFORE
			echo "" > $g/UDC
			echo "OASIS_ADB $(basename $g) unbound from $u for the run"
		fi
	done
	mkdir -p $ADBG && cd $ADBG || { echo "OASIS_ADB the gadget could not be made"; return 1; }
	echo 0x18d1 > idVendor
	echo 0xd002 > idProduct
	echo 0x200 > bcdUSB
	echo 0x100 > bcdDevice
	mkdir -p strings/0x409 configs/c.1/strings/0x409
	echo Shanling > strings/0x409/manufacturer
	echo "M1 Plus (Oasis Core)" > strings/0x409/product
	echo m1plus > strings/0x409/serialnumber
	echo 120 > configs/c.1/MaxPower
	echo adb > configs/c.1/strings/0x409/configuration
	[ -d functions/ffs.adb ] || mkdir functions/ffs.adb
	[ -e configs/c.1/ffs.adb ] || ln -s functions/ffs.adb configs/c.1
	cd /
	mkdir -p $FFS
	grep -q " $FFS " /proc/mounts || mount -t functionfs adb $FFS || { echo "OASIS_ADB no functionfs"; return 1; }
	# adbd writes the descriptors; only then can the gadget be bound to the port.
	$H/adbd > /tmp/adbd.log 2>&1 < /dev/null &
	i=0
	while [ ! -e $FFS/ep1 ] && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
	udc=$(ls /sys/class/udc/ | head -n1)
	echo "$udc" > $ADBG/UDC && echo "OASIS_ADB up on $udc, adbd $(pidof adbd), serial m1plus" ||
		echo "OASIS_ADB the gadget could not be bound to ${udc:-no port}"
}
adb_down() {
	[ -d $ADBG ] || return 0
	echo "" > $ADBG/UDC 2> /dev/null
	# The card's function, where Oasis ended with the card lent in ADB's place (D217).
	echo "" > $ADBG/functions/mass_storage.0/lun.0/file 2> /dev/null
	rm -f $ADBG/configs/c.1/mass_storage.0
	rmdir $ADBG/functions/mass_storage.0 2> /dev/null
	killall adbd 2> /dev/null
	i=0
	while pidof adbd > /dev/null && [ $i -lt 20 ]; do sleep 0.1; i=$((i + 1)); done
	pidof adbd > /dev/null && killall -9 adbd 2> /dev/null && sleep 0.5
	umount $FFS 2> /dev/null || umount -l $FFS 2> /dev/null
	rm -f $ADBG/configs/c.1/ffs.adb
	rmdir $ADBG/functions/ffs.adb $ADBG/configs/c.1/strings/0x409 $ADBG/configs/c.1 $ADBG/strings/0x409 $ADBG 2> /dev/null
	if [ -f $BEFORE ]; then
		g=$(cat $BEFORE)
		echo "$(ls /sys/class/udc/ | head -n1)" > $g/UDC && echo "OASIS_ADB down, $(basename $g) bound again" ||
			echo "OASIS_ADB down, $(basename $g) could not be bound again"
	else
		echo "OASIS_ADB down"
	fi
}

# The card's program, whole, and where one is on trial its start counted (D315). FELL_BACK=1 when the one before it
# was put back; TRIAL_START is the start this is of one on trial, 0 for none.
card_program() {
	FELL_BACK=0
	TRIAL_START=0
	# Power gone between two renames of update.c's: no oasis-ui, and the one before it, or the one set aside, is whole.
	if [ ! -f $SRC/oasis-ui ]; then
		if [ -f $SRC/oasis-ui.previous ]; then
			mv -f $SRC/oasis-ui.previous $SRC/oasis-ui
			rm -f $SRC/update-trial
		elif [ -f $SRC/oasis-ui.swap ]; then
			mv -f $SRC/oasis-ui.swap $SRC/oasis-ui
		fi
		rm -f $SRC/oasis-ui.new $SRC/installed.txt $SRC/previous.txt
		echo "OASIS_RUN the card had no oasis-ui: the one before it put back"
	fi
	if [ -f $SRC/oasis-ui.swap ]; then
		[ -f $SRC/oasis-ui.previous ] && rm -f $SRC/oasis-ui.swap || mv -f $SRC/oasis-ui.swap $SRC/oasis-ui.previous
		rm -f $SRC/previous.txt
	fi
	if [ ! -f $SRC/update-trial ]; then
		rm -f $TRIES
		sync
		return 0
	fi
	tries=$(cat $TRIES 2> /dev/null)
	case "$tries" in '' | *[!0-9]*) tries=0 ;; esac
	tries=$((tries + 1))
	if [ $tries -ge 3 ] && [ -f $SRC/oasis-ui.previous ]; then
		mv -f $SRC/oasis-ui.previous $SRC/oasis-ui
		mv -f $SRC/update-trial $SRC/update-failed
		rm -f $TRIES $SRC/installed.txt $SRC/previous.txt
		sync
		FELL_BACK=1
		echo "OASIS_RUN the update would not start: the one before it"
		return 0
	fi
	echo $tries > $TRIES
	sync
	TRIAL_START=$tries
	echo "OASIS_RUN an update on trial: its start $tries"
}
# The card's program into /tmp again, for a start in the same run.
program_again() {
	cp $SRC/oasis-ui $H/oasis-ui.copy && mv -f $H/oasis-ui.copy $H/oasis-ui && chmod 755 $H/oasis-ui && return 0
	echo "OASIS_RUN Oasis could not be copied to /tmp"
	rm -f $H/oasis-ui.copy
	return 1
}

# The image's program in the player's own storage, whole, unless an update to it is there (D331). One spoiled, or from
# another image, is made again from this one's; where that cannot be, the image's own is run, and cannot be updated.
image_program() {
	mkdir -p $OWN 2> /dev/null
	now=$(sha256sum < $IMAGE/oasis-ui | cut -d' ' -f1)
	if [ -d $OWN ] && [ "$(cat $OWN/image.txt 2> /dev/null)" = "$now" ]; then
		[ -f $OWN/oasis-ui.previous ] || [ -f $OWN/oasis-ui.swap ] && return 0
		[ "$(sha256sum < $OWN/oasis-ui 2> /dev/null | cut -d' ' -f1)" = "$now" ] && return 0
	fi
	if [ -d $OWN ]; then
		rm -f $OWN/image.txt $OWN/oasis-ui.* $OWN/update-* $OWN/installed.txt $OWN/previous.txt $OWN/boot-tries
		if cp $IMAGE/oasis-ui $OWN/oasis-ui.part && [ "$(sha256sum < $OWN/oasis-ui.part | cut -d' ' -f1)" = "$now" ] &&
			mv -f $OWN/oasis-ui.part $OWN/oasis-ui && sync && echo "$now" > $OWN/image.txt; then
			sync
			echo "OASIS_RUN the image's program, in the player's storage"
			return 0
		fi
		rm -f $OWN/oasis-ui.part
	fi
	echo "OASIS_RUN the player's storage cannot take the program: the image's own"
	SRC=$IMAGE
}

exec > /tmp/oasis-run.out 2>&1 < /dev/null # nothing of this script's own on the card either
if [ "${OASIS_FROM_IMAGE:-}" = 1 ]; then
	echo "OASIS_RUN $(date) the image's run"
	SRC=$OWN
	PARTS=$IMAGE
else
	echo "OASIS_RUN $(date) the card's run"
fi

keep() {
	grep -q " /mnt/mmc " /proc/mounts && [ -d $O ] || return 0
	{
		cat /tmp/oasis-run.out
		echo "---- $LOG, its last 400 KB"
		tail -c 400000 $LOG 2> /dev/null
	} > $OUT.part 2> /dev/null && mv -f $OUT.part $OUT
	sync
}

# Userdata over /usr/data, as the launcher does for Sonix: its FPGA bitstream and DLNA files first, once.
[ -f /mnt/data/shanlingmcu ] || cp /usr/data/shanlingmcu /mnt/data/
[ -d /mnt/data/dmrdata ] || cp -r /usr/data/dmrdata /mnt/data/
grep -q " /usr/data " /proc/mounts || mount --bind /mnt/data /usr/data || echo "OASIS_RUN the bind of /mnt/data failed"
mkdir -p /usr/data/oasis

[ "${OASIS_FROM_IMAGE:-}" = 1 ] && image_program
TRIES=$SRC/boot-tries
card_program
rm -rf $H
mkdir -p $H/fonts
if ! cp $SRC/oasis-ui $H/ || ! cp $PARTS/fonts/default.otf $PARTS/fonts/bold.otf $H/fonts/; then
	echo "OASIS_RUN Oasis could not be copied to /tmp"
	rm -rf $H
	keep
	exit 1
fi
chmod 755 $H/oasis-ui
[ -f $PARTS/adbd ] && { cp $PARTS/adbd $H/ || echo "OASIS_ADB adbd could not be copied to /tmp"; }
# Sonix's words for its own parts, Wi-Fi transfer's page among them: the image has none (D227).
[ -d $PARTS/language ] && { cp -r $PARTS/language $H/ || echo "OASIS_RUN the language files could not be copied to /tmp"; }
sha256sum $H/oasis-ui
free
df /tmp /mnt/data /mnt/mmc
grep -E " /mnt/mmc | /usr/data " /proc/mounts
keep
adb_up
keep

rm -f $AGAIN $UPDATED $HELD
touch $RUNNING
(
	while [ -f $RUNNING ]; do
		keep
		sleep 5
	done
) &
(
	# Counted only once the key has been seen up: a pin that read 0 at rest would otherwise end every run. Not counted
	# while the card is repaired (D478): the five seconds start again once the repair has ended.
	held=0
	armed=0
	waits=0
	while [ -f $RUNNING ]; do
		v=$(cmd_gpio get_value PB02 2> /dev/null | tail -1)
		[ "$v" = "1" ] && [ $armed = 0 ] && armed=1 && echo "OASIS_RUN the Play key reads up"
		if [ $armed = 1 ] && [ "$v" = "0" ]; then
			if repairing; then
				[ $waits = 0 ] && waits=1 && echo "OASIS_RUN $(date) Play held while the card is repaired: not counted until it ends"
				held=0
			else
				held=$((held + 1))
			fi
		else
			held=0
			waits=0
		fi
		if [ $held -ge 10 ]; then
			echo "OASIS_RUN $(date) Play held for five seconds: Oasis ended"
			touch $HELD
			p=$(pidof oasis-ui)
			[ -n "$p" ] && kill -TERM $p
			sleep 8
			# One that began a repair before it had gone is left to end it.
			while [ -f $RUNNING ] && repairing; do
				[ $waits = 0 ] && waits=1 && echo "OASIS_RUN $(date) Oasis is repairing the card: not stopped until it ends"
				sleep 1
			done
			p=$(pidof oasis-ui)
			[ -n "$p" ] && kill -KILL $p
			break
		fi
		sleep 0.5
	done
) &
(
	# What Oasis has open a minute in, and what is mounted: the card should be held by nothing of Oasis's.
	sleep 60
	p=$(pidof oasis-ui)
	echo "OASIS_RUN a minute in: oasis-ui ${p:-not running}"
	[ -n "$p" ] && ls -l /proc/$p/fd 2> /dev/null
	[ -n "$p" ] && grep -E "VmRSS|VmHWM" /proc/$p/status
	free
) &
(
	# ADB after the cable is pulled and put back (D218): as the computer takes the player again, this adbd resets
	# itself, and the kernel takes its gadget off the port, where nothing would put it back. Bound again here when
	# the cable is in, ADB's function is in its gadget (not while Oasis has the card lent in ADB's place, D217) and
	# adbd's endpoints are there. Seen on the unit: off the port within a second of the plug, bound again, it stays.
	while [ -f $RUNNING ]; do
		sleep 1
		[ -d $ADBG ] && [ -z "$(cat $ADBG/UDC 2> /dev/null)" ] && [ -e $ADBG/configs/c.1/ffs.adb ] && [ -e $FFS/ep1 ] &&
			[ "$(cat /sys/class/power_supply/usb/online 2> /dev/null)" = 1 ] || continue
		udc=$(ls /sys/class/udc/ | head -n1)
		echo "$udc" > $ADBG/UDC 2> /dev/null && echo "OASIS_ADB $(date) off the port with the cable in: bound again"
	done
) &

cd $H
while :; do
	(
		ulimit -s 1024
		export MALLOC_ARENA_MAX=1 LD_BIND_NOW=1 SONIX_NO_SYSSERVER=1 SONIX_NO_MOUNT=1
		export OASIS_RUNNING_SHA="$(sha256sum ./oasis-ui | cut -d' ' -f1)" # its build, for Software update (D207)
		# Where Software update writes its program and notes, tries a new one, and says to start it (D315).
		export OASIS_PROGRAM_HOME=$SRC OASIS_RUN_DIR=$H OASIS_RESTART_MARK=$UPDATED
		exec ./oasis-ui --standalone
	) >> $LOG 2>&1
	rc=$?
	# Never started again after Play held (D206).
	[ -f $HELD ] && break
	# Software update or Go back wrote the card's program: that one, started (D315).
	if [ -f $UPDATED ]; then
		rm -f $UPDATED $AGAIN
		card_program
		program_again || break
		echo "OASIS_RUN $(date) Oasis ended for an update, rc=$rc; the card's started: $(sha256sum $H/oasis-ui | cut -c1-16)"
		continue
	fi
	# As asked for over ADB (D206).
	if [ -f $AGAIN ]; then
		rm -f $AGAIN
		chmod 755 $H/oasis-ui
		echo "OASIS_RUN $(date) Oasis ended, rc=$rc; started again as asked: $(sha256sum $H/oasis-ui | cut -c1-16)"
		continue
	fi
	# One on trial that ended with an error: a failed start, counted, and at the third the one before it (D315).
	if [ $rc -ne 0 ] && [ -f $SRC/update-trial ]; then
		card_program
		if [ $FELL_BACK = 1 ] || [ $TRIAL_START -lt 3 ]; then
			program_again || break
			echo "OASIS_RUN $(date) Oasis on trial ended, rc=$rc; started again: $(sha256sum $H/oasis-ui | cut -c1-16)"
			continue
		fi
	fi
	break
done
rm -f $RUNNING
sleep 1.5 # the loops above see it and end, the one binding ADB's gadget among them, before ADB comes down
adb_down
echo "OASIS_RUN $(date) Oasis ended, rc=$rc; the launcher goes on"
cd /
sleep 1
keep
