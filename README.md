# MX vs. ATV Reflex: PS Vita port

A fan-made port of MX vs. ATV Reflex (2009) to the PlayStation Vita: the game's own riding through the [OpenReflex](https://github.com/ItZFerret/OpenReflex) core, drawn by a renderer written for the Vita, with the original menus.

- Arcade, MotoCareer, Free Ride with its challenges, and the garage
- Online races and mini games for up to 4 players over Photon
- Saved replays, sent over Wi-Fi to a computer that turns them into mp4 films

> Not affiliated with or endorsed by THQ Nordic, Rainbow Studios or any rights holder. **No game files are included.** You need your own copy of the PC version, and data files made from it.

## Downloads

| File | What it is |
|---|---|
| [reflex-vita.vpk](downloads/reflex-vita.vpk) | the game's program for the Vita (version 01.16) |
| [replay-exporter.dmg](downloads/replay-exporter.dmg) | turns replays into films, for Macs with an Apple chip and macOS 26 or newer |
| [replay-exporter.exe](downloads/replay-exporter.exe) | the same for 64-bit Windows 10 or 11 (so far only tested in Wine) |

`downloads/SHA256SUMS.txt` has the checksums. The two replay programs are not signed by a registered developer, so macOS and Windows warn about them.

## Installing

1. Install `reflex-vita.vpk` with VitaShell on a Vita that runs homebrew.
2. Put the data files made from your own copy of the game into `ux0:data/reflex`. The program does not start a race without them. They are baked on a Mac with the scripts here ([docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)); that step still needs loaders that are not part of this repository. A simple program for it is planned.
3. For online play, make a free app of type PUN at [Photon](https://www.photonengine.com) and put its App ID, and nothing else, in `ux0:data/reflex/appid.txt`. Everyone who plays together needs the same App ID.

## Replays to films

Start the replay exporter and choose the folder with the data files. On the Vita, open Replays and press Triangle. Both have to be on the same network. Films go to `Reflex Replays` in Movies or Videos.

## Known limits

- Online play has been tested between emulators, not yet between two real Vitas.
- Sending replays has been tested from Vita3K, not yet from a real Vita.

## Building

`build.sh` makes the Vita program with [VitaSDK](https://vitasdk.org). It needs OpenReflex beside this folder as `../OpenReflex-main`. The replay exporter is built by `replay-app/build.sh` and `pack-mac.sh`, or `build-win.sh` and `pack-win.sh`. Details: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## License

GNU General Public License version 3 ([LICENSE](LICENSE)), as OpenReflex, whose core is part of the programs. zlib (`replay-app/zlib`) has its own license, in `zlib.h`. The replay exporter contains [FFmpeg](https://ffmpeg.org) 9.1 with x264, under the GPL; its source is at ffmpeg.org and videolan.org.
