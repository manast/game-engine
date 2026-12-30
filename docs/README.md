# Retro Game Engine Documentation

This directory contains the user and architecture documentation for the Retro
Game Engine. Start with the [Game Authoring Guide](GAME_AUTHORING_GUIDE.md) if
you are building a game. The remaining documents explain individual systems
and the hardware contracts behind them.

## Start Here

| Goal | Read |
|------|------|
| Build and run the starter | [Quick Start](QUICK_START.md) |
| Build your first complete game | [Game Authoring Guide](GAME_AUTHORING_GUIDE.md) |
| Understand the engine at a glance | [Architecture](ARCHITECTURE.md) |
| Pick a working demo as a base | [Demo Guide](DEMO_GUIDE.md) |
| Convert and load game assets | [VRAM Assets](VRAM_ASSETS.md) and [Test Assets](TEST_ASSETS.md) |
| Diagnose a rendering problem | [Render Pipeline](RENDER_PIPELINE.md) and [Scanline Pipeline](SCANLINE_PIPELINE.md) |

## Choose a Rendering Architecture

Rendering architecture is selected per game or per demo. The engine supports
single-page raster-aware rendering, full page flipping, and hybrid layouts.
Do not mix their frame-order or VRAM assumptions without designing a new
layout.

| Game style | Recommended reference | Supporting documentation |
|------------|-----------------------|--------------------------|
| Horizontal platformer | `demos/modex_demo/src/test_tilemap.c` | [Mode X Architecture](MODEX_ARCHITECTURE.md), [Mode X Game Loop](MODEX_GAME_LOOP.md) |
| Vertical shooter | `demos/modex_demo/src/shmup_demo2.c` | [Mode X Scrolling](MODE_X_SCROLLING.md), [VRAM Cache](VRAM_CACHE.md) |
| Page-flipped shooter | `demos/modex_demo/src/demo_1942.c` | [Render Pipeline](RENDER_PIPELINE.md), [Sprite Batch](SPRITE_BATCH.md) |
| Top-down 2.5D RPG | `demos/modex_demo/src/topdown_depth.c` | [Top-Down 2.5D Depth](DEPTH_SCENE.md), [Level System](LEVEL_SYSTEM.md) |
| Hybrid parallax game | `demos/modex_demo/src/parallax_demo.c` | [Parallax Demo](PARALLAX_DEMO.md), [Band Scroller](MODEX_BAND_SCROLLER.md) |
| Minimal sprite experiment | `demos/sprite_demo/src/main_minimal.c` | [Sprite Blitting](MODEX_SPRITE_BLITTING.md) |

## Build a Game by System

### World and Movement

- [Camera System](CAMERA_SYSTEM.md) - follow modes, bounds, shake, and auto-scroll
- [Collision System](COLLISION_SYSTEM.md) - broad phase, AABB, tiles, and movement response
- [Entity System](ENTITY_SYSTEM.md) - lifecycle, health, death, and respawn
- [NPC System](NPC_SYSTEM.md) - fixed-memory behavior, interaction services, and action events
- [Path System](PATH_SYSTEM.md) - keyframed movement
- [Spawn System](SPAWN_SYSTEM.md) - camera-triggered enemy spawning
- [Level System](LEVEL_SYSTEM.md) - goals, room ownership, completion, and progression
- [Power-up System](POWERUP_SYSTEM.md) - pickups and timed or stacked effects

### Graphics

- [Mode X Architecture](MODEX_ARCHITECTURE.md) - scrolling modes and VRAM organization
- [Mode X Game Loop](MODEX_GAME_LOOP.md) - frame ordering and timing
- [Sprite Blitting](MODEX_SPRITE_BLITTING.md) - aligned and precise sprite paths
- [Sprite Cache Architecture](SPRITE_CACHE_ARCHITECTURE.md) - plane-zero cache organization
- [Sprite Batch](SPRITE_BATCH.md) - batched restore, save, and draw operations
- [Top-Down 2.5D Depth](DEPTH_SCENE.md) - persistent painter order and RPG rooms
- [Composite Actor System](COMPOSITE_ACTOR_SYSTEM.md) - multi-part actors and animation
- [VRAM Assets](VRAM_ASSETS.md) - sheets, allocation, and level ownership
- [VRAM Cache](VRAM_CACHE.md) - packed and strided allocators
- [Mode X Cache Manager](MODEX_CACHE_SYSTEM.md) - automatic 16x16 sprite and scratch spacing
- [Palette System](PALETTE_SYSTEM.md) - loading, cycling, fades, and flashes
- [Band Scroller](MODEX_BAND_SCROLLER.md) - reusable split-screen parallax bands

### Sound and Music

- [Audio System](AUDIO_SYSTEM.md) - output architecture and integration
- [RAD Player](RAD_PLAYER.md) - Reality Adlib Tracker music
- [A2M Player](A2M_PLAYER.md) - Adlib Tracker II modules
- [MOD Player](MOD_PLAYER.md) - Native GUS or Sound Blaster MOD playback, plus SB effects

### Pipeline Design and Performance

- [Render Pipeline](RENDER_PIPELINE.md) - page-flipped frame ownership
- [Scanline Pipeline](SCANLINE_PIPELINE.md) - raster-aware single-page rendering
- [Sprite Batch](SPRITE_BATCH.md) - minimizing VGA register switches
- [Dual Scrolling Summary](DUAL_SCROLLING_SUMMARY.md) - horizontal versus vertical layouts
- [Mode X Design](MODE-X-DESIGN.md) - lower-level design background

## Legacy and Compatibility References

- [Legacy Mode X Scrolling Filename](MODE-X-SCROLLING.md) redirects old links
   to the current production guide.
- [Mode 0Dh Tilemap Quick Reference](TILEMAP_QUICK_REFERENCE.md) documents the
   usable horizontal path and the incomplete vertical path.
- [Mode 0Dh Tilemap Implementation](TILEMAP_IMPLEMENTATION_GUIDE.md) records
   source-level contract mismatches for maintainers extending that subsystem.

## Reference Demos

| Build target | Output | Purpose |
|--------------|--------|---------|
| `./build.sh sprite` | `build/bin/sprite_demo.exe` | Basic sprite rendering |
| `./build.sh tile` | `build/bin/tile_demo.exe` | Tilemap fundamentals |
| `./build.sh shmup2` | `build/bin/shmup2.exe` | Vertical scrolling architecture |
| `./build.sh pageflip` | `build/bin/pageflip.exe` | Page-flip ownership and rendering |
| `./build.sh demo1942` | `build/bin/demo1942.exe` | Complete page-flipped shooter slice |
| `./build.sh rpg` | `build/bin/rpgdepth.exe` | Top-down depth, room transitions, and occlusion |
| `./build.sh parallax` | `build/bin/parallax.exe` | Hybrid page flip, split bands, and HUD |
| `./build.sh bench` | `build/bin/batchbm.exe` | Sprite-batch validation and timing |

Use `./build.sh tests` for the host-side test suite. DOS executables should be
run in DOSBox-X, DOSBox, or on compatible hardware.

## Hardware Rules That Apply Everywhere

1. Apply CRTC scroll changes during vertical blanking.
2. Treat VRAM addresses as offsets in one 64 KB address space shared by four
   VGA planes.
3. Keep source formats explicit: masked, color-zero transparent, and opaque
   sprite data are not interchangeable.
4. Preserve independent sprite background state for each rendered page.
5. Recalculate the complete VRAM layout before changing stride, page count,
   split position, cache placement, or scratch ownership.
6. Budget both code and data segments below 64 KB for 16-bit DOS builds.

## Documentation Conventions

- Public headers live in `engine/include/retro/` and are the API authority.
- Working demos show the required call order for a rendering architecture.
- Architecture documents explain constraints and tradeoffs, but a demo's local
  VRAM constants remain authoritative for that demo.
- Commands are run from the repository root unless a document says otherwise.
