#!/bin/sh
# ./export.sh <n>: export/ for a real Vita: reflex-test<n>.vpk, README.txt and ux0_data/reflex (hard links to build/packs, no extra room on the Mac)
set -e; cd "$(dirname "$0")"; E=export/ux0_data/reflex; rm -rf export/ux0_data export/reflex-test*.vpk; mkdir -p $E/tracks $E/ai
cp build/reflex.vpk export/reflex-test$1.vpk; ln build/packs/ui.pack build/packs/bodies.pack build/packs/lot.pack build/packs/parts.pack $E/; for f in build/packs/ev/*.pack; do ln "$f" $E/tracks/; done; for f in build/packs/ai/*.ai; do ln "$f" $E/ai/; done; mkdir -p $E/sound/music; for f in build/packs/sound/*.*; do ln "$f" $E/sound/; done; for f in build/packs/sound/music/*.adp; do ln "$f" $E/sound/music/; done
(cd build/packs; find game -type f) | while read -r f; do mkdir -p "$E/$(dirname "$f")"; ln "build/packs/$f" "$E/$f"; done
cat > $E/settings.txt <<'X'
bike_shadow=1      the soft shadow under every bike, ATV, buggy and truck (0: none)
dirt=1             dirt off the rear wheel (0: none)
speed_line=0       1: a line with pictures a second and timings at the top
riders=3           at most this many computer riders on the track (0 to 3; in Career 0 to 6, the rest are only in the standings)
practice_lot=1     ride the floodlit practice lot while an event loads (0: the plain loading page)
memory_limit=1     keep some memory free: smaller far pictures where it is short, no replay if it runs out (0: use all of it)
unlock_everything=0  1: every vehicle, all rider gear and the whole career are open (0: earned and bought, as in the original)
rider_contact=1    computer riders can be bumped and knocked down, and you by them (0: ride through them)
sound=1            0: no sound at all
music_volume=60    percent; 60 is the original's own (0: no music)
engine_volume=75   percent; 75 is the original's own
effects_volume=100 percent: tyres, landings, crashes, crowd, announcer
menu_volume=100    percent: the menus' own sounds
crowd_sound=1      0: no crowd to be heard
camera=1           0 to 3: the Options page's driving cameras
brightness=50      45 to 55, as in the original
hud_hidden=0       1: nothing over the picture while riding
rules_seen=0       the rules pages you asked not to see again (0: show them all)
X
sed -n 's|^ev/||p' build/chal/new.txt > export/new-tracks.txt; sed -n 's|^ai/||p' build/chal/new.txt > export/new-riders.txt
du -shL $E $E/* | sort -h; find $E -type f | wc -l
