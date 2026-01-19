/*
 * Simple Tile Scrolling Demo
 *
 * Based on Alec Thomas's scrolling technique:
 * - OFFSET register set to 22 (44 bytes = 352 pixels per logical row)
 * - This gives 32 pixels of horizontal slack per row
 * - Start Address scrolls within this slack
 * - Tiles streamed as they come into view
 *
 * Mode 0Dh: 320x200x16 planar, 40 bytes visible per row
 * Logical row: 44 bytes = 352 pixels
 * Slack: 4 bytes = 32 pixels + 7 pixel pan = 39 pixels fine scroll
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>

#include "retro/vga.h"
#include "retro/sprite_blitter.h"

/* Buffer dimensions */
#define LOGICAL_WIDTH    352     /* pixels */
#define LOGICAL_HEIGHT   400     /* pixels - use 2 pages worth */
#define LOGICAL_STRIDE   44      /* bytes per row (352/8) */

#define VISIBLE_WIDTH    320
#define VISIBLE_HEIGHT   200

/* Tiles */
#define TILE_SIZE_PX     16
#define TILES_X          22      /* 352/16 */
#define TILES_Y          25      /* 400/16 */

#define MAP_WIDTH        256
#define MAP_HEIGHT       64

#define TILE_DATA_SIZE   32      /* bytes per tile in cache */
#define TILE_CACHE_BASE  0x5000  /* After 44*400 = 17600 bytes of screen */

#define NUM_TILES        6

static uint16_t g_tile_offsets[NUM_TILES];
static uint8_t g_tile_planes[NUM_TILES][4][32];

/* Scroll position (pixels) */
static int16_t g_scroll_x = 0;
static int16_t g_scroll_y = 0;
static int16_t g_dx = 0;
static int16_t g_dy = 0;

/* Current buffer state */
static int16_t g_buf_origin_col = 0;  /* World tile col at buffer col 0 */
static int16_t g_buf_origin_row = 0;  /* World tile row at buffer row 0 */

/* ===== TILE DEFINITIONS ===== */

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

/* ===== TILE FUNCTIONS ===== */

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

/* Get tile index from world map */
static uint8_t get_map_tile(int16_t col, int16_t row)
{
    col = ((col % MAP_WIDTH) + MAP_WIDTH) % MAP_WIDTH;
    row = ((row % MAP_HEIGHT) + MAP_HEIGHT) % MAP_HEIGHT;
    
    if (row < 3) return 2;  /* water */
    if (row == 3) return 0; /* grass */
    if (row < 7) return ((col + row) & 1) ? 0 : 1;
    if (row < 10) return 1; /* brick */
    if (row == 10 && (col % 7 == 3)) return 3; /* crate */
    if (row >= 12) return 5; /* lava */
    if (col % 5 == 0) return 4; /* metal */
    return 1;
}

/* Draw tile at BUFFER position (not world position) */
static void draw_tile_at_buf(uint8_t buf_col, uint8_t buf_row, uint8_t tile_idx)
{
    uint16_t dest = (uint16_t)buf_row * 16 * LOGICAL_STRIDE + (uint16_t)buf_col * 2;
    retro_vram_tile_copy_16x16(dest, g_tile_offsets[tile_idx], 2, LOGICAL_STRIDE);
}

/* Draw tile from world coordinates */
static void draw_world_tile(int16_t world_col, int16_t world_row)
{
    uint8_t buf_col = (uint8_t)(((world_col % TILES_X) + TILES_X) % TILES_X);
    uint8_t buf_row = (uint8_t)(((world_row % TILES_Y) + TILES_Y) % TILES_Y);
    uint8_t tile_idx = get_map_tile(world_col, world_row);
    draw_tile_at_buf(buf_col, buf_row, tile_idx);
}

/* Fill entire buffer with tiles starting at world position */
static void fill_buffer(int16_t start_col, int16_t start_row)
{
    int16_t c, r;
    for (r = 0; r < TILES_Y; r++) {
        for (c = 0; c < TILES_X; c++) {
            draw_world_tile(start_col + c, start_row + r);
        }
    }
    g_buf_origin_col = start_col;
    g_buf_origin_row = start_row;
}

/* ===== VGA SETUP ===== */

static void setup_logical_width(void)
{
    /* CRTC Offset register = logical width in WORDS */
    /* 44 bytes / 2 = 22 words */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, LOGICAL_STRIDE / 2);
}

/* ===== SCROLLING ===== */

/*
 * Key insight from Alec Thomas:
 * - OFFSET register makes each logical row 44 bytes (352 pixels)
 * - VGA displays only 40 bytes (320 pixels) per scanline
 * - So we have 4 bytes (32 pixels) of horizontal slack per row
 * - We can safely scroll 0-31 pixels horizontally within buffer
 * - When we exceed 32 pixels, we need to wrap (stream new tiles)
 *
 * The scroll position relative to buffer origin:
 * - scroll_in_buf_x = (world_scroll_x - buf_origin_col * 16) 
 * - When scroll_in_buf_x >= 32, stream a column, adjust origin
 * - Same for vertical
 */

/* Maximum scroll within buffer before we must stream new content */
#define MAX_SCROLL_X  32  /* 4 bytes × 8 pixels = 32 pixels */
#define MAX_SCROLL_Y  ((TILES_Y - 13) * 16)  /* Buffer height minus visible */

static void apply_scroll(void)
{
    int16_t scroll_in_buf_x, scroll_in_buf_y;
    uint16_t start_addr;
    uint8_t pel_pan;
    uint16_t byte_x, pixel_row;
    
    /* Calculate scroll position relative to buffer origin */
    scroll_in_buf_x = g_scroll_x - g_buf_origin_col * 16;
    scroll_in_buf_y = g_scroll_y - g_buf_origin_row * 16;
    
    /* Convert to VGA units */
    byte_x = (uint16_t)(scroll_in_buf_x >> 3);   /* 0-3 bytes (0-31 pixels / 8) */
    pel_pan = (uint8_t)(scroll_in_buf_x & 7);    /* 0-7 fine pixels */
    pixel_row = (uint16_t)scroll_in_buf_y;       /* 0-MAX_SCROLL_Y pixels */
    
    /* Start address = row * stride + column_bytes */
    start_addr = pixel_row * LOGICAL_STRIDE + byte_x;
    
    retro_vga_set_display_start(start_addr);
    retro_vga_set_pixel_pan(pel_pan);
}

static void update_scroll(void)
{
    int16_t scroll_in_buf_x, scroll_in_buf_y;
    int16_t c, r;
    int16_t world_col_end, world_row_end;
    
    /* Apply velocity */
    g_scroll_x += g_dx;
    g_scroll_y += g_dy;
    
    /* World bounds */
    if (g_scroll_x < 0) { g_scroll_x = 0; g_dx = -g_dx; }
    if (g_scroll_y < 0) { g_scroll_y = 0; g_dy = -g_dy; }
    if (g_scroll_x > (MAP_WIDTH - 21) * 16) { 
        g_scroll_x = (MAP_WIDTH - 21) * 16; 
        g_dx = -g_dx; 
    }
    if (g_scroll_y > (MAP_HEIGHT - 13) * 16) { 
        g_scroll_y = (MAP_HEIGHT - 13) * 16; 
        g_dy = -g_dy; 
    }
    
    /* Calculate scroll within buffer */
    scroll_in_buf_x = g_scroll_x - g_buf_origin_col * 16;
    scroll_in_buf_y = g_scroll_y - g_buf_origin_row * 16;
    
    world_row_end = g_scroll_y / 16 + 13;
    world_col_end = g_scroll_x / 16 + 21;
    
    /* Stream columns when we've scrolled past slack limit */
    while (scroll_in_buf_x >= MAX_SCROLL_X) {
        /* Stream new rightmost column into the column that just scrolled off left */
        int16_t new_col = g_buf_origin_col + TILES_X;  /* column to load */
        for (r = g_buf_origin_row; r < g_buf_origin_row + TILES_Y; r++) {
            draw_world_tile(new_col, r);
        }
        g_buf_origin_col++;
        scroll_in_buf_x -= 16;
    }
    
    while (scroll_in_buf_x < 0) {
        /* Stream new leftmost column */
        g_buf_origin_col--;
        for (r = g_buf_origin_row; r < g_buf_origin_row + TILES_Y; r++) {
            draw_world_tile(g_buf_origin_col, r);
        }
        scroll_in_buf_x += 16;
    }
    
    /* Stream rows when we've scrolled past vertical slack */
    while (scroll_in_buf_y >= MAX_SCROLL_Y) {
        /* Stream new bottom row into the row that just scrolled off top */
        int16_t new_row = g_buf_origin_row + TILES_Y;
        for (c = g_buf_origin_col; c < g_buf_origin_col + TILES_X; c++) {
            draw_world_tile(c, new_row);
        }
        g_buf_origin_row++;
        scroll_in_buf_y -= 16;
    }
    
    while (scroll_in_buf_y < 0) {
        /* Stream new top row */
        g_buf_origin_row--;
        for (c = g_buf_origin_col; c < g_buf_origin_col + TILES_X; c++) {
            draw_world_tile(c, g_buf_origin_row);
        }
        scroll_in_buf_y += 16;
    }
}

/* ===== MAIN ===== */

int main(void)
{
    int key;
    
    retro_vga_set_mode(VGA_MODE_0DH);
    setup_logical_width();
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
            if (key == '-' || key == '_') {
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
