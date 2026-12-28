#!/bin/sh
# tools/solid.sh: tools/solid.c -> build/tools/solid
cd "$(dirname "$0")/.."; B=build/mac; clang -O2 -std=gnu11 -w -Iui -I../shield-port/android -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game -I$B/gen/api -DRX_VITA_HEAP_MB=448u "-DDATA_DIR=\"$PWD/build\"" -c tools/solid.c -o build/tools/solid.o && clang++ build/tools/solid.o build/bake/x_events.o $B/obj/*.o -lz -o build/tools/solid
