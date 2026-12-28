#!/bin/sh
# The trimmed core on the Mac, from the same sources as the Vita build: ./mac.sh, then RX_TRIM=<bits> build/mac/drive
set -e
cd "$(dirname "$0")"; R="$PWD"; CORE="$R/../OpenReflex-main/core"; B="$R/build/mac"; GEN="$B/gen"
mkdir -p "$B/obj"; rm -rf "$GEN" "$B/obj"/*
python3 -I compat/patch_sources.py "$CORE" "$GEN" >/dev/null
python3 -I speedups.py "$GEN"
python3 -I trim.py "$GEN"; python3 -I faster.py "$GEN"; python3 -I solid.py "$GEN"; python3 -I lot.py "$GEN"; python3 -I challenge.py "$GEN"; python3 -I party.py "$GEN"
(cd "$CORE" && python3 -I tools/gen_fnsig.py "$GEN/rx_fnsig.c" --strict >/dev/null 2>&1)
compile() { # flags, out folder, memory source
F="-O2 -fno-fast-math -ffp-contract=off -fwrapv -fno-strict-aliasing -w -D_GNU_SOURCE $1 -I$GEN/include -Icompat -I$GEN/src -I$GEN/game"
for f in "$GEN"/src/*.c "$GEN"/src/*.cpp "$GEN"/src/f80/*.cpp "$GEN"/game/*.c "$GEN"/api/*.c "$GEN/rx_fnsig.c" $3; do
  rel=${f#$GEN/}; d=$(awk -F'\t' -v f="$rel" '$1==f{printf "%s ", $2}' "$CORE/tools/native_tu_flags.tsv")
  case $f in *.cpp) c="clang++ -std=c++17";; *) c="clang -std=gnu11";; esac
  echo "$c $F $d -c '$f' -o '$2/$(echo $rel | tr '/' '_').o'"
done | tr '\n' '\0' | xargs -0 -n 1 -P 10 sh -c
}
compile "-DRX_VITA_HEAP_MB=448u -DRX_VITA_ALL_PIXELS" "$B/obj" compat/rx_vita_mem.c
mkdir -p "$B/lotobj"; rm -f "$B/lotobj"/*; compile "-DRX_VITA_LOT -DRX_VITA_HEAP_MB=65u" "$B/lotobj" compat/rx_vita_lot.c
clang++ -dynamiclib "$B"/lotobj/*.o -lz -o "$B/lot.dylib"
clang -O2 -DDATA_DIR="\"$R/build\"" -DRX_VITA_HEAP_MB=448u -I"$GEN/include" -Icompat -I"$GEN/src" -I"$GEN/game" -c drive.c -o "$B/drive.o"
clang++ "$B/drive.o" "$B"/obj/*.o -lz -o "$B/drive"
