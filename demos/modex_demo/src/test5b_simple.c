/*
 * Mode X Test 5b: Simplified Tile Test
 * 
 * Simpler test to diagnose tile rendering issues:
 * 1. First verify solid fill works
 * 2. Then test Write Mode 1 with simple pattern
 * 3. Then hardware scroll
 */
#include <conio.h>
#include <dos.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

/* VGA ports */
#define VGA_SEQ_INDEX   0x3C4
#define VGA_SEQ_DATA    0x3C5
#define VGA_GC_INDEX    0x3CE
#define VGA_GC_DATA     0x3CF
#define VGA_CRTC_INDEX  0x3D4
#define VGA_CRTC_DATA   0x3D5
#define VGA_INPUT_STATUS 0x3DA
#define VGA_AC_INDEX    0x3C0

#define VGA_MAP_MASK    0x02
#define VGA_GC_MODE     0x05
#define VGA_READ_MAP    0x04

#define MODEX_STRIDE    80

static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/* Tile cache location */
#define CACHE_BASE      0x7D00

/*
 * Initialize Mode X
 */
static void modex_init(void)
{
    union REGS regs;
    
    /* Start with Mode 13h */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Turn off Chain-4 */
    outp(VGA_SEQ_INDEX, 0x04);
    outp(VGA_SEQ_DATA, 0x06);
    
    /* Turn off odd/even in GC */
    outp(VGA_GC_INDEX, 0x05);
    outp(VGA_GC_DATA, 0x00);
    outp(VGA_GC_INDEX, 0x06);
    outp(VGA_GC_DATA, 0x05);
    
    /* Turn off word mode in CRTC */
    outp(VGA_CRTC_INDEX, 0x14);
    outp(VGA_CRTC_DATA, 0x00);
    outp(VGA_CRTC_INDEX, 0x17);
    outp(VGA_CRTC_DATA, 0xE3);
    
    /* Clear all VRAM - enable all planes first */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
    _fmemset(g_vram, 0, 0xFFFF);
}

static void modex_shutdown(void)
{
    union REGS regs;
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
}

static void wait_vblank(void)
{
    while (inp(VGA_INPUT_STATUS) & 0x08);
    while (!(inp(VGA_INPUT_STATUS) & 0x08));
}

static void set_start_address(uint16_t offset)
{
    outp(VGA_CRTC_INDEX, 0x0C);
    outp(VGA_CRTC_DATA, offset >> 8);
    outp(VGA_CRTC_INDEX, 0x0D);
    outp(VGA_CRTC_DATA, offset & 0xFF);
}

static void set_pel_pan(uint8_t pan)
{
    inp(VGA_INPUT_STATUS);
    outp(VGA_AC_INDEX, 0x13 | 0x20);
    outp(0x3C0, pan);
}

/*
 * TEST 1: Fill screen with solid color (all planes, Write Mode 0)
 * This verifies basic Mode X setup
 */
static void test_solid_fill(uint8_t color)
{
    uint16_t i;
    
    /* Enable all planes */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
    
    /* Fill visible screen: 200 rows × 80 bytes = 16000 bytes */
    for (i = 0; i < 16000; i++) {
        g_vram[i] = color;
    }
}

/*
 * TEST 2: Draw a tile manually, one plane at a time
 * This verifies we can write to individual planes
 */
static void test_draw_tile_manual(uint16_t x, uint16_t y, uint8_t color)
{
    uint16_t dest;
    uint8_t plane;
    int row, col;
    
    /* Calculate base offset: y * stride + x/4 */
    dest = y * MODEX_STRIDE + (x >> 2);
    
    /* Draw 16x16 tile by writing each plane separately */
    for (plane = 0; plane < 4; plane++) {
        outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
        outp(VGA_SEQ_DATA, 1 << plane);
        
        for (row = 0; row < 16; row++) {
            for (col = 0; col < 4; col++) {
                g_vram[dest + row * MODEX_STRIDE + col] = color;
            }
        }
    }
    
    /* Restore all planes */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
}

/*
 * TEST 3: Upload a patterned tile to cache, then copy with Write Mode 1
 */
static void upload_test_tile(void)
{
    uint8_t plane;
    int row, col;
    uint16_t offset;
    uint8_t colors[4] = {4, 2, 1, 14};  /* Red, Green, Blue, Yellow */
    
    /* Write a pattern where each plane has a different color */
    /* This will create vertical stripes if planes are wrong */
    for (plane = 0; plane < 4; plane++) {
        outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
        outp(VGA_SEQ_DATA, 1 << plane);
        
        for (row = 0; row < 16; row++) {
            for (col = 0; col < 4; col++) {
                offset = CACHE_BASE + row * 4 + col;
                g_vram[offset] = colors[plane];
            }
        }
    }
    
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
}

/*
 * Copy tile from cache to screen using Write Mode 1
 */
static void copy_tile_wm1(uint16_t dest, uint16_t src)
{
    int row, col;
    volatile uint8_t dummy;
    
    /* Set Write Mode 1 */
    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x01);
    
    /* All planes enabled */
    outp(VGA_SEQ_INDEX, VGA_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
    
    for (row = 0; row < 16; row++) {
        for (col = 0; col < 4; col++) {
            /* Read fills latches from all planes at src address */
            dummy = g_vram[src + col];
            /* Write copies all latches to dest address */
            g_vram[dest + col] = dummy;
        }
        src += 4;               /* Cache: 4 bytes per row */
        dest += MODEX_STRIDE;    /* Screen: 80 bytes per row */
    }
    
    /* Restore Write Mode 0 */
    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x00);
}

/*
 * TEST 4: Fill screen with tiles using Write Mode 1
 */
static void fill_tiles_wm1(void)
{
    int tile_x, tile_y;
    uint16_t dest;
    
    for (tile_y = 0; tile_y < 13; tile_y++) {
        for (tile_x = 0; tile_x < 20; tile_x++) {
            dest = (tile_y * 16 * MODEX_STRIDE) + (tile_x * 4);
            copy_tile_wm1(dest, CACHE_BASE);
        }
    }
}

int main(void)
{
    int scroll_x = 0;
    int scroll_y = 0;
    int key;
    uint16_t start_addr;
    
    printf("Mode X Test 5b: Simplified Tile Test\n");
    printf("Press key for each test phase...\n");
    getch();
    
    modex_init();
    
    /* Phase 1: Solid fill */
    test_solid_fill(1);  /* Blue */
    getch();
    
    /* Phase 2: Draw manual tile (red) at (0,0) */
    test_draw_tile_manual(0, 0, 4);
    /* Draw another at (32, 32) */
    test_draw_tile_manual(32, 32, 2);  /* Green */
    getch();
    
    /* Phase 3: Upload patterned tile to cache */
    upload_test_tile();
    /* Copy it to screen at (64, 64) */
    copy_tile_wm1(64 * MODEX_STRIDE + 16, CACHE_BASE);
    getch();
    
    /* Phase 4: Fill screen with cached tile */
    test_solid_fill(0);  /* Clear first */
    fill_tiles_wm1();
    
    /* Scroll loop */
    while (1) {
        if (kbhit()) {
            key = getch();
            if (key == 0 || key == 0xE0) {
                key = getch();
                switch (key) {
                    case 75: scroll_x -= 4; break;
                    case 77: scroll_x += 4; break;
                    case 72: scroll_y -= 4; break;
                    case 80: scroll_y += 4; break;
                }
            } else if (key == 27) {
                break;
            }
            
            if (scroll_x < 0) scroll_x = 0;
            if (scroll_y < 0) scroll_y = 0;
            if (scroll_x > 64) scroll_x = 64;
            if (scroll_y > 64) scroll_y = 64;
        }
        
        start_addr = (scroll_y * MODEX_STRIDE) + (scroll_x >> 2);
        
        wait_vblank();
        set_start_address(start_addr);
        set_pel_pan((uint8_t)(scroll_x & 3));
    }
    
    modex_shutdown();
    
    printf("Test complete!\n");
    printf("Phase 1: Should be solid blue\n");
    printf("Phase 2: Red tile at (0,0), green at (32,32)\n");
    printf("Phase 3: Patterned tile (stripes) at (64,64)\n");
    printf("Phase 4: Screen filled with stripe tiles, scrollable\n");
    
    return 0;
}
