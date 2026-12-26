#!/bin/sh
# ./pack-public.sh <out.vpk>: the built program for others: without the practice lot's art and the game's pictures, which stay out of anything that is given away. lot.pack goes to ux0:data/reflex with the other files
set -e; cd "$(dirname "$0")"; P=sce_sys/public; T=$(mktemp -d); unzip -q build/reflex.vpk eboot.bin sce_sys/param.sfo -d "$T"
"${VITASDK:-$HOME/vitasdk}/bin/vita-pack-vpk" -s "$T/sce_sys/param.sfo" -b "$T/eboot.bin" -a $P/icon0.png=sce_sys/icon0.png -a $P/pic0.png=sce_sys/pic0.png -a $P/bg.png=sce_sys/livearea/contents/bg.png -a $P/startup.png=sce_sys/livearea/contents/startup.png \
  -a sce_sys/livearea/contents/template.xml=sce_sys/livearea/contents/template.xml "$1"; rm -r "$T"
