#!/bin/sh
#
# Oasis or HiBy OS, on the AP80 Pro Max (oasis-core's D186): HiBy OS 1.2 as Hidizs ships it, with this in place of
# its hiby_player.sh, which /etc/init.d/S92_03_start_music_player starts at every boot.
#
# Oasis when it is installed in the player's own storage (/usr/data/oasis: its program, its fonts and
# ap80-boot.sh, which session.py install puts there), unless a file there says HiBy OS:
#
#   boot-skip   this one time (Oasis's Power menu, Restart in HiBy OS)
#   boot-off    until told otherwise (session.py boot off)
#   boot-tries  starts since Oasis last stayed up a minute: at six, HiBy OS, so a bad build cannot become a
#               boot loop
#
# Play held at power-on is HiBy OS too (oasis_boot_key): it reads 0 mV on the analog key line, which neither
# the chip nor the boot loader acts on. Never the button marked Next, whose 1650 mV starts the recovery, nor the
# one marked Previous, the chip's USB-boot pin (PC28). With no Oasis installed, or an erased storage, this is
# HiBy's own script, line for line, below.
H=/usr/data/oasis
if [ -x $H/oasis-ui ] && [ -f $H/ap80-boot.sh ] && [ -f $H/fonts/default.otf ] && [ -f $H/fonts/bold.otf ]; then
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
		if [ "$tries" -lt 6 ] && echo $((tries + 1)) > $H/boot-tries; then
			sync
			exec /bin/sh $H/ap80-boot.sh
		fi
	fi
fi

killall    hiby_player    &>/dev/null
killall -9 hiby_player    &>/dev/null

if [ -f "/usr/bin/batd" ]; then
killall    batd    &>/dev/null
killall -9 batd    &>/dev/null
/usr/bin/batd -v -s -t5 -o /mnt/sd_0/batlog.txt &
fi

#/usr/bin/hiby_player &>/dev/null
/usr/bin/hiby_player
sleep 1
reboot
