#!/bin/sh
# net/pair.sh "<host's script>" "<guest's script>" [seconds]: two Vita builds in two emulators, each with data of its own (the big files are links), over Photon itself (the App ID of the usual data folder). The usual emulator and its data are left alone. No key works in these two: a new window takes the keyboard, and what is typed elsewhere must not end up in the test.
cd "$(dirname "$0")/.."; V="$HOME/Library/Application Support/Vita3K/Vita3K"; W=$PWD/build/pair; T=${3:-60}; mkdir -p $W; R=
for k in a b; do F=$W/$k; E=$F/ux0/data/reflex; mkdir -p "$E" $F/ux0
  for d in vs0 os0 sa0 pd0 ur0 vd0 ud0 tm0 ux0/user; do [ -e "$F/$d" ] || [ ! -e "$V/fs/$d" ] || cp -Rc "$V/fs/$d" "$F/$d"; done
  for d in ai bodies.pack game lot.pack parts.pack sound tracks ui.pack appid.txt; do ln -sfn "$V/fs/ux0/data/reflex/$d" "$E/$d"; done; [ -z "$TRACKS" ] || ln -sfn "$TRACKS" "$E/tracks"
  rm -f "$E"/event "$E"/choice.bin "$E"/at_menu "$E"/menu.txt "$E"/view.txt "$E"/view-before.txt "$E"/ram "$E"/race.net "$E"/loading; printf 'name=Pair %s\nphoton_region=%s\n' $k "$REGION" > "$E/online.txt"
  sed -e "s|^pref-path:.*|pref-path: $F|" -e "s|^\(keyboard-[a-z0-9-]*\): .*|\1: Unbound|" "$V/config.yml" > $W/$k.yml; case "$RAM" in *$k*) : > "$E/ram";; esac; rm -f "$E/files"; [ -n "$FILES" ] && echo $FILES > "$E/files"; [ $k = a ] && printf %s "$1" > "$E/script" || printf %s "$2" > "$E/script"
  /Applications/Vita3K.app/Contents/MacOS/Vita3K -c $W/$k.yml -w "${VPK:-$PWD/build/reflex.vpk}" > $W/$k.log 2>&1 & R="$R $!"; [ $k = a ] && sleep ${GAP:-5}
done
i=0; while [ $i -lt $T ]; do sleep 1; i=$((i+1)); [ $((i % ${EACH:-15})) = 0 ] && { set -- $R; for p in $1 $2; do w=$(build/windows | awk -v p=$p '$1==p && $4==960 {print $2}' | sort -n | tail -1); [ -z "$w" ] || screencapture -x -o -l$w $W/$p-$i.png; done; }; done
kill -9 $R 2>/dev/null; wait 2>/dev/null
for k in a b; do echo "=== $k"; for f in menu view; do [ -f $W/$k/ux0/data/reflex/$f.txt ] && grep -v VideoRender "$W/$k/ux0/data/reflex/$f.txt" | grep -i 'ram:\|touch\|hit us\|vehicle: joints\|go down\|online\|photon\|net:\|fail\|lot:\|gate\|fps\|end' | cut -c1-170; done; grep -m2 'fault\]: Invalid' $W/$k.log; done
