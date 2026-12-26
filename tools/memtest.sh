#!/bin/sh
# tools/memtest.sh: builds build/tools/memtest ("lot", or a level and activity): how much memory the core takes
cd "$(dirname "$0")/.."; B=build/mac; T=build/tools; clang -O2 -std=gnu11 -w -D_GNU_SOURCE -DRX_VITA_HEAP_MB=448u -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game -I$B/gen/api "-DDATA_DIR=\"$PWD/build/slimtest\"" -c tools/memtest.c -o $T/memtest.o && clang++ $T/memtest.o $T/mem.o $(ls $B/obj/*.o | grep -v rx_vita_mem) -lz -o $T/memtest
