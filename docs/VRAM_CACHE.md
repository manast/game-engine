# VRAM Cache Allocator

This module provides a small, deterministic allocator for VRAM cache space. It eliminates manual cache math and prevents cache regions from overlapping the scroll buffer.

There are two modes:

## 1) Strided allocator (Vertical scroll mode)
Use this when the cache is stored in the right-side columns of each row (stride 256).

```c
#include <retro/vram_cache.h>

retro_vram_cache_t cache;
retro_vram_cache_init(&cache,
                      /* stride */ 256,
                      /* start_col */ 96,
                      /* end_col */ 256,
                      /* max_rows */ 256);

/* 16x16 COLOR0 sprite: 16 bytes wide, 16 rows */
uint16_t sprite = retro_vram_cache_alloc(&cache, 16, 16);

/* Per-plane scratch: 80 columns x 4 rows */
uint16_t scratch = retro_vram_cache_alloc(&cache, 80, 4);
```

Use `retro_vram_cache_init_region()` when rows at the top of VRAM are reserved
for a split-screen HUD or another fixed surface:

```c
retro_vram_cache_init_region(&cache,
                             /* stride */ 256,
                             /* start_col */ 0,
                             /* end_col */ 80,
                             /* start_row */ 32,
                             /* end_row */ 256);
```

`retro_vram_cache_reset()` returns this allocator to `start_row`, not row 0.

You can shrink or expand cache width by changing `start_col`/`end_col`.
For example, a 32-tile-wide buffer can leave a 512-byte cache window per row:

```c
retro_vram_cache_init(&cache,
                      /* stride */ 1024,
                      /* start_col */ 512,
                      /* end_col */ 1024,
                      /* max_rows */ 256);
```

Notes:
- Allocations never cross a row boundary.
- When there is not enough horizontal space, the allocator moves to the next shelf row.
- Row wrapping is only between allocations, never inside a single allocation.
- Sprite pixels and background scratch have independent storage policies.

### RAM-pixel sprite backgrounds

Prefer a `5 x 16` strided VRAM allocation for each sprite on each display page.
Although the sprite pixels remain in RAM, Write Mode 1 copies all four saved
background planes through those 80 VGA addresses. If the VRAM sideband cannot
hold the full pool, use the far-RAM fallback at 320 bytes per page.

The frame phases are:

1. Restore any far-RAM fallback backgrounds in Write Mode 0.
2. Enter Write Mode 1 and restore VRAM backgrounds.
3. Stream tiles, then save new VRAM backgrounds in the same mode session.
4. Return to Write Mode 0 and save any far-RAM fallback backgrounds.
5. Draw RAM sprite pixels with plane batching.

Use `retro_pageflip_sprite_t` for single sprites or RAM-backed composite parts
Initialize VRAM slots with `retro_pageflip_sprite_init_vram()` or
`retro_composite_set_part_ram_vram_bg()`.

The DOS batch benchmark validates aligned and precise transfers on all four
planes. In DOSBox-X, VRAM scratch measured about 1.7x faster for aligned spans
and 2.0x faster for mixed arbitrary-X spans than the far-RAM transfer backend.

### Animated tile strips

Full 16x16 frames are most compact side-by-side in an interleaved cache. Four
frames require `16` byte columns by `16` rows:

```c
uint16_t strip = retro_vram_cache_alloc(&cache, 4 * 4, 16);

for (frame = 0; frame < 4; frame++) {
    retro_modex_tilemap_upload_tile_vram(
        &tilemap, strip + frame * 4, ground_enemy_frames[frame]);
}

retro_modex_tilemap_add_tile_animation_strided(
    &tilemap, T_GROUND_TURRET, strip,
    4,                 /* frame count */
    4,                 /* byte stride between side-by-side frames */
    6, 0, 1);          /* ticks, initial frame, direction */
```

One-pixel vertical phases use a duplicated tile instead. Allocate `4` columns
by `32` rows, upload the same tile at rows 0 and 16, then call
`retro_modex_tilemap_add_tile_animation()`. Its frame stride is one screen row.

## 2) Packed allocator (Horizontal scroll mode)
Use this when the cache is a linear block at the end of VRAM (e.g., below the scroll buffer).

```c
#include <retro/vram_cache.h>

retro_vram_cache_packed_t cache;
retro_vram_cache_packed_init(&cache,
                             /* base */ 0xD200,
                             /* end */  0x10000);

uint16_t tile_cache = retro_vram_cache_packed_alloc(&cache, 12 * 64);  /* 12 tiles */
uint16_t sprite_cache = retro_vram_cache_packed_alloc(&cache, 2 * 320); /* 2 sprites */
uint16_t scratch = retro_vram_cache_packed_alloc(&cache, 16 * 64);      /* VRAM-backed bg slots */
```

## Tests
Run with:

```
./test.sh vram_cache
```

This suite covers reserved rows, reset behavior, row wrapping, capacity limits,
and packed allocator boundaries. Animated-tile cadence and strip addressing are
covered by:

```
./test.sh tile_animation
```
