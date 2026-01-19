/*
 * Mode X Test 3: Single Sprite
 * 
 * Tests:
 * - Sprite upload (linear to planar conversion)
 * - Single sprite blit at X=0 (aligned)
 * - Single sprite blit at X=1,2,3 (plane rotation)
 * - Verifies plane rotation is working
 */
#include <conio.h>
#include <dos.h>
#include <stdio.h>
#include <string.h>

#include "retro/modex.h"

/* Simple 16x16 test sprite - checkerboard pattern */
/* Color 1 and 2 alternating, color 0 is transparent */
static uint8_t test_sprite[256];

#define SPRITE_ID 0

static void create_test_sprite(void)
{
    int x, y;
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            /* Checkerboard: color 1 or 2 based on position */
            uint8_t color = ((x ^ y) & 1) ? 1 : 2;
            
            /* Make border pixels bright for visibility */
            if (x == 0 || x == 15 || y == 0 || y == 15) {
                color = 15;  /* White border */
            }
            
            test_sprite[y * 16 + x] = color;
        }
    }
}

int main(void)
{
    retro_modex_state_t state;
    retro_modex_error_t err;
    int test_x;
    
    printf("Mode X Test 3: Single Sprite\n");
    printf("Press any key to start...\n");
    getch();
    
    if (retro_modex_init(200, &state) != RETRO_MODEX_OK) {
        printf("Failed to init Mode X!\n");
        return 1;
    }
    
    /* Create test sprite data */
    create_test_sprite();
    
    /* Upload sprite to cache */
    err = retro_modex_sprite_upload(SPRITE_ID, test_sprite, 16, 16);
    if (err != RETRO_MODEX_OK) {
        retro_modex_shutdown();
        printf("Failed to upload sprite! Error: %d\n", err);
        return 1;
    }
    
    /* Clear to dark blue background */
    retro_modex_clear(1);
    
    /* Draw sprite at different X positions to test plane rotation */
    /* X=0: No rotation needed */
    /* X=1: Rotate planes by 1 */
    /* X=2: Rotate planes by 2 */
    /* X=3: Rotate planes by 3 */
    /* X=4: Back to aligned (offset changes) */
    
    for (test_x = 0; test_x < 8; test_x++) {
        retro_modex_sprite_blit(test_x * 40, 50, SPRITE_ID, 0);
    }
    
    /* Draw another row with odd X positions */
    for (test_x = 0; test_x < 8; test_x++) {
        retro_modex_sprite_blit(test_x * 40 + 1, 100, SPRITE_ID, 0);
    }
    
    /* And one more row with X+2 */
    for (test_x = 0; test_x < 8; test_x++) {
        retro_modex_sprite_blit(test_x * 40 + 2, 150, SPRITE_ID, 0);
    }
    
    retro_modex_flip();
    
    printf("Press any key to exit...\n");
    getch();
    
    retro_modex_shutdown();
    
    printf("Test 3 complete!\n");
    printf("Expected:\n");
    printf("- Row 1 (Y=50): 8 sprites at X=0,40,80... (all aligned)\n");
    printf("- Row 2 (Y=100): 8 sprites at X=1,41,81... (offset by 1)\n");
    printf("- Row 3 (Y=150): 8 sprites at X=2,42,82... (offset by 2)\n");
    printf("All sprites should look identical (white border, checkerboard inside)\n");
    
    return 0;
}
