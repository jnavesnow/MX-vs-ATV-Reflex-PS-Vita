#!/bin/bash
# The replay exporter's drawing program for Windows, made on Windows (Git Bash): replay-app/build-win.sh [jobs]
# LLVM, PY, CORE, FNSIG, G and FAST as in data-builder/build-win.sh, which makes the core first: it is the same one, compiled the same way.
# Beside it: check.exe rides a replay without drawing (check.exe <data>/game FILE.rpl), ride.exe makes one without a Vita (src/ride.c)
set -e; cd "$(dirname "$0")/.."; J=${1:-$(( $(nproc) > 2 ? $(nproc) - 2 : 1 ))}; LLVM=${LLVM:-../llvm-mingw}
C=${OUT:-data-builder/build/win}; ONLY_CORE=1 bash data-builder/build-win.sh $J; export PATH="$(cd "$LLVM/bin" && pwd):$PATH"
P=x86_64-w64-mingw32; GEN=data-builder/build/gen; Z=replay-app/zlib; W=replay-app/build/win; O=$W/obj; D=replay-app/build/drawing; mkdir -p $O $D
# the game's drawing without its lines for the Vita's own processor
for f in app/*.c app/*.inc; do sed -E 's/__asm__ volatile\("v(msr|mrs)[^;]*;//g' $f > $W/one.tmp; cmp -s $W/one.tmp $D/${f##*/} || cp $W/one.tmp $D/${f##*/}; done; rm -f $W/one.tmp
[ -n "$FAST$OPT" ] || OPT="-O2 -march=x86-64-v2 -flto=thin"; OPT=${OPT:--O2 -march=x86-64-v2}
BASE="$P-clang -std=gnu11 $OPT $G -w -fno-fast-math -ffp-contract=off -fwrapv -fno-strict-aliasing -D_GNU_SOURCE -D__USE_MINGW_ANSI_STDIO=1 -DRX_VITA_HEAP_MB=448u -DRX_FLAT -I$Z -I$GEN/include -Icompat -I$GEN/src -I$GEN/game -I$GEN/api"
GAME="$BASE -Ireplay-app/vita/x86 -Ireplay-app/vita -include vita.h -I$D -Iapp -Iui -Inet"
{ for f in rpl check; do echo "$BASE -include replay-app/win/win.h -c replay-app/src/$f.c -o $O/$f.o || echo FAILED $f"; done
  echo "$GAME -DVITA_C -c replay-app/vita/vita.c -o $O/vita.o || echo FAILED vita"
  for f in replay-app/src/ride.c replay-app/src/render.c replay-app/src/none.c app/settings.c replay-app/src/ui_too.c ui/events.c ui/store.c ui/models.c sound/mix.c sound/events.c sound/engine.c sound/sound.c net/party.c; do echo "$GAME -include replay-app/win/win.h -c $f -o $O/g_${f//\//_}.o || echo FAILED $f"; done
} | tr '\n' '\0' | xargs -0 -n 1 -P $J sh -c > $W/compile.log 2>&1 || true; if grep -q FAILED $W/compile.log; then head -60 $W/compile.log; exit 1; fi
END="@$C/core.rsp $(ls $C/obj/z_*.o | tr '\n' ' ') $($P-clang -print-file-name=binmode.o) $C/utf8.res.o $OPT -static -lpthread -Wl,--gc-sections"; [ -n "$G" ] || END="$END -s"
$P-clang++ $O/rpl.o $O/check.o $END -o $W/check.exe & a=$!; R=$(ls $O/g_*.o | grep -vE 'src_(ride|render)\.c\.o'); G_="-lopengl32 -lgdi32 -luser32"; $P-clang++ $O/rpl.o $O/vita.o $R $O/g_replay-app_src_ride.c.o $END $G_ -o $W/ride.exe & b=$!; $P-clang++ $O/rpl.o $O/vita.o $R $O/g_replay-app_src_render.c.o $END $G_ -o $W/render.exe; wait $a; wait $b; ls -la $W/*.exe
