#!/bin/sh
# net/vita.sh <host|join> "<script>" [seconds] [times slower]: the Vita build in the emulator against a bot, over the stand-in server. The first word is what the bot does. BOT="<ai file> <type> <location> <track> <laps> <class> <seconds>"
cd "$(dirname "$0")/.."; D="$HOME/Library/Application Support/Vita3K/Vita3K/fs/ux0/data/reflex"; for f in appid.txt online.txt; do [ -f "$D/$f" ] && mv "$D/$f" "$D/$f.kept"; done
echo test > "$D/appid.txt"; echo 127.0.0.1 > "$D/server.txt"; printf 'name=Vita\n' > "$D/online.txt"
python3 -I net/standin.py > build/net/standin.txt 2>&1 & S=$!; sleep 0.5; build/net/bot 127.0.0.1 $1 $BOT > build/net/vbot.txt 2>&1 & B=$!; [ -z "$BOT2" ] || { sleep 1; NAME=second build/net/bot 127.0.0.1 join $BOT2 > build/net/vbot2.txt 2>&1 & B="$B $!"; }; [ -z "$BOT3" ] || { sleep 1; NAME=third build/net/bot 127.0.0.1 join $BOT3 > build/net/vbot3.txt 2>&1 & B="$B $!"; }
./run.sh - "$2" ${3:-90} $4 > build/net/vita.txt; kill $B 2>/dev/null; kill $S; wait 2>/dev/null; rm -f "$D/appid.txt" "$D/server.txt" "$D/online.txt" "$D/race.net"; for f in appid.txt online.txt; do [ -f "$D/$f.kept" ] && mv "$D/$f.kept" "$D/$f"; done
cat build/net/vbot.txt build/net/standin.txt; grep -i 'online\|photon\|fail\|gate\|round\|ball\|out:\|rider\|fps\|not ' build/net/vita.txt | cut -c1-190
