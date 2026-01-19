/*
 * Mode X Frame Demo - Clean Architecture Reference
 * 
 * Demonstrates the proper use of modex_frame subsystem for games
 * with scrolling backgrounds and sprites (when sprite support is added).
 * 
 * This is a simplified version of ruff_scroll.c using engine subsystems.
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdint.h>
#include "retro/modex_blit.h"

/* For now, inline the scroll logic until scroll subsystem is complete */

/* VGA Ports */
#define VGA_SEQ_INDEX     0x3C4
#define VGA_SEQ_DATA      0x3C5
#define VGA_GC_INDEX      0x3CE
#define VGA_GC_DATA       0x3CF
#define VGA_CRTC_INDEX    0x3D4
#define VGA_CRTC_DATA     0x3D5
#define VGA_AC_INDEX      0x3C0

/* Constants */
#define SCREEN_WIDTH     320
#define SCREEN_HEIGHT    200
#define TILE_SIZE        16
#define TILES_X          21      /* Circular buffer width */
#define PRIMARY_BYTES    84      /* 21 tiles × 4 bytes */
#define MAP_WIDTH        80
#define MAP_HEIGHT       20
#define TILE_CACHE       0xF000
#define TILE_STRIDE      64

/* Tile definitions */
#define T_SKY            0
#define T_GRASS_TOP      1
#define T_DIRT           2
#define NUM_TILES        3

/* Globals */
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/* Simple tilemap */
static uint8_t tilemap[MAP_HEIGHT][MAP_WIDTH];

/* ASM blitters from engine */
extern void modex_blit_tile(uint16_t dest, uint16_t src, uint16_t stride);
extern void modex_blit_column(uint16_t dest, const uint16_t __far *tile_offsets,
                              uint16_t num_tiles, uint16_t stride);
extern void modex_blit_row(uint16_t dest, const uint16_t __far *tile_offsets,
                           uint16_t num_tiles, uint16_t stride);

/*============================================================================
 * TILE DATA (simplified)
 *============================================================================*/

/* Sky tile - blue gradient */
static const uint8_t tile_sky[16][16] = {
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}
};

/* Grass top - green with grass blades */
static const uint8_t tile_grass[16][16] = {
    { 1, 2, 2, 1, 2, 1, 2, 2, 1, 2, 2, 1, 2, 1, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3}
};

/* Dirt tile - brown */
static const uint8_t tile_dirt[16][16] = {
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3}
};

static const uint8_t (*tiles[])[16] = {
    tile_sky,
    tile_grass,
    tile_dirt
};

/*============================================================================
 * MODE X INIT/SHUTDOWN
 *============================================================================*/

static void modex_init(void)
{
    union REGS regs;
    uint16_t i;
    
    /* Set mode 13h first */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Disable chain-4 (unlock Mode X) */
    outp(VGA_SEQ_INDEX, 0x04);
    outp(VGA_SEQ_DATA, 0x06);
    
    /* Set write mode 0 */
    outp(VGA_GC_INDEX, 0x05);
    outp(VGA_GC_DATA, 0x40);
    
    /* Memory map: A0000-BFFFF, disable odd/even */
    outp(VGA_GC_INDEX, 0x06);
    outp(VGA_GC_DATA, 0x05);
    
    /* CRTC: disable dword mode, enable byte mode */
    outp(VGA_CRTC_INDEX, 0x14);
    outp(VGA_CRTC_DATA, 0x00);
    outp(VGA_CRTC_INDEX, 0x17);
    outp(VGA_CRTC_DATA, 0xE3);
    
    /* Set stride for mirrored scroll buffer */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, MODEX_STRIDE_MIRRORED / 2);
    
    /* Clear VRAM */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
    for (i = 0; i < 0x8000; i++) {
        g_vram[i] = 0;
    }
}

static void modex_shutdown(void)
{
    union REGS regs;
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
}

/*============================================================================
 * HELPER FUNCTIONS
 *============================================================================*/

static void setup_palette(void)
{
    /* Simple 4-color palette */
    outp(0x3C8, 0);
    outp(0x3C9, 0);  outp(0x3C9, 0);  outp(0x3C9, 0);   /* 0: Black */
    outp(0x3C9, 20); outp(0x3C9, 35); outp(0x3C9, 55);  /* 1: Sky blue */
    outp(0x3C9, 18); outp(0x3C9, 45); outp(0x3C9, 12);  /* 2: Grass green */
    outp(0x3C9, 35); outp(0x3C9, 22); outp(0x3C9, 10);  /* 3: Brown dirt */
}

/* Upload tile to VRAM cache (planar format) */
static void upload_tile(uint16_t vram_offset, const uint8_t src[16][16])
{
    uint16_t row, col;
    
    for (row = 0; row < 16; row++) {
        for (col = 0; col < 16; col++) {
            uint8_t plane = col & 3;
            uint16_t byte_x = col >> 2;
            uint16_t addr = vram_offset + row * 4 + byte_x;
            
            outp(VGA_SEQ_INDEX, 0x02);
            outp(VGA_SEQ_DATA, 1 << plane);
            
            g_vram[addr] = src[row][col];
        }
    }
    
    /* Restore all planes enabled */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
}

/* Initialize tilemap with simple pattern */
static void init_tilemap(void)
{
    int x, y;
    
    for (y = 0; y < MAP_HEIGHT; y++) {
        for (x = 0; x < MAP_WIDTH; x++) {
            if (y < 14) {
                tilemap[y][x] = T_SKY;
            } else if (y == 14) {
                tilemap[y][x] = T_GRASS_TOP;
            } else {
                tilemap[y][x] = T_DIRT;
            }
        }
    }
}

/*============================================================================
 * SCROLL STATE
 *============================================================================*/

typedef struct {
    int16_t scroll_x;
    int16_t scroll_y;
    int16_t prev_tile_x;
    int16_t prev_right_tile;
    int16_t prev_tile_y;
    int16_t prev_bottom_tile;
    int16_t max_scroll_x;
    int16_t max_scroll_y;
} scroll_state_t;

static scroll_state_t g_scroll;

/*============================================================================
 * FRAME OPERATIONS (what modex_frame subsystem will do)
 *============================================================================*/

/* Wait for VBLANK */
static void wait_vblank(void)
{
    while ((inp(0x3DA) & 0x08) != 0);
    while ((inp(0x3DA) & 0x08) == 0);
}

/* Apply scroll registers (MUST be during VBLANK) */
static void scroll_apply(void)
{
    int buf_pixel_x = g_scroll.scroll_x % (TILES_X * 16);
    uint16_t byte_x = buf_pixel_x >> 2;
    uint8_t pel_pan = buf_pixel_x & 3;
    uint16_t start_addr = (g_scroll.scroll_y * MODEX_STRIDE_MIRRORED) + byte_x;
    
    /* CRTC Start Address */
    outp(VGA_CRTC_INDEX, 0x0C);
    outp(VGA_CRTC_DATA, start_addr >> 8);
    outp(VGA_CRTC_INDEX, 0x0D);
    outp(VGA_CRTC_DATA, start_addr & 0xFF);
    
    /* Pel panning (shift 0-3 pixels) */
    inp(0x3DA);
    outp(VGA_AC_INDEX, 0x33);
    outp(VGA_AC_INDEX, (pel_pan << 1));
}

/* Draw a column of tiles to both primary and mirror */
static void draw_column(int map_col, int buf_col)
{
    static uint16_t col_tile_offsets[MAP_HEIGHT];
    int y, top_tile, bottom_tile, num_tiles;
    uint16_t dest_primary, dest_mirror;
    
    top_tile = g_scroll.scroll_y >> 4;
    bottom_tile = (g_scroll.scroll_y + SCREEN_HEIGHT) >> 4;
    if (bottom_tile >= MAP_HEIGHT) bottom_tile = MAP_HEIGHT - 1;
    num_tiles = bottom_tile - top_tile + 1;
    
    for (y = 0; y < num_tiles; y++) {
        uint8_t tile_idx = tilemap[top_tile + y][map_col];
        col_tile_offsets[y] = TILE_CACHE + tile_idx * TILE_STRIDE;
    }
    
    dest_primary = buf_col * 4 + (top_tile * 16 * MODEX_STRIDE_MIRRORED);
    dest_mirror = dest_primary + PRIMARY_BYTES;
    
    modex_blit_column(dest_primary, col_tile_offsets, num_tiles, MODEX_STRIDE_MIRRORED);
    modex_blit_column(dest_mirror, col_tile_offsets, num_tiles, MODEX_STRIDE_MIRRORED);
}

/* Draw a row of tiles to both primary and mirror */
static void draw_row(int map_row)
{
    static uint16_t row_tile_offsets[TILES_X];
    int x, left_tile, right_tile, num_tiles;
    uint8_t buf_col;
    uint16_t dest_primary, dest_mirror;
    
    left_tile = g_scroll.scroll_x >> 4;
    right_tile = (g_scroll.scroll_x + SCREEN_WIDTH) >> 4;
    if (right_tile >= MAP_WIDTH) right_tile = MAP_WIDTH - 1;
    num_tiles = right_tile - left_tile + 1;
    
    for (x = 0; x < num_tiles; x++) {
        uint8_t tile_idx = tilemap[map_row][left_tile + x];
        row_tile_offsets[x] = TILE_CACHE + tile_idx * TILE_STRIDE;
    }
    
    buf_col = left_tile % TILES_X;
    dest_primary = buf_col * 4 + (map_row * 16 * MODEX_STRIDE_MIRRORED);
    dest_mirror = dest_primary + PRIMARY_BYTES;
    
    modex_blit_row(dest_primary, row_tile_offsets, num_tiles, MODEX_STRIDE_MIRRORED);
    modex_blit_row(dest_mirror, row_tile_offsets, num_tiles, MODEX_STRIDE_MIRRORED);
}

/* Stream new tiles based on scroll delta */
static void scroll_update(void)
{
    int tile_x = g_scroll.scroll_x >> 4;
    int tile_y = g_scroll.scroll_y >> 4;
    int right_tile = (g_scroll.scroll_x + SCREEN_WIDTH) >> 4;
    int bottom_tile = (g_scroll.scroll_y + SCREEN_HEIGHT) >> 4;
    
    /* Horizontal streaming */
    while (g_scroll.prev_right_tile < right_tile) {
        g_scroll.prev_right_tile++;
        if (g_scroll.prev_right_tile < MAP_WIDTH) {
            int buf_col = g_scroll.prev_right_tile % TILES_X;
            draw_column(g_scroll.prev_right_tile, buf_col);
        }
    }
    while (g_scroll.prev_tile_x > tile_x) {
        g_scroll.prev_tile_x--;
        if (g_scroll.prev_tile_x >= 0) {
            int buf_col = g_scroll.prev_tile_x % TILES_X;
            draw_column(g_scroll.prev_tile_x, buf_col);
        }
    }
    if (tile_x > g_scroll.prev_tile_x) g_scroll.prev_tile_x = tile_x;
    if (right_tile < g_scroll.prev_right_tile) g_scroll.prev_right_tile = right_tile;
    
    /* Vertical streaming */
    while (g_scroll.prev_bottom_tile < bottom_tile) {
        g_scroll.prev_bottom_tile++;
        if (g_scroll.prev_bottom_tile < MAP_HEIGHT) {
            draw_row(g_scroll.prev_bottom_tile);
        }
    }
    while (g_scroll.prev_tile_y > tile_y) {
        g_scroll.prev_tile_y--;
        if (g_scroll.prev_tile_y >= 0) {
            draw_row(g_scroll.prev_tile_y);
        }
    }
    if (tile_y > g_scroll.prev_tile_y) g_scroll.prev_tile_y = tile_y;
    if (bottom_tile < g_scroll.prev_bottom_tile) g_scroll.prev_bottom_tile = bottom_tile;
}

/*============================================================================
 * MAIN GAME LOOP
 *============================================================================*/

int main(void)
{
    int i, y;
    int key;
    int top_tile, bottom_tile;
    
    /* Initialize Mode X */
    modex_init();
    setup_palette();
    
    /* Initialize tilemap */
    init_tilemap();
    
    /* Upload tiles to VRAM cache */
    for (i = 0; i < NUM_TILES; i++) {
        upload_tile(TILE_CACHE + i * TILE_STRIDE, tiles[i]);
    }
    
    /* Initialize scroll state */
    g_scroll.scroll_x = 0;
    g_scroll.scroll_y = 0;
    g_scroll.prev_tile_x = 0;
    g_scroll.prev_right_tile = 20;
    g_scroll.prev_tile_y = 0;
    g_scroll.max_scroll_x = (MAP_WIDTH - 20) * 16;
    g_scroll.max_scroll_y = (MAP_HEIGHT * 16) - SCREEN_HEIGHT;
    
    /* Calculate initial visible range */
    top_tile = 0;
    bottom_tile = (SCREEN_HEIGHT) >> 4;
    if (bottom_tile >= MAP_HEIGHT) bottom_tile = MAP_HEIGHT - 1;
    g_scroll.prev_bottom_tile = bottom_tile;
    
    /* Draw initial visible area */
    for (y = top_tile; y <= bottom_tile; y++) {
        draw_row(y);
    }
    
    /* GAME LOOP */
    while (1) {
        /*
         * ================================================================
         * VBLANK CRITICAL SECTION
         * ================================================================
         */
        wait_vblank();
        
        /* 1. Apply scroll registers (MUST be first during VBLANK) */
        scroll_apply();
        
        /* 2. TODO: Restore sprite backgrounds (top→bottom) */
        /* 3. TODO: Save new sprite backgrounds (top→bottom) */
        /* 4. TODO: Draw sprites (top→bottom) */
        
        /*
         * ================================================================
         * GAME LOGIC (safe - not time critical)
         * ================================================================
         */
        
        /* Handle input */
        if (kbhit()) {
            key = getch();
            if (key == 27) break;  /* ESC */
            if (key == 0) {
                key = getch();
                switch (key) {
                    case 72: /* Up */
                        if (g_scroll.scroll_y > 0) g_scroll.scroll_y -= 2;
                        break;
                    case 80: /* Down */
                        if (g_scroll.scroll_y < g_scroll.max_scroll_y)
                            g_scroll.scroll_y += 2;
                        break;
                    case 75: /* Left */
                        if (g_scroll.scroll_x > 0) g_scroll.scroll_x -= 2;
                        break;
                    case 77: /* Right */
                        if (g_scroll.scroll_x < g_scroll.max_scroll_x)
                            g_scroll.scroll_x += 2;
                        break;
                }
            }
        }
        
        /* TODO: Update game logic (player, enemies, physics) */
        
        /*
         * ================================================================
         * TILE STREAMING (safe - new tiles are off-screen)
         * ================================================================
         */
        scroll_update();
        
        /* TODO: Sort sprites by Y for next frame */
    }
    
    modex_shutdown();
    return 0;
}
