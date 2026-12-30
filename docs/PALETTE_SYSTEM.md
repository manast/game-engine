# Palette Animation System

## Overview

The palette animation system provides hardware-level palette manipulation for VGA Mode X (256 colors). It enables classic retro effects like:

- **Palette cycling** - Animated water, fire, lava, energy effects
- **Fade in/out** - Screen transitions, death effects
- **Flash effects** - Damage feedback, explosions, power-ups
- **File-based loading** - Load .pal files with automatic bank allocation

All operations use the VGA DAC registers directly for zero CPU overhead during display.

## Files

| File | Description |
|------|-------------|
| `engine/include/retro/palette.h` | API header with full documentation |
| `engine/src/palette/palette.c` | Implementation (~650 lines) |

## Quick Start

### Loading Palettes from Disk

The recommended way to load palettes from asset files:

```c
#include <retro/palette.h>

/* Your 768-byte work palette buffer */
uint8_t work_palette[768];
retro_palette_t pal;
retro_palette_bank_t tiles_bank, player_bank;

/* Initialize palette system */
memset(work_palette, 0, sizeof(work_palette));
retro_palette_init(&pal, work_palette);

/* Load tiles palette at index 0 (auto-detects color count) */
uint16_t tiles_colors = retro_palette_load_file(&pal, "TILES.PAL", 0, &tiles_bank);
if (tiles_colors == 0) {
    /* Error loading palette */
}

/* Load player palette at index 16 */
uint16_t player_colors = retro_palette_load_file(&pal, "PLAYER.PAL", 16, &player_bank);

/* Apply to VGA */
retro_palette_upload(&pal);
```

### Hardcoded Palette

If your palette is embedded in code:

```c
#include <retro/palette.h>

/* Your 768-byte palette (256 colors × 3 RGB bytes) */
extern const uint8_t my_palette[768];

retro_palette_t pal;

/* Initialize */
retro_palette_init(&pal, my_palette);
retro_palette_upload(&pal);

/* Add exhaust flame cycling (indices 128-143, backward, every 2 frames) */
int8_t exhaust_cycle = retro_palette_cycle_add(&pal, 128, 16, 
    RETRO_PALETTE_CYCLE_BACKWARD, 2);

/* Game loop */
while (running) {
    /* ... game logic ... */
    
    retro_vga_wait_vsync();
    retro_palette_update(&pal);  /* Apply all effects */
    
    /* ... rendering ... */
}
```

## File-Based Palette Loading

### `retro_palette_load_file()`

The primary function for loading palette files. It handles:
1. Opening the file and detecting color count from file size
2. Allocating a palette bank at the specified index
3. Loading palette data into the work buffer

```c
/**
 * Load a palette file and automatically allocate a bank for it.
 *
 * @param pal         Palette state (must be initialized)
 * @param filename    Path to .pal file
 * @param bank_start  Starting color index (0-255)
 * @param bank        Output: allocated bank info
 * @return            Number of colors loaded, or 0 on error
 */
uint16_t retro_palette_load_file(retro_palette_t *pal, const char *filename,
                                  uint8_t bank_start, retro_palette_bank_t *bank);
```

### Palette File Format

Palette files (.pal) are raw binary:
- 3 bytes per color (R, G, B)
- 6-bit VGA values (0-63)
- Variable size (file_size / 3 = color count)
- Maximum 256 colors (768 bytes)

### Multiple Palette Banks

Games typically load multiple palettes for different asset types:

```c
retro_palette_bank_t tiles_bank;
retro_palette_bank_t player_bank;
retro_palette_bank_t enemies_bank;
retro_palette_bank_t effects_bank;

/* Load each at non-overlapping indices */
retro_palette_load_file(&pal, "TILES.PAL",   0,   &tiles_bank);   /* Colors 0-15 */
retro_palette_load_file(&pal, "PLAYER.PAL",  16,  &player_bank);  /* Colors 16-31 */
retro_palette_load_file(&pal, "ENEMIES.PAL", 32,  &enemies_bank); /* Colors 32-47 */
retro_palette_load_file(&pal, "EFFECTS.PAL", 48,  &effects_bank); /* Colors 48-63 */

/* Upload all at once */
retro_palette_upload(&pal);
```

### Legacy API

For cases where you need more control:

```c
/* Manually allocate bank, then load */
retro_palette_bank_t bank;
retro_palette_bank_alloc_at(&pal, 0, 16, &bank);  /* 16 colors at index 0 */
retro_palette_bank_load(&pal, "TILES.PAL", &bank);
```

## Palette Cycling

Palette cycling rotates colors within a range, creating animation without changing any pixel data. This technique was used extensively in classic DOS games for:

- Water reflections (Sonic, Commander Keen)
- Lava/fire (Metroid, Castlevania)
- Energy beams/shields (R-Type, Gradius)
- Glowing UI elements

### How It Works

```
Original palette (indices 128-131):
  [128]=Red, [129]=Orange, [130]=Yellow, [131]=White

After 1 cycle step (backward):
  [128]=Orange, [129]=Yellow, [130]=White, [131]=Red

After 2 cycle steps:
  [128]=Yellow, [129]=White, [130]=Red, [131]=Orange
```

The VGA hardware displays the new colors instantly - no sprite redraws needed!

### API

```c
/* Add a cycling range (up to 8 simultaneous ranges) */
int8_t slot = retro_palette_cycle_add(
    &pal,
    128,                              /* Start index */
    16,                               /* Number of colors */
    RETRO_PALETTE_CYCLE_BACKWARD,     /* Direction */
    2                                 /* Speed (frames per step) */
);

/* Modify existing cycle */
retro_palette_cycle_modify(&pal, slot, 
    RETRO_PALETTE_CYCLE_FORWARD,  /* New direction */
    4);                           /* New speed */

/* Remove a cycle */
retro_palette_cycle_remove(&pal, slot);

/* Clear all cycles */
retro_palette_cycle_clear(&pal);
```

### Speed Parameter

| Speed | Effect |
|-------|--------|
| 1 | Fastest - cycle every frame (60 Hz) |
| 2 | Every 2 frames (30 Hz) |
| 4 | Every 4 frames (15 Hz) |
| 8 | Slow - every 8 frames (~7.5 Hz) |

### Direction

| Value | Constant | Effect |
|-------|----------|--------|
| +1 | `RETRO_PALETTE_CYCLE_FORWARD` | Colors shift to higher indices |
| -1 | `RETRO_PALETTE_CYCLE_BACKWARD` | Colors shift to lower indices |

**Tip:** For exhaust flames, backward cycling makes the brightest color (usually at the end) appear at the sprite's hot core.

## Fade Effects

Screen fades for transitions:

```c
/* Fade to black (death, level end) */
retro_palette_fade_out(&pal, 4);  /* Speed 1-8 */

/* Fade from black (level start) */
retro_palette_fade_in(&pal, 4);

/* Check if fade complete */
if (!retro_palette_is_fading(&pal)) {
    /* Transition complete */
}
```

### Fade Speed

| Speed | Frames to Complete |
|-------|-------------------|
| 1 | ~63 frames (1 second) |
| 2 | ~32 frames (0.5 second) |
| 4 | ~16 frames (0.25 second) |
| 8 | ~8 frames (instant) |

## Flash Effects

Brief color overlay for feedback:

```c
/* White flash on damage */
retro_palette_flash(&pal, 63, 63, 63, 32, 8);
/*                        R   G   B  intensity  decay */

/* Red flash on hit */
retro_palette_flash(&pal, 63, 0, 0, 48, 4);
```

There is no public flash-status query. Call `retro_palette_update()` once per
frame; it reduces the flash intensity by `decay` and stops the effect
automatically.

### Flash Parameters

| Parameter | Range | Effect |
|-----------|-------|--------|
| R, G, B | 0-63 | Flash color (VGA 6-bit) |
| Intensity | 0-63 | Initial blend strength |
| Decay | 1-16 | How fast flash fades |

## Frame Update

Call once per frame during VBLANK:

```c
retro_vga_wait_vsync();
retro_palette_update(&pal);  /* Process all effects, upload to DAC */
```

This single call handles:
1. Advancing all active cycle ranges
2. Processing fade progression
3. Processing flash decay
4. Uploading modified colors to VGA DAC

## Memory Layout

The palette system maintains:

```c
typedef struct {
    const uint8_t *base_palette;      /* Original palette (768 bytes) */
    uint8_t        work_palette[768]; /* Modified copy */
    
    retro_palette_cycle_t cycles[8];  /* Up to 8 cycling ranges */
    retro_palette_fade_t  fade;       /* Fade state */
    retro_palette_flash_t flash;      /* Flash state */
} retro_palette_t;
```

Total size: ~800 bytes

## Example: Exhaust Flame

From `shmup_demo2.c` (`archive/legacy-demos` branch):

```c
/* Palette setup: indices 128-143 are flame colors */
/* 128=dark red, 129=red, ... 142=yellow, 143=white */

/* Sprite uses these palette indices */
static const uint8_t exhaust_sprite[16][16] = {
    /* Pixels use values 128-143 for flame colors */
    /* 0 = transparent */
};

/* Initialize palette cycling (backward = white->red flow) */
retro_palette_cycle_add(&pal, 128, 16, RETRO_PALETTE_CYCLE_BACKWARD, 2);

/* The flame animates automatically via palette cycling! */
/* No sprite redraws needed */
```

## Performance

| Operation | Cost |
|-----------|------|
| `retro_palette_update()` | ~50 DAC writes (only changed colors) |
| Cycling (per range) | 3×count DAC writes |
| Fade (full) | 768 DAC writes |
| Flash (full) | 768 DAC writes |

All DAC writes happen during VBLANK, so no visual tearing.

## Best Practices

1. **Design palettes for cycling** - Group related colors contiguously
2. **Use speed > 1** - Every-frame cycling (speed=1) can be too fast
3. **Backward for flames** - Brightest color at range end flows to core
4. **Limit concurrent cycles** - Each range adds DAC write overhead
5. **Combine with sprites** - Use cycling for "glow" effects around static sprites

## VGA Hardware Details

The palette system uses:
- **Port 0x3C8** - DAC write address
- **Port 0x3C9** - DAC data (R, G, B sequentially)

Each color is 6-bit (0-63), giving 262,144 possible colors but only 256 on screen.

Writes should occur during VBLANK (vertical blanking interval) to avoid snow/flicker on older VGA cards.
