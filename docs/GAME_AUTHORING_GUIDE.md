# Game Authoring Guide

This guide is the canonical starting point for creating a DOS game with the
Retro Game Engine. It covers project setup, rendering architecture, assets,
gameplay systems, audio, testing, and release. Public headers in
`engine/include/retro/` remain the API authority, and working demos remain the
authority for frame order and VRAM ownership.

## Contents

1. [What You Are Building](#1-what-you-are-building)
2. [Install and Verify the Toolchain](#2-install-and-verify-the-toolchain)
3. [Choose a Rendering Architecture](#3-choose-a-rendering-architecture)
4. [Create a Game Project](#4-create-a-game-project)
5. [Plan VRAM Before Writing Gameplay](#5-plan-vram-before-writing-gameplay)
6. [Create and Load Assets](#6-create-and-load-assets)
7. [Initialize the Engine](#7-initialize-the-engine)
8. [Build the Main Loop](#8-build-the-main-loop)
9. [Render Sprites and Composite Actors](#9-render-sprites-and-composite-actors)
10. [Add Camera, Collision, and Entities](#10-add-camera-collision-and-entities)
11. [Add Projectiles, Spawning, Paths, and Power-ups](#11-add-projectiles-spawning-paths-and-power-ups)
12. [Add Text, HUD, Palettes, and Transitions](#12-add-text-hud-palettes-and-transitions)
13. [Add Music and Sound](#13-add-music-and-sound)
14. [Build, Test, Debug, and Profile](#14-build-test-debug-and-profile)
15. [Package a DOS Release](#15-package-a-dos-release)
16. [Development Checklist](#16-development-checklist)
17. [Where to Go Next](#17-where-to-go-next)

## 1. What You Are Building

The engine targets 16-bit DOS with Open Watcom and VGA hardware. Its primary
graphics mode is Mode X at 320x200 with 256 indexed colors. Performance-critical
paths are implemented in 8086-compatible NASM.

The hardware model shapes the game architecture:

- VGA exposes four 64 KB planes through segment `A000h`.
- A CPU byte address selects one location in every plane; VGA registers select
  which plane is read or written.
- Hardware scrolling changes the CRTC start address instead of copying a full
  screen.
- Background save and restore uses VGA Write Mode 1.
- Sprites are normally drawn from a VRAM cache or plane-major RAM.
- Every 16-bit code or data segment must remain below 64 KB.

You write ordinary C for game state and use engine APIs for hardware-facing
work. Keep gameplay in world or screen coordinates and convert to VRAM offsets
only at the rendering boundary.

## 2. Install and Verify the Toolchain

The repository includes Open Watcom under `open-watcom-v2/`. The top-level
build script configures it automatically. NASM is required when rebuilding
assembly modules. DOSBox-X, DOSBox, or compatible hardware is required to run
the DOS executables.

From the repository root:

```bash
./build.sh starter
./build.sh tests
```

Expected outputs include:

```text
build/lib/retro_sprite.lib
build/bin/starter.exe
```

Run a DOS executable with DOSBox-X:

```bash
dosbox-x -c "mount c build/bin" -c "c:" -c "starter.exe"
```

On macOS with the application bundle used by this repository:

```bash
"/Applications/dosbox-x.app/Contents/MacOS/dosbox-x" \
  -c "mount c $PWD/build/bin" \
  -c "c:" \
  -c "starter.exe"
```

The starter opens 320x200 Mode X, moves a rectangle with the arrow keys, and
returns to text mode when Escape is pressed. If DOSBox-X cannot find a relative
asset path later, mount the release directory as drive C and run the game from
that drive rather than from the repository root.

## 3. Choose a Rendering Architecture

Choose the architecture before assigning VRAM. The engine deliberately
supports more than one rendering model.

| Architecture | Best for | Advantages | Main constraint | Reference |
|--------------|----------|------------|-----------------|-----------|
| Single-page horizontal | Platformers and metroidvanias | Large cache, unlimited horizontal world | Work must stay ahead of the raster | `demos/modex_demo/src/test_tilemap.c` |
| Single-page vertical | Shoot 'em ups | Natural 64 KB vertical wrap, interleaved cache | Limited horizontal range | `demos/modex_demo/src/shmup_demo2.c` |
| Full page flip | Action games with dense overlapping sprites | Complete hidden frames and simple presentation | Two pages and per-page sprite state consume VRAM | `demos/modex_demo/src/demo_1942.c` |
| Hybrid page flip and split | Parallax games with a fixed lower region or HUD | Independent playfield and split behavior | Requires a custom, non-overlapping VRAM map | `demos/modex_demo/src/parallax_demo.c` |
| Static single screen | Puzzle, board, and arcade games | Simplest addressing and maximum freedom | No scrolling architecture supplied | `demos/sprite_demo/src/main_minimal.c` |

### Horizontal Scrolling

The standard horizontal layout uses a 168-byte stride: 84 bytes of primary
content plus an 84-byte mirror. It provides a 336-pixel circular row so the
320-pixel display window can cross the logical edge without reading the next
scanline. Horizontal world movement is unlimited; vertical map capacity depends
on cache placement.

Read [Mode X Architecture](MODEX_ARCHITECTURE.md) and use
`demos/modex_demo/src/test_tilemap.c` as the loop-order reference.

### Vertical Scrolling

The standard vertical layout uses a 256-byte stride and 256 rows. The product
is exactly 64 KB, so VGA address wrap naturally creates a vertical circular
buffer. Visible bytes occupy the left side of each row and tiles or sprites can
be cached in undisplayed columns on the right.

Read [Mode X Scrolling](MODE_X_SCROLLING.md) and use
`demos/modex_demo/src/shmup_demo2.c` as the reference.

### Page Flipping

A page-flipped game renders into a hidden page, programs the next CRTC start,
waits for the retrace that latches it, then swaps page ownership. Each page must
have independent saved-background addresses and flags. Page flipping prevents
incomplete frames from being displayed, but sprite batching and efficient
blitters are still required.

Read [Render Pipeline](RENDER_PIPELINE.md) and use
`demos/modex_demo/src/demo_1942.c` as the reference.

### Hybrid Split-Screen Rendering

Line Compare can restart display addressing partway down the frame. This makes
fixed HUDs and independently shifted lower bands possible, but the lower region
does not inherit the upper page offset. Treat every region as explicit VRAM
ownership.

Read [Parallax Demo](PARALLAX_DEMO.md) and
[Band Scroller](MODEX_BAND_SCROLLER.md).

## 4. Create a Game Project

The compiling template is in `demos/starter_game/`:

```text
demos/starter_game/
|-- makefile
`-- src/
  `-- main.c
```

Copy that directory to `demos/my_game/`, then change `OBJDIR_DEMO`, `BINARY`,
the source list, and the corresponding `build.sh` case. Its makefile has the
minimum complete build contract:

```makefile
ROOT = .
!include $(ROOT)/build/toolchain.mk

OBJDIR_DEMO = $(OBJDIR)/demos/my_game
ENGINE_LIB = $(LIBDIR)/retro_sprite.lib
BINARY = $(BINDIR_OUT)/mygame.exe
OBJECT = $(OBJDIR_DEMO)/main.obj

all: .SYMBOLIC prebuild $(BINARY)

prebuild: .SYMBOLIC
	-mkdir -p $(OBJDIR_DEMO)
	-mkdir -p $(BINDIR_OUT)

$(OBJECT): demos/my_game/src/main.c
	$(CC) $(CFLAGS) -fo=$@ demos/my_game/src/main.c

$(BINARY): $(OBJECT) $(ENGINE_LIB)
	$(LD) name $(BINARY) system dos file $(OBJECT) library $(ENGINE_LIB) libpath $(WATCOM)/lib286/dos libpath $(WATCOM)/lib286 library clibl option quiet
```

This inherits the repository's compiler and linker configuration:

- `-ml`: large memory model
- `-0`: 8086 instruction target
- `-zp1`: byte-packed public structures
- `retro_sprite.lib`: engine static library
- `clibl`: Open Watcom DOS C runtime

Build the engine before linking a copied project:

```bash
./build.sh engine
wmake -f demos/my_game/makefile
```

Keep shipped DOS names in 8.3 form. Put runtime data under an `ASSETS`
directory and use one spelling consistently in code and packaging.

## 5. Plan VRAM Before Writing Gameplay

Write a table assigning every byte range before uploading assets. Include:

- visible or circular scroll buffers
- hidden display pages
- tile cache
- masked, color-zero, and opaque sprite cache data
- background save slots for every rendered page
- split-screen bands and HUD rows
- temporary or streamed asset regions

For each region record its start, inclusive end, per-plane interpretation, and
owner. Verify that the highest address plus the largest operation does not wrap
unless wrap is an intentional part of the scrolling design.

Use [VRAM Assets](VRAM_ASSETS.md) for managed sheets or [VRAM Cache](VRAM_CACHE.md)
for explicit packed and strided allocation. Do not assume that a cache address
from one demo is valid in another stride or page layout.

## 6. Create and Load Assets

The engine uses indexed color. Keep one palette plan for the complete scene so
tiles, sprites, text, fades, and effects agree on color indices.

### Asset Categories

| Category | Transparency | Typical source | Runtime use |
|----------|--------------|----------------|-------------|
| Tile | None | 16x16 indexed image | Opaque tile blit |
| Masked sprite | Explicit mask | Art with arbitrary transparent pixels | General actors and effects |
| COLOR0 sprite | Color index zero | Art whose zero pixels are transparent | Fast RAM or VRAM draw |
| Opaque sprite | None, including index zero | Fully covered 16x16 part | Fast maskless copy |

The converter is `tools/png2modex.py`. Install its Python dependencies once:

```bash
python3 -m pip install -r tools/requirements.txt
```

Typical conversions are:

```bash
python3 tools/png2modex.py art/tiles.png assets/TILES.BIN \
  --type tile --sheet --palette assets/GAME.PAL
python3 tools/png2modex.py art/player.png assets/PLAYER.BIN \
  --type sprite --sprite-format color0 --sheet --use-palette assets/GAME.PAL
python3 tools/png2modex.py art/enemy.png assets/ENEMY.BIN \
  --type sprite --sprite-format masked --sheet --use-palette assets/GAME.PAL
```

For 16x16 assets, the on-disk contracts are:

| Converter output | Bytes per asset | Layout |
|------------------|-----------------|--------|
| Tile | 256 | Row-major indexed pixels; tile upload distributes the planes |
| COLOR0 sprite | 256 | Four 64-byte planes; index 0 is transparent |
| Masked sprite | 320 | 64 groups of mask plus four plane pixels |
| Mirrored masked sprite | 640 | Normal 320-byte image followed by flipped image |
| Palette | 768 | 256 RGB triplets, each component in the VGA range 0-63 |

Do not infer the VRAM address span from the file size. A packed tile or COLOR0
sprite occupies 64 CPU-visible addresses populated across four planes. A
plane-0 masked sprite occupies 320 addresses. Strided assets occupy columns
whose rows are separated by the chosen screen or cache stride. Use
`retro_vram_assets_init()`, `retro_vram_assets_load_sheet()`, and
`retro_vram_assets_alloc_scratch()`, or copy the exact layout from the owning
demo rather than mixing these formats manually.

Use `file_load_tiles_to_vram()` for converter tile files and
`file_load_sprites_color0_to_vram()` for converter COLOR0 files. For a
page-flipped RAM batch path, load COLOR0 data with `file_load_raw()` and convert
it with `retro_sprite_planar_to_strided()` as shown in
`demos/modex_demo/src/shmup_pageflip.c`. Masked files use the upload routines
in `modex_sprite_blit.h`; they are not accepted by the COLOR0 loader.

Opaque is a semantic contract, not an optimization flag for arbitrary data.
Every pixel in every reachable frame of an opaque part must belong to the
sprite. Masked, COLOR0, and opaque cache layouts are not interchangeable.

The asset conversion and loading workflow is described in
[VRAM Assets](VRAM_ASSETS.md), [Test Assets](TEST_ASSETS.md), and the tool
documentation under `tools/`.

## 7. Initialize the Engine

Use one owner for startup and one cleanup path. A typical game initializes:

1. Mode X and the chosen stride.
2. Keyboard input.
3. Palette working memory and the VGA palette.
4. Tilemap or page-flip state.
5. VRAM allocation and asset uploads.
6. Camera, collision, entities, and gameplay managers.
7. Initial background or tile buffers.

There are two ownership models. Do not stack them:

- Manual ownership: call `retro_modex_init()` or `retro_modex_init_ex()`, then
  `retro_keyboard_init()`. Exit through `retro_keyboard_shutdown()` followed by
  `retro_modex_shutdown()`.
- High-level ownership: call `retro_game_init()` and exit through
  `retro_game_shutdown()`. That wrapper owns both VGA setup and the keyboard
  interrupt handler for its common static, horizontal, and vertical layouts.

The starter uses the manual model. Its complete C89 loop is:

```c
#include <stddef.h>
#include <stdint.h>
#include "retro/keyboard.h"
#include "retro/modex.h"

int main(void)
{
    int running = 1;
    int16_t x = 152;
    retro_modex_error_t error;

    error = retro_modex_init(MODEX_HEIGHT_200, NULL);
    if (error != RETRO_MODEX_OK) {
        return 1;
    }
    retro_keyboard_init();

    while (running) {
        retro_keyboard_update();
        if (retro_key_pressed(KEY_ESC)) running = 0;
        if (retro_key_down(KEY_LEFT) && x > 0) x -= 2;
        if (retro_key_down(KEY_RIGHT) && x < 304) x += 2;

        retro_modex_clear(1);
        retro_modex_fill_rect(x, 92, 16, 16, 14);
        retro_modex_flip();
    }

    retro_keyboard_shutdown();
    retro_modex_shutdown();
    return 0;
}
```

`retro_modex_init(200, ...)` configures the standard two-page 80-byte-stride
layout used above. `retro_modex_init_ex(200, stride, ...)` initializes a
caller-managed single page for custom wide-stride layouts; it does not create a
second page. Specialized page-flip and hybrid games must initialize their page,
split, and cache owners explicitly as their reference demos do.

Every failure after an interrupt handler is installed must go through cleanup.
A single `goto cleanup` path is preferable to returning from the middle of
initialization.

## 8. Build the Main Loop

Frame order is part of the rendering architecture. Do not move work across the
VBlank or page-ownership boundary merely because the final image looks correct
on a fast host.

### Single-Page Scroller

```text
poll input
update gameplay and camera
set pending tilemap scroll
calculate sprite visibility and addresses
wait for VBlank
apply hardware scroll
stream newly exposed tiles
restore old sprite backgrounds
save new backgrounds
draw sprites in depth order
commit tilemap and actor state
```

### Page-Flipped Renderer

```text
poll input
update gameplay and camera
select hidden page
restore that page's sprites in reverse draw order
stream or redraw hidden-page background changes
save and draw sprites in depth order
commit that page's sprite state
program the next CRTC start and wait for its latch
swap display and hidden page ownership
```

### Hybrid Renderer

Follow the page-flipped order for the upper page, then update fixed split-screen
regions during the same retrace. Line Compare restarts addressing for the split;
do not add the upper page base to lower bands or the HUD.

## 9. Render Sprites and Composite Actors

Use the sprite batch when rendering more than a trivial sprite count. It groups
background operations and minimizes VGA plane switches. For multi-part actors,
the composite system tracks per-part frames, cache addresses, clipping, and
per-page saved backgrounds.

Choose the draw contract per part:

- Default: masked sprite.
- `PART_FLAG_COLOR0`: color index zero is transparent.
- `PART_DRAW_OPAQUE`: every pixel is copied, including color zero.
- `PART_FLAG_RAM_SPRITE`: source lives in plane-major RAM rather than VRAM.

Save all backgrounds for adjacent pieces before drawing any piece. Restore
overlapping sprites in reverse draw order. On a page-flipped renderer, never
reuse one page's saved address or `bg_saved` flag for the other page.

Read [Sprite Batch](SPRITE_BATCH.md),
[Composite Actor System](COMPOSITE_ACTOR_SYSTEM.md), and
[Sprite Blitting](MODEX_SPRITE_BLITTING.md).

## 10. Add Camera, Collision, and Entities

Keep these systems independent from VRAM:

- The camera produces a world-space viewport.
- Collision operates on world or deliberate screen-space boxes.
- Entities own lifecycle and gameplay state.
- Rendering derives screen coordinates and VRAM addresses from that state.

Use `retro_camera_t` for follow, dead-zone, look-ahead, shake, or auto-scroll
behavior. Use `retro_collision_t` for spatial-grid and tile collision, or the
specialized fast collision arrays for dense shooter bullet/enemy checks. Use
the entity system for health, death, respawn, and callbacks.

Read [Camera System](CAMERA_SYSTEM.md), [Collision System](COLLISION_SYSTEM.md),
and [Entity System](ENTITY_SYSTEM.md).

## 11. Add Projectiles, Spawning, Paths, and Power-ups

Build gameplay in layers:

1. Define projectile pools and movement.
2. Define enemy spawn records in world coordinates.
3. Attach reusable paths or direct movement logic.
4. Synchronize active gameplay objects into collision arrays.
5. Resolve hits through callbacks that update entity state.
6. Spawn pickups and apply permanent, stacked, timed, or instant effects.
7. Let the level system decide completion and progression.

The built-in limits are deliberate DOS memory budgets:

| System | Built-in limit |
|--------|----------------|
| Projectile pool | 32 projectiles per pool; configured capacity may be smaller |
| Spawn manager | 16 concurrent enemies and four logical pool types |
| Path | 16 keyframes per path |
| Power-ups | 16 active pickups and 16 effect definitions |
| Level | 16 goals |
| Collision grid | 40x26 cells, at most eight box pointers per cell |

`retro_projectile_pool_render()` is the convenient restore-save-draw call for
a simple single-page loop. When actors overlap projectiles, use the phased
calls: restore projectiles first, restore other sprites, save and draw other
sprites, then save and draw projectiles. Alternatively add projectiles last to
`retro_sprite_batch_t`, execute the batch, and call
`retro_projectile_pool_commit()`.

Projectile scratch is 64 address bytes per configured 16x16 projectile, so
`retro_projectile_scratch_size(capacity)` belongs in the VRAM plan even when
only a few bullets are active.

Spawn definitions are consumed in array order. For increasing scroll, sort
them by ascending `trigger_y`. For an upward game whose `scroll_y` decreases,
sort them descending and enable reverse mode before updates:

```c
retro_spawn_manager_init(&spawns, level_spawns, level_spawn_count);
retro_spawn_manager_set_reverse_scroll(&spawns, 1);

/* Each gameplay frame, after updating the camera position. */
retro_spawn_manager_update(&spawns, scroll_y);
```

Use static pools and fixed capacities. DOS gameplay should not depend on
per-frame heap allocation. If a pool can fill, define the game behavior for
that case: reject a shot, recycle the oldest effect, or delay a spawn.

Read [Spawn System](SPAWN_SYSTEM.md), [Path System](PATH_SYSTEM.md),
[Power-up System](POWERUP_SYSTEM.md), and [Level System](LEVEL_SYSTEM.md).

## 12. Add Text, HUD, Palettes, and Transitions

HUD ownership depends on the display architecture:

- A page-local HUD must be redrawn or mirrored on both pages.
- A Line Compare HUD can live in one fixed region addressed after the split.
- A single-page HUD must be updated before the raster reaches it.

Use opaque text when replacing the complete character cell. Use transparent
text when preserving a tile or image behind glyph pixels. Keep strings within
the visible byte width; stride slack is memory, not visible screen space.

Palette effects are often cheaper than pixel animation. Use cycling for water,
lights, or energy; fades for transitions; and flashes for hits or lightning.
Upload palette changes during a controlled frame phase.

Read [Palette System](PALETTE_SYSTEM.md) and inspect
`demos/modex_demo/src/parallax_demo.c` for a fixed two-row HUD.

Advanced renderers may keep one frame-level Write Mode 1 session around tile
streaming and background operations. Every function ending in `_no_mode`
assumes Write Mode 1 and Map Mask `0x0F` are already active. Pair such a session
with `modex_set_write_mode_1()` and `modex_restore_write_mode_0()`. Never call a
sprite draw while Write Mode 1 is still active.

## 13. Add Music and Sound

Choose the playback format before budgeting conventional memory and interrupt
time:

- RAD: OPL2/OPL3 FM music.
- A2M: Adlib Tracker II modules.
- MOD: sampled music or effects through Sound Blaster output.

RAD and A2M advance entirely from their PIT handlers. Sound Blaster DMA IRQs
only publish completed buffer halves; MOD music and registered PCM effects must
be mixed from `retro_mod_service()` in the foreground. Their lifecycles are:

| Use | Startup | Shutdown |
|-----|---------|----------|
| RAD FM music | `retro_rad_init(0)`, `retro_rad_load()`, `retro_rad_play()` | `retro_rad_stop()`, `retro_rad_unload()`, `retro_rad_shutdown()` |
| A2M FM music | `retro_a2m_init(0)`, `retro_a2m_load()`, `retro_a2m_play()` | `retro_a2m_stop()`, `retro_a2m_unload()`, `retro_a2m_shutdown()` |
| MOD music | `retro_mod_init(NULL)`, `retro_mod_load()`, `retro_mod_play()` | `retro_mod_stop()`, `retro_mod_unload()`, `retro_mod_shutdown()` |
| Sound Blaster SFX only | `retro_mod_init(NULL)`, register samples, `retro_mod_play_sfx_only()` | `retro_sfx_stop_all()`, `retro_mod_shutdown()` |

RAD or A2M can provide OPL music while the MOD subsystem runs Sound Blaster
SFX. Initialize audio after core DOS state, load songs before the game loop,
and shut every player down before restoring keyboard and video state. Start
Sound Blaster playback only after blocking prompts, asset loading, and graphics
setup, immediately before the serviced game loop. Keep sample buffers alive for
as long as registered SFX can play. Call
`retro_mod_service()` immediately after presentation-critical VBlank work and
again before a long rendering phase. A nonzero
`retro_mod_get_refill_overruns()` means the service cadence or selected mix
rate is too slow. Do not perform asset I/O from any audio callback.

Read [Audio System](AUDIO_SYSTEM.md), [RAD Player](RAD_PLAYER.md),
[A2M Player](A2M_PLAYER.md), and [MOD Player](MOD_PLAYER.md).

## 14. Build, Test, Debug, and Profile

### Build Commands

```bash
./build.sh engine
./build.sh starter
./build.sh tests
./build.sh shmup2
./build.sh pageflip
./build.sh demo1942
./build.sh parallax
./build.sh bench
```

Host tests validate pure C behavior but cannot validate VGA latches, register
state, retrace timing, or DOS segment limits. Always link the relevant DOS
executable and run it in an emulator.

### Debugging Order

When graphics are wrong, check in this order:

1. VRAM region overlap and address wrap.
2. Source format and source stride.
3. Destination stride, X offset, and clipping.
4. Map Mask, Read Map, write mode, and Bit Mask restoration.
5. Background save/restore ownership and draw order.
6. VBlank, raster deadline, and page-latch timing.

For artifacts that appear only in the live game, build a small pixel-readback
or isolated blitter test before rewriting the renderer. A correct isolated
blit plus a broken live frame usually indicates predecessor state, overlap, or
timing rather than malformed pixels.

### Segment Limits

Open Watcom can compile every source file successfully and still fail while
linking because a 16-bit code or data segment exceeds 64 KB. Watch both code
and `DGROUP` size. Prefer shared descriptor storage, static capacity planning,
and compact common ASM workers over duplicated hot paths.

## 15. Package a DOS Release

Create a clean directory containing only runtime files:

```text
MYGAME/
|-- MYGAME.EXE
|-- README.TXT
`-- ASSETS/
    |-- TILES.BIN
    |-- GAME.PAL
    |-- SPRITES.BIN
    `-- MUSIC.RAD
```

Test from that directory mounted as drive C. Do not rely on the repository
working directory, host filename case behavior, or source-only files. Verify
startup, normal exit, error exit, keyboard restoration, audio shutdown, and
text-mode restoration.

## 16. Development Checklist

### Before Gameplay

- [ ] Select one reference rendering architecture.
- [ ] Write and verify a non-overlapping VRAM map.
- [ ] Build a minimal executable and restore text mode on exit.
- [ ] Load one palette, one tile, and one sprite.
- [ ] Prove scrolling or page flipping with no gameplay.

### Vertical Slice

- [ ] Add input and one controllable actor.
- [ ] Add camera behavior and world-to-screen conversion.
- [ ] Add one enemy, one projectile, and collision response.
- [ ] Add HUD values and one audio track or sound effect.
- [ ] Add one complete start, play, death, and exit flow.

### Before Release

- [ ] Run all host tests.
- [ ] Link every shipped DOS executable.
- [ ] Test on the slowest intended CPU profile.
- [ ] Exercise maximum sprite, projectile, and effect counts.
- [ ] Check code and data segment headroom.
- [ ] Test all map edges, cache transitions, and page swaps.
- [ ] Run from a clean release directory.

## 17. Where to Go Next

Return to the [Documentation Index](README.md) for subsystem references. The
fastest route to a first game is to copy the closest verified demo, preserve
its frame order and VRAM layout, then replace assets and gameplay one system at
a time.
