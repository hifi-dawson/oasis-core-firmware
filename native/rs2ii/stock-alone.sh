#!/bin/sh
# Oasis on its own on a player that runs its maker's HiBy OS (the AP80 Pro Max, D178), started by session.py once
# HiBy is stopped. HiBy mounts the card at /usr/data/mnt/sd_0 and Oasis reads it at /mnt/sd_0: the mount is moved
# there, not bound, so one mount holds the card and lending it to a computer can never leave a second one behind.
# Oasis runs from the card (.oasis/session, its program and fonts), its settings in /usr/data/oasis as anywhere it
# runs alone (D72): while it runs from the card, the card cannot be lent and is refused as busy. So where session.py has
# put them in the player's own storage instead ("$H/session", the F28, D273), it runs from there and the card can go.
#
# Whatever ends Oasis, the mount goes back and the player restarts into HiBy, as HiBy's own script restarts it
# whenever HiBy's player exits (D185). HiBy cannot be started again in place after Oasis: its drawing driver
# (sa_hgl_dma, loaded with sahd_hgl_mem_size=6291456) takes one unbroken 6 MB block of memory each time it is opened,
# which a fresh boot has and memory after Oasis does not (this kernel cannot compact it), and a HiBy without it runs
# with no picture. The restart also brings HiBy's radios up as its boot always does, so they need no putting back.
#
# Nothing of HiBy's devices that the shell starting this had open: HiBy opens its screen, its drawing device and its
# buttons without close-on-exec, and whatever it starts holds them, ADB's server among them in Dock mode, and
# everything started over ADB after it. Oasis and the daemons it starts need none of them.
for n in $(ls /proc/$$/fd); do
	case "$(readlink /proc/$$/fd/$n)" in
	/dev/fb0 | /dev/sa_hgl_dma | /dev/input/*) eval "exec $n>&-" ;;
	esac
done
H=${1:-/usr/data/oasis} # Oasis's own folder on the player: /data/oasis on the F28 (D276)
STOCK=/usr/data/mnt/sd_0
CARD=/mnt/sd_0
LOG=/tmp/oasis.log
if grep -q " $STOCK " /proc/mounts && ! grep -q " $CARD " /proc/mounts; then
	mount -o move "$STOCK" "$CARD" && echo "OASIS_STOCK card moved to $CARD" >> "$LOG"
fi
mkdir -p "$H"
rc=78
FROM=$CARD/.oasis/session
[ -x "$H/session/oasis-ui" ] && FROM=$H/session
if cd "$FROM"; then
	# Oasis's own limits, in a subshell of their own: HiBy started after it with LD_BIND_NOW=1 crashed at its first
	# call through its PLT (a null resolver, SIGSEGV), and its script rebooted the player, November 10, 2026 (D179).
	(
		ulimit -s 1024
		export MALLOC_ARENA_MAX=1 LD_BIND_NOW=1
		exec ./oasis-ui --standalone
	) >> "$LOG" 2>&1
	rc=$?
fi
cd /
if grep -q " $CARD " /proc/mounts && ! grep -q " $STOCK " /proc/mounts; then
	mount -o move "$CARD" "$STOCK" && echo "OASIS_STOCK card moved back to $STOCK" >> "$LOG"
fi
echo "OASIS_STOCK ended rc=$rc: HiBy again, by a restart" >> "$LOG"
tail -c 200000 "$LOG" > "$H/last-session.log"
sync
sleep 1 # for Oasis's guardian to let go of the screen and inputs first
reboot
exit $rc
