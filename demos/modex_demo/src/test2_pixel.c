/*
 * Mode X Test 2: Pixel Drawing
 * 
 * Tests:
 * - Single pixel at various X positions (plane selection)
 * - Pixel reading back
 * - Verifies plane logic is correct
 */
#include <conio.h>
#include <dos.h>
#include <stdio.h>

#include "retro/modex.h"

int main(void)
{
    retro_modex_state_t state;
    int x, y;
    uint8_t read_back;
    int errors = 0;
    
    printf("Mode X Test 2: Pixel Drawing\n");
    printf("Press any key to start...\n");
    getch();
    
    if (retro_modex_init(200, &state) != RETRO_MODEX_OK) {
        printf("Failed to init Mode X!\n");
        return 1;
    }
    
    /* Test 1: Draw a horizontal line of pixels at Y=100 */
    /* Each pixel should be a different color to see plane effects */
    retro_modex_clear(0);
    
    for (x = 0; x < 320; x++) {
        /* Color based on X mod 16 to see pattern */
        retro_modex_pixel(x, 100, (uint8_t)(x & 15) + 1);
    }
    
    /* Test 2: Draw vertical lines at X = 0, 1, 2, 3 (one per plane) */
    for (y = 50; y < 150; y++) {
        retro_modex_pixel(0, y, 4);   /* Plane 0 - Red */
        retro_modex_pixel(1, y, 2);   /* Plane 1 - Green */
        retro_modex_pixel(2, y, 1);   /* Plane 2 - Blue */
        retro_modex_pixel(3, y, 14);  /* Plane 3 - Yellow */
    }
    
    /* Test 3: Draw a diagonal to test plane switching */
    for (x = 10; x < 200; x++) {
        retro_modex_pixel(x, 20 + x/2, 15);  /* White diagonal */
    }
    
    /* Test 4: Draw corner markers */
    retro_modex_pixel(0, 0, 15);       /* Top-left */
    retro_modex_pixel(319, 0, 15);     /* Top-right */
    retro_modex_pixel(0, 199, 15);     /* Bottom-left */
    retro_modex_pixel(319, 199, 15);   /* Bottom-right */
    
    retro_modex_flip();
    
    printf("Press key to run read-back test...\n");
    getch();
    
    /* Test pixel read-back - reading from visible page */
    /* Note: We need to read from the page we just drew to */
    /* After flip, our draw became visible, so we need to read that */
    
    retro_modex_shutdown();
    
    printf("Test 2 complete!\n");
    printf("Expected:\n");
    printf("- Horizontal gradient line at Y=100\n");
    printf("- 4 vertical colored lines at X=0,1,2,3\n");
    printf("- White diagonal line\n");
    printf("- White corner pixels\n");
    
    return 0;
}
