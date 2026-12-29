# Reflex on the Vita
Reflex's own core (`../OpenReflex-main/core`, never edited: copied and patched at build time) with a small sceGxm renderer.

| Command | Does |
|---|---|
| `./mac.sh` | the core on the Mac (`build/mac/drive`, `RX_TRIM=<bits>`), prints physics fingerprints |
| `bake/build.sh`, then `build/bake/bake build/packs/event.pack [level activity]` | bakes an event's art with the SHIELD viewer's loaders (`../shield-port/android`) and a stand-in OpenGL |
| `./build.sh` | `build/reflex.vpk` |
| `./run.sh "<event or ->" "<script>" [seconds] [times slower]` | menus or a race driven by a script in Vita3K, prints the logs, window pictures in `build/shots/` |
| `tools/check.sh` | every event: the whole core on the original files against the Vita's core on the slim ones, ride and ground bit for bit |
| `tools/vehicles.sh` | the same for every rider's every vehicle (707), five seconds each; run it after `tools/check.sh` |
| `tools/sweep.sh [list]` | every event in Vita3K: `build/sweep.txt`, a picture each in `build/sweep/` |
| `build/tools/slim <game> build/packs/game` | the game files without unused texture pixels and films (3.16 -> 1.11 GB); `rx_vita_pixels_read` names the ones kept |
| `tools/record.sh <class> "<skills>"` | rivals' races ridden on the Mac -> `build/packs/ai/` |
| `./export.sh <n>` | `export/` for a real Vita |
| `./play.sh` | opens it in Vita3K to ride |

`trim.py`: stages left out once racing (21 = render sync, scene ticker, walking figures). Riding, bones and camera are bit-identical with them out. The ticker still runs Renne's emitter prop: it draws from the riding's random numbers.
Vita3K, NAT_Concord, one rider: core step 26.1 -> 7.4 ms (47 before the SHIELD speedups). 
Two threads: the game on core 1 (the only one that calls the session; hands over poses, props, camera and changed ground after each step), drawing on core 0 from its own 16-bit copy of the ground. Rigid pieces (the whole bike) are moved by the graphics chip; 3.7 k points are bent on the CPU.
`rx_trim_early` 1 is identical in the intro too; 4 stalls it there.

| | test 1 | test 2 |
|---|---|---|
| Vita3K: race step / drawing CPU | 5.8 / 8.0 ms | 5.4-10 (other emulators running) / 2.9 ms |
| Real Vita | intro 3 fps, race 11-13 | 60 most of the time, drops to 40 in slow motion while riding |

A real Vita looked about 3x slower than Vita3K on this Mac (from test 1's fps), so aim for a step under 5.5 ms and drawing under 11 ms there.
Memory: core 320 MB heap; textures 46 MB and meshes and buffers 18.5 MB in video memory.

The original's trees (thousands on each Free Ride map) are not drawn, so they are not solid either (`rx_vita_forest` in `compat/patch_sources.py`; 1 only for replays from before test 20). `tools/census.sh` compares what is solid with what is drawn.

Not in yet: fog, glows and light beams, water, some of the forest, people, animated flags, big-screen films, rivals' engine sounds and echo, the challenges' fireworks.

Test 3: `faster.py` (after `trim.py`): the ruts did ~48 integer divisions a dug point (a Cortex-A9 has no divide instruction), the rider's reach and the ragdoll repeated constant work; results bit-identical (rider, bike, camera, ground; 9000 steps at 1/60 and at mixed steps). It also times each stage into view.txt. When a step runs late the next one covers the time that really passed, as the original does at a lower frame rate: no slow motion down to 15 steps a second.
`./run.sh ... 3` stretches steps and drawing 3x as a stand-in for a real Vita. It says nothing about the graphics chip.

## Sharper dirt near the rider (test 23)

`app/dirt.inc` + `app/dirt_mix.h`, setting `dirt_detail` (0 off, 1 high, 2 highest; "Sharp Dirt" in Options). `DIRT=<out> build/bake/bake /dev/null <level> <activity>` writes `dirt/<LEVEL>.dirt` (`app/dirt.h`): the original's four ground layers and, per ground cell, how they are mixed and lit. On the Vita a thread of the lowest priority mixes squares of 32 x 32 cells with 512 or 1024 pixels in NEON; the drawing side picks them, fades them in and out (45 and 24 ft) and takes 2 MB at a time while 5 MB of video memory and 1 MB per rider still to come stay free. `DIRT_LOOK=<file prefix>,<x>,<z>` writes a square beside the exact mix. All levels: `build/dirt/all.sh`. The data builder makes them too (`bake <out> <level> <activity> dirt`).

A track too large to lie beside the practice lot whole (Boxcar) gets its pictures halved first and loads there too (`lot_art_read`, `pack_open(..., 2)`), so nothing is left to read after "Begin Event".

## Multiplayer
The socket never waits (`sock_*` in `net/photon.c`, native sceNet, as the author's GTA3 co-op client): the blocking versions of tests 5 to 14 tried every region one by one and hung on a real Vita. The region is fixed (`PH_REGION`; `photon_region=` in online.txt for tests; the old `region=` line is ignored, as test 16 wrote "us" there but used "usw" the first time). The online page shows a code (region, hash of App ID and version) that has to be equal to meet. Never picked by speed: Vita3K failed all the tries and fell to "eu" while a real Vita got another. `net/pair.sh "<host's script>" "<guest's script>"` runs two builds in two emulators with data of their own against Photon itself. `net/photon.c` is a small client of Photon Cloud's TCP protocol (steps and numbers as PUN 1.66), `net/online.c` the session and the race on top of it, `ui/ui_online.inc` the original's pages. Every Vita simulates only its own rider and sends its pose 10 times a second; the others are drawn as the recorded rivals are.
- `net/test.sh`: three clients on the stand-in server (`net/standin.py`), then a try at Photon (App ID in `net/appid.txt`, never committed or exported)
- `net/vita.sh`: the Vita build in the emulator against `net/bot.c`, which rides a recording
- `tools/intro.sh`: the core's work before the gate drops

Sound: `bake/sound.sh` turns every FMOD project and song into `build/packs/sound` (format: `sound/snd_pack.h`; `nomusic` skips the songs). `sound/mix.c` mixes ADPCM at 44.1 kHz on core 2 and streams songs, `events.c` plays the events by the original's rules, `engine.c` and `sound.c` decide what sounds when. `tools/snd_test.sh [seconds]` rides every event on the Mac with sound; `build/tools/snd_test <Activity/LEVEL/track> <seconds> out.wav` writes one to listen to.

Gates: `rx_vita_aside` (feet to the right of the start place, set in `lot_run`) puts the riders of an online practice lot side by side; `body_need` works out what a rider's models will take, and `lot_others` loads those who fit. In a race `rx_vita_zone` (set from the player's number) moves on from the gate the game picked; `tools/gates.sh` prints where each player starts. Contact: `riders_contact` in `app/riders.inc`; whoever notices it takes a push and sends the opposite one (`M_HIT`), sizes come from the joints of both vehicles (`extent_of`). A message can hold `PH_MAX` bytes; a truck's pose needs more than 1024. `net/pair.sh` with `RAM=a|b` makes that side ride at the other. While a `script` file plays, real controls are ignored, as a controller connected to the Mac reaches every emulator.

## The practice lot
While an event loads you ride the original's floodlit lot (`app/lot.inc`, `practice_lot=0` turns it off). A second copy of the core (`rxlot` in CMakeLists.txt, `-O2`: 5.3 ms a step, `-Os` 8.5; every name with `L_` before it) rides it on core 2 while the first loads on core 1 and core 0 draws. Both start up with the same calls, so the lot's core borrows the first 59 MB from the event's and keeps only what either writes (26.5 MB, `compat/rx_vita_lot.c`; the pieces are in `compat/lot_pieces.h`, made by `tools/trapmap.sh`: run it again when the core or its patches change). That lies in the 26 MB apart that the race's sounds use later.
- `build/bake/bake build/packs/lot.pack UI_Compound FreeRide`: its art. No ruts are dug there, and the light beams are left out.
- `tools/lottest.sh`: every track loaded with and without a lot ridden beside it, bit for bit the same race
- `tools/lotsweep.sh`: every track loaded behind the lot in the emulator -> `build/lotsweep.txt`
- One resource takes up to 30 MB for a moment while a track loads (`tools/bigread.c`). It comes from the empty far end of the event's own heap (`compat/rx_vita_big.h`): beside the lot malloc has too little.

### Loaded from the menus (`app/soft.inc`, `preload=0` turns it off)
A Vita needs over a minute to start both cores, so they start as soon as the menus are up, at a low priority (`pre_begin`), and wait there with the lot's art. When a race is chosen, the menus' part of the program is taken down and `main` goes on as if just started, without a new start of the program (`soft_race`):
- `app/soft.c` notes every block of memory and every file that the files in `SOFT` (CMakeLists.txt) ask for from the menus' thread, and gives them all back.
- Those files' own variables lie between `app/first.c` and `app/last.c` in the program, and get the values back that they had at the start; `begin_anew` in `soft.inc` lists the few that stay, because the waiting threads or the graphics use them. A new variable of that kind has to go into that list. Files outside `SOFT` (sound, `net/wake.c`, the cores) are not touched.
- Whatever goes wrong before that leads to the old way, a new start of the program (`go_to`), which is still used from a race back to the menus and for Restart.
- Profile and vehicle are given to both cores only after the race is chosen, so `compat/lot_pieces.h` is measured that way round (`tools/memtest.c`, `tools/lottest.c`).
- `menu.txt` says "preload: ..." and `view.txt` "after the menus: ...". The file `preloading` counts starts that never got through.

A real Vita lets a program have about 64 files open, the emulator any number. Each core used to keep 32 (`fmt_vfs.c`), so the lot's or the event's could not open a file and gave up as if it were missing. Now 8 each, and what nobody reads is closed when one is refused (`compat/patch_sources.py`). A file `files` with a number in the data folder makes the emulator refuse from that many on; `view.txt` says "files open then". If the event's core cannot start, the lot's ends before the memory it borrowed is given back (`rx_vita_leaving`).

## The data builder
`data-builder/` makes everything in `ux0:data/reflex` from a Steam folder, for people with their own copy; no game file is inside. `jobs.sh` writes `jobs.txt` (every step and its settings, from the names in `build/packs`), `files.txt` lists the game's files the core opens, `patch.py` points the bakers at `$RX_GAME`, and `app.py` runs them, several at a time, with a page in the browser. It can be stopped and goes on later (`builder-log/done.txt`).
- `sh data-builder/build.sh` after `mac.sh`, then `pack-mac.sh`; `try.py` uses a packed app through its page.
- For Windows it is made on Windows, in Git Bash, and needs nothing of the Mac's build: `LLVM=<llvm-mingw> PY=<python.exe> CORE=<OpenReflex's core> data-builder/build-win.sh`, then `FFMPEG=<ffmpeg.exe> LICENSE=<its license> VERSION=1.2 data-builder/pack-win.sh`; the exe is in `build/out-win`. The core has to be at the commit in `core.txt`: the patches do not fit much later ones. LLVM and not GCC: GCC for Windows calls a function for each use of a thread-local, and the core uses them everywhere.
- What only the Windows build does: the game's 4 GB of addresses lie in one piece at a fixed place (`RX_FLAT`, `compat/rx_vita_mem.c`) instead of being looked up in a table; `win/speed.py` works out the sines of `phys_math.c` four at once and without the terms that cannot change them (compared for all 2^32 floats), copies only what the wheels pressed into the ground instead of the rectangle around all of them, and lets zlib compare eight bytes at a time; `PACK=7` packs the riders and the dirt less hard; and `win/tools.profdata` (made by `profile-win.sh`) tells the compiler what runs most. With `PACK=9` every file comes out as it did without all this, byte for byte. The first two would suit the Mac too.
- On Windows, if the data goes to another disk than the temporary files (a memory card, a stick), the steps write to the temporary folder and one thread of `app.py` carries the files over, one after another: a card that takes 19 MB/s from one program takes a few KB at a time from a dozen. What other steps wait for (`FIRST`) goes first.
- `win/start.c` is the exe people start: a window that is there at once, unpacks the app to `%LOCALAPPDATA%\Reflex Data Builder` the first time (it goes when everything is made), starts it, shows its progress and its errors, and ends it. `win/pack.py` puts the app behind it. The app runs in Python's own `python.exe`, which `win/python.py` lays beside it: that one is signed, while virus scanners often take PyInstaller's starter for malware. Nothing asks for an administrator's rights or changes anything outside the folder that was chosen, the temporary folder and two of its own (`Reflex Data Builder` in `%LOCALAPPDATA%` and in `%APPDATA%`).
- On the Mac its files are the same as `build/packs`, byte for byte, except stadium tracks baked before the bakers knew their sky (Springfield, Manchester, Fort Dodge, Kingston B, Dover, Springfield B, Fun Factory). Windows rounds a little differently.

## Replays

`app/replay.inc` keeps what goes into the core each step (length, pad, bumps, who is out, camera) and puts the same in again; the core then does the same, bit for bit (`tools/replay.c` checks it, `rx_vita_seed` in `challenge.py` fixes the random numbers). The driving camera changes what the core does, so it is kept. So does the end of each rev's sound at the start line, which is not kept (see Replays to films). Every 64 steps the bike's place is compared; a replay that differs is marked and not offered again. The file is described in `app/replay.h`. `app/replay_tape.inc` has the controls and the way back: the race only runs forwards, so poses, camera and display are kept every 0.1 s (6 MB at most, thinned out when full) and going back shows those; forward past them the core runs flat out. The core's camera cannot be changed in a replay (switching it often moved the bike in `tools/replay.c`, mode 16), so the other views are placed by the drawing side from measured averages (`CAMS=1 VEH="4 <id>" CLASS=<type>` with `tools/replay.c`). Count `REPLAY_BUILD` up when the core or its patches change.

`less` in the data folder ("video MB, apart MB") takes memory away, to test what a fuller Vita does: `art_halve` then makes pictures smaller, the farthest ground from the race's line first, up to three times. A third number leaves only so many KB of the heap 20 s into a race (1: none, until something cannot be had).
Memory limit (`app/guard.inc`, `guard_watch.inc`, `memory_limit` in settings.txt): 3 MB of the heap and 2 MB of graphics memory are held back and given up when an allocation fails (`_malloc_r` is wrapped); while the practice lot is up that reserve goes before the lot does, and is taken again afterwards; under 4 MB free the replay goes, under 2 MB the drawn rivals. Riding itself takes under 0.5 MB.
Loading: the reserve is held from the start. `_malloc_r`, `_calloc_r`, `_realloc_r`, `_memalign_r` and `abort` are wrapped: a refused block makes the practice lot go and is asked for again; the last three hold the heap's lock, so they wait outside it. An `abort` on the lot's thread ends only the lot; on the event's, the race is started again. The file `loading` counts loadings that never ended (1: no lot, 2: no drawn rivals, smaller pictures). `less` has more numbers: main MB, heap MB before loading, random thread delays (1023, 4095...), 1 = the lot begins whatever is free. The emulator does not enforce the main memory's end (it goes below 0).
`tools/checked.sh` builds `build/checked.vpk`, which reports misaligned reads, indexes past an array and how much stack each thread uses (`grep CHECKED build/v3k.log`): the emulator forgives these, the Vita does not.

### Replays to films (`replay-app/`)

The computer rides a replay again with the same core, draws it with the app's own drawing code and packs, and ffmpeg makes an mp4. On the Vita: Replays, then Triangle (`net/send.c`).
- Build: `./mac.sh`, then `sh replay-app/build.sh` (again after any change to the core, `app/`, `ui/` or `sound/`). Needs `brew install ffmpeg` and the packs in `build/packs`.
- Start: `python3 replay-app/app.py`. Its page opens in the browser. Films go to `~/Movies/Reflex Replays`, the replays into `replays` in there. `--folder`, `--packs`, `--page <port>`, `--no-browser`; one film without the page: `--make FILE.rpl --out X.mp4` (`--size 1920x1088 --camera 0..4 --no-hud --no-sound`).
- Network: port 47810, UDP to be found and TCP for the file, only from addresses of the local network; the page answers this computer only (47811). The firewall must let Python in. If the page's port is taken it is at 47831 or one of the next. If the Vita does not find the app, put the computer's address in `ux0:data/reflex/pc.txt`.
- A film is only made if every compared place is the same as in the replay. The Mac has to flush tiny floats to 0 as the Vita does (`as_the_vita` in `replay-app/src/rpl.c`), or another race comes out. `replay-app/build/check build/packs/game FILE.rpl` compares without drawing.
- What a replay does not say: how many random numbers the start line took. While the bikes rev there the core draws one or two each time a rev's sound is over (`engine_startline.c`, `rx_session_vehicle_audio_finished`), and when that is hangs on the thread that mixes, on the Vita as here; with the sound off it never is. One number more or less and all later ones are others, which shows in the bike's springs at once, or only when it falls a minute later. The exporter used to refuse such a replay as "from another version of the game". Now it mixes the sound whether it is wanted or not, and where a place differs `find` in `app.py` rides the race again without drawing (`render --dry`): as if the Vita's sound was off (`--mute`), then with numbers more or less (`--draw step:more,...`) until every place fits. That takes 2 to 15 s, and `settings.json` keeps the answer. The lasting cure would be for `app/replay.inc` to keep the step of each rev's end (flag 128 is free).
- `replay-app/build/win/ride.exe <packs> <Activity/LEVEL> <out.rpl> [seconds] [class] [seed] [sound]` (`src/ride.c`) makes replays without a Vita, also as if its sound was off or its mixer ran some ms early or late. 85 of these, on 29 tracks, were used to try `find`.
- For the Mac: `sh replay-app/pack-mac.sh` (after `build.sh`; `build/venv` with PyInstaller, Homebrew's ffmpeg goes in) gives `build/out-mac/Reflex Replays.dmg`. The published one is still that of 1.21, without `find`; since then `build.sh` has not been run on a Mac.
- For Windows it is made on Windows, in Git Bash, as the data builder is, whose core, window (`win/start.c`), Python and packer it uses: `LLVM=<llvm-mingw> PY=<python.exe> CORE=<OpenReflex's core> replay-app/build-win.sh`, then `FFMPEG=<ffmpeg.exe> LICENSE=<its license> VERSION=1.27.1 replay-app/pack-win.sh` gives `replay-app/build/out-win/replay-exporter.exe`. `replay-app/try.py` tests a packed app as the Vita would use it, on this computer alone (`--address 127.0.0.1`: the firewall does not ask). The game's files are never inside; the page asks for them if the data builder has not left them anywhere.
- Speed on Windows: a picture's pieces are handed to the driver at once instead of one by one (`vita/vita.c`, `hand`), the graphics chip turns it into a film's colours itself (`vita_nv12`), a thread of its own passes it on, and an NVIDIA chip packs the film where there is one that can (`coder` in `app.py`; x264 otherwise). Drawing alone went from 165 to 400 pictures a second at 1920 x 1088, a whole film from about 100 to 250.
- Linux: the window code is written but was never built.

## The garage
Triangle on the main menu (in the original it is only the career page's Square, which also opens it here). `unlock_everything=1` (off by default) puts all 71 vehicles into My Rides with ids from 1000 on, makes all gear owned and opens the career; none of it is written to `profile.txt`. `tools/vehicles/own.c` rides each of them in the core. Parts and tuning: `build/bake/parts` -> `build/packs/parts.pack`.

What stands in the garage is read by a thread of its own (`body_reader` in `app/body.inc`): `gfx_show` asks, the old model stays until `show_tick` puts up the new one. The bytes of both packs stay in memory (`KEEP_BYTES`, 24 MB, menus only); the races read as before. Lookups in the game's store tables go through sorted columns (`with`, `by` in `ui/events.c`). menu.txt says for each model how much was read.

## The bubble
`sce_sys/`: `livearea/contents/bg.png` 840x500, `startup.png` 280x158, `pic0.png` 960x544, 8-bit with palette (the Vita takes no others). The Vita keeps the page it has installed: raise `content-rev` in `template.xml` and VERSION in `CMakeLists.txt` with every new picture. `start.pal` is pic0 again (256 colours RGBA, then a byte a pixel), shown by `start_picture` until the title page is ready.

## Career
Pages: `ui/ui_career.inc` (Race And Ride, a group's series, the rewards), rules and rewards: `ui/events_career.inc`, the steps between a series' races: the end of `app/riders.inc`.
- `events_career_choice` turns a series into a race (laps, rivals' class, format). The race process works out the place, goes straight on to the next moto, LCQ or main event (`ev.round`), and leaves `career_won` ("series place") for the menus, which pay, unlock and save (`events_career_settle`) and show the rewards page. Only Continue takes the prize.
- Rivals: `tools/career.sh` records `tools/career.txt` with the field of 12 at skill 95. Six riders keep their movement, all keep their laps and their way along the track. The takes: the original seeds its random numbers from the clock, so `RX_SEED` gives another field and `RX_SEED_RACE` the same riders another race (second motos).
- `tools/careertest.sh` plays the career on the Mac by winning everything that opens (`ANY=1`: with any vehicle): 84 races, all 19 groups. A twentieth, the Reflex Special Series, is hidden in the original while locked and nothing opens it; `unlock_everything` shows it.
- In a real heat the LCQ and the main event are filled from both heats; here each has a recorded field of its own.

### Special races and Free Ride's challenges
- `app/challenge.inc` judges Eliminator, Outrun, Faceoff, Overtake and Section Race against the recorded rivals (`challenge.py` patches the core for them); Freestyle is the core's own.
- `app/medals.inc`, `ui/ui_challenge.inc`: in a career Free Ride, Start in an activation area starts the challenge there as a fresh event; its end goes back to the ride. The core judges and pays (`rx_challenge_api.h`). Its whole profile goes from ride to ride in `career.bin`; `medals_new` tells the menus to take the money and the medals.
- `bake/challenges.py`: a Free Ride pack holds the things of all its challenges, marked in `pack_prop.gate` from `PART_FREE` on; the app hides those of the others.
- `tools/medals.sh <level> <activity>` rides one on the Mac. In `run.sh` scripts `@` waits for an activation area, `*` for the results.

First person camera (`inside_eye` in `app/main.c`, `first_person_*` in settings.txt): FOV, distance and no roll change the picture only, never the core's camera, so sound and replays keep theirs. Further back only the rider's arms from the elbow and legs are drawn (`limbs_first` in `app/body.inc` sorts them to the front of each piece's indices). The core leaves first person by itself after a crash and in water deeper than 3.8 ft, as the original. In scripted tests the autopilot presses Select, the camera button, when the bike has not moved after 18 s.

Loading marker (test 24): `loading` holds "count version" while a race loads (`loading_mark` in `app/guard.inc`). One left behind changes nothing, two leave the lot and the preloading out, three also rivals and large pictures; a known failure counts at once (`guard_failed`). It is gone while the lot waits for "Begin Event".
Online clocks (test 24): state messages count from `lot_from`, which never moves in a race; `race_from` is set anew at "Begin Event" and is for the waiting times only. `build/lot/mk.sh` tries markers, `build/lot/bl.sh` a guest without the lot.
Network thread (test 25): priority 100 on the third processor, before the lot's core (160), which never rests on a real Vita (30 ms a step). The emulator does not keep to priorities: a file `starve` with a number of seconds stands the network still that long on the lot instead (`build/lot/st.sh`; `build/nt/back.c` tries dropping out and coming back exactly). `back_again` gives a rider who returns with another Photon number their old place.

Contact between players (test 27, `solid.py`, `app/solid.inc`): the original's own pair collision (0076bf60) between our vehicle and up to three stand-ins, in our own core, each Vita for its own vehicle. A stand-in has the pose, velocity and spin from the network (`net_at`) and the shape, mass and inertia its Vita told once (`M_BODY`, ~1 KB; `picture` is how the drawn vehicle is turned against its body: an ATV's 15 degrees). What a hit gives the other is sent (`M_HIT_SPIN`) and used only if their own Vita has not seen the contact itself in the last 45 steps. No body while the rider lies on the ground (`M_SOLID`). The recorded riders offline keep the port's contact in `app/riders.inc`.
Checked with `tools/solid.sh` (`build/tools/solid`, stand-in against the original at 20,000 places; `TWICE=1` the original against itself, which differs as often because it reads old stack contents; `MIX=1` another kind of vehicle), `tools/solidnet.c` (through the network code, every vehicle type), `tools/ram.c` (what a hit does) and `build/lot/rm2.sh` with `build/lot/near.py` (two emulators, both riders steer at each other).

See-through scenery (test 26, `bake/challenges.py`, `bake/x_scenery.c`): `BAKE_LOOKS=1 build/bake/bake ...` prints NOTE lines, what each material asks for (render state 27 = blended) beside the look it got here; look 0 with blend 1 means drawn solid by mistake. Looks 13 (the material's own opacity) and 14 (its picture's) are blended and lit. View-dependent beams (look 4, 6, 8) are left out; `ProjectionBeam` belongs to them. `build/look <pack> <out> list | sheet | eye x y z at x y z [fov]` (tools/look.c) shows a track file on the Mac without a Vita.
