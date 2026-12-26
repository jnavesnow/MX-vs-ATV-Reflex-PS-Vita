#!/bin/sh
# tools/lotsweep.sh [list, build/events.txt]: every event of the list loaded behind the practice lot in the emulator -> build/lotsweep.txt: how it ended, the least free heap, reads that had to come from malloc
cd "$(dirname "$0")/.."; mkdir -p build/lotsweep; : > build/lotsweep.txt
while read l a t x; do n=$a-$l-${t:-0}; ./run.sh "$a/$l/${t:-0}" "..............S......Q" 40 > build/lotsweep/$n.txt 2>&1 < /dev/null; f=build/lotsweep/$n.txt
if grep -q '^end' $f && grep -q '^ready after' $f && grep -q '^lot: put away' $f; then r=fine; else r=BAD; cp build/v3k.log build/lotsweep/$n.log; fi
echo "$r $n: $(grep -o 'event ready.*' $f), $(grep -o 'a step .*' $f), $(grep -o 'free: main.*heap [0-9]* KB' $f), $(grep -o 'at the least [0-9]*' $f), $(grep -o 'art comes after' $f)" >> build/lotsweep.txt; done < "${1:-build/events.txt}"
grep -c '^fine' build/lotsweep.txt; grep -v '^fine' build/lotsweep.txt
