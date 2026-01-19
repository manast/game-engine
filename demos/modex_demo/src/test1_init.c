/*
 * Mode X Test 1: Basic Initialization and Page Flip
 * 
 * Tests:
 * - Mode X initialization (320x200)
 * - Clear screen to different colors
 * - Page flipping
 */
#include <conio.h>
#include <dos.h>
#include <stdio.h>

#include "retro/modex.h"

int main(void)
{
    retro_modex_state_t state;
    int frame = 0;
    uint8_t colors[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    int color_idx = 0;
    
    printf("Mode X Test 1: Init and Page Flip\n");
    printf("Press any key to start...\n");
    getch();
    
    /* Initialize Mode X */
    if (retro_modex_init(200, &state) != RETRO_MODEX_OK) {
        printf("Failed to init Mode X!\n");
        return 1;
    }
    
    /* Main loop - alternate colors on page flip */
    while (!kbhit()) {
        /* Clear back buffer to current color */
        retro_modex_clear(colors[color_idx]);
        
        /* Flip pages */
        retro_modex_flip();
        
        /* Change color every 30 frames */
        frame++;
        if (frame >= 30) {
            frame = 0;
            color_idx = (color_idx + 1) % 15;
        }
    }
    
    getch();  /* Consume the key */
    retro_modex_shutdown();
    
    printf("Test 1 complete!\n");
    printf("If you saw cycling colors, page flip works.\n");
    
    return 0;
}
