# VRAM Asset Manager

## Overview

The VRAM Asset Manager is a flexible allocation system for managing tiles, sprites, and background scratch buffers in VGA VRAM. It's designed to handle games where the total assets exceed VRAM capacity by supporting dynamic loading/unloading during gameplay.

## Key Features

- **Multiple asset sizes**: 4×4, 8×8, and 16×16 pixels
- **Tile-sheets and sprite-sheets**: Batch upload/download of related assets
- **Level integration**: Automatic loading based on level transitions
- **Reference counting**: Safe unloading when assets are no longer needed
- **LRU eviction**: Automatic eviction of least-recently-used sheets when space is needed
- **Dual storage modes**: Packed (horizontal scroll) and strided (vertical scroll)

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
- Assets stored contiguously in memory
- 16×16 tiles = 64 bytes total (4 bytes × 16 rows)

## Asset Size Reference (Packed Mode)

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

*Strided mode: tiles/sprites occupy VRAM_WIDTH columns (1, 2, 4 for 4×4, 8×8, 16×16)*

## Mirrored Sprites

Sprites that need horizontal flipping (characters facing left/right, enemies) require **pre-mirrored mask data** because reversing bits within a byte is expensive at runtime.

### Why Pre-Mirroring the Mask

The sprite blitter reads pixel data and can reverse the read order for horizontal flipping. However, the mask bits within each byte cannot be cheaply reversed:

```
Normal mask byte:    10110100  (bits 7,5,4,2 are opaque)
Flipped mask byte:   00101101  (same pixels, reversed bit order)
```

Bit reversal requires either a lookup table or multi-instruction sequence per byte. For a 16×16 sprite with 32 mask bytes, this adds significant overhead per frame. Pre-computing both masks eliminates this cost.

### Mirrored Sprite Storage Format

Each mirrored sprite stores pixel data ONCE, with TWO mask sets:

```
16×16 Mirrored Sprite Layout (320 bytes total):
┌─────────────────────────────────────────────────────────────┐
│  Pixel Data (256 bytes)                                     │
│  [plane0: 64 bytes][plane1: 64 bytes][plane2][plane3]       │
├─────────────────────────────────────────────────────────────┤
│  Normal Mask (32 bytes) - for facing right                  │
│  [mask bytes 0-31, read left to right]                      │
├─────────────────────────────────────────────────────────────┤
│  Flipped Mask (32 bytes) - for facing left                  │
│  [mask bytes with bits reversed within each byte]           │
└─────────────────────────────────────────────────────────────┘

Overhead: +64 bytes (2 masks) vs +32 bytes (1 mask) = +32 bytes extra
         320 bytes vs 288 bytes = 11% larger than regular sprite
```

### How Flipping Works at Runtime

The blitter handles flipping through two mechanisms:

1. **Pixel data**: Read in reverse order (decrement source pointer instead of increment)
2. **Mask**: Use pre-computed flipped mask (eliminates bit reversal)

```c
/* Simplified flip logic in blitter */
if (flip_horizontal) {
    mask_ptr = sprite + 256 + 32;  /* flipped mask offset */
    pixel_ptr = sprite + 252;       /* start at last pixel column */
    pixel_delta = -4;               /* read backwards */
} else {
    mask_ptr = sprite + 256;        /* normal mask offset */
    pixel_ptr = sprite;             /* start at first column */
    pixel_delta = +4;               /* read forwards */
}
```

### Using Mirrored Sprites

```c
/* Define a mirrored sprite sheet */
static const uint8_t player_data[] = {
    /* 4 sprites × 320 bytes = 1280 bytes */
    /* Each sprite: [pixel_data(256)][normal_mask(32)][flipped_mask(32)] */
};

static const vram_sheet_def_t player_sheet = 
    VRAM_SPRITESHEET_MIRROR("player", VRAM_SIZE_16x16, 4, player_data, 0);

/* In game code */
int16_t base = retro_vram_assets_load_sheet(&assets, &player_sheet);

/* Get sprite data offset (same for both directions) */
uint16_t sprite_offset = retro_vram_assets_get_offset(&assets, &player_sheet, frame);

/* Get appropriate mask offset based on direction */
uint16_t mask_offset;
if (player.facing_right) {
    /* Normal mask at sprite + 256 (pixel data size) */
    mask_offset = sprite_offset + 256;
} else {
    /* Flipped mask at sprite + 288 (pixels + normal mask) */
    mask_offset = retro_vram_assets_get_mirror_offset(&assets, &player_sheet, frame);
}

/* Blit using selected mask */
modex_sprite_blit_flippable(dest_vram, sprite_offset, mask_offset, 
                             SCREEN_STRIDE, player.facing_right);
```

### VRAM Layout for Mirrored Sprites

In packed mode, mirrored sprites are stored contiguously:

```
Mirrored sprite 0: bytes 0-319
  [0-255]:   Pixel data (4 planes × 64 bytes)
  [256-287]: Normal mask (32 bytes)
  [288-319]: Flipped mask (32 bytes)

Mirrored sprite 1: bytes 320-639
  ... same layout ...

get_offset(sprite 0)        → returns base + 0 (pixel data start)
get_mirror_offset(sprite 0) → returns base + 288 (flipped mask)
get_offset(sprite 1)        → returns base + 320 (sprite 1 pixels)
get_mirror_offset(sprite 1) → returns base + 320 + 288 = base + 608
```

## API Usage

### Initialization

```c
#include "retro/vram_assets.h"

vram_assets_t assets;

/* Initialize for vertical scroll mode */
retro_vram_assets_init(&assets,
    VRAM_MODE_STRIDED,  /* Storage mode */
    256,                /* Screen stride */
    96,                 /* Cache start column */
    256);               /* Cache end column */

/* Optional: customize region split */
retro_vram_assets_configure_regions(&assets,
    64,   /* Tile columns (64 × 256 rows = 16KB) */
    80,   /* Sprite columns */
    16);  /* Scratch columns */
```

### Defining Sheets

```c
/* Tile sheet definition (compile-time) */
static const uint8_t level1_tile_data[] = {
    /* 64 tiles × 64 bytes each = 4KB */
    /* Each tile: [plane0_32B][plane1_32B][plane2_32B][plane3_32B] */
};

static const vram_sheet_def_t level1_tiles = 
    VRAM_TILESHEET("level1_tiles", VRAM_SIZE_16x16, 64, level1_tile_data);

/* Sprite sheet with transparency */
static const uint8_t enemy_sprite_data[] = {
    /* 8 sprites × 320 bytes each = 2560 bytes */
    /* Each sprite: [mask+pixels] interleaved format */
};

static const vram_sheet_def_t enemy_sprites = 
    VRAM_SPRITESHEET("enemies", VRAM_SIZE_16x16, 8, enemy_sprite_data, 0);
```

### Loading and Using Assets

```c
/* Load sheets at level start */
int16_t tile_base = retro_vram_assets_load_sheet(&assets, &level1_tiles);
int16_t sprite_base = retro_vram_assets_load_sheet(&assets, &enemy_sprites);

if (tile_base < 0 || sprite_base < 0) {
    /* Handle error: VRAM_ERR_NO_SPACE, VRAM_ERR_SHEET_FULL, etc. */
}

/* Get VRAM offset for a specific asset */
uint16_t tile_offset = retro_vram_assets_get_offset(&assets, &level1_tiles, 42);
uint16_t enemy_offset = retro_vram_assets_get_offset(&assets, &enemy_sprites, 3);

/* Use offsets with blitters */
modex_blit_tile_interleaved(dest, tile_offset, SCREEN_STRIDE);
modex_sprite_blit_aligned(dest, enemy_offset, SCREEN_STRIDE);
```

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

### Level-Based Loading

```c
/* Associate sheets with levels (using level_mask in definition) */
static vram_sheet_def_t level1_tiles = {
    .name = "level1_tiles",
    .type = VRAM_ASSET_TILE,
    .size = VRAM_SIZE_16x16,
    .count = 64,
    .data = level1_tile_data,
    .level_mask = 0x01  /* Level 0 only */
};

static vram_sheet_def_t boss_sprites = {
    .name = "boss",
    .type = VRAM_ASSET_SPRITE,
    .size = VRAM_SIZE_16x16,
    .count = 16,
    .data = boss_sprite_data,
    .level_mask = 0x06  /* Levels 1 and 2 */
};

/* On level transition */
void on_level_change(uint8_t old_level, uint8_t new_level) {
    retro_vram_assets_on_level_change(&assets, old_level, new_level);
    /* Sheets are automatically unloaded/loaded based on level_mask */
}
```

### Frame Update

```c
/* In game loop */
void game_frame(void) {
    /* Update LRU counters */
    retro_vram_assets_frame_update(&assets);
    
    /* Touch sheets that are being used (for LRU) */
    retro_vram_assets_touch(&assets, &current_tilesheet);
}
```

## Integration with Existing Systems

### With modex_tilemap

```c
/* The tilemap system can use vram_assets for tile cache management */
retro_modex_tilemap_config_t cfg = {
    .map_width = 24,
    .map_height = 1000,
    .tile_size = 16,
    /* Let vram_assets manage the cache */
    .external_cache = 1,
    .cache_base = retro_vram_assets_load_sheet(&assets, &tilesheet)
};
```

### With projectile_pool

```c
/* Projectile pool uses scratch from vram_assets */
retro_projectile_pool_init(&pool, MAX_BULLETS);
pool.scratch_base = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);
/* Allocate more scratch slots for each bullet... */
```

### With Level System

```c
/* Level callback to manage assets */
void on_level_complete(uint8_t level_id, uint8_t success) {
    uint8_t next_level = level_id + 1;
    retro_vram_assets_on_level_change(&assets, level_id, next_level);
}

retro_level_set_complete_callback(&level, on_level_complete);
```

## Memory Budget Planning

Example for a shmup with 160 cache columns (cols 96-255):

| Asset Type | Columns | Capacity | Notes |
|------------|---------|----------|-------|
| Background tiles | 48 cols | 12 tiles | 4 bytes/tile × 12 = 48 cols |
| Enemy sprites | 80 cols | 4 sprites | 20 bytes/sprite × 4 = 80 cols |
| Bullet sprites | 20 cols | 4 sprites | 5 bytes/sprite × 4 (8×8 size) |
| Scratch | 12 cols | 3 slots | 4 bytes/slot × 3 = 12 cols |

For levels with more content, use streaming:

```c
/* Boss encounter: swap out normal enemies for boss */
retro_vram_assets_unload_sheet(&assets, &normal_enemies);
retro_vram_assets_load_sheet(&assets, &boss_sprites);

/* After boss: restore normal enemies */
retro_vram_assets_unload_sheet(&assets, &boss_sprites);
retro_vram_assets_load_sheet(&assets, &normal_enemies);
```

## Future Enhancements

1. **Automatic LRU eviction**: When `load_sheet` fails due to space, automatically evict least-recently-used sheets
2. **Defragmentation**: Compact VRAM when fragmentation occurs after many load/unload cycles
3. **Async loading**: Queue sheet loads for next VBLANK to avoid mid-frame stalls
4. **Compression**: Support RLE or other compression for sheet data
5. **Hot-reloading**: Debug feature to reload sheets from disk without restart
