#!/bin/sh
# lot_names.sh <library> <out> <nm> <objcopy>: every name the library defines gets L_ before it, so that it can be linked beside the first core
$3 -g --defined-only "$1" 2>/dev/null | awk 'NF == 3 {print $3, "L_" $3}' | sort -u > "$2.names"; $4 --redefine-syms="$2.names" "$1" "$2"
