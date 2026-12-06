#!/bin/sh
# Oasis, started on the player itself (D58). SonixOS's "Open Oasis" (a button
# or the Fn slider set to it) runs this with its own process id; so does
# `session.py launch`, to try it. It starts a session of the copy
# `session.py install` put beside it, in the background: 0 as soon as it runs,
# 1 when it is not running within 3 s.
# The session's guardian pauses SonixOS and hands it back when the session
# ends: Exit, power held for three seconds, or the session's limit.
HERE=/mnt/sd_0/.oasis
APP=$HERE/session
LOG=$HERE/session.log
SONIX=${1:-$(pidof sonix_player)}

[ -x "$APP/oasis-ui" ] && [ -n "$SONIX" ] || exit 1
# One session at a time.
for p in $(pidof oasis-ui); do
    [ "$(readlink /proc/$p/exe)" = "$APP/oasis-ui" ] && exit 0
done
# As session.py asks: room for the session to run in.
free=$(sed -n 's/^MemAvailable: *\([0-9]*\).*/\1/p' /proc/meminfo)
[ "${free:-0}" -ge 16384 ] || exit 1

cd "$APP" || exit 1
: > "$LOG"
echo "OASIS_LAUNCH by=${2:-sonix} sonix=$SONIX" >> "$LOG"
# setsid: the session outlives whoever ran this. Only Oasis goes to the
# background, inside a subshell, as session.py starts it.
(LD_BIND_NOW=1 setsid nohup ./oasis-ui --session "$SONIX" >> "$LOG" 2>&1 < /dev/null &)
# Back only once Oasis runs, in a session of its own by then: a caller that
# exits at once (adb's shell) would otherwise take it down before setsid.
for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do
    for p in $(pidof oasis-ui); do
        [ "$(readlink /proc/$p/exe)" = "$APP/oasis-ui" ] && exit 0
    done
    sleep 0.2
done
exit 1
