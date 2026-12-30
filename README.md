# Retro Game Engine

A 16-bit DOS game engine for building 2D VGA games in C. It targets
8086-compatible code with Open Watcom, uses Mode X hardware scrolling and
page-aware sprite rendering, and includes gameplay, asset, and audio systems
for complete games.

The repository bundles Open Watcom v2. Install NASM to rebuild assembly modules
and use DOSBox-X, DOSBox, or compatible hardware to run the generated DOS
executables.

## Start Here

From the repository root:

```bash
./build.sh starter
./build.sh tests
```

This produces the engine library and a minimal movable-rectangle game:

```text
build/lib/retro_sprite.lib
build/bin/starter.exe
```

Run it with DOSBox-X:

```bash
dosbox-x -c "mount c build/bin" -c "c:" -c "starter.exe"
```

On macOS, a typical application-bundle invocation is:

```bash
"/Applications/dosbox-x.app/Contents/MacOS/dosbox-x" \
  -c "mount c $PWD/build/bin" \
  -c "c:" \
  -c "starter.exe"
```

Use the arrow keys to move and Escape to exit. The starter source and makefile
are under [demos/starter_game](demos/starter_game/).

## Documentation

| Goal | Read |
|------|------|
| Build and run the first program | [Quick Start](docs/QUICK_START.md) |
| Create a complete game | [Game Authoring Guide](docs/GAME_AUTHORING_GUIDE.md) |
| Choose a source demo | [Demo Guide](docs/DEMO_GUIDE.md) |
| Browse every subsystem | [Documentation Index](docs/README.md) |
| Understand the engine design | [Architecture](docs/ARCHITECTURE.md) |
| Convert PNG assets | [Asset Tools](tools/README.md) |

Public headers in [engine/include/retro](engine/include/retro/) are the API
authority. The owning demo is the authority for frame order and VRAM layout.

## What Is Included

- Mode X graphics at 320x200 or 320x240 with indexed VGA palettes
- Horizontal mirrored scrolling and wide-stride vertical scrolling
- Single-page raster-aware, full page-flip, and hybrid split-screen rendering
- Masked, COLOR0-transparent, opaque, RAM, and VRAM sprite paths
- Batched background restore, save, and draw operations
- Persistent feet-based painter ordering for top-down 2.5D games
- Tilemaps, animation, composite actors, camera, and viewport systems
- AABB, tile, spatial-grid, and shooter-oriented collision systems
- Static projectile, enemy, path, power-up, entity, and level-owned room systems
- Bitmap fonts, fixed HUD regions, palette cycles, fades, and flashes
- RAD and A2M OPL music plus MOD and Sound Blaster sample playback
- PNG conversion, VRAM allocation, host tests, DOS smoke tests, and benchmarks

## Rendering Architectures

Rendering is selected per game. No one architecture is mandatory.

| Architecture | Good fit | Reference |
|--------------|----------|-----------|
| Static two-page Mode X | Puzzle, board, and simple arcade games | [starter main](demos/starter_game/src/main.c) |
| Single-page horizontal scroll | Platformers and metroidvanias | [tilemap scroll](demos/modex_demo/src/test_tilemap_scroll.c) |
| Single-page vertical scroll | Shoot 'em ups with a large interleaved cache | `shmup_demo2.c` (`archive/legacy-demos` branch) |
| Full page flip | Dense action and overlapping actors | [1942 demo](demos/modex_demo/src/demo_1942.c) |
| Full page flip with retained depth | Top-down RPGs and 2.5D rooms | [top-down depth demo](demos/modex_demo/src/topdown_depth.c) |
| Hybrid page flip and split | Parallax playfields with a fixed HUD | [parallax demo](demos/modex_demo/src/parallax_demo.c) |

Changing architecture means recalculating page, scroll-buffer, cache, scratch,
split, and per-page sprite ownership. Preserve the reference loop order until
the replacement layout has been measured and validated in DOS.

## Dragon Lake Showcase

Dragon Lake shows the engine at full stretch: a hardware-scrolled sky, a lake
and floor that scroll every line at its own speed, and about 250 compiled
sprites per frame.

```bash
./build.sh dragon      # build/bin/dragon.exe
```

Arrows steer the dragon, Space breathes fire, `+` and `-` change the number of
balls, T moves on to the next time of day, H hides the counters. `DRAGON /T`
writes the time spent in each part of a frame to `DRAGON.LOG`. It needs a 386,
VGA and about 560 KB of free conventional memory.

The demo draws one frame per retrace, 70 per second. It opens with a light
scene, measures how long a frame takes, and adds balls, pillars and
reflections if the machine has room for them.

The parts are reusable: [compiled sprites](engine/include/retro/compiled_sprite.h),
[ring scroll](engine/include/retro/ring_scroll.h) and
[line scroll](engine/include/retro/line_scroll.h).

## Parallax Showcase

Build the horizontal parallax technical demo with:

```bash
./build.sh parallax
```

It combines sparse cloud tiles, seven independently moving cloud sprites, a
2-pixel 136-line hardware-scrolled tilemap, four software-shifted bands
averaging 4/6/8/10 pixels, and a fixed 16-pixel HUD in a VGA split-screen
region. The upper playfield is page-flipped while Line Compare restarts the
lower region at a fixed VRAM address.

See [Parallax Demo](docs/PARALLAX_DEMO.md) for the measured VRAM layout and
frame timing, and [Mode X Band Scroller](docs/MODEX_BAND_SCROLLER.md) for the
reusable one-to-four-band API.

## Repository Layout

| Path | Purpose |
|------|---------|
| [engine/include/retro](engine/include/retro/) | Public C APIs |
| [engine/src](engine/src/) | C implementations |
| [engine/asm](engine/asm/) | NASM hot paths |
| [demos](demos/) | DOS programs and architecture references |
| [tests](tests/) | Host-side behavior tests and benchmarks |
| [tools](tools/) | Asset conversion utilities and fixtures |
| [docs](docs/) | Authoring and subsystem documentation |
| `build/bin` | Generated DOS executables |
| `build/lib` | Generated engine library |

## Build Commands

```bash
./build.sh engine      # engine library
./build.sh starter     # minimal page-flipped game
./build.sh pageflip    # page-flipped vertical shooter
./build.sh pageflip    # page-flip shooter reference
./build.sh demo1942    # complete shooter slice
./build.sh rpg         # top-down 2.5D depth and room reference
./build.sh parallax    # hybrid parallax and HUD reference
./build.sh bench       # DOS rendering benchmarks
./build.sh tests       # host-side test suite
./build.sh             # engine, default demos, and host tests
```

All commands configure the bundled toolchain automatically. Generated files
stay under `build/`.

## Documentation Site

The documentation under [docs](docs/) is published with VitePress. Run the
site locally with:

```bash
npm install
npm run docs:dev
```

Use `npm run docs:build` to perform the same production build used by GitHub
Pages. Pushes to `main` that change the documentation or site configuration
deploy through [.github/workflows/docs.yml](.github/workflows/docs.yml).

## Hardware Rules

1. Keep both code segments and data groups below the 64 KB DOS limit.
2. Treat each VGA offset as an address shared by four independently selected
   planes.
3. Apply hardware scroll and page-latch changes at the architecture's required
   retrace boundary.
4. Keep masked, COLOR0, opaque, row-major, and plane-major source formats
   explicit; equal byte counts do not make them interchangeable.
5. Restore overlapping sprites in reverse draw order and keep independent
   saved-background state for every display page.
6. Restore keyboard, audio, timer, DMA, and video state on every exit path.
