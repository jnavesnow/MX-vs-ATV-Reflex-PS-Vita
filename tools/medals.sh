#!/bin/sh
# tools/medals.sh <level> <activity>: builds and runs tools/medals.c (KEPT=1: with the profile the last run left)
cd "$(dirname "$0")/.."; B=build/mac; T=build/tools; F="-O2 -std=gnu11 -w -fno-fast-math -ffp-contract=off -fwrapv -fno-strict-aliasing -D_GNU_SOURCE -DRX_VITA_HEAP_MB=448u -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game"
[ $T/medals -nt tools/medals.c ] || { clang $F "-DDATA_DIR=\"$PWD/build/slimtest\"" -c tools/medals.c -o $T/medals.o && clang++ $T/medals.o $T/mem.o $(ls $B/obj/*.o | grep -v rx_vita_mem) -lz -o $T/medals; } || exit 1
$T/medals "$@" 2>/dev/null
