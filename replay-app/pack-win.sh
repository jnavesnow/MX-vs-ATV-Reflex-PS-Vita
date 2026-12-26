#!/bin/sh
# "Reflex Replays.exe" for Windows that needs nothing else: replay-app/pack-win.sh, after build-win.sh. Made in Wine: build/wine has Python and PyInstaller, build/dl/ffmpeg the Windows ffmpeg
set -e; cd "$(dirname "$0")"; B=$PWD/build; F=$(ls -d "$B"/dl/ffmpeg/ffmpeg-*_build); export WINEPREFIX=$B/wine WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="
magick icon.png -define icon:auto-resize=256,128,64,48,32,16 "$B/icon.ico"; rm -rf "$B/out-win" "$B/pi-win"; mkdir -p "$B/pi-win"; cp "$F/LICENSE" "$B/pi-win/ffmpeg-license.txt"
wine 'C:\py\python.exe' -m PyInstaller --noconfirm --log-level WARN --onefile --windowed --name "replay-exporter" --icon "Z:$B/icon.ico" --add-data "Z:$PWD/page.html:." --add-data "Z:$B/pi-win/ffmpeg-license.txt:." \
  --add-binary "Z:$B/win/render.exe:." --add-binary "Z:$F/bin/ffmpeg.exe:." --distpath "Z:$B/out-win" --workpath "Z:$B/pi-win" --specpath "Z:$B/pi-win" app.py
ls -la "$B/out-win"
