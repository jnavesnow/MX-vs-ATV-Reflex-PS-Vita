#!/bin/sh
# ./play.sh: Reflex in the emulator, you play
cd "$(dirname "$0")"; D="$HOME/Library/Application Support/Vita3K/Vita3K/fs/ux0/data/reflex"
rm -f "$D"/auto "$D"/slow "$D"/script "$D"/event "$D"/ai_skill "$D"/choice.bin "$D"/at_menu "$D"/view.txt
exec /Applications/Vita3K.app/Contents/MacOS/Vita3K -w "$PWD/build/reflex.vpk" > build/play.log 2>&1
