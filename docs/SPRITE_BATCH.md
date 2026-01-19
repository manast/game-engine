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
retro_sprite_batch_init(&batch, entries, 32, SCREEN_STRIDE);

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
| `BATCH_MOVE` | All three | Sprite changed position |
| `BATCH_ENTER` | Save + Draw | Sprite became visible |
| `BATCH_EXIT` | Restore only | Sprite left screen |

### Mirrored Sprites

For horizontally flipped sprites (e.g., player facing left):

```c
/* Add with mirror variant */
retro_sprite_batch_add_mirror(&batch,
    old_vram, new_vram, scratch, 
    mirrored_sprite_cache,  /* VRAM_ASSET_SPRITE_MIRROR data */
    BATCH_MOVE);
```

Note: Mirrored sprites use a different blitter and cannot be batched with normal sprites for the draw phase. They're drawn after the batch draw completes.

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

The batch uses custom ASM routines that process sprite lists:

### `modex_batch_restore_bg` / `modex_batch_save_bg`

- Sets Write Mode 1 **once**
- Processes all sprites in list
- Uses latch copy (all 4 planes simultaneously)

### `modex_batch_draw_plane`

- Called 4 times (once per plane)
- Sets Map Mask **once** per plane
- Processes all sprites for that plane
- Reads from plane 0 cache, writes to target plane

## Performance Comparison

| Sprites | Traditional | Batched | Improvement |
|---------|-------------|---------|-------------|
| 5       | 30 switches | 5       | 6×          |
| 10      | 60 switches | 5       | 12×         |
| 20      | 120 switches| 5       | 24×         |
| 32      | 192 switches| 5       | 38×         |

The improvement scales linearly with sprite count because the batch overhead is constant (5 mode switches) regardless of how many sprites are processed.

## Memory Requirements

```c
/* Per batch entry: 12 bytes */
typedef struct {
    uint16_t old_vram;      /* 2 bytes */
    uint16_t new_vram;      /* 2 bytes */
    uint16_t scratch;       /* 2 bytes */
    uint16_t sprite_cache;  /* 2 bytes */
    uint8_t flags;          /* 1 byte */
    uint8_t sprite_type;    /* 1 byte */
    /* 2 bytes padding */
} retro_sprite_batch_entry_t;

/* Static buffers (internal): 64 × 4 = 256 bytes each × 3 = 768 bytes */
```

For 32 sprites: 32 × 12 + 768 = **1,152 bytes total**

## Limitations

1. **Same stride required**: All sprites in a batch must use the same screen stride
2. **Maximum 64 sprites per batch**: Internal descriptor buffer limit
3. **Mirrored sprites**: Cannot be batched for draw phase (use individual blitter)
4. **16×16 sprites only**: Current ASM routines are hardcoded for 16×16

## Files

| File | Description |
|------|-------------|
| `engine/include/retro/sprite_batch.h` | API header |
| `engine/src/sprite/sprite_batch.c` | C implementation |
| `engine/asm/modex/sprite_batch.asm` | ASM batch routines |
