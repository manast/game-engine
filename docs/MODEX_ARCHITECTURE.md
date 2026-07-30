# Mode X Subsystem Architecture

## Overview

This document describes the Mode X (320×200×256) scrolling and sprite engine architecture.
Mode X is used for games requiring 256 colors (platformers, RPGs, etc.) as opposed to
Mode 0Dh which provides only 16 colors but faster tile operations.

## Design Principles

### 1. Render Schedules

The single-buffer frame subsystem races the beam:

1. Wait for VBLANK start
2. Apply scroll registers (CRTC Start Address + Pel Pan)
3. Restore sprite backgrounds (top-to-bottom by Y)
4. Save new backgrounds (top-to-bottom)
5. Draw sprites (top-to-bottom)
6. Stream tiles (safe - new tiles are off-screen)

This saves ~64KB VRAM (no second page needed in Mode X).

The page-aware vertical-scroller demos use two narrow page regions in the
256-byte stride. They finish all work on the hidden page, then latch its CRTC
address during VBLANK. In both schedules, tile transfers and RAM-sprite
transfers remain independent.

### 2. Horizontal Mirroring for Seamless Scroll

Mode X uses a **168-byte stride** (84 primary + 84 mirror) for horizontal scrolling:

```
Each Scanline (168 bytes):
┌────────────────────────────────┬────────────────────────────────┐
│  Bytes 0-83 (PRIMARY REGION)   │  Bytes 84-167 (MIRROR REGION)  │
│  21 tile columns (336 pixels)  │  Exact copy of primary region  │
└────────────────────────────────┴────────────────────────────────┘
```

**Why mirroring?**
- VGA Start Address is LINEAR - reads `stride` consecutive bytes
- Without mirroring: at scroll position 82, VGA reads bytes 82-161, crossing into next row!
- With mirroring: VGA can start anywhere 0-167 and read 80 bytes safely

**Mirroring optimization:**
- Don't mirror entire rows (too slow: 168 × 200 = 33,600 VRAM ops)
- Mirror ONLY the column that changed when streaming new tiles
- Column mirror: 4 bytes × 200 rows = 800 VRAM ops (42× faster)

### 3. Mode X vs Mode 0Dh Differences

| Feature | Mode 0Dh (16-color) | Mode X (256-color) |
|---------|---------------------|---------------------|
| Colors | 16 | 256 |
| Bytes per pixel | 0.5 (4 bits) | 1 (8 bits in 4 planes) |
| Stride (standard) | 40 bytes | 80 bytes |
| Stride (mirrored) | 84 bytes | 168 bytes |
| Pel pan range | 0-7 (8 pixels) | 0-3 (4 pixels) |
| Coarse scroll unit | 8 pixels | 4 pixels |
| Tile cache efficiency | 128 bytes/tile | 64 bytes/tile* |
| Write Mode 1 copy | All 4 planes | All 4 planes |

*Mode X tiles are 64 bytes because 16×16 pixels ÷ 4 planes × 1 byte = 64 bytes packed.

### 4. VRAM Layout (Mode X Horizontal Scroller)

```
0x0000 ┌──────────────────────────────────────────┐
       │ SCROLL BUFFER                            │
       │ 168 bytes/row × 200 rows = 33,600 bytes  │
       │                                          │
       │ Each row: 84 primary + 84 mirror         │
0x8340 ├──────────────────────────────────────────┤
    │ OPTIONAL VRAM SPRITE SCRATCH              │
    │ Only for VRAM-backed sprite paths         │
       │                                          │
       │ Each 16×16 sprite = 64 bytes             │
       │ Can store ~190 backgrounds               │
0xB000 ├──────────────────────────────────────────┤
       │ TILE + SPRITE CACHE                      │
       │ ~20KB for graphics data                  │
       │                                          │
       │ Each 16×16 tile = 64 bytes (packed)      │
       │ Can cache ~320 tiles/sprites             │
0xFFFF └──────────────────────────────────────────┘
```

### VRAM-Resident Logical Tile Animation

The tilemap can bind a logical tile index to an allocator-owned VRAM strip.
This is useful for star phases, machinery, doors, hazards, and map-bound ground
enemies such as turrets. Frame pixels remain in VRAM; an update only changes
the source offset and marks that logical tile dirty on both render pages.

Two strip layouts are supported:

| Use | Frame byte stride | Allocation example |
|-----|-------------------|--------------------|
| One-pixel vertical phases | `screen_stride` | `4 x 32` duplicated tile |
| Full 16x16 frames, side-by-side | `4` | `(frame_count * 4) x 16` |
| Full 16x16 frames, vertically stacked | `16 * screen_stride` | `4 x (frame_count * 16)` |

Use `retro_modex_tilemap_add_tile_animation()` for scanline phases and
`retro_modex_tilemap_add_tile_animation_strided()` for arbitrary frame strips.
Every map cell using the same logical tile index animates in lockstep. Assign a
separate logical tile index when a ground unit needs independent visual state;
use the entity/collision systems as usual for independently moving or killable
gameplay objects.

Sprite pixel storage and background storage are independent. A sprite may keep
its pixels in RAM while saving each page's background in a strided `5 x 16`
VRAM slot. Write Mode 1 then transfers all four planes together. Use a separate
slot for each display page and retain the 320-byte far-RAM backend only when
the VRAM sideband cannot hold the required pool.

```c
retro_sprite_batch_execute_restore_ram(&batch); /* Optional RAM fallback */

modex_set_write_mode_1();
retro_sprite_batch_execute_restore_no_mode(&batch);
retro_modex_tilemap_stream_tiles_page_no_mode(&tilemap, page, &pageflip);
retro_modex_tilemap_redraw_animated_page_no_mode(&tilemap, page, &pageflip);
retro_sprite_batch_execute_save_no_mode(&batch);
modex_restore_write_mode_0();

retro_sprite_batch_execute_save_ram(&batch);    /* Optional RAM fallback */
retro_sprite_batch_execute_draw(&batch);
```

This gives one transition into Write Mode 1 and one transition back to Write
Mode 0 per frame. Sprite background transfers, tile streaming, and animated
cell redraws share that latch-copy window; RAM sprite pixels are still drawn
with four plane-batched destination passes.

## Subsystem Hierarchy

```
┌─────────────────────────────────────────────────────────────────┐
│                     GAME CODE                                   │
│  - Handle input                                                 │
│  - Update player/enemy positions                                │
│  - Submit sprites via frame_add_sprite()                        │
└─────────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────────┐
│                 FRAME SUBSYSTEM (modex_frame.h)                 │
│  - Coordinates timing between scroll and sprites                │
│  - Sorts sprites by Y for beam racing                           │
│  - Calls scroll_apply() during VBLANK                           │
│  - Calls scroll_update() after VBLANK                           │
│  - Manages sprite background save/restore                       │
└─────────────────────────────────────────────────────────────────┘
                              │
              ┌───────────────┴───────────────┐
              ▼                               ▼
┌─────────────────────────┐     ┌─────────────────────────┐
│ SCROLL (modex_scroll.h) │     │ BLITTER (modex_blit.h)  │
│ - Circular tile buffer  │     │ - Write Mode 1 copies   │
│ - Tile streaming        │     │ - modex_blit_tile()     │
│ - CRTC register setup   │     │ - modex_blit_column()   │
│ - Pel pan calculation   │     │ - modex_blit_row()      │
└─────────────────────────┘     └─────────────────────────┘
```

## Frame Timing (Page-Aware Vertical Scroller)

```
┌─────────────────────────────────────────────────────────────────────────┐
│ DISPLAY PERIOD: BUILD THE HIDDEN PAGE                                   │
│ ┌─────────────────────────────────────────────────────────────────────┐ │
│ │ 1. Process input and update gameplay                               │ │
│ │    Submit all visible sprite parts to the RAM batch                 │ │
│ └─────────────────────────────────────────────────────────────────────┘ │
│ ┌─────────────────────────────────────────────────────────────────────┐ │
│ │ 2. Restore RAM sprite backgrounds                                  │ │
│ │    Write Mode 0: system RAM -> hidden page VRAM                     │ │
│ └─────────────────────────────────────────────────────────────────────┘ │
│ ┌─────────────────────────────────────────────────────────────────────┐ │
│ │ 3. Stream/redraw tiles in one Write Mode 1 window                  │ │
│ │    VRAM cache -> hidden page VRAM via VGA latches                   │ │
│ └─────────────────────────────────────────────────────────────────────┘ │
│ ┌─────────────────────────────────────────────────────────────────────┐ │
│ │ 4. Save backgrounds, then draw sprites                             │ │
│ │    VRAM -> RAM capture; RAM -> VRAM plane-batched draw              │ │
│ └─────────────────────────────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────────────────┐
│ VBLANK PERIOD                                                           │
│ ┌─────────────────────────────────────────────────────────────────────┐ │
│ │ 5. Latch the completed page and scroll registers                   │ │
│ │    retro_pageflip_flip() waits for VBLANK before CRTC writes        │ │
│ └─────────────────────────────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────────────────────────────┘
```

## Tile Streaming Logic

### Why While Loops Instead of If Statements

Original code (broken for fast scroll):
```c
if (prev_right_tile < right_tile) {
    prev_right_tile++;
    draw_column(prev_right_tile, ...);  /* Only draws ONE column! */
}
```

Fixed code (handles multi-tile jumps):
```c
while (prev_right_tile < right_tile) {
    prev_right_tile++;
    draw_column(prev_right_tile, ...);  /* Draws ALL needed columns */
}
```

**Scenario:** Player teleports or scrolls 48 pixels in one frame (3 tiles).
- `if` statement: Only draws 1 column, leaves 2 columns undrawn → visual glitch
- `while` loop: Draws all 3 columns → correct display

### Streaming Both Edges

For horizontal scrolling, must track BOTH edges:
```c
/* Track left and right tile indices */
int prev_tile_x = 0;           /* Leftmost visible tile */
int prev_right_tile = 20;      /* Rightmost visible tile (320/16) */

/* Each frame: */
int tile_x = scroll_x >> 4;
int right_tile = (scroll_x + SCREEN_WIDTH) >> 4;

/* Scroll RIGHT: new columns on right */
while (prev_right_tile < right_tile) {
    prev_right_tile++;
    draw_column(prev_right_tile, ...);
}

/* Scroll LEFT: new columns on left */
while (prev_tile_x > tile_x) {
    prev_tile_x--;
    draw_column(prev_tile_x, ...);
}

/* Update trackers for direction changes */
if (tile_x > prev_tile_x) prev_tile_x = tile_x;
if (right_tile < prev_right_tile) prev_right_tile = right_tile;
```

Same pattern for vertical scrolling with `prev_tile_y` and `prev_bottom_tile`.

## File Organization

### Headers (engine/include/retro/)

| File | Purpose |
|------|---------|
| `modex_frame.h` | Frame manager - coordinates scroll + sprites |
| `modex_scroll.h` | Scroll state and tile streaming API |
| `modex_blit.h` | Tile blitter function declarations |

### Implementation (engine/src/modex/)

| File | Purpose |
|------|---------|
| `modex_frame.c` | Frame execution, sprite sorting, timing |
| `modex_scroll.c` | Scroll logic, tile boundary tracking |
| `modex.c` | Mode X init/shutdown, basic VGA ops |

### Assembly (engine/asm/modex/)

| File | Purpose | Status |
|------|---------|--------|
| `tile_blit.asm` | Tile copy routines (Write Mode 1) | ✅ Working |

### Demos (demos/modex_demo/src/)

| File | Purpose |
|------|---------|
| `ruff_scroll.c` | Full-featured Ruff 'n' Tumble style demo |
| `frame_demo.c` | Clean reference using frame subsystem pattern |

## Implementation Status

### Complete ✅

- [x] Mode X initialization (unchained, stride 168)
- [x] Horizontal mirroring technique
- [x] Write Mode 1 tile blitter (ASM)
- [x] Column and row batch blitters (ASM)
- [x] Tile streaming with while loops
- [x] CRTC Start Address + Pel Pan scroll
- [x] Frame subsystem API design
- [x] Sprite sorting by Y coordinate

### Stub (needs ASM) ⏳

- [x] RAM and VRAM sprite batch paths
- [x] VRAM-to-RAM background save for RAM sprites
- [x] RAM-to-VRAM background restore for RAM sprites
- [x] Write Mode 1 VRAM backgrounds for RAM-pixel sprites
- [x] Sprite cache management

### Future Enhancements 🔮

- [x] Vertical scroller mode (shmups)
- [x] Composite sprites from 16x16 parts
- [ ] Opaque vs masked sprite selection
- [ ] Parallax scrolling layers
- [x] Palette cycling during VBLANK

## Key Insights

### 1. Pel Panning Difference
- Mode 0Dh: 8 sub-pixel positions (0-7)
- Mode X: 4 sub-pixel positions (0-3), shifted left by 1 bit in AC register

### 2. Write Mode 1 is Mandatory
- All VRAM-to-VRAM copies use Write Mode 1
- Read fills latches, write copies latches to all 4 planes
- `movsb` not `movsw` - word operations break latch behavior

### 3. Circular Buffer Math
```c
/* Buffer is 21 tiles wide (for 20 visible + 1 partial) */
#define TILES_X 21

/* Map column to buffer column (circular) */
int buf_col = map_col % TILES_X;

/* Buffer pixel position for scroll */
int buf_pixel_x = scroll_x % (TILES_X * 16);  /* 0-335 */

/* CRTC byte offset within row */
int byte_x = buf_pixel_x >> 2;  /* 0-83 */

/* Pel pan (fine scroll 0-3 pixels) */
int pel_pan = buf_pixel_x & 3;
```

### 4. Sprite Y-Sort Justification
Sprites sorted by Y coordinate serve two purposes:
1. **Correct overlap**: Lower sprites (higher Y) draw on top
2. **Beam racing**: Process top sprites first before beam reaches them

Insertion sort is optimal because:
- Small N (typically <64 sprites)
- Nearly sorted (sprites don't change order much frame-to-frame)
- O(n) best case for already-sorted data

## Common Pitfalls

### 1. Forgetting Mirror Region
When drawing new tile columns, MUST draw to both regions:
```c
/* Primary region */
modex_blit_column(dest_primary, col_tile_offsets, num_tiles, SCREEN_STRIDE);
/* Mirror region (+84 bytes) */
modex_blit_column(dest_primary + 84, col_tile_offsets, num_tiles, SCREEN_STRIDE);
```

### 2. Wrong Pel Pan Calculation
Mode X pel pan is shifted left 1 bit:
```c
/* WRONG */
outp(VGA_AC_INDEX, pel_pan);

/* CORRECT */
outp(VGA_AC_INDEX, pel_pan << 1);
```

### 3. Scroll Registers During Display
Setting CRTC Start Address outside VBLANK causes tearing.
Always wait for VBLANK first:
```c
while ((inp(0x3DA) & 0x08) != 0);  /* Wait for display */
while ((inp(0x3DA) & 0x08) == 0);  /* Wait for VBLANK */
/* NOW safe to set scroll registers */
```

### 4. If vs While for Tile Streaming
```c
/* BROKEN: Only handles 1 tile per frame */
if (prev_right_tile < right_tile) { ... }

/* CORRECT: Handles any scroll speed */
while (prev_right_tile < right_tile) { ... }
```

## References

- `demos/modex_demo/src/ruff_scroll.c` - Working reference implementation
- `engine/asm/modex/tile_blit.asm` - Production ASM blitters
- `AGENTS.md` - Engine-wide development guidelines
