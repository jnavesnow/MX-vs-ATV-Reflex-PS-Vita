#!/bin/sh
# the replay app's programs, from ../mac.sh's objects: replay-app/build.sh
set -e; cd "$(dirname "$0")/.."; B=build/mac; O=replay-app/build; G=replay-app/build/drawing; mkdir -p $G
# the game's drawing without its three lines for the Vita's own processor
for f in app/*.c app/*.inc; do sed -E 's/__asm__ volatile\("v(msr|mrs)[^;]*;//g' $f > $G/$(basename $f); done
CORE="-O2 -std=gnu11 -w -fno-fast-math -ffp-contract=off -fwrapv -fno-strict-aliasing -D_GNU_SOURCE -DRX_VITA_HEAP_MB=448u -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game -I$B/gen/api"
GAME="$CORE -Ireplay-app/vita -include vita.h -I$G -Iapp -Iui -Inet"
[ "$(uname -m)" = arm64 ] || GAME="-Ireplay-app/vita/x86 $GAME"
for f in rpl check; do clang $CORE -c replay-app/src/$f.c -o $O/$f.o; done
clang $GAME -c replay-app/src/render.c -o $O/render.o & a=$!
clang $GAME -DVITA_C -c replay-app/vita/vita.c -o $O/vita.o & b=$!
clang $GAME -c replay-app/src/none.c -o $O/none.o & c=$!
wait $a; wait $b; wait $c; L=""
for f in app/settings.c replay-app/src/ui_too.c ui/events.c ui/store.c ui/models.c sound/mix.c sound/events.c sound/engine.c sound/sound.c net/party.c; do n=$O/$(echo $f | tr / _).o; clang $GAME -c $f -o $n; L="$L $n"; done
clang++ $O/rpl.o $O/check.o $B/obj/*.o -lz -o $O/check
clang++ $O/rpl.o $O/render.o $O/vita.o $O/none.o $L $B/obj/*.o -lz -framework OpenGL -o $O/render
