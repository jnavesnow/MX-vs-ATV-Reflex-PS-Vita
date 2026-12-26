#!/bin/sh
# tools/party.sh <level> <Tag|Snake|Infection> [seconds]: builds and runs tools/party.c
cd "$(dirname "$0")/.."; B=build/mac; T=build/tools; F="-O2 -std=gnu11 -w -fno-fast-math -ffp-contract=off -fwrapv -fno-strict-aliasing -D_GNU_SOURCE -DRX_VITA_HEAP_MB=448u -I$B/gen/include -Icompat -I$B/gen/src -I$B/gen/game"
[ $T/party -nt tools/party.c -a $T/party -nt net/party_ride.h -a $T/party -nt net/party.c -a $T/party -nt $B/drive ] || { clang $F "-DDATA_DIR=\"$PWD/build/slimtest\"" -c tools/party.c -o $T/party.o && clang $F -c net/party.c -o $T/party_net.o && clang++ $T/party.o $T/party_net.o $T/mem.o $(ls $B/obj/*.o | grep -v rx_vita_mem) -lz -o $T/party; } || exit 1
$T/party "$@" 2>/dev/null
