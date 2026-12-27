#!/bin/sh
# tools/census.sh: what is solid but not drawn, every event -> build/census/<LEVEL>-<Activity>.txt
cd "$(dirname "$0")/.."; B=build/mac; T=build/tools; mkdir -p build/census
[ $T/census -nt tools/census.c ] || { clang -O2 -std=gnu11 -w -fno-strict-aliasing -D_GNU_SOURCE -DRX_VITA_HEAP_MB=448u -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game "-DDATA_DIR=\"$PWD/build/slimtest\"" -c tools/census.c -o $T/census.o && clang++ $T/census.o $T/mem.o $(ls $B/obj/*.o | grep -v rx_vita_mem) -lz -o $T/census; } || exit 1
ls build/packs/ev/${1:-}*.pack | grep -v SectionRace | xargs -n1 -P 5 sh -c 'n=$(basename $0 .pack); PACK=$0 TREES=build/census/$n.trees build/tools/census ${n%-*} ${n##*-} > build/census/$n.txt 2>/dev/null'
