#!/bin/sh
# the data builder's programs for Windows: data-builder/build-win.sh, after ../mac.sh, build.sh and replay-app/build-win.sh (the core's objects are the same)
cd "$(dirname "$0")/.."; B=build/mac; A=../shield-port/android; [ -d $A ] || A=shield-port/android; D=data-builder; S=$D/build/src; W=$D/build/win; O=$W/obj; C=replay-app/build/win; Z=replay-app/zlib; mkdir -p $O; P=x86_64-w64-mingw32; [ -d $C/obj ] && [ -d $S ] || { echo "run build.sh and replay-app/build-win.sh first"; exit 1; }
F="-O2 -std=gnu11 -w -D_GNU_SOURCE -D__USE_MINGW_ANSI_STDIO=1 -D_FILE_OFFSET_BITS=64 -include $D/win/fix.h -I$Z -Ibake/gl -Ibake -I. -I$S -I$A -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game -I$B/gen/api -DRX_VITA_HEAP_MB=448u"
for f in $S/fmt_model_bake.c $S/bake.c $S/bodies.c $S/parts.c $S/ui_bake.c $S/snd_bake.c $S/slim.c $S/record.c bake/bank.c bake/gl.c bake/x_exposure.c bake/x_models.c bake/x_scenery.c bake/x_ground.c bake/x_events.c $A/settings.c $A/screens.c $A/forest.c $A/waves.c; do echo "$P-gcc $F -c $f -o $O/$(basename $f .c).o || echo FAILED $f"; done | tr '\n' '\0' | xargs -0 -n 1 -P 4 sh -c
X=; for f in gl x_exposure x_models x_scenery x_ground x_events settings screens forest waves; do X="$X $O/$f.o"; done; L="$C/obj/*.o $C/z_*.o $($P-gcc -print-file-name=binmode.o) $C/utf8.res.o -static -Wl,--gc-sections"
M="$O/fmt_model_bake.o $(ls $C/obj/*.o | grep -v src_fmt_model | tr '\n' ' ') ${L#*obj/\*.o}"
link() { t=$1; shift; case $t in bake|bodies|parts) K=$M;; *) K=$L;; esac; $P-g++ $O/$t.o "$@" $K -o $W/$t.exe && $P-strip $W/$t.exe || echo "FAILED $t"; }
for t in bake bodies parts; do link $t $X & done; link ui_bake & link snd_bake $O/bank.o & link slim & link record $O/x_events.o & wait; ls -la $W/*.exe
