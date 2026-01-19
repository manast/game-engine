# Tilemap API Implementation Guide

## Overview

This guide provides implementation details for the dual-architecture tilemap system defined in `engine/include/retro/tilemap.h`. The system automatically selects between two scrolling modes based on tilemap dimensions.

## Architecture Summary

### Horizontal Scroller Mode (42-byte stride)
- **Purpose:** Platformers, action games (Metroid, Castlevania style)
- **Stride:** 168 bytes per scanline (84 primary + 84 mirror)
- **Horizontal range:** Unlimited (circular buffer with mirroring)
- **Vertical range:** ~22-47 tile rows (depends on cache size)
- **Cache location:** Top of VRAM (configurable)
- **CRTC Offset:** 0x54 (84 = 168/2)

### Vertical Scroller Mode (96-byte stride)
- **Purpose:** Shoot 'em ups, vertical scrollers
- **Stride:** 96 bytes per scanline (384 pixels / 4 planes)
- **Horizontal range:** ≤22 tiles (320 + 64 = 384 pixels, ±32 px dodge)
- **Vertical range:** Unlimited (64KB circular buffer wrap)
- **Cache location:** After scroll buffer (0x5700+, 173KB available)
- **Cache capacity:** 675 tiles (256B) or 541 sprites (320B)
- **CRTC Offset:** 0x30 (48 = 96/2)
- **Calculation:** Buffer = (320+64)×(200+32) = 89,088 bytes

## Implementation Checklist

### Phase 1: Core Data Structures

```c
/* engine/src/tilemap/tilemap_internal.h */

typedef struct retro_tilemap_s {
    /* Mode configuration */
    retro_scroll_mode_t mode;
    uint16_t stride;                  /* 42 or 80 bytes */
    
    /* Map dimensions */
    uint16_t map_width;               /* tiles */
    uint16_t map_height;              /* tiles */
    uint16_t tile_size;               /* pixels (always 16) */
    
    /* Scroll state */
    int16_t scroll_x;                 /* pixels */
    int16_t scroll_y;                 /* pixels */
    int16_t last_scroll_x;            /* for delta detection */
    int16_t last_scroll_y;            /* for delta detection */
    
    /* Buffer tracking */
    uint16_t buf_col_0;               /* Horizontal: circular column index */
    uint16_t buf_pixel_row;           /* Vertical: absolute VRAM pixel row */
    uint16_t first_map_col;           /* World tile column at buf_col_0 */
    uint16_t first_map_row;           /* World tile row at buf_pixel_row */
    
    /* Cache management */
    uint16_t cache_offset;            /* VRAM offset where cache begins */
    uint16_t cache_size;              /* tiles */
    uint16_t tile_offsets[256];       /* VRAM offset for each tile */
    
    /* Map data */
    const uint8_t *map_data;          /* Tile indices */
} retro_tilemap_t;
```

### Phase 2: Validation & Mode Selection

```c
/* engine/src/tilemap/tilemap_validate.c */

retro_tilemap_error_t retro_tilemap_validate(
    uint16_t width,
    uint16_t height,
    uint16_t tile_cache_size,
    retro_tilemap_validate_result_t *result)
{
    /* Rule 1: Both dimensions small → either mode works */
    if (width <= 20 && height <= 48) {
        result->is_compatible = true;
        result->recommended_mode = RETRO_SCROLL_MODE_HORIZONTAL;
        result->max_cache_tiles = 256;
        result->max_vertical_tiles = 48;
        strcpy(result->error_message, "Compatible with both modes");
        return RETRO_TILEMAP_OK;
    }
    
    /* Rule 2: Narrow and tall → vertical mode */
    if (width <= 24 && height > 48) {
        result->is_compatible = true;
        result->recommended_mode = RETRO_SCROLL_MODE_VERTICAL;
        result->max_cache_tiles = 204;  /* ~26KB cache */
        result->max_vertical_tiles = 0xFFFF;  /* unlimited */
        strcpy(result->error_message, "Vertical scroller mode");
        return RETRO_TILEMAP_OK;
    }
    
    /* Rule 3: Wide and short → horizontal mode */
    if (width > 24 && height <= 48) {
        /* Calculate max cache based on vertical limit */
        uint16_t cache_start = 0x10000 - (tile_cache_size * 128);
        uint16_t vertical_capacity = (cache_start - 8000) / 42 / 16;
        
        if (vertical_capacity < height) {
            result->is_compatible = false;
            sprintf(result->error_message,
                    "Vertical height %u exceeds capacity %u with cache size %u",
                    height, vertical_capacity, tile_cache_size);
            return RETRO_TILEMAP_ERROR_INCOMPATIBLE_DIM;
        }
        
        result->is_compatible = true;
        result->recommended_mode = RETRO_SCROLL_MODE_HORIZONTAL;
        result->max_cache_tiles = tile_cache_size;
        result->max_vertical_tiles = vertical_capacity;
        strcpy(result->error_message, "Horizontal scroller mode");
        return RETRO_TILEMAP_OK;
    }
    
    /* Rule 4: Both dimensions large → incompatible */
    result->is_compatible = false;
    sprintf(result->error_message,
            "Tilemap dimensions incompatible with VGA architecture. "
            "Width %u > 24 AND height %u > 48. "
            "Use width ≤ 24 OR height ≤ 48.",
            width, height);
    return RETRO_TILEMAP_ERROR_INCOMPATIBLE_DIM;
}
```

### Phase 3: CRTC Configuration

```c
/* engine/src/tilemap/tilemap_vga.c */

static void tilemap_configure_crtc(retro_scroll_mode_t mode)
{
    uint8_t offset_value;
    
    switch (mode) {
    case RETRO_SCROLL_MODE_HORIZONTAL:
        offset_value = 21;  /* 21 words = 42 bytes */
        break;
        
    case RETRO_SCROLL_MODE_VERTICAL:
        offset_value = 40;  /* 40 words = 80 bytes */
        break;
        
    default:
        return;
    }
    
    /* Set CRTC Offset register (index 0x13) */
    outp(0x3D4, 0x13);
    outp(0x3D5, offset_value);
}
```

### Phase 4: Cache Allocation

```c
/* engine/src/tilemap/tilemap_cache.c */

static uint16_t tilemap_allocate_cache(
    retro_tilemap_t *tilemap,
    uint16_t desired_cache_size)
{
    if (tilemap->mode == RETRO_SCROLL_MODE_HORIZONTAL) {
        /* Cache at top of VRAM */
        if (desired_cache_size == 0) {
            desired_cache_size = 128;  /* Default: 16KB */
        }
        
        uint16_t cache_bytes = desired_cache_size * 128;
        tilemap->cache_offset = 0x10000 - cache_bytes;
        tilemap->cache_size = desired_cache_size;
        
        /* Verify doesn't block vertical scrolling */
        uint16_t vertical_capacity = (tilemap->cache_offset - 8000) / 42 / 16;
        if (vertical_capacity < tilemap->map_height) {
            return RETRO_TILEMAP_ERROR_OUT_OF_MEMORY;
        }
        
    } else {
        /* Cache in right side of screen (bytes 48-79) */
        /* Start at row 0, column 48 (byte offset 48) */
        tilemap->cache_offset = 48;
        
        /* Calculate how many tiles fit */
        /* 32 bytes × 819 rows = 26,208 bytes / 128 bytes per tile = 204 tiles */
        tilemap->cache_size = 204;
    }
    
    return RETRO_TILEMAP_OK;
}
```

### Phase 5: Tile Upload

```c
/* engine/src/tilemap/tilemap_cache.c */

retro_tilemap_error_t retro_tilemap_upload_tile(
    retro_tilemap_t *tilemap,
    uint8_t tile_index,
    const uint8_t *tile_data)
{
    uint16_t dest_offset;
    
    if (tilemap->mode == RETRO_SCROLL_MODE_HORIZONTAL) {
        /* Cache at top: tiles stored sequentially */
        dest_offset = tilemap->cache_offset + (tile_index * 128);
        
        /* Use retro_vram_tile_copy_16x16 with src_stride=2, dst_stride=42 */
        /* But tile_data is in RAM, so need to copy to VRAM first */
        /* Actually, upload directly plane by plane */
        
        uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
        
        for (int plane = 0; plane < 4; plane++) {
            outp(0x3C4, 0x02);  /* Map Mask index */
            outp(0x3C5, 1 << plane);
            
            const uint8_t *src = tile_data + (plane * 32);
            uint16_t dest = dest_offset;
            
            for (int row = 0; row < 16; row++) {
                vram[dest] = *src++;
                vram[dest + 1] = *src++;
                dest += 2;  /* Packed: 2 bytes per row */
            }
        }
        
    } else {
        /* Cache in right side: organize tiles in 2D grid */
        /* Tiles per row: 32 bytes / 2 bytes = 16 tiles */
        /* Row for this tile: tile_index / 16 */
        /* Column for this tile: tile_index % 16 */
        
        uint16_t tile_row = tile_index / 16;
        uint16_t tile_col = tile_index % 16;
        
        /* VRAM offset = (tile_row * 16 * 80) + 48 + (tile_col * 2) */
        dest_offset = (tile_row * 16 * 80) + 48 + (tile_col * 2);
        
        /* Upload plane by plane */
        uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
        
        for (int plane = 0; plane < 4; plane++) {
            outp(0x3C4, 0x02);
            outp(0x3C5, 1 << plane);
            
            const uint8_t *src = tile_data + (plane * 32);
            uint16_t dest = dest_offset;
            
            for (int row = 0; row < 16; row++) {
                vram[dest] = *src++;
                vram[dest + 1] = *src++;
                dest += 80;  /* Next row is 80 bytes away */
            }
        }
    }
    
    /* Cache tile offset for fast lookup */
    tilemap->tile_offsets[tile_index] = dest_offset;
    
    return RETRO_TILEMAP_OK;
}
```

### Phase 6: Tile Drawing (Horizontal Mode)

```c
/* engine/src/tilemap/tilemap_horizontal.c */

static void draw_tile_horizontal(
    retro_tilemap_t *tilemap,
    uint16_t buf_col,
    uint16_t vram_pixel_row,
    uint8_t tile_idx)
{
    /* Calculate destination offset */
    uint16_t dest_offset = (vram_pixel_row * 42) + (buf_col * 2);
    
    /* Get tile VRAM offset from cache */
    uint16_t src_offset = tilemap->tile_offsets[tile_idx];
    
    /* Use Write Mode 1 copy: all planes at once */
    retro_vram_tile_copy_16x16(
        dest_offset,      /* destination on screen */
        src_offset,       /* source in cache */
        2,                /* src_stride: 2 bytes per row (packed) */
        42                /* dst_stride: 42 bytes per row (screen) */
    );
}
```

### Phase 7: Tile Drawing (Vertical Mode)

```c
/* engine/src/tilemap/tilemap_vertical.c */

static void draw_tile_vertical(
    retro_tilemap_t *tilemap,
    uint16_t buf_col,
    uint16_t vram_pixel_row,
    uint8_t tile_idx)
{
    /* Calculate destination offset */
    uint16_t dest_offset = (vram_pixel_row * 80) + (buf_col * 2);
    
    /* Get tile VRAM offset from cache */
    uint16_t src_offset = tilemap->tile_offsets[tile_idx];
    
    /* Use Write Mode 1 copy: all planes at once */
    retro_vram_tile_copy_16x16(
        dest_offset,      /* destination on screen */
        src_offset,       /* source in cache (right half) */
        80,               /* src_stride: 80 bytes per row (cache layout) */
        80                /* dst_stride: 80 bytes per row (screen) */
    );
}
```

### Phase 8: Update Logic

```c
/* engine/src/tilemap/tilemap_update.c */

retro_tilemap_error_t retro_tilemap_update(retro_tilemap_t *tilemap)
{
    int16_t dx = tilemap->scroll_x - tilemap->last_scroll_x;
    int16_t dy = tilemap->scroll_y - tilemap->last_scroll_y;
    
    if (dx == 0 && dy == 0) {
        return RETRO_TILEMAP_OK;  /* No scrolling */
    }
    
    if (tilemap->mode == RETRO_SCROLL_MODE_HORIZONTAL) {
        return tilemap_update_horizontal(tilemap, dx, dy);
    } else {
        return tilemap_update_vertical(tilemap, dx, dy);
    }
}
```

## Dynamic Cache Management

### Streaming Strategy

The cache is **dynamic** - tiles can be loaded/unloaded at runtime:

```c
typedef struct {
    uint8_t priority;       /* 0=evictable, 255=locked */
    uint32_t last_used_frame;  /* For LRU */
    bool is_loaded;
} tile_cache_entry_t;

tile_cache_entry_t cache_state[256];
```

### Use Cases for Dynamic Loading

1. **Level Zones:**
   - Load zone-specific tiles when entering new area
   - Keep common tiles (UI, player) locked
   - Swap environmental tiles per zone

2. **Boss Battles:**
   - Load boss sprites + arena tiles
   - Replace normal enemy sprites temporarily
   - Restore after battle

3. **Weather/Time:**
   - Day/night tile variants
   - Weather effects (rain, snow tiles)
   - Seasonal changes

4. **Cutscenes:**
   - Load cutscene-specific graphics
   - Temporarily evict gameplay tiles
   - Restore before gameplay resumes

### Eviction Strategies

**LRU (Least Recently Used):**
```c
uint8_t find_lru_tile(void) {
    uint8_t oldest = 0;
    uint32_t oldest_frame = 0xFFFFFFFF;
    
    for (int i = 0; i < 256; i++) {
        if (cache_state[i].priority == 0 && 
            cache_state[i].last_used_frame < oldest_frame) {
            oldest = i;
            oldest_frame = cache_state[i].last_used_frame;
        }
    }
    return oldest;
}
```

**Manual Zones:**
```c
/* Reserve slots 0-63 for UI/common */
/* Slots 64-127: zone A tiles */
/* Slots 128-191: zone B tiles */
/* Slots 192-255: enemies/effects */

if (enter_new_zone) {
    load_zone_tiles(64, 64, new_zone_tileset);
}
```

## Testing Strategy

### Test 1: Validation Logic
- Create tilemaps with various dimensions
- Verify correct mode selection
- Verify error messages for incompatible dimensions

### Test 2: Horizontal Scrolling
- Map: 256×32 tiles
- Scroll left/right continuously
- Verify circular buffer wraps correctly
- Verify new columns drawn properly

### Test 3: Vertical Scrolling
- Map: 20×200 tiles
- Scroll up/down continuously
- Verify natural 64KB wrap works
- Verify tiles drawn from right-half cache

### Test 4: Cache Capacity
- Upload 256 tiles to cache
- Verify all tiles accessible
- Verify VRAM offsets correct

### Test 5: CRTC Configuration
- Verify stride set correctly (42 or 80)
- Verify scroll updates are atomic
- Test during VBLANK vs outside VBLANK

## Implementation Order

1. **Week 1:** Validation, mode selection, data structures
2. **Week 2:** CRTC configuration, cache allocation
3. **Week 3:** Tile upload, horizontal mode tile drawing
4. **Week 4:** Vertical mode tile drawing, update logic
5. **Week 5:** Testing, debugging, optimization
6. **Week 6:** Demo applications, documentation

## Performance Targets

- Tile upload: <1ms per tile (256 tiles in ~250ms at startup)
- Update (new column): <2ms (16 tiles × ~120μs per blit)
- Update (new row): <3ms (21 tiles × ~140μs per blit)
- VBLANK budget: ~1.2ms (16.7ms frame / 14 = ~1.2ms per scanline × 200)

## Memory Budget

### Horizontal Mode (48 tile rows, 128 tile cache)
- Screen: 8000 bytes (visible)
- Scroll buffer: ~42KB (48 rows × 42 bytes × 16 pixels)
- Tile cache: 16KB (128 tiles × 128 bytes)
- Background saves: ~2KB (64 sprites × 32 bytes)
- **Total: ~68KB per plane** (within 64KB with overlap)

### Vertical Mode (unlimited rows, 255 tile cache)
- Full 64KB per plane for scroll buffer
- Tile cache: ~32KB (in right half, bytes 40-79)
- Background saves: Mixed with cache
- **Total: 64KB per plane** (exact fit)
