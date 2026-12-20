#!/bin/sh
# Two native games against each other over a TCP null-modem line, without windows.
# Usage: tools/nullmodem-test.sh [build dir] ["test settings"]
# The settings are VC_NULLMODEM_AUTO's words (tiberiandawn/nullgame.cpp), for example
# "frames=3000 seed=7 ghosts=1 scen=2". Exit status 0 when both games reach the end in sync.
set -u
root=$(cd "$(dirname "$0")/.." && pwd)
build=${1:-$root/build-net}
settings=${2:-frames=3000 seed=1}
port=${NULLMODEM_PORT:-$((20000 + $$ % 10000))}
work=$(mktemp -d "${TMPDIR:-/tmp}/nullmodem.XXXXXX")
data=${CNC_DATA:-$root/data-dos}

for side in a b; do
    mkdir -p "$work/$side"
    cat > "$work/$side/CONQUER.INI" <<INI
[Paths]
DataPath=$data
[Video]
Windowed=yes
DOSMode=yes
[Intro]
PlayIntro=no
[MultiPlayer]
Handle=Side$side
INI
    # The game reads CONQUER.INI next to its program.
    cp "$build/vanillatd" "$work/$side/" || exit 1
done

run() {
    (cd "$work/$1" && SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
        VC_NULLMODEM_TCP="$2" VC_NULLMODEM_AUTO="$settings" \
        ./vanillatd > out.txt 2>&1)
}

run a "listen:$port" &
pa=$!
sleep 1
run b "connect:127.0.0.1:$port" &
pb=$!

# A game that waits for something (a message box) never ends by itself.
limit=${NULLMODEM_TIMEOUT:-600}
( sleep "$limit"; kill $pa $pb ) >/dev/null 2>&1 &
watchdog=$!
wait $pa; ra=$?
wait $pb; rb=$?
kill $watchdog 2>/dev/null
wait $watchdog 2>/dev/null

for side in a b; do
    echo "== $side: $(grep AUTOTEST "$work/$side/out.txt" || echo 'no result')"
done
echo "logs: $work"
[ $ra -eq 0 ] && [ $rb -eq 0 ]
