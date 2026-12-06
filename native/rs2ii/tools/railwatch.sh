#!/bin/sh
# The RS2 II's PMIC rail switches through each sleep, for the standby drain (2026-11-25). Read only: the AXP2101's
# REG90h/91h (ALDO1-4, BLDO1-2, CPUSLDO, DLDO1; DLDO2) by i2cget, as Sonix's axpcharge reads the PMIC, and the
# kernel's own view of bldo1, bldo2 and dldo2. Writes only /tmp/railwatch.log, a line at each change, and a GAP line
# when /proc/uptime has jumped (a sleep): the line before a GAP is the state the player went to sleep in.
# Twenty looks a second while the screen is dark off the cable (the window between the HiFi board's power-off and the freeze is
# about 280 ms), one a second otherwise (lit, or on the cable, where it never sleeps). Stops itself past 1 MB.
OUT=/tmp/railwatch.log
R=/sys/class/regulator
echo "start $(date -u) $(cat /proc/uptime)" >> $OUT
last=""; lu=""
while :; do
  read up idle < /proc/uptime
  u=${up%.*}
  w=$(i2cget -f -y 0 0x34 0x90 w 2>/dev/null) || w=err
  read b1 < $R/regulator.12/state; read b2 < $R/regulator.13/state; read d2 < $R/regulator.15/state
  read bl < /sys/class/backlight/backlight_pwm0/brightness
  # The card's shared power switch, PC27 (gpio-91, HiBy's soc_msc.ko): hi or lo, from debugfs when it is mounted.
  pc27=$(grep -o "mmc_shared_pwr *) *out *[a-z]*" /sys/kernel/debug/gpio 2>/dev/null | awk '{print $NF}')
  s="reg9091=$w bldo1=$b1 bldo2=$b2 dldo2=$d2 bl=$bl pc27=${pc27:-?}"
  if [ -n "$lu" ] && [ $((u - lu)) -gt 5 ]; then
    read mv < /sys/class/power_supply/battery/voltage_now
    read cap < /sys/class/power_supply/battery/capacity
    echo "$up GAP $((u - lu)) s; now $s mv=$mv cap=$cap log=$(wc -l < /tmp/oasis.log)" >> $OUT
    last="$s"
    [ $(wc -c < $OUT) -gt 1000000 ] && { echo "$up stopped: 1 MB" >> $OUT; exit 0; }
  elif [ "$s" != "$last" ]; then
    echo "$up $s log=$(wc -l < /tmp/oasis.log)" >> $OUT
    last="$s"
    [ $(wc -c < $OUT) -gt 1000000 ] && { echo "$up stopped: 1 MB" >> $OUT; exit 0; }
  fi
  lu=$u
  read vb < /sys/class/power_supply/usb/online
  if [ "$bl" = 0 ] && [ "$vb" = 0 ]; then usleep 50000; else sleep 1; fi
done
