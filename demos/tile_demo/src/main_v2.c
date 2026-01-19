/*
 * Infinite Tile Scrolling Demo v2
 * 
 * Uses VGA hardware scrolling with proper handling of Mode 0Dh constraints.
 * 
 * CONSTRAINT: In Mode 0Dh planar, the VGA reads linearly from VRAM and cannot
 * wrap horizontally within a row. With LOGICAL_STRIDE=44 and visible=40 bytes,
 * we only have 4 bytes (32 pixels) of horizontal slack.
 * 
 * SOLUTION: 
 * - Horizontal: Only use sub-tile scrolling (0-15 pixels). Stream complete
 *   columns at tile boundaries. Buffer columns wrap circularly.
 * - Vertical: Full pixel scrolling with circular row wrapping.
 * 
 * The VGA Start Address encodes BOTH scroll offsets. When the buffer wraps
 * vertically, we rely on the VGA's linear read wrapping at 64K boundary.
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>

#include "retro/vga.h"
#include "retro/sprite_blitter.h"

/* 
 * Buffer: 21 tiles × 29 tiles = 336×464 pixels = 42×464 = 19488 bytes
 * We use 21 tiles wide so visible (20 tiles) + 1 slack tile = 21
 * This way we always have one tile of slack for streaming.
 * 
 * STRIDE=42 means 42 bytes per row (336 pixels)
 * Visible=40 bytes (320 pixels), slack=2 bytes (16 pixels = 1 tile)
 */
#define LOGICAL_STRIDE   42     /* 21 tiles × 2 bytes = 42 bytes per row */
#define TILES_WIDE       21     /* tiles per row */
#define TILES_TALL       29     /* tile rows in buffer */
#define VISIBLE_TILES_X  20     /* visible tiles horizontally */
#define VISIBLE_TILES_Y  13     /* visible tiles vertically (200/16 ≈ 12.5) */

#define TILE_SIZE        16

/* Map dimensions (world is larger than buffer) */
#define MAP_WIDTH        256
#define MAP_HEIGHT       64

/* Tile cache */
#define TILE_DATA_SIZE   32
#define TILE_CACHE_BASE  0x5000
#define NUM_TILES        6

static uint16_t g_tile_offsets[NUM_TILES];
static uint8_t g_tile_planes[NUM_TILES][4][32];

/* Scroll state (world pixels) */
static int16_t g_world_x = 0;
static int16_t g_world_y = 0;
static int16_t g_dx = 1;
static int16_t g_dy = 1;

/* Buffer tracking: which world tile is at buffer position (0,0) */
static int16_t g_buf_tile_x = 0;
static int16_t g_buf_tile_y = 0;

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

/* Get tile index from world position */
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

/* Draw tile to buffer at a specific buffer position */
static void draw_tile_buf(uint8_t buf_col, uint8_t buf_row, uint8_t tile_idx)
{
    uint16_t dest = (uint16_t)buf_row * TILE_SIZE * LOGICAL_STRIDE + (uint16_t)buf_col * 2;
    retro_vram_tile_copy_16x16(dest, g_tile_offsets[tile_idx], 2, LOGICAL_STRIDE);
}

/* Draw a world tile, placing it at the correct buffer position (circular wrap) */
static void draw_world_tile(int16_t world_col, int16_t world_row)
{
    /* Buffer position wraps for infinite scrolling */
    uint8_t buf_col = (uint8_t)(((world_col % TILES_WIDE) + TILES_WIDE) % TILES_WIDE);
    uint8_t buf_row = (uint8_t)(((world_row % TILES_TALL) + TILES_TALL) % TILES_TALL);
    uint8_t tile_idx = get_map_tile(world_col, world_row);
    draw_tile_buf(buf_col, buf_row, tile_idx);
}

/* Fill entire buffer starting from a world position */
static void fill_buffer(int16_t start_col, int16_t start_row)
{
    int16_t c, r;
    for (r = 0; r < TILES_TALL; r++) {
        for (c = 0; c < TILES_WIDE; c++) {
            draw_world_tile(start_col + c, start_row + r);
        }
    }
    g_buf_tile_x = start_col;
    g_buf_tile_y = start_row;
}

/* ===== VGA SETUP ===== */

static void setup_vga(void)
{
    /* Set CRTC Offset register for 44-byte logical width */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, LOGICAL_STRIDE / 2);  /* 22 words */
}

/* ===== SCROLLING ===== */

static void apply_scroll(void)
{
    /* 
     * HORIZONTAL SCROLLING:
     * Buffer has 21 tiles (42 bytes), visible is 20 tiles (40 bytes).
     * That's only 1 tile (2 bytes = 16 pixels) of slack.
     * 
     * The scroll within a tile uses:
     * - byte_x = 0 or 1 (16 pixels / 8 = 2 bytes per tile)
     * - pel_pan = 0-7 (fine pixel scroll)
     * 
     * We keep byte_x at 0-1 by streaming tiles at 16-pixel boundaries.
     * 
     * VERTICAL SCROLLING:
     * Buffer has 29 tile rows (464 pixel rows).
     * We scroll by changing the row offset in start_address.
     * When the VGA reads past the buffer (at 464*42 = 19488 bytes), 
     * it wraps around in VRAM (since we're well under 64K).
     */
    
    /* Pixel offset within the current tile (0-15 for both X and Y) */
    int16_t fine_x = g_world_x & 15;  /* 0-15 pixels within tile */
    int16_t fine_y = g_world_y & 15;  /* 0-15 pixels within tile */
    
    /* Calculate which row in the buffer corresponds to our view */
    /* buf_tile_y is the world tile at buffer row 0 */
    /* g_world_y / 16 is the world tile we're viewing */
    int16_t view_tile_y = g_world_y / 16;
    int16_t rows_from_origin = view_tile_y - g_buf_tile_y;
    
    /* Wrap rows_from_origin to buffer height (29 tiles = 464 rows) */
    int16_t buf_h_tiles = TILES_TALL;
    rows_from_origin = ((rows_from_origin % buf_h_tiles) + buf_h_tiles) % buf_h_tiles;
    
    /* Pixel row in buffer */
    uint16_t buf_pixel_row = (uint16_t)(rows_from_origin * 16 + fine_y);
    
    /* Horizontal: just use fine_x (0-15 pixels within tile) */
    /* byte_x = fine_x / 8 = 0 or 1, pel_pan = fine_x % 8 */
    uint16_t byte_x = (uint16_t)(fine_x >> 3);  /* 0 or 1 */
    uint8_t pel_pan = (uint8_t)(fine_x & 7);    /* 0-7 */
    
    /* Calculate start address */
    uint16_t start_addr = buf_pixel_row * LOGICAL_STRIDE + byte_x;
    
    retro_vga_set_display_start(start_addr);
    retro_vga_set_pixel_pan(pel_pan);
}

static void update_scroll(void)
{
    int16_t old_tile_x = g_world_x / 16;
    int16_t old_tile_y = g_world_y / 16;
    int16_t new_tile_x, new_tile_y;
    int16_t r, c;
    
    /* Update position */
    g_world_x += g_dx;
    g_world_y += g_dy;
    
    /* World bounds */
    if (g_world_x < 0) { g_world_x = 0; g_dx = -g_dx; }
    if (g_world_y < 0) { g_world_y = 0; g_dy = -g_dy; }
    if (g_world_x > (MAP_WIDTH - 21) * 16) { 
        g_world_x = (MAP_WIDTH - 21) * 16; 
        g_dx = -g_dx; 
    }
    if (g_world_y > (MAP_HEIGHT - 14) * 16) { 
        g_world_y = (MAP_HEIGHT - 14) * 16; 
        g_dy = -g_dy; 
    }
    
    new_tile_x = g_world_x / 16;
    new_tile_y = g_world_y / 16;
    
    /* Stream columns when crossing tile boundary */
    while (new_tile_x > old_tile_x) {
        /* Scrolling right - stream rightmost visible column + 1 */
        int16_t stream_col = old_tile_x + TILES_WIDE;
        for (r = g_buf_tile_y; r < g_buf_tile_y + TILES_TALL; r++) {
            draw_world_tile(stream_col, r);
        }
        old_tile_x++;
        g_buf_tile_x++;
    }
    
    while (new_tile_x < old_tile_x) {
        /* Scrolling left - stream leftmost needed column */
        old_tile_x--;
        g_buf_tile_x--;
        for (r = g_buf_tile_y; r < g_buf_tile_y + TILES_TALL; r++) {
            draw_world_tile(old_tile_x, r);
        }
    }
    
    /* Stream rows when crossing tile boundary */
    while (new_tile_y > old_tile_y) {
        /* Scrolling down */
        int16_t stream_row = old_tile_y + TILES_TALL;
        for (c = g_buf_tile_x; c < g_buf_tile_x + TILES_WIDE; c++) {
            draw_world_tile(c, stream_row);
        }
        old_tile_y++;
        g_buf_tile_y++;
    }
    
    while (new_tile_y < old_tile_y) {
        /* Scrolling up */
        old_tile_y--;
        g_buf_tile_y--;
        for (c = g_buf_tile_x; c < g_buf_tile_x + TILES_WIDE; c++) {
            draw_world_tile(c, old_tile_y);
        }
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
