/*
 * Font Demo - Write Mode 3 Text Over Scrolling Background
 * 
 * Demonstrates:
 * - Using the tilemap API for scrolling backgrounds
 * - Write Mode 3 for fast transparent text rendering
 * - Dirty tile system for clean overlay rendering
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>
#include <stdio.h>

#include "retro/vga.h"
#include "retro/tilemap.h"

/* ============================================================================
 * DIRTY TILE SYSTEM
 * ========================================================================= */

#define SCREEN_TILES_X  20
#define SCREEN_TILES_Y  14
#define MAX_DIRTY_TILES 64

#define RESTORE_TEST_X   96
#define RESTORE_TEST_Y   80
#define RESTORE_TEST_W   64
#define RESTORE_TEST_H   48

/* Dirty tile tracking */
static struct {
    uint32_t bitmap[SCREEN_TILES_Y];    /* Dedup: 20 bits per row */
    uint8_t  list[MAX_DIRTY_TILES][2];  /* [tx, ty] pairs */
    uint8_t  count;                     /* Number of unique dirty tiles */
} g_dirty;

/*
 * Clear dirty tile list at start of frame.
 */
static void dirty_clear(void)
{
    memset(g_dirty.bitmap, 0, sizeof(g_dirty.bitmap));
    g_dirty.count = 0;
}

/*
 * Mark screen tiles under a screen-relative rectangle as dirty.
 * 
 * screen_x, screen_y = screen pixel position (0-319, 0-199)
 * w, h = size in pixels
 * 
 * This marks SCREEN tile coordinates (0-19 for X, 0-12 for Y).
 * For a STATIC HUD at fixed screen position, the screen tiles are simply:
 *   tx = screen_x / 16, ty = screen_y / 16
 * 
 * We do NOT use fine_x/fine_y here because the HUD is at a fixed SCREEN
 * position, not a world position that scrolls.
 */
static void dirty_mark_screen(int16_t screen_x, int16_t screen_y, 
                              int16_t w, int16_t h)
{
    int tx0, tx1, ty0, ty1, tx, ty;
    uint32_t bit;
    
    /* Clamp to screen bounds */
    if (screen_x < 0) { w += screen_x; screen_x = 0; }
    if (screen_y < 0) { h += screen_y; screen_y = 0; }
    if (screen_x + w > 320) w = 320 - screen_x;
    if (screen_y + h > 200) h = 200 - screen_y;
    if (w <= 0 || h <= 0) return;
    
    /* 
     * Convert screen pixel coordinates to screen TILE coordinates.
     * Screen tile (0,0) covers pixels (0,0) to (15,15).
     * Screen tile (1,0) covers pixels (16,0) to (31,15).
     * etc.
     */
    tx0 = screen_x / 16;
    tx1 = (screen_x + w - 1) / 16;
    ty0 = screen_y / 16;
    ty1 = (screen_y + h - 1) / 16;
    
    /* Clamp tile coords */
    if (tx0 < 0) tx0 = 0;
    if (ty0 < 0) ty0 = 0;
    if (tx1 >= SCREEN_TILES_X) tx1 = SCREEN_TILES_X - 1;
    if (ty1 >= SCREEN_TILES_Y) ty1 = SCREEN_TILES_Y - 1;
    
    /* Mark each tile, add to list if new */
    for (ty = ty0; ty <= ty1; ty++) {
        for (tx = tx0; tx <= tx1; tx++) {
            bit = 1UL << tx;
            if (!(g_dirty.bitmap[ty] & bit)) {
                g_dirty.bitmap[ty] |= bit;
                if (g_dirty.count < MAX_DIRTY_TILES) {
                    g_dirty.list[g_dirty.count][0] = (uint8_t)tx;
                    g_dirty.list[g_dirty.count][1] = (uint8_t)ty;
                    g_dirty.count++;
                }
            }
        }
    }
}

/* External ASM function - single tile VRAM copy (no longer needed here) */
/* extern void retro_vram_tile_copy_16x16(uint16_t dest_offset, uint16_t src_offset,
                                        uint16_t src_stride, uint16_t dst_stride); */

/*
 * Redraw all dirty tiles from the tilemap.
 * This restores the background before sprites/text are drawn.
 */
static void dirty_redraw(retro_tilemap_t *tilemap)
{
    uint8_t i;
    
    for (i = 0; i < g_dirty.count; i++) {
        uint8_t tx = g_dirty.list[i][0];
        uint8_t ty = g_dirty.list[i][1];
        
        /* Use the tilemap API which handles buffer math correctly */
        retro_tilemap_redraw_tile(tilemap, tx, ty);
    }
}

/* =========================================================================
 * DIRTY RESTORATION DEBUG TEST
 * ========================================================================= */

/*
 * Scribble a rectangular block directly into VRAM so we can watch
 * retro_tilemap_redraw_tile() put the background back.
 */
static void scribble_block(uint16_t start_addr, int px, int py, int w, int h)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    int byte_start = px >> 3;
    int byte_end = (px + w + 7) >> 3;
    int bytes_per_row = byte_end - byte_start;
    int row, col;
    const uint16_t stride = 84;
    
    if (bytes_per_row <= 0 || h <= 0) {
        return;
    }
    
    for (row = 0; row < h; row++) {
        uint16_t offset = (uint16_t)(start_addr + (uint16_t)(py + row) * stride + byte_start);
        for (col = 0; col < bytes_per_row; col++) {
            uint16_t addr = (uint16_t)(offset + col);
            vram[addr] ^= (uint8_t)(0xF0 >> (row & 3));  /* Visible stripe pattern */
        }
    }
}

/*
 * Run a focused restoration test: scribble → wait → restore
 * Repeats a few times so artifacts can be observed clearly.
 */
static void run_dirty_restore_test(retro_tilemap_t *tilemap)
{
    int cycle;
    dirty_clear();
    
    for (cycle = 0; cycle < 3; cycle++) {
        uint16_t start_addr;
        int frame;
        retro_tilemap_overlay_view_t view;
        
        retro_vga_wait_vsync();
        retro_tilemap_apply_scroll(tilemap);
        retro_tilemap_begin_overlay(tilemap, &view);
        start_addr = view.start_addr;
        
        /* Step 1: scribble directly in VRAM */
        scribble_block(start_addr, RESTORE_TEST_X, RESTORE_TEST_Y,
                       RESTORE_TEST_W, RESTORE_TEST_H);
        dirty_mark_screen(RESTORE_TEST_X, RESTORE_TEST_Y,
                          RESTORE_TEST_W, RESTORE_TEST_H);
        /* Hold the scribble on screen for ~0.5s */
        for (frame = 0; frame < 30; frame++) {
            retro_vga_wait_vsync();
        }
        
        /* Step 2: restore background using dirty system */
        dirty_redraw(tilemap);
        dirty_clear();
        
        /* Hold the restored image */
        for (frame = 0; frame < 30; frame++) {
            retro_vga_wait_vsync();
        }
    }
}

/* ============================================================================
 * MINIMAL WRITE MODE 3 TEST
 * ========================================================================= */

/* Test pattern position (screen coordinates - MUST be 8-pixel aligned for X) */
#define TEST_X   8
#define TEST_Y 136

/*
 * Test Write Mode 3 by drawing a simple pattern at a screen-relative position.
 * 
 * DEBUG: Draw raw VRAM addr as colored bar to visualize changes.
 */
static void test_wm3_pattern(const retro_tilemap_overlay_view_t *view)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    volatile uint8_t dummy;
    int row;
    uint16_t row_offset;
    uint16_t byte_offset;
    uint8_t bit_shift;
    uint16_t stride;
    
    /* Test pattern: a simple 8x8 "X" shape */
    static const uint8_t test_char[8] = {
        0x81,  /* X.....X */
        0x42,  /* .X...X. */
        0x24,  /* ..X.X.. */
        0x18,  /* ...X... */
        0x18,  /* ...X... */
        0x24,  /* ..X.X.. */
        0x42,  /* .X...X. */
        0x81   /* X.....X */
    };
    
    if (view == NULL) {
        return;
    }
    stride = view->stride;
    
    /* 
     * CORRECT FORMULA for fixed screen position:
     * 
     * VGA with pel_pan shifts display: screen pixel X is read from
     * bit (X + pel_pan) % 8 of byte start_addr + Y*stride + (X + pel_pan)/8
     * 
     * To write at fixed SCREEN position, we must write where VGA will READ.
     */
    {
        uint16_t adjusted_x = (uint16_t)TEST_X + view->pel_pan;
        row_offset = (uint16_t)(view->start_addr + (uint16_t)TEST_Y * stride);
        byte_offset = adjusted_x >> 3;
        bit_shift = (uint8_t)(adjusted_x & 0x07);
    }
    
    /* Set up Write Mode 3 */
    outp(0x3CE, 0x00); outp(0x3CF, 15);      /* Set/Reset = white (color 15) */
    outp(0x3CE, 0x01); outp(0x3CF, 0x0F);    /* Enable S/R all planes */
    outp(0x3CE, 0x05); outp(0x3CF, 0x03);    /* Write Mode 3 */
    outp(0x3CE, 0x08); outp(0x3CF, 0xFF);    /* Bit Mask = all */
    
    /* Draw 8 rows with proper bit shifting for sub-byte alignment */
    for (row = 0; row < 8; row++) {
        uint16_t addr = (row_offset + byte_offset) & 0xFFFF;
        uint8_t pattern = test_char[row];
        
        /* Split pattern across bytes if not byte-aligned */
        uint8_t left_byte = (bit_shift == 0) ? pattern : (pattern >> bit_shift);
        uint8_t right_byte = (bit_shift == 0) ? 0 : (pattern << (8 - bit_shift));
        
        /* Write left part */
        dummy = vram[addr];
        vram[addr] = left_byte;
        
        /* Write right part if pattern spans two bytes */
        if (right_byte != 0) {
            uint16_t addr2 = (addr + 1) & 0xFFFF;
            dummy = vram[addr2];
            vram[addr2] = right_byte;
        }
        
        row_offset = (uint16_t)((row_offset + stride) & 0xFFFF);
    }
    
    /* Restore Write Mode 0 */
    outp(0x3CE, 0x05); outp(0x3CF, 0x00);
    outp(0x3CE, 0x01); outp(0x3CF, 0x00);
    outp(0x3CE, 0x08); outp(0x3CF, 0xFF);
}

/* ============================================================================
 * BIOS FONT SUPPORT (disabled for now - using test pattern instead)
 * ========================================================================= */

static const uint8_t __far *g_font_8x8 = NULL;

static void init_bios_font(void)
{
    /* Disabled - using test_wm3_pattern() instead */
    g_font_8x8 = NULL;
}

/* ============================================================================
 * WRITE MODE 3 TEXT RENDERING (disabled for now)
 * ========================================================================= */

/*
 * Draw a single character using Write Mode 3.
 * The font byte IS the mask - 1 bits get text color, 0 bits preserve background.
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
    
    /* Calculate VRAM offset from logical position */
    /* Stride 84, x in pixels, y in pixels */
    offset = start_addr + (uint16_t)y * 84 + (uint16_t)(x >> 3);
    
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
        offset += 84;                       /* Next row (stride 84) */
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
 * HUD RENDERING
 * ========================================================================= */

static void draw_hud(retro_tilemap_t *tilemap, uint16_t start_addr)
{
    char buf[64];
    int16_t scroll_x, scroll_y;
    
    retro_tilemap_get_scroll(tilemap, &scroll_x, &scroll_y);
    
    /* Top-left: scroll position */
    sprintf(buf, "X:%4d Y:%4d", scroll_x, scroll_y);
    draw_string_wm3(start_addr, 8, 8, buf, 15);  /* White */
    
    /* Bottom: instructions */
    draw_string_wm3(start_addr, 8, 184, "WASD:Move X:Stop ESC:Quit", 14); /* Yellow */
}

/* ============================================================================
 * TILE DATA (procedurally generated patterns)
 * ========================================================================= */

#define MAP_WIDTH   256
#define MAP_HEIGHT  44
#define NUM_TILES   6

/* Tile palette for different zones */
static const uint8_t zone_colors[8][2] = {
    { 2, 10},  /* Green grass */
    { 1,  9},  /* Blue water */
    { 6, 14},  /* Brown dirt */
    { 4, 12},  /* Red lava */
    { 5, 13},  /* Purple magic */
    { 3, 11},  /* Cyan ice */
    { 7, 15},  /* Gray stone */
    { 8,  7}   /* Dark cave */
};

/*
 * Get tile for world position (procedural generation).
 * Creates zones and patterns based on position.
 */
static uint8_t get_tile_for_pos(int16_t col, int16_t row)
{
    /* Zone based on horizontal position (8 zones across map) */
    uint8_t zone = (uint8_t)((col / 32) % 8);
    
    /* Base tile (0-5) based on row and noise */
    uint8_t base = (uint8_t)(((row + col) ^ (row * 3)) % NUM_TILES);
    
    /* Combine zone with base for variety */
    return (uint8_t)((zone + base) % NUM_TILES);
}

/* ============================================================================
 * TILE GRAPHICS GENERATION
 * ========================================================================= */

static uint8_t g_tile_data[NUM_TILES][128];

/*
 * Generate tile graphics (planar format) using tilemap API conversion.
 * Creates simple patterns using zone colors.
 */
static void generate_tile_graphics(void)
{
    int tile, row, col;
    uint8_t pattern[16][16];
    
    for (tile = 0; tile < NUM_TILES; tile++) {
        uint8_t color1 = zone_colors[tile][0];
        uint8_t color2 = zone_colors[tile][1];
        
        /* Generate pattern */
        for (row = 0; row < 16; row++) {
            for (col = 0; col < 16; col++) {
                /* Simple checker/gradient pattern */
                if (((row + col) & 3) == 0) {
                    pattern[row][col] = color2;
                } else {
                    pattern[row][col] = color1;
                }
            }
        }
        
        /* Convert to planar format using tilemap API */
        retro_tilemap_convert_tile(pattern, g_tile_data[tile]);
    }
}

/*
 * Generate map data (tile indices).
 */
static uint8_t g_map_data[MAP_HEIGHT * MAP_WIDTH];

static void generate_map_data(void)
{
    int row, col;
    
    for (row = 0; row < MAP_HEIGHT; row++) {
        for (col = 0; col < MAP_WIDTH; col++) {
            g_map_data[row * MAP_WIDTH + col] = get_tile_for_pos((int16_t)col, (int16_t)row);
        }
    }
}

/* ============================================================================
 * MAIN
 * ========================================================================= */

int main(void)
{
    retro_tilemap_t *tilemap = NULL;
    retro_tilemap_config_t config;
    retro_tilemap_error_t err;
    int16_t scroll_x = 0, scroll_y = 0;       /* Next scroll target */
    int16_t dx = 0, dy = 0;
    int key;
    
    /* Initialize BIOS font BEFORE setting graphics mode */
    init_bios_font();
    
    /* Generate tile and map data */
    generate_tile_graphics();
    generate_map_data();
    
    /* Configure tilemap */
    config.map_width = MAP_WIDTH;
    config.map_height = MAP_HEIGHT;
    config.tile_size = 16;
    config.tile_cache_size = NUM_TILES;
    config.tile_data = &g_tile_data[0][0];
    config.map_data = g_map_data;
    
    /* Set VGA mode and create tilemap */
    retro_vga_set_mode(VGA_MODE_0DH);
    
    err = retro_tilemap_create(&config, &tilemap);
    if (err != RETRO_TILEMAP_OK) {
        retro_vga_set_mode(VGA_MODE_TEXT);
        printf("Failed to create tilemap: %d\n", err);
        return 1;
    }
    
    /* Initial draw */
    retro_tilemap_draw_full(tilemap);
    
    /* Initialize dirty tile system */
    dirty_clear();
    
    /* Main loop */
    {
        /* DEBUG: Print state at key transitions */
        retro_tilemap_overlay_view_t test_view;
        int i;
        int test_scrolls[6];
        
        test_scrolls[0] = 0;
        test_scrolls[1] = 2;
        test_scrolls[2] = 7;
        test_scrolls[3] = 8;
        test_scrolls[4] = 9;
        test_scrolls[5] = 16;
        
        retro_vga_set_mode(VGA_MODE_TEXT);
        
        /* Test scroll positions 0, 2, 7, 8, 9, 16 to see the 7->8 transition */
        for (i = 0; i < 6; i++) {
            retro_tilemap_set_scroll(tilemap, test_scrolls[i], 0);
            retro_tilemap_update(tilemap);
            retro_tilemap_begin_overlay(tilemap, &test_view);
            
            printf("scroll_x=%2d: start=0x%04X pel=%u fine_x=%2u | X=8: adj=%2u byte=%u bit=%u\n",
                   test_scrolls[i],
                   test_view.start_addr,
                   test_view.pel_pan,
                   test_view.fine_x,
                   8 + test_view.pel_pan,
                   (8 + test_view.pel_pan) >> 3,
                   (8 + test_view.pel_pan) & 7);
        }
        
        /* Reset */
        retro_tilemap_set_scroll(tilemap, 0, 0);
        retro_tilemap_update(tilemap);
        scroll_x = 0;
        scroll_y = 0;
        
        printf("\nPress any key to start...\n");
        getch();
        retro_vga_set_mode(VGA_MODE_0DH);
        retro_tilemap_draw_full(tilemap);
    }
    
    while (1) {
        retro_tilemap_overlay_view_t overlay;
        
        /* 
         * FRAME SEQUENCE - Critical insight:
         * 
         * dirty_mark() and dirty_redraw() MUST use the SAME scroll state!
         * Otherwise the screen-to-buffer tile mapping changes between them.
         * 
         * Solution: Do scroll update FIRST (during non-visible time), then
         * do all overlay work (restore/draw/mark) at the NEW scroll state.
         * This way, next frame's redraw uses the same state as this frame's mark.
         */
        
        /* 1. Update scroll position (no visual effect yet - just buffer updates) */
        scroll_x += dx;
        scroll_y += dy;
        retro_tilemap_set_scroll(tilemap, scroll_x, scroll_y);
        retro_tilemap_update(tilemap);
        
        /* 2. Wait for VBLANK and apply scroll to hardware */
        retro_vga_wait_vsync();
        retro_tilemap_apply_scroll(tilemap);
        
        /* 3. Get overlay view for CURRENT (just-applied) scroll state */
        retro_tilemap_begin_overlay(tilemap, &overlay);
        
        /* 4. Restore background under previous frame's overlay */
        dirty_redraw(tilemap);
        dirty_clear();
        
        /* 5. Draw HUD overlay */
        test_wm3_pattern(&overlay);
        
        /* 6. Mark dirty tiles for next frame */
        dirty_mark_screen(TEST_X, TEST_Y, 8, 8);
        
        /* Handle input (affects NEXT iteration's scroll) */
        if (kbhit()) {
            key = getch();
            if (key == 27) break;  /* ESC */
            
            if (key == 'w' || key == 'W') { dy = -2; dx = 0; }
            if (key == 's' || key == 'S') { dy = 2; dx = 0; }
            if (key == 'a' || key == 'A') { dx = -2; dy = 0; }
            if (key == 'd' || key == 'D') { dx = 2; dy = 0; }
            if (key == 'x' || key == 'X') { dx = 0; dy = 0; }  /* Stop */
            
            /* Diagonal movement */
            if (key == 'q' || key == 'Q') { dx = -2; dy = -2; }
            if (key == 'e' || key == 'E') { dx = 2; dy = -2; }
            if (key == 'z' || key == 'Z') { dx = -2; dy = 2; }
            if (key == 'c' || key == 'C') { dx = 2; dy = 2; }
            
            /* Speed control */
            if (key == '+' || key == '=') {
                if (dx > 0) dx++; else if (dx < 0) dx--;
                if (dy > 0) dy++; else if (dy < 0) dy--;
            }
            if (key == '-') {
                if (dx > 1) dx--; else if (dx < -1) dx++;
                if (dy > 1) dy--; else if (dy < -1) dy++;
            }
            
            /* Dirty restoration test (T) pauses scrolling and runs cycles */
            if (key == 't' || key == 'T') {
                dx = 0;
                dy = 0;
                run_dirty_restore_test(tilemap);
                continue;
            }
        }
        
        /* dx/dy will be used at START of next iteration */
    }
    
    /* Cleanup */
    retro_tilemap_destroy(tilemap);
    retro_vga_set_mode(VGA_MODE_TEXT);
    
    return 0;
}
