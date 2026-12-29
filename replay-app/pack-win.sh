#!/bin/bash
# replay-exporter.exe, made on Windows (Git Bash) after build-win.sh, with the same LLVM and PY: replay-app/pack-win.sh
# PY, FFMPEG, LICENSE and VERSION as in data-builder/pack-win.sh, whose window (win/start.c), packer and icon maker are used here too
set -e; cd "$(dirname "$0")"; LLVM=$(cd "${LLVM:-../../llvm-mingw}" && pwd); PY=${PY:-python}; FFMPEG=${FFMPEG:-$(command -v ffmpeg.exe)}; LICENSE=${LICENSE:-$(dirname "$FFMPEG")/LICENSE}; VERSION=${VERSION:-0.0}
P=$LLVM/bin/x86_64-w64-mingw32; B=build; K=$B/pk; N=replay-exporter; Z=zlib; D=../data-builder/win; NAME="Reflex Replays"; rm -rf "${K:?}"; mkdir -p $K $B/out-win; py() { "$PY" -I -X utf8 "$@"; }
[ -s $B/win/render.exe ] || { echo "no render.exe: build-win.sh makes it"; exit 1; }; [ -s "$FFMPEG" ] && [ -s "$LICENSE" ] || { echo "FFMPEG=<ffmpeg.exe> and LICENSE=<its license> are needed"; exit 1; }
py $D/icon.py icon.png $K/icon.ico "$(cygpath -w "$FFMPEG")"
# the app: Python and app.py as a folder
A=$K/dist/app; mkdir -p $A; py $D/python.py $A; cp app.py page.html $A/; cp "$FFMPEG" $A/ffmpeg.exe; cp "$LICENSE" $A/ffmpeg-license.txt; cp ../LICENSE $A/license.txt; $P-strip -o $A/render.exe $B/win/render.exe
# the window that people start
V=$(echo "$VERSION.0.0.0" | cut -d. -f1-4 | tr . ,); cat > $K/start.rc <<E
1 ICON "icon.ico"
1 24 "start.xml"
1 VERSIONINFO FILEVERSION $V PRODUCTVERSION $V FILEOS 0x40004 FILETYPE 1
{ BLOCK "StringFileInfo" { BLOCK "040904B0" { VALUE "FileDescription", "$NAME" VALUE "ProductName", "$NAME" VALUE "FileVersion", "$VERSION" VALUE "ProductVersion", "$VERSION" VALUE "OriginalFilename", "$N.exe" } } BLOCK "VarFileInfo" { VALUE "Translation", 0x409, 1200 } }
E
cat > $K/start.xml <<'E'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?><assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0"><dependency><dependentAssembly><assemblyIdentity type="win32" name="Microsoft.Windows.Common-Controls" version="6.0.0.0" processorArchitecture="*" publicKeyToken="6595b64144ccf1df" language="*"/></dependentAssembly></dependency><trustInfo xmlns="urn:schemas-microsoft-com:asm.v3"><security><requestedPrivileges><requestedExecutionLevel level="asInvoker" uiAccess="false"/></requestedPrivileges></security></trustInfo><compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1"><application><supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/></application></compatibility></assembly>
E
(cd $K && $P-windres start.rc -o start.res.o); $P-clang -O2 -w -municode -DUNICODE -I$Z "-DNAME=\"$NAME\"" "-DFOLDER=\"$NAME\"" '-DAPP="python.exe"' '-DASK="A film is being made. Stop it and quit?"' -c $D/start.c -o $K/start.o
$P-clang -O2 -w -municode -mwindows -I$Z $K/start.o $K/start.res.o $Z/{inflate,inffast,inftrees,uncompr,crc32,adler32,zutil}.c -static -s -o $K/start.exe -lcomctl32 -lole32 -lshell32 -luuid
py $D/pack.py $K/start.exe $A $B/out-win/$N.exe
