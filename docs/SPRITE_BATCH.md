# Batch Sprite Renderer

## Overview

The batch sprite renderer minimizes VGA register switches by processing all sprites together in optimized phases. Instead of per-sprite plane switching, it batches operations to achieve up to **10× fewer VGA port writes**.

## The Problem

Traditional sprite rendering switches VGA registers for each sprite:

```
Per-sprite rendering (10 sprites):
┌─────────────────────────────────────────────────┐
│ For each sprite:                                │
│   restore background (1 WM switch)              │
│   save background (1 WM switch)                 │
│   draw: plane0 → plane1 → plane2 → plane3       │
│         (4 Map Mask switches)                   │
└─────────────────────────────────────────────────┘
Total: 10 × 6 = 60 register switches
```

## The Solution: Batched Phase Processing

The batch renderer processes ALL sprites for each phase before moving to the next:

```
Batched rendering (10 sprites):
┌─────────────────────────────────────────────────┐
│ PHASE 1: All restores (Write Mode 1, 1 switch)  │
│   restore sprite 0, 1, 2, ... 9                 │
├─────────────────────────────────────────────────┤
│ PHASE 2: All saves (Write Mode 1, 0 switches)   │
│   save sprite 0, 1, 2, ... 9                    │
├─────────────────────────────────────────────────┤
│ PHASE 3: Per-plane draws (4 Map Mask switches)  │
│   Plane 0: draw all 10 sprites                  │
│   Plane 1: draw all 10 sprites                  │
│   Plane 2: draw all 10 sprites                  │
│   Plane 3: draw all 10 sprites                  │
└─────────────────────────────────────────────────┘
Total: 1 + 0 + 4 = 5 register switches (12× fewer!)
```

## API Usage

### Basic Example

```c
#include <retro/sprite_batch.h>

/* Static allocation (required for DOS) */
retro_sprite_batch_entry_t entries[32];
retro_sprite_batch_t batch;

/* Initialize once at startup */
retro_sprite_batch_init(&batch, entries, 32, SCREEN_STRIDE, SCREEN_STRIDE);

/* Each frame: */
retro_sprite_batch_clear(&batch);

/* Add sprites based on their update action */
if (player_moved) {
    retro_sprite_batch_add(&batch, 
        player_old_vram,    /* restore from here */
        player_new_vram,    /* save/draw here */
        player_scratch,     /* background buffer */
        player_cache,       /* sprite VRAM cache */
        BATCH_MOVE);        /* restore + save + draw */
}

if (enemy_entering) {
    retro_sprite_batch_add(&batch,
        0,                  /* no restore needed */
        enemy_vram,
        enemy_scratch,
        enemy_cache,
        BATCH_ENTER);       /* save + draw only */
}

if (bullet_exiting) {
    retro_sprite_batch_add(&batch,
        bullet_old_vram,
        0,                  /* no new position */
        bullet_scratch,
        0,                  /* no sprite to draw */
        BATCH_EXIT);        /* restore only */
}

/* Execute all operations in optimized order */
retro_sprite_batch_execute(&batch);
```

### Flag Combinations

| Flag | Meaning | Use Case |
|------|---------|----------|
| `BATCH_RESTORE` | Restore old background | Sprite moved or exited |
| `BATCH_SAVE` | Save new background | Sprite moved or entered |
| `BATCH_DRAW` | Draw sprite | Sprite visible |
| `BATCH_OPAQUE` | Copy every RAM pixel, including color zero | Solid RAM sprite part |
| `BATCH_MOVE` | All three | Sprite changed position |
| `BATCH_ENTER` | Save + Draw | Sprite became visible |
| `BATCH_EXIT` | Restore only | Sprite left screen |

### Mirrored Sprites

For new games, create both facing directions in plane-major RAM once during
loading, then batch the selected COLOR0 source. This is the verified path used
by the page-flipped demos and avoids runtime mirroring:

```c
static uint8_t RETRO_FAR player_right[4][256];
static uint8_t RETRO_FAR player_left[4][256];
static retro_sprite_batch_entry_ram_t ram_entries[32];
uint8_t RETRO_FAR (*facing_parts)[256];
uint8_t part;

/* Once during loading: convert four 16x16 quadrants, then mirror the 32x32. */
retro_sprite_planar_to_strided(source_pixels,
                               (uint8_t RETRO_FAR *)player_right,
                               4U * 256U, 0);
retro_sprite_mirror_32x32((const uint8_t RETRO_FAR *)player_right,
                          (uint8_t RETRO_FAR *)player_left);

retro_sprite_batch_init_ram(&batch, ram_entries, 32);

/* Each frame: select a direction and enqueue every quadrant. */
facing_parts = facing_left ? player_left : player_right;
for (part = 0; part < 4; part++) {
    retro_sprite_batch_add_ram_vram_bg_offsets(
        &batch,
        old_part_vram[part], new_part_vram[part],
        part_background_vram[part],
        (uint8_t RETRO_FAR *)facing_parts[part],
        old_x_offset, x_offset, BATCH_MOVE);
}
```

Each quadrant needs independent background storage, and page-flipped renderers
need one background slot per page. See `demos/modex_demo/src/demo_1942.c` and
`demos/modex_demo/src/shmup_pageflip.c` for complete ownership examples.

`retro_sprite_batch_add_mirror()` is a low-level path for cache data prepared
specifically for `modex_sprite_blit_aligned_mirror_strided()`. The current
`VRAM_ASSET_SPRITE_MIRROR` upload layout is not reconciled with that blitter,
so do not feed asset-manager mirror sheets to this call. Low-level mirrored
entries are drawn after the normal batched draw phase.

### Fully Opaque Parts

Use the opaque path for a 16x16 part whose entire rectangle is solid, such as
the center tile of a larger composite character. It stores only pixel values
in VRAM plane 0 and copies all of them, including color index zero:

```c
static const retro_part_def_t body_parts[] = {
    {
        .offset_x = 16,
        .offset_y = 16,
        .size = VRAM_SIZE_16x16,
        .frame_count = 1,
        .draw_mode = PART_DRAW_OPAQUE
    }
};

modex_upload_sprite_16x16_opaque_strided(
    body_cache, body_pixels, SCREEN_STRIDE);
```

`retro_composite_add_to_batch()` dispatches that part through
`retro_sprite_batch_add_opaque()`. Masked edge parts and opaque center parts
share the same four Map Mask selections. Opaque rows skip mask reads, tests,
and conditional branches.

RAM-backed composite parts use the same `PART_DRAW_OPAQUE` metadata. Their
batch entries carry `BATCH_OPAQUE`, and the RAM worker supports arbitrary
sub-byte X offsets plus top/bottom clipping. COLOR0 and opaque RAM descriptors
share one 64-entry internal draw buffer and the same four destination-plane
selections; their combined count cannot exceed 64.

The source contract is strict: opaque parts use the 16-byte-per-row maskless
layout produced by `modex_upload_sprite_16x16_opaque_strided()`. Do not mark an
existing masked cache entry as opaque. `PART_FLAG_COLOR0` is also different:
that path treats color zero as transparent, while `PART_DRAW_OPAQUE` copies it.

## Integration with Existing Code

The batch renderer is **optional** - it provides optimization but the existing individual blitters still work. To migrate:

### Before (per-sprite)

```c
/* Phase 1: Restore */
if (player_moved) modex_restore_bg_aligned_strided(old, scratch, stride, stride);
if (enemy_moved) modex_restore_bg_aligned_strided(old, scratch, stride, stride);

/* Phase 2: Save */
if (player_moved) modex_save_bg_aligned_strided(new, scratch, stride, stride);
if (enemy_moved) modex_save_bg_aligned_strided(new, scratch, stride, stride);

/* Phase 3: Draw */
if (player_visible) modex_sprite_blit_aligned_strided(new, cache, stride, stride);
if (enemy_visible) modex_sprite_blit_aligned_strided(new, cache, stride, stride);
```

### After (batched)

```c
retro_sprite_batch_clear(&batch);
if (player_moved) retro_sprite_batch_add(&batch, old, new, scratch, cache, BATCH_MOVE);
if (enemy_moved) retro_sprite_batch_add(&batch, old, new, scratch, cache, BATCH_MOVE);
retro_sprite_batch_execute(&batch);
```

## ASM Implementation Details

The batch builds compact descriptor lists and dispatches them through the
current ASM primitives.

### `modex_batch_restore_save_bg_no_mode`

- The C executor opens one Write Mode 1 session for VRAM-resident backgrounds.
- Aligned, precise, and RAM-pixel/VRAM-background lists share that session.
- The no-mode routines leave VGA mode ownership with the caller.

### `modex_batch_draw_mixed_all_planes`

- Draws masked and opaque VRAM descriptor lists in one four-plane pass.
- Precise VRAM and RAM sprites share a separate four-plane loop through
    `modex_batch_draw_ram_one_plane()` and
    `modex_batch_draw_opaque_ram_one_plane()`.
- Mirrored sprites retain their dedicated aligned mirror blitter.

## Performance Comparison

| Sprites | Traditional | Batched | Improvement |
|---------|-------------|---------|-------------|
| 5       | 30 switches | 5       | 6×          |
| 10      | 60 switches | 5       | 12×         |
| 20      | 120 switches| 5       | 24×         |
| 32      | 192 switches| 5       | 38×         |

The improvement scales linearly with sprite count because the batch overhead is constant (5 mode switches) regardless of how many sprites are processed.

### RAM Pixels with VRAM Backgrounds

RAM sprite pixels do not require RAM background storage. Allocate a strided
`5 x 16` VRAM slot per sprite per page, initialize state with
`retro_pageflip_sprite_init_vram()` or
`retro_composite_set_part_ram_vram_bg()`, and place restore/save around tile
streaming with `retro_sprite_batch_execute_restore_no_mode()` and
`retro_sprite_batch_execute_save_no_mode()`.

The far-RAM background API remains available as a capacity fallback. The batch
may mix both storage types in one frame. `batchbm.exe` validates both paths on
all four VGA planes; measured VRAM background transfers were roughly 1.7x to
2.0x faster than far-RAM transfers for 16x16 sprites.

## Memory Requirements

```c
/* Per packed batch entry: 11 bytes */
typedef struct {
    uint16_t old_vram;      /* 2 bytes */
    uint16_t new_vram;      /* 2 bytes */
    uint16_t scratch;       /* 2 bytes */
    uint16_t sprite_cache;  /* 2 bytes */
    uint8_t flags;          /* 1 byte */
    uint8_t sprite_type;    /* 1 byte */
    uint8_t x_offset;       /* 1 byte */
} retro_sprite_batch_entry_t;

/* Static descriptor buffers are shared across draw formats where possible. */
```

RAM-pixel entries are 19 packed bytes because they can name either a far-RAM
background or a VRAM scratch address. VRAM background capacity is 80 VGA
address bytes per sprite per page; the far-RAM fallback is 320 bytes per page.

## Limitations

1. **Same stride required**: All sprites in a batch must use the same screen stride
2. **Maximum 64 draw descriptors per format group**: COLOR0 and opaque RAM
    draws share one 64-entry limit
3. **Mirrored sprites**: Cannot be batched for draw phase (use individual blitter)
4. **Opaque source format**: VRAM draws require maskless strided plane-0 data;
    RAM draws require row-local plane-major pixels produced by
    `retro_sprite_linear_to_plane_major()` and `BATCH_OPAQUE`
5. **16×16 sprites only**: Current ASM routines are hardcoded for 16×16

## Files

| File | Description |
|------|-------------|
| `engine/include/retro/sprite_batch.h` | API header |
| `engine/src/sprite/sprite_batch.c` | C implementation |
| `engine/asm/modex/sprite_batch.asm` | ASM batch routines |
