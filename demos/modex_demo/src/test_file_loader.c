/*
 * test_file_loader.c - Test demo for file-based asset loading
 * 
 * Loads tiles.bin and ship-yellow.bin from disk, displays them.
 * 
 * Tests:
 *   1. Palette bank allocation
 *   2. Palette loading from .pal file into allocated banks
 *   3. Tile loading to VRAM cache (packed format)
 *   4. Color0 sprite loading to VRAM cache
 *   5. Tile blitting to screen
 *   6. Color0 sprite blitting to screen
 * 
 * Controls:
 *   Any key - Exit
 * 
 * Expected output:
 *   - Background filled with tiles from tiles.bin
 *   - Yellow ship sprite from ship-yellow.bin displayed on top
 */

#include <conio.h>
#include <dos.h>
#include <stdio.h>
#include <string.h>

#include "retro/modex.h"
#include "retro/modex_blit.h"
#include "retro/file_loader.h"
#include "retro/palette.h"
#include "retro/vga.h"

/*============================================================================
 * CONFIGURATION
 *============================================================================*/

/* Asset paths - DOS 8.3 format (relative to working directory) */
#define TILES_BIN_PATH      "tiles.bin"
#define TILES_PAL_PATH      "tiles.pal"
#define SHIP_BIN_PATH       "shipyel.bin"
#define SHIP_PAL_PATH       "shipyel.pal"

/* VRAM layout for standard Mode X (stride 80) */
#define SCREEN_STRIDE       80      /* 320 pixels / 4 planes */
#define SCREEN_HEIGHT       200
#define VISIBLE_BYTES       (SCREEN_STRIDE * SCREEN_HEIGHT)

/* Cache layout - after visible screen area */
/* Visible: 0x0000 - 0x3E7F (80 × 200 = 16000 bytes) */
/* Cache starts at 0x3E80 */
#define TILE_CACHE_START    0x3E80
#define SPRITE_CACHE_START  0x6000  /* After tiles */

/* Asset counts from conversion */
#define TILE_COUNT          100     /* 25 original tiles × 4 quadrants */
#define SHIP_SPRITE_COUNT   8       /* 2 frames × 4 quadrants */

/* Tile size constants */
#define TILE_SIZE_PIXELS    16
#define TILE_SIZE_BYTES     64      /* In cache: 4 bytes × 16 rows */
#define TILE_BYTE_WIDTH     4       /* 16 pixels / 4 planes */

/*============================================================================
 * UTILITY FUNCTIONS
 *============================================================================*/

/* Wait for vertical retrace */
static void wait_vsync(void)
{
    /* Wait for end of current retrace */
    while (inp(0x3DA) & 0x08);
    /* Wait for start of next retrace */
    while (!(inp(0x3DA) & 0x08));
}

/* Set a single palette entry for testing */
static void set_palette_entry(uint8_t index, uint8_t r, uint8_t g, uint8_t b)
{
    outp(0x3C8, index);
    outp(0x3C9, r);
    outp(0x3C9, g);
    outp(0x3C9, b);
}

/*============================================================================
 * SIMPLE COLOR0 BLITTER (Write Mode 0 with color check)
 * 
 * For testing - a simple (non-optimized) color0 sprite blit.
 * Production code should use an ASM blitter for speed.
 *============================================================================*/

/* Blit a 16x16 color0 sprite from VRAM cache to screen */
static void blit_sprite_color0(uint16_t dest_offset, uint16_t src_offset,
                               uint16_t stride)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint8_t plane;
    uint16_t row;
    uint8_t col;
    uint8_t pixel;
    uint16_t src_row_offset;
    uint16_t dst_row_offset;
    
    /* Source data is uploaded to VRAM with each plane's data in its 
     * respective VGA plane, all at the SAME offset (not sequential).
     * So we read from src_offset in each plane, 64 bytes per plane. */
    
    for (plane = 0; plane < 4; plane++) {
        /* Set read map to read from this plane */
        outp(0x3CE, 0x04);  /* Read Map Select */
        outp(0x3CF, plane);
        
        /* Set map mask to write to this plane */
        outp(0x3C4, 0x02);  /* Map Mask */
        outp(0x3C5, 1 << plane);
        
        /* Source is at same offset in each plane (4 bytes × 16 rows = 64 bytes) */
        src_row_offset = src_offset;
        dst_row_offset = dest_offset;
        
        for (row = 0; row < 16; row++) {
            for (col = 0; col < 4; col++) {
                /* Read pixel from cache (same offset, different plane) */
                pixel = vram[src_row_offset + col];
                
                /* Only write if not color 0 (transparent) */
                if (pixel != 0) {
                    vram[dst_row_offset + col] = pixel;
                }
            }
            src_row_offset += 4;      /* Next row in source (packed 4 bytes/row) */
            dst_row_offset += stride;  /* Next row on screen */
        }
    }
    
    /* Restore all planes for writing */
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);
}

/*============================================================================
 * TILE BLITTING
 *============================================================================*/

/* Draw a 5x5 grid of the original 32x32 tiles (reconstructed from quadrants) */
static void draw_tile_grid(void)
{
    uint16_t tile_x, tile_y;
    uint16_t quadrant;
    uint16_t src_offset;
    uint16_t dest_offset;
    uint16_t screen_x, screen_y;
    uint16_t orig_tile;
    
    /* The tiles.bin has 100 quadrants (25 original tiles × 4 quadrants each)
     * Quadrant order: top-left, top-right, bottom-left, bottom-right
     * 
     * Original tile layout in tiles.png was 5×5 grid of 32×32 tiles
     * We'll draw a 5×5 grid of the original tiles to fill 160×160 pixels
     */
    
    for (tile_y = 0; tile_y < 5; tile_y++) {
        for (tile_x = 0; tile_x < 5; tile_x++) {
            /* Original tile index */
            orig_tile = tile_y * 5 + tile_x;
            
            /* Draw all 4 quadrants to reconstruct the 32×32 tile */
            /* Each quadrant is at: orig_tile * 4 + quadrant */
            
            /* Screen position (top-left of 32×32 tile area) */
            screen_x = tile_x * 32 + 40;  /* Offset to center on 320px screen */
            screen_y = tile_y * 32 + 20;  /* Offset from top */
            
            /* Quadrant 0: top-left (0,0) relative */
            quadrant = orig_tile * 4 + 0;
            src_offset = TILE_CACHE_START + (quadrant * TILE_SIZE_BYTES);
            dest_offset = (screen_y * SCREEN_STRIDE) + (screen_x / 4);
            modex_blit_tile(dest_offset, src_offset, SCREEN_STRIDE);
            
            /* Quadrant 1: top-right (+16,0) relative */
            quadrant = orig_tile * 4 + 1;
            src_offset = TILE_CACHE_START + (quadrant * TILE_SIZE_BYTES);
            dest_offset = (screen_y * SCREEN_STRIDE) + ((screen_x + 16) / 4);
            modex_blit_tile(dest_offset, src_offset, SCREEN_STRIDE);
            
            /* Quadrant 2: bottom-left (0,+16) relative */
            quadrant = orig_tile * 4 + 2;
            src_offset = TILE_CACHE_START + (quadrant * TILE_SIZE_BYTES);
            dest_offset = ((screen_y + 16) * SCREEN_STRIDE) + (screen_x / 4);
            modex_blit_tile(dest_offset, src_offset, SCREEN_STRIDE);
            
            /* Quadrant 3: bottom-right (+16,+16) relative */
            quadrant = orig_tile * 4 + 3;
            src_offset = TILE_CACHE_START + (quadrant * TILE_SIZE_BYTES);
            dest_offset = ((screen_y + 16) * SCREEN_STRIDE) + ((screen_x + 16) / 4);
            modex_blit_tile(dest_offset, src_offset, SCREEN_STRIDE);
        }
    }
}

/* Draw the ship sprite (first frame, all 4 quadrants) */
static void draw_ship(uint16_t x, uint16_t y)
{
    uint16_t src_offset;
    uint16_t dest_offset;
    
    /* Ship frame 0 = quadrants 0-3 in ship-yellow.bin */
    /* Draw as 32×32 by combining 4 16×16 quadrants */
    
    /* Quadrant 0: top-left */
    src_offset = SPRITE_CACHE_START + (0 * TILE_SIZE_BYTES);
    dest_offset = (y * SCREEN_STRIDE) + (x / 4);
    blit_sprite_color0(dest_offset, src_offset, SCREEN_STRIDE);
    
    /* Quadrant 1: top-right */
    src_offset = SPRITE_CACHE_START + (1 * TILE_SIZE_BYTES);
    dest_offset = (y * SCREEN_STRIDE) + ((x + 16) / 4);
    blit_sprite_color0(dest_offset, src_offset, SCREEN_STRIDE);
    
    /* Quadrant 2: bottom-left */
    src_offset = SPRITE_CACHE_START + (2 * TILE_SIZE_BYTES);
    dest_offset = ((y + 16) * SCREEN_STRIDE) + (x / 4);
    blit_sprite_color0(dest_offset, src_offset, SCREEN_STRIDE);
    
    /* Quadrant 3: bottom-right */
    src_offset = SPRITE_CACHE_START + (3 * TILE_SIZE_BYTES);
    dest_offset = ((y + 16) * SCREEN_STRIDE) + ((x + 16) / 4);
    blit_sprite_color0(dest_offset, src_offset, SCREEN_STRIDE);
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    retro_modex_state_t state;
    file_load_error_t err;
    int8_t pal_err;
    
    /* Palette state and bank allocations */
    static uint8_t base_palette[768];  /* Base palette storage */
    static retro_palette_t palette;
    retro_palette_bank_t tiles_bank;
    retro_palette_bank_t ship_bank;
    
    printf("Mode X File Loader Test\n");
    printf("=======================\n\n");
    
    printf("This demo will:\n");
    printf("  1. Allocate palette banks (224 for tiles, 32 for ship)\n");
    printf("  2. Load palettes into allocated banks\n");
    printf("  3. Load tiles.bin + shipyel.bin to VRAM\n");
    printf("  4. Display a 5x5 grid of 32x32 tiles\n");
    printf("  5. Display the ship sprite on top\n\n");
    
    printf("Press any key to start...\n");
    getch();
    
    /* Initialize Mode X */
    if (retro_modex_init(SCREEN_HEIGHT, &state) != RETRO_MODEX_OK) {
        printf("Failed to initialize Mode X!\n");
        return 1;
    }
    
    /* Initialize palette system */
    memset(base_palette, 0, sizeof(base_palette));
    retro_palette_init(&palette, base_palette);
    
    /* Allocate palette banks:
     * - Tiles: 224 colors at index 0 (28 banks of 8 = 224)
     *   We'll allocate as 128+64+32 = 224
     * - Ship: 32 colors at index 224
     */
    
    /* Allocate 128 colors at 0 for tiles (part 1) */
    pal_err = retro_palette_bank_alloc_at(&palette, 0, 128, &tiles_bank);
    if (pal_err != RETRO_PALETTE_OK) {
        retro_modex_shutdown();
        printf("Failed to allocate tiles palette bank 1!\n");
        return 1;
    }
    
    /* Allocate 64 colors at 128 for tiles (part 2) - we'll reuse tiles_bank */
    {
        retro_palette_bank_t temp;
        pal_err = retro_palette_bank_alloc_at(&palette, 128, 64, &temp);
        if (pal_err != RETRO_PALETTE_OK) {
            retro_modex_shutdown();
            printf("Failed to allocate tiles palette bank 2!\n");
            return 1;
        }
    }
    
    /* Allocate 32 colors at 192 for tiles (part 3) */
    {
        retro_palette_bank_t temp;
        pal_err = retro_palette_bank_alloc_at(&palette, 192, 32, &temp);
        if (pal_err != RETRO_PALETTE_OK) {
            retro_modex_shutdown();
            printf("Failed to allocate tiles palette bank 3!\n");
            return 1;
        }
    }
    
    /* Allocate 32 colors at 224 for ship */
    pal_err = retro_palette_bank_alloc_at(&palette, 224, 32, &ship_bank);
    if (pal_err != RETRO_PALETTE_OK) {
        retro_modex_shutdown();
        printf("Failed to allocate ship palette bank!\n");
        return 1;
    }
    
    printf("Allocated palette banks:\n");
    printf("  Tiles: 0-223 (224 colors)\n");
    printf("  Ship:  %d-%d (%d colors)\n", 
           ship_bank.start_index, 
           ship_bank.start_index + ship_bank.size - 1,
           ship_bank.size);
    printf("  Free:  %d colors\n", retro_palette_get_free_count(&palette));
    
    /* Clear screen to dark blue */
    retro_modex_clear(1);
    
    /* Set color 0 to black (transparent), color 1 to dark blue */
    set_palette_entry(0, 0, 0, 0);
    set_palette_entry(1, 0, 0, 20);
    
    /* Load tile palette (224 colors at index 0) */
    pal_err = retro_palette_load(TILES_PAL_PATH, 0, 224);
    if (pal_err != RETRO_PALETTE_OK) {
        retro_modex_shutdown();
        printf("Failed to load tiles.pal! Error: %d\n", pal_err);
        printf("Make sure tiles.pal is in the current directory.\n");
        return 1;
    }
    
    /* Load ship palette into its allocated bank (32 colors at index 224) */
    pal_err = retro_palette_bank_load(&palette, SHIP_PAL_PATH, &ship_bank);
    if (pal_err != RETRO_PALETTE_OK) {
        retro_modex_shutdown();
        printf("Failed to load shipyel.pal! Error: %d\n", pal_err);
        printf("Make sure shipyel.pal is in the current directory.\n");
        return 1;
    }
    
    /* Load tiles to VRAM cache (direct disk->VRAM, no remapping needed) */
    err = file_load_tiles_to_vram(TILES_BIN_PATH, TILE_CACHE_START,
                                  TILE_COUNT, 0, SCREEN_STRIDE);
    if (err != FILE_LOAD_OK) {
        retro_modex_shutdown();
        printf("Failed to load tiles.bin! Error: %d\n", err);
        printf("Make sure tiles.bin is in the current directory.\n");
        return 1;
    }
    
    /* Load ship sprites (direct disk->VRAM since palette remapping was
     * done at convert time with --palette-slot 224,32) */
    err = file_load_sprites_color0_to_vram(SHIP_BIN_PATH, SPRITE_CACHE_START,
                                           SHIP_SPRITE_COUNT, 0, SCREEN_STRIDE);
    if (err != FILE_LOAD_OK) {
        retro_modex_shutdown();
        printf("Failed to load shipyel.bin! Error: %d\n", err);
        printf("Make sure shipyel.bin is in the current directory.\n");
        return 1;
    }
    
    /* Draw the tile grid */
    draw_tile_grid();
    
    /* Draw the ship sprite (centered below tile grid) */
    draw_ship(144, 184 - 32);  /* Center horizontally, near bottom */
    
    /* Wait for key press */
    getch();
    
    /* Shutdown and return to text mode */
    retro_modex_shutdown();
    
    printf("\nTest complete!\n");
    printf("If you saw:\n");
    printf("  - A 5x5 grid of colored tiles (160x160 pixels)\n");
    printf("  - A YELLOW ship sprite below the tiles\n");
    printf("Then the palette bank allocator is working correctly!\n");
    
    return 0;
}
