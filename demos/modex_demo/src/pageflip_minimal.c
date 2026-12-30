/*============================================================================
 * MINIMAL PAGE FLIP TEST WITH SPRITE RENDERING
 * 
 * Uses the engine's Mode X routines and actor-style sprite rendering.
 * Page flipping + 16x16 masked sprite that moves with arrow keys.
 *============================================================================*/

#include <dos.h>
#include <conio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "retro/modex.h"
#include "retro/modex_sprite_blit.h"
#include "retro/keyboard.h"

/*============================================================================
 * CONSTANTS
 *============================================================================*/
#define SCREEN_WIDTH     320
#define SCREEN_HEIGHT    200
#define SCREEN_STRIDE    80      /* 320 pixels / 4 planes = 80 bytes */

#define SPRITE_SIZE      16
#define BG_COLOR         1       /* Blue */
#define MOVE_SPEED       4       /* Must be multiple of 4 for X alignment */

/* VRAM locations for page flip (Mode X 200-line) */
#define PAGE0_OFFSET     MODEX_PAGE0_200    /* 0x0000 */
#define PAGE1_OFFSET     MODEX_PAGE1_200    /* 0x3E80 */

/* Sprite cache location (after both pages) */
#define SPRITE_CACHE     0x7D00  /* After Page 0 + Page 1 (16000 * 2 = 32000 = 0x7D00) */

/* Scratch buffers for background save (one per page) */
#define SCRATCH_PAGE0    (SPRITE_CACHE + 320)   /* 320 bytes per sprite in cache */
#define SCRATCH_PAGE1    (SCRATCH_PAGE0 + 64)   /* 64 bytes for 16x16 bg save */

/*============================================================================
 * SPRITE DATA - Simple 16x16 ship pointing up
 * Color 0 = transparent, uses cyan/blue colors (64-79 in VGA palette)
 *============================================================================*/
static const uint8_t g_sprite_ship[16][16] = {
    /* Row 0: nose tip */
    {0, 0, 0, 0, 0, 0, 0,70, 70, 0, 0, 0, 0, 0, 0, 0},
    /* Row 1 */
    {0, 0, 0, 0, 0, 0,71,70, 70,71, 0, 0, 0, 0, 0, 0},
    /* Row 2 */
    {0, 0, 0, 0, 0,72,70,69, 69,70,72, 0, 0, 0, 0, 0},
    /* Row 3 */
    {0, 0, 0, 0,73,70,69,68, 68,69,70,73, 0, 0, 0, 0},
    /* Row 4: cockpit */
    {0, 0, 0,74,70,69,68,15, 15,68,69,70,74, 0, 0, 0},
    /* Row 5: body */
    {0, 0,75,70,69,68,67,66, 66,67,68,69,70,75, 0, 0},
    /* Row 6 */
    {0,76,70,69,68,67,66,65, 65,66,67,68,69,70,76, 0},
    /* Row 7: wings start */
    {77,70,69,68,67,66,65,64, 64,65,66,67,68,69,70,77},
    /* Row 8 */
    {78,69,68,67,66,65,64,64, 64,64,65,66,67,68,69,78},
    /* Row 9 */
    {79,68,67,66,65,64,64,64, 64,64,64,65,66,67,68,79},
    /* Row 10 */
    {0,79,66,65,64,64,64,64, 64,64,64,64,65,66,79, 0},
    /* Row 11: engines */
    {0, 0,79,64,64,64,64,64, 64,64,64,64,64,79, 0, 0},
    /* Row 12 */
    {0, 0, 0,79,79,64,64,64, 64,64,64,79,79, 0, 0, 0},
    /* Row 13 */
    {0, 0, 0, 0, 0,79,64,64, 64,64,79, 0, 0, 0, 0, 0},
    /* Row 14: exhaust */
    {0, 0, 0, 0, 0, 0,79,64, 64,79, 0, 0, 0, 0, 0, 0},
    /* Row 15 */
    {0, 0, 0, 0, 0, 0, 0,79, 79, 0, 0, 0, 0, 0, 0, 0}
};

/*============================================================================
 * GLOBALS
 *============================================================================*/
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

static int16_t g_sprite_x = 152;   /* Sprite position (4-pixel aligned) */
static int16_t g_sprite_y = 92;

/*============================================================================
 * CLEAR A PAGE TO BACKGROUND COLOR
 *============================================================================*/
static void clear_page(uint16_t page_offset)
{
    uint16_t size = SCREEN_STRIDE * SCREEN_HEIGHT;
    
    /* Enable all planes */
    outp(0x3C4, 0x02);
    outp(0x3C5, 0x0F);
    
    _fmemset(g_vram + page_offset, BG_COLOR, size);
}

/*============================================================================
 * MAIN
 *============================================================================*/
int main(void)
{
    int running = 1;
    retro_modex_state_t state;
    int16_t old_sprite_x[2], old_sprite_y[2];  /* Previous position per page */
    uint16_t draw_page;
    uint16_t scratch_addr;
    int page_idx;
    
    printf("Minimal Page Flip + Sprite Test\n");
    printf("================================\n");
    printf("Using engine's Mode X and sprite blitters\n");
    printf("Arrow keys to move, ESC to quit\n");
    printf("Press any key to start...\n");
    getch();
    
    /* Initialize using engine's working Mode X init */
    retro_keyboard_init();
    retro_modex_init(200, &state);
    
    /* Clear both pages to background color */
    clear_page(state.draw_page);
    clear_page(state.visible_page);
    
    /* Upload sprite to VRAM cache */
    modex_upload_sprite_16x16(SPRITE_CACHE, g_sprite_ship, 0);
    
    /* Draw initial sprite on both pages (save bg first) */
    {
        uint16_t dest0 = PAGE0_OFFSET + (uint16_t)g_sprite_y * SCREEN_STRIDE + (g_sprite_x >> 2);
        uint16_t dest1 = PAGE1_OFFSET + (uint16_t)g_sprite_y * SCREEN_STRIDE + (g_sprite_x >> 2);
        
        /* Save background and draw sprite on page 0 */
        modex_save_bg_aligned(dest0, SCRATCH_PAGE0, SCREEN_STRIDE);
        modex_sprite_blit_aligned(dest0, SPRITE_CACHE, SCREEN_STRIDE);
        
        /* Save background and draw sprite on page 1 */
        modex_save_bg_aligned(dest1, SCRATCH_PAGE1, SCREEN_STRIDE);
        modex_sprite_blit_aligned(dest1, SPRITE_CACHE, SCREEN_STRIDE);
    }
    
    old_sprite_x[0] = old_sprite_x[1] = g_sprite_x;
    old_sprite_y[0] = old_sprite_y[1] = g_sprite_y;
    
    /*========================================================================
     * MAIN LOOP
     *========================================================================*/
    
    while (running) {
        /* Flip first - now draw_page is the page we're about to render */
        retro_modex_flip();

        /* Input */
        retro_keyboard_update();
        
        if (retro_key_down(KEY_ESC)) {
            running = 0;
            break;
        }
        
        if (retro_key_down(KEY_LEFT) && g_sprite_x > 0) {
            g_sprite_x -= MOVE_SPEED;
        }
        if (retro_key_down(KEY_RIGHT) && g_sprite_x < SCREEN_WIDTH - SPRITE_SIZE) {
            g_sprite_x += MOVE_SPEED;
        }
        if (retro_key_down(KEY_UP) && g_sprite_y > 0) {
            g_sprite_y -= 2;
        }
        if (retro_key_down(KEY_DOWN) && g_sprite_y < SCREEN_HEIGHT - SPRITE_SIZE) {
            g_sprite_y += 2;
        }
            
        /* Get current draw page info */
        draw_page = retro_modex_get_draw_page();
        page_idx = (draw_page == PAGE0_OFFSET) ? 0 : 1;
        scratch_addr = (page_idx == 0) ? SCRATCH_PAGE0 : SCRATCH_PAGE1;
        
        /* Calculate VRAM addresses */
        {
            uint16_t old_dest = draw_page + (uint16_t)old_sprite_y[page_idx] * SCREEN_STRIDE 
                              + (old_sprite_x[page_idx] >> 2);
            uint16_t new_dest = draw_page + (uint16_t)g_sprite_y * SCREEN_STRIDE 
                              + (g_sprite_x >> 2);
            
            /* Restore old background on this page */
            modex_restore_bg_aligned(old_dest, scratch_addr, SCREEN_STRIDE);
            
            /* Save new background */
            modex_save_bg_aligned(new_dest, scratch_addr, SCREEN_STRIDE);
            
            /* Draw sprite at new position */
            modex_sprite_blit_aligned(new_dest, SPRITE_CACHE, SCREEN_STRIDE);
        }
        
        /* Save position for next time we render to this page */
        old_sprite_x[page_idx] = g_sprite_x;
        old_sprite_y[page_idx] = g_sprite_y;
    }
    
    /* Cleanup */
    retro_keyboard_shutdown();
    retro_modex_shutdown();
    
    printf("Done.\n");
    
    return 0;
}
