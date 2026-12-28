#!/bin/sh
# service-notice.sh — (3.6.28) what the session is told when odysseyvk-serve.service gives up.
# The unit has a start limit (20 starts in 5 minutes): past it systemd leaves the service stopped, and without this nobody
# is told. MEASURED on 21 Dec 2026: the program could not be loaded after a library update, and the first sign was a monitor
# that never went 3D. odysseyvk-serve-notice.service runs this through that unit's OnFailure=.
# systemd runs OnFailure= after every failed start, not only the last (MEASURED, systemd 262: four runs with the result
# exit-code, then one with start-limit-hit; older ones run it only at the end), so this speaks only when the unit's result
# is start-limit-hit.
# The program says it itself, in the interface's language, when it can run (`spatialhub service notice`). When it cannot
# even be loaded this says it from outside, in English, with the loader's own words.
#   service-notice.sh PROGRAM [UNIT]
program=${1:?usage: service-notice.sh PROGRAM [UNIT]}
unit=${2:-odysseyvk-serve.service}
[ "$(systemctl --user show -p Result --value "$unit" 2>/dev/null)" = start-limit-hit ] || exit 0
if "$program" service notice 2>/dev/null; then exit 0; fi
# what the loader, or the program, says on its way out: the first line is the missing library or symbol
why=$("$program" --version 2>&1 >/dev/null | head -n 1 | cut -c1-240)
title="SpatialHub could not start"
body="Its service stopped after too many failed starts in a row."
if [ -n "$why" ]; then body="$body $why."; fi
body="$body More: journalctl --user -u ${unit%.service} -n 20. Once fixed: spatialhub service start"
if command -v notify-send > /dev/null 2>&1 && notify-send -a SpatialHub -i spatialhub -u critical "$title" "$body"; then exit 0; fi
if command -v busctl > /dev/null 2>&1 &&
   busctl --user call org.freedesktop.Notifications /org/freedesktop/Notifications org.freedesktop.Notifications Notify \
     'susssasa{sv}i' SpatialHub 0 spatialhub "$title" "$body" 0 0 0 > /dev/null 2>&1; then exit 0; fi
echo "$title. $body" >&2   # no way to show it: at least the journal of this unit has it
exit 0
