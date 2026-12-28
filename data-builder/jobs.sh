#!/bin/sh
# data-builder/jobs.sh > jobs.txt: every step of the data files: kind, weight (about seconds), output, then the tool and what it is told. Names only, nothing of the game's contents
cd "$(dirname "$0")/.."; P=build/packs; mb() { echo $(( $(stat -f %z "$1") / 1048576 + 1 )); }
echo "game	60	game	slim"; echo "base	2	ui.pack	ui_bake"; echo "base	25	bodies.pack	bodies"; echo "base	40	parts.pack	parts"; echo "base	5	lot.pack	bake UI_Compound FreeRide"
for f in $P/ev/*.pack; do n=$(basename $f .pack); echo "track	6	tracks/$n.pack	bake ${n%-*} ${n##*-}"; done
ls $P/ev | sed 's/\.pack$//' | awk -F- '!s[$1]++ {print $1, $2}' | while read l a; do echo "dirt	4	dirt/$l.dirt	bake $l $a dirt"; done
echo "sound0	90	sound/common.dat	snd_bake common"
for f in $P/sound/music/*.adp; do n=$(basename $f .adp); echo "sound	4	sound/music/$n.adp	snd_bake song $n"; done
for f in $P/sound/*.lvl; do n=$(basename $f .lvl); echo "sound	10	sound/$n.lvl	snd_bake level $n"; done
while read e l c k; do n=C-$(echo $e | tr / -)-c$c-$l$k; h=$(($(echo $e | cksum | cut -d' ' -f1) % 9000)); case $k in b) h=$((h + 10000));; c) h=$((h + 20000));; esac; r=; [ $k = m ] && r=" RX_SEED_RACE=77"
  echo "career	$(( $(mb $P/ai/$n.ai) * 12 + 5 ))	ai/$n.ai	record $e 95 11 $c $l RX_SEED=$h$r"; done < tools/career.txt
while read e l c k n mode who; do f=C-$(echo $e | tr / -)-c$c-$l$k; h=$(($(echo $e$c$k | cksum | cut -d' ' -f1) % 9000)); echo "career	$(( $(mb $P/ai/$f.ai) * 12 + 5 ))	ai/$f.ai	record $e 95 $n $c $l RX_SEED=$h RX_MODE=$mode RX_RIVAL=$who"; done < tools/challenges.txt
ls $P/ai | grep -v '^C-' | sed -E 's/^([A-Za-z]+)-(.+)-([0-9]+)-c(-?[0-9]+)-([0-9]+)\.ai$/\1 \2 \3 \4 \5/' | while read a l t c k; do n=$a-$l-$t-c$c-$k; echo "arcade	$(( $(mb "$P/ai/$n.ai") * 5 + 2 ))	ai/$n.ai	record $a/$l/$t $k 3 $c"; done
