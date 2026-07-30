# VRAM Asset Manager

## Overview

The VRAM Asset Manager plans non-overlapping VRAM addresses for tiles, sprites,
and background scratch buffers. The current allocator is linear: validate the
asset set before loading it, upload assets during initialization, and call
`retro_vram_assets_reset()` before replacing the complete level asset set.

## Key Features

- **Multiple asset sizes**: 4×4, 8×8, and 16×16 pixels
- **Tile-sheets and sprite-sheets**: Named groups with calculated VRAM offsets
- **Capacity validation**: Check a complete sheet registry before uploading
- **Reference tracking**: Detect sheets already registered with the manager
- **Scratch allocation**: Reserve aligned or precise background-save slots
- **Dual storage modes**: Packed (horizontal scroll) and strided (vertical scroll)

`retro_vram_assets_unload_sheet()` and `retro_vram_assets_evict_sheet()` update
sheet state, but they do not move the region allocation pointers. They do not
make room for another sheet. Automatic LRU eviction, compaction, and automatic
loading of a new level's sheets are not implemented.

## Architecture

### VRAM Cache Region

In vertical scroll mode (stride 256), the VRAM layout is:

```
Column:  0                95  96                                    255
         ├─────────────────┼───────────────────────────────────────────┤
         │  Visible Area   │            Cache Region                   │
         │    (screen)     │  ┌──────────┬───────────┬───────────┐    │
         │                 │  │  Tiles   │  Sprites  │  Scratch  │    │
         │                 │  │  (40%)   │   (40%)   │   (20%)   │    │
         │                 │  └──────────┴───────────┴───────────┘    │
         └─────────────────┴───────────────────────────────────────────┘

256 rows × 256 columns = 64KB exactly (natural VGA wrap)
```

### Storage Modes

**Strided Mode** (vertical scroll):
- Each row of an asset is stored at `stride` byte intervals
- Column width determines horizontal spacing
- 16×16 tiles = 4 bytes wide, 16 rows at stride 256

**Packed Mode** (horizontal scroll):
- Assets use the spacing returned by the manager's size helpers
- Use the owning horizontal demo's uploader and blitter for the selected format

## Manager Allocation Reference

| Size   | Pixels | Mask    | Tile     | Sprite   | Mirrored | Scratch  |
|--------|--------|---------|----------|----------|----------|----------|
| 4×4    | 16     | 2 bytes | 16 bytes | 18 bytes | 20 bytes | 4 bytes  |
| 8×8    | 64     | 8 bytes | 64 bytes | 72 bytes | 80 bytes | 16 bytes |
| 16×16  | 256    | 32 bytes| 256 bytes| 288 bytes| 320 bytes| 64 bytes |

**Size Formulas:**
- **Mask** = pixels ÷ 8 (1 bit per pixel for nibble-aligned addressing)
- **Tile** = pixel_data only
- **Sprite** = pixel_data + mask (+12.5% overhead for 16×16)
- **Mirrored** = pixel_data + normal_mask + flipped_mask (+25% overhead)
- **Scratch** = pixels ÷ 4 (all planes saved via Write Mode 1)

These values are allocation sizes used by the manager. They are not universal
disk-record formats. In particular, the production 16x16 Mode X tile and
COLOR0 file formats are 256-byte records, while the masked strided uploader
accepts raw `uint8_t sprite[16][16]` pixels and creates its cache mask.

In strided mode, a 16x16 tile occupies 4 cache columns and a masked 16x16
sprite occupies 20 cache columns. Their rows are separated by the configured
screen stride.

## Mirrored Sprites

The asset manager declares `VRAM_ASSET_SPRITE_MIRROR` and
`retro_vram_assets_get_mirror_offset()`, but that storage path is not used by
the production demos. Do not base a new game on its shared-pixel/two-mask
layout yet.

The verified page-flipped demos keep complete COLOR0 sprite pixels in RAM and
precompute the opposite direction once during loading. For a 32x32 sprite made
from four 16x16 quadrants:

```c
#include <retro/sprite_load.h>

static uint8_t RETRO_FAR player_right[4][256];
static uint8_t RETRO_FAR player_left[4][256];

/* Convert disk-planar pixels to the renderer's plane-major RAM layout. */
retro_sprite_planar_to_strided(source_pixels,
                               (uint8_t RETRO_FAR *)player_right,
                               4U * 256U,
                               0);

/* Mirror once, not in the frame loop. */
retro_sprite_mirror_32x32((const uint8_t RETRO_FAR *)player_right,
                          (uint8_t RETRO_FAR *)player_left);
```

Select `player_left` or `player_right` when adding the four quadrants to the
RAM COLOR0 batch. See `demos/modex_demo/src/demo_1942.c` and
`demos/modex_demo/src/shmup_pageflip.c` for complete loading and rendering
examples. The aligned single-sprite VRAM path also provides
`modex_sprite_blit_aligned_mirror()`, as demonstrated by
`demos/modex_demo/src/test_tilemap.c`.

## API Usage

### Initialization

```c
#include "retro/vram_assets.h"

vram_assets_t assets;

/* Initialize for the stride-256 vertical scroll layout. */
retro_vram_assets_init(&assets,
    VRAM_MODE_STRIDED,  /* Storage mode */
    256,                /* Screen stride */
    96,                 /* Cache start column */
    256);               /* Cache end column */

/* 48 + 80 + 32 = the 160 cache columns from 96 through 255. */
retro_vram_assets_configure_regions(&assets,
    48,   /* 12 allocation-only 16x16 tiles */
    80,   /* 4 masked 16x16 sprites */
    32);  /* Background-save scratch */
```

### Defining Allocation-Only Sheets

Use `data = NULL` when the renderer-specific source format matters. The manager
then reserves addresses without interpreting or advancing through source
records. Upload each asset with the routine that owns its actual format.

```c
static const vram_sheet_def_t level1_tiles = {
    .name = "level1_tiles",
    .type = VRAM_ASSET_TILE,
    .size = VRAM_SIZE_16x16,
    .count = 12,
    .data = NULL,
    .transparent = 0,
    .level_mask = 0xFF,
    .assets = NULL
};

static const vram_sheet_def_t enemy_sprites = {
    .name = "enemies",
    .type = VRAM_ASSET_SPRITE,
    .size = VRAM_SIZE_16x16,
    .count = 4,
    .data = NULL,
    .transparent = 0,
    .level_mask = 0xFF,
    .assets = NULL
};

static const vram_sheet_def_t *level_sheets[] = {
    &level1_tiles,
    &enemy_sprites,
    NULL
};
```

### Loading and Using Assets

```c
const vram_sheet_def_t *error_sheet;
uint16_t required;
uint16_t available;
uint16_t tile_offset;
uint16_t enemy_offset;
int16_t tile_base;
int16_t sprite_base;
vram_error_t err;
uint8_t i;

err = retro_vram_assets_validate_sheets(&assets, level_sheets,
                                         &error_sheet,
                                         &required, &available);
if (err != VRAM_OK) {
    /* Report error_sheet->name, required, and available before entering Mode X. */
    return 1;
}

tile_base = retro_vram_assets_load_sheet(&assets, &level1_tiles);
sprite_base = retro_vram_assets_load_sheet(&assets, &enemy_sprites);
if (tile_base < 0 || sprite_base < 0) {
    return 1;
}

/* Raw sources are row-major pixels: [asset][row][column]. */
for (i = 0; i < level1_tiles.count; i++) {
    tile_offset = retro_vram_assets_get_offset(&assets, &level1_tiles, i);
    retro_modex_tilemap_upload_tile_vram(&tilemap, tile_offset,
                                          level1_tile_data[i]);
}

for (i = 0; i < enemy_sprites.count; i++) {
    enemy_offset = retro_vram_assets_get_offset(&assets, &enemy_sprites, i);
    modex_upload_sprite_16x16_strided(enemy_offset,
                                      enemy_sprite_data[i],
                                      0, SCREEN_STRIDE);
}

/* Configure tilemap.tile_offsets from the tile offsets when logical indices
 * are not laid out at tile_cache_addr + index * tile_stride. */
```

This is the pattern used by `demos/modex_demo/src/shmup_demo2.c`: the manager
owns address allocation and the Mode X uploaders own pixel conversion. Do not
pass 64-byte tile records or 320-byte masked-blitter records directly to
`retro_vram_assets_load_sheet()`.

### Scratch Buffer Allocation

```c
/* Allocate scratch for sprite background save */
uint16_t scratch = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);

/* Use for save/restore */
modex_save_bg_aligned(sprite_vram, scratch, SCREEN_STRIDE);
/* ... draw sprite ... */
modex_restore_bg_aligned(sprite_vram, scratch, SCREEN_STRIDE);

/* Reset all scratch at frame start (optional) */
retro_vram_assets_reset_scratch(&assets);
```

### Level Transitions

`retro_vram_assets_on_level_change()` can mark already loaded sheets as no
longer loaded. It does not discover or upload the incoming level's sheets, and
the released records do not reclaim allocation space. For a different level
asset set, stop rendering from the old cache, call
`retro_vram_assets_reset()`, validate the new registry, load its allocation-only
sheets, and explicitly upload the new assets.

## Integration with Existing Systems

### With modex_tilemap

```c
uint16_t tile_offsets[TILE_COUNT];
uint8_t i;

for (i = 0; i < TILE_COUNT; i++) {
    tile_offsets[i] = retro_vram_assets_get_offset(&assets, &level1_tiles, i);
}

config.tile_cache_addr = tile_offsets[0];
config.tile_stride = 4;
config.tile_offsets = tile_offsets;
```

Set the remaining `retro_modex_tilemap_config_t` fields from the selected
scroll layout before calling `retro_modex_tilemap_init()`. The optional
`tile_offsets` table is the supported bridge between logical tile indices and
manager-allocated VRAM addresses.

### With projectile_pool

```c
retro_projectile_pool_config_t projectile_config;

memset(&projectile_config, 0, sizeof(projectile_config));
projectile_config.capacity = MAX_BULLETS;
projectile_config.scratch_base = bullet_scratch_base;
projectile_config.sprite_cache = bullet_cache;
projectile_config.sprite_stride = 20;
projectile_config.screen_stride = SCREEN_STRIDE;
projectile_config.sprite_width = 16;
projectile_config.sprite_height = 16;
projectile_config.despawn_margin = 32;
projectile_config.strided_mode = 1;
projectile_config.src_stride = SCREEN_STRIDE;

if (retro_projectile_pool_init(&pool, &projectile_config) != 0) {
    return 1;
}
```

The projectile pool expects one scratch address per slot at a fixed spacing.
Reserve those slots as a contiguous layout or maintain per-projectile render
state, as the owning demo does; a single manager scratch allocation is not a
complete projectile-pool setup.

## Memory Budget Planning

Example for a shmup with 160 cache columns (cols 96-255):

| Asset Type | Columns | Capacity | Notes |
|------------|---------|----------|-------|
| Background tiles | 48 cols | 12 tiles | 4 bytes/tile × 12 = 48 cols |
| Enemy sprites | 80 cols | 4 sprites | 20 bytes/sprite × 4 = 80 cols |
| Bullet sprites | 20 cols | 4 sprites | 5 bytes/sprite × 4 (8×8 size) |
| Scratch | 12 cols | 3 slots | 4 bytes/slot × 3 = 12 cols |

When a level needs a different cache set, rebuild the allocation from the
region bases:

```c
retro_vram_assets_reset(&assets);
/* Validate, allocate, and explicitly upload the complete next asset set. */
```

Do this during a loading transition while no renderer can reference the old
offsets. Unloading or evicting individual sheets alone does not reclaim their
space in the current bump allocator.

## Future Enhancements

1. **Automatic LRU eviction**: When `load_sheet` fails due to space, automatically evict least-recently-used sheets and reclaim their regions
2. **Defragmentation**: Compact VRAM when fragmentation occurs after many load/unload cycles
3. **Async loading**: Queue sheet loads for next VBLANK to avoid mid-frame stalls
4. **Compression**: Support RLE or other compression for sheet data
5. **Hot-reloading**: Debug feature to reload sheets from disk without restart
