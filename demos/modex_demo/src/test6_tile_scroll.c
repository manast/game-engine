/*
 * Mode X Tile Scrolling Demo
 * 
 * Direct port from VGA 16-color (main_64k.c) with minimal Mode X changes:
 * - Stride: 168 (21 tiles × 4 bytes × 2 for mirroring)
 * - Bytes per tile column: 4 (16 pixels / 4 planes)
 * - Pel pan: 0-3 (4 pixels per byte)
 * - Uses Mode X blitters
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>

/* VGA Ports */
#define VGA_SEQ_INDEX     0x3C4
#define VGA_SEQ_DATA      0x3C5
#define VGA_GC_INDEX      0x3CE
#define VGA_GC_DATA       0x3CF
#define VGA_CRTC_INDEX    0x3D4
#define VGA_CRTC_DATA     0x3D5
#define VGA_INPUT_STATUS  0x3DA

/* Mode X constants - doubled from VGA 16-color because 4 bytes/tile vs 2 */
#define LOGICAL_STRIDE   168     /* 21 tiles × 4 bytes × 2 (mirroring) */
#define TILES_X          21      /* 20 visible + 1 slack */
#define TILES_Y          14      /* 13 visible + 1 slack */
#define VISIBLE_TILES_X  20
#define VISIBLE_TILES_Y  13
#define TILE_SIZE        16

/* Buffer geometry */
#define TILE_CACHE_BASE  0xE000  /* Tile cache start */
#define NUM_TILES        6

/* Map dimensions */
#define MAP_WIDTH        256
#define MAP_HEIGHT       44

/* ASM blitters - need pragma aux for stack-based calling */
#pragma aux modex_tile_copy_row parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_tile_copy_column parm caller [] modify [ax bx cx dx si di es ds]

extern void modex_tile_copy_row(uint16_t dest_offset,
                                const uint16_t __far *tile_offsets,
                                uint16_t num_tiles,
                                uint16_t dst_stride);

extern void modex_tile_copy_column(uint16_t dest_offset,
                                   const uint16_t __far *tile_offsets,
                                   uint16_t num_tiles,
                                   uint16_t dst_stride);

/* VRAM pointer */
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/* Tile cache offsets */
static uint16_t g_tile_offsets[NUM_TILES];

/* Scroll state */
static int16_t g_world_x = 0;
static int16_t g_world_y = 0;
static int16_t g_dx = 0;
static int16_t g_dy = 0;

/* Buffer tracking - same as VGA 16-color */
static int16_t g_first_col = 0;
static int16_t g_first_row = 0;
static uint8_t g_buf_col_0 = 0;
static uint16_t g_buf_pixel_row = 0;

/* ===== TILE DATA (same as VGA 16-color) ===== */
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

/* ===== MODE X INIT ===== */

static void modex_init(void)
{
    union REGS regs;
    uint16_t i;
    
    /* Start with Mode 13h */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Turn off Chain-4 */
    outp(VGA_SEQ_INDEX, 0x04);
    outp(VGA_SEQ_DATA, 0x06);
    
    /* Set 256-color shift mode in GC Mode register (bit 6 MUST be 1) */
    outp(VGA_GC_INDEX, 0x05);
    outp(VGA_GC_DATA, 0x40);    /* Write Mode 0 + bit 6 */
    
    /* GC Miscellaneous - map A000-BFFF, disable odd/even */
    outp(VGA_GC_INDEX, 0x06);
    outp(VGA_GC_DATA, 0x05);
    
    /* Turn off word mode in CRTC */
    outp(VGA_CRTC_INDEX, 0x14);
    outp(VGA_CRTC_DATA, 0x00);
    outp(VGA_CRTC_INDEX, 0x17);
    outp(VGA_CRTC_DATA, 0xE3);
    
    /* Set logical width - CRTC counts WORDS, so stride / 2 */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, LOGICAL_STRIDE / 2);  /* 168 / 2 = 84 */
    
    /* Clear all VRAM */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
    for (i = 0; i < 0x8000; i++) {
        g_vram[i] = 0;
    }
}

/*
 * Set up the standard 16-color EGA palette (same as Mode 0Dh).
 * Mode 13h has different default colors, so we need to match VGA 16-color.
 */
static void setup_palette(void)
{
    /* Standard EGA 16-color palette (RGB values 0-63) */
    static const uint8_t ega_palette[16][3] = {
        {  0,  0,  0 },  /*  0: Black */
        {  0,  0, 42 },  /*  1: Blue */
        {  0, 42,  0 },  /*  2: Green */
        {  0, 42, 42 },  /*  3: Cyan */
        { 42,  0,  0 },  /*  4: Red */
        { 42,  0, 42 },  /*  5: Magenta */
        { 42, 21,  0 },  /*  6: Brown */
        { 42, 42, 42 },  /*  7: Light Gray */
        { 21, 21, 21 },  /*  8: Dark Gray */
        { 21, 21, 63 },  /*  9: Light Blue */
        { 21, 63, 21 },  /* 10: Light Green */
        { 21, 63, 63 },  /* 11: Light Cyan */
        { 63, 21, 21 },  /* 12: Light Red */
        { 63, 21, 63 },  /* 13: Light Magenta */
        { 63, 63, 21 },  /* 14: Yellow */
        { 63, 63, 63 }   /* 15: White */
    };
    uint8_t i;
    
    outp(0x3C8, 0);  /* Start at color 0 */
    for (i = 0; i < 16; i++) {
        outp(0x3C9, ega_palette[i][0]);
        outp(0x3C9, ega_palette[i][1]);
        outp(0x3C9, ega_palette[i][2]);
    }
}

static void modex_shutdown(void)
{
    union REGS regs;
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
}

/* ===== VGA HELPERS ===== */

static void wait_vblank(void)
{
    while (inp(VGA_INPUT_STATUS) & 0x08);
    while (!(inp(VGA_INPUT_STATUS) & 0x08));
}

/* 
 * Set scroll registers - SAME as VGA 16-color retro_vga_set_scroll()
 * except pel_pan mask is 0x03 (4 pixels) instead of 0x07 (8 pixels)
 */
static void set_scroll_regs(uint16_t start_addr, uint8_t pel_pan)
{
    _disable();
    
    /* Write high byte first */
    outp(VGA_CRTC_INDEX, 0x0C);
    outp(VGA_CRTC_DATA, (uint8_t)(start_addr >> 8));
    
    /* Wait for horizontal retrace */
    while ((inp(VGA_INPUT_STATUS) & 0x01) != 0);
    while ((inp(VGA_INPUT_STATUS) & 0x01) == 0);
    
    /* Write low byte during hblank */
    outp(VGA_CRTC_INDEX, 0x0D);
    outp(VGA_CRTC_DATA, (uint8_t)(start_addr & 0xFF));
    
    /* Set pixel pan (AC 0x13) - Mode X: 0-3 */
    inp(VGA_INPUT_STATUS);
    outp(0x3C0, 0x13 | 0x20);
    outp(0x3C0, pel_pan & 0x03);
    
    _enable();
}

/* ===== TILE UPLOAD (Mode X format) ===== */

/*
 * Upload tile to VRAM cache in packed Mode X format.
 * Mode X tile: 16x16 pixels = 4 bytes/row × 16 rows = 64 bytes total
 * Stored in row-major order, plane interleaved at each address.
 */
static void upload_tile_to_cache(uint16_t offset, const uint8_t tile[16][16])
{
    uint16_t row, col;
    
    for (row = 0; row < 16; row++) {
        for (col = 0; col < 16; col++) {
            uint8_t plane = col & 3;
            uint16_t addr = offset + row * 4 + (col >> 2);
            
            /* Select plane */
            outp(VGA_SEQ_INDEX, 0x02);
            outp(VGA_SEQ_DATA, 1 << plane);
            
            g_vram[addr] = tile[row][col];
        }
    }
    
    /* Restore all planes */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
}

static void init_tile_cache(void)
{
    uint8_t i;
    uint16_t offset = TILE_CACHE_BASE;
    
    for (i = 0; i < NUM_TILES; i++) {
        g_tile_offsets[i] = offset;
        upload_tile_to_cache(offset, g_tile_data[i]);
        offset += 64;  /* 4 bytes/row × 16 rows */
    }
}

/* ===== MAP ===== */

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
            
        case 2:  /* Rows 16-23: Brick path with crates */
            if (col % 4 == 0) return 3;  /* Crate */
            if (row == 16 || row == 23) return 4;  /* Metal border */
            return 1;  /* Brick */
            
        case 3:  /* Rows 24-31: Lava field */
            if ((col + row) % 3 == 0) return 5;  /* Lava */
            return 0;  /* Grass */
            
        case 4:  /* Rows 32-39: Water crossing */
            if (row == 35 || row == 36) {
                return (col % 8 < 2) ? 4 : 2;  /* Metal bridge in water */
            }
            return 2;  /* Water */
            
        default: /* Rows 40+: Mixed terrain */
            if ((col % 6 < 2) || (row % 6 < 2)) return 1;
            return 0;
    }
}

/* ===== MIRRORING (same concept as VGA 16-color, but 4 bytes/col) ===== */

/*
 * Mirror one tile column (4 bytes) from primary to mirror region.
 * Primary: bytes 0-83 (columns 0-20)
 * Mirror:  bytes 84-167
 */
static void mirror_column_bytes(uint8_t buf_col, uint16_t vram_row)
{
    uint16_t row_offset = vram_row * LOGICAL_STRIDE;
    uint16_t src = row_offset + (uint16_t)buf_col * 4;
    uint16_t dst = src + 84;  /* Mirror offset = TILES_X * 4 = 84 */
    volatile uint8_t dummy;
    
    /* Copy 4 bytes (Write Mode 1 should already be set) */
    dummy = g_vram[src];     g_vram[dst] = dummy;
    dummy = g_vram[src + 1]; g_vram[dst + 1] = dummy;
    dummy = g_vram[src + 2]; g_vram[dst + 2] = dummy;
    dummy = g_vram[src + 3]; g_vram[dst + 3] = dummy;
}

/*
 * Mirror a column across all tile rows (TILES_Y * 16 pixel rows)
 */
static void mirror_column(uint8_t buf_col, uint16_t start_vram_row)
{
    int16_t r;
    
    /* Enable Write Mode 1 */
    outp(VGA_SEQ_INDEX, 0x02); outp(VGA_SEQ_DATA, 0x0F);
    outp(VGA_GC_INDEX, 0x05);  outp(VGA_GC_DATA, 0x41);
    
    for (r = 0; r < TILE_SIZE * TILES_Y; r++) {
        mirror_column_bytes(buf_col, start_vram_row + (uint16_t)r);
    }
    
    /* Restore Write Mode 0 */
    outp(VGA_GC_INDEX, 0x05); outp(VGA_GC_DATA, 0x40);
}

/*
 * Mirror one column for one tile height (16 pixel rows)
 */
static void mirror_column_tile_row(uint8_t buf_col, uint16_t start_vram_row)
{
    int16_t r;
    
    outp(VGA_SEQ_INDEX, 0x02); outp(VGA_SEQ_DATA, 0x0F);
    outp(VGA_GC_INDEX, 0x05);  outp(VGA_GC_DATA, 0x41);
    
    for (r = 0; r < TILE_SIZE; r++) {
        mirror_column_bytes(buf_col, start_vram_row + (uint16_t)r);
    }
    
    outp(VGA_GC_INDEX, 0x05); outp(VGA_GC_DATA, 0x40);
}

/*
 * Mirror a full row (84 bytes) - used during initial fill
 */
static void mirror_full_row(uint16_t vram_row)
{
    uint16_t row_offset = vram_row * LOGICAL_STRIDE;
    uint8_t i;
    volatile uint8_t dummy;
    
    for (i = 0; i < 84; i++) {
        dummy = g_vram[row_offset + i];
        g_vram[row_offset + 84 + i] = dummy;
    }
}

/* ===== TILE DRAWING ===== */

static void draw_column(int16_t world_col, uint8_t buf_col)
{
    uint16_t tile_offsets[TILES_Y];
    int16_t r;
    uint16_t dest;
    
    for (r = 0; r < TILES_Y; r++) {
        int16_t world_row = g_first_row + r;
        uint8_t tile_idx = get_map_tile(world_col, world_row);
        tile_offsets[r] = g_tile_offsets[tile_idx];
    }
    
    /* Mode X: 4 bytes per tile column */
    dest = g_buf_pixel_row * LOGICAL_STRIDE + (uint16_t)buf_col * 4;
    
    modex_tile_copy_column(dest, tile_offsets, TILES_Y, LOGICAL_STRIDE);
    mirror_column(buf_col, g_buf_pixel_row);
}

static void draw_row_at_vram(int16_t world_row, uint16_t vram_row)
{
    uint16_t tile_offsets[TILES_X];
    int16_t c, col;
    uint16_t dest;
    uint8_t buf_col;
    
    buf_col = g_buf_col_0;
    for (c = 0; c < TILES_X; c++) {
        int16_t world_col = g_first_col + c;
        uint8_t tile_idx = get_map_tile(world_col, world_row);
        tile_offsets[buf_col] = g_tile_offsets[tile_idx];
        buf_col++;
        if (buf_col >= TILES_X) buf_col = 0;
    }
    
    dest = vram_row * LOGICAL_STRIDE;
    modex_tile_copy_row(dest, tile_offsets, TILES_X, LOGICAL_STRIDE);
    
    for (col = 0; col < TILES_X; col++) {
        mirror_column_tile_row((uint8_t)col, vram_row);
    }
}

static void fill_buffer(int16_t start_col, int16_t start_row)
{
    int16_t r, pr;
    
    g_first_col = start_col;
    g_first_row = start_row;
    g_buf_col_0 = 0;
    g_buf_pixel_row = 0;
    
    for (r = 0; r < TILES_Y; r++) {
        uint16_t tile_offsets[TILES_X];
        uint16_t vram_row = (uint16_t)r * TILE_SIZE;
        uint16_t dest = vram_row * LOGICAL_STRIDE;
        int16_t c;
        
        for (c = 0; c < TILES_X; c++) {
            uint8_t tile_idx = get_map_tile(start_col + c, start_row + r);
            tile_offsets[c] = g_tile_offsets[tile_idx];
        }
        
        /* ASM blitter sets WM1 internally and restores WM0 at end */
        modex_tile_copy_row(dest, tile_offsets, TILES_X, LOGICAL_STRIDE);
        
        /* Re-enable Write Mode 1 for mirroring (blitter restored WM0) */
        outp(VGA_SEQ_INDEX, 0x02); outp(VGA_SEQ_DATA, 0x0F);
        outp(VGA_GC_INDEX, 0x05);  outp(VGA_GC_DATA, 0x41);
        
        /* Mirror all pixel rows of this tile row */
        for (pr = 0; pr < TILE_SIZE; pr++) {
            mirror_full_row(vram_row + (uint16_t)pr);
        }
    }
    
    /* Restore Write Mode 0 */
    outp(VGA_GC_INDEX, 0x05); outp(VGA_GC_DATA, 0x40);
}

/* ===== SCROLLING (same logic as VGA 16-color) ===== */

static void update_scroll(void)
{
    int16_t fine_x, fine_y;
    uint16_t new_vram_row;
    uint8_t old_buf_col;
    
    g_world_x += g_dx;
    g_world_y += g_dy;
    
    /* Bounds */
    if (g_world_x < 0) g_world_x = 0;
    if (g_world_y < 0) g_world_y = 0;
    if (g_world_x > (MAP_WIDTH - VISIBLE_TILES_X) * 16) {
        g_world_x = (MAP_WIDTH - VISIBLE_TILES_X) * 16;
    }
    if (g_world_y > (MAP_HEIGHT - VISIBLE_TILES_Y) * 16) {
        g_world_y = (MAP_HEIGHT - VISIBLE_TILES_Y) * 16;
    }
    
    /* Horizontal scrolling */
    fine_x = g_world_x - g_first_col * 16;
    
    while (fine_x >= 16) {
        old_buf_col = g_buf_col_0;
        g_first_col++;
        g_buf_col_0++;
        if (g_buf_col_0 >= TILES_X) g_buf_col_0 = 0;
        fine_x -= 16;
        draw_column(g_first_col + TILES_X - 1, old_buf_col);
    }
    
    while (fine_x < 0) {
        g_first_col--;
        if (g_buf_col_0 == 0) g_buf_col_0 = TILES_X - 1;
        else g_buf_col_0--;
        fine_x += 16;
        draw_column(g_first_col, g_buf_col_0);
    }
    
    /* Vertical scrolling */
    fine_y = g_world_y - g_first_row * 16;
    
    while (fine_y >= 16) {
        g_first_row++;
        g_buf_pixel_row += TILE_SIZE;
        fine_y -= 16;
        new_vram_row = g_buf_pixel_row + (uint16_t)(TILES_Y - 1) * TILE_SIZE;
        draw_row_at_vram(g_first_row + TILES_Y - 1, new_vram_row);
    }
    
    while (fine_y < 0) {
        g_first_row--;
        g_buf_pixel_row -= TILE_SIZE;
        fine_y += 16;
        draw_row_at_vram(g_first_row, g_buf_pixel_row);
    }
}

/*
 * Apply scroll - SAME as VGA 16-color except:
 * - 4 bytes per tile column (not 2)
 * - fine_x >> 2 (not >> 3)
 * - pel_pan 0-3 (not 0-7)
 */
static void apply_scroll(void)
{
    int16_t fine_x, fine_y;
    uint16_t buf_byte_x;
    uint16_t buf_pixel_row;
    uint16_t start_addr;
    uint8_t pel_pan;
    
    fine_x = g_world_x - g_first_col * 16;
    fine_y = g_world_y - g_first_row * 16;
    
    /* Mode X: 4 bytes per tile, 4 pixels per byte */
    buf_byte_x = (uint16_t)g_buf_col_0 * 4 + (uint16_t)(fine_x >> 2);
    pel_pan = (uint8_t)(fine_x & 3);
    
    /* Vertical: same as VGA 16-color */
    buf_pixel_row = g_buf_pixel_row + (uint16_t)fine_y;
    
    start_addr = buf_pixel_row * LOGICAL_STRIDE + buf_byte_x;
    
    set_scroll_regs(start_addr, pel_pan);
}

/* ===== MAIN ===== */

int main(void)
{
    int key;
    
    printf("Mode X Tile Demo\n");
    printf("WASD to scroll, ESC to exit\n");
    printf("Press any key to start...\n");
    getch();
    
    modex_init();
    setup_palette();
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
            if (key == 'x' || key == 'X') { g_dx = 0; g_dy = 0; }
        }
        
        update_scroll();
        wait_vblank();
        apply_scroll();
    }
    
    modex_shutdown();
    return 0;
}
