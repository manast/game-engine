/*
 * Infinite Tile Scrolling Demo v3
 * 
 * TRUTH: VGA Mode 0Dh cannot do infinite horizontal scrolling without 
 * some form of redraw or page flip. The VGA reads linearly and doesn't
 * wrap within a row.
 * 
 * SOLUTION: Use 336-pixel wide buffer (21 tiles), giving 16 pixels of
 * horizontal slack. Accept that we need to redraw the left column when
 * horizontal scroll crosses 16-pixel boundary.
 * 
 * For VERTICAL, we use full circular buffering since VGA wraps at 64K.
 * 
 * This version:
 * - Horizontal: 21 tiles (336 px), visible 20 (320 px), 16px slack
 * - Vertical: 29 tiles (464 px), full circular wrap
 * - When crossing horizontal 16px boundary: shift buffer left and stream
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>

#include "retro/vga.h"
#include "retro/sprite_blitter.h"

/* Buffer: 21 tiles wide × 29 tiles tall = 42×464 bytes per row group */
#define LOGICAL_STRIDE   42     /* 21 tiles × 2 bytes */
#define TILES_X          21     /* +1 for slack */
#define TILES_Y          29     /* plenty of vertical buffer */
#define VISIBLE_TILES_X  20
#define VISIBLE_TILES_Y  13     /* 200/16 ≈ 12.5, round up */
#define TILE_SIZE        16

/* Map */
#define MAP_WIDTH        256
#define MAP_HEIGHT       64

/* Tile cache above display buffer */
#define TILE_DATA_SIZE   32
#define TILE_CACHE_BASE  0x5000
#define NUM_TILES        6

static uint16_t g_tile_offsets[NUM_TILES];
static uint8_t g_tile_planes[NUM_TILES][4][32];

/* World scroll position */
static int16_t g_world_x = 0;
static int16_t g_world_y = 0;
static int16_t g_dx = 1;
static int16_t g_dy = 1;

/* Buffer origin: which world tile is at buffer position (0,0) */
static int16_t g_buf_origin_y = 0;  /* world tile row at buf row 0 */

/* Horizontal tracking: world tile at VIEW left edge, and buffer column offset */
static int16_t g_view_tile_x = 0;   /* world tile col at left edge of view */
static uint8_t g_buf_col_0 = 0;     /* which buffer column holds g_view_tile_x */

/* ===== TILE DATA ===== */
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

static const uint8_t (*g_tile_data[NUM_TILES])[16] = {
    tile_grass, tile_brick, tile_water, tile_crate, tile_metal, tile_lava
};

/* ===== TILE HELPERS ===== */

static void convert_tile_to_planar(const uint8_t tile[16][16], uint8_t planes[4][32])
{
    uint8_t row, col, plane, byte_idx, bit_idx;
    for (plane = 0; plane < 4; plane++) {
        for (byte_idx = 0; byte_idx < 32; byte_idx++) {
            planes[plane][byte_idx] = 0;
        }
    }
    for (row = 0; row < 16; row++) {
        for (col = 0; col < 16; col++) {
            uint8_t color = tile[row][col];
            byte_idx = row * 2 + (col / 8);
            bit_idx = 7 - (col % 8);
            for (plane = 0; plane < 4; plane++) {
                if (color & (1 << plane)) {
                    planes[plane][byte_idx] |= (1 << bit_idx);
                }
            }
        }
    }
}

static void upload_tile_to_cache(uint16_t offset, uint8_t planes[4][32])
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint8_t plane;
    uint16_t i;
    for (plane = 0; plane < 4; plane++) {
        outp(0x3C4, 0x02);
        outp(0x3C5, 1 << plane);
        for (i = 0; i < TILE_DATA_SIZE; i++) {
            vram[offset + i] = planes[plane][i];
        }
    }
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);
}

static void init_tile_cache(void)
{
    uint8_t i;
    uint16_t offset = TILE_CACHE_BASE;
    for (i = 0; i < NUM_TILES; i++) {
        convert_tile_to_planar(g_tile_data[i], g_tile_planes[i]);
        g_tile_offsets[i] = offset;
        upload_tile_to_cache(offset, g_tile_planes[i]);
        offset += TILE_DATA_SIZE;
    }
}

static uint8_t get_map_tile(int16_t col, int16_t row)
{
    col = ((col % MAP_WIDTH) + MAP_WIDTH) % MAP_WIDTH;
    row = ((row % MAP_HEIGHT) + MAP_HEIGHT) % MAP_HEIGHT;
    if (row < 3) return 2;
    if (row == 3) return 0;
    if (row < 7) return ((col + row) & 1) ? 0 : 1;
    if (row < 10) return 1;
    if (row == 10 && (col % 7 == 3)) return 3;
    if (row >= 12) return 5;
    if (col % 5 == 0) return 4;
    return 1;
}

/* Draw tile at buffer position (no wrapping - direct position) */
static void draw_tile_direct(uint8_t buf_col, uint8_t buf_row, uint8_t tile_idx)
{
    uint16_t dest = (uint16_t)buf_row * TILE_SIZE * LOGICAL_STRIDE + (uint16_t)buf_col * 2;
    retro_vram_tile_copy_16x16(dest, g_tile_offsets[tile_idx], 2, LOGICAL_STRIDE);
}

/* Draw a column of tiles from world coordinates */
static void draw_column(int16_t world_col, uint8_t buf_col)
{
    int16_t r;
    for (r = 0; r < TILES_Y; r++) {
        int16_t world_row = g_buf_origin_y + r;
        uint8_t buf_row = (uint8_t)(((world_row % TILES_Y) + TILES_Y) % TILES_Y);
        uint8_t tile_idx = get_map_tile(world_col, world_row);
        draw_tile_direct(buf_col, buf_row, tile_idx);
    }
}

/* Draw a row of tiles from world coordinates */
static void draw_row(int16_t world_row, uint8_t buf_row)
{
    int16_t c;
    for (c = 0; c < TILES_X; c++) {
        /* Map world column to buffer column considering circular wrap */
        int16_t world_col = g_view_tile_x + c;
        uint8_t buf_col = (uint8_t)((g_buf_col_0 + c) % TILES_X);
        uint8_t tile_idx = get_map_tile(world_col, world_row);
        draw_tile_direct(buf_col, buf_row, tile_idx);
    }
}

/* Fill entire buffer */
static void fill_buffer(int16_t start_col, int16_t start_row)
{
    int16_t c, r;
    for (r = 0; r < TILES_Y; r++) {
        for (c = 0; c < TILES_X; c++) {
            uint8_t tile_idx = get_map_tile(start_col + c, start_row + r);
            draw_tile_direct((uint8_t)c, (uint8_t)r, tile_idx);
        }
    }
    g_view_tile_x = start_col;
    g_buf_col_0 = 0;
    g_buf_origin_y = start_row;
}

/* ===== VGA SETUP ===== */

static void setup_vga(void)
{
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, LOGICAL_STRIDE / 2);  /* 21 words */
}

/* ===== SCROLLING ===== */

static void apply_scroll(void)
{
    /*
     * HORIZONTAL:
     * g_view_tile_x = world tile at left edge of visible area
     * g_buf_col_0 = buffer column that holds g_view_tile_x
     * fine_x = g_world_x - g_view_tile_x * 16 = sub-tile pixel offset (0-15)
     * 
     * The VGA must start reading from buffer column g_buf_col_0.
     * byte_x = g_buf_col_0 * 2 + (fine_x / 8)
     * pel_pan = fine_x & 7
     *
     * VERTICAL:
     * Similar logic with wrap at TILES_Y.
     */
    
    int16_t fine_x = g_world_x - g_view_tile_x * 16;  /* Should be 0-15 */
    
    /* Vertical */
    int16_t view_tile_y = g_world_y / 16;
    int16_t fine_y = g_world_y & 15;
    int16_t tile_rows_from_origin = view_tile_y - g_buf_origin_y;
    tile_rows_from_origin = ((tile_rows_from_origin % TILES_Y) + TILES_Y) % TILES_Y;
    uint16_t buf_pixel_row = (uint16_t)(tile_rows_from_origin * 16 + fine_y);
    
    /* Calculate start address */
    /* Horizontal byte = buffer column * 2 + fine_x/8 */
    uint16_t byte_x = (uint16_t)g_buf_col_0 * 2 + (uint16_t)(fine_x >> 3);
    uint8_t pel_pan = (uint8_t)(fine_x & 7);
    
    uint16_t start_addr = buf_pixel_row * LOGICAL_STRIDE + byte_x;
    
    retro_vga_set_display_start(start_addr);
    retro_vga_set_pixel_pan(pel_pan);
}

static void update_scroll(void)
{
    int16_t old_tile_x = g_world_x / 16;
    int16_t old_tile_y = g_world_y / 16;
    int16_t new_tile_x, new_tile_y;
    
    g_world_x += g_dx;
    g_world_y += g_dy;
    
    /* Bounds */
    if (g_world_x < 0) { g_world_x = 0; g_dx = -g_dx; }
    if (g_world_y < 0) { g_world_y = 0; g_dy = -g_dy; }
    if (g_world_x > (MAP_WIDTH - VISIBLE_TILES_X) * 16) { 
        g_world_x = (MAP_WIDTH - VISIBLE_TILES_X) * 16; 
        g_dx = -g_dx; 
    }
    if (g_world_y > (MAP_HEIGHT - VISIBLE_TILES_Y) * 16) { 
        g_world_y = (MAP_HEIGHT - VISIBLE_TILES_Y) * 16; 
        g_dy = -g_dy; 
    }
    
    new_tile_x = g_world_x / 16;
    new_tile_y = g_world_y / 16;
    
    /*
     * HORIZONTAL STREAMING:
     * When view tile changes, we need to stream new columns.
     * The buffer is circular horizontally via g_buf_col_0 tracking.
     * 
     * When scrolling right (new_tile_x > old_tile_x):
     * - The leftmost visible tile (g_view_tile_x) increases
     * - The old leftmost tile (at g_buf_col_0) scrolls off screen
     * - We overwrite that buffer column with the new rightmost tile
     * - g_buf_col_0 advances (circular) 
     */
    while (new_tile_x > old_tile_x) {
        /* Scrolling right */
        int16_t new_world_col = g_view_tile_x + TILES_X;  /* New rightmost column */
        /* Overwrite the column that just scrolled off (at g_buf_col_0) */
        draw_column(new_world_col, g_buf_col_0);
        
        g_view_tile_x++;
        g_buf_col_0 = (uint8_t)((g_buf_col_0 + 1) % TILES_X);
        old_tile_x++;
    }
    
    while (new_tile_x < old_tile_x) {
        /* Scrolling left - stream new leftmost column */
        g_view_tile_x--;
        g_buf_col_0 = (uint8_t)((g_buf_col_0 - 1 + TILES_X) % TILES_X);
        draw_column(g_view_tile_x, g_buf_col_0);
        old_tile_x--;
    }
    
    /* VERTICAL STREAMING */
    while (new_tile_y > old_tile_y) {
        int16_t new_world_row = g_buf_origin_y + TILES_Y;
        uint8_t buf_row = (uint8_t)(new_world_row % TILES_Y);
        draw_row(new_world_row, buf_row);
        g_buf_origin_y++;
        old_tile_y++;
    }
    
    while (new_tile_y < old_tile_y) {
        g_buf_origin_y--;
        uint8_t buf_row = (uint8_t)(((g_buf_origin_y % TILES_Y) + TILES_Y) % TILES_Y);
        draw_row(g_buf_origin_y, buf_row);
        old_tile_y--;
    }
}

/* ===== MAIN ===== */

int main(void)
{
    int key;
    
    retro_vga_set_mode(VGA_MODE_0DH);
    setup_vga();
    init_tile_cache();
    fill_buffer(0, 0);
    
    while (1) {
        if (kbhit()) {
            key = getch();
            if (key == 27) break;
            if (key == 'w' || key == 'W') { g_dy = -2; g_dx = 0; }
            if (key == 's' || key == 'S') { g_dy = 2; g_dx = 0; }
            if (key == 'a' || key == 'A') { g_dx = -2; g_dy = 0; }
            if (key == 'd' || key == 'D') { g_dx = 2; g_dy = 0; }
            if (key == 'q' || key == 'Q') { g_dx = -2; g_dy = -2; }
            if (key == 'e' || key == 'E') { g_dx = 2; g_dy = -2; }
            if (key == 'z' || key == 'Z') { g_dx = -2; g_dy = 2; }
            if (key == 'c' || key == 'C') { g_dx = 2; g_dy = 2; }
            if (key == 'x' || key == 'X') { g_dx = 0; g_dy = 0; }
            if (key == '+' || key == '=') { 
                if (g_dx > 0) g_dx++; else if (g_dx < 0) g_dx--;
                if (g_dy > 0) g_dy++; else if (g_dy < 0) g_dy--;
            }
            if (key == '-') {
                if (g_dx > 1) g_dx--; else if (g_dx < -1) g_dx++;
                if (g_dy > 1) g_dy--; else if (g_dy < -1) g_dy++;
            }
        }
        
        retro_vga_wait_vsync();
        update_scroll();
        apply_scroll();
    }
    
    retro_vga_set_mode(VGA_MODE_TEXT);
    return 0;
}
