# Quick Start

This is the shortest verified path from a checkout to a running DOS game. For
project structure, assets, gameplay systems, and release packaging, continue to
the [Game Authoring Guide](GAME_AUTHORING_GUIDE.md).

## 1. Prerequisites

Open Watcom v2 is not included in the repository. Unpack it into
`open-watcom-v2/rel` as shown in
[Get Started](https://github.com/manast/game-engine#get-started), which also
covers Linux and Intel Macs. The top-level build script then configures it
automatically.

Install these host tools:

- NASM, required when rebuilding assembly modules
- DOSBox-X, DOSBox, or compatible DOS hardware, required to run `.EXE` files
- Python 3 and Pillow, required only for converting PNG assets

On macOS with Homebrew:

```bash
brew install nasm dosbox-x
python3 -m pip install -r tools/requirements.txt
```

You do not need to source an environment script before using `build.sh`.

## 2. Build the Starter

From the repository root:

```bash
./build.sh starter
```

This builds the engine library and the minimal game:

```text
build/lib/retro_sprite.lib
build/bin/starter.exe
```

The source is [starter main](../demos/starter_game/src/main.c), and its complete
Watcom link recipe is [starter makefile](../demos/starter_game/makefile).

## 3. Run It

With DOSBox-X on your `PATH`:

```bash
dosbox-x -c "mount c build/bin" -c "c:" -c "starter.exe"
```

On macOS with the standard application bundle:

```bash
"/Applications/dosbox-x.app/Contents/MacOS/dosbox-x" \
  -c "mount c $PWD/build/bin" \
  -c "c:" \
  -c "starter.exe"
```

Use the arrow keys to move the yellow square and Escape to return to text mode.

## 4. Understand the Loop

The starter uses standard 320x200 Mode X with an 80-byte stride and two display
pages. `retro_modex_clear()` and drawing primitives target the hidden draw page;
`retro_modex_flip()` presents it during vertical retrace and swaps page roles.

```c
error = retro_modex_init(MODEX_HEIGHT_200, NULL);
retro_keyboard_init();

while (running) {
    retro_keyboard_update();
    if (retro_key_pressed(KEY_ESC)) running = 0;

    /* Update game state from retro_key_down(...). */

    retro_modex_clear(1);
    retro_modex_fill_rect(x, y, 16, 16, 14);
    retro_modex_flip();
}

retro_keyboard_shutdown();
retro_modex_shutdown();
```

The shutdown order matters because keyboard input installs a custom INT 9h
handler and Mode X replaces the current video mode. Route every error after
initialization through the same cleanup path.

`retro_modex_init_ex()` is different: it configures a caller-managed single
page at a custom stride. Use it only with a reference that explicitly owns its
page layout, cache, and presentation.

## 5. Make Your Game Directory

Copy the starter while learning the build system:

```bash
cp -R demos/starter_game demos/my_game
```

Then update these values in `demos/my_game/makefile`:

```makefile
OBJDIR_DEMO = $(OBJDIR)/demos/my_game
BINARY = $(BINDIR_OUT)/mygame.exe
OBJECT = $(OBJDIR_DEMO)/main.obj
```

Update the source prerequisite and compile command from `starter_game` to
`my_game`, then build directly:

```bash
./build.sh engine
wmake -f demos/my_game/makefile
```

Add a `build.sh` convenience target after that direct makefile build succeeds.
Keep runtime filenames in DOS 8.3 form and copy shipped assets beside the game
or into a consistently named `ASSETS` directory.

## 6. Choose the Next Reference

Rendering architecture is a game-level decision. Page flipping is supported;
it is one option alongside single-page raster-aware rendering and hybrid split
screens.

| Game style | Build | Source authority |
|------------|-------|------------------|
| Static or single-screen game | `./build.sh starter` | [starter main](../demos/starter_game/src/main.c) |
| Horizontal platformer | `./build.sh tilescrl` | [tilemap scroll](../demos/modex_demo/src/test_tilemap_scroll.c) |
| Vertical shooter | `./build.sh pageflip` | [page-flip shooter](../demos/modex_demo/src/shmup_pageflip.c) |
| Full page-flipped action | `./build.sh demo1942` | [1942 demo](../demos/modex_demo/src/demo_1942.c) |
| Hybrid parallax and fixed HUD | `./build.sh parallax` | [parallax demo](../demos/modex_demo/src/parallax_demo.c) |

Do not copy constants between these demos. A stride or page-count change affects
scroll buffers, cache columns, scratch slots, split addressing, and per-page
sprite state.

## 7. Convert One Asset

The PNG converter accepts indexed or RGBA input. Use one master palette so tiles
and sprites agree on color indices:

```bash
python3 tools/png2modex.py art/tiles.png assets/TILES.BIN \
  --type tile --sheet --palette assets/GAME.PAL
python3 tools/png2modex.py art/player.png assets/PLAYER.BIN \
  --type sprite --sprite-format color0 --sheet --use-palette assets/GAME.PAL
```

A 16x16 tile file is 256 row-major pixel bytes. A 16x16 COLOR0 sprite is 256
plane-major bytes, with index zero transparent. A masked sprite is 320 bytes.
These layouts are not interchangeable. See [Game Authoring Guide: Assets](GAME_AUTHORING_GUIDE.md#6-create-and-load-assets)
for loaders, cache spans, palettes, and composite sprites.

## 8. Verify Changes

Run host tests for gameplay and allocation code:

```bash
./build.sh tests
```

Also build and run the affected DOS executable. Host tests cannot validate VGA
latches, register restoration, retrace timing, interrupt cleanup, or 64 KB DOS
segment limits.

## Next Steps

- [Game Authoring Guide](GAME_AUTHORING_GUIDE.md): end-to-end game workflow
- [Demo Guide](DEMO_GUIDE.md): verified demos by subsystem and architecture
- [Documentation Index](README.md): every subsystem document
- [Mode X Architecture](MODEX_ARCHITECTURE.md): scrolling and VRAM model
- [Mode X Game Loop](MODEX_GAME_LOOP.md): page-flipped frame ownership
