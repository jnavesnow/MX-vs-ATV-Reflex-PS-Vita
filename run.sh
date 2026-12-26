#!/bin/sh
# ./run.sh "<event or ->" "<script>" [seconds] [times slower]: the menus and races in an emulator of its own, driven by a script (see script_step in app/main.c).
# event: Activity/LEVEL[/track] goes straight there. Prints menu.txt and view.txt; pictures the script takes are saved as build/shots/N.png
cd "$(dirname "$0")"; D="$HOME/Library/Application Support/Vita3K/Vita3K/fs/ux0/data/reflex"; T=${3:-60}
rm -f "$D"/event "$D"/script "$D"/auto "$D"/choice.bin "$D"/at_menu "$D"/menu.txt "$D"/view.txt "$D"/shot*.raw; mkdir -p build/shots; rm -f build/shots/*
[ "$1" = "-" ] || echo "$1" > "$D/event"; printf %s "$2" > "$D/script"; [ -z "$4" ] || echo "$4" > "$D/slow"
/Applications/Vita3K.app/Contents/MacOS/Vita3K -w "${VPK:-$PWD/build/reflex.vpk}" > build/v3k.log 2>&1 &
: > build/view.old; P=$!; i=0; n=0; q=0; while [ $i -lt $T ] && kill -0 $P 2>/dev/null && ! grep -qs '^end' "$D/view.txt" "$D/menu.txt" && ! grep -q 'fault\]: Invalid' build/v3k.log; do sleep 1; i=$((i+1))
  z=$(cat "$D/view.txt" 2>/dev/null | wc -c); [ $z -lt ${y:-0} ] && cat build/view.now >> build/view.old; y=$z; cp "$D/view.txt" build/view.now 2>/dev/null # what the races before the last one said
  k=$(cat "$D/menu.txt" "$D/view.txt" 2>/dev/null | grep -c "^shot"); [ $k -lt $n ] && n=$k; if [ $k -gt $n ]; then n=$k; q=$((q+1)); W=$(build/windows | awk -v p=$P '$1==p && $4==960 {print $2}' | sort -n | tail -1); screencapture -x -o -l$W build/shots/$q.png; fi
done
kill -0 $P 2>/dev/null || echo "emulator ended by itself after $i s"
sleep 1; kill -9 $P 2>/dev/null; wait $P 2>/dev/null; rm -f "$D"/event "$D"/script "$D"/slow; echo "--- menu.txt"; cat "$D/menu.txt"; echo "--- view.txt"; cat "$D/view.txt" 2>/dev/null
ls build/shots
