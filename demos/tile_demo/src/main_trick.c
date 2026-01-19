/*
 * Smooth Tile Scrolling for VGA Mode 0Dh
 * 
 * Unlike Mode 13h, in planar Mode 0Dh each byte represents 8 pixels.
 * With virtual width 336 pixels (42 bytes) and visible width 320 (40 bytes),
 * we have 2 bytes (16 pixels) of slack.
 * 
 * The VGA reads 40 bytes per display row, so even with maximum horizontal
 * scroll (byte_x = 2, pel_pan = 0), we read bytes 2-41 which are all
 * within the same VRAM row. NO row-spill occurs, so the "1 pixel down"
 * trick from Mode 13h is NOT needed here!
 * 
 * We use simple column streaming: when we scroll past 16 pixels, 
 * draw the next column into the slack position.
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>

#include "retro/vga.h"
#include "retro/sprite_blitter.h"

/* 
 * Buffer layout:
 * - Virtual width: 336 pixels = 42 bytes (21 tiles)
 * - Visible width: 320 pixels = 40 bytes (20 tiles)
 * - Horizontal: circular buffer with 1 slack column (VGA wraps at stride)
 * - Vertical: LINEAR buffer (VGA reads linearly, no vertical wrap!)
 *   Height = VISIBLE_TILES_Y + 1 = 14 tiles (224 pixels)
 *   When scrolling past buffer edge, we must shift content.
 */
#define LOGICAL_STRIDE   42      /* 336 pixels / 8 = 42 bytes */
#define TILES_X          21      /* 20 visible + 1 slack (horizontal circular) */
#define TILES_Y          14      /* 13 visible + 1 slack (vertical LINEAR) */
#define VISIBLE_TILES_X  20
#define VISIBLE_TILES_Y  13
#define TILE_SIZE        16

/* Map */
#define MAP_WIDTH        256
#define MAP_HEIGHT       64

/* Tile cache - after buffer: 42*224 = 9408 bytes */
#define TILE_DATA_SIZE   32
#define TILE_CACHE_BASE  0x2500
#define NUM_TILES        6

static uint16_t g_tile_offsets[NUM_TILES];
static uint8_t g_tile_planes[NUM_TILES][4][32];

/* Scroll state */
static int16_t g_world_x = 0;
static int16_t g_world_y = 0;
static int16_t g_dx = 0;
static int16_t g_dy = 0;

/* 
 * Buffer tracking:
 * HORIZONTAL: Circular buffer - VGA wraps at logical stride
 * - g_first_col: world tile column at buffer column 0
 * - g_buf_col_0: buffer column index of leftmost visible tile
 *
 * VERTICAL: Linear buffer - VGA reads linearly (no wrap!)
 * - g_first_row: world tile row at buffer row 0
 * - Display always starts at buffer pixel row 0 + fine_y
 * - When scrolling past buffer edge, shift buffer content
 */
static int16_t g_first_col = 0;  /* World tile column at buffer column 0 */
static int16_t g_first_row = 0;  /* World tile row at buffer row 0 */
static uint8_t g_buf_col_0 = 0;  /* Horizontal circular: leftmost visible buffer column */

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

/*
 * Draw tile at buffer position.
 * buf_col: 0 to TILES_X-1
 * buf_row: 0 to TILES_Y-1
 */
static void draw_tile_at(uint8_t buf_col, uint8_t buf_row, uint8_t tile_idx)
{
    uint16_t pixel_row;
    uint16_t dest;
    
    pixel_row = (uint16_t)buf_row * TILE_SIZE;
    dest = pixel_row * LOGICAL_STRIDE + (uint16_t)buf_col * 2;
    
    retro_vram_tile_copy_16x16(dest, g_tile_offsets[tile_idx], 2, LOGICAL_STRIDE);
}

/* Draw a column of tiles at buf_col for world column world_col */
/* Vertical is LINEAR (not circular) - draws into buffer rows 0 to TILES_Y-1 */
static void draw_column(int16_t world_col, uint8_t buf_col)
{
    int16_t r;
    for (r = 0; r < TILES_Y; r++) {
        int16_t world_row = g_first_row + r;
        uint8_t tile_idx = get_map_tile(world_col, world_row);
        /* Linear vertical: buffer row = r directly */
        draw_tile_at(buf_col, (uint8_t)r, tile_idx);
    }
}

/* Draw a row of tiles at buf_row for world row world_row */
static void draw_row(int16_t world_row, uint8_t buf_row)
{
    int16_t c;
    uint8_t buf_col;
    for (c = 0; c < TILES_X; c++) {
        int16_t world_col = g_first_col + c;
        uint8_t tile_idx = get_map_tile(world_col, world_row);
        /* Calculate buffer column using circular offset */
        buf_col = (g_buf_col_0 + c) % TILES_X;
        draw_tile_at(buf_col, buf_row, tile_idx);
    }
}

/* Fill entire buffer */
static void fill_buffer(int16_t start_col, int16_t start_row)
{
    int16_t c, r;
    g_first_col = start_col;
    g_first_row = start_row;
    g_buf_col_0 = 0;  /* Reset horizontal circular position */
    
    for (r = 0; r < TILES_Y; r++) {
        for (c = 0; c < TILES_X; c++) {
            int16_t world_col = start_col + c;
            int16_t world_row = start_row + r;
            uint8_t tile_idx = get_map_tile(world_col, world_row);
            draw_tile_at((uint8_t)c, (uint8_t)r, tile_idx);
        }
    }
}

/* ===== VGA ===== */

static void setup_vga(void)
{
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, LOGICAL_STRIDE / 2);  /* 21 words = 42 bytes */
}

/* ===== SCROLLING ===== */

/*
 * Compute scroll parameters without setting VGA registers.
 * Returns the start address and pel_pan values.
 */
static void compute_scroll(uint16_t *out_start_addr, uint8_t *out_pel_pan)
{
    int16_t fine_x;
    int16_t fine_y;
    uint16_t buf_pixel_row;
    uint16_t buf_byte_x;
    uint16_t byte_x;
    
    /* Fine scroll within current tile (0-15 pixels) */
    fine_x = g_world_x - g_first_col * 16;
    fine_y = g_world_y - g_first_row * 16;
    
    /* Horizontal: g_buf_col_0 gives buffer byte offset for leftmost visible */
    buf_byte_x = (uint16_t)g_buf_col_0 * 2;
    byte_x = buf_byte_x + (uint16_t)(fine_x >> 3);
    *out_pel_pan = (uint8_t)(fine_x & 7);
    
    /* Vertical: LINEAR - always start at buffer pixel row fine_y */
    buf_pixel_row = (uint16_t)fine_y;
    
    *out_start_addr = buf_pixel_row * LOGICAL_STRIDE + byte_x;
}

static void update_scroll(void)
{
    int16_t fine_x;
    int16_t fine_y;
    uint8_t new_buf_col;
    int16_t r;
    
    g_world_x += g_dx;
    g_world_y += g_dy;
    
    /* Bounds - clamp without auto-bounce */
    if (g_world_x < 0) { g_world_x = 0; }
    if (g_world_y < 0) { g_world_y = 0; }
    if (g_world_x > (MAP_WIDTH - VISIBLE_TILES_X) * 16) { 
        g_world_x = (MAP_WIDTH - VISIBLE_TILES_X) * 16; 
    }
    if (g_world_y > (MAP_HEIGHT - VISIBLE_TILES_Y) * 16) { 
        g_world_y = (MAP_HEIGHT - VISIBLE_TILES_Y) * 16; 
    }
    
    /*
     * HORIZONTAL SCROLLING with circular buffer.
     * When we scroll past 16 pixels, recycle the old leftmost column
     * to become the new rightmost (slack) column.
     */
    fine_x = g_world_x - g_first_col * 16;
    
    /* Scrolling RIGHT */
    while (fine_x >= 16) {
        new_buf_col = g_buf_col_0;  /* Recycle old leftmost */
        g_first_col++;
        g_buf_col_0 = (g_buf_col_0 + 1) % TILES_X;
        fine_x -= 16;
        /* Draw new rightmost world column */
        draw_column(g_first_col + TILES_X - 1, new_buf_col);
    }
    
    /* Scrolling LEFT */
    while (fine_x < 0) {
        g_first_col--;
        g_buf_col_0 = (g_buf_col_0 + TILES_X - 1) % TILES_X;
        fine_x += 16;
        /* Draw new leftmost world column */
        draw_column(g_first_col, g_buf_col_0);
    }
    
    /*
     * VERTICAL SCROLLING with LINEAR buffer.
     * VGA reads VRAM linearly - it does NOT wrap vertically!
     * When we scroll past the buffer edge, we must shift the content
     * and redraw the new edge row.
     */
    fine_y = g_world_y - g_first_row * 16;
    
    /* Scrolling DOWN - shift buffer content UP, draw new bottom row */
    while (fine_y >= 16) {
        g_first_row++;
        fine_y -= 16;
        
        /* Shift all rows up by one: copy row r+1 to row r */
        /* For efficiency, we just redraw all rows with new world positions */
        for (r = 0; r < TILES_Y; r++) {
            draw_row(g_first_row + r, (uint8_t)r);
        }
    }
    
    /* Scrolling UP - shift buffer content DOWN, draw new top row */
    while (fine_y < 0) {
        g_first_row--;
        fine_y += 16;
        
        /* Redraw all rows with new world positions */
        for (r = 0; r < TILES_Y; r++) {
            draw_row(g_first_row + r, (uint8_t)r);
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
        update_scroll();  /* Update positions and draw tiles */
        
        /* Compute and apply scroll AFTER state is updated and normalized */
        {
            uint16_t start_addr;
            uint8_t pel_pan;
            compute_scroll(&start_addr, &pel_pan);
            retro_vga_set_scroll(start_addr, pel_pan);
        }
    }
    
    retro_vga_set_mode(VGA_MODE_TEXT);
    return 0;
}
