#!/bin/sh
# tools/snd_test.sh [seconds, 60]: every event of build/events.txt, ridden and heard on the Mac, 6 at a time -> build/snd.txt. With "build": only makes build/tools/snd_test
cd "$(dirname "$0")/.."; B=build/mac; T=build/tools; F="-O2 -std=gnu11 -w -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game -I../shield-port/android -Isound -DRX_VITA_HEAP_MB=448u"
for f in mix events engine sound; do clang $F -c sound/$f.c -o $T/snd_$f.o || exit 1; done; clang $F "-DDATA_DIR=\"$PWD/build\"" -iquote $PWD/ui -I$B/gen/api -c tools/snd_test.c -o $T/snd_test.o && clang++ $T/snd_test.o $T/snd_mix.o $T/snd_events.o $T/snd_engine.o $T/snd_sound.o build/bake/x_events.o $B/obj/*.o -lz -o $T/snd_test || exit 1
[ "$1" = build ] && exit; while read l a t x; do echo "$a/$l/${t:-0}"; done < build/events.txt | xargs -P 6 -I% sh -c "build/tools/snd_test % ${1:-60} - 2>/dev/null | grep -a 'heard\|no \|memory' | tr '\n' ' '; echo" > build/snd.txt; cat build/snd.txt
