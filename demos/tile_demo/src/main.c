/*
 * Tile Demo with Infinite Hardware Scrolling
 *
 * TECHNIQUE: 352x232 pixel buffer (22x14.5 tiles)
 * - 22 tile columns = 352 pixels = 44 bytes stride
 * - Display 20 tiles (320 pixels) at a time
 * - 2 tiles (32 pixels) of hardware scroll slack
 * - Circular tile streaming: overwrite off-screen tiles as we scroll
 *
 * The buffer acts as a circular queue horizontally:
 * - Tile N in world maps to buffer column (N % 22)
 * - As we scroll, off-screen columns get overwritten with new tiles
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>

#include "retro/vga.h"
#include "retro/sprite_blitter.h"

/* Visible screen dimensions */
#define VISIBLE_WIDTH    320
#define VISIBLE_HEIGHT   200

/*
 * Virtual buffer: 352x232 pixels
 * 352 = 22 tiles × 16 pixels = 44 bytes stride
 * 232 = 14.5 tiles × 16 pixels (14 tiles + 8 rows)
 */
#define VIRTUAL_WIDTH    352
#define VIRTUAL_HEIGHT   232
#define VIRTUAL_STRIDE   44      /* 352/8 = 44 bytes */

/* Tiles in the virtual buffer */
#define BUFFER_TILES_X   22      /* 352/16 */
#define BUFFER_TILES_Y   14      /* Usable tile rows */

/* Max hardware scroll before needing to stream */
#define MAX_SCROLL_X     32      /* 44-40 = 4 bytes = 32 pixels */
#define MAX_SCROLL_Y     32      /* Same logic vertically */

/* Logical map size */
#define MAP_WIDTH        256
#define MAP_HEIGHT       64

#define TILE_WIDTH       16
#define TILE_HEIGHT      16
#define TILE_STRIDE      2
#define TILE_SIZE        32

/*
 * VRAM layout (per plane):
 * 0x0000 - 0x27DF: Virtual screen (44 * 232 = 10208 bytes)
 * 0x3000+        : Tile cache
 */
#define TILE_CACHE_BASE  0x3000

#define NUM_TILES        6

static uint16_t g_tile_offsets[NUM_TILES];
static uint8_t g_tile_planes[NUM_TILES][4][32];

/* World position in pixels */
static int32_t g_world_x = 0;
static int32_t g_world_y = 0;
static int16_t g_scroll_dx = 0;
static int16_t g_scroll_dy = 0;

/* Track which world tile columns are currently in the buffer */
static int16_t g_buffer_first_col = 0;  /* Leftmost world column in buffer */
static int16_t g_buffer_first_row = 0;  /* Topmost world row in buffer */

/*
 * VGA 16-color palette indices:
 * 0: Black      4: Red         8: Dark Gray    12: Light Red
 * 1: Blue       5: Magenta     9: Light Blue   13: Light Magenta
 * 2: Green      6: Brown      10: Light Green  14: Yellow
 * 3: Cyan       7: Light Gray 11: Light Cyan   15: White
 */

/* Tile 0: Grass - green grass on brown dirt */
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

/* Tile 1: Stone brick with mortar */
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

/* Tile 2: Water with wave pattern */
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

/* Tile 3: Wood crate */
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

/* Tile 4: Metal plate with rivets */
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

/* Tile 5: Lava/fire */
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

/* Pointers to tile data */
static const uint8_t (*g_tile_data[NUM_TILES])[16] = {
    tile_grass, tile_brick, tile_water, tile_crate, tile_metal, tile_lava
};

/*
 * Get tile index for a given map position.
 * This is our "map" - procedurally generated for infinite scrolling.
 */
static uint8_t get_map_tile(int16_t map_x, int16_t map_y)
{
    /* Wrap coordinates for infinite map */
    map_x = map_x % MAP_WIDTH;
    map_y = map_y % MAP_HEIGHT;
    if (map_x < 0) map_x += MAP_WIDTH;
    if (map_y < 0) map_y += MAP_HEIGHT;
    
    /* Procedural terrain generation */
    if (map_y < 3) {
        /* Sky/water */
        return 2;
    } else if (map_y == 3) {
        /* Grass line */
        return 0;
    } else if (map_y < 7) {
        /* Ground - mix of dirt and stone */
        return ((map_x + map_y) % 2 == 0) ? 1 : 0;
    } else if (map_y < 10) {
        /* Underground stone */
        return 1;
    } else if (map_y == 10 && (map_x % 7 == 3)) {
        /* Scattered crates */
        return 3;
    } else if (map_y >= 12) {
        /* Lava at bottom */
        return 5;
    } else if ((map_x % 5 == 0)) {
        /* Metal supports */
        return 4;
    } else {
        return 1;  /* stone */
    }
}

/*
 * Convert a 16x16 color-index tile to planar format.
 */
static void convert_tile_to_planar(const uint8_t tile[16][16], uint8_t planes[4][32])
{
    uint8_t row, col, plane;
    uint8_t byte_idx, bit_idx;
    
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

/*
 * Upload a tile to VRAM cache.
 */
static void upload_tile_to_vram(uint16_t vram_offset, uint8_t planes[4][32])
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint8_t plane;
    uint16_t i;
    
    for (plane = 0; plane < 4; plane++) {
        outp(0x3C4, 0x02);
        outp(0x3C5, 1 << plane);
        
        for (i = 0; i < TILE_SIZE; i++) {
            vram[vram_offset + i] = planes[plane][i];
        }
    }
    
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);
}

/*
 * Initialize tile cache.
 */
static void init_tile_cache(void)
{
    uint8_t i;
    uint16_t offset = TILE_CACHE_BASE;
    
    for (i = 0; i < NUM_TILES; i++) {
        convert_tile_to_planar(g_tile_data[i], g_tile_planes[i]);
        g_tile_offsets[i] = offset;
        upload_tile_to_vram(offset, g_tile_planes[i]);
        offset += TILE_SIZE;
    }
}

/*
 * Set up CRTC for virtual screen stride.
 */
static void setup_virtual_screen(void)
{
    /* CRTC Offset Register (index 0x13) = logical line width / 2 */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, VIRTUAL_STRIDE / 2);  /* 22 for 44-byte stride */
}

/*
 * Draw a world tile into its circular buffer position.
 * World tile (col, row) maps to buffer position (col % 22, row % 14).
 */
static void draw_tile(int16_t world_col, int16_t world_row)
{
    uint8_t buf_x, buf_y;
    uint16_t dest_offset;
    uint8_t tile_index;
    
    /* Circular mapping: world -> buffer */
    buf_x = (uint8_t)(((world_col % BUFFER_TILES_X) + BUFFER_TILES_X) % BUFFER_TILES_X);
    buf_y = (uint8_t)(((world_row % BUFFER_TILES_Y) + BUFFER_TILES_Y) % BUFFER_TILES_Y);
    
    tile_index = get_map_tile(world_col, world_row);
    dest_offset = (uint16_t)buf_y * 16 * VIRTUAL_STRIDE + (uint16_t)buf_x * 2;
    
    retro_vram_tile_copy_16x16(dest_offset,
                                g_tile_offsets[tile_index],
                                TILE_STRIDE,
                                VIRTUAL_STRIDE);
}

/*
 * Fill the entire buffer with tiles starting at (start_col, start_row).
 */
static void fill_buffer(int16_t start_col, int16_t start_row)
{
    int16_t col, row;
    
    for (row = start_row; row < start_row + BUFFER_TILES_Y; row++) {
        for (col = start_col; col < start_col + BUFFER_TILES_X; col++) {
            draw_tile(col, row);
        }
    }
    
    g_buffer_first_col = start_col;
    g_buffer_first_row = start_row;
}

/*
 * Stream a column of tiles for the given world column.
 */
static void stream_column(int16_t world_col, int16_t start_row, int16_t end_row)
{
    int16_t row;
    for (row = start_row; row <= end_row; row++) {
        draw_tile(world_col, row);
    }
}

/*
 * Stream a row of tiles for the given world row.
 */
static void stream_row(int16_t world_row, int16_t start_col, int16_t end_col)
{
    int16_t col;
    for (col = start_col; col <= end_col; col++) {
        draw_tile(col, world_row);
    }
}

/*
 * Apply hardware scroll using VGA Start Address and Pel Pan registers.
 * 
 * CRITICAL CONSTRAINT: byte_x must be 0-4, otherwise VGA reads past row end!
 * With 44-byte stride, displaying 40 bytes, max byte_x = 44 - 40 = 4.
 * That's only 32 pixels + 7 pixel pan = 39 pixels of hardware scroll.
 * 
 * So we can only hardware scroll WITHIN a 32-pixel window.
 * Beyond that, we must have streamed new tiles and reset the scroll.
 */
static void apply_scroll(void)
{
    uint16_t byte_x;
    uint8_t pixel_pan;
    uint16_t start_offset;
    
    /* The world tile at g_buffer_first_col is at buffer byte X = 0.
     * Our world X offset from that tile edge determines hardware scroll.
     * This offset should always be 0-31 pixels if streaming is correct.
     */
    int16_t scroll_within_buffer;
    uint16_t buf_row_offset;
    
    /* Pixel offset from the left edge of the first tile in buffer */
    scroll_within_buffer = (int16_t)(g_world_x - (int32_t)g_buffer_first_col * 16);
    
    /* This MUST be 0-31 if our streaming is working correctly */
    if (scroll_within_buffer < 0) scroll_within_buffer = 0;
    if (scroll_within_buffer > 31) scroll_within_buffer = 31;  /* Clamp as safety */
    
    byte_x = (uint16_t)(scroll_within_buffer >> 3);  /* 0-3 */
    pixel_pan = (uint8_t)(scroll_within_buffer & 7);
    
    /* Same for vertical - offset from first row in buffer */
    int16_t vscroll_within_buffer;
    vscroll_within_buffer = (int16_t)(g_world_y - (int32_t)g_buffer_first_row * 16);
    
    if (vscroll_within_buffer < 0) vscroll_within_buffer = 0;
    /* Vertical has more slack since we have 232 rows displaying 200 */
    if (vscroll_within_buffer > 31) vscroll_within_buffer = 31;
    
    buf_row_offset = (uint16_t)vscroll_within_buffer * VIRTUAL_STRIDE;
    
    start_offset = buf_row_offset + byte_x;
    
    retro_vga_set_display_start(start_offset);
    retro_vga_set_pixel_pan(pixel_pan);
}

/*
 * Update scroll position and stream new tiles as needed.
 * 
 * Key insight: We can only hardware scroll 0-31 pixels from the buffer origin.
 * When we'd exceed that, we must:
 * 1. Stream a new column of tiles (which overwrites the leftmost/rightmost)
 * 2. Advance g_buffer_first_col so the new scroll offset is back in range
 * 
 * Same logic applies vertically.
 */
static void update_scroll(void)
{
    int32_t scroll_x, scroll_y;
    int16_t visible_first_col, visible_last_col;
    int16_t visible_first_row, visible_last_row;
    
    /* Move */
    g_world_x += g_scroll_dx;
    g_world_y += g_scroll_dy;
    
    /* Clamp to map bounds */
    if (g_world_x < 0) { g_world_x = 0; g_scroll_dx = -g_scroll_dx; }
    if (g_world_y < 0) { g_world_y = 0; g_scroll_dy = -g_scroll_dy; }
    if (g_world_x >= (int32_t)(MAP_WIDTH - 20) * 16) {
        g_world_x = (int32_t)(MAP_WIDTH - 20) * 16 - 1;
        g_scroll_dx = -g_scroll_dx;
    }
    if (g_world_y >= (int32_t)(MAP_HEIGHT - 13) * 16) {
        g_world_y = (int32_t)(MAP_HEIGHT - 13) * 16 - 1;
        g_scroll_dy = -g_scroll_dy;
    }
    
    /* Calculate scroll offset from buffer origin */
    scroll_x = g_world_x - (int32_t)g_buffer_first_col * 16;
    scroll_y = g_world_y - (int32_t)g_buffer_first_row * 16;
    
    /* Which tiles are visible? */
    visible_first_col = (int16_t)(g_world_x / 16);
    visible_last_col = visible_first_col + 20;  /* 21 columns visible */
    visible_first_row = (int16_t)(g_world_y / 16);
    visible_last_row = visible_first_row + 12;  /* 13 rows visible */
    
    /* HORIZONTAL: Stream when scroll_x exceeds our 32-pixel window */
    
    /* Scrolling RIGHT: when scroll_x >= 32, stream a new right column */
    while (scroll_x >= 32) {
        /* Stream the column that will appear on the right */
        int16_t new_col = g_buffer_first_col + BUFFER_TILES_X;
        int16_t row;
        uint8_t buf_x = (uint8_t)(new_col % BUFFER_TILES_X);
        
        for (row = g_buffer_first_row; row < g_buffer_first_row + BUFFER_TILES_Y; row++) {
            uint8_t buf_y = (uint8_t)(((row % BUFFER_TILES_Y) + BUFFER_TILES_Y) % BUFFER_TILES_Y);
            uint16_t dest_offset = (uint16_t)buf_y * 16 * VIRTUAL_STRIDE + (uint16_t)buf_x * 2;
            uint8_t tile_index = get_map_tile(new_col, row);
            retro_vram_tile_copy_16x16(dest_offset, g_tile_offsets[tile_index],
                                        TILE_STRIDE, VIRTUAL_STRIDE);
        }
        
        /* Advance buffer origin by one tile (16 pixels) */
        g_buffer_first_col++;
        scroll_x -= 16;
    }
    
    /* Scrolling LEFT: when scroll_x < 0, stream a new left column */
    while (scroll_x < 0) {
        g_buffer_first_col--;
        scroll_x += 16;
        
        /* Stream the column that will appear on the left */
        int16_t new_col = g_buffer_first_col;
        int16_t row;
        uint8_t buf_x = (uint8_t)(((new_col % BUFFER_TILES_X) + BUFFER_TILES_X) % BUFFER_TILES_X);
        
        for (row = g_buffer_first_row; row < g_buffer_first_row + BUFFER_TILES_Y; row++) {
            uint8_t buf_y = (uint8_t)(((row % BUFFER_TILES_Y) + BUFFER_TILES_Y) % BUFFER_TILES_Y);
            uint16_t dest_offset = (uint16_t)buf_y * 16 * VIRTUAL_STRIDE + (uint16_t)buf_x * 2;
            uint8_t tile_index = get_map_tile(new_col, row);
            retro_vram_tile_copy_16x16(dest_offset, g_tile_offsets[tile_index],
                                        TILE_STRIDE, VIRTUAL_STRIDE);
        }
    }
    
    /* VERTICAL: Same logic */
    
    /* Scrolling DOWN: when scroll_y >= 32, stream a new bottom row */
    while (scroll_y >= 32) {
        int16_t new_row = g_buffer_first_row + BUFFER_TILES_Y;
        int16_t col;
        uint8_t buf_y = (uint8_t)(new_row % BUFFER_TILES_Y);
        
        for (col = g_buffer_first_col; col < g_buffer_first_col + BUFFER_TILES_X; col++) {
            uint8_t buf_x = (uint8_t)(((col % BUFFER_TILES_X) + BUFFER_TILES_X) % BUFFER_TILES_X);
            uint16_t dest_offset = (uint16_t)buf_y * 16 * VIRTUAL_STRIDE + (uint16_t)buf_x * 2;
            uint8_t tile_index = get_map_tile(col, new_row);
            retro_vram_tile_copy_16x16(dest_offset, g_tile_offsets[tile_index],
                                        TILE_STRIDE, VIRTUAL_STRIDE);
        }
        
        g_buffer_first_row++;
        scroll_y -= 16;
    }
    
    /* Scrolling UP: when scroll_y < 0, stream a new top row */
    while (scroll_y < 0) {
        g_buffer_first_row--;
        scroll_y += 16;
        
        int16_t new_row = g_buffer_first_row;
        int16_t col;
        uint8_t buf_y = (uint8_t)(((new_row % BUFFER_TILES_Y) + BUFFER_TILES_Y) % BUFFER_TILES_Y);
        
        for (col = g_buffer_first_col; col < g_buffer_first_col + BUFFER_TILES_X; col++) {
            uint8_t buf_x = (uint8_t)(((col % BUFFER_TILES_X) + BUFFER_TILES_X) % BUFFER_TILES_X);
            uint16_t dest_offset = (uint16_t)buf_y * 16 * VIRTUAL_STRIDE + (uint16_t)buf_x * 2;
            uint8_t tile_index = get_map_tile(col, new_row);
            retro_vram_tile_copy_16x16(dest_offset, g_tile_offsets[tile_index],
                                        TILE_STRIDE, VIRTUAL_STRIDE);
        }
    }
}

int main(void)
{
    int key;
    
    retro_vga_set_mode(VGA_MODE_0DH);
    setup_virtual_screen();
    init_tile_cache();
    
    /* Fill buffer with initial tiles */
    fill_buffer(0, 0);
    
    while (1) {
        if (kbhit()) {
            key = getch();
            if (key == 27) break;
            /* Manual direction control */
            if (key == 'w' || key == 'W') { g_scroll_dy = -2; g_scroll_dx = 0; }
            if (key == 's' || key == 'S') { g_scroll_dy = 2; g_scroll_dx = 0; }
            if (key == 'a' || key == 'A') { g_scroll_dx = -2; g_scroll_dy = 0; }
            if (key == 'd' || key == 'D') { g_scroll_dx = 2; g_scroll_dy = 0; }
            /* Diagonal */
            if (key == 'q' || key == 'Q') { g_scroll_dx = -2; g_scroll_dy = -2; }
            if (key == 'e' || key == 'E') { g_scroll_dx = 2; g_scroll_dy = -2; }
            if (key == 'z' || key == 'Z') { g_scroll_dx = -2; g_scroll_dy = 2; }
            if (key == 'c' || key == 'C') { g_scroll_dx = 2; g_scroll_dy = 2; }
            /* Speed control */
            if (key == '+' || key == '=') {
                if (g_scroll_dx > 0) g_scroll_dx++;
                else if (g_scroll_dx < 0) g_scroll_dx--;
                if (g_scroll_dy > 0) g_scroll_dy++;
                else if (g_scroll_dy < 0) g_scroll_dy--;
            }
            if (key == '-' || key == '_') {
                if (g_scroll_dx > 1) g_scroll_dx--;
                else if (g_scroll_dx < -1) g_scroll_dx++;
                if (g_scroll_dy > 1) g_scroll_dy--;
                else if (g_scroll_dy < -1) g_scroll_dy++;
            }
            /* Stop */
            if (key == 'x' || key == 'X') { g_scroll_dx = 0; g_scroll_dy = 0; }
        }
        
        retro_vga_wait_vsync();
        update_scroll();
        apply_scroll();
    }
    
    retro_vga_set_mode(VGA_MODE_TEXT);
    return 0;
}
