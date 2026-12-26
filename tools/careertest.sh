#!/bin/sh
# tools/careertest.sh [all]: see tools/careertest.c; all: with unlock_everything
cd "$(dirname "$0")/.."; B=build/mac; T=build/lot/ct; mkdir -p $T/inc/psp2; echo "typedef int SceGxmTexture;" > $T/inc/psp2/gxm.h; F="-O1 -std=gnu11 -w -I$T/inc -Iui -Iapp -I../shield-port/android -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game -I$B/gen/api -DRX_VITA_HEAP_MB=448u"
clang $F "-DDATA_DIR=\"$PWD/build\"" -c tools/careertest.c -o $T/t.o && clang $F -c ui/events.c -o $T/e.o && clang $F "-DDATA_DIR=\"$PWD/build/slimtest\"" -c tools/vehicles/store.c -o $T/s.o && clang++ $T/t.o $T/e.o $T/s.o $B/obj/*.o -lz -o $T/careertest && $T/careertest $PWD/$T/new.txt $1
