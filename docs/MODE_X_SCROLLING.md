# Mode X Tile Scrolling Engine

## Overview

This document describes the Mode X (320×200, 256 colors) tile scrolling engine developed for the Retro Game Engine. The engine achieves smooth pixel-perfect scrolling in both directions using VGA hardware registers and a novel horizontal mirroring technique.

## Mode X Basics

### What is Mode X?

Mode X is an "unchained" variant of VGA Mode 13h (320×200, 256 colors):

- **Mode 13h (Chain-4)**: Linear framebuffer, 1 byte = 1 pixel, easy but limited to 64KB visible
- **Mode X (Unchained)**: 4 separate planes, each address = 4 pixels (one per plane), access to full 256KB VRAM

### Mode X Advantages

1. **Hardware scrolling** via CRTC Start Address registers
2. **Page flipping** with multiple display pages
3. **Full VRAM access** (256KB vs 64KB)
4. **Faster filled operations** (write 4 pixels at once)

### Mode X Initialization

```c
/* Start with Mode 13h */
regs.w.ax = 0x0013;
int86(0x10, &regs, &regs);

/* Turn off Chain-4 (Sequencer register 4) */
outp(0x3C4, 0x04);
outp(0x3C5, 0x06);

/* Set 256-color shift mode (GC Mode register, bit 6 MUST be 1) */
outp(0x3CE, 0x05);
outp(0x3CF, 0x40);    /* Write Mode 0 + bit 6 */

/* Disable odd/even mode (GC Misc register) */
outp(0x3CE, 0x06);
outp(0x3CF, 0x05);

/* Enable byte mode in CRTC */
outp(0x3D4, 0x14);
outp(0x3D5, 0x00);    /* Underline Location: turn off doubleword */
outp(0x3D4, 0x17);
outp(0x3D5, 0xE3);    /* Mode Control: byte mode */

/* Set logical width (CRTC Offset register) */
outp(0x3D4, 0x13);
outp(0x3D5, stride / 2);  /* CRTC counts WORDS, so divide by 2 */
```

## Pixel Layout in Mode X

In Mode X, each VRAM address contains **4 pixels** (one from each plane):

```
Address N:
  Plane 0: pixel at screen X = (N % stride) * 4 + 0
  Plane 1: pixel at screen X = (N % stride) * 4 + 1
  Plane 2: pixel at screen X = (N % stride) * 4 + 2
  Plane 3: pixel at screen X = (N % stride) * 4 + 3
```

For a 16×16 tile:
- Width: 16 pixels = 4 bytes per row
- Height: 16 rows
- Total: 64 bytes per tile (compared to 256 in linear mode)

## Hardware Scrolling

### Coarse Scrolling (Start Address)

The CRTC Start Address registers (0x0C high, 0x0D low) specify where the VGA begins reading VRAM for display:

```c
/* Set start address */
outp(0x3D4, 0x0C);
outp(0x3D5, start_addr >> 8);    /* High byte */
outp(0x3D4, 0x0D);
outp(0x3D5, start_addr & 0xFF);  /* Low byte */
```

- **Horizontal scroll**: Increment start_addr by 1 = scroll 4 pixels right
- **Vertical scroll**: Increment start_addr by stride = scroll 1 pixel down

### Fine Horizontal Scrolling (Pel Panning)

For sub-4-pixel horizontal scrolling, use the Attribute Controller Pel Panning register (AC index 0x13):

```c
inp(0x3DA);                      /* Reset AC flip-flop */
outp(0x3C0, 0x13 | 0x20);        /* Index 0x13, keep palette enabled */
outp(0x3C0, pel_pan_value);      /* 0, 2, 4, or 6 */
```

**CRITICAL: In 256-color modes, pel pan values must be DOUBLED!**

| Pixel Offset | Pel Pan Value |
|--------------|---------------|
| 0 pixels     | 0             |
| 1 pixel      | 2             |
| 2 pixels     | 4             |
| 3 pixels     | 6             |

This is because the VGA internally divides by 2 for 256-color modes.

```c
/* Correct calculation */
uint8_t pel_pan = (scroll_x & 3) << 1;  /* Values: 0, 2, 4, 6 */
```

### Complete Scroll Function

```c
static void set_scroll(uint16_t start_addr, uint8_t pel_pan)
{
    _disable();
    
    /* Set start address */
    outp(0x3D4, 0x0C);
    outp(0x3D5, start_addr >> 8);
    outp(0x3D4, 0x0D);
    outp(0x3D5, start_addr & 0xFF);
    
    /* Set pel pan (multiply by 2 for 256-color) */
    inp(0x3DA);
    outp(0x3C0, 0x13 | 0x20);
    outp(0x3C0, (pel_pan & 0x03) << 1);
    
    _enable();
}
```

## The Horizontal Mirroring Technique

### The Problem

VGA Start Address specifies a **linear byte offset**. When reading a scanline, the VGA reads `stride` consecutive bytes. It **cannot wrap within a row**.

With a 21-tile buffer (84 bytes) and 80-byte visible window:
- At `byte_x = 0`: VGA reads bytes 0-79 ✓
- At `byte_x = 4`: VGA reads bytes 4-83 ✓
- At `byte_x = 5`: VGA reads bytes 5-84 ✗ **Crosses into next row!**

This causes tiles to appear **shifted up by one pixel** when scrolling past the buffer boundary.

### The Solution: Stride 168 with Mirroring

Double the stride and mirror all tile data:

```
Stride 168 Layout (per scanline):
┌────────────────────────────────┬────────────────────────────────┐
│  Bytes 0-83 (PRIMARY REGION)   │  Bytes 84-167 (MIRROR REGION)  │
│  21 tiles of actual tile data  │  Exact copy of bytes 0-83      │
└────────────────────────────────┴────────────────────────────────┘
```

**Why it works:**

1. **No row boundary crossing**: With stride 168, `byte_x = 83` + 80 bytes = byte 163, still within the same row (0-167)

2. **Seamless wraparound**: When `byte_x > 83`, the VGA reads into the mirror region, which contains identical data

```
Example: scroll position requiring byte_x = 85
VGA reads bytes 85-164:
  - Bytes 85-167: Mirror of bytes 1-83 (original data)
  
Visual result: Appears as seamless circular scroll!
```

### Implementation

```c
#define SCREEN_STRIDE    168    /* 84 primary + 84 mirror */
#define PRIMARY_BYTES    84     /* 21 tiles × 4 bytes */

/* CRTC offset register (counts words) */
outp(0x3D4, 0x13);
outp(0x3D5, SCREEN_STRIDE / 2);  /* 168 / 2 = 84 */

/* When drawing a tile column, draw to BOTH regions */
static void draw_column(int map_col, int buf_col)
{
    int y;
    for (y = 0; y < MAP_HEIGHT; y++) {
        uint8_t tile_idx = tilemap[y][map_col];
        uint16_t src = TILE_CACHE + tile_idx * TILE_STRIDE;
        uint16_t row_base = y * 16 * SCREEN_STRIDE;
        uint16_t dest_primary = row_base + (buf_col * 4);
        uint16_t dest_mirror = row_base + (buf_col * 4) + PRIMARY_BYTES;
        
        /* Draw to primary region */
        modex_blit_tile(dest_primary, src, SCREEN_STRIDE);
        
        /* Draw to mirror region */
        modex_blit_tile(dest_mirror, src, SCREEN_STRIDE);
    }
}
```

### Calculating Scroll Position

```c
/* Buffer X position wraps within 21 tiles (84 bytes) */
int buf_pixel_x = scroll_x % (TILES_X * 16);  /* 0 to 335 */
uint16_t byte_x = buf_pixel_x >> 2;           /* 0 to 83 */
uint8_t pel_pan = buf_pixel_x & 3;            /* 0 to 3 */

/* Vertical scroll: each pixel row = SCREEN_STRIDE bytes */
uint16_t start_addr = (scroll_y * SCREEN_STRIDE) + byte_x;

set_scroll(start_addr, pel_pan);
```

## Column Streaming

For maps larger than the 21-tile buffer, new columns are streamed as the player scrolls:

```c
int tile_x = scroll_x >> 4;  /* Current leftmost tile column */

if (tile_x != prev_tile_x) {
    if (tile_x > prev_tile_x) {
        /* Scrolling right - draw new column on the right */
        int map_col = tile_x + 20;  /* Column coming into view */
        if (map_col < MAP_WIDTH) {
            int buf_col = map_col % TILES_X;  /* Wrap in circular buffer */
            draw_column(map_col, buf_col);
        }
    } else {
        /* Scrolling left - draw new column on the left */
        int map_col = tile_x;
        if (map_col >= 0) {
            int buf_col = map_col % TILES_X;
            draw_column(map_col, buf_col);
        }
    }
    prev_tile_x = tile_x;
}
```

## Write Mode 1 Tile Blitter

Tiles are stored in a VRAM cache and copied using Write Mode 1 (latch copy):

```asm
; Set Write Mode 1
mov     dx, 3CEh
mov     ax, 0105h      ; GC index 5, value 01
out     dx, ax

; Set 256-color mode (bit 6)
mov     ax, 4005h      ; GC index 5, value 40 | 01 = 41
out     dx, ax

; Copy loop: read fills latches, write copies them
mov     cx, 64         ; 64 bytes per tile (4 bytes × 16 rows)
.copy_loop:
    lodsb              ; Read from source -> fills all 4 plane latches
    stosb              ; Write to dest -> copies all 4 plane latches
    loop .copy_loop
```

This copies all 4 planes simultaneously - extremely fast!

## Memory Layout Summary

```
VRAM Layout (64KB address space × 4 planes = 256KB total):

0x0000 ┌─────────────────────────────────────────────────────┐
       │ Scroll Buffer (stride 168)                          │
       │ Each row: 84 bytes primary + 84 bytes mirror        │
       │ Height: MAP_HEIGHT × 16 pixel rows                  │
       │ For 20-tile-tall map: 20 × 16 × 168 = 53,760 bytes  │
       ├─────────────────────────────────────────────────────┤
0xD200 │ (Approximately - depends on map height)             │
       │ Available for sprites, backgrounds, etc.            │
       ├─────────────────────────────────────────────────────┤
0xF000 │ Tile Cache                                          │
       │ 64 bytes per tile × number of unique tiles          │
       │ Example: 12 tiles × 64 = 768 bytes                  │
0xFFFF └─────────────────────────────────────────────────────┘
```

## Performance Characteristics

| Operation | Cost |
|-----------|------|
| Hardware scroll (no tile crossing) | ~20 cycles (register writes only) |
| Stream one column (20 tiles) | ~40 tile blits (20 primary + 20 mirror) |
| Tile blit (16×16, Write Mode 1) | ~200 cycles |
| Full column stream | ~8,000 cycles |

At 8 MHz, a full column stream takes ~1ms, well within the ~16ms frame budget.

## Files

- `demos/modex_demo/src/ruff_scroll.c` - Complete scrolling demo with Ruff 'n' Tumble style tiles
- `engine/asm/modex/tile_blit.asm` - Write Mode 1 tile blitter
- `docs/MODE_X_SCROLLING.md` - This documentation

## Key Discoveries

1. **256-color pel pan values must be doubled** (0, 2, 4, 6 instead of 0, 1, 2, 3)
2. **Horizontal mirroring eliminates row-boundary glitches** without complex wrap logic
3. **Write Mode 1 is ideal for tile blitting** - copies all 4 planes with single read/write
4. **GC Mode register bit 6 must be set** for correct 256-color operation

## Example Usage

```c
/* Initialize */
modex_init();
setup_palette();

/* Upload tiles to cache */
for (i = 0; i < NUM_TILES; i++) {
    upload_tile(TILE_CACHE + i * 64, tiles[i]);
}

/* Draw initial screen (with mirroring) */
for (y = 0; y < MAP_HEIGHT; y++) {
    for (x = 0; x < 21; x++) {
        draw_tile_mirrored(x, y, tilemap[y][x]);
    }
}

/* Game loop */
while (running) {
    /* Stream columns if needed */
    update_column_streaming();
    
    /* Wait for vblank */
    wait_vblank();
    
    /* Apply scroll */
    int buf_pixel_x = scroll_x % 336;
    uint16_t byte_x = buf_pixel_x >> 2;
    uint8_t pel_pan = buf_pixel_x & 3;
    uint16_t start_addr = scroll_y * 168 + byte_x;
    set_scroll(start_addr, pel_pan);
}
```

## Future Improvements

1. **Vertical mirroring** for unlimited vertical scrolling (shmup-style)
2. **Dirty rectangle optimization** for partial screen updates
3. **Sprite layer** with background save/restore
4. **Parallax scrolling** using split-screen CRTC tricks
