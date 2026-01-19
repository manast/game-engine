/*
 * Mode X Test 5c: Absolute Minimum Mode X Test
 * 
 * Just tests if we can set Mode X and write pixels correctly
 */
#include <conio.h>
#include <dos.h>
#include <stdio.h>
#include <stdint.h>

#define VGA_SEQ_INDEX   0x3C4
#define VGA_SEQ_DATA    0x3C5
#define VGA_GC_INDEX    0x3CE
#define VGA_GC_DATA     0x3CF
#define VGA_CRTC_INDEX  0x3D4
#define VGA_CRTC_DATA   0x3D5

static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

int main(void)
{
    union REGS regs;
    uint16_t i;
    int x, y;
    uint8_t plane;
    uint16_t offset;
    
    printf("Mode X Test 5c: Minimum Test\n");
    printf("Press key to start...\n");
    getch();
    
    /* Step 1: Set Mode 13h via BIOS */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    printf("Mode 13h set. Press key to convert to Mode X...\n");
    getch();
    
    /* Step 2: Convert to Mode X (disable Chain-4) */
    
    /* Sequencer: Memory Mode - disable Chain-4, enable odd/even disable */
    outp(VGA_SEQ_INDEX, 0x04);
    outp(VGA_SEQ_DATA, 0x06);  /* Bit 3=0 (no chain4), Bit 2=1 (odd/even dis), Bit 1=1 (ext mem) */
    
    /* GC: Mode - disable odd/even */
    outp(VGA_GC_INDEX, 0x05);
    outp(VGA_GC_DATA, 0x00);
    
    /* GC: Miscellaneous - set A000 range, graphics mode */
    outp(VGA_GC_INDEX, 0x06);
    outp(VGA_GC_DATA, 0x05);
    
    /* CRTC: Underline Location - disable doubleword mode */
    outp(VGA_CRTC_INDEX, 0x14);
    outp(VGA_CRTC_DATA, 0x00);
    
    /* CRTC: Mode Control - byte mode */
    outp(VGA_CRTC_INDEX, 0x17);
    outp(VGA_CRTC_DATA, 0xE3);
    
    /* Step 3: Clear screen - write to ALL planes */
    outp(VGA_SEQ_INDEX, 0x02);  /* Map Mask register */
    outp(VGA_SEQ_DATA, 0x0F);   /* Enable all 4 planes */
    
    /* In Mode X: 320 pixels / 4 planes = 80 bytes per row */
    /* 200 rows × 80 bytes = 16000 bytes */
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 0;  /* Black */
    }
    
    printf("Mode X active. Screen should be black. Press key...\n");
    getch();
    
    /* Step 4: Fill screen with solid RED (all planes same value) */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);  /* All planes */
    
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 4;  /* Red */
    }
    
    printf("Should be solid RED. Press key...\n");
    getch();
    
    /* Step 5: Write different colors to different planes */
    /* This should create vertical stripes if working correctly */
    
    /* First clear */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 0;
    }
    
    /* Plane 0 (pixels 0,4,8,12...) = Red */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x01);
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 4;
    }
    
    /* Plane 1 (pixels 1,5,9,13...) = Green */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x02);
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 2;
    }
    
    /* Plane 2 (pixels 2,6,10,14...) = Blue */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x04);
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 1;
    }
    
    /* Plane 3 (pixels 3,7,11,15...) = Yellow */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x08);
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 14;
    }
    
    printf("Should be R-G-B-Y vertical stripes. Press key...\n");
    getch();
    
    /* Step 6: Draw a white rectangle using individual pixel writes */
    /* Rectangle from (100,50) to (200,150) */
    outp(VGA_SEQ_INDEX, 0x02);
    
    for (y = 50; y < 150; y++) {
        for (x = 100; x < 200; x++) {
            /* In Mode X: 
             * plane = x & 3
             * offset = y * 80 + (x >> 2)
             */
            plane = x & 3;
            offset = y * 80 + (x >> 2);
            
            /* Select only this pixel's plane */
            outp(VGA_SEQ_DATA, 1 << plane);
            
            g_vram[offset] = 15;  /* White */
        }
    }
    
    printf("Should see white rectangle on stripes. Press key to exit...\n");
    getch();
    
    /* Return to text mode */
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
    
    printf("Test complete!\n");
    printf("Step 4: Solid red = all planes work together\n");
    printf("Step 5: R-G-B-Y stripes = individual planes work\n");
    printf("Step 6: White rect = pixel-level plane selection works\n");
    
    return 0;
}
