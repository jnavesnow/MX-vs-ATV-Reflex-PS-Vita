#!/bin/sh
# reflex-data-builder.exe: data-builder/pack-win.sh, after build-win.sh. Made in ../replay-app/build/wine, with the Windows ffmpeg of ../replay-app/build/dl
set -e; cd "$(dirname "$0")"; B=$PWD/build; R=$PWD/../replay-app/build; F=$(ls -d "$R"/dl/ffmpeg/ffmpeg-*_build); N=reflex-data-builder; export WINEPREFIX=$(cd "$R/wine"; pwd) WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="
magick icon.png -define icon:auto-resize=256,128,64,48,32,16 "$B/icon.ico"; rm -rf "$B/out-win" "$B/pi-win"; mkdir -p "$B/pi-win"; cp "$F/LICENSE" "$B/pi-win/ffmpeg-license.txt"; T=; for t in "$B"/win/*.exe; do T="$T --add-binary Z:$t:."; done; for t in page.html jobs.txt files.txt settings.txt build/pi-win/ffmpeg-license.txt; do T="$T --add-data Z:$PWD/$t:."; done
wine 'C:\py\python.exe' -m PyInstaller --noconfirm --log-level WARN --onefile --windowed --name $N --icon "Z:$B/icon.ico" $T --add-binary "Z:$F/bin/ffmpeg.exe:." --distpath "Z:$B/out-win" --workpath "Z:$B/pi-win" --specpath "Z:$B/pi-win" app.py
ls -la "$B/out-win"
