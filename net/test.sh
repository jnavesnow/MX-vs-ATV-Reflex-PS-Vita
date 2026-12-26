#!/bin/sh
# net/test.sh: three players in a room of the stand-in server on this Mac, then one try at Photon itself (App ID from net/appid.txt if there; without it the right answer is "doesn't know this App ID")
cd "$(dirname "$0")/.."; mkdir -p build/net; clang -O2 -g -fsanitize=address,undefined -Wall -Wextra -Wno-unused-parameter net/photon.c net/test.c -o build/net/test || exit 1
python3 -I net/standin.py > build/net/standin.txt 2>&1 & P=$!; sleep 0.7; T=build/net/test
$T 127.0.0.1 - host Anna 9 > build/net/1.txt 2>&1 & sleep 1; $T 127.0.0.1 - join Ben 8 > build/net/2.txt 2>&1 & A=$!; $T 127.0.0.1 - join Cleo 5 > build/net/3.txt 2>&1 & sleep 9.5; kill $P
for i in 1 2 3; do grep -v ' state [0-9]*$' build/net/$i.txt; done; cat build/net/standin.txt
echo "-- Photon"; ID=-; [ -f net/appid.txt ] && ID=net/appid.txt; $T - $ID look Dan 8
