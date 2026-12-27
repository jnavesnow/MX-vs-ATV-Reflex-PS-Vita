#!/bin/sh
# needs ../mac.sh's objects; links the SHIELD viewer's loaders with the stand-in OpenGL
cd "$(dirname "$0")"; B=../build/mac; A=../../shield-port/android; [ -d $A ] || A=../shield-port/android; O=../build/bake; mkdir -p $O; rm -f $O/*.o
D=$(cd ../build; pwd)
sed 's|^    dress(pc, binding, src, nsrc);|    bake_note(g_nbike, binding); dress(pc, binding, src, nsrc);|' $A/models.c > $O/models_noted.c; grep -q bake_note $O/models_noted.c || exit 1
python3 -I challenges.py $A/scenery.c $O/scenery_all.c || exit 1
python3 -I model_reader.py $B/gen/src/fmt_model.c $O/fmt_model_bake.c || exit 1
for f in $O/fmt_model_bake.c bake.c bodies.c parts.c gl.c x_exposure.c x_models.c x_scenery.c x_ground.c $A/settings.c x_events.c $A/screens.c $A/forest.c $A/waves.c; do
  clang -O2 -std=gnu11 -w -Igl -I. -I$O -I$A -I$B/gen/include -I../compat -I$B/gen/src -I$B/gen/game -I$B/gen/api -DRX_VITA_HEAP_MB=448u "-DDATA_DIR=\"$D\"" -c $f -o $O/$(basename $f .c).o &
done; wait
C=$(ls $O/*.o | grep -v "/bake.o\|/bodies.o\|/parts.o"); OBJ=$(ls $B/obj/*.o | grep -v src_fmt_model); clang++ $O/bake.o $C $OBJ -lz -o $O/bake && clang++ $O/bodies.o $C $OBJ -lz -o $O/bodies && clang++ $O/parts.o $C $OBJ -lz -o $O/parts
