#!/bin/sh
# tools/sweep.sh [list, build/events.txt]: every event of the list in the emulator, straight into the race and a few seconds along its line -> build/sweep.txt, a picture each in build/sweep/
cd "$(dirname "$0")/.."; mkdir -p build/sweep; L=${1:-build/events.txt}; : > build/sweep.txt
while read l a t x; do n=$a-$l-${t:-0}; ./run.sh "$a/$l/${t:-0}" "..A........G......!..Q" 60 > build/sweep/$n.txt; cp build/shots/1.png build/sweep/$n.png 2>/dev/null
echo "$n: $(grep -c '^shot' build/sweep/$n.txt) $(grep -o 'ready after.*state .' build/sweep/$n.txt) | $(grep 'fps' build/sweep/$n.txt | tail -1 | cut -c1-90) $(grep 'fault\]: Inv\|out of memory' build/v3k.log | head -1 | cut -c1-120)" >> build/sweep.txt; done < "$L"
