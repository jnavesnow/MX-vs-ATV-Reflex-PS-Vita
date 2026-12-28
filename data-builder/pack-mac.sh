#!/bin/sh
# reflex-data-builder.dmg: data-builder/pack-mac.sh, after build.sh (PyInstaller from ../replay-app/build/venv; ffmpeg from Homebrew goes in with all it needs)
set -e; cd "$(dirname "$0")"; B=$PWD/build; I=$B/icon.iconset; rm -rf "$I"; mkdir -p "$I"; for n in 16 32 128 256 512; do sips -s format png -z $n $n icon.png --out "$I/icon_${n}x$n.png" >/dev/null; sips -s format png -z $((n*2)) $((n*2)) icon.png --out "$I/icon_${n}x$n@2x.png" >/dev/null; done; iconutil -c icns "$I" -o "$B/icon.icns"
O=$B/out-mac; N=reflex-data-builder; V=1.2; rm -rf "$O" "$B/pi-mac"; mkdir -p "$O" "$B/pi-mac"; T=; for t in "$B"/bin/*; do T="$T --add-binary $t:."; done; for t in page.html jobs.txt files.txt settings.txt; do T="$T --add-data $PWD/$t:."; done
MIN=$(for f in /opt/homebrew/bin/ffmpeg /opt/homebrew/bin/python3.15 "$B/bin/bake"; do vtool -show-build "$f" | awk '/minos/{print $2}'; done | sort -V | tail -1)
../replay-app/build/venv/bin/pyinstaller --noconfirm --log-level WARN --windowed --name $N --icon "$B/icon.icns" --osx-bundle-identifier local.reflex.databuilder $T --add-binary "/opt/homebrew/bin/ffmpeg:." --distpath "$O/dmg" --workpath "$B/pi-mac" --specpath "$B/pi-mac" app.py
A="$O/dmg/$N.app"; rm -rf "$O/dmg/$N"; P="$A/Contents/Info.plist"; put() { /usr/libexec/PlistBuddy -c "Delete :$1" "$P" 2>/dev/null || true; /usr/libexec/PlistBuddy -c "Add :$1 $2 $3" "$P"; }
put LSUIElement bool true; put CFBundleShortVersionString string $V; put CFBundleVersion string $V; put LSMinimumSystemVersion string "$MIN"
codesign --force --deep --sign - "$A"; codesign --verify --deep --strict "$A"
cp "$(ls -d /opt/homebrew/Cellar/ffmpeg/*/ | tail -1)COPYING.GPLv3" "$O/dmg/ffmpeg-license.txt"; ln -s /Applications "$O/dmg/Applications"; hdiutil create -quiet -volname "Reflex Data Builder" -srcfolder "$O/dmg" -format UDZO -ov "$O/$N.dmg"; ls -la "$O"; echo "needs macOS $MIN, $(uname -m)"
