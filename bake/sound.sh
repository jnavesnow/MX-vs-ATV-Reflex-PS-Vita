#!/bin/sh
# bake/sound.sh -> build/packs/sound (every sound of the game). Needs mac.sh's objects and ffmpeg. A project that is there already is kept: its name holds a sum of its contents
cd "$(dirname "$0")"; B=../build/mac; O=../build/bake; D=$(cd ../build; pwd); S=$D/packs/sound; mkdir -p $O $S/music
F="-O2 -std=gnu11 -w -I$B/gen/include -I../compat -I$B/gen/src -I$B/gen/game -DRX_VITA_HEAP_MB=448u"
clang $F "-DDATA_DIR=\"$D\"" -c snd_bake.c -o $O/snd_bake.obj && clang $F -c bank.c -o $O/snd_bank.obj && clang++ $O/snd_bake.obj $O/snd_bank.obj $B/obj/*.o -lz -o $O/snd_bake || exit 1
$O/snd_bake $S common > $O/snd_common.log &
[ "$1" = nomusic ] || $O/snd_bake $S songs | xargs -P 5 -n 4 $O/snd_bake $S song > $O/snd_music.log &
cut -d' ' -f1 ../build/events.txt | sort -u | xargs -P 5 -n 4 $O/snd_bake $S level > $O/snd_levels.log &
wait; cat $O/snd_common.log; tail -3 $O/snd_music.log; ls $S/*.lvl | wc -l; grep -h '^no\|: no\|short\|stream' $O/snd_*.log | sort | uniq -c | head -40; du -sh $S $S/music
