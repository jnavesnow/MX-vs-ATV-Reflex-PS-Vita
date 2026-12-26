#!/bin/sh
# tools/check.sh: every event of build/events.txt (level activity track) twice: the whole core on the original files, and the Vita's core on the slim ones; 25 s of the same riding,
#   every step's wheels and body and the ground at the end compared bit for bit -> build/check.full, build/check.slim, and the differences
# tools/check.sh opens: which of the original files the Vita's core opens -> build/opens.txt (what tools/slim.c copies)
cd "$(dirname "$0")/.."; B=build/mac; T=build/tools; mkdir -p $T build/slimtest; ln -sfn ../packs/game build/slimtest/game
F="-O2 -std=gnu11 -w -fno-fast-math -ffp-contract=off -fwrapv -fno-strict-aliasing -D_GNU_SOURCE -DRX_VITA_HEAP_MB=448u -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game"
clang $F -c compat/rx_vita_mem.c -o $T/mem.o && clang $F "-DDATA_DIR=\"$PWD/build\"" -c tools/check.c -o $T/check.o && clang $F "-DDATA_DIR=\"$PWD/build/slimtest\"" -c tools/check.c -o $T/checks.o &&
clang++ $T/check.o $T/mem.o $(ls $B/obj/*.o | grep -v rx_vita_mem) -lz -o $T/check && clang++ $T/checks.o $T/mem.o $(ls $B/obj/*.o | grep -v rx_vita_mem) -lz -o $T/check.slim && clang++ $T/check.o $B/obj/*.o -lz -o $T/check.full || exit 1
if [ "$1" = opens ]; then clang -w -dynamiclib tools/opens.c -o $T/opens.dylib || exit 1; rm -f build/opens.txt
OPENS=$PWD/build/opens.txt xargs -P 6 -L 1 sh -c 'DYLD_INSERT_LIBRARIES=build/tools/opens.dylib build/tools/check $0 $1 $2 >/dev/null 2>&1' < build/events.txt
# those runs only ride the default bike: all other databases too (vehicles, gear), but for the editor's and the menus' own
(cd -P build/game; find Database -type f) >> build/opens.txt; sed 's/.*\/game\///' build/opens.txt | grep -v '^Database/\(Ctrl_\|SX_Fresno\|NAT_DLC_Test01\|MXUI\|UIScene\|UI_CompoundExtras\|AudioLocalizedTut\)\|^MXUIPatch\|^OnFieldCrowd' | sort -u > build/opens.new; mv build/opens.new build/opens.txt; exit; fi
rm -rf build/chk; mkdir build/chk; for k in full slim; do sed "s/^/$k /" build/events.txt; done | xargs -P 10 -L 1 sh -c '[ $0 = slim ] || export TRIM=0; build/tools/check.$0 $1 $2 $3 2>/dev/null > build/chk/$0-$1-$2-${3:-0} || echo "exit $? $1 $2 $3" >> build/chk/$0-$1-$2-${3:-0}'
for k in full slim; do cat build/chk/$k-* > build/check.$k; grep -v '^no replay' build/check.$k | sed 's/heap.*start after/start after/; s/step [0-9.]* worst [0-9.]* ms, //; s/stray [0-9]*, //' > build/chk/$k; done
diff build/chk/full build/chk/slim && echo "all $(wc -l < build/chk/slim) the same as the whole core"; ! grep -h 'FAIL\|exit' build/check.full build/check.slim
