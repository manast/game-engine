# Engine Architecture

## Target

The engine builds 16-bit DOS programs with Open Watcom's large memory model.
Its primary graphics target is VGA Mode X at 320x200 with 256 indexed colors.
The repository also retains a separate 16-color Mode 0Dh tilemap and sprite
stack; never mix its strides, asset layouts, or blitters with Mode X.

The engine is delivered as `build/lib/retro_sprite.lib`. The historical library
name now contains the complete engine: video, input, rendering, assets,
gameplay systems, and audio.

## System Map

```mermaid
flowchart TD
	 Game[Game code] --> Init[Initialization owner]
	 Game --> Logic[Gameplay systems]
	 Game --> Render[Rendering owner]
	 Game --> Audio[Audio output]

	 Init --> VGA[VGA Mode X and input]
	 Render --> Tilemap[Tilemap and page state]
	 Render --> Sprites[Sprite batch and actors]
	 Render --> Presentation[Single page, page flip, or hybrid split]
	 Assets[Disk and generated assets] --> VRAM[VRAM caches and RAM sprite data]
	 VRAM --> Tilemap
	 VRAM --> Sprites
	 Logic --> Render
```

The game chooses one initialization owner and one rendering owner. Gameplay
systems are presentation-independent: camera, collision, entities, paths, and
spawning update world state, while the chosen renderer decides how that state
reaches VGA memory.

## Initialization Ownership

### High-Level Common Layouts

`retro_game_init()` and `retro_game_init_default()` configure one of the
engine's common single-page static, horizontal, or vertical layouts and install
the keyboard interrupt handler. Exit through `retro_game_shutdown()`.

Use this path when the returned `retro_game_state_t` layout meets the game's
needs and no custom page or split-screen map is required.

### Manual Layouts

Custom games call `retro_modex_init()` for the standard two-page layout or
`retro_modex_init_ex()` for a caller-owned stride. They initialize input with
`retro_keyboard_init()` and clean up with `retro_keyboard_shutdown()` followed
by `retro_modex_shutdown()`.

Manual ownership is required when a game defines custom page columns, an
interleaved cache, fixed Line Compare regions, or a hybrid layout. The game
must prove that every page, tile cache, sprite cache, background slot, and HUD
region is non-overlapping.

Do not call both initialization models in one program.

## Rendering Architectures

Rendering architecture is selected per game, not globally.

| Architecture | Contract | Reference |
|--------------|----------|-----------|
| Standard page flip | Draw the built-in hidden page, then call `retro_modex_flip()` | `demos/starter_game/src/main.c` |
| Single-page scrolling | Apply scroll during VBlank, stream off-screen tiles, then restore/save/draw ahead of the raster | `demos/modex_demo/src/test_tilemap.c` |
| Explicit page flip | Keep tile and sprite state for both custom pages; restore, stream, save, draw, then present | `demos/modex_demo/src/demo_1942.c` |
| Hybrid page and split | Page-flip the upper field while Line Compare restarts a fixed lower region | `demos/modex_demo/src/parallax_demo.c` |

The Mode X tilemap API is `retro/modex_tilemap.h`. Horizontal games normally
use the 168-byte mirrored layout; vertical games use the 256-byte interleaved
layout. See [Mode X Scrolling](MODE_X_SCROLLING.md).

Sprites can use explicit masks, COLOR0 transparency, or a fully opaque
contract. The sprite batch groups background and draw work to reduce VGA mode
and plane switches. Composite actors build larger animated objects from
optimized 16x16 parts.

## Asset Flow

Authoring data is converted before the DOS build:

1. `tools/png2modex.py` converts indexed artwork into tile, COLOR0, masked, or
	mirrored sprite files and a 6-bit VGA palette.
2. `retro/file_loader.h` loads raw files and uploads supported packed assets.
3. `retro/sprite_load.h` converts planar COLOR0 pixels into the plane-major RAM
	layout used by page-flipped sprite batches.
4. `retro/vram_assets.h` and `retro/vram_cache.h` allocate cache and background
	regions within a game-owned VRAM plan.
5. Tilemap and sprite blitters consume offsets whose storage format matches the
	chosen layout.

Equal byte counts do not imply compatible formats. A 256-byte row-major tile
and a 256-byte plane-major COLOR0 sprite require different upload paths.

## Gameplay Layer

The gameplay modules use caller-owned static state and avoid per-frame
allocation:

- `retro/camera.h`: follow modes, bounds, shake, and auto-scroll.
- `retro/collision.h`: spatial broad phase, AABB tests, tile response, and
  movement helpers.
- `retro/entity.h`: health, damage, death, respawn, and lifecycle state.
- `retro/actor.h` and `retro/composite_actor.h`: visibility and multipart
  render state.
- `retro/projectile.h` and `retro/bullet_pattern.h`: fixed-capacity projectile
  pools and patterns.
- `retro/path.h` and `retro/spawn.h`: keyframed motion and camera-triggered
  activation.
- `retro/level.h` and `retro/powerup.h`: goals, progression, pickups, and timed
  effects.

World simulation should run before the frame's rendering addresses and actions
are prepared.

## Palette, Text, and HUD

`retro/palette.h` owns the 768-byte working palette, bank allocation, cycling,
fades, and flashes. Palette updates belong in VBlank.

Fonts use VGA Write Mode 3 for transparent text. Fixed HUDs and parallax bands
use Line Compare and explicit VRAM regions; they are part of the owning game's
layout rather than a universal overlay page.

## Audio

The engine has two hardware output families:

- RAD and A2M music drive OPL2/OPL3 FM synthesis.
- MOD music and registered sound effects use Sound Blaster DMA and IRQs.

SFX-only Sound Blaster playback still requires the mixer to be started with
`retro_mod_play_sfx_only()`. Every audio backend has an explicit unload and
shutdown path; follow [Audio System](AUDIO_SYSTEM.md) for ownership order.

## DOS Constraints

1. Keep examples and game code C89-compatible unless the toolchain settings
	explicitly permit an extension.
2. Keep individual code and data segments below 64 KB.
3. Use far pointers for data that can cross a large-model segment boundary.
4. Prefer fixed-capacity pools and static arrays to runtime allocation.
5. Restore keyboard, timer, DMA, IRQ, OPL, and video state on every exit path.
6. Treat VGA register state as shared mutable state; low-level helpers must
	leave the documented write mode and plane selection behind.

## Source of Truth

Public headers in `engine/include/retro/` define callable APIs. A working demo
defines the frame order and local VRAM constants for its architecture. Design
documents explain the constraints, but they do not override either source.

Continue with the [Game Authoring Guide](GAME_AUTHORING_GUIDE.md),
[Mode X Game Loop](MODEX_GAME_LOOP.md), and [Demo Guide](DEMO_GUIDE.md).
