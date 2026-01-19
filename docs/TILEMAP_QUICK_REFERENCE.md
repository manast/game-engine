# Tilemap API Quick Reference

## Mode Selection at a Glance

```
┌─────────────────────────────────────────────────────────────┐
│                    MAP DIMENSIONS                           │
├─────────────────────────────────────────────────────────────┤
│                                                             │
│  Width ≤ 24     Width ≤ 24      Width > 24                 │
│  Height ≤ 48    Height > 48     Height ≤ 48                │
│                                                             │
│  ┌──────┐      ┌──────┐        ┌──────┐                   │
│  │ BOTH │      │ VERT │        │ HORZ │                   │
│  │ WORK │      │ MODE │        │ MODE │                   │
│  └──────┘      └──────┘        └──────┘                   │
│                                                             │
│  Prefer         Perfect for      Perfect for               │
│  Horizontal     Shmups           Platformers               │
│                                                             │
├─────────────────────────────────────────────────────────────┤
│                                                             │
│  Width > 24 AND Height > 48                                │
│                                                             │
│  ┌──────────────────────────────┐                          │
│  │        INCOMPATIBLE          │                          │
│  │  Split map or change design  │                          │
│  └──────────────────────────────┘                          │
│                                                             │
└─────────────────────────────────────────────────────────────┘
```

## Typical Usage Pattern

```c
#include <retro/tilemap.h>

/* 1. Configure */
retro_tilemap_config_t config = {
    .map_width = 128,        /* tiles */
    .map_height = 32,        /* tiles */
    .tile_size = 16,         /* pixels */
    .tile_cache_size = 128,  /* tiles (0 = auto) */
    .tile_data = tile_gfx,   /* 128 bytes per tile */
    .map_data = level_data   /* tile indices */
};

/* 2. Create (auto-selects mode) */
retro_tilemap_t *tilemap = NULL;
if (retro_tilemap_create(&config, &tilemap) != RETRO_TILEMAP_OK) {
    /* Handle error */
}

/* 3. Game loop */
while (running) {
    /* Update scroll */
    retro_tilemap_set_scroll(tilemap, camera_x, camera_y);
    
    /* Draw new tiles */
    retro_tilemap_update(tilemap);
    
    /* Wait for VBLANK */
    retro_vga_wait_vsync();
    
    /* Apply to hardware */
    retro_tilemap_apply_scroll(tilemap);
    
    /* Draw sprites, etc. */
}

/* 4. Cleanup */
retro_tilemap_destroy(tilemap);
```

## Mode Characteristics

### Horizontal Mode (42-byte stride)
```
Characteristics:
✓ Unlimited horizontal scrolling
✓ ~22-47 tile rows vertical (depends on cache size)
✓ Cache at top of VRAM (configurable)
✓ Traditional platformer layout

Limitations:
✗ Vertical scrolling limited by cache size
✗ Tile cache reduces vertical capacity

Best For:
• Metroid-style exploration
• Castlevania levels
• Mega Man stages
• Any game with horizontal emphasis
```

### Vertical Mode (96-byte stride)
```
Characteristics:
✓ Unlimited vertical scrolling (64KB wrap)
✓ 173KB cache (675 tiles or 541 sprites)
✓ Cache after scroll buffer (0x5700+)
✓ ±32 pixel horizontal dodge room

Scroll Buffer Calculation:
• Buffer = (320 + 64) × (200 + 32) = 89,088 bytes
• Cache = 262,144 - 89,088 = 173,056 bytes
• Stride = 384 / 4 planes = 96 bytes

Limitations:
✗ Map width limited to 22 tiles (384 pixels visible)
✗ Horizontal scrolling limited to ±32 pixels

Best For:
• Vertical shoot 'em ups (Gradius, 1942)
• Top-down scrollers (overhead view)
• Any game with vertical emphasis

Streaming Example:
• Level start: 128 common tiles
• Boss trigger: Load 76 boss tiles (swap indices 128-203)
• Total variety: 675 tiles concurrent, unlimited via streaming
```

## Validation Example

```c
/* Check dimensions before loading assets */
retro_tilemap_validate_result_t result;
retro_tilemap_validate(width, height, cache_size, &result);

if (!result.is_compatible) {
    printf("Error: %s\n", result.error_message);
    printf("Recommended: %s mode\n",
           retro_tilemap_get_mode_name(result.recommended_mode));
    return 1;
}

printf("Max cache: %u tiles\n", result.max_cache_tiles);
printf("Max vertical: %u tiles\n", result.max_vertical_tiles);
```

## Error Codes

| Code | Meaning | Solution |
|------|---------|----------|
| `RETRO_TILEMAP_OK` | Success | N/A |
| `RETRO_TILEMAP_ERROR_INVALID_PARAMS` | NULL pointer or invalid config | Check parameters |
| `RETRO_TILEMAP_ERROR_INCOMPATIBLE_DIM` | Map too large for both modes | Reduce width or height |
| `RETRO_TILEMAP_ERROR_OUT_OF_MEMORY` | Cache too small | Reduce cache size |
| `RETRO_TILEMAP_ERROR_NOT_INITIALIZED` | Tilemap is NULL | Call create() first |

## Architecture Quick Facts

| Property | Horizontal | Vertical |
|----------|-----------|----------|
| Stride | 42 bytes | 80 bytes |
| CRTC Offset | 0x15 (21) | 0x50 (40) |
| Cache Start | 0xFC00 | Row 0, Col 48 |
| Cache Capacity | Variable | ~26KB |
| Max Horiz Tiles | Unlimited | 24 |
| Max Vert Tiles | 48-85 | Unlimited |

## Common Pitfalls

### ❌ Don't: Assume unlimited scrolling in both directions
```c
/* This will fail if width > 20 AND height > 48 */
retro_tilemap_config_t config = {
    .map_width = 128,   /* > 20 */
    .map_height = 64,   /* > 48 */
    /* ERROR: INCOMPATIBLE */
};
```

### ✅ Do: Design maps to fit one scrolling mode
```c
/* Horizontal: wide and short */
retro_tilemap_config_t platformer = {
    .map_width = 256,   /* Wide */
    .map_height = 32,   /* Short (≤ 48) */
};

/* Vertical: narrow and tall */
retro_tilemap_config_t shmup = {
    .map_width = 24,    /* Narrow (≤ 24) */
    .map_height = 200,  /* Tall */
};
```

### ❌ Don't: Forget to check validation results
```c
retro_tilemap_t *tilemap;
retro_tilemap_create(&config, &tilemap);  /* Might fail! */
tilemap->map_width;  /* CRASH if create failed */
```

### ✅ Do: Always check error codes
```c
retro_tilemap_t *tilemap = NULL;
retro_tilemap_error_t err = retro_tilemap_create(&config, &tilemap);
if (err != RETRO_TILEMAP_OK) {
    fprintf(stderr, "Failed to create tilemap: %d\n", err);
    return 1;
}
```

### ❌ Don't: Try to force a specific mode
```c
/* No API to override mode selection - trust the engine! */
```

### ✅ Do: Let the engine choose automatically
```c
/* Engine selects optimal mode based on dimensions */
retro_tilemap_create(&config, &tilemap);
printf("Using %s mode\n",
       retro_tilemap_get_mode_name(retro_tilemap_get_mode(tilemap)));
```

## Performance Expectations

| Operation | Time | Notes |
|-----------|------|-------|
| Tile upload | ~120μs | Per 16×16 tile, all planes. Fast enough for runtime streaming |
| Draw tile (horizontal) | ~100μs | VRAM→VRAM copy |
| Draw tile (vertical) | ~100μs | Same speed |
| Update (new column) | ~2ms | 16 tiles × 120μs |
| Update (new row) | ~3ms | 20 tiles × 140μs |
| Validation | <1μs | Pure logic, no I/O |
| Mode selection | <1μs | Decision tree |

## Memory Footprint

### Per Tilemap Instance
- `retro_tilemap_t` struct: ~600 bytes
- Tile offset lookup: 512 bytes (256 tiles × 2)
- Total RAM: ~1.2KB per tilemap

### VRAM Usage
- Screen buffer: 8KB visible (always)
- Scroll buffer: ~50KB (horizontal) or full 64KB (vertical)
- Tile cache: 1KB-32KB (configurable for horizontal, fixed ~32KB for vertical)

## Example Game Profiles

### Profile 1: Metroidvania (128×32 tiles)
```c
Mode: HORIZONTAL
Cache: 128 tiles (16KB) at 0xC000
Vertical capacity: 73 tile rows (more than 32 needed)
Result: Perfect fit, excellent performance
```

### Profile 2: Bullet Hell Shmup (24×250 tiles)
```c
Mode: VERTICAL
Cache: 204 tiles (~26KB) in right side
Vertical capacity: Unlimited (natural wrap)
Result: Perfect fit, infinite scrolling
```

### Profile 3: RPG Overworld (64×64 tiles)
```c
Mode: ERROR (64 > 24 AND 64 > 48)
Solution: Split into regions with transitions
Alternative: Reduce to 24×64 for vertical mode
```

## Dynamic Tile Loading

### Load New Tiles During Gameplay
```c
/* Load boss encounter tiles */
void load_boss_tiles(retro_tilemap_t *tilemap) {
    /* Indices 180-203 reserved for bosses */
    for (int i = 180; i < 204; i++) {
        retro_tilemap_upload_tile(tilemap, i, boss_tiles[i - 180]);
    }
}

/* Zone transition */
void enter_ice_zone(retro_tilemap_t *tilemap) {
    /* Replace ground tiles 32-63 with ice variants */
    for (int i = 32; i < 64; i++) {
        retro_tilemap_upload_tile(tilemap, i, ice_tiles[i - 32]);
    }
}

/* Timing: Upload during non-critical moments */
if (player_dead || level_transition || cutscene) {
    load_next_area_tiles(tilemap);
}
```

### Cache Organization Strategy
```
Slot Range    Purpose              Eviction
───────────────────────────────────────────
0-31          UI, HUD, common      Locked
32-63         Player, bullets      Locked
64-127        Zone A environment   Swappable
128-191       Zone B environment   Swappable
192-203       Effects, bosses      Dynamic
```

## Quick Diagnostics

### Check Mode Selection
```c
retro_scroll_mode_t mode = retro_tilemap_get_mode(tilemap);
printf("Mode: %s\n", retro_tilemap_get_mode_name(mode));
printf("Stride: %u bytes\n", retro_tilemap_get_stride(tilemap));
```

### Check Cache Status
```c
uint16_t cache_offset = retro_tilemap_get_cache_offset(tilemap);
uint16_t cache_capacity = retro_tilemap_get_cache_capacity(tilemap);
printf("Cache: 0x%04X (%u tiles)\n", cache_offset, cache_capacity);
```

### Get Detailed Info
```c
char info[256];
retro_tilemap_get_info(tilemap, info, sizeof(info));
printf("%s\n", info);
/* Output: "Mode: HORIZONTAL, Stride: 42, Cache: 0xFC00-0xFFFF (32 tiles),
            Map: 128×32 tiles, Scroll: (1234, 56), Vertical range: 512 pixels" */
```

## Support

For detailed documentation, see:
- [AGENTS.md](../AGENTS.md) - Complete architecture guide
- [tilemap.h](../engine/include/retro/tilemap.h) - API reference
- [TILEMAP_IMPLEMENTATION_GUIDE.md](TILEMAP_IMPLEMENTATION_GUIDE.md) - Implementation details
- [DUAL_SCROLLING_SUMMARY.md](DUAL_SCROLLING_SUMMARY.md) - Design overview
