#!/bin/sh
# tools/trapmap.sh: which of the start-up's memory is written afterwards, by every track's loading and by riding the lot -> build/trap/, build/blocks/; then tools/trapmap.py.
# build/trap.jobs, with three profiles, as they move things about: none, a new player's, every vehicle and all gear (there also some of the player's own on the lot). A line: name|level activity|"owner id"|steps|profile
cd "$(dirname "$0")/.."; rm -rf build/trap.old; [ -d build/trap ] && mv build/trap build/trap.old; mkdir -p build/trap build/blocks; LOCKED=1 build/veh/own - build/veh/new.bin; build/veh/own - build/veh/cells.bin; tools/memtest.sh || exit 1
for p in none new cells; do CELLS=build/veh/$p.bin BLOCKS=build/blocks/$p.txt TRAP=/dev/null STEPS=1 build/tools/memtest lot > /dev/null 2>&1; done
{ sed 's/$/|none/' build/trap.jobs; grep -v '^lot' build/trap.jobs | sed 's/^/new./; s/$/|new/'; grep -v '^lot' build/trap.jobs | sed 's/^/all./; s/$/|cells/'; echo 'new.lot.default|lot||5400|new'; echo 'all.lot.default|lot||5400|cells'
for v in 1006 1001 1020 1074 1004 1075 1005 1033 1003 1080 1002 1079; do echo "all.lot.$v|lot|0 $v|5400|cells"; done; } > build/trap.all
tr '\n' '\0' < build/trap.all | xargs -0 -n1 -P 6 sh -c 'IFS="|"; set -- $0; n=$1; a=$2; v=$3; st=$4; export CELLS=build/veh/$5.bin; unset IFS; export STEPS=$st TRAP=build/trap/$n; [ -n "$v" ] && export VEHICLE="$v"; echo "$n: $(build/tools/memtest $a 2>/dev/null | grep -a "private\|not set\|step:\|start:\|event:\|fault\|heap top" | tail -3 | tr "\n" " ")"' > build/trapmap.txt
n=$(wc -l < build/trap.all); m=$(grep -c "pieces private" build/trapmap.txt); echo "$m of $n runs finished"; [ "$m" -eq "$n" ] || { grep -v "pieces private" build/trapmap.txt | head -5; exit 1; }
