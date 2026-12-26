#!/bin/sh
# ./build.sh -> build/reflex.vpk
cd "$(dirname "$0")"; export VITASDK=$HOME/vitasdk PATH=$HOME/vitasdk/bin:$PATH
for p in 0 4096 8192 16384 24576 32768; do
  cmake -S . -B build/vita -DPAD=$p -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DCMAKE_BUILD_TYPE=None > build/cmake.log 2>&1 || { grep -A5 Error build/cmake.log; exit 1; }
  if cmake --build build/vita --target reflex.vpk-vpk -j10 > build/vita.log 2>&1; then cp build/vita/reflex.vpk build/reflex.vpk; echo "built (pad $p)"; exit 0; fi
  grep -q 'Cannot allocate' build/vita.log || break
done
grep -E 'error|undefined|cannot find|Error' build/vita.log | head -20; exit 1
