# Retro Game Engine - Development Guidelines

## Core Design Principles

### NO Double Buffering - Race the Raster Beam

This engine does **NOT** use double buffering. Instead, we race the raster beam:

1. Wait for VBLANK start
2. Restore sprite backgrounds (top-to-bottom, by Y coordinate)
3. Save new backgrounds (top-to-bottom)
4. Draw sprites (top-to-bottom)
5. Complete before the beam catches up

This approach:
- Saves ~32KB VRAM (no second page needed)
- Reduces memory bandwidth
- Authentic retro technique used on Amiga, Atari ST, etc.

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

### Sprite Rendering Order

Sprites MUST be sorted by Y coordinate and processed top-to-bottom:
1. Ensures correct overlap (sprites lower on screen draw on top)
2. Allows racing the beam (process before scanline is displayed)

### Memory Layout (Mode 0Dh: 320x200x16)

- Segment: A000h
- Bytes per scanline: 40 (320 pixels / 8 bits)
- Total visible: 8000 bytes per plane (0x0000 - 0x1F3F)
- Scratch area for backgrounds: starts at offset 0x2000

### Far Pointers

All sprite data arrays MUST be declared with `__far` qualifier in large memory model:
```c
static const uint8_t __far g_sprite_data[...];
```

This ensures the segment:offset is correctly passed to ASM blitter routines.

## Working Code Reference

### Minimal Bouncing Ball Demo
Location: `demos/sprite_demo/src/main_minimal.c`

This demonstrates the complete render loop:
1. `retro_vga_wait_vsync()` - Wait for VBLANK
2. `restore_background()` - Write Mode 1 copy from scratch to screen
3. `update_ball()` - Update positions
4. `save_background()` - Write Mode 1 copy from screen to scratch
5. `draw_ball()` - ASM masked blitter

### ASM Masked Blitter
Location: `engine/asm/sprite/masked_blit.asm`

- 16x16 sprites, 4 planes, fully unrolled (16 rows)
- Uses VGA Bit Mask register for hardware transparency
- Far pointer support for large memory model
- Pragma aux declaration forces stack-based calling convention

## File Structure

- `engine/asm/sprite/masked_blit.asm` - Hardware-accelerated masked sprite blitter
- `engine/src/vga/vga.c` - VGA mode setting, vsync, write mode helpers
- `engine/src/sprite/sprite_engine.c` - High-level sprite management
- `demos/sprite_demo/src/main_minimal.c` - Working reference implementation

## Performance Notes

- Minimize VGA register writes (batch when possible)
- Keep Map Mask index set, only change data port
- Use `out dx, ax` for index+data in single instruction where possible
- Unroll critical loops (16 rows for 16x16 sprites)
- Write Mode 1 is fastest for VRAM-to-VRAM copies (all planes at once)
