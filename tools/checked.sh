#!/bin/sh
# tools/checked.sh -> build/checked.vpk, the game with compat/checked.c: run it with VPK=$PWD/build/checked.vpk ./run.sh ..., then grep CHECKED build/v3k.log
cd "$(dirname "$0")/.."; export VITASDK=$HOME/vitasdk PATH=$HOME/vitasdk/bin:$PATH
for p in 0 4096 8192 16384 24576 32768; do
  cmake -S . -B build/checked -DCHECKED=ON -DPAD=$p -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DCMAKE_BUILD_TYPE=None > build/cmake-checked.log 2>&1 || { grep -A5 Error build/cmake-checked.log; exit 1; }
  if cmake --build build/checked --target reflex.vpk-vpk -j10 > build/checked.log 2>&1; then cp build/checked/reflex.vpk build/checked.vpk; echo "built (pad $p)"; exit 0; fi
  grep -q 'Cannot allocate' build/checked.log || break
done
grep -E 'error|undefined|cannot find|Error' build/checked.log | head -20; exit 1
