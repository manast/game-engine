/*
 * Font Demo - Overlay System Test
 * 
 * Demonstrates:
 * - Using the new overlay API for fixed-position HUD elements
 * - Proper screen-to-VRAM coordinate conversion with hardware scroll
 * - Write Mode 3 transparent text rendering
 * - Direct VRAM save/restore for background (sprite-style, no tile redraw)
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>
#include <stdio.h>

#include "retro/vga.h"
#include "retro/tilemap.h"
#include "retro/overlay.h"

/* ============================================================================
 * DIRECT VRAM SAVE/RESTORE FOR OVERLAY BACKGROUNDS
 * 
 * Instead of redrawing tiles, we save the actual VRAM bytes under the overlay
 * and restore them directly. This is much faster because:
 * - Write Mode 1 copies all 4 planes at once
 * - No tile lookup needed
 * - Just VRAM-to-VRAM copy
 * 
 * For an 8x8 character with sub-byte alignment, we need to save:
 * - 2 bytes wide (to handle pel_pan spillover)
 * - 8 rows tall
 * - = 16 bytes per character (all planes saved by Write Mode 1)
 * ========================================================================= */

#define OVERLAY_SAVE_STRIDE  84   /* Match tilemap stride */
#define OVERLAY_CHAR_SAVE_SIZE (2 * 8)  /* 2 bytes × 8 rows */

/* 
 * Background save buffer - stored in VRAM scratch area
 * We'll use a fixed offset in VRAM for this (after tile cache)
 */
#define BG_SAVE_VRAM_OFFSET  0xF000  /* In VRAM scratch area */

/*
 * Save background bytes under overlay position using Write Mode 1.
 */
static void overlay_save_background(uint16_t vram_offset, uint16_t save_offset,
                                     uint8_t width_bytes, uint8_t height,
                                     uint16_t stride)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    volatile uint8_t dummy;
    uint8_t row, col;
    uint16_t src, dst;
    
    /* Set Write Mode 1 */
    outp(0x3CE, 0x05);
    outp(0x3CF, 0x01);
    
    /* Enable all planes */
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);
    
    src = vram_offset;
    dst = save_offset;
    
    for (row = 0; row < height; row++) {
        for (col = 0; col < width_bytes; col++) {
            dummy = vram[src + col];  /* Read latches background */
            vram[dst + col] = dummy;  /* Write copies to save area */
        }
        src += stride;
        dst += width_bytes;  /* Packed in save area */
    }
    
    /* Restore Write Mode 0 */
    outp(0x3CE, 0x05);
    outp(0x3CF, 0x00);
}

/*
 * Restore background bytes from save area using Write Mode 1.
 */
static void overlay_restore_background(uint16_t save_offset, uint16_t vram_offset,
                                        uint8_t width_bytes, uint8_t height,
                                        uint16_t stride)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    volatile uint8_t dummy;
    uint8_t row, col;
    uint16_t src, dst;
    
    /* Set Write Mode 1 */
    outp(0x3CE, 0x05);
    outp(0x3CF, 0x01);
    
    /* Enable all planes */
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);
    
    src = save_offset;
    dst = vram_offset;
    
    for (row = 0; row < height; row++) {
        for (col = 0; col < width_bytes; col++) {
            dummy = vram[src + col];  /* Read from save area */
            vram[dst + col] = dummy;  /* Write to screen */
        }
        src += width_bytes;  /* Packed in save area */
        dst += stride;
    }
    
    /* Restore Write Mode 0 */
    outp(0x3CE, 0x05);
    outp(0x3CF, 0x00);
}
{
    uint8_t i;
    for (i = 0; i < g_dirty.count; i++) {
        if (g_dirty.screen_tx[i] == stx && g_dirty.screen_ty[i] == sty) {
            return 1;
        }
    }
    return 0;
}

/*
 * Mark screen tiles under a screen-relative rectangle as dirty.
 * 
 * For HUD at fixed screen positions:
 * 1. Calculate base screen tiles from pixel coords
 * 2. Add conservative margin to handle all pel_pan/fine_y cases
 * 
 * We use a simple +1 tile margin because:
 * - pel_pan (0-7) can shift content up to 7 pixels right
 * - fine_y (0-15) can shift content up to 15 pixels down
 * - This means content near a tile boundary can spill into the next tile
 * - A +1 margin in both directions handles all edge cases
 * 
 * @param screen_x  Screen X position (0-319)
 * @param screen_y  Screen Y position (0-223)
 * @param w         Width in pixels
 * @param h         Height in pixels
 */
static void dirty_mark_screen(int16_t screen_x, int16_t screen_y,
                              int16_t w, int16_t h)
{
    int16_t tx0, ty0, tx1, ty1;
    int16_t stx, sty;
    
    /* Clamp to screen bounds */
    if (screen_x < 0) { w += screen_x; screen_x = 0; }
    if (screen_y < 0) { h += screen_y; screen_y = 0; }
    if (screen_x + w > 320) w = 320 - screen_x;
    if (screen_y + h > 224) h = 224 - screen_y;
    if (w <= 0 || h <= 0) return;
    
    /* Calculate base screen tiles */
    tx0 = screen_x / 16;
    ty0 = screen_y / 16;
    tx1 = (screen_x + w - 1) / 16;
    ty1 = (screen_y + h - 1) / 16;
    
    /* 
     * Add +1 tile margin in ALL directions to handle sub-tile scroll spillover.
     * pel_pan and fine_y can shift content in either direction relative to
     * tile boundaries, so we need margin on all sides.
     */
    if (tx0 > 0) tx0--;
    if (ty0 > 0) ty0--;
    if (tx1 < SCREEN_TILES_X - 1) tx1++;
    if (ty1 < SCREEN_TILES_Y - 1) ty1++;
    
    /* Clamp to screen tile bounds */
    if (tx0 < 0) tx0 = 0;
    if (ty0 < 0) ty0 = 0;
    if (tx1 >= SCREEN_TILES_X) tx1 = SCREEN_TILES_X - 1;
    if (ty1 >= SCREEN_TILES_Y) ty1 = SCREEN_TILES_Y - 1;
    
    /* Add each screen tile to dirty list (deduplicated) */
    for (sty = ty0; sty <= ty1; sty++) {
        for (stx = tx0; stx <= tx1; stx++) {
            if (!dirty_contains((uint8_t)stx, (uint8_t)sty) && 
                g_dirty.count < MAX_DIRTY_TILES) {
                g_dirty.screen_tx[g_dirty.count] = (uint8_t)stx;
                g_dirty.screen_ty[g_dirty.count] = (uint8_t)sty;
                g_dirty.count++;
            }
        }
    }
}

/*
 * Redraw all dirty tiles from the tilemap.
 * Uses screen tile coordinates directly - the tilemap handles the
 * buffer mapping internally.
 */
static void dirty_redraw(retro_tilemap_t *tilemap)
{
    uint8_t i;
    
    for (i = 0; i < g_dirty.count; i++) {
        retro_tilemap_redraw_tile(tilemap, 
                                   g_dirty.screen_tx[i], 
                                   g_dirty.screen_ty[i]);
    }
}

/* ============================================================================
 * HUD CONFIGURATION
 * ========================================================================= */

/* Fixed screen positions for HUD elements */
#define HUD_MARKER_X     0      /* Left edge - for testing alignment */
#define HUD_MARKER_Y   136

#define HUD_STATUS_X     8      /* Status text */
#define HUD_STATUS_Y     8

#define HUD_HELP_X       8      /* Help text at bottom */
#define HUD_HELP_Y     184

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

static uint8_t g_tile_data[NUM_TILES][128];
static uint8_t g_map_data[MAP_HEIGHT * MAP_WIDTH];

/*
 * Generate tile graphics (planar format).
 */
static void generate_tile_graphics(void)
{
    int tile, row, col;
    uint8_t pattern[16][16];
    
    for (tile = 0; tile < NUM_TILES; tile++) {
        uint8_t color1 = zone_colors[tile][0];
        uint8_t color2 = zone_colors[tile][1];
        
        for (row = 0; row < 16; row++) {
            for (col = 0; col < 16; col++) {
                if (((row + col) & 3) == 0) {
                    pattern[row][col] = color2;
                } else {
                    pattern[row][col] = color1;
                }
            }
        }
        
        retro_tilemap_convert_tile(pattern, g_tile_data[tile]);
    }
}

/*
 * Get tile for world position (procedural generation).
 */
static uint8_t get_tile_for_pos(int16_t col, int16_t row)
{
    uint8_t zone = (uint8_t)((col / 32) % 8);
    uint8_t base = (uint8_t)(((row + col) ^ (row * 3)) % NUM_TILES);
    return (uint8_t)((zone + base) % NUM_TILES);
}

/*
 * Generate map data.
 */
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
    int16_t scroll_x = 0, scroll_y = 0;
    int16_t prev_scroll_x = 0, prev_scroll_y = 0;
    int16_t dx = 0, dy = 0;
    int key;
    char status_buf[40];
    int scroll_changed;
    retro_overlay_view_t overlay;
    retro_overlay_view_t prev_overlay;
    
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
    dirty_clear();
    
    /* Get initial overlay state */
    retro_overlay_begin(tilemap, &prev_overlay);
    
    /* Draw initial overlay */
    sprintf(status_buf, "X:%4d Y:%4d", scroll_x, scroll_y);
    retro_overlay_draw_char(&prev_overlay, HUD_MARKER_X, HUD_MARKER_Y, 'X', 15);
    retro_overlay_draw_string(&prev_overlay, HUD_STATUS_X, HUD_STATUS_Y, status_buf, 15);
    retro_overlay_draw_string(&prev_overlay, HUD_HELP_X, HUD_HELP_Y, "WASD:Move X:Stop ESC:Quit", 14);
    
    /* Mark initial dirty tiles */
    dirty_mark_screen(HUD_MARKER_X, HUD_MARKER_Y, 8, 8);
    dirty_mark_screen(HUD_STATUS_X, HUD_STATUS_Y, 13 * 8, 8);
    dirty_mark_screen(HUD_HELP_X, HUD_HELP_Y, 25 * 8, 8);
    
    /* Main loop */
    while (1) {
        /* 
         * FRAME SEQUENCE:
         * 1. Check if scroll changed
         * 2. Update scroll (buffer drawing)
         * 3. Wait for VBLANK
         * 4. Apply scroll to hardware
         * 5. IF scroll changed: restore dirty tiles, redraw overlay, mark new dirty
         * 6. IF scroll NOT changed: only update dynamic text (status) in place
         */
        
        /* 1. Update scroll position */
        prev_scroll_x = scroll_x;
        prev_scroll_y = scroll_y;
        scroll_x += dx;
        scroll_y += dy;
        
        /* Clamp scroll to map bounds */
        /* Max scroll = (map_size - visible_size) * tile_size */
        /* Visible: 20x14 tiles (320x224 pixels) */
        if (scroll_x < 0) scroll_x = 0;
        if (scroll_y < 0) scroll_y = 0;
        if (scroll_x > (MAP_WIDTH - 20) * 16) scroll_x = (MAP_WIDTH - 20) * 16;
        if (scroll_y > (MAP_HEIGHT - 14) * 16) scroll_y = (MAP_HEIGHT - 14) * 16;
        
        /* Check if scroll actually changed */
        scroll_changed = (scroll_x != prev_scroll_x || scroll_y != prev_scroll_y);
        
        /* 2. Update tilemap buffer (draws new columns/rows if scrolled) */
        retro_tilemap_set_scroll(tilemap, scroll_x, scroll_y);
        retro_tilemap_update(tilemap);
        
        /* 3. Wait for VBLANK */
        retro_vga_wait_vsync();
        
        /* 4. Apply scroll to hardware */
        retro_tilemap_apply_scroll(tilemap);
        
        /* 5. Handle overlay - ALWAYS redraw to test */
        {
            /* Get current overlay view */
            retro_overlay_begin(tilemap, &overlay);
            
            /* Restore background at dirty positions */
            dirty_redraw(tilemap);
            dirty_clear();
            
            /* Draw overlay - MINIMAL: just X */
            retro_overlay_draw_char(&overlay, HUD_MARKER_X, HUD_MARKER_Y, 'X', 15);
            
            /* Mark dirty tiles for next frame - LARGE AREA to test */
            /* Mark same area as full HUD would cover */
            dirty_mark_screen(0, 0, 320, 16);     /* Top row (like status) */
            dirty_mark_screen(HUD_MARKER_X, HUD_MARKER_Y, 8, 8);  /* X marker */
            dirty_mark_screen(0, 176, 320, 48);   /* Bottom area (like help) */
            
            /* Save overlay state */
            prev_overlay = overlay;
        }
        
        /* Handle input */
        if (kbhit()) {
            key = getch();
            if (key == 27) break;  /* ESC */
            
            if (key == 'w' || key == 'W') { dy = -2; dx = 0; }
            if (key == 's' || key == 'S') { dy = 2; dx = 0; }
            if (key == 'a' || key == 'A') { dx = -2; dy = 0; }
            if (key == 'd' || key == 'D') { dx = 2; dy = 0; }
            if (key == 'x' || key == 'X') { dx = 0; dy = 0; }
            
            /* Diagonal movement */
            if (key == 'q' || key == 'Q') { dx = -2; dy = -2; }
            if (key == 'e' || key == 'E') { dx = 2; dy = -2; }
            if (key == 'z' || key == 'Z') { dx = -2; dy = 2; }
            if (key == 'c' || key == 'C') { dx = 2; dy = 2; }
        }
    }
    
    /* Cleanup */
    retro_tilemap_destroy(tilemap);
    retro_vga_set_mode(VGA_MODE_TEXT);
    
    return 0;
}
