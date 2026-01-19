/*
 * Mode X Test 5: Tile Rendering and Hardware Scroll
 * 
 * Tests:
 * - Direct tile drawing (no planar conversion needed for uniform patterns)
 * - Hardware scrolling via CRTC Start Address
 * - Pel Panning for fine scroll
 * - ASM blitter for fast tile copy
 * 
 * Key insight: In Mode X, when you write with all planes enabled (Map Mask 0x0F),
 * the same byte value goes to all 4 planes at that address. This means all 4 pixels
 * at that address get the same color - perfect for solid-color fills!
 */
#include <conio.h>
#include <dos.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "retro/modex_blit.h"

/* VGA ports */
#define VGA_SEQ_INDEX   0x3C4
#define VGA_SEQ_DATA    0x3C5
#define VGA_GC_INDEX    0x3CE
#define VGA_GC_DATA     0x3CF
#define VGA_CRTC_INDEX  0x3D4
#define VGA_CRTC_DATA   0x3D5
#define VGA_AC_INDEX    0x3C0
#define VGA_AC_DATA     0x3C1
#define VGA_INPUT_STATUS 0x3DA

#define VGA_MAP_MASK    0x02
#define VGA_GC_MODE     0x05

/* Mode X constants */
#define MODEX_WIDTH     320
#define MODEX_HEIGHT    200
#define MODEX_STRIDE    80      /* 320 / 4 planes */
#define TILE_SIZE       16
#define TILES_X         21      /* 320/16 + 1 for scrolling */
#define TILES_Y         14      /* 200/16 + buffer */

/* VRAM pointer */
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/*
 * Initialize Mode X (320x200, unchained)
 */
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
    
    /* CRITICAL: Turn off odd/even mode in Graphics Controller */
    /* This is required for proper planar access! */
    outp(VGA_GC_INDEX, 0x05);   /* GC Mode register */
    outp(VGA_GC_DATA, 0x40);    /* Bit 6=1 (256-color shift), Write/Read Mode 0 */
    outp(VGA_GC_INDEX, 0x06);   /* GC Miscellaneous register */
    outp(VGA_GC_DATA, 0x05);    /* Map A000-BFFF, disable odd/even */
    
    /* Turn off word mode in CRTC */
    outp(VGA_CRTC_INDEX, 0x14);
    outp(VGA_CRTC_DATA, 0x00);
    outp(VGA_CRTC_INDEX, 0x17);
    outp(VGA_CRTC_DATA, 0xE3);
    
    /* Clear all VRAM (all 4 planes) */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
    for (i = 0; i < 0x8000; i++) {
        g_vram[i] = 0;
    }
}

/*
 * Shutdown Mode X
 */
static void modex_shutdown(void)
{
    union REGS regs;
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
}

/*
 * Wait for vertical blank
 */
static void wait_vblank(void)
{
    while (inp(VGA_INPUT_STATUS) & 0x08);
    while (!(inp(VGA_INPUT_STATUS) & 0x08));
}

/*
 * Set CRTC Start Address (coarse scroll)
 */
static void set_start_address(uint16_t offset)
{
    /* Wait for vblank to avoid tearing */
    outp(VGA_CRTC_INDEX, 0x0C);
    outp(VGA_CRTC_DATA, offset >> 8);
    outp(VGA_CRTC_INDEX, 0x0D);
    outp(VGA_CRTC_DATA, offset & 0xFF);
}

/*
 * Set Pel Panning (fine horizontal scroll, 0-3 for Mode X)
 */
static void set_pel_pan(uint8_t pan)
{
    /* Read Input Status to reset AC flip-flop */
    inp(VGA_INPUT_STATUS);
    /* Write to AC index 0x13 (Pel Panning) with bit 5 set to keep display on */
    outp(VGA_AC_INDEX, 0x13 | 0x20);
    outp(VGA_AC_DATA, pan);
}

/* Tile cache: 64 bytes per tile (4 bytes/row * 16 rows), same layout as screen */
#define CACHE_BASE      0x8000      /* Cache at 32KB */
#define CACHE_STRIDE    4           /* 4 bytes per row (16 pixels / 4 planes) */
#define NUM_TILES       4

/*
 * Draw a solid color 16x16 tile directly to VRAM
 * This writes the same color to all 4 planes at each address,
 * giving 4 identical pixels per write.
 */
static void draw_solid_tile(uint16_t offset, uint16_t stride, uint8_t color)
{
    int row, col;
    
    /* Enable all planes - write goes to all 4 planes simultaneously */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
    
    for (row = 0; row < 16; row++) {
        for (col = 0; col < 4; col++) {
            g_vram[offset + col] = color;
        }
        offset += stride;
    }
}

/*
 * Create test tiles in VRAM cache
 * Tiles are stored with 4-byte rows (same as screen layout)
 */
static void create_cache_tiles(void)
{
    /* Tile 0: Red (color 4) */
    draw_solid_tile(CACHE_BASE + 0 * 64, CACHE_STRIDE, 4);
    
    /* Tile 1: Blue (color 1) */
    draw_solid_tile(CACHE_BASE + 1 * 64, CACHE_STRIDE, 1);
    
    /* Tile 2: Green (color 2) */
    draw_solid_tile(CACHE_BASE + 2 * 64, CACHE_STRIDE, 2);
    
    /* Tile 3: Yellow (color 14) */
    draw_solid_tile(CACHE_BASE + 3 * 64, CACHE_STRIDE, 14);
}

/*
 * Fill screen with test pattern using ASM packed tile blitter
 */
static void fill_screen_with_tiles(void)
{
    int tile_x, tile_y;
    uint16_t dest;
    uint16_t tile_id;
    uint16_t src;
    
    for (tile_y = 0; tile_y < TILES_Y; tile_y++) {
        for (tile_x = 0; tile_x < TILES_X; tile_x++) {
            /* Calculate destination */
            dest = (tile_y * 16 * MODEX_STRIDE) + (tile_x * 4);
            
            /* Calculate source tile */
            tile_id = (tile_x + tile_y) % NUM_TILES;
            src = CACHE_BASE + tile_id * 64;
            
            /* Use ASM packed blitter */
            modex_tile_copy_packed(dest, src, MODEX_STRIDE);
        }
    }
}

int main(void)
{
    int scroll_x = 0;
    int scroll_y = 0;
    int key;
    uint16_t start_addr;
    uint8_t pel_pan;
    
    printf("Mode X Test 5: Tile Scroll\n");
    printf("Arrow keys to scroll, ESC to exit\n");
    printf("Press any key to start...\n");
    getch();
    
    /* Initialize Mode X */
    modex_init();
    
    /* Create tiles directly in VRAM cache */
    create_cache_tiles();
    
    /* Fill screen with tiles using Write Mode 1 copies */
    fill_screen_with_tiles();
    
    /* Main loop */
    while (1) {
        if (kbhit()) {
            key = getch();
            
            /* Handle arrow keys (they return 0 then scan code) */
            if (key == 0 || key == 0xE0) {
                key = getch();
                switch (key) {
                    case 75: scroll_x -= 4; break;  /* Left */
                    case 77: scroll_x += 4; break;  /* Right */
                    case 72: scroll_y -= 4; break;  /* Up */
                    case 80: scroll_y += 4; break;  /* Down */
                }
            } else if (key == 27) {
                break;  /* ESC */
            }
            
            /* Clamp scroll */
            if (scroll_x < 0) scroll_x = 0;
            if (scroll_y < 0) scroll_y = 0;
            if (scroll_x > 64) scroll_x = 64;  /* Limited range for demo */
            if (scroll_y > 64) scroll_y = 64;
        }
        
        /* Calculate CRTC start address */
        start_addr = (scroll_y * MODEX_STRIDE) + (scroll_x >> 2);
        
        /* Fine X: remainder after division by 4 */
        pel_pan = (uint8_t)(scroll_x & 3);
        
        /* Apply scroll during vblank */
        wait_vblank();
        set_start_address(start_addr);
        set_pel_pan(pel_pan);
    }
    
    modex_shutdown();
    
    printf("Test 5 complete!\n");
    printf("You should have seen colored tiles that scrolled smoothly.\n");
    
    return 0;
}
