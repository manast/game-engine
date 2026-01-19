/*
 * Full 64KB Circular Scroll Buffer for VGA Mode 0Dh
 * 
 * This demo uses the tilemap API for scrolling with procedurally
 * generated map data. Demonstrates:
 * - Automatic mode selection (horizontal for wide maps)
 * - Pixel-accurate smooth scrolling
 * - 8-way scrolling with keyboard input
 * - Write Mode 3 text overlay (HUD)
 * 
 * The tilemap API handles:
 * - VRAM buffer management with mirroring
 * - Tile cache in upper VRAM
 * - Circular horizontal scrolling (stride 84)
 * - CRTC register updates during VBLANK
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>
#include <stdio.h>

#include "retro/vga.h"
#include "retro/tilemap.h"

/* Map dimensions - this triggers HORIZONTAL scroll mode */
#define MAP_WIDTH        256
#define MAP_HEIGHT       44      /* Max: ~47 tile rows with default cache */

/* Number of unique tile types */
#define NUM_TILES        6

/* Stride for Write Mode 3 text - must match tilemap stride */
#define TEXT_STRIDE      84

/* ============================================================================
 * TILE GRAPHICS DATA
 * ========================================================================= */

static const uint8_t tile_grass[16][16] = {
    {10,10, 2,10, 2, 2,10, 2,10,10, 2, 2,10, 2,10,10},
    { 2,10,10, 2,10,10, 2,10, 2,10,10, 2,10,10, 2,10},
    {10, 2,10,10, 2,10,10, 2,10, 2,10,10, 2,10,10, 2},
    { 2, 2, 2,10, 2, 2,10, 2, 2, 2,10, 2, 2, 2,10, 2},
    { 6, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 6},
    { 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6},
    { 6, 6, 6,14, 6, 6, 6, 6, 6,14, 6, 6, 6, 6, 6, 6},
    { 6, 6, 6, 6, 6, 6,14, 6, 6, 6, 6, 6,14, 6, 6, 6},
    { 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6},
    { 6, 6,14, 6, 6, 6, 6, 6, 6, 6,14, 6, 6, 6, 6, 6},
    { 6, 6, 6, 6, 6, 6, 6,14, 6, 6, 6, 6, 6,14, 6, 6},
    { 6, 6, 6, 6,14, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6},
    { 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,14, 6, 6, 6, 6},
    { 6,14, 6, 6, 6, 6, 6, 6,14, 6, 6, 6, 6, 6,14, 6},
    { 6, 6, 6, 6, 6,14, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6},
    { 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6}
};

static const uint8_t tile_brick[16][16] = {
    { 7, 7, 7, 7, 7, 7, 7, 8, 7, 7, 7, 7, 7, 7, 7, 8},
    { 7,15,15, 7, 7, 7, 7, 8, 7, 7,15,15, 7, 7, 7, 8},
    { 7,15, 7, 7, 7, 7, 8, 8, 7,15, 7, 7, 7, 7, 8, 8},
    { 7, 7, 7, 7, 7, 8, 8, 8, 7, 7, 7, 7, 7, 8, 8, 8},
    { 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
    { 7, 7, 7, 8, 7, 7, 7, 7, 7, 7, 7, 8, 7, 7, 7, 7},
    {15,15, 7, 8, 7, 7,15,15, 7, 7, 7, 8, 7, 7,15,15},
    {15, 7, 7, 8, 7,15, 7, 7, 7, 7, 8, 8, 7,15, 7, 7},
    { 7, 7, 8, 8, 7, 7, 7, 7, 7, 8, 8, 8, 7, 7, 7, 7},
    { 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
    { 7, 7, 7, 7, 7, 7, 7, 8, 7, 7, 7, 7, 7, 7, 7, 8},
    { 7,15,15, 7, 7, 7, 7, 8, 7, 7,15,15, 7, 7, 7, 8},
    { 7,15, 7, 7, 7, 7, 8, 8, 7,15, 7, 7, 7, 7, 8, 8},
    { 7, 7, 7, 7, 7, 8, 8, 8, 7, 7, 7, 7, 7, 8, 8, 8},
    { 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
    { 7, 7, 7, 8, 7, 7, 7, 7, 7, 7, 7, 8, 7, 7, 7, 7}
};

static const uint8_t tile_water[16][16] = {
    { 1, 1, 1, 9, 9, 1, 1, 1, 1, 1, 9, 9, 1, 1, 1, 1},
    { 1, 1, 9, 9,11, 9, 1, 1, 1, 9, 9,11, 9, 1, 1, 1},
    { 1, 9, 9,11,11,11, 9, 1, 9, 9,11,11,11, 9, 1, 1},
    { 1, 9,11,11, 3,11, 9, 1, 9,11,11, 3,11, 9, 1, 1},
    { 1, 1, 9,11,11,11, 9, 1, 1, 9,11,11,11, 9, 1, 1},
    { 1, 1, 1, 9, 9, 9, 1, 1, 1, 1, 9, 9, 9, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 9, 9, 1, 1, 1, 1, 1, 1, 9, 9, 1, 1, 1, 1},
    { 1, 9, 9,11, 9, 1, 1, 1, 1, 9, 9,11, 9, 1, 1, 1},
    { 9, 9,11,11,11, 9, 1, 1, 9, 9,11,11,11, 9, 1, 1},
    { 9,11,11, 3,11, 9, 1, 1, 9,11,11, 3,11, 9, 1, 1},
    { 1, 9,11,11,11, 9, 1, 1, 1, 9,11,11,11, 9, 1, 1},
    { 1, 1, 9, 9, 9, 1, 1, 1, 1, 1, 9, 9, 9, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}
};

static const uint8_t tile_crate[16][16] = {
    { 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6},
    { 6,14,14, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,14,14, 6},
    { 6,14, 6,14, 6, 6, 6, 6, 6, 6, 6, 6,14, 6,14, 6},
    { 6, 6,14, 6,14,14,14,14,14,14,14,14, 6,14, 6, 6},
    { 6, 6, 6,14,14, 6, 6, 6, 6, 6, 6,14,14, 6, 6, 6},
    { 6, 6, 6,14, 6,14, 6, 6, 6, 6,14, 6,14, 6, 6, 6},
    { 6, 6, 6,14, 6, 6,14, 6, 6,14, 6, 6,14, 6, 6, 6},
    { 6, 6, 6,14, 6, 6, 6,14,14, 6, 6, 6,14, 6, 6, 6},
    { 6, 6, 6,14, 6, 6, 6,14,14, 6, 6, 6,14, 6, 6, 6},
    { 6, 6, 6,14, 6, 6,14, 6, 6,14, 6, 6,14, 6, 6, 6},
    { 6, 6, 6,14, 6,14, 6, 6, 6, 6,14, 6,14, 6, 6, 6},
    { 6, 6, 6,14,14, 6, 6, 6, 6, 6, 6,14,14, 6, 6, 6},
    { 6, 6,14, 6,14,14,14,14,14,14,14,14, 6,14, 6, 6},
    { 6,14, 6,14, 6, 6, 6, 6, 6, 6, 6, 6,14, 6,14, 6},
    { 6,14,14, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,14,14, 6},
    { 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6}
};

static const uint8_t tile_metal[16][16] = {
    { 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
    { 8,15, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,15, 8},
    { 8, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8},
    { 8, 7, 7,15, 8, 7, 7, 7, 7, 7, 7,15, 8, 7, 7, 8},
    { 8, 7, 7, 8, 0, 7, 7, 7, 7, 7, 7, 8, 0, 7, 7, 8},
    { 8, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8},
    { 8, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8},
    { 8, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8},
    { 8, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8},
    { 8, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8},
    { 8, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8},
    { 8, 7, 7,15, 8, 7, 7, 7, 7, 7, 7,15, 8, 7, 7, 8},
    { 8, 7, 7, 8, 0, 7, 7, 7, 7, 7, 7, 8, 0, 7, 7, 8},
    { 8, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8},
    { 8,15, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,15, 8},
    { 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8}
};

static const uint8_t tile_lava[16][16] = {
    { 4, 4,12, 4, 4, 4, 4,12,12, 4, 4, 4, 4,12, 4, 4},
    { 4,12,14,12, 4, 4,12,14,14,12, 4, 4,12,14,12, 4},
    {12,14,14,14,12,12,14,14,14,14,12,12,14,14,14,12},
    {12,14,14,14,14,14,14,14,14,14,14,14,14,14,14,12},
    { 4,12,14,14,14,14,14,14,14,14,14,14,14,14,12, 4},
    { 4, 4,12,14,14,14,14,14,14,14,14,14,14,12, 4, 4},
    { 4, 4,12,14,14,14,14,14,14,14,14,14,14,12, 4, 4},
    { 4,12,14,14,14,14,14,14,14,14,14,14,14,14,12, 4},
    {12,14,14,14,14,14,14,14,14,14,14,14,14,14,14,12},
    {14,14,14,14,14,14,14,14,14,14,14,14,14,14,14,14},
    {12,14,14,14,14,14,14,14,14,14,14,14,14,14,14,12},
    { 4,12,14,14,14,14,14,14,14,14,14,14,14,14,12, 4},
    { 4, 4,12,12,14,14,14,14,14,14,14,14,12,12, 4, 4},
    { 4, 4, 4,12,14,14,14,14,14,14,14,14,12, 4, 4, 4},
    { 4, 4,12,14,14,14,12,12,12,12,14,14,14,12, 4, 4},
    { 4,12,14,14,12,12, 4, 4, 4, 4,12,12,14,14,12, 4}
};

/* Pointers to tile data for conversion */
static const uint8_t (*g_tile_source[NUM_TILES])[16] = {
    tile_grass, tile_brick, tile_water, tile_crate, tile_metal, tile_lava
};

/* ============================================================================
 * BIOS FONT SUPPORT
 * ========================================================================= */

/* BIOS 8x8 font pointer - initialized at runtime via INT 10h */
static const uint8_t __far *g_font_8x8 = NULL;

/* Get BIOS 8x8 font pointer using INT 10h AH=11h AL=30h */
static void init_bios_font(void)
{
    volatile uint16_t font_seg = 0, font_off = 0;
    
    /* INT 10h AH=11h AL=30h BH=03h - Get 8x8 ROM font pointer
     * Returns: ES:BP = pointer to font
     * 
     * We must save/restore BP since Watcom uses it for the stack frame.
     */
    _asm {
        push    bp              ; Save BP (Watcom stack frame!)
        push    es              ; Save ES
        
        mov     ax, 0x1130
        mov     bh, 0x03        ; 8x8 ROM font (chars 0-127)
        int     0x10
        
        mov     font_seg, es    ; Save ES before restoring
        mov     font_off, bp    ; Save BP before restoring
        
        pop     es              ; Restore ES
        pop     bp              ; Restore BP (critical!)
    }
    
    g_font_8x8 = (const uint8_t __far *)MK_FP(font_seg, font_off);
}

/* ============================================================================
 * WRITE MODE 3 TEXT RENDERING
 * ========================================================================= */

/*
 * Draw a single character using Write Mode 3.
 * The font byte IS the mask - 1 bits get text color, 0 bits preserve background.
 * 
 * x, y are pixel coordinates relative to the VISIBLE screen (not VRAM buffer).
 * start_addr is the current VGA start address from apply_scroll.
 */
static void draw_char_wm3(uint16_t start_addr, int16_t x, int16_t y, 
                          char ch, uint8_t color)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    const uint8_t __far *font_ptr;
    uint16_t offset;
    int row;
    volatile uint8_t dummy;
    
    if (g_font_8x8 == NULL) return;
    if ((unsigned char)ch > 127) return;
    
    /* Calculate VRAM offset from screen-relative position */
    /* start_addr points to top-left of visible area */
    offset = start_addr + (uint16_t)y * TEXT_STRIDE + (uint16_t)(x >> 3);
    
    /* Get font data pointer */
    font_ptr = g_font_8x8 + ((unsigned char)ch * 8);
    
    /* Set up Write Mode 3 */
    outp(0x3CE, 0x00); outp(0x3CF, color);   /* Set/Reset = text color */
    outp(0x3CE, 0x01); outp(0x3CF, 0x0F);    /* Enable S/R all planes */
    outp(0x3CE, 0x05); outp(0x3CF, 0x03);    /* Write Mode 3 */
    outp(0x3CE, 0x08); outp(0x3CF, 0xFF);    /* Bit Mask = all */
    
    /* Draw 8 rows of font */
    for (row = 0; row < 8; row++) {
        dummy = vram[offset];               /* Latch background */
        vram[offset] = font_ptr[row];       /* Font byte = mask */
        offset += TEXT_STRIDE;              /* Next row */
    }
    
    /* Restore Write Mode 0 */
    outp(0x3CE, 0x05); outp(0x3CF, 0x00);
    outp(0x3CE, 0x01); outp(0x3CF, 0x00);
    outp(0x3CE, 0x08); outp(0x3CF, 0xFF);
}

/*
 * Draw a string using Write Mode 3.
 */
static void draw_string_wm3(uint16_t start_addr, int16_t x, int16_t y,
                            const char *str, uint8_t color)
{
    while (*str) {
        draw_char_wm3(start_addr, x, y, *str, color);
        str++;
        x += 8;  /* 8 pixels per character */
    }
}

/* ============================================================================
 * TILE FORMAT CONVERSION
 * ========================================================================= */

/* Converted tile data in planar format (128 bytes per tile) */
static uint8_t g_tile_data[NUM_TILES][128];

/*
 * Convert all tiles from color-index to planar format using tilemap API.
 */
static void init_tile_data(void)
{
    uint8_t i;
    for (i = 0; i < NUM_TILES; i++) {
        retro_tilemap_convert_tile(g_tile_source[i], g_tile_data[i]);
    }
}

/* ============================================================================
 * PROCEDURAL MAP GENERATION
 * ========================================================================= */

/* Map data array - filled with procedurally generated tile indices */
static uint8_t g_map_data[MAP_HEIGHT * MAP_WIDTH];

/*
 * Get tile index for a world position.
 * Creates varied zones based on row for visual interest.
 */
static uint8_t get_map_tile(int16_t col, int16_t row)
{
    uint8_t zone;
    
    /* Wrap coordinates */
    col = ((col % MAP_WIDTH) + MAP_WIDTH) % MAP_WIDTH;
    row = ((row % MAP_HEIGHT) + MAP_HEIGHT) % MAP_HEIGHT;
    
    /* Divide map into 8-row zones for visual variety */
    zone = (uint8_t)(row / 8);
    
    switch (zone) {
        case 0:  /* Rows 0-7: Water with grass islands */
            if (row < 2) return 2;  /* Water */
            if ((col + row) % 5 == 0) return 0;  /* Grass */
            return 2;  /* Water */
            
        case 1:  /* Rows 8-15: Checkerboard grass/brick */
            return ((col + row) & 1) ? 0 : 1;
            
        case 2:  /* Rows 16-23: Brick path with trees */
            if (col % 4 == 0) return 4;  /* Metal */
            if (row == 16 || row == 23) return 3;  /* Crate border */
            return 1;  /* Brick */
            
        case 3:  /* Rows 24-31: Dense forest */
            if ((col + row) % 3 == 0) return 4;  /* Metal */
            return 0;  /* Grass */
            
        case 4:  /* Rows 32-39: Water crossing */
            if (row == 35 || row == 36) {
                return (col % 8 < 2) ? 3 : 2;  /* Bridge crates in water */
            }
            return 2;  /* Water */
            
        default: /* Rows 40-43: Lava zone */
            if ((col % 6 < 2) || (row % 4 < 1)) return 5;  /* Lava */
            return 1;  /* Brick */
    }
}

/*
 * Generate the entire map data array.
 */
static void init_map_data(void)
{
    int16_t row, col;
    
    for (row = 0; row < MAP_HEIGHT; row++) {
        for (col = 0; col < MAP_WIDTH; col++) {
            g_map_data[row * MAP_WIDTH + col] = get_map_tile(col, row);
        }
    }
}

/* ============================================================================
 * SCROLL STATE (needs to be before HUD for draw_hud to access)
 * ========================================================================= */

static int16_t g_scroll_x = 0;
static int16_t g_scroll_y = 0;
static int16_t g_dx = 0;
static int16_t g_dy = 0;

/* ============================================================================
 * HUD RENDERING
 * ========================================================================= */

/*
 * Draw the HUD overlay using Write Mode 3.
 */
static void draw_hud(retro_tilemap_t *tilemap)
{
    char buf[40];
    uint16_t start_addr;
    int16_t sx, sy;
    
    /* Get current scroll position from tilemap */
    retro_tilemap_get_scroll(tilemap, &sx, &sy);
    
    /* Calculate start address directly from scroll position */
    /* This matches what apply_scroll sends to CRTC */
    start_addr = (uint16_t)(sy % 224) * 84 + (uint16_t)((sx / 8) % 42);
    
    /* Top-left: scroll position */
    sprintf(buf, "X:%4d Y:%4d", g_scroll_x, g_scroll_y);
    draw_string_wm3(start_addr, 8, 8, buf, 15);  /* White */
    
    /* Top-right: speed */
    sprintf(buf, "DX:%2d DY:%2d", g_dx, g_dy);
    draw_string_wm3(start_addr, 240, 8, buf, 14);  /* Yellow */
    
    /* Bottom: instructions */
    draw_string_wm3(start_addr, 8, 184, "WASD:Move +/-:Speed X:Stop ESC:Quit", 11);  /* Cyan */
}

/* ============================================================================
 * MAIN
 * ========================================================================= */

int main(void)
{
    retro_tilemap_t *tilemap = NULL;
    retro_tilemap_config_t config;
    retro_tilemap_error_t err;
    int key;
    
    /* Initialize BIOS font BEFORE setting graphics mode */
    init_bios_font();
    
    /* Generate tile graphics and map data */
    init_tile_data();
    init_map_data();
    
    /* Configure tilemap */
    config.map_width = MAP_WIDTH;
    config.map_height = MAP_HEIGHT;
    config.tile_size = 16;
    config.tile_cache_size = NUM_TILES;
    config.tile_data = &g_tile_data[0][0];
    config.map_data = g_map_data;
    
    /* Set VGA mode first */
    retro_vga_set_mode(VGA_MODE_0DH);
    
    /* Create tilemap - auto-selects HORIZONTAL mode for this map */
    err = retro_tilemap_create(&config, &tilemap);
    if (err != RETRO_TILEMAP_OK) {
        retro_vga_set_mode(VGA_MODE_TEXT);
        return 1;
    }
    
    /* Initial full-screen draw */
    retro_tilemap_draw_full(tilemap);
    
    /* DEBUG: Test text rendering at start - scroll is 0,0 so start_addr=0 */
    draw_string_wm3(0, 8, 8, "HELLO WORLD", 15);
    while (!kbhit()) {}  /* Wait for key to see if text appears */
    getch();
    
    /* Main loop */
    while (1) {
        /* Handle input */
        if (kbhit()) {
            key = getch();
            if (key == 27) break;  /* ESC to quit */
            
            /* 8-way movement */
            if (key == 'w' || key == 'W') { g_dy = -2; g_dx = 0; }
            if (key == 's' || key == 'S') { g_dy = 2; g_dx = 0; }
            if (key == 'a' || key == 'A') { g_dx = -2; g_dy = 0; }
            if (key == 'd' || key == 'D') { g_dx = 2; g_dy = 0; }
            if (key == 'q' || key == 'Q') { g_dx = -2; g_dy = -2; }
            if (key == 'e' || key == 'E') { g_dx = 2; g_dy = -2; }
            if (key == 'z' || key == 'Z') { g_dx = -2; g_dy = 2; }
            if (key == 'c' || key == 'C') { g_dx = 2; g_dy = 2; }
            if (key == 'x' || key == 'X') { g_dx = 0; g_dy = 0; }  /* Stop */
            
            /* Speed control */
            if (key == '+' || key == '=') {
                if (g_dx > 0) g_dx++;
                else if (g_dx < 0) g_dx--;
                if (g_dy > 0) g_dy++;
                else if (g_dy < 0) g_dy--;
            }
            if (key == '-') {
                if (g_dx > 1) g_dx--;
                else if (g_dx < -1) g_dx++;
                if (g_dy > 1) g_dy--;
                else if (g_dy < -1) g_dy++;
            }
        }
        
        /* Update scroll position */
        g_scroll_x += g_dx;
        g_scroll_y += g_dy;
        
        /* Set scroll position and update tilemap (draws new tiles) */
        retro_tilemap_set_scroll(tilemap, g_scroll_x, g_scroll_y);
        retro_tilemap_update(tilemap);
        
        /* Wait for VBLANK and apply scroll to hardware */
        retro_vga_wait_vsync();
        retro_tilemap_apply_scroll(tilemap);
        
        /* Draw HUD text AFTER apply_scroll so start_addr matches display */
        draw_hud(tilemap);
    }
    
    /* Cleanup */
    retro_tilemap_destroy(tilemap);
    retro_vga_set_mode(VGA_MODE_TEXT);
    
    return 0;
}
