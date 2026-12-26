#!/bin/sh
# tools/finish.sh <savings> ...: tools/finish.c for each of them at once -> build/fin<savings>.txt
cd "$(dirname "$0")/.."; B=build/mac; clang -O2 -std=gnu11 -w -Iui -I../shield-port/android -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game -I$B/gen/api -DRX_VITA_HEAP_MB=448u "-DDATA_DIR=\"$PWD/build\"" -c tools/finish.c -o build/tools/finish.o && clang++ build/tools/finish.o build/bake/x_events.o $B/obj/*.o -lz -o build/tools/finish || exit 1
for k in "$@"; do build/tools/finish $k 2>/dev/null > build/fin$k.txt & done; wait
