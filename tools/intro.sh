#!/bin/sh
# tools/intro.sh: before the gate drops, rx_trim_early 17 against the app's 49, every event: the same start, cameras, riders and ride? and what a step costs
cd "$(dirname "$0")/.."; B=build/mac; R=build/intro; rm -rf $R; mkdir -p $R
clang -O2 -std=gnu11 -w -fno-fast-math -ffp-contract=off -fwrapv -fno-strict-aliasing -D_GNU_SOURCE -DRX_VITA_HEAP_MB=448u -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game -I$B/gen/api -Iui -Iapp -I../shield-port/android "-DDATA_DIR=\"$PWD/build\"" -c tools/intro.c -o build/tools/intro.o && clang++ build/tools/intro.o build/bake/x_events.o $B/obj/*.o -lz -o build/tools/intro || exit 1
for e in 17 49; do awk -v e=$e '{print e, $2 "/" $1 ($3 ? "/" $3 : "")}' build/events.txt; done | xargs -P 10 -L 1 sh -c 'build/tools/intro 21 $1 $0 2>/dev/null | grep seen > build/intro/$0.$(echo $1 | tr / _)'
for f in $R/17.*; do g=$R/49.${f#$R/17.}; [ -s $f ] && [ "$(sed 's/mean.*//' $f)" = "$(sed 's/mean.*//' $g)" ] && echo same || echo "DIFFERENT $(cat $f) | $(cat $g)"; done | sort | uniq -c
for e in 17 49; do cat $R/$e.* | awk -v e=$e '{t += $NF} END {print "early trim " e ": " t / NR " ms a step"}'; done
