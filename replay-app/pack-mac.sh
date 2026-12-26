#!/bin/sh
# "Reflex Replays" as a Mac program that needs nothing else, in a disk image: replay-app/pack-mac.sh, after build.sh (build/venv has PyInstaller; ffmpeg from Homebrew goes in with all it needs)
set -e; cd "$(dirname "$0")"; B=$PWD/build; I=$B/icon.iconset; rm -rf $I; mkdir -p $I; for n in 16 32 128 256 512; do sips -s format png -z $n $n icon.png --out $I/icon_${n}x$n.png >/dev/null; sips -s format png -z $((n*2)) $((n*2)) icon.png --out $I/icon_${n}x$n@2x.png >/dev/null; done; iconutil -c icns $I -o $B/icon.icns
 O=$B/out-mac; V=1.0; rm -rf "$O" "$B/pi-mac"; mkdir -p "$O" "$B/pi-mac"
MIN=$(for f in /opt/homebrew/bin/ffmpeg /opt/homebrew/bin/python3.15 "$B/render"; do vtool -show-build "$f" | awk '/minos/{print $2}'; done | sort -V | tail -1)
"$B/venv/bin/pyinstaller" --noconfirm --log-level WARN --windowed --name "replay-exporter" --icon "$B/icon.icns" --osx-bundle-identifier local.reflex.replays \
  --add-data "$PWD/page.html:." --add-binary "$B/render:." --add-binary "/opt/homebrew/bin/ffmpeg:." --distpath "$O/dmg" --workpath "$B/pi-mac" --specpath "$B/pi-mac" app.py
A="$O/dmg/replay-exporter.app"; rm -rf "$O/dmg/replay-exporter"; P="$A/Contents/Info.plist"; put() { /usr/libexec/PlistBuddy -c "Delete :$1" "$P" 2>/dev/null || true; /usr/libexec/PlistBuddy -c "Add :$1 $2 $3" "$P"; }
put LSUIElement bool true; put CFBundleShortVersionString string $V; put CFBundleVersion string $V; put LSMinimumSystemVersion string "$MIN"; put NSLocalNetworkUsageDescription string "The Vita sends its replays over the local network."
codesign --force --deep --sign - "$A"; codesign --verify --deep --strict "$A"
cp "$(ls -d /opt/homebrew/Cellar/ffmpeg/*/ | tail -1)COPYING.GPLv3" "$O/dmg/ffmpeg-license.txt"; ln -s /Applications "$O/dmg/Applications"; hdiutil create -quiet -volname "Reflex Replays" -srcfolder "$O/dmg" -format UDZO -ov "$O/replay-exporter.dmg"; ls -la "$O"; echo "needs macOS $MIN, $(uname -m)"
