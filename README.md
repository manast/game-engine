# Retro Game Engine

A 2D game engine for MS-DOS PCs with a 386 or 486 and a VGA card. It draws in
Mode X (320x200, 256 colors), with hardware scrolling, page flipping and
sprites that are compiled to machine code when they load. The time-critical
code is assembly (NASM). The API and the games are in C (Open Watcom, 16-bit
real mode).

![Dragon Lake: a dragon flies over a lake at night, among colored balls](docs/public/dragon-lake.png)

*Dragon Lake, the showcase demo, running in DOSBox-X.*

## Requirements

**To run the programs:** a 386 or better, VGA and DOS, or an emulator such as
[DOSBox-X](https://dosbox-x.com). There is no 286 support at the moment.

**To build them**, on macOS or Linux:

- [Open Watcom v2](https://github.com/open-watcom/open-watcom-v2), which is not
  included in this repository
- [NASM](https://www.nasm.us)
- A C compiler (`cc`) and Python 3 for the host tests

So far the engine has been tested in DOSBox and DOSBox-X, not on real hardware.
Reports from a real 386 or 486 are welcome.

## Get Started

Get the code, and unpack Open Watcom where the build expects it. The download
is about 160 MB:

```bash
git clone https://github.com/manast/game-engine.git
cd game-engine
mkdir -p open-watcom-v2/rel
curl -L https://github.com/open-watcom/open-watcom-v2/releases/download/Current-build/ow-snapshot.tar.xz \
  | tar -xJ -C open-watcom-v2/rel
```

**On a Mac with Apple silicon**, build the showcase demo with:

```bash
brew install nasm dosbox-x
./build.sh dragon
```

**On 64-bit x86 Linux**, `build.sh` does not work yet, because it only looks for
the Apple silicon compiler. Install NASM and DOSBox-X from your distribution and
call `wmake` yourself:

```bash
export WATCOM="$PWD/open-watcom-v2/rel"
export INCLUDE="$WATCOM/h"
export PATH="$WATCOM/binl64:$PATH"
wmake -f engine/makefile
wmake -f demos/dragon_lake/makefile
```

On an Intel Mac, do the same with `bino64` in place of `binl64`.

Then run it:

```bash
dosbox-x -c "mount c build/bin" -c "c:" -c "dragon.exe"
```

If you installed DOSBox-X as a Mac application, use
`/Applications/dosbox-x.app/Contents/MacOS/dosbox-x` instead of `dosbox-x`.

## Demos

Each command writes a program to `build/bin`.

| Build | Program | What it shows |
|-------|---------|---------------|
| `./build.sh dragon` | `dragon.exe` | [Dragon Lake](demos/dragon_lake/src/main.c): compiled sprites, ring scroll and per-line scroll together |
| `./build.sh skip` | `skip.exe` | [Skipstone](games/skipstone/README.md): a side-scrolling shooter with eight stages and sixteen bosses |
| `./build.sh cavern` | `cavern.exe` | [The Drowned Bell](games/skipstone/README.md#the-drowned-bell), a separate test of vertical movement through a horizontal cave. Requires Python, NumPy and Pillow. |
| `./build.sh starter` | `starter.exe` | [Smallest game](demos/starter_game/src/main.c): a square you move with the arrow keys. Copy this one to start your own |
| `./build.sh demo1942` | `demo1942.exe` | [Vertical shooter](demos/modex_demo/src/demo_1942.c) with waves, bullets, collisions and sound effects |
| `./build.sh rpg` | `rpgdepth.exe` | [Top-down RPG](demos/modex_demo/src/topdown_depth.c) with rooms, characters and depth ordering |
| `./build.sh parallax` | `parallax.exe` | [Side-scroller](demos/modex_demo/src/parallax_demo.c) with parallax bands and a fixed status bar |
| `./build.sh pageflip` | `pageflip.exe` | [Page-flipped shooter](demos/modex_demo/src/shmup_pageflip.c). Needs art that is not in this repository |
| `./build.sh tilescrl` | `tilescrl.exe` | [Tilemap scrolling](demos/modex_demo/src/test_tilemap_scroll.c). Needs `tiles.bin` and `tiles.pal`, also not included |

The [Demo Guide](docs/DEMO_GUIDE.md) covers these and the smaller test programs.
Older demos and the 16-color engine are on the
[`archive/legacy-demos`](https://github.com/manast/game-engine/tree/archive/legacy-demos)
branch.

### Dragon Lake

The demo draws one frame per retrace, 70 per second. It opens with a light
scene, measures how long a frame takes, and adds balls, pillars and reflections
if the machine has time for them. It needs about 560 KB of free conventional
memory.

| Key | Action |
|-----|--------|
| Arrows | Steer the dragon. It flies by itself if you leave it alone |
| Space | Breathe fire |
| `+` and `-` | Change the number of balls |
| T | Move on to the next time of day |
| H | Change the counters |
| Esc | Quit |

For music, pass a Reality Adlib Tracker file: `dragon song.rad`. No songs are
included. `dragon /T` runs a timing test and writes `DRAGON.LOG`.

## Features

**Graphics**

- [Compiled sprites](engine/include/retro/compiled_sprite.h) of any size up to
  252x255. All sprites in a list are drawn in one pass per VGA plane, so the
  plane is switched four times per list, not four times per sprite.
- [Ring scroll](engine/include/retro/ring_scroll.h): endless horizontal hardware
  scroll with a clean copy of the background in video memory
- [Line scroll](engine/include/retro/line_scroll.h): every screen line moves at
  its own speed, for floors, water and waves
- [Parallax bands](docs/MODEX_BAND_SCROLLER.md) under a split screen
- [Sprite batches](docs/SPRITE_BATCH.md) that save and restore the background
- Tilemaps, animation, bitmap fonts, and
  [palette](docs/PALETTE_SYSTEM.md) cycles, fades and flashes

**Gameplay**

- [Camera](docs/CAMERA_SYSTEM.md), [collisions](docs/COLLISION_SYSTEM.md),
  [paths](docs/PATH_SYSTEM.md), [enemy spawning](docs/SPAWN_SYSTEM.md) and
  [power-ups](docs/POWERUP_SYSTEM.md)
- [Entities](docs/ENTITY_SYSTEM.md), [NPCs](docs/NPC_SYSTEM.md),
  [levels and rooms](docs/LEVEL_SYSTEM.md), and
  [depth ordering](docs/DEPTH_SCENE.md) for top-down games

**Sound**

- [RAD](docs/RAD_PLAYER.md) and [A2M](docs/A2M_PLAYER.md) music on AdLib and
  Sound Blaster FM
- [MOD](docs/MOD_PLAYER.md) music on Gravis Ultrasound or Sound Blaster, and
  sampled sound effects on Sound Blaster
- [PCM stream](engine/include/retro/pcm_stream.h): three voices of sampled
  effects, mixed once per frame, that leave the FM chip free for music

## Write Your Own Game

1. Follow the [Quick Start](docs/QUICK_START.md) to copy the starter game.
2. Read the [Game Authoring Guide](docs/GAME_AUTHORING_GUIDE.md) for the full
   path from art to a finished game.
3. Convert your PNG art with the [asset tools](tools/README.md).

Call `retro_require_386()` first in `main()`. It prints a message and lets the
program exit cleanly on an older CPU.

The [documentation index](docs/README.md) lists every subsystem. The headers in
[engine/include/retro](engine/include/retro/) are the API reference.

## Tests and Other Builds

```bash
./test.sh              # host tests, no Open Watcom needed
./test.sh camera       # one test
./build.sh engine      # only the library, build/lib/retro_sprite.lib
./build.sh bench       # DOS benchmarks and the ring scroll test
./build.sh             # library, main demos and host tests
```

The [tile size benchmark](demos/benchmark/TILE_SIZE.md) compares horizontal
and vertical Mode X scrolling. Run `build/bin/tilesize.exe` under DOS.

In a fresh clone, 24 of the 25 host tests pass. `test_a2m_loader` fails because
it needs the local fixture `build/bin/ASSETS/FM63B_RV.A2M`. Without it,
`./build.sh` reports a test failure after building the binaries.

## Repository Layout

| Path | Contents |
|------|----------|
| [engine/include/retro](engine/include/retro/) | Public headers |
| [engine/src](engine/src/) | C code |
| [engine/asm](engine/asm/) | Assembly code |
| [demos](demos/) | Demos and benchmarks |
| [tests](tests/) | Host tests |
| [tools](tools/) | Asset converters |
| [docs](docs/) | Documentation, also a VitePress site: `npm install`, then `npm run docs:dev` |
| `build` | Build output |
