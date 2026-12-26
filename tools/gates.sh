#!/bin/sh
# tools/gates.sh [Activity/LEVEL/track ...]: where the four players of an online race stand (one event of each kind when none is named). After mac.sh
cd "$(dirname "$0")/.."; B=build/mac; mkdir -p build/gates; F="-O1 -w -std=gnu11 -DRX_VITA_HEAP_MB=448u -Ibuild/veh -Iui -Iapp -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game -I$B/gen/api"
clang $F "-DDATA_DIR=\"$PWD/build/slimtest\"" -c tools/gates.c -o build/gates/g.o && clang++ build/gates/g.o $B/obj/*.o -lz -o build/gates/gates || exit 1
[ $# = 0 ] && set -- $(ls build/packs/ev | sed 's/.pack//' | awk -F- '!s[$2]++ {print $2"/"$1"/0"}')
for e in "$@"; do for z in -1 0 1 2 3; do echo $e $z; done; done | xargs -P 8 -L 1 perl -e 'alarm 80; exec @ARGV' build/gates/gates 2>/dev/null | sort
