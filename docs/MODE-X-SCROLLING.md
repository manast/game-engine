# Mode X Hardware Scrolling Architecture

## Overview

Adapts the dual-architecture scrolling system from Mode 0Dh (AGENTS.md) to Mode X's 256-color planar layout.

## Memory Layout Comparison

| Property | Mode 0Dh | Mode X |
|----------|----------|--------|
| Colors | 16 | 256 |
| Pixels per byte | 8 | 1 (across 4 planes) |
| Bytes per 320px row | 40 | 80 |
| Total VRAM | 64KB × 4 planes | 64KB × 4 planes |
| Addressable rows | 64KB / stride | 64KB / stride |

## Hardware Scrolling Registers

### Coarse Scroll (CRTC Start Address)
- **Register:** CRTC 0x0C (high), 0x0D (low)
- **Granularity:** 4 pixels horizontal (one VRAM address = 4 pixels)
- **Vertical:** 1 pixel (add `stride` bytes to move down 1 row)

### Fine Horizontal Scroll (Pel Panning)
- **Register:** Attribute Controller 0x13
- **Range:** 0-3 pixels (Mode X) or 0-7 (Mode 0Dh)
- **Usage:** Fine-tune horizontal position within 4-pixel boundary

### Combined Scroll Formula
```c
/* Mode X pixel-perfect horizontal scroll */
coarse_x = scroll_x >> 2;           /* 4-pixel units */
fine_x = scroll_x & 3;              /* 0-3 remainder */

start_addr = (scroll_y * stride) + coarse_x;
/* Set CRTC Start Address to start_addr */
/* Set Pel Panning to fine_x */
```

## Dual Architecture for Mode X

### Architecture Comparison Table

| Feature | Horizontal Mode | Vertical Mode |
|---------|----------------|---------------|
| **Stride** | 160 bytes (80 + 80 mirror) | 80-120 bytes |
| **Visible Width** | 320 pixels (80 bytes) | 320 pixels |
| **Horizontal Scroll** | Unlimited (circular + mirror) | Limited (±0 to ±80 pixels) |
| **Vertical Scroll** | Limited (25-40 tile rows) | Unlimited (circular buffer) |
| **Cache Location** | Top of VRAM | Right side of each row |
| **Best For** | Platformers, Metroidvanias | Shmups, vertical arcade |

---

## Horizontal Scroller Mode (Stride 160 with Mirroring)

### Memory Layout
```
Each Scanline (160 bytes):
┌────────────────────────────────┬────────────────────────────────┐
│  Bytes 0-79 (PRIMARY REGION)   │  Bytes 80-159 (MIRROR REGION)  │
│  320 pixels (20 tile columns)  │  Exact copy of primary region  │
└────────────────────────────────┴────────────────────────────────┘
         ↑                                    ↑
    VGA reads 80 bytes starting anywhere, seamlessly wraps via mirror
```

### Capacity Calculations (Stride 160)

**Base capacity:** 64KB / 160 = 409 pixel rows = 25 tile rows (no cache)

| Cache Base | Cache Size | Tiles (256B) | Sprites* | Buffer Rows | Max Map Height |
|------------|------------|--------------|----------|-------------|----------------|
| 0xFE00     | 512B       | 2 tiles      | 8 spr    | 406 rows    | **24 tiles**   |
| 0xFC00     | 1KB        | 4 tiles      | 16 spr   | 403 rows    | **24 tiles**   |
| 0xF800     | 2KB        | 8 tiles      | 32 spr   | 396 rows    | **24 tiles**   |
| 0xF000     | 4KB        | 16 tiles     | 64 spr   | 384 rows    | **23 tiles**   |
| 0xE000     | 8KB        | 32 tiles     | 128 spr  | 358 rows    | **21 tiles**   |
| 0xC000     | 16KB       | 64 tiles     | 256 spr  | 307 rows    | **18 tiles**   |
| 0x8000     | 32KB       | 128 tiles    | 512 spr  | 204 rows    | **11 tiles**   |

*Mode X 16×16 tile/sprite = 256 bytes in VRAM. Sprites column assumes cache used only for sprites.*

### Practical Considerations

**24 tile rows (384 pixels) is plenty for many games:**
- NES games: 240 pixels vertical (15 tiles) - Mode X exceeds this!
- Game Boy: 144 pixels (9 tiles)
- Many arcade platformers: 224 pixels (14 tiles)

**VRAM is a CACHE, not total storage!**
The tile/sprite counts in the table above are **concurrent limits**, not total game content:
- Full tile/sprite data lives in **RAM** (up to 640KB available)
- VRAM cache holds only what's **currently needed on screen**
- Stream new tiles/sprites from RAM → VRAM as player progresses
- Evict old tiles when no longer visible

**Example:** A game can have:
- 500 unique tiles total (in RAM: 128KB)
- 200 unique sprites total (in RAM: 51KB)
- But only 16-32 tiles + 8-16 sprites active in VRAM at once

**Cache Management Strategies:**
- **Zone-based:** Pre-load tiles for current area, swap on zone change
- **LRU eviction:** Automatically replace least-recently-used tiles
- **Predictive:** Look ahead in scroll direction, preload upcoming tiles
- **Priority tiers:** Lock essential tiles (player, UI), evict decorative first

**Cache vs Scroll Tradeoff - Per-Level Configuration:**
A game can choose different configurations per level:
- **Boss room:** Small area (18 tiles), needs many unique sprites → 16KB cache
- **Long corridor:** Large vertical area (24 tiles), reuses tiles → 1KB cache
- **Standard level:** Balanced (21-23 tiles), moderate variety → 4-8KB cache

### Example Game Configurations

| Game Style | Cache | Max Vert | Tiles | Sprites | Notes |
|------------|-------|----------|-------|---------|-------|
| **Minimalist platformer** | 1KB | 24 tiles | 4 | 16 | Reuse tiles heavily |
| **Standard platformer** | 4KB | 23 tiles | 16 | 64 | Good balance |
| **Detailed world** | 8KB | 21 tiles | 32 | 128 | Rich visuals |
| **Boss battle arena** | 16KB | 18 tiles | 64 | 256 | Many unique sprites |

### Mirroring Strategy

Same as Mode 0Dh - mirror only the column that changed during scrolling.

```c
/* Mirror one tile column (4 bytes × height rows) */
void modex_mirror_column(uint8_t tile_col, uint16_t start_row, uint16_t height) {
    uint16_t src = start_row * MODEX_HSCROLL_STRIDE + (tile_col * 4);
    uint16_t dst = src + 80;  /* +80 bytes to mirror region */
    
    for (uint16_t row = 0; row < height; row++) {
        /* Copy 4 bytes (one tile column = 16 pixels = 4 VRAM addresses) */
        /* Use all-planes write (Map Mask 0x0F) */
        for (int i = 0; i < 4; i++) {
            vram[dst + i] = vram[src + i];
        }
        src += MODEX_HSCROLL_STRIDE;
        dst += MODEX_HSCROLL_STRIDE;
    }
}
```

### CRTC Configuration
```c
/* Set 160-byte stride for horizontal scroller */
outp(0x3D4, 0x13);      /* CRTC Offset register */
outp(0x3D5, 80);        /* CRTC uses stride/2, so 80 = 160 bytes */
```

---

## Vertical Scroller Mode (Mode X, stride 96)

Vertical scrolling exploits the VGA's **circular VRAM addressing** - when Start Address exceeds 64KB, it wraps to 0. The cache is stored in the **stride slack** (extra bytes per row beyond the visible area).

### Memory Layout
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

### Quick Calculation Formula

```
Scroll Buffer = (320 + H_SLACK×2) × (200 + V_BUFFER) bytes
Cache         = 262,144 - Scroll Buffer bytes
```

### Recommended Configuration (±32 pixel horizontal, 2 tile row buffer)

| Parameter | Value | Notes |
|-----------|-------|-------|
| Horizontal pixels | 320 + 64 = 384 | ±32 pixel dodge room |
| Vertical pixels | 200 + 32 = 232 | 2 extra tile rows for streaming |
| Scroll buffer | 89,088 bytes | 384 × 232 |
| **Cache available** | **173,056 bytes** | 262,144 - 89,088 |
| Stride | 96 bytes | 384 / 4 planes |
| Cache start addr | 0x5700 | 22,272 bytes into each plane |

### Cache Capacity (173KB total)

| Asset Type | Size per Item | Maximum Count |
|------------|---------------|---------------|
| Tiles (16×16 opaque) | 256 bytes | **675 tiles** |
| Sprites (16×16 masked) | 320 bytes | **541 sprites** |
| Background saves (16×16) | 64 bytes | **2,704 slots** |

### Alternative Configurations

| H-Slack | V-Buffer | Scroll Buffer | Cache | Tiles | Sprites |
|---------|----------|---------------|-------|-------|---------|
| ±16 px  | 2 rows   | 81,664 bytes  | 180KB | 720   | 576     |
| ±32 px  | 2 rows   | 89,088 bytes  | 173KB | 675   | 541     |
| ±48 px  | 2 rows   | 96,512 bytes  | 166KB | 649   | 518     |
| ±64 px  | 2 rows   | 103,936 bytes | 158KB | 617   | 494     |

### CRTC Configuration

```c
/* Stride 96 for vertical scroller (CRTC uses stride/2) */
outp(0x3D4, 0x13);      /* CRTC Offset register */
outp(0x3D5, 48);        /* 48 × 2 = 96 bytes per row */
```

### Key Advantages

- **Infinite vertical scroll** via 64KB wrap
- **Massive cache** (173KB) in same VRAM for fast blits
- **No mirroring needed** (horizontal scroll limited to slack)
- **Simple math** - stride 96 is divisible by common tile sizes

---

## Sprite and Tile Cache

### Mode X Sprite Format (VRAM)

Unlike Mode 0Dh which stores sprites with interleaved mask+pixel data per plane, Mode X stores raw pixels in planar format:

```
16×16 Sprite (64 bytes in VRAM):
┌──────────────────────────────────────────┐
│ Plane 0: 4 bytes × 16 rows = 64 bytes    │  (pixels at x%4==0)
│ Plane 1: 4 bytes × 16 rows = 64 bytes    │  (pixels at x%4==1)
│ Plane 2: 4 bytes × 16 rows = 64 bytes    │  (pixels at x%4==2)
│ Plane 3: 4 bytes × 16 rows = 64 bytes    │  (pixels at x%4==3)
└──────────────────────────────────────────┘
Total: 256 bytes per sprite (same VRAM footprint as linear)
```

**Transparency:** Color 0 = transparent. Software must read-compare-write for masked blitting.

### Mode X Tile Format (VRAM)

Tiles are stored in planar format, ready for direct VRAM-to-VRAM copy:

```
16×16 Opaque Tile (64 bytes per plane × 4 planes = 256 bytes total):
- Plane 0: columns 0, 4, 8, 12 (4 bytes × 16 rows)
- Plane 1: columns 1, 5, 9, 13
- Plane 2: columns 2, 6, 10, 14
- Plane 3: columns 3, 7, 11, 15
```

### Cache Capacity Estimates

| Item Type | Size | 8KB Cache | 16KB Cache | 32KB Cache |
|-----------|------|-----------|------------|------------|
| 16×16 sprite (256B) | 256 bytes | 32 sprites | 64 sprites | 128 sprites |
| 16×16 tile (256B) | 256 bytes | 32 tiles | 64 tiles | 128 tiles |
| Background save (16×16) | 64 bytes | 128 saves | 256 saves | 512 saves |

---

## Background Save/Restore for Sprites

Since we're racing the beam (no double buffering), sprites need background save/restore.

### Save Location Strategy

**Horizontal Mode:**
- Background saves stored at top of VRAM (above tile cache)
- Each 16×16 sprite needs 64 bytes per save slot

**Vertical Mode (stride 80):**
- Background saves at top of VRAM
- Fixed allocation based on max sprites on screen

**Vertical Mode (stride > 80):**
- Can use right side of each row for saves
- More complex indexing but no separate region needed

### Save/Restore Operations

Mode X requires plane-by-plane operations:

```c
/* Save background (sprite about to be drawn) */
void modex_save_background(uint16_t screen_offset, uint16_t save_offset, 
                           uint8_t width, uint8_t height) {
    /* For each plane */
    for (uint8_t plane = 0; plane < 4; plane++) {
        select_read_plane(plane);
        select_write_planes(1 << plane);
        
        /* Copy width/4 bytes per row */
        uint16_t src = screen_offset;
        uint16_t dst = save_offset;
        for (uint8_t y = 0; y < height; y++) {
            for (uint8_t x = 0; x < width/4; x++) {
                vram[dst + x] = vram[src + x];
            }
            src += stride;
            dst += width/4;  /* Packed in save buffer */
        }
    }
}
```

---

## API Design

### Configuration Enums

```c
typedef enum {
    RETRO_MODEX_SCROLL_HORIZONTAL,  /* Unlimited horiz, limited vert */
    RETRO_MODEX_SCROLL_VERTICAL     /* Unlimited vert, limited horiz */
} retro_modex_scroll_mode_t;

/* Horizontal mode: cache size affects vertical capacity */
/* Choose based on level needs - can reconfigure between levels! */
typedef enum {
    RETRO_MODEX_HCACHE_512B = 0xFE00,  /* 2 tiles,   max 24 tile rows (minimalist) */
    RETRO_MODEX_HCACHE_1KB  = 0xFC00,  /* 4 tiles,   max 24 tile rows */
    RETRO_MODEX_HCACHE_2KB  = 0xF800,  /* 8 tiles,   max 24 tile rows */
    RETRO_MODEX_HCACHE_4KB  = 0xF000,  /* 16 tiles,  max 23 tile rows (recommended) */
    RETRO_MODEX_HCACHE_8KB  = 0xE000,  /* 32 tiles,  max 21 tile rows */
    RETRO_MODEX_HCACHE_16KB = 0xC000,  /* 64 tiles,  max 18 tile rows (boss rooms) */
    RETRO_MODEX_HCACHE_32KB = 0x8000,  /* 128 tiles, max 11 tile rows (special) */
} retro_modex_hcache_size_t;

/* Vertical mode: stride affects horizontal slack */
typedef enum {
    RETRO_MODEX_VSLACK_0_TILES  = 80,   /* No horizontal scroll */
    RETRO_MODEX_VSLACK_1_TILE   = 88,   /* ±16 pixels */
    RETRO_MODEX_VSLACK_2_TILES  = 96,   /* ±32 pixels */
    RETRO_MODEX_VSLACK_3_TILES  = 104,  /* ±48 pixels */
    RETRO_MODEX_VSLACK_4_TILES  = 112,  /* ±64 pixels */
    RETRO_MODEX_VSLACK_5_TILES  = 120,  /* ±80 pixels */
} retro_modex_vslack_size_t;
```

### Scroll Configuration Structure

```c
typedef struct {
    retro_modex_scroll_mode_t mode;
    
    union {
        struct {
            retro_modex_hcache_size_t cache_size;
        } horizontal;
        
        struct {
            retro_modex_vslack_size_t stride;
            uint16_t cache_base;  /* VRAM offset for tile cache */
        } vertical;
    };
    
    uint16_t map_width;   /* Tiles */
    uint16_t map_height;  /* Tiles */
} retro_modex_scroll_config_t;

typedef struct {
    uint16_t stride;           /* Bytes per scanline */
    uint16_t cache_base;       /* VRAM offset for cache */
    uint16_t cache_capacity;   /* Tiles that fit */
    uint16_t max_map_height;   /* Max vertical tiles */
    int16_t  max_scroll_x;     /* Horizontal scroll limit */
    int16_t  min_scroll_x;
    uint16_t scratch_base;     /* Background save area */
    uint16_t max_sprites;      /* Based on scratch capacity */
} retro_modex_scroll_layout_t;
```

---

## Comparison: Mode 0Dh vs Mode X Scrolling

| Feature | Mode 0Dh | Mode X |
|---------|----------|--------|
| **Horizontal mode capacity** | 47 tile rows | 24 tile rows (still > NES!) |
| **Vertical mode capacity** | 51+ tile rows | 51 tile rows |
| **Pel Panning range** | 0-7 pixels | 0-3 pixels |
| **Coarse scroll unit** | 8 pixels | 4 pixels |
| **Tile cache efficiency** | 128 bytes/tile | 256 bytes/tile |
| **Sprite transparency** | VGA Bit Mask HW | Software read-compare-write |
| **Colors** | 16 | 256 |

**Bottom Line:** 
- Mode X horizontal scrollers have ~24 tile rows max - enough for most classic platformer designs
- Mode 0Dh gives ~2× vertical capacity but only 16 colors
- Choose based on art requirements: need 256 colors? Use Mode X. Need huge vertical maps? Use Mode 0Dh.
