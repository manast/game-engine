# Tilemap System - Implementation Status

## Overview

Dual-architecture tilemap system with **automatic mode selection** for VGA Mode 0Dh (320×200×16).

### Architecture Modes

| Mode | Stride | Horizontal Scroll | Vertical Scroll | Best For |
|------|--------|-------------------|-----------------|----------|
| **HORIZONTAL** | 42 bytes | ✓ Unlimited (circular buffer) | ⚠️ Limited (~48-85 tile rows) | Platformers (Metroid, Castlevania) |
| **VERTICAL** | 80 bytes | ⚠️ Limited (±32 pixels) | ✓ Unlimited (natural 64KB wrap) | Shoot 'em ups (Gradius, 1942) |

## Implementation Status

### ✅ Completed Modules

#### 1. Core System (`tilemap.c`)
- ✓ `retro_tilemap_create()` - Automatic mode selection and initialization
- ✓ `retro_tilemap_destroy()` - Cleanup
- ✓ CRTC stride configuration (42 or 80 bytes)
- ✓ Cache layout calculation (mode-dependent)
- ✓ Query functions (mode, stride, cache info)

#### 2. Validation (`tilemap_validate.c`)
- ✓ 4-rule decision tree for mode selection
- ✓ Capacity calculations (cache size, vertical limits)
- ✓ Compatibility checking with clear error messages
- ✓ Pre-flight validation API

#### 3. Cache Management (`tilemap_cache.c`)
- ✓ Horizontal mode: Sequential at top of VRAM (0xFC00+)
- ✓ Vertical mode: 2D grid in right side (bytes 48-79 per row)
- ✓ `retro_tilemap_upload_tile()` - Plane-by-plane upload
- ✓ `retro_tilemap_upload_tiles_batch()` - Bulk upload
- ✓ Eviction functions (LRU, manual)

#### 4. Scroll Management (`tilemap_scroll.c`)
- ✓ `retro_tilemap_set_scroll()` / `retro_tilemap_get_scroll()`
- ✓ `retro_tilemap_apply_scroll()` - CRTC Start Address + Pel Pan
- ✓ `retro_tilemap_update()` - Dispatch to mode-specific update
- ✓ Delta detection (dx/dy calculation)

#### 5. Tile Drawing (`tilemap_draw.c`)
- ✓ `tilemap_draw_tile()` - Single tile VRAM→VRAM copy
- ✓ `tilemap_draw_column()` - Full column of tiles
- ✓ `tilemap_draw_row()` - Full row of tiles
- ✓ `retro_tilemap_draw_full()` - Initial screen fill
- ✓ Calls ASM blitter `retro_vram_tile_copy_16x16()`

#### 6. Horizontal Mode (`tilemap_horizontal.c`)
- ✓ `tilemap_update_horizontal()` - Circular buffer logic
- ✓ Unlimited horizontal scrolling (wraps map width)
- ✓ Limited vertical scrolling (manual wrap at capacity limit)
- ✓ Column/row delta drawing

#### 7. Vertical Mode (`tilemap_vertical.c`)
- ✓ `tilemap_update_vertical()` - Absolute row tracking
- ✓ Unlimited vertical scrolling (natural 64KB wrap)
- ✓ Limited horizontal scrolling (±2 tiles from center)
- ✓ Row/column delta drawing

#### 8. Internal Header (`tilemap_internal.h`)
- ✓ `struct retro_tilemap_s` - Complete state tracking
- ✓ Helper function declarations
- ✓ VGA register constants

## File Structure

```
engine/
├── include/retro/
│   └── tilemap.h                    # Public API (502 lines)
└── src/tilemap/
    ├── tilemap_internal.h           # Internal structures (145 lines)
    ├── tilemap_validate.c           # Validation logic (117 lines)
    ├── tilemap.c                    # Core lifecycle (208 lines)
    ├── tilemap_cache.c              # Cache management (162 lines)
    ├── tilemap_scroll.c             # Scroll control (132 lines)
    ├── tilemap_draw.c               # Tile drawing (111 lines)
    ├── tilemap_horizontal.c         # Horizontal mode (126 lines)
    └── tilemap_vertical.c           # Vertical mode (116 lines)
```

**Total: 1,519 lines of implementation code**

## Dependencies

### Internal (Engine)
- `retro/vga.h` - VGA mode setting, vsync wait
- ASM blitter: `retro_vram_tile_copy_16x16()` (VRAM→VRAM, Write Mode 1)

### External (System)
- `<dos.h>` - `outp()`, `inp()` for VGA port access
- `<conio.h>` - Hardware I/O
- `<stdlib.h>` - `malloc()`, `free()`
- `<string.h>` - `memset()`, `memcpy()`

## Next Steps

### 1. Build Integration
- [ ] Add to Makefile/build system
- [ ] Link with existing VGA and sprite modules
- [ ] Verify ASM blitter exports

### 2. ASM Blitter
- [ ] Verify `retro_vram_tile_copy_16x16()` exists
- [ ] Test VRAM→VRAM copy with Write Mode 1
- [ ] Benchmark performance (target: <1ms per screen)

### 3. Testing
- [ ] Unit tests for validation logic
- [ ] Horizontal mode demo (platformer)
- [ ] Vertical mode demo (shmup)
- [ ] Dynamic tile loading test

### 4. Optimization
- [ ] Profile cache upload performance
- [ ] Optimize column/row drawing (batch writes?)
- [ ] Test full-screen redraw vs incremental

## Usage Example (Horizontal Platformer)

```c
#include <retro/tilemap.h>

/* Configure tilemap */
retro_tilemap_config_t config = {
    .map_width = 256,          /* 256 tiles wide = 4096 pixels */
    .map_height = 32,          /* 32 tiles tall = 512 pixels */
    .tile_size = 16,
    .tile_cache_size = 128,    /* 128 tiles in cache (16KB) */
    .tile_data = tile_gfx,     /* 128 bytes per tile */
    .map_data = map_data       /* Tile indices */
};

/* Create tilemap - engine auto-selects HORIZONTAL mode */
retro_tilemap_t *tilemap = NULL;
retro_tilemap_error_t err = retro_tilemap_create(&config, &tilemap);
if (err != RETRO_TILEMAP_OK) {
    printf("Failed: %d\n", err);
    return 1;
}

/* Game loop */
while (running) {
    /* Update scroll position */
    retro_tilemap_set_scroll(tilemap, player_x - 160, player_y - 100);
    
    /* Update tilemap (draws new tiles as needed) */
    retro_tilemap_update(tilemap);
    
    /* Wait for VBLANK */
    retro_vga_wait_vsync();
    
    /* Apply scroll to hardware (CRITICAL: during VBLANK only!) */
    retro_tilemap_apply_scroll(tilemap);
    
    /* Draw sprites, UI, etc. */
}

retro_tilemap_destroy(tilemap);
```

## Technical Details

### Horizontal Mode (42-byte stride)
- **Circular buffer:** `buf_col_0` wraps 0-20 (21 columns total)
- **CRTC Offset:** 0x15 (21 words = 42 bytes)
- **Cache:** Top of VRAM (0xFC00+ for 1KB cache)
- **Capacity:** 48-85 tile rows depending on cache size

### Vertical Mode (80-byte stride)
- **Absolute tracking:** `buf_pixel_row` grows continuously
- **CRTC Offset:** 0x50 (40 words = 80 bytes)
- **Cache:** Right side of screen (bytes 48-79 per row)
- **Capacity:** 204 tiles concurrent, unlimited via streaming
- **Natural wrap:** 64KB / 80 = 819 rows, wraps automatically

### CRTC Scroll Application
1. Calculate Start Address from `buf_col_0` and `buf_pixel_row`
2. Calculate Pel Pan from `scroll_x % 8`
3. **During VBLANK:** Write Start Address (0x0C/0x0D) and Pel Pan (AC 0x13)
4. Result: Smooth pixel-perfect scrolling

### Performance Targets
- **Tile upload:** <50µs per tile (16×16, 4 planes)
- **Column draw:** <1ms (13 tiles × ~70µs each)
- **Row draw:** <2ms (21 tiles × ~70µs each)
- **Full screen:** <20ms (273 tiles for 21×13)
- **Update logic:** <100µs (delta detection + drawing dispatch)

## Known Limitations

### Horizontal Mode
- Vertical range limited by cache size (48-85 tile rows)
- Manual wrap check needed for vertical overflow

### Vertical Mode
- Horizontal scroll limited to ±32 pixels (±2 tiles)
- Map width limited to 24 tiles (384 pixels)

### General
- Only 16×16 tiles supported currently
- Opaque tiles only (masked tiles require sprite blitter)
- 256 tile indices max (uint8_t)
- Dynamic streaming not yet implemented (manual eviction only)

## Future Enhancements

### Planned
- [ ] 8×8 tile support for finer-grained maps
- [ ] Masked tile support for transparency
- [ ] Automatic LRU cache eviction
- [ ] Zone-based tile swapping (level transitions, boss battles)
- [ ] Multi-layer parallax scrolling
- [ ] Procedural tile generation

### Research
- [ ] RLE-compressed map format
- [ ] Metatile system (4×4 tile blocks)
- [ ] Animated tiles (water, lava, conveyor belts)
- [ ] Tile collision metadata

## License

Part of Retro Game Engine - See main project LICENSE

## Authors

Manuel Astudillo - Initial implementation (2024)
