/*
 * Mode X Test 4: Masked Sprite
 * 
 * Tests:
 * - Sprite with transparency (color 0)
 * - Background shows through transparent pixels
 * - Sprite overlap with transparency
 */
#include <conio.h>
#include <dos.h>
#include <stdio.h>
#include <string.h>

#include "retro/modex.h"

/* 16x16 sprite with transparency - circle shape */
static uint8_t circle_sprite[256];

/* 16x16 solid background sprite */
static uint8_t bg_sprite[256];

#define CIRCLE_ID  0
#define BG_ID      1

static void create_circle_sprite(void)
{
    int x, y;
    int cx = 7, cy = 7;  /* Center */
    int r2 = 49;         /* Radius squared (7^2) */
    
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            int dx = x - cx;
            int dy = y - cy;
            int dist2 = dx*dx + dy*dy;
            
            if (dist2 <= r2) {
                /* Inside circle - bright color */
                circle_sprite[y * 16 + x] = 14;  /* Yellow */
            } else {
                /* Outside circle - transparent */
                circle_sprite[y * 16 + x] = 0;
            }
        }
    }
}

static void create_bg_sprite(void)
{
    int i;
    /* Solid red background */
    for (i = 0; i < 256; i++) {
        bg_sprite[i] = 4;  /* Red */
    }
}

int main(void)
{
    retro_modex_state_t state;
    retro_modex_error_t err;
    int x;
    
    printf("Mode X Test 4: Masked Sprite\n");
    printf("Press any key to start...\n");
    getch();
    
    if (retro_modex_init(200, &state) != RETRO_MODEX_OK) {
        printf("Failed to init Mode X!\n");
        return 1;
    }
    
    create_circle_sprite();
    create_bg_sprite();
    
    /* Upload sprites */
    err = retro_modex_sprite_upload(CIRCLE_ID, circle_sprite, 16, 16);
    if (err != RETRO_MODEX_OK) {
        retro_modex_shutdown();
        printf("Failed to upload circle sprite!\n");
        return 1;
    }
    
    err = retro_modex_sprite_upload(BG_ID, bg_sprite, 16, 16);
    if (err != RETRO_MODEX_OK) {
        retro_modex_shutdown();
        printf("Failed to upload bg sprite!\n");
        return 1;
    }
    
    /* Clear to blue background */
    retro_modex_clear(1);
    
    /* Draw a row of background sprites */
    for (x = 0; x < 20; x++) {
        retro_modex_sprite_blit(x * 16, 92, BG_ID, 0);
    }
    
    /* Draw circles on top using MASKED blit */
    /* Transparency should let red background show through */
    for (x = 0; x < 10; x++) {
        retro_modex_sprite_blit_masked(x * 32 + 8, 92, CIRCLE_ID, 0);
    }
    
    /* Draw overlapping circles to test transparency overlap */
    retro_modex_sprite_blit_masked(100, 50, CIRCLE_ID, 0);
    retro_modex_sprite_blit_masked(108, 50, CIRCLE_ID, 0);
    retro_modex_sprite_blit_masked(116, 50, CIRCLE_ID, 0);
    
    /* Non-masked version for comparison - should overwrite background */
    retro_modex_sprite_blit(100, 150, CIRCLE_ID, 0);
    
    retro_modex_flip();
    
    printf("Press any key to exit...\n");
    getch();
    
    retro_modex_shutdown();
    
    printf("Test 4 complete!\n");
    printf("Expected:\n");
    printf("- Row of red squares with yellow circles on top (Y=92)\n");
    printf("- Blue background visible through circle edges\n");
    printf("- Overlapping circles at Y=50\n");
    printf("- Non-masked sprite at Y=150 (black corners visible)\n");
    
    return 0;
}
