/*
 * Full 64KB Circular Scroll Buffer for VGA Mode 0Dh
 * 
 * Uses the entire 64KB address space for scrolling with natural wrap.
 * Both horizontal AND vertical scrolling use circular buffers.
 * 
 * Layout (stride 84 for circular horizontal):
 * - Scroll buffer: 0x0000 to 0xEFFF (~60KB, 780 rows at stride 84)
 * - Tile cache:    0xF000 to 0xFFFF (4KB, ~128 tiles)
 * 
 * With stride 84, we need extra bytes per row to prevent VGA from
 * reading into the next row when buf_byte_x is at max position.
 * This limits vertical range to ~48 tile rows but enables true
 * circular horizontal scrolling with no CPU-side column shifting.
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>

#include "retro/vga.h"
#include "retro/sprite_blitter.h"

/* 
 * Buffer layout - stride 84 for circular horizontal scrolling
 * - Stride 84 = 42 tiles × 2 bytes (enough for circular wrap)
 * - Visible: 320x200 pixels (20x13 tiles)  
 * - Horizontal circular buffer: 21 tiles (TILES_X)
 * - Vertical circular buffer: wraps at 64KB
 *
 * Why stride 84? When buf_byte_x = 41 (max), VGA reads 40 bytes
 * starting there (bytes 41-80). With stride 84, all those bytes
 * are still in the same row (0-83). With stride 42, byte 42+ would
 * be the next row - causing the 1-pixel vertical shift bug!
 */
#define LOGICAL_STRIDE   84      /* 42 tiles × 2 bytes for circular horiz */
#define TILES_X          21      /* 20 visible + 1 slack (horizontal circular) */
#define TILES_Y          14      /* 13 visible + 1 slack (vertical) */
#define VISIBLE_TILES_X  20
#define VISIBLE_TILES_Y  13
#define TILE_SIZE        16

/* Buffer geometry - TILE_CACHE_BASE / LOGICAL_STRIDE = max pixel rows */
#define BUFFER_ROWS      731     /* 0xF000 / 84 = 731 pixel rows before cache */
#define BUFFER_TILE_ROWS 45      /* 731 / 16 = 45 tile rows fit in buffer */

/* Map - visible window is 14 tiles, max start row = (731-224)/16 = 31 */
#define MAP_WIDTH        256
#define MAP_HEIGHT       44      /* Max: 31 + 13 visible = 44 tile rows */

/* Tile cache at top of 64KB - leaves room for scroll buffer */
#define TILE_DATA_SIZE   32      /* 2 bytes/row * 16 rows */
#define TILE_CACHE_BASE  0xF000  /* 61440, leaves ~60KB for scroll */
#define NUM_TILES        6

static uint16_t g_tile_offsets[NUM_TILES];
static uint8_t g_tile_planes[NUM_TILES][4][32];

/* Scroll state - world coordinates in pixels */
static int16_t g_world_x = 0;
static int16_t g_world_y = 0;
static int16_t g_dx = 0;
static int16_t g_dy = 0;

/* 
 * Buffer tracking - TRUE CIRCULAR for both axes:
 * 
 * HORIZONTAL (circular within stride 84):
 * - g_first_col: world tile column at buffer column g_buf_col_0
 * - g_buf_col_0: which buffer column (0 to TILES_X-1) holds the leftmost visible tile
 * - Tiles wrap around: column 20 is followed by column 0
 *
 * VERTICAL (wraps at 64KB naturally):
 * - g_first_row: world tile row at the top of display
 * - g_buf_pixel_row: VRAM pixel row where g_first_row starts
 */
static int16_t g_first_col = 0;
static int16_t g_first_row = 0;
static uint8_t g_buf_col_0 = 0;       /* Buffer column for leftmost visible tile */
static uint16_t g_buf_pixel_row = 0;  /* VRAM pixel row for g_first_row */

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
    uint8_t zone;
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
            if (col % 4 == 0) return 4;  /* Tree */
            if (row == 16 || row == 23) return 3;  /* Stone border */
            return 1;  /* Brick */
            
        case 3:  /* Rows 24-31: Dense forest */
            if ((col + row) % 3 == 0) return 4;  /* Tree */
            return 0;  /* Grass */
            
        case 4:  /* Rows 32-39: Water crossing */
            if (row == 35 || row == 36) {
                return (col % 8 < 2) ? 3 : 2;  /* Bridge stones in water */
            }
            return 2;  /* Water */
            
        case 5:  /* Rows 40-47: Brick maze */
            if ((col % 6 < 2) || (row % 6 < 2)) return 1;
            return 0;
            
        case 6:  /* Rows 48-55: Alternating stripes */
            return (row % 2) ? 0 : 1;
            
        default: /* Rows 56-63: Mixed terrain */
            if (col % 7 == 0) return 3;  /* Stone markers */
            if (row % 3 == 0) return 4;  /* Trees */
            return ((col ^ row) & 1) ? 0 : 2;
    }
}

/*
 * Mirror ONE tile column (2 bytes) from primary to mirror region.
 * Only copies the specific column that changed, not the entire row.
 * buf_col: which tile column (0-20) was updated
 * vram_row: the pixel row to mirror
 * 
 * Primary region: bytes 0-41 (columns 0-20)
 * Mirror region:  bytes 42-83 (copy of columns 0-20)
 */
static void mirror_column_byte(uint8_t buf_col, uint16_t vram_row)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t row_offset = vram_row * LOGICAL_STRIDE;
    uint16_t src = row_offset + (uint16_t)buf_col * 2;
    uint16_t dst = src + 42;  /* Mirror is 42 bytes offset */
    volatile uint8_t dummy;
    
    /* Copy 2 bytes (one tile column) */
    dummy = vram[src];
    vram[dst] = dummy;
    dummy = vram[src + 1];
    vram[dst + 1] = dummy;
}

/*
 * Mirror a full row (42 bytes) - used only during initial fill.
 * Uses Write Mode 1 for fast VRAM-to-VRAM copy (all 4 planes at once).
 */
static void mirror_full_row(uint16_t vram_row)
{
    uint8_t __far *vram = (uint8_t __far *)MK_FP(0xA000, 0);
    uint16_t row_offset = vram_row * LOGICAL_STRIDE;
    uint8_t i;
    volatile uint8_t dummy;
    
    /* Copy bytes 0-41 to bytes 42-83 */
    for (i = 0; i < 42; i++) {
        dummy = vram[row_offset + i];
        vram[row_offset + 42 + i] = dummy;
    }
}

/*
 * Mirror ONE column across all visible pixel rows (TILES_Y * TILE_SIZE).
 * Called after drawing a single tile column - only 2 bytes × 224 rows!
 * buf_col: which buffer column (0-20) was drawn
 */
static void mirror_column(uint8_t buf_col, uint16_t start_vram_row)
{
    int16_t r;
    
    /* Enable Write Mode 1 and all planes - ONCE for all rows */
    outp(0x3C4, 0x02); outp(0x3C5, 0x0F);
    outp(0x3CE, 0x05); outp(0x3CF, 0x01);
    
    for (r = 0; r < TILE_SIZE * TILES_Y; r++) {
        mirror_column_byte(buf_col, start_vram_row + (uint16_t)r);
    }
    
    /* Restore Write Mode 0 */
    outp(0x3CE, 0x05); outp(0x3CF, 0x00);
}

/*
 * Mirror ONE column across one tile's pixel rows (16 pixel rows).
 * Used when drawing a single tile row.
 */
static void mirror_column_tile_row(uint8_t buf_col, uint16_t start_vram_row)
{
    int16_t r;
    
    /* Enable Write Mode 1 and all planes - ONCE for all rows */
    outp(0x3C4, 0x02); outp(0x3C5, 0x0F);
    outp(0x3CE, 0x05); outp(0x3CF, 0x01);
    
    for (r = 0; r < TILE_SIZE; r++) {
        mirror_column_byte(buf_col, start_vram_row + (uint16_t)r);
    }
    
    /* Restore Write Mode 0 */
    outp(0x3CE, 0x05); outp(0x3CF, 0x00);
}

/*
 * Draw tile at absolute VRAM position.
 * buf_col: 0 to TILES_X-1 (horizontal circular)
 * vram_pixel_row: absolute VRAM pixel row (wraps via 16-bit math)
 */
static void draw_tile_at_vram(uint8_t buf_col, uint16_t vram_pixel_row, uint8_t tile_idx)
{
    uint16_t dest;
    
    /* Calculate VRAM offset - 16-bit math naturally wraps at 64KB */
    dest = vram_pixel_row * LOGICAL_STRIDE + (uint16_t)buf_col * 2;
    
    retro_vram_tile_copy_16x16(dest, g_tile_offsets[tile_idx], 2, LOGICAL_STRIDE);
}

/*
 * Draw a column of tiles at buf_col for world column world_col.
 * Uses batch function for minimal per-tile overhead.
 * buf_col: circular buffer column (0 to TILES_X-1)
 * Also mirrors just THIS column for proper horizontal wrap.
 */
static void draw_column(int16_t world_col, uint8_t buf_col)
{
    uint16_t tile_offsets[TILES_Y];
    int16_t r;
    uint16_t dest;
    
    /* Build tile offset array */
    for (r = 0; r < TILES_Y; r++) {
        int16_t world_row = g_first_row + r;
        uint8_t tile_idx = get_map_tile(world_col, world_row);
        tile_offsets[r] = g_tile_offsets[tile_idx];
    }
    
    /* Calculate destination - top of column in circular buffer */
    dest = g_buf_pixel_row * LOGICAL_STRIDE + (uint16_t)buf_col * 2;
    
    /* Single batch call - VGA setup once for all tiles! */
    retro_vram_tile_copy_column(dest, tile_offsets, TILES_Y, 2, LOGICAL_STRIDE);
    
    /* Mirror ONLY this column (2 bytes × 224 rows, not 42 × 224!) */
    mirror_column(buf_col, g_buf_pixel_row);
}

/*
 * Draw a row of tiles for world row world_row at VRAM pixel row vram_row.
 * Uses batch function for minimal per-tile overhead.
 * Tiles are drawn at circular buffer positions starting at g_buf_col_0.
 * Also mirrors the row for proper horizontal wrap.
 */
static void draw_row_at_vram(int16_t world_row, uint16_t vram_row)
{
    uint16_t tile_offsets[TILES_X];
    int16_t c, col;
    uint16_t dest;
    uint8_t buf_col;
    
    /* Build tile offset array - circular, starting at g_buf_col_0 */
    buf_col = g_buf_col_0;
    for (c = 0; c < TILES_X; c++) {
        int16_t world_col = g_first_col + c;
        uint8_t tile_idx = get_map_tile(world_col, world_row);
        tile_offsets[buf_col] = g_tile_offsets[tile_idx];
        buf_col++;
        if (buf_col >= TILES_X) buf_col = 0;
    }
    
    /* Draw tiles at their circular buffer positions */
    /* We draw ALL TILES_X tiles, each at its buf_col position */
    dest = vram_row * LOGICAL_STRIDE;
    retro_vram_tile_copy_row(dest, tile_offsets, TILES_X, 2, LOGICAL_STRIDE);
    
    /* Mirror each column (only 2 bytes per column × 16 pixel rows for this tile row) */
    for (col = 0; col < TILES_X; col++) {
        mirror_column_tile_row((uint8_t)col, vram_row);
    }
}

/* Fill entire buffer with initial tiles using batch row blitter */
static void fill_buffer(int16_t start_col, int16_t start_row)
{
    int16_t r, pr;
    g_first_col = start_col;
    g_first_row = start_row;
    g_buf_col_0 = 0;
    g_buf_pixel_row = 0;
    
    /* Enable Write Mode 1 ONCE for all mirroring */
    outp(0x3C4, 0x02); outp(0x3C5, 0x0F);
    outp(0x3CE, 0x05); outp(0x3CF, 0x01);
    
    /* Draw each row using batch blitter - much faster than per-tile! */
    for (r = 0; r < TILES_Y; r++) {
        uint16_t tile_offsets[TILES_X];
        uint16_t vram_row = (uint16_t)r * TILE_SIZE;
        uint16_t dest = vram_row * LOGICAL_STRIDE;
        int16_t c;
        
        /* Build tile offset array for this row (initial: buf_col = world_col) */
        for (c = 0; c < TILES_X; c++) {
            uint8_t tile_idx = get_map_tile(start_col + c, start_row + r);
            tile_offsets[c] = g_tile_offsets[tile_idx];
        }
        
        /* Single batch call for entire row - VGA setup once per row! */
        retro_vram_tile_copy_row(dest, tile_offsets, TILES_X, 2, LOGICAL_STRIDE);
        
        /* Mirror all 16 pixel rows of this tile row (full row mirror at init) */
        for (pr = 0; pr < TILE_SIZE; pr++) {
            mirror_full_row(vram_row + (uint16_t)pr);
        }
    }
    
    /* Restore Write Mode 0 */
    outp(0x3CE, 0x05); outp(0x3CF, 0x00);
}

/* ===== VGA ===== */

static void setup_vga(void)
{
    /* Set logical width to 42 words = 84 bytes for circular horizontal scroll */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, LOGICAL_STRIDE / 2);
}

/* ===== SCROLLING ===== */

static void update_scroll(void)
{
    int16_t fine_x;
    int16_t fine_y;
    uint16_t new_vram_row;
    uint8_t old_buf_col;
    
    g_world_x += g_dx;
    g_world_y += g_dy;
    
    /* Bounds - clamp */
    if (g_world_x < 0) { g_world_x = 0; }
    if (g_world_y < 0) { g_world_y = 0; }
    if (g_world_x > (MAP_WIDTH - VISIBLE_TILES_X) * 16) { 
        g_world_x = (MAP_WIDTH - VISIBLE_TILES_X) * 16; 
    }
    if (g_world_y > (MAP_HEIGHT - VISIBLE_TILES_Y) * 16) { 
        g_world_y = (MAP_HEIGHT - VISIBLE_TILES_Y) * 16; 
    }
    
    /*
     * HORIZONTAL SCROLLING - CIRCULAR buffer (stride 84 allows this!)
     * 
     * g_buf_col_0 is the buffer column (0-20) that holds the leftmost visible tile.
     * When scrolling RIGHT past a tile boundary:
     *   - The OLD g_buf_col_0 scrolls off the left edge
     *   - We recycle it by drawing the NEW rightmost tile there
     *   - Increment g_buf_col_0 (wraps at TILES_X)
     * 
     * With stride 84, even when buf_byte_x = 41 (max), reading 40 bytes
     * stays within the same row (bytes 0-83), so no vertical glitch!
     */
    fine_x = g_world_x - g_first_col * 16;
    
    /* Scrolling RIGHT */
    while (fine_x >= 16) {
        /* The tile at g_buf_col_0 is scrolling off-left, recycle it for new right tile */
        old_buf_col = g_buf_col_0;
        g_first_col++;
        g_buf_col_0++;
        if (g_buf_col_0 >= TILES_X) g_buf_col_0 = 0;
        fine_x -= 16;
        
        /* Draw new rightmost tile at the recycled buffer position */
        draw_column(g_first_col + TILES_X - 1, old_buf_col);
    }
    
    /* Scrolling LEFT */
    while (fine_x < 0) {
        /* Move g_buf_col_0 backward to make room for new left tile */
        g_first_col--;
        if (g_buf_col_0 == 0) g_buf_col_0 = TILES_X - 1;
        else g_buf_col_0--;
        fine_x += 16;
        
        /* Draw new leftmost tile at g_buf_col_0 */
        draw_column(g_first_col, g_buf_col_0);
    }
    
    /*
     * VERTICAL SCROLLING - circular buffer with 64KB wrap
     * g_buf_pixel_row tracks where g_first_row starts in VRAM.
     * 16-bit overflow naturally wraps at 64KB.
     */
    fine_y = g_world_y - g_first_row * 16;
    
    /* Scrolling DOWN */
    while (fine_y >= 16) {
        g_first_row++;
        g_buf_pixel_row += TILE_SIZE;
        fine_y -= 16;
        /* Draw new bottom row */
        new_vram_row = g_buf_pixel_row + (uint16_t)(TILES_Y - 1) * TILE_SIZE;
        draw_row_at_vram(g_first_row + TILES_Y - 1, new_vram_row);
    }
    
    /* Scrolling UP */
    while (fine_y < 0) {
        g_first_row--;
        g_buf_pixel_row -= TILE_SIZE;
        fine_y += 16;
        /* Draw new top row */
        draw_row_at_vram(g_first_row, g_buf_pixel_row);
    }
}

static void apply_scroll(void)
{
    int16_t fine_x;
    int16_t fine_y;
    uint16_t buf_byte_x;
    uint16_t buf_pixel_row;
    uint16_t start_addr;
    uint8_t pel_pan;
    
    /* Fine scroll within current tile (0-15 pixels) */
    fine_x = g_world_x - g_first_col * 16;
    fine_y = g_world_y - g_first_row * 16;
    
    /* 
     * HORIZONTAL: g_buf_col_0 tells us which buffer column is leftmost.
     * Convert to byte offset, add fine scroll (0-1 bytes).
     * With stride 84, this is safe - no row boundary crossing!
     */
    buf_byte_x = (uint16_t)g_buf_col_0 * 2 + (uint16_t)(fine_x >> 3);
    pel_pan = (uint8_t)(fine_x & 7);
    
    /*
     * VERTICAL: g_buf_pixel_row + fine_y
     * 16-bit math naturally wraps at 64KB
     */
    buf_pixel_row = g_buf_pixel_row + (uint16_t)fine_y;
    
    /* Compute start address */
    start_addr = buf_pixel_row * LOGICAL_STRIDE + buf_byte_x;
    
    /* Set VGA scroll registers atomically */
    retro_vga_set_scroll(start_addr, pel_pan);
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
        
        update_scroll();
        retro_vga_wait_vsync();
        apply_scroll();
    }
    
    retro_vga_set_mode(VGA_MODE_TEXT);
    return 0;
}
