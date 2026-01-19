# Mode X Sprite Blitting System

## Overview

The Mode X sprite blitting system provides high-performance masked sprite rendering for VGA Mode X (320×200×256 colors). It supports two rendering modes optimized for different use cases:

| Mode | X Constraint | Speed | Use Case |
|------|--------------|-------|----------|
| **Precise** | Any X position | Normal | Player ship, smooth movement |
| **Aligned** | X % 4 == 0 | ~2× faster | Bullets, enemies, particles |

## Architecture

### Why Two Modes?

Mode X uses 4 planes sharing the same address space. Each byte address covers 4 horizontal pixels (one per plane). This creates challenges for background save/restore:

**Precise Mode (any X):**
- Must save 5 bytes per row (to cover 16 pixels + potential overlap)
- Requires 4 plane switches × 16 rows × 5 bytes = 320 operations
- Background save/restore is per-plane

**Aligned Mode (X % 4 == 0):**
- Saves exactly 4 bytes per row (16 pixels aligned to byte boundary)
- Uses **Write Mode 1 latch copy** - copies ALL 4 planes simultaneously!
- 16 rows × 4 bytes = 64 operations (same work, 4× fewer ops)

### Write Mode 1 Latch Copy (Abrash's Technique)

This is the key optimization from Michael Abrash's "Black Book of Graphics Programming":

```
1. Set VGA Write Mode 1 (GC Mode register = 0x41)
2. Set Map Mask to 0x0F (all planes writable)
3. READ from VRAM → fills all 4 latches (32 bits!)
4. WRITE to VRAM → copies all 4 latches (CPU data ignored!)

Result: 4 pixels × 4 planes = 16 pixels copied in 2 memory ops!
```

**Critical VGA Register Detail:**
- GC Mode register (index 5) bit 6 MUST remain set for 256-color mode
- Write Mode 1 = `0x41` (not `0x01`)
- Write Mode 0 = `0x40` (not `0x00`)

## Sprite Format

All sprites use the **interleaved mask format** (320 bytes per 16×16 sprite):

```
For each row (0-15):
  For each column (0-3):
    [mask][p0][p1][p2][p3] = 5 bytes

mask byte: bit N = 1 means pixel N is opaque
p0-p3: color values for destination planes 0-3
```

Total: 16 rows × 4 columns × 5 bytes = **320 bytes**

This format enables:
- Fast transparency testing (one byte tests 4 pixels)
- Direct pixel writes (no unpacking)
- Works with any X alignment via bit rotation

## Plane 0 Cache Architecture

> **Full documentation:** [SPRITE_CACHE_ARCHITECTURE.md](SPRITE_CACHE_ARCHITECTURE.md)

**Key insight:** The `p0-p3` bytes are stored **sequentially in VRAM plane 0**, not in separate VGA planes. This provides **4× sprite cache capacity** with zero performance penalty.

### How It Works

The VGA has **independent** read and write plane controls:

| Register | Port | Purpose |
|----------|------|---------|
| Map Mask | 3C4h/02h | Which planes receive CPU **writes** (bitmask 0x01-0x0F) |
| Read Map | 3CEh/04h | Which single plane CPU **reads** from (0-3) |

**Blitter operation:**
```
1. Set Read Map = 0 (all reads come from plane 0)
2. For each destination plane N (0-3):
   a. Set Map Mask = (1 << N)  ; writes go to plane N
   b. Read byte at offset N+1   ; p0=1, p1=2, p2=3, p3=4
   c. Write to screen           ; goes to plane N!
```

**Result:** You can read from plane 0 while writing to any other plane. Planes 1-3 in the cache area are completely unused, available for 3 more sprites at the same addresses!

## API Reference

### Header File

```c
#include <retro/modex_sprite_blit.h>
```

### Aligned Mode Functions (Fast Path)

Use these for sprites constrained to 4-pixel X boundaries:

```c
/* Setup - call ONCE before batch operations */
void modex_set_write_mode_1(void);
void modex_restore_write_mode_0(void);

/* Background operations - use between set/restore */
void modex_latch_save_4x16(uint16_t screen, uint16_t scratch, uint16_t stride);
void modex_latch_restore_4x16(uint16_t screen, uint16_t scratch, uint16_t stride);

/* Sprite blit - fully unrolled, maximum speed */
void modex_sprite_blit_aligned(uint16_t dest, uint16_t src, uint16_t stride);
```

**Typical Usage Pattern:**

```c
/* Phase 1: Batch all background restores */
modex_set_write_mode_1();
for (i = 0; i < num_sprites; i++) {
    if (sprite[i].has_old_position) {
        modex_latch_restore_4x16(sprite[i].old_screen, 
                                  sprite[i].scratch, stride);
    }
}

/* Phase 2: Batch all background saves */
for (i = 0; i < num_sprites; i++) {
    modex_latch_save_4x16(sprite[i].new_screen,
                          sprite[i].scratch, stride);
}
modex_restore_write_mode_0();

/* Phase 3: Blit all sprites */
for (i = 0; i < num_sprites; i++) {
    modex_sprite_blit_aligned(sprite[i].new_screen,
                               sprite[i].sprite_data, stride);
}
```

### Precise Mode Functions (Any X)

Use these for sprites that need pixel-perfect positioning:

```c
/* Per-plane setup */
void modex_set_plane_read_write(uint16_t plane);
void modex_restore_all_planes(void);

/* Per-plane operations (call for each plane 0-3) */
void modex_save_bg_plane(uint16_t screen, uint16_t scratch, uint16_t stride);
void modex_restore_bg_plane(uint16_t screen, uint16_t scratch, uint16_t stride);
void modex_sprite_blit_plane(uint16_t dest, uint16_t src, uint16_t stride,
                              uint16_t x_offset, uint16_t plane);
```

**Typical Usage Pattern:**

```c
/* Process all sprites for each plane */
for (plane = 0; plane < 4; plane++) {
    modex_set_plane_read_write(plane);
    
    /* Restore backgrounds */
    for (i = 0; i < num_sprites; i++) {
        modex_restore_bg_plane(sprite[i].old_screen, 
                               sprite[i].scratch, stride);
    }
    
    /* Save backgrounds */
    for (i = 0; i < num_sprites; i++) {
        modex_save_bg_plane(sprite[i].new_screen,
                            sprite[i].scratch, stride);
    }
    
    /* Blit sprites */
    for (i = 0; i < num_sprites; i++) {
        modex_sprite_blit_plane(sprite[i].new_screen,
                                sprite[i].sprite_data,
                                stride, sprite[i].x_offset, plane);
    }
}
modex_restore_all_planes();
```

### General-Purpose Functions

```c
/* Works with any X position, handles alignment internally */
void modex_blit_sprite_16x16(uint16_t dest, uint16_t src,
                              uint16_t stride, uint16_t x_offset);

/* Compiled sprite format for sparse sprites (>50% transparent) */
void modex_blit_sprite_compiled(uint16_t dest, const uint8_t __far *sprite,
                                 uint16_t stride);
```

## Coordinate System

### Screen Coordinates to VRAM

```c
/* For aligned sprites (X % 4 == 0): */
uint16_t screen_offset = (y * stride) + (x / 4);
uint16_t x_offset = 0;  /* Always 0 for aligned */

/* For precise sprites (any X): */
uint16_t screen_offset = (y * stride) + (x / 4);
uint16_t x_offset = x % 4;  /* 0-3 sub-pixel offset */
```

### Scratch Buffer Layout

Each sprite needs a scratch buffer for background save/restore:

| Mode | Scratch Size | Layout |
|------|--------------|--------|
| Aligned | 64 bytes | 4 bytes × 16 rows |
| Precise | 80 bytes/plane | 5 bytes × 16 rows × 4 planes |

## Performance Characteristics

### Aligned Mode (X % 4 == 0)

- **Background save:** ~200 cycles (64 latch copies)
- **Background restore:** ~200 cycles (64 latch copies)  
- **Sprite blit:** ~800 cycles (fully unrolled, all immediates)
- **Total per sprite:** ~1200 cycles

### Precise Mode (Any X)

- **Background save:** ~800 cycles (320 byte copies + plane switches)
- **Background restore:** ~800 cycles
- **Sprite blit:** ~1500 cycles (with x_offset handling)
- **Total per sprite:** ~3100 cycles

### Recommendation

| Sprite Type | Mode | Why |
|-------------|------|-----|
| Player | Precise | Smooth movement critical |
| Bullets | Aligned | Fast, 4px snap imperceptible at speed |
| Enemies | Mixed | Boss = precise, minions = aligned |
| Particles | Aligned | Small + fast = snap invisible |
| Pickups | Aligned | Often stationary or slow |
| UI sprites | Aligned | Fixed positions |

## Mixing Modes

You can use both modes in the same frame! Process aligned sprites first:

```c
/* Fast path: aligned sprites */
modex_set_write_mode_1();
for (i = 0; i < num_aligned; i++) { /* restore/save BGs */ }
modex_restore_write_mode_0();
for (i = 0; i < num_aligned; i++) { /* blit sprites */ }

/* Slow path: precise sprites */
for (plane = 0; plane < 4; plane++) {
    modex_set_plane_read_write(plane);
    for (i = 0; i < num_precise; i++) { /* restore/save/blit */ }
}
modex_restore_all_planes();
```

## Implementation Files

| File | Description |
|------|-------------|
| `engine/asm/modex/sprite_blit.asm` | All ASM blitter implementations |
| `engine/include/retro/modex_sprite_blit.h` | C API header |
| `engine/src/modex/modex_sprite.c` | Sprite conversion utilities |

## Sprite Preparation

### Converting Linear Sprites

```c
uint8_t linear_sprite[256];  /* 16×16 source pixels */
uint8_t interleaved[320];    /* Output buffer */

modex_convert_sprite_16x16(interleaved, linear_sprite, 16, 16, 0);
```

### Uploading to VRAM Cache

```c
/* Upload sprite to cache slot 5 */
uint16_t cache_offset = MODEX_SPRITE_CACHE_BASE + (5 * 320);
modex_upload_sprite_16x16(cache_offset, linear_sprite, 16, 16, 0);
```

## VGA Register Details

### Critical Registers

| Register | Index | Port | Usage |
|----------|-------|------|-------|
| Map Mask | 0x02 | 3C4h | Select planes for write |
| GC Read Map | 0x04 | 3CEh | Select plane for read |
| GC Mode | 0x05 | 3CEh | Write mode (0 or 1) |

### GC Mode Register (Index 5)

```
Bit 0-1: Write Mode (0 = CPU data, 1 = latch copy)
Bit 6:   256-color shift mode (MUST BE 1 for Mode X!)

Write Mode 1: 0x41 (not 0x01!)
Write Mode 0: 0x40 (not 0x00!)
```

**Warning:** Clearing bit 6 causes immediate display corruption in Mode X!

## Horizontal Mirroring

### Overview

Horizontal mirroring allows storing only one direction of sprite animations (typically right-facing) and rendering the opposite direction via real-time mirroring. This provides **50% VRAM savings** for character animations with symmetrical left/right movement.

### How It Works

To mirror a 16-pixel wide sprite horizontally, two transformations are needed:

1. **Column Reversal:** Read sprite columns in reverse order (3→2→1→0 instead of 0→1→2→3)
2. **Plane Swap:** Each destination plane reads from the opposite source plane

**Plane Mapping for Mirror:**
| Destination Plane | Source Plane | Source Byte Offset |
|-------------------|--------------|-------------------|
| 0 (leftmost) | 3 (rightmost) | +4 |
| 1 | 2 | +3 |
| 2 | 1 | +2 |
| 3 (rightmost) | 0 (leftmost) | +1 |

### API

```c
#include <retro/modex_sprite_blit.h>

/**
 * Blit a 16x16 sprite with horizontal mirroring (aligned mode only).
 * Renders the sprite flipped left-to-right.
 *
 * @param dest    VRAM destination offset (must be 4-pixel aligned)
 * @param src     Sprite data source offset (320-byte interleaved format)
 * @param stride  Screen stride in bytes (typically 80 or 168)
 */
void modex_sprite_blit_aligned_mirror(uint16_t dest, uint16_t src, uint16_t stride);
```

### Usage Example

```c
/* Character sprite stored as right-facing only */
uint16_t sprite_cache_offset = PLAYER_SPRITE_CACHE;
int8_t player_facing = 1;  /* 1 = right, -1 = left */

/* In game loop */
if (player_facing > 0) {
    /* Normal blit for right-facing */
    modex_sprite_blit_aligned(player_vram, sprite_cache_offset, stride);
} else {
    /* Mirrored blit for left-facing */
    modex_sprite_blit_aligned_mirror(player_vram, sprite_cache_offset, stride);
}
```

### Animation System Integration

The animation system supports per-frame mirror flags via `retro_anim_def_t`:

```c
typedef struct {
    /* ... other fields ... */
    uint16_t mirror_flags;  /* Bit N = 1 means frame N should be mirrored */
} retro_anim_def_t;

/* Query if current frame should be mirrored */
int retro_anim_player_is_mirrored(const retro_anim_player_t *player);
```

**Typical usage:**
```c
if (retro_anim_player_is_mirrored(&player_anim) || player_facing < 0) {
    modex_sprite_blit_aligned_mirror(vram, frame_offset, stride);
} else {
    modex_sprite_blit_aligned(vram, frame_offset, stride);
}
```

### Performance

Mirrored blitting has the same cycle count as normal aligned blitting (~800 cycles) because:
- Same number of memory operations
- Plane switching is identical
- Column offset calculation is compile-time via macros

### Limitations

- **Aligned mode only:** Mirroring is implemented for 4-pixel aligned sprites
- **Background save unchanged:** Use the same `modex_latch_save_4x16()` for both normal and mirrored sprites
- **Mask not mirrored:** The mask byte applies per-column; for sprites with asymmetric transparency, both directions may need separate masks

### VRAM Savings Example

**Character with walk animation (4 frames per direction):**
- Without mirroring: 8 frames × 320 bytes = 2,560 bytes
- With mirroring: 4 frames × 320 bytes = 1,280 bytes
- **Savings: 1,280 bytes (50%)**

**Multi-character game with 4 characters:**
- Without mirroring: 4 × 8 frames × 320 = 10,240 bytes
- With mirroring: 4 × 4 frames × 320 = 5,120 bytes
- **Savings: 5,120 bytes** - nearly half the sprite cache!
