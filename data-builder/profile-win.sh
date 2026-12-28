#!/bin/bash
# win/tools.profdata, which tells build-win.sh what the programs do most: GAME=<the game's folder> data-builder/profile-win.sh. The same LLVM, PY and CORE as there; about six minutes
# Runs a race of every kind, two tracks, the bikes, the sounds and the rest, with programs that count.
set -e; cd "$(dirname "$0")/.."; [ -d "$GAME/Database" ] || { echo "GAME=<the game's folder> is needed"; exit 1; }; LLVM=$(cd "${LLVM:-../llvm-mingw}" && pwd); export LLVM; W=data-builder/build/prof
OUT=$W OPT="-O2 -march=x86-64-v2 -fprofile-generate" bash data-builder/build-win.sh; T=$(cygpath -u "$(cygpath -m "$PWD/$W")"); R=$W/run; rm -rf "${R:?}"; mkdir -p $R/raw $R/sound/music $R/game; cd $R
export LLVM_PROFILE_FILE="$(cygpath -m "$PWD/raw")/%p.profraw" RX_GAME="$(cygpath -w "$GAME")" RX_FILES="$(cygpath -w "$T/../../files.txt")" RX_THREADS=2
{ $T/bodies bodies.pack & $T/parts parts.pack & $T/ui_bake ui.pack & $T/slim "$RX_GAME" game & (cd sound; $T/snd_bake . common; $T/snd_bake . level FMX_Dover NAT_Renne) & $T/bake a.pack NAT_Renne National & $T/bake b.pack FMX_Dover Freestyle & $T/bake c.dirt FMX_Dover Freestyle dirt & $T/bake d.pack UI_Compound FreeRide & wait
$T/record Terracross/TRX_Halifax/0 120 3 a.ai 3 & $T/record Supercross/SX_Manchester/0 105 3 b.ai 3 & $T/record National/NAT_Renne/0 80 3 c.ai 3 & RX_SEED=55 RX_MODE=0 RX_RIVAL=0 $T/record Freestyle/FMX_Springfield/0 95 11 d.ai 2 2 & $T/record WaypointRace/FR_Alpine/0 105 3 e.ai 1 & wait; } > run.log 2>&1
$LLVM/bin/llvm-profdata merge -sparse -o ../../../win/tools.profdata raw/*.profraw; cd ..; rm -rf run; ls -la ../../win/tools.profdata
