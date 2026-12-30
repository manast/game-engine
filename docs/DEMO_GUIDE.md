# Demo Guide

Use this catalog to choose a source reference. For a complete creation workflow,
start with the [Game Authoring Guide](GAME_AUTHORING_GUIDE.md). Commands below
run from the repository root and write DOS executables to `build/bin/`.

## Choose a Game Base

These demos own coherent rendering architectures. Copy the closest one and keep
its frame order and VRAM ownership intact while replacing one system at a time.

| Goal | Build and output | Source authority | What to preserve |
|------|------------------|------------------|------------------|
| First static game | `./build.sh starter` -> `starter.exe` | [starter main](../demos/starter_game/src/main.c) | Manual keyboard/video ownership, draw hidden page, then flip |
| Horizontal scrolling game | `wmake -f demos/modex_demo/makefile tilemap` -> `tiletst.exe` | [tilemap test](../demos/modex_demo/src/test_tilemap.c) | 168-byte mirrored stride, VBlank/apply/stream order, actor commits |
| Vertical single-page shooter | `./build.sh shmup2` -> `shmup2.exe` | [shmup2](../demos/modex_demo/src/shmup_demo2.c) | 256-byte stride, natural 64 KB wrap, interleaved cache columns |
| Page-flipped shooter | `./build.sh pageflip` -> `pageflip.exe` | [page-flip shooter](../demos/modex_demo/src/shmup_pageflip.c) | Hidden-page tile streaming and independent per-page sprite state |
| Complete action slice | `./build.sh demo1942` -> `demo1942.exe` | [1942 demo](../demos/modex_demo/src/demo_1942.c) | Page-flip pipeline, cache ownership, collision, power-ups, SFX |
| Top-down 2.5D RPG | `./build.sh rpg` -> `rpgdepth.exe` | [top-down depth demo](../demos/modex_demo/src/topdown_depth.c) | Feet-based painter order, level-owned rooms, NPC behavior/service tour, page state |
| Hybrid parallax game | `./build.sh parallax` -> `parallax.exe` | [parallax demo](../demos/modex_demo/src/parallax_demo.c) | Upper page flip, fixed Line Compare region, band update during retrace |

`retro_modex_init()` gives the starter its standard two-page 80-byte-stride
layout. The scrolling and hybrid references use custom layouts and usually call
`retro_modex_init_ex()` plus their owning tilemap, page-flip, cache, or split
APIs. Do not replace one initializer with the other without recalculating the
whole VRAM map.

## Rendering References

| Demo | Build | Use it to study |
|------|-------|-----------------|
| Minimal page flip | `./build.sh pflip` -> `pflip.exe` | Two-page background save/restore with one moving masked sprite |
| Frame manager | `wmake -f demos/modex_demo/makefile frame` -> `framedmo.exe` | Coordinating scroll and actor frame state |
| File loader | `./build.sh filetest` -> `filetst.exe` | Tile, COLOR0 sprite, and palette files loaded into packed VRAM |
| Tilemap scroll files | `./build.sh tilescrl` -> `tilescrl.exe` | File-backed scrolling tile assets |
| Sprite demo | `./build.sh sprite` -> `sprite_demo.exe` | Sprite-sheet and cache experiments |
| Tile demo | `./build.sh tile` -> `tile_demo.exe` | Legacy tile and 64 KB address experiments |
| Font demo | `wmake -f demos/font_demo/makefile` -> `font_demo.exe` | Overlay background ownership and text over a tilemap |
| Blit smoke test | `wmake -f demos/blit_smoketest/makefile` -> `blit_smoketest.exe` | Isolated masked ASM blitter validation |

The sprite, tile, font, and older scroll demos are focused rendering references,
not canonical input-loop templates. Several use `kbhit()` or `getch()` for a
small test harness. Real-time games should use `retro_keyboard_init()`, one
`retro_keyboard_update()` per frame, and `retro_key_down()` or
`retro_key_pressed()`.

## Gameplay References

| System | Source or build | Relevant documentation |
|--------|-----------------|------------------------|
| Camera, entities, and horizontal actors | [tilemap test](../demos/modex_demo/src/test_tilemap.c) | [Camera](CAMERA_SYSTEM.md), [Entity](ENTITY_SYSTEM.md) |
| Vertical shooter integration | [shmup2](../demos/modex_demo/src/shmup_demo2.c) | [Collision](COLLISION_SYSTEM.md), [Spawn](SPAWN_SYSTEM.md) |
| Paths | `./build.sh pathtest` -> `pathtst.exe` | [Path System](PATH_SYSTEM.md) |
| Page-aware bullets and enemies | [1942 demo](../demos/modex_demo/src/demo_1942.c) | [Render Pipeline](RENDER_PIPELINE.md), [Sprite Batch](SPRITE_BATCH.md) |
| RPG rooms, Y occlusion, and NPC services | [top-down depth demo](../demos/modex_demo/src/topdown_depth.c) | [Top-Down 2.5D Depth](DEPTH_SCENE.md), [NPC System](NPC_SYSTEM.md), [Level System](LEVEL_SYSTEM.md) |
| Power-ups and shooter collision | [1942 demo](../demos/modex_demo/src/demo_1942.c) | [Power-up System](POWERUP_SYSTEM.md) |
| Fixed HUD and lower parallax bands | [parallax demo](../demos/modex_demo/src/parallax_demo.c) | [Parallax Demo](PARALLAX_DEMO.md), [Band Scroller](MODEX_BAND_SCROLLER.md) |

Most gameplay managers are static pools. Exercise their full configured
capacities in DOS before release; a correct average frame can still miss a
worst-case segment or raster budget.

## Audio References

| Format | Build and output | Controls and purpose |
|--------|------------------|----------------------|
| RAD OPL music | `wmake -f demos/rad_demo/makefile` -> `radtest.exe` | Load a `.RAD` file; test pause, loop, position, and volume |
| A2M OPL music | `wmake -f demos/a2m_demo/makefile` -> `a2mtest.exe` | Load an `.A2M` file; test player and loader behavior |
| Sound Blaster SFX | `./build.sh demo1942` -> `demo1942.exe` | Registered PCM effects through the MOD subsystem's SFX-only mode |
| Sound Blaster MOD playback | `./build.sh sbdemo` -> `sbdemo.exe` | Forced SB DMA playback, selectable quality/stereo, channel meters, and overrun diagnostics |
| Native GUS MOD playback | `./build.sh gusdemo` -> `gusdemo.exe` | Forced GF1 playback, hardware voices, channel meters, and timer diagnostics |
| MOD validation | `./build.sh modtest` -> `modtest.exe` | GUS/SB selection, tracker behavior, DMA, and interrupt lifecycle |

Audio files are supplied as command-line arguments or copied beside the player
as described in [RAD Player](RAD_PLAYER.md), [A2M Player](A2M_PLAYER.md), and
[MOD Player](MOD_PLAYER.md).

## Benchmarks and Tests

| Command | Output | Purpose |
|---------|--------|---------|
| `./build.sh tests` | Host test executables | Pure C behavior: collision, paths, spawning, caches, render state |
| `./build.sh bench` | `benchmark.exe`, `benchvram.exe`, `benchmin.exe`, `batchbm.exe` | DOS timing and sprite-batch validation |
| `./build.sh filetest` | `filetst.exe` | Disk format and VRAM upload smoke test |
| `wmake -f demos/blit_smoketest/makefile` | `blit_smoketest.exe` | Minimal hardware blit isolation |

Host tests cannot observe VGA latches, Map Mask state, retrace deadlines, DMA,
interrupt restoration, or 16-bit link limits. Always link and run the affected
DOS program.

## Running a Demo

For demos with no external files, mount the binary directory:

```bash
dosbox-x -c "mount c build/bin" -c "c:" -c "starter.exe"
```

For a game with assets, stage a release-like directory and mount that directory
as C so paths such as `ASSETS\\GAME.PAL` resolve exactly as they will when
shipped.

## Known Non-Reference

`demos/shmup_pack/` is an older integration experiment and its current target
has an unresolved linker symbol. Do not use it as a starting point. Use
[shmup2](../demos/modex_demo/src/shmup_demo2.c) for a single-page vertical game
or [1942](../demos/modex_demo/src/demo_1942.c) for a page-flipped shooter.

## Selection Rules

1. Pick the closest architecture, not merely the closest visual genre.
2. Copy its makefile, frame order, stride, and VRAM ownership together.
3. Replace procedural assets before changing cache geometry.
4. Add one gameplay manager at a time and rerun the DOS executable.
5. Move to a different architecture only after writing a complete replacement
   VRAM map and presentation contract.
