# Mode X Asset Tools

Tools for converting PNG images to Mode X game engine formats.

## Requirements

```bash
pip install Pillow
```

## png2modex.py

Converts indexed PNG images to Mode X binary formats for tiles and sprites.

### Quick Start

```bash
# Convert a single 16x16 sprite
python png2modex.py player.png player.bin --type sprite

# Convert a sprite sheet (auto-detect grid)
python png2modex.py enemies.png enemies.bin --type sprite --sheet

# Convert tileset with 16x16 tiles
python png2modex.py tileset.png tileset.bin --type tile --sheet

# Generate C header with embedded data
python png2modex.py player.png player.bin --type sprite --header player_sprite.h

# Also export the palette
python png2modex.py player.png player.bin --type sprite --palette player.pal
```

### Input Requirements

- **Format**: PNG (indexed, RGB, or RGBA)
- **Transparency** (one of):
  - **Alpha channel** (RGBA/LA): Pixels with alpha < 128 are transparent (preferred)
  - **Color index** (indexed PNG): Color index 0 is transparent by default (change with `--transparent`)
- **Size**: Single assets must match `--tile-size` (8 or 16)
- **Sheets**: Dimensions must be multiples of tile size

The tool auto-detects the image format:
- **RGBA/LA PNGs**: Alpha channel is used for transparency mask (recommended for modern workflows)
- **Indexed PNGs**: Color index comparison is used (traditional approach)
- **RGB PNGs**: Auto-converted to indexed (no transparency unless you specify `--transparent`)

### Output Formats

#### Tiles (--type tile)

Opaque tiles for tilemap backgrounds. No transparency support.

**16x16 Tiles**: 256 bytes each
- Organized by VGA plane for efficient Write Mode 1 upload
- Layout: `[plane0: 64B][plane1: 64B][plane2: 64B][plane3: 64B]`

**8x8 Tiles**: 64 bytes each
- Same planar organization

#### Sprites (--type sprite)

Masked sprites with transparency support.

**16x16 Sprites**: 320 bytes each
- Interleaved mask + pixel format
- Row format: 4 columns × `[mask][p0][p1][p2][p3]` = 20 bytes
- Mask bits: bit N = 1 if plane N pixel is opaque
- 16 rows × 20 bytes = 320 bytes total

**8x8 Sprites**: 80 bytes each
- Same format, 2 columns × 8 rows

#### Mirrored Sprites (--type sprite-mirror)

Sprites with pre-computed horizontal flip for left/right facing.

**16x16**: 640 bytes each (320 normal + 320 flipped)

### Command Line Options

```
Usage: png2modex.py <input.png> <output.bin> [options]

Positional Arguments:
  input                 Input PNG file
  output                Output binary file

Options:
  --type TYPE           Asset type: tile, sprite, sprite-mirror (default: sprite)
  --tile-size SIZE      Tile/sprite size: 8 or 16 (default: 16)
  --transparent INDEX   Transparent color index (default: 0)
  --palette FILE        Output palette file (.pal)
  --header FILE         Generate C header file (.h)
  --storage MODE        Storage mode: packed or strided (default: packed)
  --stride BYTES        Screen stride for strided mode (default: 256)
  --sheet               Treat input as sprite/tile sheet
  --cols N              Number of columns in sheet (auto-detect if omitted)
  --rows N              Number of rows in sheet (auto-detect if omitted)
  --verbose, -v         Verbose output
```

### Examples

#### Single Sprite

```bash
# 16x16 player sprite with transparent color 255 (magenta)
python png2modex.py player.png player.bin --type sprite --transparent 255
```

#### Sprite Sheet

```bash
# 8x4 grid of 16x16 enemy sprites
python png2modex.py enemies.png enemies.bin --type sprite --sheet --cols 8 --rows 4

# Auto-detect grid size from image dimensions
python png2modex.py enemies.png enemies.bin --type sprite --sheet
```

#### Tileset

```bash
# 16x16 tiles for background
python png2modex.py terrain.png terrain.bin --type tile --sheet

# 8x8 tiles (smaller size)
python png2modex.py font.png font.bin --type tile --tile-size 8 --sheet
```

#### With C Header

```bash
# Generate header with embedded data array
python png2modex.py player.png player.bin --type sprite --header player_data.h

# Output in player_data.h:
# static const uint8_t player_data[] = { 0x00, 0x12, ... };
```

### Palette File Format

The `--palette` option outputs a 768-byte binary file:
- 256 colors × 3 bytes (R, G, B)
- Values scaled to VGA DAC range (0-63)

Load in your game:
```c
void load_palette(const char *filename) {
  FILE *f;
    uint8_t pal[768];
  int i;

  f = fopen(filename, "rb");
    fread(pal, 1, 768, f);
    fclose(f);

  outp(0x3C8, 0);  /* Start at color 0 */
  for (i = 0; i < 768; i++) {
        outp(0x3C9, pal[i]);
    }
}
```

### Integration with Engine

#### Loading Tiles

```c
#include "terrain_data.h"  /* Generated header */

int i;
const uint8_t *tile_ptr;

/* Upload tiles to VRAM cache. */
for (i = 0; i < TERRAIN_COUNT; i++) {
  tile_ptr = &terrain_data[i * TERRAIN_BYTES_EACH];
    retro_modex_tilemap_upload_tile(&tilemap, i, tile_ptr);
}
```

#### Loading Sprites

```c
#include "player_data.h"  /* Generated header */

/* player_cache: VRAM offset your layout reserves for this sprite. */
modex_upload_sprite_16x16(player_cache, player_data, 0);
```

### Sprite Format Details

The interleaved mask format allows single-pass rendering:

```
Row 0 (20 bytes):
  Col 0: [mask0][pix0_p0][pix0_p1][pix0_p2][pix0_p3]
  Col 1: [mask1][pix1_p0][pix1_p1][pix1_p2][pix1_p3]  
  Col 2: [mask2][pix2_p0][pix2_p1][pix2_p2][pix2_p3]
  Col 3: [mask3][pix3_p0][pix3_p1][pix3_p2][pix3_p3]

mask byte:
  bit 0: pixel at plane 0 (x % 4 == 0) is opaque
  bit 1: pixel at plane 1 (x % 4 == 1) is opaque
  bit 2: pixel at plane 2 (x % 4 == 2) is opaque
  bit 3: pixel at plane 3 (x % 4 == 3) is opaque
```

The blitter tests each mask bit and conditionally writes the pixel.

### Tips

1. **Use indexed PNGs**: RGB images are auto-converted but may lose color accuracy
2. **Consistent palette**: All sprites/tiles in your game should share the same palette
3. **Transparent background**: Use color index 0 for transparency (or specify with `--transparent`)
4. **Power-of-2 sheets**: Sprite sheets work best as powers of 2 (64x64, 128x128, etc.)
5. **Test with verbose**: Use `-v` to see per-asset byte counts

### Troubleshooting

**"Image has no palette"**
- Convert your image to indexed color in your image editor
- Or let the tool auto-convert (may have quality loss)

**"Image too small for NxN assets"**
- Image dimensions must be at least tile-size × tile-size
- For sheets, dimensions must be multiples of tile-size

**Colors look wrong in game**
- Make sure you're loading the exported palette
- Check that transparent color index matches game expectations

## ring_strips.py

For a right-scrolling Mode X ring, `pack_strips` deduplicates four-pixel
strips and generates a NASM invocation for the layout. Choose the backing
height and any rows the game needs to retain in RAM. The remaining rows
are split equally across four upload phases. For example, 108 backed rows
and no RAM rows produce four 4×27 latch copies per incoming column.
Reserving four rows gives four 4×26 copies plus a planar RAM upload.

1. Pass consecutive chunks of chunky pixel rows, the backed height, the
   RAM row indices in pointer order, the cache base, the maximum block size
   and the page height to `pack_strips`. Write `result.assembly("sky")` to an
   assembly file and assemble it with `engine/asm/modex` on the include path.
2. Upload `result.blocks` once at the cache base. Each block contains four
   equal planes in order. Advance by one plane's length per block. Leave
   space for one extra strip. Use `row_ids` to index the unique `ram` rows
   after converting them to planar pixels. `offsets` is a table of 16-bit
   VGA addresses relative to the cache base.
3. Include [ring_strips.h](../engine/include/retro/ring_strips.h) and use
   `RETRO_RING_DEFINE_STRIPS(sky, width / 4, ram_count, step, map, rows, offsets)`
   at file scope. Use compile-time dimensions and the packer's `step`.
   The map selects a chunk for each place. Use a null row table for all VGA.
4. Call `RETRO_RING_STRIPS_RESET(sky, base, span)` with the loaded address
   span excluding the spare. Supply `sky_stream` to `retro_ring_init_stream`.
   Call `RETRO_RING_STRIPS_ADVANCE(sky, x)` immediately before scrolling.
   With at most one pixel of forward motion per frame, use
   `RETRO_RING_STRIPS_STEP(sky, x)` for a single comparison.

See [Skipstone's packer](../games/skipstone/make_pack.py) and the
[all-VGA and mixed test layouts](../demos/benchmark/src/test_ring_strips.asm).

### Bounded vertical panning

The default ring supports 200 page rows. To use taller pages, set
`RETRO_RING_MAX_ROWS` to a multiple of four up to 252 for the game, the
ring C and assembly objects and any generated strip assembly. The definition
changes the ring structure size. Use a matching `page_rows` when packing strips.
Check the cache budget again because both pages grow.

For each hidden page, set `clip_top` to the first visible row and
`clip_bottom` to that row plus the visible height. Use page Y coordinates
for cover and drawing, adding the first visible row to HUD positions.
After drawing, use `RETRO_RING_QUEUE_VIEW(&ring, top)` to queue the CRTC
start, wait for retrace, then call `retro_ring_finish_flip(&ring)`.
`bash build.sh bench` builds `ringpan.exe` with a separate 252-row ring
and the ordinary library keeps its default configuration.
