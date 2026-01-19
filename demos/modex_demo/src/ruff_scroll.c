/*
 * Mode X Scrolling Demo - Ruff 'n' Tumble style platformer tiles
 * 
 * Demonstrates smooth hardware scrolling with colorful platformer tileset.
 * Now includes sprite rendering and proper keyboard handling!
 * 
 * SPRITE RENDERING MODES:
 * - ALIGNED mode (g_sprite_align_4px=1): X snapped to 4-pixel grid, ultra-fast
 *   Uses Write Mode 1 latch copy for backgrounds - all 4 planes at once!
 * - PRECISE mode (g_sprite_align_4px=0): Any X position, per-plane processing
 *   Slower but pixel-perfect positioning
 * 
 * Press SPACE during demo to toggle modes and compare performance.
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "retro/modex_sprite_blit.h"
#include "retro/keyboard.h"
#include "retro/viewport.h"
#include "retro/actor.h"
#include "retro/sprite_manager.h"

/* DEBUG MODE: Set to 1 to enable diagnostic output */
#define DEBUG_SCROLL 0

/* Sprite alignment mode:
 * 0 = Precise (any x position, per-plane copy)
 * 1 = Fast 4px aligned (x rounded to 4, uses Write Mode 1 latch copy)
 * Press SPACE during demo to toggle and compare performance!
 */
static uint8_t g_sprite_align_4px = 1;  /* Start in aligned mode */

/* VGA Ports */
#define VGA_SEQ_INDEX     0x3C4
#define VGA_SEQ_DATA      0x3C5
#define VGA_GC_INDEX      0x3CE
#define VGA_GC_DATA       0x3CF
#define VGA_CRTC_INDEX    0x3D4
#define VGA_CRTC_DATA     0x3D5

/* Screen constants */
#define SCREEN_WIDTH     320
#define SCREEN_HEIGHT    200
#define SCREEN_STRIDE    168     /* 84 primary + 84 mirror (for seamless wrap) */
#define TILE_SIZE        16
#define TILE_BYTES       4       /* 16 pixels / 4 planes */

/* Buffer geometry */
#define TILES_X          21      /* Visible + slack */
#define TILES_Y          14      /* Visible rows (13 visible + 1) */
#define BUFFER_TILES_Y   20      /* Tiles we draw in buffer (for vertical scroll) */
#define PRIMARY_BYTES    84      /* 21 tiles × 4 bytes */

/* Map dimensions (larger than screen for scrolling) */
#define MAP_WIDTH        80      /* 1280 pixels wide - real game level! */
#define MAP_HEIGHT       20      /* 320 pixels tall (screen is 200) */

/* VRAM Memory Layout for Mode X with stride 168:
 * 
 * Scroll buffer: 320 rows × 168 bytes = 53,760 bytes (0x0000 - 0xD1FF)
 * Safe area starts at: 0xD200
 *
 * We need:
 *   - Tile cache: 12 tiles × 64 bytes = 768 bytes
 *   - Sprite cache: 2 sprites × 320 bytes = 640 bytes  
 *   - BG scratch: 16 sprites × 256 bytes = 4096 bytes
 */
#define TILE_CACHE       0xF800  /* Top of VRAM - 12 tiles */
#define TILE_STRIDE      64      /* Bytes per cached tile */

/* Sprite cache - below tile cache */
#define SPRITE_CACHE     0xF400  /* Below tile cache */
#define SPRITE_STRIDE    320     /* Bytes per 16x16 sprite (interleaved mask) */

/* Background scratch area - MUST be above scroll buffer! 
 * Scroll buffer ends at 320 × 168 = 0xD200
 * Place scratch safely above that */
#define BG_SCRATCH       0xD400  /* Above scroll buffer, below sprite cache */

/* Tile indices */
#define T_SKY            0
#define T_CLOUD_L        1
#define T_CLOUD_M        2
#define T_CLOUD_R        3
#define T_GRASS_TOP      4
#define T_DIRT           5
#define T_METAL_TOP      6
#define T_METAL_MID      7
#define T_CRATE          8
#define T_BUSH           9
#define T_GRASS_SLOPE_L  10
#define T_GRASS_SLOPE_R  11
#define NUM_TILES        12

/* ASM tile blitters */
#pragma aux modex_blit_tile parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_column parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_row parm caller [] modify [ax bx cx dx si di es ds]
extern void modex_blit_tile(uint16_t dest, uint16_t src, uint16_t stride);
extern void modex_blit_column(uint16_t dest, const uint16_t __far *tile_offsets,
                              uint16_t num_tiles, uint16_t stride);
extern void modex_blit_row(uint16_t dest, const uint16_t __far *tile_offsets,
                           uint16_t num_tiles, uint16_t stride);

/* Full BG save/restore (self-contained, for reference) */
#pragma aux modex_save_bg_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_restore_bg_16x16 parm caller [] modify [ax bx cx dx si di es ds]
extern void modex_save_bg_16x16(uint16_t screen, uint16_t scratch,
                                 uint16_t stride, uint16_t x_offset);
extern void modex_restore_bg_16x16(uint16_t screen, uint16_t scratch,
                                    uint16_t stride, uint16_t x_offset);

/* Legacy general-purpose blitter (handles any x_offset) */
extern void modex_sprite_blit_fast(uint16_t dest, uint16_t src,
                                    uint16_t stride, uint16_t x_offset);

/* Note: All other sprite functions are declared in retro/modex_sprite_blit.h:
 *   - modex_set_write_mode_1() / modex_restore_write_mode_0()
 *   - modex_latch_save_4x16() / modex_latch_restore_4x16()
 *   - modex_sprite_blit_aligned()
 *   - modex_set_plane_read_write() / modex_restore_all_planes()
 *   - modex_save_bg_plane() / modex_restore_bg_plane()
 *   - modex_sprite_blit_plane()
 */

/* VRAM pointer */
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/*============================================================================
 * RUFF 'N' TUMBLE STYLE PALETTE (Extended with sprite colors)
 *============================================================================*/
static void setup_palette(void)
{
    /* Ruff 'n' Tumble inspired palette + sprite colors */
    static const uint8_t palette[32][3] = {
        {  0,  0,  0 },  /*  0: Black / Transparent */
        {  9, 20, 40 },  /*  1: Dark sky blue */
        { 20, 35, 55 },  /*  2: Sky blue */
        { 32, 48, 63 },  /*  3: Light sky / cloud highlight */
        { 10, 32,  8 },  /*  4: Dark grass green */
        { 18, 45, 12 },  /*  5: Grass green */
        { 28, 58, 20 },  /*  6: Light grass / highlight */
        { 22, 14,  6 },  /*  7: Dark brown (dirt) */
        { 35, 22, 10 },  /*  8: Brown (dirt) */
        { 48, 32, 16 },  /*  9: Light brown */
        { 20, 20, 24 },  /* 10: Dark metal gray */
        { 32, 32, 38 },  /* 11: Metal gray */
        { 48, 48, 54 },  /* 12: Light metal / highlight */
        { 63, 63, 63 },  /* 13: White (cloud, shine) */
        { 50, 35, 10 },  /* 14: Crate wood */
        { 63, 50, 20 },  /* 15: Crate highlight */
        /* Sprite colors (16-31) - Ruff character colors */
        { 45,  8,  8 },  /* 16: Dark red (hero body) */
        { 63, 16, 16 },  /* 17: Red (hero body main) */
        { 63, 32, 32 },  /* 18: Light red (highlights) */
        { 48, 40, 32 },  /* 19: Skin tone */
        { 56, 48, 40 },  /* 20: Skin highlight */
        { 16, 16, 16 },  /* 21: Dark outline */
        { 32, 24,  8 },  /* 22: Dark yellow (hair) */
        { 56, 48, 16 },  /* 23: Yellow (hair) */
        { 63, 56, 32 },  /* 24: Light yellow (hair highlight) */
        {  8,  8, 48 },  /* 25: Dark blue (pants) */
        { 16, 16, 56 },  /* 26: Blue (pants) */
        { 32, 32, 63 },  /* 27: Light blue (pants highlight) */
        {  8, 32,  8 },  /* 28: Boot dark */
        { 16, 40, 16 },  /* 29: Boot main */
        { 63, 48, 16 },  /* 30: Gold/buckle */
        { 24, 24, 24 }   /* 31: Medium gray */
    };
    uint8_t i;
    
    outp(0x3C8, 0);
    for (i = 0; i < 32; i++) {
        outp(0x3C9, palette[i][0]);
        outp(0x3C9, palette[i][1]);
        outp(0x3C9, palette[i][2]);
    }
}

/*============================================================================
 * TILE GRAPHICS - 16x16 pixels each
 *============================================================================*/

/* Sky - gradient blue */
static const uint8_t tile_sky[16][16] = {
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    { 1, 1, 2, 1, 1, 1, 2, 1, 1, 1, 1, 2, 1, 1, 1, 1},
    { 1, 2, 2, 2, 1, 2, 2, 2, 1, 1, 2, 2, 2, 1, 1, 1},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2}
};

/* Cloud left */
static const uint8_t tile_cloud_l[16][16] = {
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3,13,13,13,13,13},
    { 2, 2, 2, 2, 2, 2, 2, 3, 3,13,13,13,13,13,13,13},
    { 2, 2, 2, 2, 2, 2, 3,13,13,13,13,13,13,13,13,13},
    { 2, 2, 2, 2, 2, 3,13,13,13,13,13,13,13,13,13,13},
    { 2, 2, 2, 2, 3,13,13,13,13,13,13,13,13,13,13,13},
    { 2, 2, 2, 3,13,13,13,13,13,13,13,13,13,13,13,13},
    { 2, 2, 2, 3,13,13,13,13,13,13,13,13,13,13,13,13},
    { 2, 2, 2, 3, 3,13,13,13,13,13,13,13,13,13,13,13},
    { 2, 2, 2, 2, 3, 3,13,13,13,13,13,13,13,13,13,13},
    { 2, 2, 2, 2, 2, 3, 3, 3,13,13,13,13,13,13,13,13},
    { 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3,13,13,13,13,13},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2}
};

/* Cloud middle */
static const uint8_t tile_cloud_m[16][16] = {
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    {13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13},
    {13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13},
    {13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13},
    {13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13},
    {13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13},
    {13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13},
    {13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13},
    {13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13},
    {13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13},
    {13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13},
    {13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13},
    { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2}
};

/* Cloud right */
static const uint8_t tile_cloud_r[16][16] = {
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 3, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    {13,13,13,13,13, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    {13,13,13,13,13,13,13, 3, 3, 2, 2, 2, 2, 2, 2, 2},
    {13,13,13,13,13,13,13,13, 3, 3, 2, 2, 2, 2, 2, 2},
    {13,13,13,13,13,13,13,13,13, 3, 3, 2, 2, 2, 2, 2},
    {13,13,13,13,13,13,13,13,13,13, 3, 3, 2, 2, 2, 2},
    {13,13,13,13,13,13,13,13,13,13,13, 3, 2, 2, 2, 2},
    {13,13,13,13,13,13,13,13,13,13,13, 3, 2, 2, 2, 2},
    {13,13,13,13,13,13,13,13,13,13, 3, 3, 2, 2, 2, 2},
    {13,13,13,13,13,13,13,13,13, 3, 3, 2, 2, 2, 2, 2},
    {13,13,13,13,13,13,13,13, 3, 3, 2, 2, 2, 2, 2, 2},
    {13,13,13,13, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2},
    { 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2}
};

/* Grass top - lush green with grass blades */
static const uint8_t tile_grass_top[16][16] = {
    { 2, 6, 5, 2, 6, 2, 5, 6, 2, 6, 5, 2, 6, 2, 5, 6},
    { 6, 5, 6, 5, 6, 5, 6, 5, 6, 5, 6, 5, 6, 5, 6, 5},
    { 5, 6, 5, 6, 5, 6, 5, 6, 5, 6, 5, 6, 5, 6, 5, 6},
    { 6, 5, 6, 5, 5, 5, 6, 5, 6, 5, 5, 5, 6, 5, 6, 5},
    { 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5},
    { 8, 5, 5, 8, 5, 5, 5, 8, 8, 5, 5, 8, 5, 5, 5, 8},
    { 8, 8, 8, 8, 5, 8, 8, 8, 8, 8, 8, 8, 5, 8, 8, 8},
    { 8, 7, 8, 8, 8, 8, 7, 8, 8, 7, 8, 8, 8, 8, 7, 8},
    { 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7},
    { 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8},
    { 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7},
    { 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8},
    { 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7},
    { 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8},
    { 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7},
    { 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8}
};

/* Dirt/earth */
static const uint8_t tile_dirt[16][16] = {
    { 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8},
    { 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7},
    { 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8},
    { 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7},
    { 8, 7, 9, 9, 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8},
    { 7, 8, 9, 9, 8, 7, 8, 7, 7, 9, 9, 8, 8, 7, 8, 7},
    { 8, 7, 8, 7, 7, 8, 7, 8, 8, 9, 9, 7, 7, 8, 7, 8},
    { 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7},
    { 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8},
    { 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7},
    { 8, 9, 9, 7, 7, 8, 7, 8, 8, 7, 8, 9, 9, 8, 7, 8},
    { 7, 9, 9, 8, 8, 7, 8, 7, 7, 8, 7, 9, 9, 7, 8, 7},
    { 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8},
    { 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7},
    { 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8},
    { 7, 8, 7, 8, 8, 7, 8, 7, 7, 8, 7, 8, 8, 7, 8, 7}
};

/* Metal platform top - industrial look */
static const uint8_t tile_metal_top[16][16] = {
    {12,12,12,12,12,12,12,12,12,12,12,12,12,12,12,12},
    {13,12,11,11,11,11,11,11,11,11,11,11,11,11,12,10},
    {12,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {10,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {10,10,10,10,10,10,10,10,10,10,10,10,10,10,10,10}
};

/* Metal middle */
static const uint8_t tile_metal_mid[16][16] = {
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,10,10,11,11,10,10,11,11,10,10,11,11,10,10},
    {11,11,11,11,11,11,11,11,11,11,11,11,11,11,11,10}
};

/* Crate */
static const uint8_t tile_crate[16][16] = {
    { 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7},
    { 7,15,14,14,14,14,14,14,14,14,14,14,14,14, 7, 7},
    { 7,14,15,14,14,14,14,14,14,14,14,14,14, 7,14, 7},
    { 7,14,14,15,14,14,14,14,14,14,14,14, 7,14,14, 7},
    { 7,14,14,14,15,14,14,14,14,14,14, 7,14,14,14, 7},
    { 7,14,14,14,14,15,14,14,14,14, 7,14,14,14,14, 7},
    { 7,14,14,14,14,14,15,14,14, 7,14,14,14,14,14, 7},
    { 7,14,14,14,14,14,14,15, 7,14,14,14,14,14,14, 7},
    { 7,14,14,14,14,14,14, 7,15,14,14,14,14,14,14, 7},
    { 7,14,14,14,14,14, 7,14,14,15,14,14,14,14,14, 7},
    { 7,14,14,14,14, 7,14,14,14,14,15,14,14,14,14, 7},
    { 7,14,14,14, 7,14,14,14,14,14,14,15,14,14,14, 7},
    { 7,14,14, 7,14,14,14,14,14,14,14,14,15,14,14, 7},
    { 7,14, 7,14,14,14,14,14,14,14,14,14,14,15,14, 7},
    { 7, 7,14,14,14,14,14,14,14,14,14,14,14,14, 7, 7},
    { 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7}
};

/* Bush/shrub */
static const uint8_t tile_bush[16][16] = {
    { 2, 2, 2, 2, 2, 2, 5, 6, 6, 5, 2, 2, 2, 2, 2, 2},
    { 2, 2, 2, 2, 5, 6, 5, 6, 6, 5, 6, 5, 2, 2, 2, 2},
    { 2, 2, 2, 5, 6, 5, 6, 5, 5, 6, 5, 6, 5, 2, 2, 2},
    { 2, 2, 5, 6, 5, 6, 5, 6, 6, 5, 6, 5, 6, 5, 2, 2},
    { 2, 5, 6, 5, 6, 4, 5, 4, 4, 5, 4, 6, 5, 6, 5, 2},
    { 5, 6, 5, 6, 4, 5, 4, 5, 5, 4, 5, 4, 6, 5, 6, 5},
    { 6, 5, 6, 4, 5, 4, 5, 4, 4, 5, 4, 5, 4, 6, 5, 6},
    { 5, 6, 4, 5, 4, 5, 4, 5, 5, 4, 5, 4, 5, 4, 6, 5},
    { 6, 5, 4, 4, 5, 4, 5, 4, 4, 5, 4, 5, 4, 4, 5, 6},
    { 5, 4, 5, 4, 4, 5, 4, 5, 5, 4, 5, 4, 4, 5, 4, 5},
    { 6, 5, 4, 5, 4, 4, 5, 4, 4, 5, 4, 4, 5, 4, 5, 6},
    { 2, 6, 5, 4, 5, 4, 4, 5, 5, 4, 4, 5, 4, 5, 6, 2},
    { 2, 2, 6, 5, 4, 5, 4, 4, 4, 4, 5, 4, 5, 6, 2, 2},
    { 2, 2, 2, 6, 5, 4, 5, 4, 4, 5, 4, 5, 6, 2, 2, 2},
    { 2, 2, 2, 2, 6, 5, 4, 5, 5, 4, 5, 6, 2, 2, 2, 2},
    { 2, 2, 2, 2, 2, 6, 5, 4, 4, 5, 6, 2, 2, 2, 2, 2}
};

/* Grass slope left */
static const uint8_t tile_grass_slope_l[16][16] = {
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 6},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 6, 5},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 6, 5, 6},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 6, 5, 6, 5},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 6, 5, 6, 5, 8},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 6, 5, 6, 5, 8, 8},
    { 2, 2, 2, 2, 2, 2, 2, 2, 2, 6, 5, 6, 5, 8, 8, 7},
    { 2, 2, 2, 2, 2, 2, 2, 2, 6, 5, 6, 5, 8, 8, 7, 8},
    { 2, 2, 2, 2, 2, 2, 2, 6, 5, 6, 5, 8, 8, 7, 8, 7},
    { 2, 2, 2, 2, 2, 2, 6, 5, 6, 5, 8, 8, 7, 8, 7, 8},
    { 2, 2, 2, 2, 2, 6, 5, 6, 5, 8, 8, 7, 8, 7, 8, 7},
    { 2, 2, 2, 2, 6, 5, 6, 5, 8, 8, 7, 8, 7, 8, 7, 8},
    { 2, 2, 2, 6, 5, 6, 5, 8, 8, 7, 8, 7, 8, 7, 8, 7},
    { 2, 2, 6, 5, 6, 5, 8, 8, 7, 8, 7, 8, 7, 8, 7, 8},
    { 2, 6, 5, 6, 5, 8, 8, 7, 8, 7, 8, 7, 8, 7, 8, 7},
    { 6, 5, 6, 5, 8, 8, 7, 8, 7, 8, 7, 8, 7, 8, 7, 8}
};

/* Grass slope right */
static const uint8_t tile_grass_slope_r[16][16] = {
    { 6, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 5, 6, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 6, 5, 6, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 5, 6, 5, 6, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 8, 5, 6, 5, 6, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 8, 8, 5, 6, 5, 6, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 7, 8, 8, 5, 6, 5, 6, 2, 2, 2, 2, 2, 2, 2, 2, 2},
    { 8, 7, 8, 8, 5, 6, 5, 6, 2, 2, 2, 2, 2, 2, 2, 2},
    { 7, 8, 7, 8, 8, 5, 6, 5, 6, 2, 2, 2, 2, 2, 2, 2},
    { 8, 7, 8, 7, 8, 8, 5, 6, 5, 6, 2, 2, 2, 2, 2, 2},
    { 7, 8, 7, 8, 7, 8, 8, 5, 6, 5, 6, 2, 2, 2, 2, 2},
    { 8, 7, 8, 7, 8, 7, 8, 8, 5, 6, 5, 6, 2, 2, 2, 2},
    { 7, 8, 7, 8, 7, 8, 7, 8, 8, 5, 6, 5, 6, 2, 2, 2},
    { 8, 7, 8, 7, 8, 7, 8, 7, 8, 8, 5, 6, 5, 6, 2, 2},
    { 7, 8, 7, 8, 7, 8, 7, 8, 7, 8, 8, 5, 6, 5, 6, 2},
    { 8, 7, 8, 7, 8, 7, 8, 7, 8, 7, 8, 8, 5, 6, 5, 6}
};

/* Tile lookup table */
static const uint8_t (*tiles[NUM_TILES])[16] = {
    tile_sky,
    tile_cloud_l,
    tile_cloud_m,
    tile_cloud_r,
    tile_grass_top,
    tile_dirt,
    tile_metal_top,
    tile_metal_mid,
    tile_crate,
    tile_bush,
    tile_grass_slope_l,
    tile_grass_slope_r
};

/*============================================================================
 * PLAYER SPRITE - 16x16 pixel Ruff-style character
 * Colors: 0=transparent, 16-30=sprite palette
 *============================================================================*/
static const uint8_t sprite_player[16][16] = {
    { 0, 0, 0, 0, 0,22,23,23,23,23,22, 0, 0, 0, 0, 0},  /* Hair top */
    { 0, 0, 0, 0,22,23,24,24,24,24,23,22, 0, 0, 0, 0},
    { 0, 0, 0,22,23,24,23,23,23,23,24,23,22, 0, 0, 0},
    { 0, 0, 0,21,19,19,19,19,19,19,19,19,21, 0, 0, 0},  /* Face */
    { 0, 0, 0,21,19,21,19,20,20,19,21,19,21, 0, 0, 0},  /* Eyes */
    { 0, 0, 0,21,19,19,19,19,19,19,19,19,21, 0, 0, 0},
    { 0, 0, 0, 0,21,19,19,17,17,19,19,21, 0, 0, 0, 0},  /* Mouth (red) */
    { 0, 0, 0,16,17,17,17,17,17,17,17,17,16, 0, 0, 0},  /* Body red */
    { 0, 0,16,17,18,17,17,17,17,17,17,18,17,16, 0, 0},
    { 0, 0,16,17,17,18,17,30,30,17,18,17,17,16, 0, 0},  /* Belt buckle */
    { 0, 0,21,25,26,26,26,26,26,26,26,26,25,21, 0, 0},  /* Pants blue */
    { 0, 0, 0,25,26,27,26,26,26,26,27,26,25, 0, 0, 0},
    { 0, 0, 0,25,26,26,26,21,21,26,26,26,25, 0, 0, 0},  /* Legs split */
    { 0, 0,21,25,26,26,21, 0, 0,21,26,26,25,21, 0, 0},
    { 0, 0,28,29,29,21, 0, 0, 0, 0,21,29,29,28, 0, 0},  /* Boots green */
    { 0,28,29,29,29,28, 0, 0, 0, 0,28,29,29,29,28, 0}
};

/* Additional test sprites for stress testing */
static const uint8_t sprite_coin[16][16] = {
    { 0, 0, 0, 0, 0,30,30,30,30,30,30, 0, 0, 0, 0, 0},
    { 0, 0, 0, 0,30,24,24,24,24,24,24,30, 0, 0, 0, 0},
    { 0, 0, 0,30,24,23,24,24,24,24,23,24,30, 0, 0, 0},
    { 0, 0,30,24,23,24,24,24,24,24,24,23,24,30, 0, 0},
    { 0,30,24,24,24,24,22,22,22,22,24,24,24,24,30, 0},
    {30,24,24,24,24,22,24,24,24,24,22,24,24,24,24,30},
    {30,24,24,24,22,24,24,24,24,24,24,22,24,24,24,30},
    {30,24,24,24,22,24,24,24,24,24,24,22,24,24,24,30},
    {30,24,24,24,22,24,24,24,24,24,24,22,24,24,24,30},
    {30,24,24,24,22,24,24,24,24,24,24,22,24,24,24,30},
    {30,24,24,24,24,22,24,24,24,24,22,24,24,24,24,30},
    { 0,30,24,24,24,24,22,22,22,22,24,24,24,24,30, 0},
    { 0, 0,30,24,23,24,24,24,24,24,24,23,24,30, 0, 0},
    { 0, 0, 0,30,24,23,24,24,24,24,23,24,30, 0, 0, 0},
    { 0, 0, 0, 0,30,24,24,24,24,24,24,30, 0, 0, 0, 0},
    { 0, 0, 0, 0, 0,30,30,30,30,30,30, 0, 0, 0, 0, 0}
};

/*============================================================================
 * PLATFORMER MAP - 80 tiles wide × 20 tiles tall (1280 × 320 pixels)
 * 
 * ZONE TEST MAP - 4 distinct zones to verify tile streaming:
 *   Zone A (cols 0-19):   Sky/grass - sparse platforms
 *   Zone B (cols 20-39):  Metal zone - dense metal platforms
 *   Zone C (cols 40-59):  Crate zone - many crates on platforms
 *   Zone D (cols 60-79):  Final zone - mixed with bushes
 *
 * Each zone has a clearly different visual pattern so you can tell
 * exactly where you are and verify tiles aren't repeating circularly.
 *============================================================================*/
static const uint8_t tilemap[MAP_HEIGHT][MAP_WIDTH] = {
    /* Row 0 - Upper sky - Zone markers via clouds */
    /* A: single cloud | B: double cloud | C: triple cloud | D: no cloud */
    {0,0,1,2,3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 1,2,2,3,0,0,1,2,2,3,0,0,0,0,0,0,0,0,0,0, 1,2,3,1,2,3,1,2,3,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    /* Row 1 */
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    /* Row 2 - Zone A: One platform | B: Two platforms | C: Stair | D: Tall tower */
    {0,0,0,0,0,0,0,0,6,6,6,0,0,0,0,0,0,0,0,0, 0,0,6,6,0,0,0,0,0,0,0,0,6,6,0,0,0,0,0,0, 0,0,0,6,6,0,0,0,0,0,0,0,0,0,6,6,0,0,0,0, 0,0,0,0,0,0,6,6,6,6,6,6,6,6,0,0,0,0,0,0},
    /* Row 3 */
    {0,0,0,0,0,0,0,0,7,7,7,0,0,0,0,0,0,0,0,0, 0,0,7,7,0,0,0,0,0,0,0,0,7,7,0,0,0,0,0,0, 0,0,0,7,7,0,0,0,0,0,0,0,0,6,7,7,0,0,0,0, 0,0,0,0,0,0,7,7,7,7,7,7,7,7,0,0,0,0,0,0},
    /* Row 4 - Distinctive zone patterns */
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,6,6,6,6,6,6,6,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,7,7,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    /* Row 5 */
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,7,7,7,7,7,7,7,0,0,0,6,6,6,6,6,6,0,0,0, 8,8,8,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,9,0,0,0,0,0,0,9,0,0,0,0,9,0,0,0},
    /* Row 6 */
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,7,7,7,7,7,7,0,0,0, 0,0,0,8,8,8,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    /* Row 7 - Zone identifiers: A=sparse | B=metal runs | C=crate stairs | D=bushes */
    {0,0,0,6,6,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,0,0,0,0, 0,0,0,0,0,8,8,8,0,0,0,0,0,0,0,0,0,0,0,0, 6,6,0,0,9,0,0,0,0,0,0,9,0,0,9,6,6,0,0,0},
    /* Row 8 */
    {0,0,0,7,7,0,0,0,0,0,0,0,0,6,6,0,0,0,0,0, 7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,0,0,0,0, 0,0,0,0,0,0,0,8,8,8,0,0,0,0,0,0,0,0,0,0, 7,7,0,0,0,0,0,0,0,0,0,0,0,0,0,7,7,0,0,0},
    /* Row 9 */
    {0,0,0,0,0,0,0,0,0,0,0,0,0,7,7,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,6,6,0,0, 0,0,0,0,0,0,0,0,0,8,8,8,0,0,0,0,0,0,0,0, 0,0,0,6,6,6,6,6,6,6,0,0,0,0,0,0,0,0,0,0},
    /* Row 10 */
    {0,0,0,0,0,0,0,0,0,6,6,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,7,7,0,0, 0,0,0,0,0,0,0,0,0,0,0,8,8,8,0,0,0,0,0,0, 0,0,0,7,7,7,7,7,7,7,0,0,0,0,0,0,0,0,0,0},
    /* Row 11 */
    {0,0,0,0,0,0,0,0,0,7,7,0,0,0,0,0,0,6,6,0, 0,0,6,6,6,0,0,0,0,0,0,0,0,0,0,0,0,0,6,6, 8,8,0,0,0,0,0,0,0,0,0,0,0,8,8,8,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,6,6,6,0,0,9,0,0},
    /* Row 12 */
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,7,7,0, 0,0,7,7,7,0,0,6,6,6,6,0,0,0,0,0,0,0,7,7, 0,0,8,8,0,0,0,0,0,0,0,0,0,0,0,8,8,8,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,7,7,7,0,0,0,0,0},
    /* Row 13 */
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,7,7,7,7,0,0,6,6,6,0,0,0,0, 0,0,0,0,8,8,0,0,0,0,0,0,0,0,0,0,0,8,8,8, 0,0,0,0,0,0,0,0,9,0,0,0,0,0,0,0,0,0,0,0},
    /* Row 14 */
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,7,7,7,0,0,0,0, 0,0,0,0,0,0,8,8,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    /* Row 15 - Ground: A=gaps | B=solid metal | C=platforms | D=full grass */
    {0,0,0,0,10,4,4,4,4,4,11,0,0,10,4,4,4,4,11,0, 4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4, 10,4,4,4,11,0,0,10,4,4,4,11,0,0,10,4,4,4,11,0, 4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4},
    /* Row 16 */
    {0,0,0,0,0,5,5,5,5,5,0,0,0,0,5,5,5,5,0,0, 5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5, 0,5,5,5,0,0,0,0,5,5,5,0,0,0,0,5,5,5,0,0, 5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5},
    /* Row 17 */
    {4,4,4,4,4,5,5,5,5,5,4,4,4,4,5,5,5,5,4,4, 5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5, 4,5,5,5,4,4,4,4,5,5,5,4,4,4,4,5,5,5,4,4, 5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5},
    /* Row 18 - underground */
    {5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5, 5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5, 5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5, 5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5},
    /* Row 19 - deep underground */
    {5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5, 5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5, 5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5, 5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5}
};

/*============================================================================
 * VGA FUNCTIONS
 *============================================================================*/

static void wait_vblank(void)
{
    while (inp(0x3DA) & 0x08);   /* Wait until NOT in vblank */
    while (!(inp(0x3DA) & 0x08)); /* Wait until IN vblank */
}

/* Debug: store last values for comparison */
static uint16_t g_last_start_addr = 0xFFFF;
static uint8_t g_last_pel_pan = 0xFF;
static int g_scroll_x_debug = 0;

static void set_scroll(uint16_t start_addr, uint8_t pel_pan)
{
    /* Write start address high byte */
    outp(VGA_CRTC_INDEX, 0x0C);
    outp(VGA_CRTC_DATA, start_addr >> 8);
    
    /* Write start address low byte */
    outp(VGA_CRTC_INDEX, 0x0D);
    outp(VGA_CRTC_DATA, start_addr & 0xFF);
    
    /* Mode X pel pan: AC index 0x13 with bit 5 set (0x20) to keep palette enabled */
    inp(0x3DA);                 /* Reset AC flip-flop */
    outp(0x3C0, 0x33);          /* 0x13 | 0x20 */
    outp(0x3C0, pel_pan & 0x03);
    
    g_last_start_addr = start_addr;
    g_last_pel_pan = pel_pan & 0x03;
}

static void modex_init(void)
{
    union REGS regs;
    uint16_t i;
    
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    outp(VGA_SEQ_INDEX, 0x04);
    outp(VGA_SEQ_DATA, 0x06);
    
    outp(VGA_GC_INDEX, 0x05);
    outp(VGA_GC_DATA, 0x40);
    
    outp(VGA_GC_INDEX, 0x06);
    outp(VGA_GC_DATA, 0x05);
    
    outp(VGA_CRTC_INDEX, 0x14);
    outp(VGA_CRTC_DATA, 0x00);
    outp(VGA_CRTC_INDEX, 0x17);
    outp(VGA_CRTC_DATA, 0xE3);
    
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, SCREEN_STRIDE / 2);
    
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

/* Debug: plot a pixel at fixed screen address (doesn't scroll with viewport) */
static void debug_plot(uint16_t addr, uint8_t color)
{
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);  /* All planes */
    outp(VGA_GC_INDEX, 0x05);
    outp(VGA_GC_DATA, 0x02);   /* Write mode 2 (color fill) */
    outp(VGA_GC_INDEX, 0x08);
    outp(VGA_GC_DATA, 0xFF);   /* All bits */
    
    (void)g_vram[addr];        /* Load latches */
    g_vram[addr] = color;
    
    /* Restore write mode 0 */
    outp(VGA_GC_INDEX, 0x05);
    outp(VGA_GC_DATA, 0x00);
}

static void upload_tile(uint16_t cache_offset, const uint8_t tile[16][16])
{
    uint16_t row, col;
    
    for (row = 0; row < 16; row++) {
        for (col = 0; col < 16; col++) {
            uint8_t plane = col & 3;
            uint16_t byte_x = col >> 2;
            uint16_t addr = cache_offset + row * 4 + byte_x;
            
            outp(VGA_SEQ_INDEX, 0x02);
            outp(VGA_SEQ_DATA, 1 << plane);
            
            g_vram[addr] = tile[row][col];
        }
    }
    
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
}

/*============================================================================
 * PHASED SPRITE UPDATE FUNCTIONS
 * 
 * To minimize visual artifacts during updates, we separate operations into
 * three phases that run across ALL dirty sprites:
 *   Phase 1: RESTORE all old backgrounds (clears screen to clean tiles)
 *   Phase 2: SAVE all new backgrounds  
 *   Phase 3: BLIT all sprites
 *
 * Each phase processes all 4 planes before moving to next phase.
 * This minimizes the time any sprite is in a partial state.
 * 
 * SCRATCH BUFFER LAYOUT (VRAM is planar):
 *   Each plane stores: 5 bytes × 16 rows = 80 bytes
 *   Address calculation: scratch + row * 5 + col
 *   Plane selection via Map Mask (write) / GC Read Map (read)
 *============================================================================*/
#define SCRATCH_COLS 5  /* Always 5 columns for consistent layout */
#define SCRATCH_ROW_STRIDE 5  /* 5 bytes per row in scratch */
#define MAX_SPRITES 16  /* Forward declare for pending_updates array */

/* Temporary storage for pending sprite updates */
/* NOTE: This struct layout must match the ASM SPRITE_UPDATE_SIZE and offsets! */
typedef struct sprite_update_s {
    uint16_t old_screen;        /* offset 0 */
    uint16_t new_screen;        /* offset 2 */
    uint16_t scratch;           /* offset 4 */
    uint16_t sprite_src;        /* offset 6 */
    uint8_t  new_x_offset;      /* offset 8 */
    uint8_t  has_old;           /* offset 9 */
    uint8_t  needs_restore_only;/* offset 10 */
    uint8_t  _pad[2];           /* Pad to 13 bytes to match ASM SPRITE_UPDATE_SIZE */
} sprite_update_t;

static sprite_update_t pending_updates[MAX_SPRITES];
static uint8_t num_pending;

/*============================================================================
 * PHASE 1: RESTORE - Restore all old backgrounds
 * Does all planes for all sprites, clearing old sprite positions
 *============================================================================*/
static void phase_restore_all(uint16_t stride)
{
    uint8_t plane, i;
    uint16_t row, col;
    
    for (plane = 0; plane < 4; plane++) {
        /* Set READ plane for scratch, WRITE plane for screen */
        outp(VGA_GC_INDEX, 0x04);
        outp(VGA_GC_DATA, plane);
        outp(VGA_SEQ_INDEX, 0x02);
        outp(VGA_SEQ_DATA, 1 << plane);
        
        for (i = 0; i < num_pending; i++) {
            if (pending_updates[i].has_old) {
                uint16_t screen_row = pending_updates[i].old_screen;
                uint16_t scratch_row = pending_updates[i].scratch;
                
                for (row = 0; row < 16; row++) {
                    for (col = 0; col < SCRATCH_COLS; col++) {
                        g_vram[screen_row + col] = g_vram[scratch_row + col];
                    }
                    screen_row += stride;
                    scratch_row += SCRATCH_ROW_STRIDE;
                }
            }
        }
    }
}

/*============================================================================
 * PHASE 2: SAVE - Save all new backgrounds
 * Does all planes for all sprites that need redrawing
 *============================================================================*/
static void phase_save_all(uint16_t stride)
{
    uint8_t plane, i;
    uint16_t row, col;
    
    for (plane = 0; plane < 4; plane++) {
        /* Set READ plane for screen, WRITE plane for scratch */
        outp(VGA_GC_INDEX, 0x04);
        outp(VGA_GC_DATA, plane);
        outp(VGA_SEQ_INDEX, 0x02);
        outp(VGA_SEQ_DATA, 1 << plane);
        
        for (i = 0; i < num_pending; i++) {
            if (!pending_updates[i].needs_restore_only) {
                uint16_t screen_row = pending_updates[i].new_screen;
                uint16_t scratch_row = pending_updates[i].scratch;
                
                for (row = 0; row < 16; row++) {
                    for (col = 0; col < SCRATCH_COLS; col++) {
                        g_vram[scratch_row + col] = g_vram[screen_row + col];
                    }
                    screen_row += stride;
                    scratch_row += SCRATCH_ROW_STRIDE;
                }
            }
        }
    }
}

/*============================================================================
 * PHASE 3: BLIT - Draw all sprites
 * Does all planes for all sprites
 *============================================================================*/
static void phase_blit_all(uint16_t stride)
{
    uint8_t plane, i;
    uint16_t row;
    uint8_t col, sprite_pixel;
    
    for (plane = 0; plane < 4; plane++) {
        /* Set WRITE plane for screen */
        outp(VGA_SEQ_INDEX, 0x02);
        outp(VGA_SEQ_DATA, 1 << plane);
        
        for (i = 0; i < num_pending; i++) {
            if (!pending_updates[i].needs_restore_only) {
                uint16_t src_row_base = pending_updates[i].sprite_src;
                uint16_t dest_row = pending_updates[i].new_screen;
                uint8_t x_offset = pending_updates[i].new_x_offset;
                
                for (row = 0; row < 16; row++) {
                    uint16_t src = src_row_base;
                    
                    for (col = 0; col < 4; col++) {
                        uint8_t mask = g_vram[src];
                        
                        for (sprite_pixel = 0; sprite_pixel < 4; sprite_pixel++) {
                            if (mask & (1 << sprite_pixel)) {
                                uint8_t actual_pixel = col * 4 + sprite_pixel + x_offset;
                                uint8_t pixel_plane = actual_pixel & 3;
                                
                                if (pixel_plane == plane) {
                                    uint16_t byte_addr = dest_row + (actual_pixel >> 2);
                                    g_vram[byte_addr] = g_vram[src + 1 + sprite_pixel];
                                }
                            }
                        }
                        src += 5;
                    }
                    src_row_base += 20;
                    dest_row += stride;
                }
            }
        }
    }
    
    /* Restore all planes */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
}

/*============================================================================
 * EXECUTE ALL SPRITE UPDATES - Using fast ASM functions
 * Each ASM function does all 4 planes internally with only 4 plane switches.
 * Order: RESTORE all old positions, SAVE all new backgrounds, BLIT all sprites
 *============================================================================*/
static void execute_sprite_updates(uint16_t stride)
{
    uint8_t i;
    uint8_t plane;
    
    if (num_pending == 0) return;
    
    /* Process ALL sprites for each plane before switching
     * This reduces plane switches from (12 × num_sprites) to just 4 total!
     */
    for (plane = 0; plane < 4; plane++) {
        /* Set plane for both read and write */
        modex_set_plane_read_write(plane);
        
        /* Phase 1: RESTORE all old backgrounds for this plane */
        for (i = 0; i < num_pending; i++) {
            if (pending_updates[i].has_old) {
                modex_restore_bg_plane(pending_updates[i].old_screen, 
                                       pending_updates[i].scratch,
                                       stride);
            }
        }
        
        /* Phase 2: SAVE all new backgrounds for this plane */
        for (i = 0; i < num_pending; i++) {
            if (!pending_updates[i].needs_restore_only) {
                modex_save_bg_plane(pending_updates[i].new_screen,
                                    pending_updates[i].scratch,
                                    stride);
            }
        }
        
        /* Phase 3: BLIT all sprites at new positions for this plane */
        for (i = 0; i < num_pending; i++) {
            if (!pending_updates[i].needs_restore_only) {
                modex_sprite_blit_plane(pending_updates[i].new_screen,
                                        pending_updates[i].sprite_src,
                                        stride, pending_updates[i].new_x_offset,
                                        plane);
            }
        }
    }
    
    /* Restore all planes enabled */
    modex_restore_all_planes();
}

/*============================================================================
 * EXECUTE SPRITE UPDATES - 4-PIXEL ALIGNED MODE (Write Mode 1 Latch Copy!)
 *
 * When sprites are forced to 4-pixel boundaries, we can use Write Mode 1
 * latch copy for background save/restore - ALL 4 planes at once!
 * This is ~4x faster than the per-plane approach for backgrounds.
 *
 * CRITICAL OPTIMIZATION: Set Write Mode 1 ONCE, do ALL copies, restore ONCE.
 * This avoids 6 VGA register writes per sprite!
 *
 * Trade-off: Sprites snap to 4-pixel grid (less smooth movement)
 * Benefit: Massive speed gain from latch copy!
 *============================================================================*/
static void execute_sprite_updates_aligned(uint16_t stride)
{
    uint8_t i;
    uint8_t plane;
    
    if (num_pending == 0) return;
    
    /* ===== BATCHED LATCH COPY: Set Write Mode 1 ONCE ===== */
    modex_set_write_mode_1();
    
    /* Phase 1: RESTORE all old backgrounds */
    for (i = 0; i < num_pending; i++) {
        if (pending_updates[i].has_old) {
            modex_latch_restore_4x16(pending_updates[i].old_screen, 
                                     pending_updates[i].scratch,
                                     stride);
        }
    }
    
    /* Phase 2: SAVE all new backgrounds */
    for (i = 0; i < num_pending; i++) {
        if (!pending_updates[i].needs_restore_only) {
            modex_latch_save_4x16(pending_updates[i].new_screen,
                                  pending_updates[i].scratch,
                                  stride);
        }
    }
    
    /* ===== RESTORE Write Mode 0 and all VGA registers ===== */
    modex_restore_write_mode_0();
    
    /* ===== Phase 3: BLIT sprites using OPTIMIZED aligned blit ===== */
    for (i = 0; i < num_pending; i++) {
        if (!pending_updates[i].needs_restore_only) {
            modex_sprite_blit_aligned(pending_updates[i].new_screen,
                                      pending_updates[i].sprite_src,
                                      stride);
        }
    }
}

/* Legacy combined function - kept for reference */
static void sprite_update_combined(
    uint16_t old_screen, uint16_t old_scratch, uint8_t old_x_offset, uint8_t has_old,
    uint16_t new_screen, uint16_t new_scratch, uint8_t new_x_offset,
    uint16_t sprite_src, uint16_t stride)
{
    uint8_t plane;
    (void)old_x_offset;
    (void)old_scratch;
    (void)new_scratch;
    (void)old_screen;
    (void)has_old;
    (void)new_screen;
    (void)new_x_offset;
    (void)sprite_src;
    (void)stride;
    /* Now using phased approach instead */
    for (plane = 0; plane < 4; plane++) {
        (void)plane;
    }
}

/*============================================================================
 * BACKGROUND RESTORE ONLY - For sprites that need erasing but not redrawing
 * Uses proper VRAM planar scratch layout (5 bytes × 16 rows per plane)
 *============================================================================*/
static void restore_background_only(uint16_t screen_addr, uint16_t scratch_addr,
                                    uint16_t stride, uint8_t x_offset)
{
    uint8_t plane;
    uint16_t row, col;
    uint16_t screen_row;
    uint16_t scratch_row;
    
    (void)x_offset;  /* Always use SCRATCH_COLS */
    
    for (plane = 0; plane < 4; plane++) {
        /* Set READ plane for scratch */
        outp(VGA_GC_INDEX, 0x04);
        outp(VGA_GC_DATA, plane);
        
        /* Set WRITE plane for screen */
        outp(VGA_SEQ_INDEX, 0x02);
        outp(VGA_SEQ_DATA, 1 << plane);
        
        screen_row = screen_addr;
        scratch_row = scratch_addr;
        for (row = 0; row < 16; row++) {
            for (col = 0; col < SCRATCH_COLS; col++) {
                g_vram[screen_row + col] = g_vram[scratch_row + col];
            }
            screen_row += stride;
            scratch_row += SCRATCH_ROW_STRIDE;
        }
    }
    
    /* Restore all planes */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
}

/* Keep old functions for compatibility */
static void blit_sprite_16x16(uint16_t dest, uint16_t src_cache, 
                               uint16_t stride, uint8_t x_offset)
{
    uint8_t target_plane;
    uint16_t row;
    uint8_t col, sprite_pixel;
    uint16_t src_row_base;
    uint16_t dest_row;
    
    outp(VGA_SEQ_INDEX, 0x02);
    
    for (target_plane = 0; target_plane < 4; target_plane++) {
        outp(VGA_SEQ_DATA, 1 << target_plane);
        
        src_row_base = src_cache;
        dest_row = dest;
        
        for (row = 0; row < 16; row++) {
            uint16_t src = src_row_base;
            
            for (col = 0; col < 4; col++) {
                uint8_t mask = g_vram[src];
                
                for (sprite_pixel = 0; sprite_pixel < 4; sprite_pixel++) {
                    if (mask & (1 << sprite_pixel)) {
                        uint8_t actual_pixel = col * 4 + sprite_pixel + x_offset;
                        uint8_t pixel_plane = actual_pixel & 3;
                        
                        if (pixel_plane == target_plane) {
                            uint16_t byte_addr = dest_row + (actual_pixel >> 2);
                            g_vram[byte_addr] = g_vram[src + 1 + sprite_pixel];
                        }
                    }
                }
                src += 5;
            }
            src_row_base += 20;
            dest_row += stride;
        }
    }
    
    outp(VGA_SEQ_DATA, 0x0F);
}

/*============================================================================
 * BACKGROUND SAVE - PLANE BATCHED (only 4 plane switches!)
 * Saves 5 byte columns × 16 rows × 4 planes to scratch area.
 *============================================================================*/
static void save_background(uint16_t screen_addr, uint16_t scratch_addr,
                            uint16_t stride, uint8_t x_offset)
{
    uint8_t plane, num_cols;
    uint16_t row, col;
    uint16_t screen_row;
    
    /* Need 4 or 5 byte columns depending on x_offset */
    num_cols = (x_offset > 0) ? 5 : 4;
    
    /* Set GC index register ONCE */
    outp(VGA_GC_INDEX, 0x04);
    
    /* Process ALL data for each plane (only 4 plane switches!) */
    for (plane = 0; plane < 4; plane++) {
        outp(VGA_GC_DATA, plane);
        
        screen_row = screen_addr;
        for (row = 0; row < 16; row++) {
            for (col = 0; col < num_cols; col++) {
                g_vram[scratch_addr + row * (num_cols * 4) + col * 4 + plane] = 
                    g_vram[screen_row + col];
            }
            screen_row += stride;
        }
    }
}

/*============================================================================
 * BACKGROUND RESTORE - PLANE BATCHED (only 4 plane switches!)
 *============================================================================*/
static void restore_background(uint16_t screen_addr, uint16_t scratch_addr,
                               uint16_t stride, uint8_t x_offset)
{
    uint8_t plane, num_cols;
    uint16_t row, col;
    uint16_t screen_row;
    
    /* Need 4 or 5 byte columns depending on x_offset */
    num_cols = (x_offset > 0) ? 5 : 4;
    
    /* Set SEQ index register ONCE */
    outp(VGA_SEQ_INDEX, 0x02);
    
    /* Process ALL data for each plane (only 4 plane switches!) */
    for (plane = 0; plane < 4; plane++) {
        outp(VGA_SEQ_DATA, 1 << plane);
        
        screen_row = screen_addr;
        for (row = 0; row < 16; row++) {
            for (col = 0; col < num_cols; col++) {
                g_vram[screen_row + col] = 
                    g_vram[scratch_addr + row * (num_cols * 4) + col * 4 + plane];
            }
            screen_row += stride;
        }
    }
    
    /* Restore all planes */
    outp(VGA_SEQ_DATA, 0x0F);
}

/*============================================================================
 * UPLOAD SPRITE TO VRAM CACHE - Use engine function
 * modex_upload_sprite_16x16(vram_addr, sprite[16][16], transparent_color)
 *============================================================================*/
#define upload_sprite(cache_offset, sprite, transparent) \
    modex_upload_sprite_16x16((cache_offset), (sprite), (transparent))

/*============================================================================
 * DRAW A COLUMN OF TILES (with mirroring)
 * Uses fast ASM column blitter - draws to both primary and mirror regions
 * Only draws tiles in the visible vertical range (scroll_y based)
 *============================================================================*/
#define VISIBLE_TILES_Y 13  /* Ceiling of 200/16 = 12.5 -> 13 tiles max visible */

static uint16_t col_tile_offsets[VISIBLE_TILES_Y + 1];  /* +1 for partial tile at bottom */

static void draw_column(int map_col, int buf_col, int scroll_y)
{
    int y;
    int top_tile, bottom_tile, num_tiles;
    uint16_t dest_primary, dest_mirror;
    
    /* Calculate visible tile range */
    top_tile = scroll_y >> 4;                           /* scroll_y / 16 */
    bottom_tile = (scroll_y + SCREEN_HEIGHT) >> 4;      /* One past visible (for partial) */
    
    /* Clamp to map bounds */
    if (bottom_tile >= MAP_HEIGHT) bottom_tile = MAP_HEIGHT - 1;
    num_tiles = bottom_tile - top_tile + 1;
    
    /* Build tile offset array for visible tiles only */
    for (y = 0; y < num_tiles; y++) {
        uint8_t tile_idx = tilemap[top_tile + y][map_col];
        col_tile_offsets[y] = TILE_CACHE + tile_idx * TILE_STRIDE;
    }
    
    /* Draw to primary region - start at top_tile's row in buffer */
    dest_primary = buf_col * 4 + (top_tile * 16 * SCREEN_STRIDE);
    modex_blit_column(dest_primary, col_tile_offsets, num_tiles, SCREEN_STRIDE);
    
    /* Draw to mirror region */
    dest_mirror = dest_primary + PRIMARY_BYTES;
    modex_blit_column(dest_mirror, col_tile_offsets, num_tiles, SCREEN_STRIDE);
}

/*============================================================================
 * DRAW A ROW OF TILES (with mirroring)
 * Uses fast ASM row blitter - draws to both primary and mirror regions
 * Only draws tiles in the visible horizontal range (scroll_x based)
 *============================================================================*/
#define VISIBLE_TILES_X 21  /* Ceiling of 320/16 = 20, +1 for partial = 21 */

static uint16_t row_tile_offsets[VISIBLE_TILES_X + 1];  /* +1 for partial tile at right */

static void draw_row(int map_row, int scroll_x)
{
    int x;
    int left_tile, right_tile, num_tiles;
    int buf_col;
    uint16_t dest_primary, dest_mirror;
    
    /* Calculate visible tile range */
    left_tile = scroll_x >> 4;                          /* scroll_x / 16 */
    right_tile = (scroll_x + SCREEN_WIDTH) >> 4;        /* One past visible (for partial) */
    
    /* Clamp to map bounds */
    if (right_tile >= MAP_WIDTH) right_tile = MAP_WIDTH - 1;
    num_tiles = right_tile - left_tile + 1;
    
    /* Build tile offset array for visible tiles only */
    for (x = 0; x < num_tiles; x++) {
        uint8_t tile_idx = tilemap[map_row][left_tile + x];
        row_tile_offsets[x] = TILE_CACHE + tile_idx * TILE_STRIDE;
    }
    
    /* Calculate buffer column for left_tile (circular buffer) */
    buf_col = left_tile % TILES_X;
    
    /* Draw to primary region */
    dest_primary = buf_col * 4 + (map_row * 16 * SCREEN_STRIDE);
    modex_blit_row(dest_primary, row_tile_offsets, num_tiles, SCREEN_STRIDE);
    
    /* Draw to mirror region */
    dest_mirror = dest_primary + PRIMARY_BYTES;
    modex_blit_row(dest_mirror, row_tile_offsets, num_tiles, SCREEN_STRIDE);
}

/*============================================================================
 * SPRITE VISIBILITY STATE MACHINE
 * 
 * The viewport is defined by (scroll_x, scroll_y) as the top-left corner.
 * Sprites have world coordinates and are drawn into a circular tile buffer.
 * 
 * STATES:
 *   HIDDEN   - Sprite is outside viewport, no background saved in scratch
 *   VISIBLE  - Sprite is inside viewport, background saved, sprite drawn
 *   EXITING  - Was visible, now outside viewport, needs background restore
 * 
 * TRANSITIONS:
 *   HIDDEN → VISIBLE:  Sprite enters viewport → save bg, draw sprite
 *   VISIBLE → VISIBLE: Sprite moves within viewport → restore old, save new, draw
 *   VISIBLE → EXITING: Sprite leaves viewport → restore background
 *   EXITING → HIDDEN:  After restore completes
 * 
 * CRITICAL: The circular buffer wraps at TILES_X columns (336 pixels).
 * When scroll_x changes, sprites may appear at different buffer positions
 * even if their world position hasn't changed. We track this by computing
 * buffer_x = world_x % (TILES_X * 16) and comparing to previous.
 *============================================================================*/

/*============================================================================
 * MAIN - Using retro_actor_t and retro_viewport_t from engine
 *============================================================================*/
 
/* Sprite indices in cache */
#define PLAYER_SPRITE_IDX   0
#define COIN_SPRITE_IDX     1

/* Actors array - uses engine's retro_actor_t */
static retro_actor_t actors[MAX_SPRITES];

/* Viewport - uses engine's retro_viewport_t */
static retro_viewport_t viewport;

/* Sprite manager - uses engine's retro_sprite_mgr_t */
static retro_sprite_mgr_t sprite_mgr;

/*============================================================================
 * VIEWPORT HELPERS
 *============================================================================*/

/* Calculate sprite's buffer position (handles circular wrap) */
static uint16_t calc_buffer_x(int16_t world_x)
{
    /* Buffer wraps every TILES_X tiles (336 pixels) */
    int buf_x = world_x % (TILES_X * 16);
    if (buf_x < 0) buf_x += (TILES_X * 16);  /* Handle negative wrap */
    return (uint16_t)buf_x;
}

/* Calculate VRAM address for sprite at given world position */
static uint16_t calc_sprite_vram_addr(int16_t world_x, int16_t world_y,
                                       uint8_t align_4px, uint8_t *out_x_offset)
{
    uint16_t buf_x = calc_buffer_x(world_x);
    uint16_t byte_x;
    
    if (align_4px) {
        buf_x = buf_x & ~3;  /* Snap to 4-pixel boundary */
        *out_x_offset = 0;
    } else {
        *out_x_offset = buf_x & 3;
    }
    
    byte_x = buf_x >> 2;
    return (world_y * SCREEN_STRIDE) + byte_x;
}

int main(void)
{
    int i, y;
    int scroll_x = 0;
    int scroll_y = 0;
    int prev_tile_x = 0;        /* Left column index */
    int prev_right_tile = 20;   /* Right column index (initially 320/16 = 20) */
    int prev_tile_y = 0;        /* Top row index */
    int prev_bottom_tile;       /* Bottom row index */
    int max_scroll_x, max_scroll_y;
    int top_tile, bottom_tile;
    /* Sprite rendering variables */
    int s;
    
    /* Initialize graphics */
    modex_init();
    setup_palette();
    
    /* Initialize keyboard handler - MUST call shutdown before exit! */
    retro_keyboard_init();
    
    /* Upload all tiles to cache */
    for (i = 0; i < NUM_TILES; i++) {
        upload_tile(TILE_CACHE + i * TILE_STRIDE, tiles[i]);
    }
    
    /* Upload sprites to cache (below tile cache) */
    upload_sprite(SPRITE_CACHE + PLAYER_SPRITE_IDX * SPRITE_STRIDE, sprite_player, 0);
    upload_sprite(SPRITE_CACHE + COIN_SPRITE_IDX * SPRITE_STRIDE, sprite_coin, 0);
    
    /* Initialize viewport */
    retro_viewport_init(&viewport, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    
    /* Initialize sprite manager */
    retro_sprite_mgr_init(&sprite_mgr, SCREEN_STRIDE, BG_SCRATCH, g_sprite_align_4px);
    
    /* Initialize player actor - start at NON 4-aligned position to test */
    retro_actor_init(&actors[0], 65, 160, 16, 16, PLAYER_SPRITE_IDX);
    
    /* Disable all other actors - test with just 1 */
    for (i = 1; i < MAX_SPRITES; i++) {
        actors[i].active = 0;
    }
    
    /* Calculate initial visible tile range */
    top_tile = scroll_y >> 4;
    bottom_tile = (scroll_y + SCREEN_HEIGHT) >> 4;  /* Include partial tile */
    if (bottom_tile >= MAP_HEIGHT) bottom_tile = MAP_HEIGHT - 1;
    prev_bottom_tile = bottom_tile;
    
    /* Draw initial visible area - only visible rows! */
    /* draw_row now draws 21 tiles (including the partial tile on the right) */
    for (y = top_tile; y <= bottom_tile; y++) {
        draw_row(y, scroll_x);
    }
    
    /* Max scroll in pixels */
    /* Horizontal: map is 80 tiles, screen shows 20, buffer holds 21 */
    /* NOTE: Tile streaming disabled - will see uninitialized tiles past buffer */
    max_scroll_x = (MAP_WIDTH - 20) * 16;
    /* Vertical: map is 20 tiles (320 px), screen is 200 px */
    max_scroll_y = (MAP_HEIGHT * 16) - SCREEN_HEIGHT;
    
    /* Main loop - arrow keys to scroll, ESC to quit */
    while (1) {
        int tile_x, tile_y;
        uint16_t scratch_addr;
        /* Pre-calculate scroll values before vblank */
        int buf_pixel_x_scroll;
        uint16_t byte_x_scroll;
        uint8_t pel_pan_scroll;
        uint16_t start_addr_scroll;
        
        /* Calculate scroll parameters BEFORE waiting for vblank */
        buf_pixel_x_scroll = scroll_x % (TILES_X * 16);
        byte_x_scroll = buf_pixel_x_scroll >> 2;  /* Divide by 4 = byte offset */
        pel_pan_scroll = buf_pixel_x_scroll & 3;  /* Remainder 0-3 = sub-pixel */
        start_addr_scroll = (scroll_y * SCREEN_STRIDE) + byte_x_scroll;
        g_scroll_x_debug = scroll_x;  /* Save for debug */
        
        /* Disable interrupts BEFORE waiting - prevent ISR from delaying us */
        _disable();
        
        /* ===== VBLANK: Wait for vertical blanking period ===== */
        wait_vblank();
        
        /* Set scroll registers FIRST - must be during VBLANK */
        set_scroll(start_addr_scroll, pel_pan_scroll);
        
        /* ===== SPRITE UPDATE using retro_actor + sprite_manager API ===== */
        /* Update viewport position first */
        retro_viewport_set_position(&viewport, scroll_x, scroll_y);
        
        /* Begin new frame for sprite manager */
        retro_sprite_mgr_begin_frame(&sprite_mgr);
        
        for (s = 0; s < MAX_SPRITES; s++) {
            retro_actor_update_t update_action;
            uint16_t new_vram_addr;
            uint8_t new_x_offset;
            uint16_t sprite_src;
            
            if (!actors[s].active) continue;
            
            /* Use engine's actor visibility state machine */
            update_action = retro_actor_update_visibility(&actors[s], &viewport);
            
            /* DEBUG: Show state on screen 
             * Top-left corner: 4x4 block per actor
             * Colors based on update action
             */
            {
                uint16_t dbg_addr = s * 2;
                uint8_t state_color;
                switch (update_action) {
                    case ACTOR_UPDATE_NONE:    state_color = (actors[s].state == ACTOR_HIDDEN) ? 0 : 2; break;
                    case ACTOR_UPDATE_DRAW:    state_color = 14; break;  /* Yellow - entering */
                    case ACTOR_UPDATE_MOVE:    state_color = 10; break;  /* Light green - moving */
                    case ACTOR_UPDATE_RESTORE: state_color = 4;  break;  /* Red - exiting */
                    default:                   state_color = 1;  break;
                }
                debug_plot(dbg_addr, state_color);
                debug_plot(dbg_addr + 1, state_color);
                debug_plot(dbg_addr + SCREEN_STRIDE, state_color);
                debug_plot(dbg_addr + SCREEN_STRIDE + 1, state_color);
            }
            
            /* Calculate sprite source address in cache */
            sprite_src = SPRITE_CACHE + actors[s].sprite_index * SPRITE_STRIDE;
            
            /* Process update action using sprite manager */
            switch (update_action) {
                case ACTOR_UPDATE_DRAW:
                    /* Actor just entered viewport - save bg, draw */
                    new_vram_addr = calc_sprite_vram_addr(actors[s].world_x,
                                                          actors[s].world_y,
                                                          g_sprite_align_4px,
                                                          &new_x_offset);
                    retro_sprite_mgr_queue_enter(&sprite_mgr, new_vram_addr, 
                                                  sprite_src, s, new_x_offset);
                    actors[s].vram_addr = new_vram_addr;
                    actors[s].x_offset = new_x_offset;
                    break;
                    
                case ACTOR_UPDATE_MOVE:
                    /* Actor moved within viewport - restore old, save new, draw */
                    new_vram_addr = calc_sprite_vram_addr(actors[s].world_x,
                                                          actors[s].world_y,
                                                          g_sprite_align_4px,
                                                          &new_x_offset);
                    retro_sprite_mgr_queue_move(&sprite_mgr, actors[s].vram_addr,
                                                 new_vram_addr, sprite_src, s, new_x_offset);
                    actors[s].vram_addr = new_vram_addr;
                    actors[s].x_offset = new_x_offset;
                    break;
                    
                case ACTOR_UPDATE_RESTORE:
                    /* Actor leaving viewport - restore background */
                    retro_sprite_mgr_queue_exit(&sprite_mgr, actors[s].vram_addr, s);
                    break;
                    
                case ACTOR_UPDATE_NONE:
                default:
                    /* No action needed */
                    break;
            }
            
            /* Commit actor state after processing */
            retro_actor_commit(&actors[s]);
        }
        
        /* Execute all queued sprite updates in phased order */
        retro_sprite_mgr_execute(&sprite_mgr);
        
        /* Re-enable interrupts */
        _enable();
        
        /* ===== INPUT ===== */
        retro_keyboard_update();
        if (retro_key_down(KEY_ESC)) break;
        
        /* Toggle sprite alignment mode with SPACE */
        {
            static uint8_t space_was_down = 0;
            uint8_t space_is_down = retro_key_down(KEY_SPACE);
            if (space_is_down && !space_was_down) {
                g_sprite_align_4px = !g_sprite_align_4px;
                retro_sprite_mgr_set_aligned(&sprite_mgr, g_sprite_align_4px);
                /* Force all visible actors to re-render with new alignment */
                for (s = 0; s < MAX_SPRITES; s++) {
                    if (actors[s].active && actors[s].state == ACTOR_VISIBLE) {
                        /* Mark as needing re-draw by resetting was_visible */
                        actors[s].was_visible = 0;
                    }
                }
            }
            space_was_down = space_is_down;
        }
        
        /* Interactive scrolling with arrow keys */
        /* NOTE: No need to mark sprites dirty - state machine auto-detects
         * position changes via VRAM address comparison */
        if (retro_key_down(KEY_LEFT) && scroll_x > 0) {
            scroll_x--;
        }
        if (retro_key_down(KEY_RIGHT) && scroll_x < max_scroll_x) {
            scroll_x++;
        }
        if (retro_key_down(KEY_UP) && scroll_y > 0) {
            scroll_y--;
        }
        if (retro_key_down(KEY_DOWN) && scroll_y < max_scroll_y) {
            scroll_y++;
        }
        
        /* Player sprite movement with WASD */
        /* NOTE: Just update position - state machine detects VRAM change */
        if (retro_key_down(KEY_W)) {
            actors[0].world_y = (actors[0].world_y > 0) ? actors[0].world_y - 2 : 0;
        }
        if (retro_key_down(KEY_S)) {
            actors[0].world_y = (actors[0].world_y < 300) ? actors[0].world_y + 2 : 300;
        }
        if (retro_key_down(KEY_A)) {
            actors[0].world_x = (actors[0].world_x > 0) ? actors[0].world_x - 2 : 0;
        }
        if (retro_key_down(KEY_D)) {
            actors[0].world_x = (actors[0].world_x < 1200) ? actors[0].world_x + 2 : 1200;
        }
        
        /* ===== TILE STREAMING: End of frame, tiles are off-screen ===== */
        /* These tiles won't be visible until next frame's scroll, so safe to draw late */
        /* Using while loops to handle multi-tile jumps (fast scrolling/teleport) */
        tile_x = scroll_x >> 4;
        tile_y = scroll_y >> 4;
        
        /* Horizontal streaming: track both left and right edges */
        {
            int right_tile = (scroll_x + SCREEN_WIDTH) >> 4;
            
            /* Scrolling right - new columns appear on right */
            while (prev_right_tile < right_tile) {
                prev_right_tile++;
                if (prev_right_tile < MAP_WIDTH) {
                    int buf_col = prev_right_tile % TILES_X;
                    draw_column(prev_right_tile, buf_col, scroll_y);
                }
            }
            /* Scrolling left - new columns appear on left */
            while (prev_tile_x > tile_x) {
                prev_tile_x--;
                if (prev_tile_x >= 0) {
                    int buf_col = prev_tile_x % TILES_X;
                    draw_column(prev_tile_x, buf_col, scroll_y);
                }
            }
            /* Update trackers when scrolling in opposite direction */
            if (tile_x > prev_tile_x) prev_tile_x = tile_x;
            if (right_tile < prev_right_tile) prev_right_tile = right_tile;
        }
        
        /* Vertical streaming: track both top and bottom edges */
        {
            int bottom_tile = (scroll_y + SCREEN_HEIGHT) >> 4;
            
            /* Scrolling down - new rows appear at bottom */
            while (prev_bottom_tile < bottom_tile) {
                prev_bottom_tile++;
                if (prev_bottom_tile < MAP_HEIGHT) {
                    draw_row(prev_bottom_tile, scroll_x);
                }
            }
            /* Scrolling up - new rows appear at top */
            while (prev_tile_y > tile_y) {
                prev_tile_y--;
                if (prev_tile_y >= 0) {
                    draw_row(prev_tile_y, scroll_x);
                }
            }
            /* Update trackers when scrolling in opposite direction */
            if (tile_y > prev_tile_y) prev_tile_y = tile_y;
            if (bottom_tile < prev_bottom_tile) prev_bottom_tile = bottom_tile;
        }
    }
    
    /* Shutdown - MUST restore keyboard handler before video mode! */
    retro_keyboard_shutdown();
    modex_shutdown();
    return 0;
}
