#!/bin/sh
# tools/vehicles.sh: every AI rider's every vehicle (tools/vehicles/list.txt: id, type) started and ridden 5 s, the whole core on the original files against the Vita's on the slim ones
# (tools/check.sh only rides the default bike). list.c + store.c print list.txt; choice.bin is one choice left by the menus. After tools/check.sh, which builds mem.o.
cd "$(dirname "$0")/.."; B=build/mac; T=build/tools; V=build/veh; mkdir -p $V/psp2 build/slimtest; ln -sfn ../packs/game build/slimtest/game; cp tools/vehicles/gxm.h $V/psp2/
F="-O2 -w -std=gnu11 -ffp-contract=off -DRX_VITA_HEAP_MB=448u -I$V -Iui -Iapp -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game -I$B/gen/api"
clang $F "-DDATA_DIR=\"$PWD/build\"" -c tools/vehicles/ride.c -o $V/full.o && clang $F "-DDATA_DIR=\"$PWD/build/slimtest\"" -c tools/vehicles/ride.c -o $V/slim.o &&
clang++ $V/full.o $B/obj/*.o -lz -o $V/full && clang++ $V/slim.o $T/mem.o $(ls $B/obj/*.o | grep -v rx_vita_mem) -lz -o $V/slim || exit 1
cut -d' ' -f1,2 tools/vehicles/list.txt | xargs -P 12 -L 1 sh -c 'a=$(build/veh/full tools/vehicles/choice.bin $1 1 0 0 $0 2>/dev/null | tail -1); b=$(build/veh/slim tools/vehicles/choice.bin $1 1 0 21 $0 2>/dev/null | tail -1)
case "$a" in "veh $0 "*"state 2"*) [ "$a" = "$b" ] && echo same || echo "DIFFERENT $a | $b";; *) echo "NOT STARTED $0: $a";; esac' | sort | uniq -c
