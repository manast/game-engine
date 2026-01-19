# Mode X Sprite Engine Design

## Overview

Mode X (320x240 or 320x200, 256 colors) uses the VGA's unchained planar mode for efficient sprite rendering with pixel-perfect positioning.

## Mode X vs Mode 0Dh Comparison

| Feature | Mode 0Dh (16-color) | Mode X (256-color) |
|---------|--------------------|--------------------|
| Resolution | 320x200 | 320x200 or 320x240 |
| Colors | 16 | 256 |
| Bits per pixel | 4 (planar) | 8 (planar) |
| Pixels per byte | 2 (but across planes) | 1 |
| Plane organization | All planes at same pixel | Planes hold every 4th pixel |
| 16×16 sprite size | 128 bytes (+ 128 mask) | 256 bytes |
| Pixel-perfect movement | Bit shifting required | Plane selection only |
| Transparency | Hardware Bit Mask | Software (color 0 check) |
| Double buffering | Limited (~32KB visible) | Easy (64KB = 2 pages) |

## Memory Layout

### VGA Address Calculation

```
For pixel at (x, y):
  plane  = x & 3           (0, 1, 2, or 3)
  offset = y * 80 + (x >> 2)

Screen stride: 80 bytes (320 pixels / 4 planes)
```

### VRAM Organization (320x200)

```
Page 0 (Visible):     0x0000 - 0x3E7F  (16000 bytes per plane × 4 = 64000 total)
Page 1 (Back buffer): 0x3E80 - 0x7CFF  (16000 bytes per plane × 4 = 64000 total)
Sprite Cache:         0x7D00 - 0xFFFF  (~33KB for sprites/tiles)
```

### VRAM Organization (320x240)

```
Page 0 (Visible):     0x0000 - 0x4AFF  (19200 bytes per plane × 4 = 76800 total)
Page 1 (Back buffer): 0x4B00 - 0x95FF  (19200 bytes per plane × 4 = 76800 total)
Sprite Cache:         0x9600 - 0xFFFF  (~27KB for sprites/tiles)
```

## Sprite Storage Format

### Planar Sprite Format (256 bytes for 16×16)

Unlike Mode 0Dh where all 4 planes contribute to one pixel's color, in Mode X each plane holds every 4th pixel column:

```
16×16 Sprite (256 bytes total, 64 bytes per plane):
┌──────────────────────────────────────────────────────┐
│ Plane 0: Columns 0,4,8,12  → 4 bytes × 16 rows = 64B │
│ Plane 1: Columns 1,5,9,13  → 4 bytes × 16 rows = 64B │
│ Plane 2: Columns 2,6,10,14 → 4 bytes × 16 rows = 64B │
│ Plane 3: Columns 3,7,11,15 → 4 bytes × 16 rows = 64B │
└──────────────────────────────────────────────────────┘
```

### Linear to Planar Conversion

```c
// Convert linear 16×16 sprite (256 bytes) to planar format
void sprite_to_planar(const uint8_t *linear, uint8_t *planar) {
    for (int plane = 0; plane < 4; plane++) {
        uint8_t *dest = planar + plane * 64;
        for (int row = 0; row < 16; row++) {
            for (int col = 0; col < 4; col++) {
                // Column = plane + col*4 (0,4,8,12 for plane 0, etc.)
                dest[row * 4 + col] = linear[row * 16 + plane + col * 4];
            }
        }
    }
}
```

## Pixel-Perfect Positioning (The Key Advantage)

### The Problem in Mode 0Dh

A 16-pixel sprite at x=5 requires bit-shifting:
- Pixel data must be shifted right 5 bits
- Sprite spans 3 bytes instead of 2
- Complex 24-bit rotation per row

### The Solution in Mode X

A 16-pixel sprite at x=5:
- Plane 0 gets columns 0,4,8,12 → starts at plane (5+0)&3 = 1
- Plane 1 gets columns 1,5,9,13 → starts at plane (5+1)&3 = 2
- etc.

```c
// Mode X: Position a sprite at any X coordinate
void blit_sprite(uint16_t dest_offset, uint8_t start_plane, 
                 const uint8_t *sprite_data) {
    // Rotate which plane gets which sprite column
    for (int p = 0; p < 4; p++) {
        int src_plane = (p + 4 - start_plane) & 3;
        select_write_plane(1 << p);
        copy_plane_data(dest_offset, sprite_data + src_plane * 64);
    }
}
```

**No bit shifting!** Just change which source plane maps to which destination plane.

## Transparency Handling

### Mode 0Dh (Hardware)

```c
// VGA Bit Mask register does the work
outp(0x3CE, 0x08);    // Bit Mask index
outp(0x3CF, mask);    // 1=write sprite, 0=keep background
```

### Mode X (Software)

```c
// Check each pixel for color 0 (transparent)
for each pixel:
    if (sprite_pixel != 0) {
        vram[dest] = sprite_pixel;
    }
```

This seems slower, but:
1. No mask data storage needed (saves 50% sprite memory)
2. Can be optimized with REP SCASB to find runs
3. Solid sprites skip the check entirely

### Optimized Transparent Blit

```asm
; For each byte (pixel):
lodsb                   ; AL = sprite pixel
or al, al               ; Check for 0
jz .skip                ; Skip if transparent
stosb                   ; Write pixel
jmp .next
.skip:
inc di                  ; Skip destination
.next:
```

Or using LODS/CMPS tricks for batching.

## Double Buffering

### Page Flip (Eliminates Tearing)

```c
// Two pages: 0x0000 and 0x3E80 (for 320x200)
static uint16_t g_visible_page = 0x0000;
static uint16_t g_draw_page = 0x3E80;

void flip_pages(void) {
    // Wait for vertical retrace
    while (inp(0x3DA) & 0x08);
    while (!(inp(0x3DA) & 0x08));
    
    // Set new start address
    outpw(0x3D4, (g_visible_page & 0xFF00) | 0x0C);  // High byte
    outpw(0x3D4, ((g_visible_page << 8) & 0xFF00) | 0x0D);  // Low byte
    
    // Swap
    uint16_t temp = g_visible_page;
    g_visible_page = g_draw_page;
    g_draw_page = temp;
}
```

### Advantages Over Race-the-Beam

1. **No tearing ever** - entire frame is drawn before flip
2. **No Y-sorting required** - draw order doesn't matter
3. **Simpler code** - no background save/restore needed
4. **Deterministic timing** - not racing anything

### Hybrid Approach (Save VRAM)

If you need more sprite cache, use single-buffer with dirty rectangles:
1. Track which screen regions changed
2. Restore only those regions from a clean tilemap copy
3. Redraw sprites in dirty regions

## Sprite Rendering Pipeline

### Double-Buffered (Recommended)

```
Each Frame:
1. Clear back buffer (or restore from tilemap)
2. Draw tilemap to back buffer (if scrolling)
3. Draw all sprites to back buffer (any order)
4. Wait for VBLANK
5. Flip pages
```

### Single-Buffered (More Cache Space)

```
Each Frame:
1. Wait for VBLANK start
2. Restore sprite backgrounds (Y-sorted, top to bottom)
3. Save new backgrounds
4. Draw sprites (Y-sorted)
5. Complete before beam catches up
```

## API Design

### Initialization

```c
// Set Mode X (320x200 or 320x240)
retro_error_t retro_modex_init(uint16_t height);  // 200 or 240

// Get page offsets
uint16_t retro_modex_get_visible_page(void);
uint16_t retro_modex_get_draw_page(void);
void retro_modex_flip(void);
```

### Sprite Management

```c
// Upload sprite to VRAM cache (auto-converts to planar)
retro_error_t retro_modex_sprite_upload(
    uint16_t sprite_id,
    const uint8_t *linear_data,  // 256 bytes for 16×16
    uint8_t width,               // Must be multiple of 4
    uint8_t height
);

// Blit sprite (handles plane rotation for any X)
void retro_modex_sprite_blit(
    int16_t x, int16_t y,
    uint16_t sprite_id,
    uint8_t flags  // FLIP_H, FLIP_V, etc.
);

// Blit with transparency (color 0 = transparent)
void retro_modex_sprite_blit_masked(
    int16_t x, int16_t y,
    uint16_t sprite_id,
    uint8_t flags
);
```

### Batch Operations

```c
typedef struct {
    int16_t x, y;
    uint16_t sprite_id;
    uint8_t flags;
} retro_modex_sprite_t;

// Batch blit (optimizes plane switches)
void retro_modex_sprite_batch(
    const retro_modex_sprite_t *sprites,
    uint16_t count
);
```

### Tilemap Integration

```c
// Draw tilemap region to current draw page
void retro_modex_tilemap_draw(
    const retro_tilemap_t *tilemap,
    int16_t scroll_x, int16_t scroll_y
);
```

## Performance Comparison

### 16×16 Sprite Blit (Estimated Cycles)

| Operation | Mode 0Dh Aligned | Mode 0Dh Shifted | Mode X |
|-----------|-----------------|------------------|--------|
| Setup | ~50 | ~50 | ~30 |
| Per row (opaque) | ~40 | ~80 | ~60 |
| Per row (masked) | ~60 | ~120 | ~80 |
| **Total (opaque)** | **~690** | **~1330** | **~990** |
| **Total (masked)** | **~1010** | **~1970** | **~1310** |

Mode X is:
- ~30% slower than aligned Mode 0Dh
- ~50% faster than shifted Mode 0Dh
- Consistent speed regardless of X position

### Practical Impact

For a game with 32 sprites:
- Mode 0Dh (all aligned): 32,320 cycles
- Mode 0Dh (50% shifted): 47,840 cycles  
- Mode X: 41,920 cycles

**Mode X wins when sprites move freely**, which is most games.

## Implementation Checklist

- [ ] `retro_modex_init()` - Set Mode X, configure CRTC
- [ ] `retro_modex_flip()` - Page flip with VBLANK sync
- [ ] `retro_modex_clear()` - Fast page clear
- [ ] `retro_modex_sprite_upload()` - Linear to planar conversion
- [ ] `retro_modex_sprite_blit()` - Opaque blit with plane rotation
- [ ] `retro_modex_sprite_blit_masked()` - Transparent blit
- [ ] `retro_modex_sprite_batch()` - Optimized batch rendering
- [ ] ASM blitters for hot paths
- [ ] Benchmark demo for comparison
