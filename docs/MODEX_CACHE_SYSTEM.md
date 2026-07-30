# Mode X Sprite Cache Manager

## Overview

The Mode X cache manager handles sprite and background storage in VRAM with automatic spacing calculations. It eliminates the common bug of overlapping sprite data caused by incorrect offset calculations.

## The Problem It Solves

In Mode X, sprites are stored with a specific row format:

```
16x16 sprite row = [mask0][pix0][pix1][pix2][pix3] × 4 columns = 20 bytes
```

A common mistake is allocating sprites too close together:

```c
/* WRONG - sprites overlap! */
#define SPRITE_0  0x8000
#define SPRITE_1  0x8005  /* Only 5 bytes apart - CORRUPTS SPRITE_0! */

/* CORRECT - 20 bytes apart for strided mode */
#define SPRITE_0  0x8000
#define SPRITE_1  0x8014  /* 0x8000 + 20 = proper spacing */
```

The cache manager handles this automatically.

## Files

| File | Description |
|------|-------------|
| `engine/include/retro/modex_cache.h` | API header |
| `engine/src/modex/modex_cache.c` | Implementation (~150 lines) |

## Quick Start

```c
#include <retro/modex_cache.h>

retro_modex_cache_t cache;

/* Initialize for vertical scroll mode (stride 256) */
retro_modex_cache_init(&cache,
    0x8000,   /* Sprite VRAM base */
    0x9000,   /* Scratch VRAM base */
    256,      /* Screen stride */
    RETRO_MODEX_CACHE_STRIDED);

/* Allocate sprites - spacing is automatic! */
uint16_t ship_sprite = retro_modex_cache_alloc_sprite(&cache);
uint16_t exhaust_sprite = retro_modex_cache_alloc_sprite(&cache);
uint16_t bullet_sprite = retro_modex_cache_alloc_sprite(&cache);

/* Allocate scratch areas for background saves */
uint16_t ship_scratch = retro_modex_cache_alloc_scratch(&cache);
uint16_t exhaust_scratch = retro_modex_cache_alloc_scratch(&cache);

/* Upload sprite data */
retro_modex_cache_upload_16x16(&cache, ship_sprite, ship_pixels, 0);
retro_modex_cache_upload_16x16(&cache, exhaust_sprite, exhaust_pixels, 0);
```

## Cache Modes

### Strided Mode (Vertical Scrolling)

For vertical scrollers with wide stride (e.g., 256 bytes):

```
Screen Layout (stride 256):
┌─────────────────────────────────────────────────────────────────┐
│ Row 0: [Visible 96B][Cache area 160B]                           │
│ Row 1: [Visible 96B][Cache area 160B]                           │
│ ...                                                             │
└─────────────────────────────────────────────────────────────────┘

Sprite storage (at stride intervals):
  Sprite row 0 at offset + 0
  Sprite row 1 at offset + stride (256)
  Sprite row 2 at offset + stride*2 (512)
  ...
```

**Spacing:**
- Sprites: 20 bytes apart (one row of mask+pixels)
- Scratch: 4 bytes apart (one row of background, 16 pixels / 4 planes)

### Packed Mode (Horizontal Scrolling)

For horizontal scrollers with narrow stride (e.g., 84 bytes):

```
VRAM Layout:
┌─────────────────────────────────────────────────────────────────┐
│ 0x0000 - visible buffer (scroll area)                           │
├─────────────────────────────────────────────────────────────────┤
│ Cache base - sprites stored contiguously                        │
│   Sprite 0: 320 bytes (20 bytes/row × 16 rows)                  │
│   Sprite 1: 320 bytes                                           │
│   ...                                                           │
└─────────────────────────────────────────────────────────────────┘
```

**Spacing:**
- Sprites: 320 bytes apart (full 16×16 sprite)
- Scratch: 64 bytes apart (4 bytes × 16 rows)

## Automatic Spacing Table

| Mode | Sprite Spacing | Scratch Spacing | Notes |
|------|---------------|-----------------|-------|
| STRIDED | 20 bytes | 4 bytes | Rows at stride intervals |
| PACKED | 320 bytes | 64 bytes | Contiguous storage |

## API Reference

### Initialization

```c
void retro_modex_cache_init(
    retro_modex_cache_t *cache,
    uint16_t sprite_base,    /* VRAM address for sprite data */
    uint16_t scratch_base,   /* VRAM address for background saves */
    uint16_t stride,         /* Screen stride (256 for vertical mode) */
    uint8_t mode             /* PACKED or STRIDED */
);

void retro_modex_cache_clear(retro_modex_cache_t *cache);
```

### Allocation

```c
/* Returns VRAM offset, or 0xFFFF if full */
uint16_t retro_modex_cache_alloc_sprite(retro_modex_cache_t *cache);
uint16_t retro_modex_cache_alloc_scratch(retro_modex_cache_t *cache);
```

### Upload

```c
void retro_modex_cache_upload_16x16(
    retro_modex_cache_t *cache,
    uint16_t vram_offset,           /* From alloc_sprite() */
    const uint8_t sprite[16][16],   /* Pixel data */
    uint8_t transparent             /* Transparent color (usually 0) */
);
```

### Query

```c
uint16_t retro_modex_cache_get_stride(retro_modex_cache_t *cache);
uint8_t retro_modex_cache_is_strided(retro_modex_cache_t *cache);
```

## Memory Usage

```c
typedef struct {
    uint16_t sprite_base;
    uint16_t scratch_base;
    uint16_t stride;
    uint8_t  mode;
    
    uint16_t sprite_offsets[32];   /* Track allocated sprites */
    uint16_t scratch_offsets[32];  /* Track allocated scratch */
    uint8_t  sprite_count;
    uint8_t  scratch_count;
    
    uint16_t next_sprite;
    uint16_t next_scratch;
} retro_modex_cache_t;
```

Total size: ~140 bytes

## Capacity

Maximum slots: 32 sprites, 32 scratch areas

VRAM capacity depends on mode and available cache space:

| Mode | Cache Size | Sprites | Scratch |
|------|-----------|---------|---------|
| STRIDED (40KB cache) | 40,960 bytes | ~2,000 | ~10,000 |
| PACKED (16KB cache) | 16,384 bytes | ~51 | ~256 |

Note: Actual limits depend on your VRAM layout and other usage.

## Example: Shmup Sprite Setup

```c
retro_modex_cache_t cache;
uint16_t ship_cache;
uint16_t ship_scratch;
uint16_t exhaust_cache;
uint16_t exhaust_scratch;
uint16_t bullet_cache;
uint16_t bullet_scratch[8];
int i;

/* Vertical scroller with stride 256 */
retro_modex_cache_init(&cache, 0x8000, 0x9000, 256,
                       RETRO_MODEX_CACHE_STRIDED);

/* Player ship */
ship_cache = retro_modex_cache_alloc_sprite(&cache);
ship_scratch = retro_modex_cache_alloc_scratch(&cache);

/* Exhaust flame */
exhaust_cache = retro_modex_cache_alloc_sprite(&cache);
exhaust_scratch = retro_modex_cache_alloc_scratch(&cache);

/* Bullets (pool of 8) */
bullet_cache = retro_modex_cache_alloc_sprite(&cache);
for (i = 0; i < 8; i++) {
    bullet_scratch[i] = retro_modex_cache_alloc_scratch(&cache);
}

/* Upload sprite data */
retro_modex_cache_upload_16x16(&cache, ship_cache, ship_pixels, 0);
retro_modex_cache_upload_16x16(&cache, exhaust_cache, exhaust_pixels, 0);
retro_modex_cache_upload_16x16(&cache, bullet_cache, bullet_pixels, 0);

/* Use in blitter calls */
modex_sprite_blit_aligned(ship_vram, ship_cache, 256);
```

## Why Row-Based Spacing?

In strided mode, each sprite row is stored at `stride` intervals:

```
Sprite at offset 0x8000, stride 256:
  Row 0:  0x8000 - 0x8013 (20 bytes: mask+pixels)
  Row 1:  0x8100 - 0x8113 (stride=256 bytes later)
  Row 2:  0x8200 - 0x8213
  ...
  Row 15: 0x8F00 - 0x8F13
```

Only the first 20 bytes of each row are used. The next sprite starts at offset 0x8014 (20 bytes after row 0 start), so:

```
Sprite 0 Row 0: 0x8000
Sprite 1 Row 0: 0x8014  (20 bytes later)
Sprite 2 Row 0: 0x8028  (40 bytes later)
```

This interleaved layout maximizes cache efficiency with strided VRAM.

## Integration with Blitters

The cache manager works with the Mode X blitter functions:

```c
/* For strided mode, use aligned blitter with stride */
modex_sprite_blit_aligned(dest_vram, sprite_cache, cache.stride);
modex_save_bg_aligned(dest_vram, scratch, cache.stride);
modex_restore_bg_aligned(dest_vram, scratch, cache.stride);
```

## Best Practices

1. **Initialize once** - Call `retro_modex_cache_init()` at startup
2. **Allocate all sprites upfront** - Don't allocate during gameplay
3. **Match mode to scroll type** - STRIDED for vertical, PACKED for horizontal
4. **Check for 0xFFFF** - Indicates cache is full
5. **Use same stride for blitters** - Get stride via `retro_modex_cache_get_stride()`
