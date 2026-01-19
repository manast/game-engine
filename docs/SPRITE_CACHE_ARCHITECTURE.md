# Mode X Sprite Cache Architecture

## Overview

This document explains the **plane 0 sprite cache** optimization used in the Mode X sprite blitting system. This technique provides **4× more sprite cache capacity** compared to naive all-plane storage, with **no performance penalty**.

## VGA Plane Architecture Recap

VGA Mode X uses 4 planes at a single 64KB address space (segment A000h):

```
                    ┌─────────────────────────────────────────────┐
Address 0x0000  →   │ Plane 0  │ Plane 1  │ Plane 2  │ Plane 3   │
                    ├──────────┼──────────┼──────────┼───────────┤
Address 0x0001  →   │ Plane 0  │ Plane 1  │ Plane 2  │ Plane 3   │
                    ├──────────┼──────────┼──────────┼───────────┤
     ...            │   ...    │   ...    │   ...    │   ...     │
                    └─────────────────────────────────────────────┘
                           ↑
                   All 4 planes exist at EVERY address!
                   Reading/writing selects which plane via registers.
```

- **Map Mask** (Sequencer register 2, port 3C4h): Selects which planes receive CPU **writes** (bitmask 0x01-0x0F)
- **Read Map Select** (GC register 4, port 3CEh): Selects which single plane the CPU **reads** from (0-3)

**Critical insight:** These are **independent controls**. You can read from one plane and write to a completely different plane!

## The Problem: Naive Sprite Storage

A naive approach stores sprite data to all 4 planes:

```c
/* WASTEFUL: Writing same data to all 4 planes */
outp(0x3C4, 0x02);  /* Map Mask index */
outp(0x3C5, 0x0F);  /* All planes! */

for (i = 0; i < 320; i++) {
    vram[cache_offset + i] = sprite_data[i];  /* Written to ALL planes */
}
```

**Result:** Each sprite consumes 320 bytes of ADDRESS SPACE, but those 320 bytes are duplicated across all 4 planes. The other 3 planes hold redundant copies.

## The Solution: Plane 0 Only Storage

Store sprite data to **plane 0 only**, then have blitters read from plane 0:

```c
/* EFFICIENT: Write to plane 0 only */
outp(0x3C4, 0x02);  /* Map Mask index */
outp(0x3C5, 0x01);  /* Plane 0 only! */

for (i = 0; i < 320; i++) {
    vram[cache_offset + i] = sprite_data[i];  /* Only plane 0 */
}
outp(0x3C5, 0x0F);  /* Restore all planes */
```

**Result:** Planes 1-3 are FREE at the same addresses! You can now store **3 more sprites** in the same 320 address range:

```
Address Range 0xB000-0xB13F (320 bytes):
  ┌────────────────────────────────────────────────────────┐
  │ Sprite A │ Sprite B │ Sprite C │ Sprite D             │
  │ (plane 0)│ (plane 1)│ (plane 2)│ (plane 3)            │
  └────────────────────────────────────────────────────────┘
  
  4 sprites in the space previously used by 1!
```

## How the Blitter Works

The key is the **interleaved sprite format**:

```
Each sprite row (20 bytes):
  Column 0: [mask][p0][p1][p2][p3]  ← 5 bytes
  Column 1: [mask][p0][p1][p2][p3]  ← 5 bytes  
  Column 2: [mask][p0][p1][p2][p3]  ← 5 bytes
  Column 3: [mask][p0][p1][p2][p3]  ← 5 bytes
```

The `p0`, `p1`, `p2`, `p3` bytes are the **color values to write to each destination plane**. They are NOT stored in separate VGA planes - they're stored as **sequential bytes** all within plane 0.

**Blitting process:**

```nasm
; Set Read Map to plane 0 ONCE at start
mov dx, 0x3CE
mov ax, 0x0004          ; GC index 4, data = 0 (plane 0)
out dx, ax

; For each destination plane (0-3):
BLIT_PLANE 0:
    Set Map Mask = 0x01     ; Write to screen plane 0
    Read offset 1 (p0 byte) ; From cache plane 0!
    Write to screen         ; Goes to screen plane 0
    
BLIT_PLANE 1:
    Set Map Mask = 0x02     ; Write to screen plane 1  
    Read offset 2 (p1 byte) ; Still reading from cache plane 0!
    Write to screen         ; Goes to screen plane 1
    
BLIT_PLANE 2:
    Set Map Mask = 0x04     ; Write to screen plane 2
    Read offset 3 (p2 byte) ; Still reading from cache plane 0!
    Write to screen         ; Goes to screen plane 2
    
BLIT_PLANE 3:
    Set Map Mask = 0x08     ; Write to screen plane 3
    Read offset 4 (p3 byte) ; Still reading from cache plane 0!
    Write to screen         ; Goes to screen plane 3
```

## Performance Analysis

**I/O operations (per sprite blit):**

| Operation | Count | Notes |
|-----------|-------|-------|
| Set Read Map | 1 | Once at start (plane 0) |
| Set Map Mask | 4 | Once per destination plane |
| **Total I/O** | **5** | Same as all-plane storage! |

**Memory access is identical** - we read the same number of bytes, just from different byte offsets within plane 0.

**Conclusion:** Zero performance penalty, 4× capacity gain.

## Why Interleaved Format?

The interleaved format `[mask][p0][p1][p2][p3]` provides excellent **cache locality**:

```nasm
; When checking mask and reading pixel:
mov al, [si - 2]    ; mask (for plane 1)
test al, 0x02       ; check mask bit  
mov al, [si]        ; pixel value - just 2 bytes away!
```

With a **planar format** (all masks, then all plane 0, then all plane 1...), the mask and pixel would be hundreds of bytes apart, causing cache misses on 486+.

## Capacity Calculations

Given sprite cache at 0xB000 with 4KB available:

| Approach | Sprites per 4KB | Notes |
|----------|-----------------|-------|
| **Naive (all planes)** | 12 | 4096 ÷ 320 = 12.8 |
| **Plane 0 only** | **51** | 4096 × 4 ÷ 320 = 51.2 |

To use all 4 planes for different sprites, you need a sprite ID → plane mapping:

```c
uint8_t sprite_plane = sprite_id % 4;       /* 0-3 */
uint16_t sprite_addr = base + (sprite_id / 4) * 320;
```

**Note:** The current engine stores all sprites in plane 0 only, achieving the 4× capacity without the complexity of multi-plane sprite lookup. This is sufficient for most games.

## VGA Register Quick Reference

| Register | Port | Index | Purpose |
|----------|------|-------|---------|
| Map Mask | 3C4h | 0x02 | Which planes receive CPU writes (bitmask) |
| Read Map Select | 3CEh | 0x04 | Which plane CPU reads from (0-3) |
| GC Mode | 3CEh | 0x05 | Write mode (bit 6 must be 1 for Mode X!) |

**Example: Read from plane 0, write to plane 2:**

```nasm
; Set Read Map to plane 0
mov dx, 0x3CE
mov ax, 0x0004      ; Index 4, data 0
out dx, ax

; Set Map Mask to plane 2
mov dx, 0x3C4  
mov ax, 0x0402      ; Index 2, data 0x04 (plane 2)
out dx, ax

; Now: reads come from plane 0, writes go to plane 2
mov al, [si]        ; Reads VRAM plane 0
mov [di], al        ; Writes to VRAM plane 2
```

## Files Implementing This Architecture

| File | Purpose |
|------|---------|
| [engine/asm/modex/sprite_blit.asm](../engine/asm/modex/sprite_blit.asm) | All blitter implementations |
| [engine/include/retro/modex_sprite_blit.h](../engine/include/retro/modex_sprite_blit.h) | C API declarations |
| [engine/src/modex/modex_sprite.c](../engine/src/modex/modex_sprite.c) | `modex_upload_sprite_16x16()` |

## See Also

- [MODEX_SPRITE_BLITTING.md](MODEX_SPRITE_BLITTING.md) - Sprite rendering modes (aligned vs precise)
- [MODEX_ARCHITECTURE.md](MODEX_ARCHITECTURE.md) - Overall Mode X VRAM layout
- [MODEX_GAME_LOOP.md](MODEX_GAME_LOOP.md) - Frame timing and render order
