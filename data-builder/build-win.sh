#!/bin/bash
# The data builder's programs for Windows, made on Windows (Git Bash): data-builder/build-win.sh [jobs]
# Needs nothing from the Mac's build. Tools, all of them unpacked folders that install nothing:
#   LLVM  llvm-mingw (github.com/mstorsjo/llvm-mingw, ...-ucrt-x86_64.zip). Clang and not GCC: GCC for Windows has no thread-locals of its own and calls a
#         function for each use, and the core and the unpacker use them everywhere
#   PY    python.exe 3.12 or newer
#   CORE  OpenReflex's core folder, at the commit in data-builder/core.txt
# G=-g keeps the names in the programs, for a profiler. FNSIG=<file> takes a finished rx_fnsig.c (making it takes a minute or two). OUT=<folder> puts the programs elsewhere.
# ONLY_CORE=1 stops after the core and zlib, which the replay exporter's drawing program is linked from too (replay-app/build-win.sh).
# FAST=1 leaves out the last tenth of their speed (win/tools.profdata, and the whole program optimised at once), and takes half as long: for trying things out.
# win/tools.profdata says which parts run most: profile-win.sh makes it. An older one still works; it only knows less.
set -e; cd "$(dirname "$0")/.."; J=${1:-$(( $(nproc) > 2 ? $(nproc) - 2 : 1 ))}
LLVM=${LLVM:-../llvm-mingw}; PY=${PY:-python}; CORE=${CORE:-../OpenReflex-main/core}; export PATH="$(cd "$LLVM/bin" && pwd):$PATH" PYTHONUTF8=1
D=data-builder; B=$D/build; S=$B/src; W=${OUT:-$B/win}; O=$W/obj; GEN=$B/gen; Z=replay-app/zlib; A=shield-port/android; P=x86_64-w64-mingw32; mkdir -p $S $O
command -v $P-clang >/dev/null || { echo "no llvm-mingw in $LLVM"; exit 1; }; [ -d "$CORE/src" ] || { echo "no core in $CORE"; exit 1; }
PWD_W=$(cygpath -m "$PWD"); py() { "$PY" -I -X utf8 "$@"; }
# ---- the sources, patched; only when a patch or the core changed ----
stamp=$(cat ./*.py compat/* $D/build-win.sh "$CORE/api/rx_session.c" "$CORE/tools/native_tu_flags.tsv" | sha1sum)
if [ "$(cat $B/stamp.txt 2>/dev/null)" != "$stamp" ]; then
  py compat/patch_sources.py "$CORE" $GEN
  for p in speedups trim faster solid lot challenge party; do py $p.py $GEN >/dev/null; done
  if [ -n "$FNSIG" ]; then cp "$FNSIG" $GEN/rx_fnsig.c; else (g=$(cygpath -m "$PWD/$GEN"); cd "$CORE"; RX_FNSIG_CC=$P-clang "$PY" -I -X utf8 tools/gen_fnsig.py "$g/rx_fnsig.c" --strict >/dev/null 2>&1); fi
  echo "$stamp" > $B/stamp.txt
fi
# the bakers' own, each time: a file that came out the same keeps its date, so it is not compiled again
N=$B/new; mkdir -p $N; py $D/patch.py $N; py replay-app/win/slim.py $GEN/src/fmt_vfs.c $N/fmt_vfs.c; py bake/challenges.py $A/scenery.c $N/scenery_all.c; py bake/model_reader.py $GEN/src/fmt_model.c $N/fmt_model_bake.c; py $D/win/speed.py $GEN $N
sed 's|^    dress(pc, binding, src, nsrc);|    bake_note(g_nbike, binding); dress(pc, binding, src, nsrc);|' $A/models.c > $N/models_noted.c; grep -q bake_note $N/models_noted.c; for f in $N/*.c; do cmp -s $f $S/${f##*/} || cp $f $S/; done
newest=$(ls -t bake/*.h bake/*.c bake/gl/*/*.h app/*.h sound/*.h $A/*.h $A/*.c $A/*.inc $S/scenery_all.c $S/models_noted.c $S/bake.c $D/win/fix.h 2>/dev/null | head -1) # what the bakers include
# ---- compiled: what is older than its source, or than the last patching ----
[ -n "$FAST$OPT" ] || OPT="-O2 -march=x86-64-v2 -flto=thin -fprofile-use=$PWD_W/$D/win/tools.profdata"; OPT=${OPT:--O2 -march=x86-64-v2}; BASE="$OPT $G -w -D_GNU_SOURCE -D__USE_MINGW_ANSI_STDIO=1 -DRX_VITA_HEAP_MB=448u -DRX_FLAT -I$Z -I$GEN/include -Icompat -I$GEN/src -I$GEN/game"
EXACT="-fno-fast-math -ffp-contract=off -fwrapv -fno-strict-aliasing"
BAKE="$BASE -std=gnu11 -ffp-contract=off -DPACK=${PACK:-7} -include $D/win/fix.h -Ibake/gl -Ibake -I. -I$S -I$A -I$GEN/api"
how="$BASE $PACK $(cksum < $D/win/tools.profdata)"; [ "$(cat $O/how.txt 2>/dev/null)" = "$how" ] || echo "$how" > $O/how.txt
one() { [ "$3" -nt "$2" ] && [ "$3" -nt $B/stamp.txt ] && [ "$3" -nt $O/how.txt ] || echo "$1 -c '$2' -o '$3' || echo 'FAILED $2'"; }
declare -A FL; while IFS=$'\t' read -r f d; do [ -n "$f" ] && FL[$f]="${FL[$f]} $d"; done < <(tr -d '\r' < "$CORE/tools/native_tu_flags.tsv")
{ for f in $GEN/src/*.c $GEN/src/*.cpp $GEN/src/f80/*.cpp $GEN/game/*.c $GEN/api/*.c $GEN/rx_fnsig.c compat/rx_vita_mem.c; do
    rel=${f#$GEN/}; case $f in *.cpp) c="$P-clang++ -std=gnu++17";; *) c="$P-clang -std=gnu11";; esac; o=$O/core_${rel//\//_}.o
    case $rel in src/fmt_vfs.c|src/rx_d3d.c|game/phys_math.c|game/fx_deform.c) f=$S/${rel##*/};; esac
    one "$c $BASE $EXACT -DRX_VITA_ALL_PIXELS ${FL[$rel]}" $f $o; done
  [ -n "$ONLY_CORE" ] || for f in $S/fmt_model_bake.c $S/bake.c $S/bodies.c $S/parts.c $S/ui_bake.c $S/snd_bake.c $S/slim.c $S/record.c bake/bank.c bake/gl.c bake/x_exposure.c bake/x_models.c bake/x_scenery.c bake/x_ground.c bake/x_events.c $A/settings.c $A/screens.c $A/forest.c $A/waves.c; do n=${f##*/}; o=$O/${n%.c}.o; if [ $o -nt "$newest" ]; then one "$P-clang $BAKE" $f $o; else echo "$P-clang $BAKE -c '$f' -o '$o' || echo 'FAILED $f'"; fi; done
  for f in $Z/*.c; do n=${f##*/}; [ $n = deflate.c ] && f=$S/$n; one "$P-clang $OPT -w -I$Z" $f $O/z_${n%.c}.o; done
} > $W/todo.txt; echo "$(wc -l < $W/todo.txt) files to compile, $J at a time"
tr '\n' '\0' < $W/todo.txt | xargs -0 -r -n 1 -P $J sh -c > $W/compile.log 2>&1 || true; if grep -q FAILED $W/compile.log; then head -60 $W/compile.log; exit 1; fi
printf '%s' '<?xml version="1.0" encoding="UTF-8" standalone="yes"?><assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0"><application xmlns="urn:schemas-microsoft-com:asm.v3"><windowsSettings><activeCodePage xmlns="http://schemas.microsoft.com/SMI/2019/WindowsSettings">UTF-8</activeCodePage><longPathAware xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">true</longPathAware></windowsSettings></application></assembly>' > $W/utf8.xml
echo '1 24 "utf8.xml"' > $W/utf8.rc; (cd $W && $P-windres utf8.rc -o utf8.res.o) # folders with any letters in their names
ls $O/core_*.o > $W/core.rsp; [ -z "$ONLY_CORE" ] || exit 0
# ---- linked ----
X=; for f in gl x_exposure x_models x_scenery x_ground x_events settings screens forest waves; do X="$X $O/$f.o"; done
grep -v src_fmt_model $W/core.rsp > $W/noted.rsp
END="$(ls $O/z_*.o | tr '\n' ' ') $($P-clang -print-file-name=binmode.o) $W/utf8.res.o $OPT -static -lpthread -Wl,--gc-sections"; [ -n "$G" ] || END="$END -s"
link() { t=$1; shift; case $t in bake|bodies|parts) K="$O/fmt_model_bake.o @$W/noted.rsp";; *) K="@$W/core.rsp";; esac; $P-clang++ $O/$t.o "$@" $K $END -o $W/$t.exe || echo "FAILED $t"; }
{ for t in bake bodies parts; do link $t $X & done; link ui_bake & link snd_bake $O/bank.o & link slim & link record $O/x_events.o & wait; } > $W/link.log 2>&1; if grep -q FAILED $W/link.log; then head -60 $W/link.log; exit 1; fi
ls -la $W/*.exe
