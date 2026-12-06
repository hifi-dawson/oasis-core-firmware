#!/bin/sh
# HiFi Oasis launcher for the Shanling M1 Plus. S90play starts this in place
# of `/release/bin/demo &`. This is the L3 launcher of the hifi-oasis fork
# (sonix-packer/assets/M1PLUS) with Oasis Core in the image as well (D331):
# /usr/oasis holds it, and it is started where the card has no Oasis of its
# own, or there is no card. An image without /usr/oasis is L3 as it was. The
# rest is driven by files on the card under /mnt/mmc/oasis/; a card without
# that folder is not written to.
#
#   oasis/recovery       marker: unpack /mnt/mmc/update.bin (stock or ours) to
#                        /mnt/mmc/recovery-update, check it, write the OTA flag
#                        and reboot, so the recovery slot applies it. The
#                        recovery takes the folder, not the package, and checks
#                        neither, so both are done here. The marker is removed
#                        first; a package that is not right leaves
#                        recovery-failed, and the boot goes on.
#   oasis/snapshot/      one boot-NNN.txt per boot: kernel, memory, flash
#                        partitions, sound cards, input devices, framebuffer;
#                        the newest twenty kept
#   oasis/backup/        every /dev/mtdN, read once, the first time
#   oasis/run.sh         run once at this boot, output to oasis/run-NNN.log;
#                        renamed to run.done afterwards
#   oasis/oasis-core/    Oasis Core, started at every boot (L3): its own
#                        run-oasis.sh, run from /tmp, starts oasis-ui; when it
#                        ends the boot goes on as below. It comes before the
#                        image's. boot-off in the folder: neither is started
#   oasis/sonix/enable   start oasis/sonix/sonix_player instead of demo, on
#                        every boot while the file is there; remove it (over
#                        USB from the player, or in a card reader) for stock
#   oasis/launch.log     what this script did, every boot
#
# Play/Pause held while the player powers on: stock this once, neither Oasis
# nor Sonix, whatever the card holds. Previous held then is the boot loader's
# own: it starts the recovery, which applies /mnt/mmc/recovery-update if the
# card has it, checking nothing (docs/M1PLUS-IMAGE.md).
#
# Nothing of this script's holds a file on the card while a player runs: what a
# script prints goes to /tmp and is copied to the card after, and every player
# starts from /. A card held open cannot be unmounted, so the player could not
# lend it to a computer (Oasis Core's D209).
#
# Busybox sh: no bashisms, every step guarded, and demo always starts at the
# end unless Sonix took its place.

CARD=/mnt/mmc
O=$CARD/oasis
DEMO=/release/bin/demo
IMAGE=/usr/oasis
LOG=/tmp/oasis_launch.log
RUN=/tmp/run-oasis.sh
MOUNTS=/proc/mounts
MTD=/proc/mtd
BLOCKS=/sys/class/block

say() {
	echo "$(date '+%H:%M:%S') $*" >> "$LOG"
}

card_mounted() {
	grep -q " $CARD " $MOUNTS
}

# A card in the slot is a block device, seen a second or two into the boot,
# well before this runs; the Wi-Fi chip on the other slot is not one.
card_seen() {
	ls -d "$BLOCKS"/mmcblk* > /dev/null 2>&1
}

# mdev mounts the card asynchronously, and a large exFAT card can take a
# while: wait up to twenty seconds, and say how long it took, because a card
# that arrives after this check means a boot without it. With none seen for
# three seconds there is none to wait for.
wait_card() {
	i=0
	while [ $i -lt 100 ]; do
		if card_mounted; then
			say "card mounted after $((i * 2)) tenths of a second"
			return 0
		fi
		if [ $i -ge 15 ] && ! card_seen; then
			return 1
		fi
		sleep 0.2
		i=$((i + 1))
	done
	return 1
}

# The partition named "ota" in /proc/mtd, as /dev/mtdN, or nothing.
ota_dev() {
	n=$(awk -F: '/"ota"/ { sub("mtd", "", $1); print $1; exit }' $MTD)
	[ -n "$n" ] && echo "/dev/mtd$n"
}

# The package unpacked where the recovery looks for it, and what the recovery
# does not check checked: this player's, both files there, both sums right.
# Stock's own System update does this before it writes the flag.
unpack_package() {
	U=$CARD/recovery-update
	I=$CARD/firmware_v20.info
	rm -rf "$U" "$I"
	(cd "$CARD" && tar -xf update.bin firmware_v20.info) >> "$LOG" 2>&1 || return 1
	[ "$(sed -n 1p "$I")" = "Shanling M1 Plus" ] || { say "recovery: not this player's package"; return 1; }
	(cd "$CARD" && tar -xf update.bin recovery-update/xImage recovery-update/rootfs.squashfs) >> "$LOG" 2>&1 || return 1
	sync
	for f in xImage rootfs.squashfs; do
		want=$(sed -n "s#^\([0-9a-f]\{32\}\)  recovery-update/$f\$#\1#p" "$I")
		have=$(md5sum < "$U/$f" 2>> "$LOG" | cut -c1-32)
		if [ -z "$want" ] || [ "$want" != "$have" ]; then
			say "recovery: $f is not what the package says"
			return 1
		fi
	done
	return 0
}

do_recovery() {
	dev=$(ota_dev)
	if [ -z "$dev" ]; then
		say "recovery asked for, but no partition named ota in /proc/mtd; not touching the flash"
		return 1
	fi
	rm -f "$O/recovery" "$O/recovery-failed"
	sync
	if ! unpack_package; then
		say "recovery: the package is not right; not touching the flash"
		rm -rf "$CARD/recovery-update" "$CARD/firmware_v20.info"
		: > "$O/recovery-failed"
		sync
		return 1
	fi
	say "recovery: writing ota:kernel2 to $dev and rebooting"
	flash_erase "$dev" 0 1 >> "$LOG" 2>&1
	printf "%-256s" "ota:kernel2" | nandwrite -s 0 -p "$dev" - >> "$LOG" 2>&1
	sync
	reboot
	exit 0
}

# A number for this boot's files: one more than the highest already there.
# The leading zeros come off before the arithmetic: "008" is an invalid
# octal number to the shell, and the eighth boot's files came out as
# boot-.txt and run-.log for it.
next_number() {
	last=$(ls "$O/snapshot" 2>/dev/null | sed -n 's/^boot-0*\([0-9]*\)\.txt$/\1/p' | sort -n | tail -1)
	[ -z "$last" ] && last=0
	printf '%03d' $((last + 1))
}

section() {
	echo ""
	echo "== $* =="
}

snapshot() {
	f="$O/snapshot/boot-$N.txt"
	mkdir -p "$O/snapshot"
	{
		echo "oasis launcher snapshot $N, $(date)"
		section uname; uname -a
		section cmdline; cat /proc/cmdline
		section cpuinfo; cat /proc/cpuinfo
		section meminfo; cat /proc/meminfo
		section mtd; cat /proc/mtd
		section mtdinfo; mtdinfo -a 2>&1
		section mounts; cat /proc/mounts
		section partitions; cat /proc/partitions
		section df; df 2>&1
		section modules; cat /proc/modules
		section sound cards; cat /proc/asound/cards 2>&1
		for c in /proc/asound/card[0-9]*; do
			[ -d "$c" ] || continue
			section "$c"; ls "$c"; cat "$c"/id 2>/dev/null
			cat "$c"/pcm*/info 2>/dev/null
		done
		for c in 0 1 2 3; do
			[ -e "/proc/asound/card$c" ] || continue
			section "amixer -c $c contents"; amixer -c $c contents 2>&1
		done
		section "input devices"; cat /proc/bus/input/devices
		section "fb0 sysfs"
		for a in name modes virtual_size bits_per_pixel stride rotate; do
			printf '%s: ' $a; cat /sys/class/graphics/fb0/$a 2>&1
		done
		section fbset; fbset -fb /dev/fb0 -i 2>&1
		section "dev"; ls -la /dev
		section "dev/input"; ls -la /dev/input
		section "sys/class"; ls /sys/class
		section "switch"; for s in /sys/class/switch/*; do [ -e "$s" ] && { echo "$s: $(cat $s/name 2>/dev/null) = $(cat $s/state 2>/dev/null)"; }; done
		section "power_supply"; for p in /sys/class/power_supply/*; do [ -d "$p" ] && { echo "-- $p"; grep -r . "$p"/ 2>/dev/null | grep -v uevent | head -40; }; done
		section "backlight"; grep -r . /sys/class/backlight/*/ 2>/dev/null | head -20
		section "misc devices"; cat /proc/misc
		section "tty drivers"; cat /proc/tty/drivers
		section "net"; ifconfig -a 2>&1
		section "udc"; ls /sys/class/udc 2>&1; cat /sys/class/udc/*/state 2>/dev/null
		section "processes"; ps 2>&1
		section "config.ini"; cat /mnt/data/config.ini 2>&1
		section dmesg; dmesg 2>&1
	} > "$f" 2>&1
	say "snapshot written to $f"
}

# Every mtd partition to the card, once. dd with noerror so a bad NAND block
# is skipped (and padded) rather than ending the copy; /proc/mtd goes beside
# the images so the sizes and names can be checked.
backup() {
	[ -d "$O/backup" ] && return 0
	mkdir -p "$O/backup.part" || return 1
	cp /proc/mtd "$O/backup.part/proc-mtd.txt"
	say "backup: starting"
	grep '^mtd' /proc/mtd | while IFS=' :"' read -r dev size erase name rest; do
		dev=${dev%:}
		name=$(echo "$name" | tr -c 'A-Za-z0-9_\n' '_')
		out="$O/backup.part/$dev-$name.bin"
		say "backup: $dev ($name, 0x$size bytes) to $(basename "$out")"
		dd if="/dev/$dev" of="$out" bs=65536 conv=noerror,sync >> "$LOG" 2>&1
	done
	sync
	mv "$O/backup.part" "$O/backup"
	sync
	say "backup: done"
}

run_script() {
	[ -f "$O/run.sh" ] || return 0
	out="run-$N.log"
	say "run.sh: running, output to $out"
	cp "$O/run.sh" /tmp/oasis-run.sh || { say "run.sh: could not be copied to /tmp"; return 1; }
	(cd / && sh /tmp/oasis-run.sh > "/tmp/$out" 2>&1 < /dev/null)
	echo "exit status $?" >> "/tmp/$out"
	cp "/tmp/$out" "$O/$out" 2>/dev/null
	mv "$O/run.sh" "$O/run.done" 2>/dev/null
	sync
	say "run.sh: done"
}

# The newest twenty snapshots, the rest removed: one is written every boot.
prune_snapshots() {
	list=$(ls "$O/snapshot" 2>/dev/null | sed -n 's/^boot-0*\([0-9][0-9]*\)\.txt$/\1/p' | sort -n)
	count=$(echo "$list" | grep -c .)
	[ "$count" -gt 20 ] || return 0
	echo "$list" | head -n $((count - 20)) | while read -r n; do
		rm -f "$O/snapshot/boot-$(printf '%03d' "$n").txt"
	done
}

# Oasis Core (L3): its run-oasis.sh, copied to /tmp and run from /, does the
# rest (userdata over /usr/data, oasis-ui and its fonts into /tmp, ADB where
# oasis-core/ has an adbd, its log copied to oasis/oasis-run.log). It returns
# when Oasis ends: Play held for five seconds, or Oasis gone; a power off or a
# restart from Oasis never returns here.
start_oasis() {
	if [ -f "$O/oasis-core/boot-off" ] && card_mounted; then
		say "oasis-core/boot-off: Oasis Core not started"
		return 0
	fi
	C=$O/oasis-core
	# An update's renames cut off leave the one before, or the one set aside,
	# and the card's run puts that back (D315).
	if card_mounted && [ -f "$C/run-oasis.sh" ] && { [ -f "$C/oasis-ui" ] || [ -f "$C/oasis-ui.previous" ] || [ -f "$C/oasis-ui.swap" ]; }; then
		cp "$C/run-oasis.sh" "$RUN" || { say "run-oasis.sh could not be copied to /tmp"; return 1; }
		say "starting Oasis Core from the card"
		(cd / && sh "$RUN" > /tmp/oasis-launch.out 2>&1 < /dev/null)
	elif [ -f "$IMAGE/run-oasis.sh" ] && [ -f "$IMAGE/oasis-ui" ]; then
		cp "$IMAGE/run-oasis.sh" "$RUN" || { say "run-oasis.sh could not be copied to /tmp"; return 1; }
		say "starting Oasis Core from the image"
		(cd / && OASIS_FROM_IMAGE=1 sh "$RUN" > /tmp/oasis-launch.out 2>&1 < /dev/null)
	else
		return 0
	fi
	say "Oasis Core ended with $?"
}

start_demo() {
	say "starting $DEMO"
	cd /
	exec $DEMO
}

# ---------------------------------------------------------------------------

say "oasis_launch.sh starting"

if wait_card; then
	if [ -d "$O" ]; then
		cp "$LOG" "$O/launch.log" 2>/dev/null
		LOG="$O/launch.log"
		[ -f "$O/recovery" ] && [ -f "$CARD/update.bin" ] && do_recovery
	else
		say "card mounted, no $O folder: nothing of its own to start"
	fi
else
	say "no card mounted at $CARD"
fi

# A way to stock without touching the card: Play/Pause held while the player
# powers on (PB02, the stock keyboard_gpio_add.sh's KEY_PLAYPAUSE, active
# low) skips Oasis Core and Sonix for this boot. Asked first, before anything
# slow, so the key need not be held long.
stock_asked() {
	v=$(cmd_gpio get_value PB02 2>/dev/null | tail -1)
	[ "$v" = "0" ]
}

if stock_asked; then
	say "Play/Pause held at boot: stock this once"
	start_demo
fi

if card_mounted && [ -d "$O" ]; then
	N=$(next_number)
	snapshot
	prune_snapshots
	backup
	run_script
fi
start_oasis

# Sonix from the card. The player keeps its settings in /usr/data, which on
# this rootfs is a read-only folder of the stock MCU files, so the writable
# userdata volume is bound over it first (demo is not running, and nothing
# else reads /usr/data). The card is already mounted by mdev: SONIX_NO_MOUNT
# keeps the player from managing it, SONIX_NO_SYSSERVER from looking for
# HiBy's mount daemon. A build pointed at the card's resources
# (RESOURCE_DIR=/mnt/mmc/oasis/sonix/usr/resource) is what goes here. A card
# Oasis Core lent to a computer and did not take back is not mounted here:
# then demo.
if [ -f "$O/sonix/enable" ] && [ -x "$O/sonix/sonix_player" ]; then
	say "starting Sonix from the card"
	# The bind hides the rootfs's /usr/data, which holds the FPGA bitstream
	# (shanlingmcu, misnamed) the player loads and the stock DLNA files: they
	# go into userdata first, once.
	[ -f /mnt/data/shanlingmcu ] || cp /usr/data/shanlingmcu /mnt/data/ 2>> "$LOG"
	[ -d /mnt/data/dmrdata ] || cp -r /usr/data/dmrdata /mnt/data/ 2>> "$LOG"
	if ! grep -q " /usr/data " /proc/mounts; then
		mount --bind /mnt/data /usr/data >> "$LOG" 2>&1 || say "bind of /mnt/data on /usr/data failed"
	fi
	cd "$O/sonix" || start_demo
	ulimit -s 1024
	# SONIX_LOG: the player's own log, which otherwise goes nowhere unless its
	# log_to_sd setting is on; stdout is only what escapes before the logging
	# module takes over.
	MALLOC_ARENA_MAX=1 SONIX_NO_MOUNT=1 SONIX_NO_SYSSERVER=1 SONIX_LOG="$O/sonix_player.log" \
		./sonix_player >> "$O/sonix.log" 2>&1
	say "sonix_player ended with $?; starting demo"
	umount /usr/data 2>/dev/null
fi

start_demo
