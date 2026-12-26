#!/bin/sh
# tools/record.sh <class> "<skills>" [riders, 3]: that class's races of build/events.txt -> build/packs/ai/, 4 at a time; a line each in build/ai.txt. What exists already is kept
cd "$(dirname "$0")/.."; B=build/mac; O=build/bake; T=build/tools; A=../shield-port/android; [ -d $A ] || A=shield-port/android; mkdir -p build/packs/ai
clang -O2 -std=gnu11 -w -I$A -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game -I$B/gen/api -DRX_VITA_HEAP_MB=448u "-DDATA_DIR=\"$PWD/build\"" -c tools/record.c -o $T/record$$.o && clang++ $T/record$$.o $O/x_events.o $B/obj/*.o -lz -o $T/record.new && rm $T/record$$.o && mv $T/record.new $T/record || exit 1
[ -n "$1" ] || exit 0
for k in $2; do while read l a t x; do case $a in National|Supercross|Terracross|WaypointRace) c=$1;; Powercross) c=-1;; *) continue;; esac
f=build/packs/ai/$a-$l-${t:-0}-c$c-$k.ai; [ -f $f ] || echo "$a/$l/${t:-0} $k ${3:-3} $f $c"; done < build/events.txt; done | xargs -P 4 -L 1 sh -c 'build/tools/record $0 $1 $2 $3.new $4 2>/dev/null | grep -a "skill\|FAIL\|no such" >> build/ai.txt; [ -f $3.new ] && mv $3.new $3'
