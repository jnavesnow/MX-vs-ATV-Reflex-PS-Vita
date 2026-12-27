#!/bin/sh
# the data builder's programs for the Mac, from ../mac.sh's objects: data-builder/build.sh
cd "$(dirname "$0")/.."; R=$PWD; B=build/mac; A=../shield-port/android; [ -d $A ] || A=shield-port/android; W=data-builder/build; S=$W/src; O=$W/obj; mkdir -p $O $W/bin
python3 -I data-builder/patch.py $S || exit 1
sed 's|^    dress(pc, binding, src, nsrc);|    bake_note(g_nbike, binding); dress(pc, binding, src, nsrc);|' $A/models.c > $S/models_noted.c; grep -q bake_note $S/models_noted.c || exit 1; python3 -I bake/challenges.py $A/scenery.c $S/scenery_all.c || exit 1
python3 -I bake/model_reader.py $B/gen/src/fmt_model.c $S/fmt_model_bake.c || exit 1
F="-O2 -std=gnu11 -w -Ibake/gl -Ibake -I. -I$S -I$A -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game -I$B/gen/api -DRX_VITA_HEAP_MB=448u"
for f in $S/fmt_model_bake.c $S/bake.c $S/bodies.c $S/parts.c $S/ui_bake.c $S/snd_bake.c $S/slim.c $S/record.c bake/bank.c bake/gl.c bake/x_exposure.c bake/x_models.c bake/x_scenery.c bake/x_ground.c bake/x_events.c $A/settings.c $A/screens.c $A/forest.c $A/waves.c; do echo "clang $F -c $f -o $O/$(basename $f .c).o || echo FAILED $f"; done | tr '\n' '\0' | xargs -0 -n 1 -P 6 sh -c
C=; for f in gl x_exposure x_models x_scenery x_ground x_events settings screens forest waves; do C="$C $O/$f.o"; done; L="$B/obj/*.o -lz -Wl,-dead_strip"
M="$O/fmt_model_bake.o $(ls $B/obj/*.o | grep -v src_fmt_model | tr '\n' ' ') -lz -Wl,-dead_strip"
for t in bake bodies parts; do clang++ $O/$t.o $C $M -o $W/bin/$t || exit 1; done
clang++ $O/ui_bake.o $L -o $W/bin/ui_bake && clang++ $O/snd_bake.o $O/bank.o $L -o $W/bin/snd_bake && clang++ $O/slim.o $L -o $W/bin/slim && clang++ $O/record.o $O/x_events.o $L -o $W/bin/record && strip -x $W/bin/* && ls -la $W/bin
