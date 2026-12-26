#!/bin/sh
# tools/slow.sh "<Activity/LEVEL>..." ["<rivals>...", "0 3"]: about half a minute of racing along the line, slowed 3x as a stand-in for a real Vita (leave the Mac alone meanwhile)
cd "$(dirname "$0")/.."; D="$HOME/Library/Application Support/Vita3K/Vita3K/fs/ux0/data/reflex"
for e in $1; do for r in ${2:-0 3}; do rm -f "$D/ai_skill"; [ $r = 0 ] || echo "80 3 3" > "$D/ai_skill"; [ -f "$D/settings.txt" ] && mv "$D/settings.txt" "$D/settings.keep"; echo "riders=$r" > "$D/settings.txt"
./run.sh "$e" "...A..............G....................................................................Q" 100 3 > build/slow.txt; rm -f "$D/ai_skill" "$D/settings.txt"; [ -f "$D/settings.keep" ] && mv "$D/settings.keep" "$D/settings.txt"
echo "$e, $r rivals"; grep 'fps' build/slow.txt | tail -n +2 | sed 's/ground.*riders/riders/; s/draws.*//' | cut -c1-150; done; done
