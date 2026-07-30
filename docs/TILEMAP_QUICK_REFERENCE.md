# Mode 0Dh Tilemap Quick Reference

## Scope

This page covers `retro/tilemap.h`, the legacy 320x200x16 VGA Mode 0Dh
tilemap subsystem. It does not describe the 256-color Mode X tilemap in
`retro/modex_tilemap.h`.

For a new game, use [Mode X Scrolling](MODE_X_SCROLLING.md) and a working demo:

| Game style | Reference |
|------------|-----------|
| Horizontal platformer | `demos/modex_demo/src/test_tilemap.c` |
| Vertical shooter | `demos/modex_demo/src/shmup_demo2.c` |
| Page-flipped shooter | `demos/modex_demo/src/demo_1942.c` |

## Current Status

The public Mode 0Dh API is built into the engine, but only its horizontal
render path is complete.

| Path | Status | Source-backed detail |
|------|--------|----------------------|
| Horizontal | Implemented | `tilemap_fill_buffer()` and `tilemap_update_scroll()` are active |
| Vertical | Incomplete | `retro_tilemap_draw_full()` and `retro_tilemap_update()` leave the vertical branches unimplemented |
| Auto-selection | Unsafe for tall maps | `retro_tilemap_validate()` can recommend vertical mode even though rendering is incomplete |

Do not ship a Mode 0Dh vertical scroller through this API without implementing
and testing those missing branches. The older stride-80 vertical descriptions
were design notes, not a working production contract.

## Horizontal Contract

The implementation in `engine/src/tilemap/` currently uses:

- 16x16 opaque tiles;
- 128-byte planar source data per tile;
- an 84-byte scanline stride;
- 42 primary bytes plus a 42-byte mirror;
- a default tile cache at `0xF000`;
- 21 buffered columns and 14 buffered rows;
- CRTC and Pel Pan updates through `retro_tilemap_apply_scroll()`.

Some comments in `retro/tilemap.h` still say the horizontal stride is 42
bytes. Treat `retro_tilemap_get_stride()` and the initialized instance as the
runtime authority; the current implementation initializes 84 bytes.

## Minimal Horizontal Lifecycle

```c
#include <string.h>
#include <retro/tilemap.h>
#include <retro/vga.h>

retro_tilemap_config_t config;
retro_tilemap_t *tilemap;
retro_tilemap_error_t error;

memset(&config, 0, sizeof(config));
config.map_width = map_width;
config.map_height = map_height;
config.tile_size = 16;
config.tile_cache_size = tile_count;
config.tile_data = planar_tiles;
config.map_data = map_data;

tilemap = NULL;
error = retro_tilemap_create(&config, &tilemap);
if (error != RETRO_TILEMAP_OK ||
    retro_tilemap_get_mode(tilemap) != RETRO_SCROLL_MODE_HORIZONTAL) {
    retro_tilemap_destroy(tilemap);
    tilemap = NULL;
}

if (tilemap != NULL) {
    retro_tilemap_draw_full(tilemap);
}
```

Frame order:

```c
retro_tilemap_set_scroll(tilemap, camera_x, camera_y);
retro_tilemap_update(tilemap);

retro_vga_wait_vsync();
retro_tilemap_apply_scroll(tilemap);
```

`retro_tilemap_update()` performs tile drawing before the VBlank wait in this
legacy subsystem. Keep display-register changes inside the synchronized apply
step.

## Tile Data

`retro_tilemap_create()` and `retro_tilemap_upload_tile()` expect 128-byte
planar tiles:

```text
plane 0: 32 bytes
plane 1: 32 bytes
plane 2: 32 bytes
plane 3: 32 bytes
```

Each plane contains two bytes per row for 16 rows. Use
`retro_tilemap_convert_tile()` to convert one 16x16 chunky, row-major tile with
color indexes 0-15.

## Queries and Cleanup

```c
mode = retro_tilemap_get_mode(tilemap);
stride = retro_tilemap_get_stride(tilemap);
cache_base = retro_tilemap_get_cache_offset(tilemap);
cache_capacity = retro_tilemap_get_cache_capacity(tilemap);

retro_tilemap_destroy(tilemap);
```

The tilemap allocates its state with `malloc()`, so always call
`retro_tilemap_destroy()` after a successful create.

See [Mode 0Dh Tilemap Implementation](TILEMAP_IMPLEMENTATION_GUIDE.md) for the
known mismatches that must be resolved before extending this subsystem.
