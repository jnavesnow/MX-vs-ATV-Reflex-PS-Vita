#!/bin/sh
# bake/ui.sh -> build/packs/ui.pack (the original menus' files)
cd "$(dirname "$0")"; B=../build/mac; O=../build/bake; mkdir -p $O ../build/packs; D=$(cd ../build; pwd)
clang -O2 -std=gnu11 -w -I$B/gen/include -I../compat -I$B/gen/src -I$B/gen/game -DRX_VITA_HEAP_MB=448u "-DDATA_DIR=\"$D\"" -c ui_bake.c -o $O/ui_bake.obj && clang++ $O/ui_bake.obj $B/obj/*.o -lz -o $O/ui_bake && $O/ui_bake ../build/packs/ui.pack
