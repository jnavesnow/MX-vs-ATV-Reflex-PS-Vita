# MX vs. ATV Reflex: PS Vita port

A fan-made port of MX vs. ATV Reflex (2009) to the PlayStation Vita: the game's own riding through the [OpenReflex](https://github.com/ItZFerret/OpenReflex) core, drawn by a renderer written for the Vita, with the original menus.

- Arcade, MotoCareer, Free Ride with its challenges, and the garage
- A test track to ride while a race loads, ready in the background from the menus on
- Online races and mini games for up to 4 players over Photon, who collide with the original's own physics
- Sharper dirt near the rider, which can be switched off
- Saved replays, sent over Wi-Fi to a computer that turns them into mp4 films

> Not affiliated with or endorsed by THQ Nordic, Rainbow Studios or any rights holder. **No game files are included.** You need your own copy of the PC version, and data files made from it.

## Downloads

| File | What it is |
|---|---|
| [reflex-vita.vpk](https://github.com/jnavesnow/MX-vs-ATV-Reflex-PS-Vita/releases/latest/download/reflex-vita.vpk) | the game's program for the Vita (version 01.27) |
| [reflex-data-builder.exe](https://github.com/jnavesnow/MX-vs-ATV-Reflex-PS-Vita/releases/latest/download/reflex-data-builder.exe) | makes the data files from your own Steam copy, for 64-bit Windows 10 or 11 |
| [reflex-data-builder.dmg](https://github.com/jnavesnow/MX-vs-ATV-Reflex-PS-Vita/releases/latest/download/reflex-data-builder.dmg) | the same for Macs with an Apple chip and macOS 26 or newer |
| [replay-exporter.dmg](https://github.com/jnavesnow/MX-vs-ATV-Reflex-PS-Vita/releases/latest/download/replay-exporter.dmg) | turns replays into films, for Macs with an Apple chip and macOS 26 or newer |
| [replay-exporter.exe](https://github.com/jnavesnow/MX-vs-ATV-Reflex-PS-Vita/releases/latest/download/replay-exporter.exe) | the same for 64-bit Windows 10 or 11 |

All of them are under [Releases](https://github.com/jnavesnow/MX-vs-ATV-Reflex-PS-Vita/releases), with their checksums in `SHA256SUMS.txt`. The programs for Windows and Mac are not signed by a registered developer, so macOS and Windows warn about them. On Windows it says "Windows protected your PC" the first time: click More info, then Run anyway. Some newer Windows 11 PCs have Smart App Control turned on, which refuses unsigned programs altogether; Windows Security, App & browser control says whether it is on.

## Installing

1. Install `reflex-vita.vpk` with VitaShell on a Vita that runs homebrew.
2. Start the data builder on your computer and choose the folder of your own copy of MX vs. ATV Reflex (in Steam: Manage, Browse local files). It only reads the game.
3. For online play, make a free app of type PUN at [Photon](https://www.photonengine.com) and paste its App ID into the data builder. Everyone who plays together needs the same App ID and the same version. A session you have created shows a code such as `usw-12AB` under its players: it has to be equal on every Vita that wants to meet. It can also be put into `ux0:data/reflex/appid.txt` by hand.
4. Press Start. Tracks, menus and sounds take minutes. The computer riders' races are ridden on your computer, which can take hours; you can stop and go on later, or leave them out for now. All of it needs about 9.5 GB.
5. Copy the finished folder `reflex` to `ux0:data/` on the Vita.

## Replays to films

Start the replay exporter and choose the folder with the data files. On the Vita, open Replays and press Triangle. Both have to be on the same network. Films go to `Reflex Replays` in Movies or Videos; on Windows the page can change that.

On Windows the firewall asks once whether Python, which the exporter runs on, may use the network: choose Allow, or the Vita will not find the computer. Replay files can also be dropped on the page.

## Known limits

- Online races have been ridden between a real Vita and an emulator. The collisions of 01.27 have only been tested between two emulators.
- Sending replays has been tested from Vita3K, not yet from a real Vita.
- The replay exporter for the Mac is still that of 1.21. It refuses some good replays as "from another version of the game", mostly when the sound was off on the Vita; the one for Windows no longer does.

## Building

`build.sh` makes the Vita program with [VitaSDK](https://vitasdk.org). It needs OpenReflex beside this folder as `../OpenReflex-main`. The replay exporter is built by `replay-app/build.sh` and `pack-mac.sh`, or `build-win.sh` and `pack-win.sh`; the data builder likewise in `data-builder/`, where the two for Windows run on Windows. Details: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## License

GNU General Public License version 3 ([LICENSE](LICENSE)), as OpenReflex, whose core is part of the programs. zlib (`replay-app/zlib`) has its own license, in `zlib.h`. The replay exporter and the data builder contain [FFmpeg](https://ffmpeg.org) 9.1 with x264, under the GPL; its source is at ffmpeg.org and videolan.org.
