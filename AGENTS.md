# Retro Game Engine - Development Guidelines

## Quick Reference - Extended Documentation

For detailed architecture documentation, see:

| Document | Topic |
|----------|-------|
| [docs/MODEX_ARCHITECTURE.md](docs/MODEX_ARCHITECTURE.md) | Mode X (256-color) scroll/sprite subsystems |
| [docs/MODEX_GAME_LOOP.md](docs/MODEX_GAME_LOOP.md) | Frame timing diagrams and VRAM layout |
| [docs/MODEX_SPRITE_BLITTING.md](docs/MODEX_SPRITE_BLITTING.md) | Sprite rendering modes (aligned vs precise) |
| [docs/SPRITE_CACHE_ARCHITECTURE.md](docs/SPRITE_CACHE_ARCHITECTURE.md) | Plane 0 sprite cache for 4× capacity |
| [docs/SPRITE_BATCH.md](docs/SPRITE_BATCH.md) | Batch sprite renderer for 10× fewer VGA switches |
| [docs/MODEX_CACHE_SYSTEM.md](docs/MODEX_CACHE_SYSTEM.md) | Sprite cache manager with automatic spacing |
| [docs/VRAM_ASSETS.md](docs/VRAM_ASSETS.md) | VRAM asset manager with sheets, level integration |
| [docs/PALETTE_SYSTEM.md](docs/PALETTE_SYSTEM.md) | Palette cycling, fade, and flash effects |
| [docs/COLLISION_SYSTEM.md](docs/COLLISION_SYSTEM.md) | Collision detection API and physics |
| [docs/CAMERA_SYSTEM.md](docs/CAMERA_SYSTEM.md) | Camera follow modes, shake effects, auto-scroll |
| [docs/ENTITY_SYSTEM.md](docs/ENTITY_SYSTEM.md) | Entity lifecycle (health, death, respawn) |
| [docs/LEVEL_SYSTEM.md](docs/LEVEL_SYSTEM.md) | Level goals, completion conditions, progression |
| [docs/PATH_SYSTEM.md](docs/PATH_SYSTEM.md) | Keyframe-based path movement for enemies |
| [docs/SPAWN_SYSTEM.md](docs/SPAWN_SYSTEM.md) | Trigger-based enemy spawning for scrollers |

## Core Design Principles

### SMOOTH SCROLLING - Critical Loop Order

**Reference implementation:** `demos/modex_demo/src/test_tilemap.c`

The main loop order is CRITICAL for smooth scrolling. DO NOT CHANGE:

```c
while (running) {
    /* 1. Poll input (fast, non-blocking) */
    retro_keyboard_update();
    
    /* 2. Process input, calculate new scroll position */
    if (retro_key_down(KEY_RIGHT)) scroll_x += SCROLL_SPEED;
    // ... etc
    
    /* 3. Update tilemap state */
    retro_modex_tilemap_set_scroll(&tilemap, scroll_x, scroll_y);
    
    /* 4. Wait for VBLANK - prevents tearing */
    wait_vblank();
    
    /* 5. Apply hardware scroll (MUST be during VBLANK!) */
    retro_modex_tilemap_apply_scroll(&tilemap);
    
    /* 6. Stream new tiles (draws off-screen, safe after scroll) */
    retro_modex_tilemap_stream_tiles(&tilemap);
}
```

**Why this order works:**
- VBLANK wait prevents screen tearing
- Hardware scroll (CRTC + Pel Pan) is instant, no visible transition
- Tile streaming happens AFTER scroll applied, so new tiles are off-screen
- Direct keyboard via INT 9h gives responsive, simultaneous key input

**DO NOT:**
- Stream tiles before `wait_vblank()` - causes visible tile popping
- Apply scroll outside VBLANK - causes horizontal tearing
- Use `kbhit()/getch()` - causes input lag and can't detect multiple keys

### NO Double Buffering / NO Page Flipping - EVER

**THIS ENGINE DOES NOT USE DOUBLE BUFFERING OR PAGE FLIPPING.**

This is a fundamental design decision. Do not use `retro_modex_flip()` or any page-based rendering. Instead, we race the raster beam:

1. Wait for VBLANK start
2. Restore sprite backgrounds (top-to-bottom, by Y coordinate)
3. Save new backgrounds (top-to-bottom)
4. Draw sprites (top-to-bottom)
5. Complete before the beam catches up

**Why no double buffering:**
- Saves ~16KB VRAM (no second page needed)
- More VRAM available for sprite/tile cache
- Reduces memory bandwidth
- Authentic retro technique used on Amiga, Atari ST, etc.
- Simpler mental model: what you draw is what you see

**VRAM Layout for 320x200 Mode X (single page):**
```
0x0000 - 0x3E7F: Visible screen (16000 bytes)
0x3E80 - 0x7CFF: Available for sprite/tile cache
0x7D00 - 0xFFFF: Additional cache space (~33KB total cache)
```

**DO NOT:**
- Use `retro_modex_flip()` or `retro_modex_flip_nosync()`
- Draw to a "back buffer" and swap
- Use PAGE1 offset (0x3E80) as a drawing target
- Use any engine functions that assume double buffering

### VGA Hardware Write Modes

Use VGA hardware for all VRAM operations:

#### Write Mode 0 (Default)
- CPU data written to planes selected by Map Mask (port 3C4h index 2)
- Combined with latches via Bit Mask (port 3CEh index 8)
- Used for: masked sprite blitting

#### Write Mode 1 (Latch Copy)
- Read from VRAM fills latches, write copies latches to destination
- **Used for: background save/restore (VRAM-to-VRAM copy)**
- Extremely fast, no CPU data transfer needed
- Set via GC Mode register (port 3CEh index 5)

#### Write Mode 2 (Color Fill)
- 4-bit color value replicated to all planes
- Combined with latches via Bit Mask
- Used for: filled rectangles, clearing

### Background Save/Restore with Write Mode 1

```c
/* Set Write Mode 1 */
outp(0x3CE, 0x05);      /* GC index 5 = Mode register */
outp(0x3CF, 0x01);      /* Write Mode 1 */

/* Enable all planes */
outp(0x3C4, 0x02);      /* Map Mask index */
outp(0x3C5, 0x0F);      /* All 4 planes */

/* Copy: read fills latches, write copies them */
volatile uint8_t dummy = vram[src];  /* Read -> fills latches */
vram[dst] = dummy;                    /* Write -> copies latches */
```

**Important stride handling:**
- Screen stride: 40 bytes per row (320 pixels / 8)
- Scratch storage: packed (2 bytes per row for 16-pixel wide sprite)
- Save: `src += SCREEN_STRIDE`, `dst += 2`
- Restore: `src += 2`, `dst += SCREEN_STRIDE`

### Masked Sprite Blitting with VGA Hardware

The blitter uses GC Bit Mask register (index 8) for transparency:

```c
/* For each byte: */
outp(0x3CE, 0x08);           /* GC Bit Mask index */
outp(0x3CF, mask_byte);      /* Set mask (1=write, 0=preserve) */

dummy = vram[dest];          /* Read destination -> fills latches */
vram[dest] = src_byte;       /* Write -> VGA blends with latches */
```

The VGA hardware computes: `result = (latched & ~mask) | (written & mask)`

### Write Mode 3 - Fast Font/Text Rendering

Write Mode 3 is ideal for rendering text over scrolling backgrounds:

```c
/* Write Mode 3 Operation */
/* CPU data ANDed with Bit Mask = Final mask */
/* Where Final mask = 1: Set/Reset color written */
/* Where Final mask = 0: Latched background preserved */

outp(0x3CE, 0x00); outp(0x3CF, fg_color);  /* Set/Reset = text color */
outp(0x3CE, 0x01); outp(0x3CF, 0x0F);      /* Enable Set/Reset all planes */
outp(0x3CE, 0x05); outp(0x3CF, 0x03);      /* Write Mode 3 */
outp(0x3CE, 0x08); outp(0x3CF, 0xFF);      /* Bit Mask (font ANDs with this) */

/* For each font byte: */
dummy = vram[dest];        /* Read -> latches background */
vram[dest] = font_byte;    /* Write -> VGA applies color where bit=1 */
```

**Key advantages for text:**
1. **No software masking** - VGA hardware handles transparency
2. **All planes at once** - color via Set/Reset (no plane switching)
3. **Background preserved** - scrolling tilemap stays intact
4. **Font byte IS the mask** - 1 bits = text color, 0 bits = background
5. **Ultra-fast** - one read + one write per font byte

**Font storage:** 8xN bitmap fonts (8 pixels wide, N pixels tall)
- 8x8: 2KB (256 chars × 8 bytes)
- 8x14: 3.5KB (VGA BIOS default)
- 8x16: 4KB (VGA BIOS extended)

### Sprite Rendering Order

Sprites MUST be sorted by Y coordinate and processed top-to-bottom:
1. Ensures correct overlap (sprites lower on screen draw on top)
2. Allows racing the beam (process before scanline is displayed)

### Memory Layout (Mode 0Dh: 320x200x16)

- Segment: A000h
- **VGA Address Space:** Single 64KB address space with 4 planes (256KB total storage)
- All 4 planes exist at every address simultaneously
- Scratch area for backgrounds: varies by scrolling mode

### Memory Layout (Mode X: 320x200x256)

See [docs/MODEX_ARCHITECTURE.md](docs/MODEX_ARCHITECTURE.md) for complete Mode X documentation.

Key differences from Mode 0Dh:
- **256 colors** instead of 16
- **80 bytes/row** standard stride (vs 40)
- **168 bytes/row** with horizontal mirroring (vs 84)
- **Pel pan 0-3** instead of 0-7 (4 vs 8 sub-pixel positions)
- **64 bytes per tile** (vs 128) due to different pixel format

Mode X VRAM layout (Horizontal mode, stride 168):
```
0x0000: Scroll buffer (168 × 200 = 33,600 bytes)
0x8340: Sprite scratch (~12KB)
0xB000: Tile/sprite cache (~20KB)
```

Mode X VRAM layout (Vertical mode, stride 96):
```
0x0000: Scroll buffer (96 × 232 = 22,272 bytes)
0x5700: Tile/sprite cache (173KB across all 4 planes)
```
Formula: Buffer = (320 + H_SLACK×2) × (200 + V_BUFFER) bytes

## Dual-Architecture Scrolling System

### Overview

The engine supports **two distinct scrolling architectures**, optimized for different game genres:

1. **Horizontal Scroller Mode** - Unlimited horizontal scrolling, limited vertical height
2. **Vertical Scroller Mode** - Unlimited vertical scrolling, limited horizontal scrolling

The system **automatically selects** the appropriate mode based on tilemap dimensions and validates compatibility.

### Architecture Comparison Table

| Feature | Horizontal Mode | Vertical Mode (Wide Stride) |
|---------|-----------------|----------------------------|
| **Stride** | 168 bytes (84 primary + 84 mirror) | 256 bytes (interleaved cache) |
| **Visible Width** | 320 pixels (40 bytes) | 320-384 pixels (80-96 bytes) |
| **Horizontal Scroll** | Unlimited (circular buffer + mirroring) | Limited (±32 pixels in slack area) |
| **Vertical Scroll** | Limited (configurable: 22-47 tile rows) | Unlimited (16-tile circular buffer) |
| **Cache Location** | Top of VRAM (configurable) | Right side of each row (interleaved) |
| **Cache Size** | 1KB-32KB | ~40KB (160 bytes × 256 rows) |
| **64KB Wrap** | Partial (depends on cache) | **Exact** (256×256 = 64KB) |
| **Trade-off** | More cache → less vertical rows | Fixed 16-tile buffer, large cache |
| **Best For** | Metroid, Castlevania, platformers | Shoot 'em ups, vertical arcade |
| **Reference** | `test_tilemap.c` | `shmup_demo2.c` |

### Horizontal Scroller Mode (168-byte stride with mirroring)

```
Memory Layout:
┌─────────────────────────────────────────────────────────────┐
│ 0x0000 - (cache_base-1): Scroll Buffer                      │
│                  Each row: 42 bytes primary + 42 bytes mirror│
├─────────────────────────────────────────────────────────────┤
│ cache_base - 0xFFFF: Tile Cache (configurable size)         │
│                  Larger caches reduce vertical capacity      │
└─────────────────────────────────────────────────────────────┘

Each Scanline (84 bytes):
┌────────────────────────────────┬────────────────────────────────┐
│  Bytes 0-41 (PRIMARY REGION)   │  Bytes 42-83 (MIRROR REGION)   │
│  21 tile columns (336 pixels)  │  Exact copy of primary region  │
└────────────────────────────────┴────────────────────────────────┘
         ↑                                    ↑
    VGA reads 40 bytes starting anywhere, seamlessly wraps via mirror

Base capacity: 64KB / 84 = 780 pixel rows = 48 tile rows (no cache)
```

**Cache Size vs Vertical Capacity Trade-off (Stride 84):**

| Cache Base | Cache Size | Tiles (128B) | Buffer Rows | Max Map Height |
|------------|------------|--------------|-------------|----------------|
| 0xFC00     | 1KB        | 8 tiles      | 759 rows    | **47 tiles**   |
| 0xF800     | 2KB        | 16 tiles     | 744 rows    | **46 tiles**   |
| 0xF000     | 4KB        | 32 tiles     | 731 rows    | **44 tiles**   |
| 0xE000     | 8KB        | 64 tiles     | 680 rows    | **41 tiles**   |
| 0xC000     | 16KB       | 128 tiles    | 571 rows    | **34 tiles**   |
| 0x8000     | 32KB       | 256 tiles    | 380 rows    | **22 tiles**   |

*Max Map Height = (buffer_rows - 224) / 16 + 13, where 224 = visible window (14 tiles)*

**Note:** With stride 84 (mirroring), horizontal scrolling is glitch-free at the cost of reduced vertical capacity vs stride 42.

### Horizontal Mirroring Technique (Stride 84)

#### The Problem: VGA Start Address is Linear

The VGA's Start Address register (CRTC 0x0C/0x0D) specifies a **linear byte offset** into VRAM. When the VGA reads a scanline, it reads `stride` consecutive bytes starting from `Start Address + (scanline × stride)`. The hardware **cannot wrap within a row** — it always reads linearly.

With a 42-byte stride and a visible window of 40 bytes:
- At `buf_byte_x = 0`: VGA reads bytes 0-39 ✓
- At `buf_byte_x = 2`: VGA reads bytes 2-41 ✓
- At `buf_byte_x = 3`: VGA reads bytes 3-42 ✗ **Crosses into next row!**

When `buf_byte_x + 40 > stride`, the last bytes of the visible row are read from the **beginning of the next row in memory**, causing a 1-pixel vertical shift glitch.

#### The Solution: Stride 84 + Horizontal Mirroring

The solution uses **stride 84** (double the logical width) and **mirrors** the primary region:

```
Stride 84 Layout (per scanline):
┌─────────────────────────────────┬─────────────────────────────────┐
│  Bytes 0-41 (PRIMARY REGION)    │  Bytes 42-83 (MIRROR REGION)    │
│  21 tiles of actual tile data   │  Exact copy of bytes 0-41       │
└─────────────────────────────────┴─────────────────────────────────┘
                                  ↑
                          Visible window can start anywhere 0-83
                          and safely read 40 bytes without wrap issues
```

**Why it works:**

1. **No Row Boundary Crossing**: With stride 84, `buf_byte_x = 41` + 40 bytes = byte 81, still within the same row (0-83). The VGA never reads into the next memory row.

2. **Seamless Wraparound**: When `buf_byte_x > 41`, the VGA reads into the mirror region (bytes 42-83), which contains an exact copy of bytes 0-41. The visual result is a seamless circular scroll.

```
Example: buf_byte_x = 43 (scroll position 43)
VGA reads bytes 43-82:
  - Bytes 43-83: Mirror of bytes 1-41 (original data)
  - Bytes 80-82: Mirror of bytes 38-40

Visual result: Appears as if reading wrapped from column 1!
```

**CRTC Configuration:**
```c
/* Set 84-byte stride for horizontal scroller with mirroring */
outp(0x3D4, 0x13);      /* CRTC Offset register */
outp(0x3D5, 0x2A);      /* 0x2A = 42 (CRTC uses stride/2) */
                        /* Actual stride = 42 × 2 = 84 bytes */
```

**Note:** The CRTC Offset register stores stride/2, so 42 gives an actual stride of 84 bytes.

#### Optimized Column-Only Mirroring

The naive approach mirrors all 42 bytes per row whenever the buffer changes — but this is **too slow** (9,408 VRAM operations for 224 pixel rows × 42 bytes).

The optimized approach: **Mirror only the column that changed**.

When drawing a new tile column (during horizontal scrolling):
1. Draw the tile column at position `buf_col` (bytes 0-41)
2. Mirror **only** that one column to position `buf_col + 42` (bytes 42-83)

```c
/* Mirror one column (2 bytes × 224 rows = 448 VRAM ops) */
void mirror_column(uint8_t buf_col, uint16_t start_vram_row) {
    uint16_t primary_offset = start_vram_row * LOGICAL_STRIDE + (buf_col * 2);
    uint16_t mirror_offset = primary_offset + 42;  /* +42 bytes to mirror region */
    
    /* Enable Write Mode 1 for fast VRAM-to-VRAM copy */
    outp(0x3CE, 0x05); outp(0x3CF, 0x01);
    outp(0x3C4, 0x02); outp(0x3C5, 0x0F);
    
    for (uint16_t row = 0; row < 224; row++) {
        /* Copy 2 bytes (one tile column width) */
        volatile uint8_t dummy = vram[primary_offset];
        vram[mirror_offset] = dummy;
        dummy = vram[primary_offset + 1];
        vram[mirror_offset + 1] = dummy;
        
        primary_offset += LOGICAL_STRIDE;
        mirror_offset += LOGICAL_STRIDE;
    }
    
    /* Restore Write Mode 0 */
    outp(0x3CE, 0x05); outp(0x3CF, 0x00);
}
```

**Performance Comparison:**
| Approach | VRAM Operations | Relative Speed |
|----------|-----------------|----------------|
| Full row mirror (42 bytes × 224 rows) | 9,408 | 1× (baseline) |
| Column-only mirror (2 bytes × 224 rows) | 448 | **21× faster** |

#### When to Mirror

- **Initial buffer fill**: Mirror all columns (full row mirror per pixel row)
- **Horizontal scroll (new column)**: Mirror only the newly drawn column
- **Vertical scroll (new row)**: Mirror all columns for the 16 new pixel rows only

#### Memory Capacity with Stride 84

Stride 84 uses more memory per row, reducing total buffer capacity:

```
64KB / 84 bytes = 780 pixel rows = 48 tile rows (before cache)
With 4KB tile cache: ~44 tile rows usable
```

This is still sufficient for most platformer-style games (Metroid uses ~32 tile rows).

#### Future Optimizations

Potential improvements for the mirroring technique:

1. **ASM Mirror Routine**: Write `mirror_column()` in assembly with unrolled loops for maximum speed
2. **Word-Aligned Copies**: Use `movsw` instead of two `movsb` when column offset is even
3. **Batch Mirroring**: If multiple columns change in one frame, batch them into a single Write Mode 1 session
4. **DMA-style Unrolling**: Fully unroll the 224-row loop for specific tile heights

### Vertical Scroller Mode - Wide Stride Interleaved Cache (RECOMMENDED)

**Reference implementation:** `demos/modex_demo/src/shmup_demo2.c`

The optimal vertical scroller architecture uses a **wide stride with interleaved cache**. The key insight is that the VGA can only display ~320-384 pixels horizontally, but we can make each scanline much wider and use the extra bytes as cache storage.

#### The Architecture

With stride 256 bytes (1024 pixels wide):
- **Visible area**: Bytes 0-95 (384 pixels = 320 visible + ±32 slack)
- **Interleaved cache**: Bytes 96-255 (160 bytes per scanline)
- **Buffer height**: 256 pixel rows (16 tile rows)
- **Total**: 256 × 256 = 65,536 bytes = **64KB exactly**

The VGA's natural 64KB address wrap gives seamless vertical scrolling!

```
Wide Stride Interleaved Cache Layout:
┌─────────────────────────────────────────────────────────────────────────────┐
│ Each scanline (256 bytes = 1024 pixels / 4 planes):                         │
├───────────────────────────────────┬─────────────────────────────────────────┤
│  Bytes 0-95 (visible + slack)     │  Bytes 96-255 (INTERLEAVED CACHE)       │
│  384 pixels displayed             │  160 bytes × 256 rows = 40KB cache      │
└───────────────────────────────────┴─────────────────────────────────────────┘

× 256 pixel rows = 16 tile rows in circular buffer
256 × 256 = 64KB = VGA wraps perfectly for unlimited vertical scroll!
```

#### Why Interleaved Cache Works

The VGA Start Address register specifies where to begin reading. The VGA reads `stride` bytes per scanline, but only displays `visible_bytes` (80-96 bytes). The remaining bytes (96-255) are **never displayed** - they exist only in VRAM and can store tiles/sprites.

**Key insight:** The cache is distributed across every scanline, making it impossible to accidentally scroll into cache area!

#### Configuration

```c
#define SCREEN_STRIDE    256     /* 1024 pixels / 4 planes (CRTC = 128) */
#define VISIBLE_BYTES    96      /* 384 pixels / 4 planes */
#define TILE_CACHE       0x0060  /* Byte 96 of row 0 = cache start */
#define BUFFER_ROWS      256     /* 16 tile rows = natural 64KB wrap */
```

**CRTC Configuration:**
```c
/* Stride 256 for wide stride vertical scroller */
outp(VGA_CRTC_INDEX, 0x13);     /* CRTC Offset register */
outp(VGA_CRTC_DATA, 128);       /* 128 × 2 = 256 bytes per row */
```

#### Tile Storage in Interleaved Cache

Tiles are stored with **screen stride between rows** (not packed):

```
Tile 0 at cache offset 0x0060:
  Row 0:  VRAM[0x0060..0x0063]  (4 bytes)
  Row 1:  VRAM[0x0160..0x0163]  (stride 256 bytes later)
  Row 2:  VRAM[0x0260..0x0263]
  ...
  Row 15: VRAM[0x0F60..0x0F63]

Tile 1 at cache offset 0x0064:
  Row 0:  VRAM[0x0064..0x0067]
  Row 1:  VRAM[0x0164..0x0167]
  ...
```

Each tile occupies 4 bytes per row across 16 rows. Tiles are placed side-by-side horizontally in the cache region.

#### Interleaved Blitter

Standard tile blitters expect packed source tiles (4-byte row stride). For interleaved tiles, use `modex_blit_tile_interleaved()`:

```c
/* Declaration */
void modex_blit_tile_interleaved(uint16_t dest, uint16_t src, uint16_t stride);

/* Usage - both source and destination use same stride */
modex_blit_tile_interleaved(dest_offset, tile_cache_offset, SCREEN_STRIDE);
```

The interleaved blitter advances both source and destination by stride per row.

#### Cache Capacity

With 160 bytes per row × 256 rows = 40,960 bytes cache:

| Asset Type | Size | Count | Notes |
|------------|------|-------|-------|
| Tiles (16×16) | 4 bytes wide | 40 tiles per row | At screen stride spacing |
| Total tiles | - | ~640 tiles | 40 × 16 rows |
| Sprites | Varies | Depends on size | Store in dedicated cache rows |

#### Comparison: Interleaved vs Packed Cache

| Feature | Packed (stride 96) | Interleaved (stride 256) |
|---------|-------------------|--------------------------|
| Cache location | After visible buffer | Right side of every row |
| Scroll into cache? | **YES** - eventually | **NO** - impossible |
| 64KB wrap | Not exact | **Exact** (256×256) |
| Tile storage | Packed (4B/row) | Screen stride (256B/row) |
| Blitter | Standard | Interleaved blitter |
| Implementation | Complex | Simple |

#### Automatic Mode Detection

The tilemap engine detects interleaved mode when `screen_stride >= 256`:

```c
if (tm->screen_stride >= 256) {
    /* Interleaved mode: tiles at cache_addr + tile_index * 4 */
    /* Rows spaced by screen_stride, use modex_blit_tile_interleaved() */
} else {
    /* Packed mode: tiles at cache_addr + tile_index * tile_stride */
    /* Rows packed at 4-byte spacing, use modex_blit_tile() */
}
```

### Legacy Vertical Scroller Mode (stride 96) - NOT RECOMMENDED

The older approach uses stride 96 with cache placed after the visible buffer. This has the fundamental flaw that scrolling will eventually reach the cache area due to the 64KB wrap.

Vertical scrolling exploits the VGA's **circular VRAM addressing** - when Start Address exceeds 64KB, it wraps to 0. The cache is stored in the **stride slack** (extra bytes per row beyond the visible area).

```
VRAM Layout (circular buffer):
┌─────────────────────────────────────────────────────────────┐
│ Row 0: [Visible 80B][H-Slack 16B] = 96 bytes                │
│ Row 1: [Visible 80B][H-Slack 16B] = 96 bytes                │
│ ...                                                         │
│ Row 231: Last row of scroll buffer                          │
├─────────────────────────────────────────────────────────────┤
│ Address 0x5700+: Tile and Sprite Cache (43KB per plane)     │
│ Total cache: 173KB across 4 planes                          │
└─────────────────────────────────────────────────────────────┘
         ↑ VGA Start Address wraps at 64KB for infinite scroll

Each Scanline (96 bytes):
┌───────────────────────────────────┬─────────────────────────┐
│  Bytes 0-79 (VISIBLE)             │  Bytes 80-95 (H-SLACK)  │
│  320 pixels displayed             │  ±32 pixel scroll room  │
└───────────────────────────────────┴─────────────────────────┘
```

**WARNING:** This mode will eventually scroll into the cache area. Use Wide Stride Interleaved Cache instead.

### Automatic Mode Selection

The engine automatically selects the optimal mode based on tilemap dimensions:

```c
typedef enum {
    RETRO_SCROLL_MODE_HORIZONTAL,  /* 84-byte stride, horizontal priority */
    RETRO_SCROLL_MODE_VERTICAL     /* Configurable stride, vertical priority */
} retro_scroll_mode_t;

/* Detection Logic */
if (map_width <= 24 && map_height > 48) {
    // Vertical scroller mode (shmup-style)
    mode = RETRO_SCROLL_MODE_VERTICAL;
} else if (map_width > 24 || map_height <= 48) {
    // Horizontal scroller mode (platformer-style)
    mode = RETRO_SCROLL_MODE_HORIZONTAL;
} else {
    // Error: incompatible dimensions
    return RETRO_ERROR_TILEMAP_INCOMPATIBLE;
}
```

### Validation Rules

**Horizontal Mode:**
- ✓ Map width: unlimited (circular buffer)
- ✓ Map height: 22-47 tiles (depends on cache size)
- ✓ Cache size: 1KB-32KB (8-256 tiles)

**Vertical Mode (stride 96 recommended):**
- ✓ Map width: ≤ 22 tiles (320 + 64 slack = 384 pixels = 24 tile columns visible)
- ✓ Map height: unlimited (circular buffer via 64KB wrap)
- ✓ Horizontal slack: ±32 pixels (sufficient for shmup dodging)
- ✓ Cache: 173KB available (675 tiles or 541 sprites)

**Error Conditions:**
- Map width > 24 AND map height > 47 → **INCOMPATIBLE**
- Error message: "Tilemap dimensions incompatible with VGA architecture. Use width ≤ 24 OR height ≤ 47."

## Scroll Mode Configuration API

### Overview

The tilemap API provides **explicit mode configuration** with trade-off flexibility. Users specify their priorities and the engine calculates optimal VRAM layout.

### Configuration Structures

```c
/* Scroll mode selection */
typedef enum {
    RETRO_SCROLL_HORIZONTAL,   /* Unlimited horizontal, limited vertical */
    RETRO_SCROLL_VERTICAL      /* Unlimited vertical, limited horizontal */
} retro_scroll_mode_t;

/* Horizontal mode: cache size options (affects vertical capacity) */
typedef enum {
    RETRO_HCACHE_1KB  = 0xFC00,  /* 8 tiles,   max 47 tile rows */
    RETRO_HCACHE_2KB  = 0xF800,  /* 16 tiles,  max 46 tile rows */
    RETRO_HCACHE_4KB  = 0xF000,  /* 32 tiles,  max 44 tile rows */
    RETRO_HCACHE_8KB  = 0xE000,  /* 64 tiles,  max 41 tile rows */
    RETRO_HCACHE_16KB = 0xC000,  /* 128 tiles, max 34 tile rows */
    RETRO_HCACHE_32KB = 0x8000   /* 256 tiles, max 22 tile rows */
} retro_hcache_size_t;

/* Vertical mode: horizontal slack options (affects cache capacity) */
typedef enum {
    RETRO_VSLACK_2_TILES = 48,  /* ±32px,  ~83 tiles cache */
    RETRO_VSLACK_3_TILES = 52,  /* ±48px,  ~124 tiles cache */
    RETRO_VSLACK_4_TILES = 56,  /* ±64px,  ~166 tiles cache */
    RETRO_VSLACK_5_TILES = 60,  /* ±80px,  ~207 tiles cache */
    RETRO_VSLACK_6_TILES = 64,  /* ±96px,  ~249 tiles cache */
    RETRO_VSLACK_10_TILES = 80  /* ±160px, ~416 tiles cache */
} retro_vslack_size_t;

/* Tilemap configuration */
typedef struct {
    retro_scroll_mode_t mode;
    
    union {
        /* For RETRO_SCROLL_HORIZONTAL */
        struct {
            retro_hcache_size_t cache_size;
        } horizontal;
        
        /* For RETRO_SCROLL_VERTICAL */
        struct {
            retro_vslack_size_t horizontal_slack;
        } vertical;
    };
    
    /* Map dimensions (tiles) */
    uint16_t map_width;
    uint16_t map_height;
    
    /* Tile data */
    const uint8_t *tile_data;
    const uint8_t *map_data;
} retro_tilemap_config_t;

/* Computed layout information (returned after init) */
typedef struct {
    uint16_t stride;           /* Bytes per scanline */
    uint16_t cache_base;       /* VRAM offset where cache starts */
    uint16_t cache_capacity;   /* Number of tiles that fit in cache */
    uint16_t max_map_height;   /* Maximum map height for this config */
    int16_t  max_scroll_x;     /* Max horizontal scroll (pixels) */
    int16_t  min_scroll_x;     /* Min horizontal scroll (pixels) */
} retro_tilemap_layout_t;
```

### API Functions

```c
/**
 * Initialize tilemap with explicit mode configuration.
 * 
 * @param config  User-specified configuration
 * @param layout  Output: computed VRAM layout information
 * @return        Error code (0 = success)
 */
retro_error_t retro_tilemap_init(
    const retro_tilemap_config_t *config,
    retro_tilemap_layout_t *layout
);

/**
 * Query available configurations before committing.
 * Returns what's possible given the constraints.
 */
retro_error_t retro_tilemap_query_layout(
    retro_scroll_mode_t mode,
    uint16_t param,           /* cache_base for horizontal, stride for vertical */
    retro_tilemap_layout_t *layout
);

/**
 * Validate configuration without initializing.
 */
retro_error_t retro_tilemap_validate(
    const retro_tilemap_config_t *config,
    const char **error_message
);
```

### Usage Examples

#### Example 1: Platformer (Horizontal, 4KB Cache)

```c
retro_tilemap_config_t config = {
    .mode = RETRO_SCROLL_HORIZONTAL,
    .horizontal.cache_size = RETRO_HCACHE_4KB,
    .map_width = 256,     /* Unlimited horizontal */
    .map_height = 44,     /* Max for 4KB cache */
    .tile_data = my_tiles,
    .map_data = my_map
};

retro_tilemap_layout_t layout;
retro_tilemap_init(&config, &layout);

/* layout.stride = 84 */
/* layout.cache_base = 0xF000 */
/* layout.cache_capacity = 32 tiles */
/* layout.max_map_height = 44 */
```

#### Example 2: Shmup (Vertical, ±4 Tiles Dodge Room)

```c
retro_tilemap_config_t config = {
    .mode = RETRO_SCROLL_VERTICAL,
    .vertical.horizontal_slack = RETRO_VSLACK_4_TILES,
    .map_width = 24,      /* Fits in scroll area */
    .map_height = 1000,   /* Unlimited vertical! */
    .tile_data = my_tiles,
    .map_data = my_map
};

retro_tilemap_layout_t layout;
retro_tilemap_init(&config, &layout);

/* layout.stride = 56 */
/* layout.cache_base = N/A (interleaved) */
/* layout.cache_capacity = 166 tiles */
/* layout.max_scroll_x = +64 pixels */
/* layout.min_scroll_x = -64 pixels */
```

#### Example 3: Query Before Commit

```c
/* What can I get with 8KB cache? */
retro_tilemap_layout_t layout;
retro_tilemap_query_layout(RETRO_SCROLL_HORIZONTAL, RETRO_HCACHE_8KB, &layout);
printf("Max height: %d tiles\n", layout.max_map_height);  /* 41 */
printf("Cache: %d tiles\n", layout.cache_capacity);       /* 64 */

/* What can I get with ±5 tile horizontal slack? */
retro_tilemap_query_layout(RETRO_SCROLL_VERTICAL, RETRO_VSLACK_5_TILES, &layout);
printf("Scroll range: %d to %d\n", layout.min_scroll_x, layout.max_scroll_x);
printf("Cache: %d tiles\n", layout.cache_capacity);       /* 207 */
```

## VRAM-as-Cache Architecture

### Overview

The VGA has **256KB of VRAM** organized as 4 planes at a single 64KB address space. Each plane holds 64KB at segment A000h, and all 4 planes exist at every address simultaneously. In Mode 0Dh, only ~8KB per plane is visible (320×200 / 8 = 8000 bytes). The remaining VRAM is used as a **sprite and tile cache**, enabling fast VRAM-to-VRAM blitting.

### Cache Placement by Mode

| Mode | Cache Location | Cache Capacity | Notes |
|------|----------------|----------------|-------|
| Horizontal | Top of VRAM (configurable) | 1KB-32KB | Reduces vertical scroll range |
| Vertical | Right side (bytes 40+ per row) | 10KB-53KB | Configurable via stride |

**Important:** The cache location is automatically managed by the engine based on the selected scrolling mode and configuration.

### Background Save Slots

Sprite background saves are stored in unused VRAM space:

**Horizontal Mode:**
- Location: Between visible screen and tile cache
- Typical range: 0x2000 - 0xFBFF
- Capacity: ~2000 background save slots (16×16 sprites)

**Vertical Mode:**
- Location: Right half of screen (bytes 40-79)
- Mixed with tile cache
- Capacity: Depends on tile cache organization

### Sprite Storage Format

Sprites are stored **pre-interleaved** directly on disk and loaded into VRAM cache:

```
Interleaved 16×16 Sprite Format (256 bytes):
┌──────────────────────────────────────────┐
│ Plane 0: [mask0, pix0, mask1, pix1] × 16 │  64 bytes
│ Plane 1: [mask0, pix0, mask1, pix1] × 16 │  64 bytes
│ Plane 2: [mask0, pix0, mask1, pix1] × 16 │  64 bytes
│ Plane 3: [mask0, pix0, mask1, pix1] × 16 │  64 bytes
└──────────────────────────────────────────┘
```

**Key benefit:** No runtime conversion needed. Sprites load directly from disk to VRAM cache in the correct format. No temporary RAM buffers required.

### VRAM-to-VRAM Blitting

Since sprite data lives in VRAM cache, blitting uses:
- `DS = ES = A000h` (VRAM segment)
- Source: `uint16_t` offset into cache (location depends on scrolling mode)
- Destination: `uint16_t` offset into screen

This eliminates far pointer overhead entirely for the hot path.

```asm
; VRAM-only blitter setup
mov     ax, 0A000h
mov     ds, ax
mov     es, ax
; Now SI = cache offset, DI = screen offset
; No segment switches needed!
```

### Palette Management

- **Palette stored in RAM** (not VRAM)
- 16-color palette = 48 bytes (16 × 3 RGB)
- Updated via DAC registers (port 3C8h/3C9h) during VBLANK
- Palette cycling for animation effects

### Cache Management Strategy

1. **Mode Selection:** Engine auto-detects scrolling mode from tilemap dimensions
2. **Level Loading:** Upload initial tile sheet to appropriate VRAM cache location
3. **Runtime:** All blitting is VRAM-to-VRAM (cache → screen)
4. **Dynamic Loading:** Stream new tiles during gameplay as needed
   - Level transitions: Upload new tilesets
   - Boss battles: Load boss-specific sprites
   - Zone changes: Swap environmental tiles
   - Effect sprites: Load on-demand (explosions, power-ups)
5. **Eviction Strategies:**
   - **LRU (Least Recently Used):** Automatic cache management
   - **Manual zones:** Reserve slots for common tiles, swap zone-specific
   - **Priority levels:** Lock critical tiles (UI, player), evict decorative
6. **Background Saves:** Stored in unused VRAM areas (mode-dependent)

**Cache Streaming Example:**
```c
/* Initial level tiles (0-127) */
retro_tilemap_upload_tile(tilemap, 0, grass_tile);
retro_tilemap_upload_tile(tilemap, 1, water_tile);
// ... 128 common tiles

/* Boss encounter: swap in boss tiles (128-203) */
if (trigger_boss_battle) {
    for (int i = 128; i < 204; i++) {
        retro_tilemap_upload_tile(tilemap, i, boss_tiles[i - 128]);
    }
}

/* Underground zone: replace surface tiles */
if (enter_cave) {
    for (int i = 32; i < 96; i++) {
        retro_tilemap_upload_tile(tilemap, i, cave_tiles[i - 32]);
    }
}
```

### Capacity Estimates
Horizontal Mode Cache | Vertical Mode Cache |
|------------|-----------|----------------------|---------------------|
| 16×16 sprites (interleaved) | 256 bytes | ~128 sprites (32KB) | ~102 sprites (~26KB) |
| 16×16 tiles (opaque) | 128 bytes | ~256 tiles (32KB) | ~204 tiles (~26KB) |
| Background save (16×16) | 32 bytes | ~2000 slots | ~1000 slots|
**Note:** Cache capacities are **concurrent limits**, not total level content. Swap tiles during gameplay for unlimited variety.| Background save (16×16) | 32 bytes | ~2048 slots in Bank 3 |

### Far Pointers

All sprite data arrays MUST be declared with `__far` qualifier in large memory model:
```c
static const uint8_t __far g_sprite_data[...];
```

This ensures the segment:offset is correctly passed to ASM blitter routines.

## VRAM Asset Manager

> **Full Documentation:** [docs/VRAM_ASSETS.md](docs/VRAM_ASSETS.md)

### Quick Reference

High-level VRAM cache allocation for tiles, sprites, and scratch buffers:

- **Correct size calculations**: Tiles (256B), Sprites (288B), Mirrored (320B)
- **Dual storage modes**: Packed (horizontal) and strided (vertical scroll)
- **Sheet-based loading**: Group related assets for batch operations
- **Scratch allocation**: Automatic spacing for background saves
- **Level integration**: Automatic load/unload on level transitions

### Size Model (16×16 assets)

| Asset Type | Bytes | Formula |
|------------|-------|---------|
| Tile | 256 | pixels only |
| Sprite | 288 | pixels + 32-byte mask (+12.5%) |
| Mirrored | 320 | pixels + 2×32-byte masks (+25%) |
| Scratch | 64 | pixels ÷ 4 (all planes via Write Mode 1) |

### Files

| File | Description |
|------|-------------|
| `engine/include/retro/vram_assets.h` | Full API with inline documentation |
| `engine/src/vram/vram_assets.c` | Implementation (~750 lines) |
| `tests/test_vram_assets.c` | Unit tests (42 tests) |

### Minimal Example

```c
#include <retro/vram_assets.h>

/* Define a sprite sheet */
static const vram_sheet_def_t player_sheet = {
    .name = "player",
    .type = VRAM_ASSET_SPRITE,
    .size = VRAM_SIZE_16x16,
    .count = 4,  /* 4 animation frames */
    .data = player_sprite_data,
    .transparent = 0,
    .level_mask = 0xFF
};

/* Initialize asset manager */
vram_assets_t assets;
retro_vram_assets_init(&assets, VRAM_MODE_STRIDED, 256, 96, 256);
retro_vram_assets_configure_regions(&assets, 48, 88, 24);  /* tile/sprite/scratch cols */

/* Load sheet and get VRAM offset */
retro_vram_assets_load_sheet(&assets, &player_sheet);
uint16_t frame0 = retro_vram_assets_get_offset(&assets, &player_sheet, 0);
uint16_t frame1 = retro_vram_assets_get_offset(&assets, &player_sheet, 1);

/* Allocate scratch for background saving */
uint16_t scratch = retro_vram_assets_alloc_scratch(&assets, VRAM_SIZE_16x16);

/* Use in game loop */
modex_save_bg_aligned_strided(dest_vram, scratch, stride, stride);
modex_sprite_blit_aligned_strided(dest_vram, frame0, stride, stride);
```

### Mirrored Sprites

For sprites needing horizontal flip (player facing left/right):

```c
static const vram_sheet_def_t player_sheet = {
    .type = VRAM_ASSET_SPRITE_MIRROR,  /* Pre-mirrored mask */
    /* ... */
};

/* Normal sprite */
uint16_t normal = retro_vram_assets_get_offset(&assets, &player_sheet, 0);

/* Flipped version (uses pre-computed mirrored mask) */
uint16_t flipped = retro_vram_assets_get_mirror_offset(&assets, &player_sheet, 0);

/* In render code */
if (facing_left) {
    modex_sprite_blit_aligned_mirror_strided(dest, flipped, stride, stride);
} else {
    modex_sprite_blit_aligned_strided(dest, normal, stride, stride);
}
```

## Tilemap API Design

### Overview

The tilemap API provides **automatic mode selection** and **transparent architecture handling**. Users define tilemap dimensions, and the engine:

1. **Validates** dimensions against VGA hardware constraints
2. **Selects** optimal scrolling mode (horizontal or vertical)
3. **Allocates** VRAM cache in appropriate location
4. **Configures** CRTC registers for correct stride
5. **Reports errors** with clear explanations if dimensions are incompatible

### API Location

Header: `engine/include/retro/tilemap.h`

### Usage Examples

#### Example 1: Horizontal Platformer (Metroid-style)

```c
#include <retro/tilemap.h>

/* Load tile graphics and map data */
const uint8_t *tile_gfx = load_tiles("metroid_tiles.dat");  // 128 bytes per tile
const uint8_t *map_data = load_map("metroid_level1.map");   // tile indices

/* Configure tilemap */
retro_tilemap_config_t config = {
    .map_width = 256,          /* 256 tiles wide = 4096 pixels */
    .map_height = 32,          /* 32 tiles tall = 512 pixels */
    .tile_size = 16,           /* 16x16 tiles */
    .tile_cache_size = 128,    /* 128 tiles in cache (16KB) */
    .tile_data = tile_gfx,
    .map_data = map_data
};

/* Create tilemap - engine auto-selects HORIZONTAL mode */
retro_tilemap_t *tilemap = NULL;
retro_tilemap_error_t err = retro_tilemap_create(&config, &tilemap);
if (err != RETRO_TILEMAP_OK) {
    printf("Failed to create tilemap: %d\n", err);
    return 1;
}

/* Verify mode selection */
printf("Scrolling mode: %s\n", 
       retro_tilemap_get_mode_name(retro_tilemap_get_mode(tilemap)));
// Output: "Scrolling mode: HORIZONTAL"

/* Game loop */
while (running) {
    /* Update scroll position (unlimited horizontal) */
    retro_tilemap_set_scroll(tilemap, player_x - 160, player_y - 100);
    
    /* Update tilemap (draws new columns as needed) */
    retro_tilemap_update(tilemap);
    
    /* Wait for VBLANK */
    retro_vga_wait_vsync();
    
    /* Apply scroll to hardware */
    retro_tilemap_apply_scroll(tilemap);
    
    /* Draw sprites, etc. */
}

retro_tilemap_destroy(tilemap);
```

#### Example 2: Vertical Shoot 'em Up (Gradius-style)

```c
#include <retro/tilemap.h>

/* Configure vertical scroller */
retro_tilemap_config_t config = {
    .map_width = 24,           /* 24 tiles wide = 384 pixels (320 visible + slack) */
    .map_height = 200,         /* 200 tiles tall = 3200 pixels (long level) */
    .tile_size = 16,
    .tile_cache_size = 0,      /* Auto: engine will use ~32KB cache */
    .tile_data = load_tiles("shmup_tiles.dat"),
    .map_data = load_map("shmup_stage1.map")
};

/* Create tilemap - engine auto-selects VERTICAL mode */
retro_tilemap_t *tilemap = NULL;
retro_tilemap_error_t err = retro_tilemap_create(&config, &tilemap);
if (err != RETRO_TILEMAP_OK) {
    printf("Failed: %d\n", err);
    return 1;
}

/* Verify mode */
assert(retro_tilemap_get_mode(tilemap) == RETRO_SCROLL_MODE_VERTICAL);
assert(retro_tilemap_get_stride(tilemap) == 80);  /* 80-byte stride */

/* Game loop */
while (running) {
    /* Auto-scroll upward */
    scroll_y += 2;  /* 2 pixels per frame */
    
    /* Horizontal scrolling limited to ~32 pixels for dodging */
    int16_t horizontal_wobble = sin(frame_count) * 16;
    
    retro_tilemap_set_scroll(tilemap, horizontal_wobble, scroll_y);
    retro_tilemap_update(tilemap);
    
    /* Dynamic tile loading example */
    if (reached_boss_trigger) {
        /* Load boss-specific tiles (indices 180-203) */
        for (int i = 180; i < 204; i++) {
            retro_tilemap_upload_tile(tilemap, i, boss_tileset[i - 180]);
        }
        spawn_boss();
    }
    
    retro_vga_wait_vsync();
    retro_tilemap_apply_scroll(tilemap);
}

retro_tilemap_destroy(tilemap);
```

#### Example 3: Pre-Validation

```c
/* Validate dimensions BEFORE loading assets */
retro_tilemap_validate_result_t result;
retro_tilemap_error_t err = retro_tilemap_validate(128, 64, 256, &result);

if (!result.is_compatible) {
    printf("ERROR: %s\n", result.error_message);
    // Output: "Tilemap dimensions incompatible with VGA architecture.
    //          Use width ≤ 20 OR height ≤ 48."
    return 1;
}

printf("Recommended mode: %s\n", 
       retro_tilemap_get_mode_name(result.recommended_mode));
printf("Max cache: %u tiles\n", result.max_cache_tiles);
printf("Max vertical: %u tiles\n", result.max_vertical_tiles);
```

#### Example 4: Error Handling - Incompatible Dimensions

```c
/* Attempt to create oversized map */
retro_tilemap_config_t config = {
    .map_width = 64,    /* 64 tiles = 1024 pixels */
    .map_height = 100,  /* 100 tiles = 1600 pixels */
    .tile_size = 16,
    .tile_cache_size = 256,
    .tile_data = tiles,
    .map_data = map
};

retro_tilemap_t *tilemap = NULL;
retro_tilemap_error_t err = retro_tilemap_create(&config, &tilemap);

if (err == RETRO_TILEMAP_ERROR_INCOMPATIBLE_DIM) {
    /* Engine detects: width > 20 AND height > 48 */
    printf("Tilemap dimensions incompatible!\n");
    printf("Choose either:\n");
    printf("  - Horizontal scroller: width unlimited, height ≤ 48\n");
    printf("  - Vertical scroller: width ≤ 20, height unlimited\n");
}
```

### Validation Logic

The engine uses this decision tree:

```
IF map_width ≤ 24 AND map_height > 48:
    → VERTICAL MODE (shmup-style)
    → Cache in right side (bytes 48-79)
    → Stride = 80 bytes

ELSE IF map_width > 24 AND map_height ≤ 48:
    → HORIZONTAL MODE (platformer-style)
    → Cache at top of VRAM (0xFC00+)
    → Stride = 42 bytes
    → Verify cache doesn't block vertical range

ELSE IF map_width ≤ 24 AND map_height ≤ 48:
    → EITHER MODE WORKS
    → Prefer HORIZONTAL (simpler, traditional)

ELSE:
    → ERROR: INCOMPATIBLE
    → Return RETRO_TILEMAP_ERROR_INCOMPATIBLE_DIM
```

### Cache Size Calculations

**Horizontal Mode:**
- Cache location: Top of VRAM (e.g., 0xFC00-0xFFFF)
- Vertical capacity = (cache_start - 8000) / 42 / 16
- Example: 1KB cache (0xFC00) → 48 tile rows vertical
- Example: 16KB cache (0xC000) → 73 tile rows vertical

**Vertical Mode:**
- Cache location: Right side of screen (bytes 48-79 per row)
- Cache capacity = 32 bytes × 819 rows ≈ 26KB
- Vertical capacity: Unlimited (natural 64KB wrap)
- Horizontal capacity: 24 tiles (384 pixels, ±32 pixel scroll)

## Working Code Reference

### Tilemap Demo
Location: `demos/tile_demo/src/main_64k.c`

Demonstrates full 64KB vertical scrolling with automatic tile drawing:
1. `retro_tilemap_create()` - Initialize tilemap with auto mode selection
2. `retro_tilemap_update()` - Draw new tile rows/columns as needed
3. `retro_tilemap_apply_scroll()` - Update CRTC during VBLANK
4. Procedural map generation with 8 visual zones

### Minimal Bouncing Ball Demo
Location: `demos/sprite_demo/src/main_minimal.c`

This demonstrates the complete render loop:
1. `retro_vga_wait_vsync()` - Wait for VBLANK
2. `restore_background()` - Write Mode 1 copy from scratch to screen
3. `update_ball()` - Update positions
4. `save_background()` - Write Mode 1 copy from screen to scratch
5. `draw_ball()` - ASM masked blitter

### ASM Blitters
Location: `engine/asm/sprite/fast_blit.asm`

- **retro_fast_masked_blit**: RAM→VRAM with hardware transparency
- **retro_vram_masked_blit_16x16**: VRAM→VRAM with transparency (cache sprites)
- **retro_vram_opaque_blit_16x16**: VRAM→VRAM opaque (fast tiles)
- **retro_vram_tile_copy_16x16**: Write Mode 1 copy (fastest, all planes)
- **retro_vram_save/restore_16x16**: Background save/restore
- 16x16 sprites, 4 planes, fully unrolled (16 rows)
- Uses VGA Bit Mask register for hardware transparency
- Far pointer support for large memory model
- Pragma aux declaration forces stack-based calling convention

## Build System

### Build Script

Use `./build.sh` to build the engine and demos:

```bash
./build.sh              # Build everything
./build.sh engine       # Build engine library only
./build.sh shmup2       # Build shmup_demo2
./build.sh modex        # Build all modex demos
./build.sh clean        # Clean all build artifacts
```

**Available targets:**
| Target | Description |
|--------|-------------|
| `engine` | Build the engine library |
| `shmup2` | Build shmup_demo2 (vertical shooter) |
| `tile` | Build tile_demo |
| `sprite` | Build sprite_demo |
| `modex` | Build all modex demos |
| `tests` | Build all tests |
| `clean` | Clean all build artifacts |
| `all` | Build everything (default) |

### Test Script

Use `./test.sh` to run the unit tests (host compilation, not DOS):

```bash
./test.sh               # Run all tests (camera, collision, actor, vram_assets)
```

### Open Watcom Toolchain

The project uses Open Watcom C compiler for DOS 16-bit targets. The toolchain is bundled in `open-watcom-v2/` directory and `build.sh` sets up the environment automatically.

## File Structure

- `engine/asm/sprite/masked_blit.asm` - Hardware-accelerated masked sprite blitter
- `engine/src/vga/vga.c` - VGA mode setting, vsync, write mode helpers
- `engine/src/sprite/sprite_engine.c` - High-level sprite management
- `demos/sprite_demo/src/main_minimal.c` - Working reference implementation

### Mode X Files

- `engine/asm/modex/tile_blit.asm` - Write Mode 1 tile blitters (PRODUCTION)
  - `modex_blit_tile()` - Single tile, packed source (4-byte row stride)
  - `modex_blit_tile_interleaved()` - Single tile, interleaved source (screen stride)
  - `modex_blit_row()` - Batch horizontal tiles (packed only)
  - `modex_blit_column()` - Batch vertical tiles (packed only)
- `engine/src/modex/modex.c` - Mode X initialization and basic operations
- `engine/src/modex/modex_scroll.c` - Scroll system implementation
- `engine/src/modex/modex_frame.c` - Frame manager (coordinates scroll + sprites)
- `engine/src/modex/modex_tilemap.c` - Tilemap with sprite VRAM calculation
  - Auto-detects interleaved mode when `screen_stride >= 256`
  - Uses `modex_blit_tile_interleaved()` for wide stride mode
- `engine/src/modex/modex_cache.c` - Sprite cache manager with automatic spacing
- `engine/include/retro/modex_blit.h` - Tile blitter API
- `engine/include/retro/modex_scroll.h` - Scroll subsystem API
- `engine/include/retro/modex_frame.h` - Frame manager API
- `engine/include/retro/modex_tilemap.h` - Tilemap + sprite integration API
- `engine/include/retro/modex_cache.h` - Cache allocation API (sprites + scratch)
- `demos/modex_demo/src/ruff_scroll.c` - Full-featured scrolling demo
- `demos/modex_demo/src/frame_demo.c` - Clean architecture reference
- `demos/modex_demo/src/test_tilemap.c` - Sprite + tilemap scrolling reference
- `demos/modex_demo/src/shmup_demo2.c` - **Vertical scroller with wide stride interleaved cache**

### VRAM Asset Manager Files

- `engine/include/retro/vram_assets.h` - VRAM asset manager API (sheets, level integration)
- `engine/src/vram/vram_assets.c` - Asset manager implementation
  - Supports 4×4, 8×8, 16×16 asset sizes
  - Tile-sheets and sprite-sheets for batch operations
  - Level-based automatic loading/unloading
  - Reference counting and LRU eviction

### Palette Animation Files

- `engine/src/palette/palette.c` - Palette animation implementation
- `engine/include/retro/palette.h` - Palette cycling, fade, flash API

## Sprite Rendering with Scrolling Tilemaps

### The Problem: Sprites on Circular Buffers

When using horizontal mirroring (stride 168), the VGA reads 40 bytes starting from `buf_byte_x`. As the screen scrolls right, this read window moves into the MIRROR region (bytes 84-167). 

**Critical insight:** Sprites must be drawn at the VRAM address that the VGA will actually READ, not just in the primary region.

```
Stride 168 Layout:
┌────────────────────────────────┬────────────────────────────────┐
│  Bytes 0-83 (PRIMARY REGION)   │  Bytes 84-167 (MIRROR REGION)  │
└────────────────────────────────┴────────────────────────────────┘
        ↑                                    ↑
   VGA may read from HERE...           ...or HERE when scrolled!

Example: scroll_x = 200, sprite at screen_x = 100
  buf_byte_x = (200 % 336) >> 2 = 50
  sprite_byte = 50 + (100 >> 2) = 75
  
  VGA reads bytes 50-89 → sprite at byte 75 is IN PRIMARY ✓

Example: scroll_x = 200, sprite at screen_x = 200  
  buf_byte_x = 50
  sprite_byte = 50 + (200 >> 2) = 100
  
  100 > 83 → sprite must be drawn in MIRROR region at byte 100! ✓
```

### Sprite/Tilemap Integration API

The tilemap module provides functions for correct sprite VRAM calculation:

```c
#include <retro/modex_tilemap.h>

/**
 * Calculate the VRAM address where a sprite should be drawn.
 * Handles circular buffer wrap and mirror region correctly.
 *
 * @param tilemap    Tilemap state (contains scroll position, stride)
 * @param world_x    Sprite's world X coordinate
 * @param world_y    Sprite's world Y coordinate  
 * @param x_offset   Output: sub-byte X offset (0-3) for precise positioning
 * @return           VRAM address where sprite should be drawn
 */
uint16_t retro_modex_tilemap_calc_sprite_vram(
    const retro_modex_tilemap_t *tilemap,
    int16_t world_x, int16_t world_y,
    uint8_t *x_offset
);

/**
 * Check if tiles were streamed this frame (scroll changed).
 * When tiles are streamed, they may overwrite sprites, requiring forced redraw.
 *
 * @param tilemap    Tilemap state
 * @return           1 if tiles were streamed, 0 otherwise
 */
int retro_modex_tilemap_tiles_streamed(const retro_modex_tilemap_t *tilemap);

/**
 * Commit tilemap frame state. Call at END of frame to save scroll position
 * for next frame's tile streaming detection.
 *
 * @param tilemap    Tilemap state
 */
void retro_modex_tilemap_commit_frame(retro_modex_tilemap_t *tilemap);
```

### Complete Sprite + Tilemap Loop

Reference implementation: `demos/modex_demo/src/test_tilemap.c`

```c
while (running) {
    /* 1. Poll input */
    retro_keyboard_update();
    
    /* 2. Update scroll position */
    retro_modex_tilemap_set_scroll(&tilemap, scroll_x, scroll_y);
    retro_viewport_set_position(&viewport, scroll_x, scroll_y);
    
    /* 3. Calculate sprite VRAM address (handles mirror region!) */
    uint8_t x_offset;
    uint16_t new_vram = retro_modex_tilemap_calc_sprite_vram(&tilemap,
                            player.world_x, player.world_y, &x_offset);
    
    /* 4. Update visibility with camera scroll detection */
    retro_actor_update_t action = retro_actor_update_visibility_ex(&player, 
                                      &viewport, new_vram);
    
    /* 5. Force redraw if tiles were streamed (they may overwrite sprite) */
    if (action == ACTOR_UPDATE_NONE && 
        player.state == ACTOR_VISIBLE &&
        retro_modex_tilemap_tiles_streamed(&tilemap)) {
        action = ACTOR_UPDATE_MOVE;  /* Force redraw */
    }
    
    /* 6. Wait for VBLANK */
    retro_vga_wait_vsync();
    
    /* 7. Apply hardware scroll (MUST be during VBLANK!) */
    retro_modex_tilemap_apply_scroll(&tilemap);
    
    /* 8. Stream new tiles FIRST (before sprite rendering!) */
    retro_modex_tilemap_stream_tiles(&tilemap);
    
    /* 9. Restore old sprite background if needed */
    if (player.was_visible && 
        (action == ACTOR_UPDATE_MOVE || action == ACTOR_UPDATE_RESTORE)) {
        modex_restore_bg_aligned(player.vram_addr, scratch, SCREEN_STRIDE);
    }
    
    /* 10. Save new background and draw sprite */
    if (action == ACTOR_UPDATE_DRAW || action == ACTOR_UPDATE_MOVE) {
        modex_save_bg_aligned(new_vram, scratch, SCREEN_STRIDE);
        modex_sprite_blit_aligned(new_vram, sprite_cache, SCREEN_STRIDE);
        player.vram_addr = new_vram;
    }
    
    /* 11. Commit frame state for next iteration */
    retro_actor_commit_ex(&player, &viewport);
    retro_modex_tilemap_commit_frame(&tilemap);
}
```

### Why This Order Works

1. **Scroll update before VRAM calc**: Ensures sprite position is relative to new scroll
2. **Visibility check before VBLANK**: Determines what work is needed
3. **Tile streaming after scroll apply**: Tiles draw off-screen in new position
4. **Tile streaming before sprite render**: Background save captures fresh tile data
5. **Commit at end**: Saves state for next frame's detection logic

### Actor Visibility States

The actor system tracks sprite visibility with these states:

| State | Meaning |
|-------|---------|
| `ACTOR_HIDDEN` | Fully off-screen, no rendering needed |
| `ACTOR_VISIBLE` | On-screen, needs background save/restore |
| `ACTOR_ENTERING` | Just became visible (was hidden) |
| `ACTOR_EXITING` | Just became hidden (was visible) |

Update actions returned by `retro_actor_update_visibility_ex()`:

| Action | When | What to Do |
|--------|------|------------|
| `ACTOR_UPDATE_NONE` | No change needed | Skip rendering |
| `ACTOR_UPDATE_DRAW` | Sprite entering screen | Save bg, draw sprite |
| `ACTOR_UPDATE_MOVE` | Sprite moved/scrolled | Restore old, save new, draw |
| `ACTOR_UPDATE_RESTORE` | Sprite exiting screen | Restore background only |

### Camera Scroll vs Sprite Movement

The `retro_actor_update_visibility_ex()` function detects both:

1. **Sprite movement**: Actor's `world_x/y` changed → VRAM address changes
2. **Camera scroll**: Viewport moved → same world position has different VRAM address

Detection uses VRAM address comparison:
```c
/* If VRAM address changed, sprite needs redraw (moved OR scrolled) */
if (new_vram != actor->vram_addr) {
    return ACTOR_UPDATE_MOVE;
}
```

## Performance Notes

- Minimize VGA register writes (batch when possible)
- Keep Map Mask index set, only change data port
- Use `out dx, ax` for index+data in single instruction where possible
- Unroll critical loops (16 rows for 16x16 sprites)
- Write Mode 1 is fastest for VRAM-to-VRAM copies (all planes at once)

## Blitter Variants Roadmap

### Overview

Different scenarios require different blitter optimizations. Not all sprites need masking, and composite sprites can mix opaque/masked sub-sprites for maximum performance.

### Blitter Matrix

| Variant | Source | Masking | Use Case | Priority |
|---------|--------|---------|----------|----------|
| `masked_ram_blit` | RAM | Yes | Dynamic/generated sprites | ✅ Done |
| `opaque_vram_blit` | VRAM | No | Solid tiles, sprite interiors | High |
| `masked_vram_blit` | VRAM | Yes | Transparent sprites from cache | High |
| `opaque_ram_blit` | RAM | No | Dynamic solid content | Low |

### Speed Hierarchy (Fastest to Slowest)

1. **Opaque VRAM→VRAM**: No masking, no segment overhead, bulk plane copy
2. **Masked VRAM→VRAM**: Bit Mask per byte, but DS=ES=A000h
3. **Opaque RAM→VRAM**: Far pointer overhead, but no masking
4. **Masked RAM→VRAM**: Current implementation (full overhead)

### Opaque Blit Optimization

Opaque blits skip the Bit Mask register entirely:

```asm
; Opaque: just copy bytes, no masking needed
mov     al, [si]        ; Read pixel data (skip mask byte)
mov     [di], al        ; Write directly
```

For tiles, this is ~2x faster than masked blitting.

### Composite Sprites

Large sprites (32×32, 48×48) are composed of 16×16 sub-sprites. Interior sub-sprites that don't touch transparency can use opaque blitting:

```
32×32 Character (4 sub-sprites):
┌─────┬─────┐
│ M   │   M │   M = Masked (edges have transparency)
├─────┼─────┤
│ M   │   M │
└─────┴─────┘

48×48 Boss (9 sub-sprites):
┌─────┬─────┬─────┐
│ M   │  M  │   M │
├─────┼─────┼─────┤
│ M   │  O  │   M │   O = Opaque (fully solid interior)
├─────┼─────┼─────┤
│ M   │  M  │   M │
└─────┴─────┘─────┘
```

### Sprite Metadata Format

Each sprite/tile in the cache needs metadata:

```c
typedef struct {
    uint16_t vram_offset;    /* Offset in VRAM cache bank */
    uint8_t  width_tiles;    /* Width in 16px units (1, 2, 3...) */
    uint8_t  height_tiles;   /* Height in 16px units */
    uint8_t  mask_flags;     /* Bitmask: which sub-sprites need masking */
                             /* bit 0 = top-left, bit 1 = top-right, etc. */
} sprite_def_t;
```

Example for 32×32 with opaque bottom-right:
- `width_tiles = 2, height_tiles = 2`
- `mask_flags = 0b0111` (sub-sprites 0,1,2 masked; 3 opaque)

### Tile Storage Format

Tiles use a simpler format since they're typically opaque:

```
Opaque 16×16 Tile (128 bytes, no mask):
┌──────────────────────────────────┐
│ Plane 0: [pix0, pix1] × 16 rows  │  32 bytes
│ Plane 1: [pix0, pix1] × 16 rows  │  32 bytes
│ Plane 2: [pix0, pix1] × 16 rows  │  32 bytes
│ Plane 3: [pix0, pix1] × 16 rows  │  32 bytes
└──────────────────────────────────┘
```

Half the size of masked sprites (128 vs 256 bytes) → 2x cache capacity.

### Implementation Priority

1. **opaque_vram_blit_16x16** - Tiles are the most common blit operation
2. **masked_vram_blit_16x16** - Cached sprites with transparency
3. **Composite sprite renderer** - Walks sub-sprites, dispatches to opaque/masked
4. **8×8 tile variants** - For finer-grained tilemaps

## Collision Detection System

> **Full Documentation:** [docs/COLLISION_SYSTEM.md](docs/COLLISION_SYSTEM.md)

### Quick Reference

High-performance collision detection for DOS 16-bit environments:

- **Two-phase detection**: Spatial grid (broad) + AABB (narrow)
- **Layer/mask filtering**: 8-bit bidirectional collision layers
- **Tile collision**: Solid, platform (one-way), step-up for stairs
- **Movement helpers**: `move()` and `move_and_slide()` with physics
- **Zero allocations**: Static allocation fits within 64KB DOS limit

### Files

| File | Description |
|------|-------------|
| `engine/include/retro/collision_types.h` | Type definitions (AABB, layers, tile types) |
| `engine/include/retro/collision.h` | Main API header with inline docs |
| `engine/src/collision/collision.c` | Implementation (~965 lines) |
| `tests/test_collision.c` | Unit tests (33 tests) |
| `tests/bench_collision.c` | Performance benchmarks |

### Minimal Example

```c
#include <retro/collision.h>

/* Static allocation */
retro_collision_t col;
uint8_t tile_map[60 * 20];  /* 60x20 tiles */

retro_collision_config_t cfg = {
    .world_width = 960, .world_height = 320,
    .cell_size = 32,  /* Use 32 for maps > 40 tiles wide */
    .tile_collision_map = tile_map,
    .tile_map_width = 60, .tile_map_height = 20,
    .tile_size = 16
};
retro_collision_init(&col, &cfg);

/* Create player collision box */
retro_collision_box_t player;
retro_collision_box_init(&player, x, y, 16, 16,
    COLLISION_LAYER_PLAYER,
    COLLISION_LAYER_ENEMY | COLLISION_LAYER_PICKUP);
retro_collision_add(&col, &player);

/* Game loop: move with collision response */
retro_move_result_t result = {0};
retro_collision_move_and_slide(&col, &player, dx, dy, &result);
if (result.on_ground) can_jump = 1;
retro_collision_update(&col, &player);
```

### Grid Size Limits

| Cell Size | Max World Size | Use Case |
|-----------|---------------|----------|
| 16px | 640×416 | Small single-screen games |
| 32px | 1280×832 | Scrolling platformers/shmups |

For larger worlds: use tile-only collision or multiple grids.

## Camera System

> **Full Documentation:** [docs/CAMERA_SYSTEM.md](docs/CAMERA_SYSTEM.md)

### Quick Reference

Modern camera system with smooth follow, screen shake, and auto-scroll:

- **Follow modes**: Instant, smooth, dead zone, look-ahead, auto-scroll, manual
- **Screen shake**: Random, sinusoidal, decay shake effects
- **World bounds**: Automatic clamping to map edges
- **Sub-pixel precision**: 8.8 fixed-point for smooth movement
- **DOS compatible**: Pure integer math, static allocation

### Files

| File | Description |
|------|-------------|
| `engine/include/retro/camera.h` | Header with full API documentation |
| `engine/src/camera/camera.c` | Implementation (~586 lines) |
| `tests/test_camera.c` | Unit tests (27 tests) |

### Minimal Example

```c
#include <retro/camera.h>

retro_camera_t camera;
int16_t player_x = 100, player_y = 100;

/* Initialize */
retro_camera_init(&camera, 320, 200);
retro_camera_set_bounds(&camera, 0, 0, 960, 320);
retro_camera_set_target(&camera, &player_x, &player_y);
retro_camera_set_offset(&camera, -8, -8);  /* Center 16x16 sprite */
retro_camera_set_mode(&camera, CAMERA_MODE_SMOOTH);
retro_camera_set_smooth_speed(&camera, 8);

/* Game loop */
retro_camera_update(&camera);
retro_modex_tilemap_set_scroll(&tilemap, camera.x, camera.y);

/* Screen shake on hit */
retro_camera_shake(&camera, 8, 15, SHAKE_TYPE_DECAY);
```

### Camera Modes

| Mode | Behavior |
|------|----------|
| `CAMERA_MODE_INSTANT` | Snap to target (classic NES-style) |
| `CAMERA_MODE_SMOOTH` | Lerp toward target (modern feel) |
| `CAMERA_MODE_DEADZONE` | Target moves freely in center zone |
| `CAMERA_MODE_LOOKAHEAD` | Camera leads in movement direction |
| `CAMERA_MODE_AUTOSCROLL` | Constant velocity (ignores target) |
| `CAMERA_MODE_MANUAL` | Full manual control |
| `CAMERA_MODE_PLATFORMER` | Smooth X, Y only follows when grounded |
| `CAMERA_MODE_SHMUP` | Auto-scroll + constrained secondary axis |
