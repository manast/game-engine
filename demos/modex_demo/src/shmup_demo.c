/*
 * shmup_demo.c - Minimal Vertical Shoot 'em Up Demo (Testable)
 * 
 * A minimal vertical scroller demonstrating:
 * - Mode X 320x200x256
 * - Player ship with exhaust animation
 * - Basic starfield background (no tilemap for now)
 * - Keyboard controls
 */

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "retro/keyboard.h"
#include "retro/vga.h"
#include "retro/modex.h"
#include "retro/modex_sprite_blit.h"

/*============================================================================
 * SCREEN CONSTANTS
 *============================================================================*/
#define SCREEN_WIDTH     320
#define SCREEN_HEIGHT    200
#define SCREEN_STRIDE    80      /* Mode X: 320/4 = 80 bytes per row */

/*============================================================================
 * VRAM LAYOUT - Single page mode (no page flipping!)
 * Screen at 0x0000-0x3E7F (16000 bytes)
 * Cache starts at 0x3E80
 *============================================================================*/
#define SPRITE_CACHE     0x3E80  /* Sprite graphics storage (after screen) */
#define SCRATCH_BASE     0x4800  /* Background save area */

/* Sprite indices (each sprite is 320 bytes in Mode X format) */
#define SPRITE_PLAYER    0
#define SPRITE_EXHAUST1  1
#define SPRITE_EXHAUST2  2

/*============================================================================
 * GAMEPLAY CONSTANTS
 *============================================================================*/
#define PLAYER_SPEED     3
#define SCROLL_SPEED_FRAMES  4   /* Auto-scroll 1 pixel every N frames */

/*============================================================================
 * PALETTE - Space theme (256 colors)
 *============================================================================*/
static const uint8_t g_palette[768] = {
    /* 0: Black/transparent */
    0, 0, 0,
    /* 1-15: Stars (white to blue-white gradient) */
    63, 63, 63,  60, 60, 63,  56, 58, 63,  50, 55, 63,  45, 50, 60,
    40, 45, 55,  35, 40, 50,  30, 35, 45,  48, 48, 48,  40, 40, 40,
    32, 32, 32,  24, 24, 28,  16, 16, 20,   8,  8, 12,   4,  4,  8,
    /* 16-31: Blue nebula */
    0, 0, 4,   0, 0, 8,   0, 2, 12,  0, 4, 16,  0, 6, 22,  0, 10, 28,
    0, 14, 34, 0, 18, 40, 4, 22, 46, 8, 28, 52, 12, 34, 56, 18, 40, 58,
    24, 46, 60, 32, 52, 62, 40, 56, 63, 50, 60, 63,
    /* 32-47: Purple nebula */
    4, 0, 4,   8, 0, 8,   12, 2, 14, 16, 4, 20, 22, 6, 26, 28, 8, 32,
    34, 12, 40, 40, 16, 48, 46, 20, 54, 50, 26, 58, 54, 32, 60, 56, 40, 62,
    58, 48, 63, 60, 54, 63, 62, 58, 63, 63, 60, 63,
    /* 48-63: Red/orange nebula */
    4, 0, 0,   8, 0, 0,   14, 2, 0,  20, 4, 0,  26, 8, 0,  32, 12, 0,
    40, 16, 0, 48, 22, 0, 54, 28, 4, 58, 34, 8, 60, 42, 14, 62, 50, 22,
    63, 56, 32, 63, 60, 42, 63, 62, 52, 63, 63, 58,
    /* 64-79: Player ship (cyan/teal metallic) */
    0, 8, 12,  0, 12, 18, 0, 18, 26, 4, 24, 34, 8, 32, 42, 14, 40, 50,
    20, 48, 56, 28, 54, 60, 36, 58, 62, 46, 60, 63, 56, 62, 63, 16, 16, 20,
    24, 24, 32, 40, 40, 50, 8, 8, 16, 4, 4, 10,
    /* 80-95: Enemy (red/orange) - placeholder */
    16, 0, 0,  24, 4, 0,  32, 8, 0,  42, 12, 0, 52, 18, 0, 60, 24, 4,
    63, 32, 8, 63, 42, 16, 63, 52, 28, 63, 58, 42, 20, 0, 20, 32, 0, 32,
    44, 8, 44, 12, 12, 12, 24, 24, 24, 40, 40, 40,
    /* 96-111: Explosions - placeholder */
    63, 63, 63, 63, 63, 48, 63, 63, 32, 63, 58, 16, 63, 48, 8, 63, 38, 4,
    63, 28, 0,  58, 20, 0, 50, 14, 0, 40, 10, 4, 30, 8, 8, 22, 6, 10,
    16, 4, 10, 12, 4, 8,  8, 2, 6,  4, 0, 4,
    /* 112-127: Bullets (cyan, pink) */
    0, 63, 63, 0, 56, 60, 0, 48, 54, 0, 40, 48, 63, 32, 63, 56, 24, 56,
    48, 16, 48, 40, 8, 40, 32, 63, 32, 24, 56, 24, 16, 48, 16, 8, 40, 8,
    63, 63, 0,  56, 56, 0, 48, 48, 0, 40, 40, 0,
    /* 128-143: Exhaust flames */
    63, 63, 63, 63, 63, 48, 63, 58, 32, 63, 48, 16, 63, 38, 8, 60, 28, 4,
    55, 20, 0, 48, 14, 0, 40, 10, 4, 32, 8, 8, 24, 6, 10, 18, 4, 10,
    12, 2, 8,  8, 2, 6,  4, 0, 4,  2, 0, 2,
    /* 144-255: Black (padding) */
    0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0,
    0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0,
    0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0,
    0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0,
    0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0,
    0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0,
    0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0,
    0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0,
    0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0,
    0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0,
    0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0, 0,0,0
};

/*============================================================================
 * SPRITE GRAPHICS - Mode X format: [mask][p0][p1][p2][p3] x 4 cols x 16 rows
 *============================================================================*/
#define M(m, p0, p1, p2, p3) (m), (p0), (p1), (p2), (p3)

/* Player ship - sleek cyan fighter pointing UP */
static const uint8_t g_sprite_player[320] = {
    /* Row 0-3: nose */
    M(0x00,0,0,0,0), M(0x06,0,70,70,0), M(0x06,0,70,70,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x0F,79,71,71,79), M(0x0F,79,71,71,79), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x0F,78,70,70,78), M(0x0F,78,70,70,78), M(0x00,0,0,0,0),
    M(0x02,0,79,0,0), M(0x0F,68,76,76,68), M(0x0F,68,76,76,68), M(0x04,0,0,79,0),
    /* Row 4-7: cockpit and wings */
    M(0x06,0,68,68,0), M(0x0F,67,77,77,67), M(0x0F,67,77,77,67), M(0x06,0,68,68,0),
    M(0x0E,0,79,70,79), M(0x0F,66,70,70,66), M(0x0F,66,70,70,66), M(0x07,79,70,79,0),
    M(0x0F,79,69,70,69), M(0x0F,65,69,69,65), M(0x0F,65,69,69,65), M(0x0F,69,70,69,79),
    M(0x0F,70,68,69,68), M(0x0F,64,68,68,64), M(0x0F,64,68,68,64), M(0x0F,68,69,68,70),
    /* Row 8-11: wing body */
    M(0x0F,71,67,68,67), M(0x0F,65,67,67,65), M(0x0F,65,67,67,65), M(0x0F,67,68,67,71),
    M(0x0F,72,66,67,66), M(0x0F,66,66,66,66), M(0x0F,66,66,66,66), M(0x0F,66,67,66,72),
    M(0x0F,73,65,66,65), M(0x0F,67,65,65,67), M(0x0F,67,65,65,67), M(0x0F,65,66,65,73),
    M(0x0F,74,64,65,79), M(0x0F,68,64,64,68), M(0x0F,68,64,64,68), M(0x0F,79,65,64,74),
    /* Row 12-15: engines */
    M(0x06,0,79,79,0), M(0x0F,69,79,79,69), M(0x0F,69,79,79,69), M(0x06,0,79,79,0),
    M(0x06,0,78,78,0), M(0x0F,70,78,78,70), M(0x0F,70,78,78,70), M(0x06,0,78,78,0),
    M(0x00,0,0,0,0), M(0x0F,79,64,64,79), M(0x0F,79,64,64,79), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x06,0,79,79,0), M(0x06,0,79,79,0), M(0x00,0,0,0,0)
};

/* Exhaust flame frame 1 */
static const uint8_t g_sprite_exhaust1[320] = {
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    /* Row 12-15: flame */
    M(0x00,0,0,0,0), M(0x06,0,131,131,0), M(0x06,0,131,131,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x0F,133,130,130,133), M(0x0F,133,130,130,133), M(0x00,0,0,0,0),
    M(0x06,0,136,136,0), M(0x0F,134,129,129,134), M(0x0F,134,129,129,134), M(0x06,0,136,136,0),
    M(0x0E,0,138,137,136), M(0x0F,135,128,128,135), M(0x0F,135,128,128,135), M(0x07,136,137,138,0)
};

/* Exhaust flame frame 2 (longer) */
static const uint8_t g_sprite_exhaust2[320] = {
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0), M(0x00,0,0,0,0),
    /* Row 11-15: longer flame */
    M(0x00,0,0,0,0), M(0x06,0,132,132,0), M(0x06,0,132,132,0), M(0x00,0,0,0,0),
    M(0x00,0,0,0,0), M(0x0F,135,130,130,135), M(0x0F,135,130,130,135), M(0x00,0,0,0,0),
    M(0x06,0,137,137,0), M(0x0F,133,129,129,133), M(0x0F,133,129,129,133), M(0x06,0,137,137,0),
    M(0x0F,140,136,135,134), M(0x0F,132,128,128,132), M(0x0F,132,128,128,132), M(0x0F,134,135,136,140),
    M(0x0F,142,139,137,135), M(0x0F,134,129,129,134), M(0x0F,134,129,129,134), M(0x0F,135,137,139,142)
};

#undef M

/*============================================================================
 * GLOBAL STATE
 *============================================================================*/
static uint8_t g_running = 1;
static int16_t g_player_x = 152;   /* Screen X (0-303) */
static int16_t g_player_y = 160;   /* Screen Y (0-183) */
static uint8_t g_exhaust_frame = 0;
static uint8_t g_exhaust_tick = 0;
static uint16_t g_player_vram = 0;
static uint8_t g_player_drawn = 0;

/*============================================================================
 * HELPER FUNCTIONS
 *============================================================================*/

/* VRAM pointer */
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/**
 * Initialize Mode X (320x200x256, single page - NO page flipping)
 */
static void modex_init(void)
{
    union REGS regs;
    
    /* Set Mode 13h first via BIOS */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Disable Chain-4 (enable planar mode) */
    outp(0x3C4, 0x04);
    outp(0x3C5, 0x06);
    
    /* Clear all VRAM */
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);  /* All planes */
    _fmemset(g_vram, 0, 0xFFFF);
    
    /* Disable doubleword mode */
    outp(0x3D4, 0x14);
    outp(0x3D5, 0x00);
    
    /* Enable byte mode */
    outp(0x3D4, 0x17);
    outp(0x3D5, 0xE3);
    
    /* Standard 80-byte stride (no horizontal scrolling) */
    outp(0x3D4, 0x13);
    outp(0x3D5, 40);  /* 80/2 = 40 */
}

/**
 * Shutdown: restore text mode
 */
static void modex_shutdown(void)
{
    union REGS regs;
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
}

/**
 * Upload palette to VGA DAC
 */
static void upload_palette(void)
{
    uint16_t i;
    outp(0x3C8, 0);
    for (i = 0; i < 768; i++) {
        outp(0x3C9, g_palette[i]);
    }
}

/**
 * Draw random stars as background (single page, direct to screen)
 */
static void draw_starfield(void)
{
    uint16_t x, y;
    
    /* Draw pseudo-random stars directly to VRAM */
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            uint16_t seed = x * 37 + y * 73 + (x ^ y) * 13;
            if ((seed % 97) < 3) {
                /* Star colors 1-15 */
                uint8_t color = 1 + (seed % 15);
                uint8_t plane = x & 3;
                uint16_t offset = y * SCREEN_STRIDE + (x >> 2);
                
                outp(0x3C4, 0x02);
                outp(0x3C5, 1 << plane);
                g_vram[offset] = color;
            }
        }
    }
    
    /* Restore all planes */
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);
}

/**
 * Upload sprite to VRAM cache (plane 0 only for 4x capacity)
 */
static void upload_sprite(uint16_t cache_offset, const uint8_t *sprite_data)
{
    uint8_t __far *vram = (uint8_t __far *)0xA0000000L;
    
    /* Enable only plane 0 for writing */
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x01);
    
    /* Copy 320 bytes to VRAM */
    _fmemcpy(vram + cache_offset, sprite_data, 320);
    
    /* Restore all planes */
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);
}

/*============================================================================
 * MAIN
 *============================================================================*/
int main(void)
{
    uint16_t player_vram, exhaust_vram;
    uint16_t exhaust_sprite;
    
    /* Initialize keyboard */
    retro_keyboard_init();
    
    /* Initialize Mode X (single page, no page flipping) */
    modex_init();
    
    /* Upload palette */
    upload_palette();
    
    /* Draw starfield background directly to visible screen */
    draw_starfield();
    
    /* Upload sprites to VRAM cache */
    upload_sprite(SPRITE_CACHE + SPRITE_PLAYER * 320, g_sprite_player);
    upload_sprite(SPRITE_CACHE + SPRITE_EXHAUST1 * 320, g_sprite_exhaust1);
    upload_sprite(SPRITE_CACHE + SPRITE_EXHAUST2 * 320, g_sprite_exhaust2);
    
    /* Main game loop */
    while (g_running) {
        /* Poll keyboard */
        retro_keyboard_update();
        
        /* Check for ESC */
        if (retro_key_down(KEY_ESC)) {
            g_running = 0;
            break;
        }
        
        /* Player movement */
        if (retro_key_down(KEY_UP) || retro_key_down(KEY_W)) {
            if (g_player_y > 16) g_player_y -= PLAYER_SPEED;
        }
        if (retro_key_down(KEY_DOWN) || retro_key_down(KEY_S)) {
            if (g_player_y < 168) g_player_y += PLAYER_SPEED;
        }
        if (retro_key_down(KEY_LEFT) || retro_key_down(KEY_A)) {
            if (g_player_x > 0) g_player_x -= PLAYER_SPEED;
        }
        if (retro_key_down(KEY_RIGHT) || retro_key_down(KEY_D)) {
            if (g_player_x < 304) g_player_x += PLAYER_SPEED;
        }
        
        /* Update exhaust animation */
        g_exhaust_tick++;
        if (g_exhaust_tick >= 4) {
            g_exhaust_tick = 0;
            g_exhaust_frame = 1 - g_exhaust_frame;  /* Toggle 0/1 */
        }
        
        /* Calculate VRAM addresses (4-pixel aligned) */
        player_vram = (g_player_y * SCREEN_STRIDE) + (g_player_x >> 2);
        exhaust_vram = ((g_player_y + 16) * SCREEN_STRIDE) + (g_player_x >> 2);
        
        /* Wait for VBLANK */
        retro_vga_wait_vsync();
        
        /* Restore previous backgrounds */
        if (g_player_drawn) {
            modex_restore_bg_aligned(g_player_vram, SCRATCH_BASE, SCREEN_STRIDE);
            modex_restore_bg_aligned(g_player_vram + (16 * SCREEN_STRIDE), 
                                      SCRATCH_BASE + 64, SCREEN_STRIDE);
        }
        
        /* Save new backgrounds */
        modex_save_bg_aligned(player_vram, SCRATCH_BASE, SCREEN_STRIDE);
        modex_save_bg_aligned(exhaust_vram, SCRATCH_BASE + 64, SCREEN_STRIDE);
        
        /* Draw player ship */
        modex_sprite_blit_aligned(player_vram,
                                   SPRITE_CACHE + SPRITE_PLAYER * 320,
                                   SCREEN_STRIDE);
        
        /* Draw exhaust */
        exhaust_sprite = g_exhaust_frame ? SPRITE_EXHAUST2 : SPRITE_EXHAUST1;
        modex_sprite_blit_aligned(exhaust_vram,
                                   SPRITE_CACHE + exhaust_sprite * 320,
                                   SCREEN_STRIDE);
        
        g_player_vram = player_vram;
        g_player_drawn = 1;
    }
    
    /* Cleanup */
    retro_keyboard_shutdown();
    modex_shutdown();
    
    printf("SHMUP Demo - Press ESC to exit\n");
    printf("Use arrow keys or WASD to move\n");
    
    return 0;
}
