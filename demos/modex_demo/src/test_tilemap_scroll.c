/*
 * test_tilemap_scroll.c - Test tilemap scrolling with file-loaded tiles
 * 
 * Loads tiles.bin from disk and creates a scrollable tilemap.
 * Demonstrates the tilemap system with real artwork.
 * 
 * Controls:
 *   Arrow keys - Scroll the map
 *   ESC - Exit
 * 
 * The tiles.bin contains 100 quadrants (25 original 32x32 tiles split into
 * 16x16 quadrants). The tilemap uses these as individual 16x16 tiles.
 */

#include <conio.h>
#include <dos.h>
#include <stdio.h>
#include <string.h>

#include "retro/modex.h"
#include "retro/modex_blit.h"
#include "retro/modex_tilemap.h"
#include "retro/file_loader.h"
#include "retro/palette.h"
#include "retro/keyboard.h"
#include "retro/vga.h"

/*============================================================================
 * CONFIGURATION
 *============================================================================*/

/* Asset paths */
#define TILES_BIN_PATH      "tiles.bin"
#define TILES_PAL_PATH      "tiles.pal"

/* Screen configuration */
#define SCREEN_WIDTH        320
#define SCREEN_HEIGHT       200
#define SCREEN_STRIDE       80      /* 320 / 4 planes */

/* Tile configuration */
#define TILE_SIZE           16
#define TILE_COUNT          100     /* 25 original tiles × 4 quadrants */

/* Map configuration - larger than screen for scrolling */
#define MAP_WIDTH           40      /* 40 × 16 = 640 pixels */
#define MAP_HEIGHT          30      /* 30 × 16 = 480 pixels */

/* Scroll speed */
#define SCROLL_SPEED        2

/* VRAM layout - standard Mode X (stride 80) */
#define VISIBLE_SIZE        (SCREEN_STRIDE * SCREEN_HEIGHT)  /* 16000 bytes */
#define BUFFER_SIZE         (SCREEN_STRIDE * BUFFER_PIXEL_ROWS) /* 17920 bytes */
#define TILE_CACHE_START    0x4600  /* After scroll buffer (80 × 224 = 0x4600) */
#define TILE_STRIDE         4       /* Packed tiles: 4 bytes per row */

/* Tilemap buffer configuration */
#define TILES_X             21      /* Buffer width in tiles (320/16 + 1) */
#define BUFFER_PIXEL_ROWS   224     /* Buffer height (200 + 24 slack) */

/*============================================================================
 * GLOBAL STATE
 *============================================================================*/

/* Tilemap state */
static retro_modex_tilemap_t g_tilemap;

/* Map data - fill with a repeating pattern of our 100 tiles */
static uint8_t g_map[MAP_WIDTH * MAP_HEIGHT];

/*============================================================================
 * UTILITY FUNCTIONS
 *============================================================================*/

/* Wait for vertical retrace */
static void wait_vsync(void)
{
    while (inp(0x3DA) & 0x08);
    while (!(inp(0x3DA) & 0x08));
}

/* Set a single palette entry */
static void set_palette_entry(uint8_t index, uint8_t r, uint8_t g, uint8_t b)
{
    outp(0x3C8, index);
    outp(0x3C9, r);
    outp(0x3C9, g);
    outp(0x3C9, b);
}

/*============================================================================
 * MAP GENERATION
 * 
 * Creates a map using all 100 tile quadrants in a repeating pattern.
 * The original 25 tiles were arranged in a 5×5 grid, each split into
 * 4 quadrants (TL, TR, BL, BR).
 *============================================================================*/

static void generate_map(void)
{
    uint16_t x, y;
    uint16_t orig_tile_x, orig_tile_y;
    uint16_t quadrant_x, quadrant_y;
    uint16_t orig_tile;
    uint16_t quadrant;
    
    for (y = 0; y < MAP_HEIGHT; y++) {
        for (x = 0; x < MAP_WIDTH; x++) {
            /* Map each 16x16 tile to the correct quadrant of the original
             * 32x32 tile. This reconstructs the original image when tiled.
             * 
             * Original tile grid: 5×5 of 32×32 tiles
             * Quadrant layout per tile:
             *   [0=TL] [1=TR]
             *   [2=BL] [3=BR]
             */
            
            /* Which original 32x32 tile? (wrapping every 10 tiles = 160 pixels) */
            orig_tile_x = (x / 2) % 5;
            orig_tile_y = (y / 2) % 5;
            orig_tile = orig_tile_y * 5 + orig_tile_x;
            
            /* Which quadrant within that tile? */
            quadrant_x = x % 2;  /* 0=left, 1=right */
            quadrant_y = y % 2;  /* 0=top, 1=bottom */
            quadrant = quadrant_y * 2 + quadrant_x;
            
            /* Final tile index in tiles.bin (0-99) */
            g_map[y * MAP_WIDTH + x] = (uint8_t)(orig_tile * 4 + quadrant);
        }
    }
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(void)
{
    retro_modex_state_t state;
    retro_modex_tilemap_config_t config;
    file_load_error_t err;
    int8_t pal_err;
    int16_t scroll_x = 0, scroll_y = 0;
    int16_t max_scroll_x, max_scroll_y;
    int running = 1;
    
    /* Palette state */
    static uint8_t base_palette[768];
    static retro_palette_t palette;
    retro_palette_bank_t tiles_bank;
    
    printf("Tilemap Scroll Test\n");
    printf("===================\n\n");
    printf("Controls:\n");
    printf("  Arrow keys - Scroll the map\n");
    printf("  ESC - Exit\n\n");
    printf("Map size: %dx%d tiles (%dx%d pixels)\n", 
           MAP_WIDTH, MAP_HEIGHT, MAP_WIDTH * 16, MAP_HEIGHT * 16);
    printf("Press any key to start...\n");
    getch();
    
    /* Initialize keyboard handler */
    retro_keyboard_init();
    
    /* Initialize Mode X */
    if (retro_modex_init(SCREEN_HEIGHT, &state) != RETRO_MODEX_OK) {
        retro_keyboard_shutdown();
        printf("Failed to initialize Mode X!\n");
        return 1;
    }
    
    /* Initialize palette system */
    memset(base_palette, 0, sizeof(base_palette));
    retro_palette_init(&palette, base_palette);
    
    /* Allocate 224 colors for tiles (128+64+32) */
    {
        retro_palette_bank_t temp;
        pal_err = retro_palette_bank_alloc_at(&palette, 0, 128, &tiles_bank);
        if (pal_err != RETRO_PALETTE_OK) goto fail_palette;
        pal_err = retro_palette_bank_alloc_at(&palette, 128, 64, &temp);
        if (pal_err != RETRO_PALETTE_OK) goto fail_palette;
        pal_err = retro_palette_bank_alloc_at(&palette, 192, 32, &temp);
        if (pal_err != RETRO_PALETTE_OK) goto fail_palette;
    }
    
    /* Clear screen */
    retro_modex_clear(0);
    set_palette_entry(0, 0, 0, 0);  /* Black background */
    
    /* Load tile palette */
    pal_err = retro_palette_load(TILES_PAL_PATH, 0, 224);
    if (pal_err != RETRO_PALETTE_OK) {
        retro_modex_shutdown();
        retro_keyboard_shutdown();
        printf("Failed to load tiles.pal! Error: %d\n", pal_err);
        return 1;
    }
    
    /* Load tiles to VRAM cache */
    err = file_load_tiles_to_vram(TILES_BIN_PATH, TILE_CACHE_START,
                                  TILE_COUNT, 0, SCREEN_STRIDE);
    if (err != FILE_LOAD_OK) {
        retro_modex_shutdown();
        retro_keyboard_shutdown();
        printf("Failed to load tiles.bin! Error: %d\n", err);
        return 1;
    }
    
    /* Generate map data */
    generate_map();
    
    /* Configure tilemap for HORIZONTAL scroll mode */
    memset(&config, 0, sizeof(config));
    config.map_width = MAP_WIDTH;
    config.map_height = MAP_HEIGHT;
    config.tile_size = TILE_SIZE;
    config.screen_width = SCREEN_WIDTH;
    config.screen_height = SCREEN_HEIGHT;
    config.screen_stride = SCREEN_STRIDE;
    config.tile_cache_addr = TILE_CACHE_START;
    config.tile_stride = TILE_STRIDE;
    config.buffer_tiles_x = TILES_X;
    config.primary_bytes = SCREEN_STRIDE;  /* No mirroring for simple test */
    config.buffer_pixel_rows = BUFFER_PIXEL_ROWS;
    config.map_data = g_map;
    
    /* Initialize tilemap */
    retro_modex_tilemap_init(&g_tilemap, &config);
    retro_modex_tilemap_get_max_scroll(&g_tilemap, &max_scroll_x, &max_scroll_y);
    
    /* Draw initial tiles */
    retro_modex_tilemap_set_scroll(&g_tilemap, 0, 0);
    retro_modex_tilemap_draw_initial(&g_tilemap);
    retro_modex_tilemap_apply_scroll(&g_tilemap);
    
    /*========================================================================
     * MAIN LOOP
     *========================================================================*/
    while (running) {
        /* Poll keyboard */
        retro_keyboard_update();
        
        if (retro_key_down(KEY_ESC)) {
            running = 0;
            break;
        }
        
        /* Handle scroll input */
        if (retro_key_down(KEY_LEFT)) {
            scroll_x -= SCROLL_SPEED;
            if (scroll_x < 0) scroll_x = 0;
        }
        if (retro_key_down(KEY_RIGHT)) {
            scroll_x += SCROLL_SPEED;
            if (scroll_x > max_scroll_x) scroll_x = max_scroll_x;
        }
        if (retro_key_down(KEY_UP)) {
            scroll_y -= SCROLL_SPEED;
            if (scroll_y < 0) scroll_y = 0;
        }
        if (retro_key_down(KEY_DOWN)) {
            scroll_y += SCROLL_SPEED;
            if (scroll_y > max_scroll_y) scroll_y = max_scroll_y;
        }
        
        /* Update tilemap scroll position */
        retro_modex_tilemap_set_scroll(&g_tilemap, scroll_x, scroll_y);
        
        /* Wait for VBLANK */
        wait_vsync();
        
        /* Apply hardware scroll (during VBLANK) */
        retro_modex_tilemap_apply_scroll(&g_tilemap);
        
        /* Stream new tiles (after scroll applied) */
        retro_modex_tilemap_stream_tiles(&g_tilemap);
    }
    
    /* Cleanup */
    retro_modex_shutdown();
    retro_keyboard_shutdown();
    
    printf("\nTilemap scroll test complete!\n");
    printf("Scrolled through a %dx%d pixel world.\n", 
           MAP_WIDTH * 16, MAP_HEIGHT * 16);
    return 0;

fail_palette:
    retro_modex_shutdown();
    retro_keyboard_shutdown();
    printf("Failed to allocate palette banks!\n");
    return 1;
}
