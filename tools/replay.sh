#!/bin/sh
# Replays recorded null-modem games (tools/src/dos-nullmodem.ts --log) in the Mac build,
# without a window, and checks every tick's CRC against what the machines sent.
# Usage: tools/replay.sh <cable log>...   (extra test words in VC_SYNCTEST, see synctest.cpp)
# The game sometimes crashes in this mode (its timer thread), so each run is tried a few times.
root="$(cd "$(dirname "$0")/.." && pwd)"
run="$root/build/run-dos"
rm -f "$run/vanillatd" && cp "$root/build/vanillatd" "$run/" || exit 1
status=0
for log in "$@"; do
    case "$log" in /*) ;; *) log="$PWD/$log" ;; esac
    out=""
    for try in 1 2 3 4 5 6; do
        out=$(cd "$run" && SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy VC_SYNCTEST_REPLAY="$log" ./vanillatd 2>/dev/null)
        case "$out" in *"replay:"* | *"no game start"* | *"cannot read"*) break ;; esac
    done
    echo "== $(basename "$log")"
    echo "$out" | grep "synctest: replay\|synctest: order\|out of sync\|sent \|no game\|cannot"
    case "$out" in *"all "*" ticks matched"*) ;; *) status=1 ;; esac
done
exit $status
