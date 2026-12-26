#!/bin/sh
# the replay app's drawing program for Windows, from ../mac.sh's patched sources: replay-app/build-win.sh (brew install mingw-w64)
cd "$(dirname "$0")/.."; R=$PWD; GEN=$R/build/mac/gen; CORE=$R/../OpenReflex-main/core; W=replay-app/build/win; O=$W/obj; G=replay-app/build/drawing; mkdir -p $O; P=x86_64-w64-mingw32
[ -d $GEN ] && [ -d $G ] || { echo "run ./mac.sh and replay-app/build.sh first"; exit 1; }
Z=replay-app/zlib
BASE="-O2 -fno-fast-math -ffp-contract=off -fwrapv -fno-strict-aliasing -w -D_GNU_SOURCE -D__USE_MINGW_ANSI_STDIO=1 -DRX_VITA_HEAP_MB=448u -Ireplay-app/win -I$Z -I$GEN/include -Icompat -I$GEN/src -I$GEN/game"
python3 -I replay-app/win/slim.py $GEN/src/fmt_vfs.c $W/fmt_vfs.c.new && { cmp -s $W/fmt_vfs.c.new $W/fmt_vfs.c || cp $W/fmt_vfs.c.new $W/fmt_vfs.c; }
one() { [ -n "$ONLY" ] && [ "$3" -nt "$2" ] && return; echo "$1 -c '$2' -o '$3' || echo FAILED $2"; }
{ for f in $GEN/src/*.c $GEN/src/*.cpp $GEN/src/f80/*.cpp $GEN/game/*.c $GEN/api/*.c $GEN/rx_fnsig.c compat/rx_vita_mem.c; do
    rel=${f#$GEN/}; d=$(awk -F'\t' -v f="$rel" '$1==f{printf "%s ", $2}' "$CORE/tools/native_tu_flags.tsv"); case $f in *.cpp) c="$P-g++ -std=gnu++17";; *) c="$P-gcc -std=gnu11";; esac
    [ $rel = src/fmt_vfs.c ] && f=$W/fmt_vfs.c
    one "$c $BASE -DRX_VITA_ALL_PIXELS $d" $f $O/$(echo $rel | tr / _).o; done
  GAME="$P-gcc -std=gnu11 $BASE -I$GEN/api -Ireplay-app/vita/x86 -Ireplay-app/vita -include vita.h -I$G -Iapp -Iui -Inet"
  for f in rpl check; do one "$P-gcc -std=gnu11 $BASE -include win.h -I$GEN/api" replay-app/src/$f.c $W/$f.o; done
  one "$GAME -DVITA_C" replay-app/vita/vita.c $W/vita.o
  for f in replay-app/src/render.c replay-app/src/none.c app/settings.c replay-app/src/ui_too.c ui/events.c ui/store.c ui/models.c sound/mix.c sound/events.c sound/engine.c sound/sound.c net/party.c; do one "$GAME -include win.h" $f $W/g_$(echo $f | tr / _).o; done
  for f in $Z/*.c; do [ -f $f ] && one "$P-gcc -O2 -I$Z" $f $W/z_$(basename $f).o; done
} | tr '\n' '\0' | xargs -0 -n 1 -P 6 sh -c
BIN=$($P-gcc -print-file-name=binmode.o) # every file is read as it is, not as text
printf '%s' '<?xml version="1.0" encoding="UTF-8" standalone="yes"?><assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0"><application xmlns="urn:schemas-microsoft-com:asm.v3"><windowsSettings><activeCodePage xmlns="http://schemas.microsoft.com/SMI/2019/WindowsSettings">UTF-8</activeCodePage></windowsSettings></application></assembly>' > $W/utf8.xml
echo '1 24 "utf8.xml"' > $W/utf8.rc; (cd $W && $P-windres utf8.rc -o utf8.res.o) # folders with any letters in their names
LIB="-static -lopengl32 -lgdi32 -luser32"
$P-g++ $W/rpl.o $W/check.o $O/*.o $W/z_*.o $BIN -static -o $W/check.exe && $P-g++ $W/rpl.o $W/vita.o $W/g_*.o $O/*.o $W/z_*.o $BIN $W/utf8.res.o $LIB -o $W/render.exe && $P-strip $W/render.exe && ls -la $W/*.exe
