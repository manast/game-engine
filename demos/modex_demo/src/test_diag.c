/*
 * Mode X Diagnostic Test
 * 
 * Tests each step of Mode X init to find the issue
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
    int i, x, y;
    uint16_t offset;
    uint8_t plane;
    
    printf("Mode X Diagnostic Test\n");
    printf("Press key to start Mode 13h...\n");
    getch();
    
    /* Step 1: Set Mode 13h */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Draw something in Mode 13h first to verify */
    for (i = 0; i < 320; i++) {
        g_vram[100 * 320 + i] = (uint8_t)(i & 0xFF);
    }
    
    getch();
    
    /* ============================================ */
    /* MODE X CONVERSION - COMPREHENSIVE VERSION   */
    /* ============================================ */
    
    /* Step 2: Disable Chain-4 in Sequencer Memory Mode */
    outp(VGA_SEQ_INDEX, 0x04);  /* Memory Mode register */
    outp(VGA_SEQ_DATA, 0x06);   /* Bit 3=0 (no Chain4), Bit 2=1 (O/E disable), Bit 1=1 (ext mem) */
    
    /* Step 3: Disable odd/even in GC Mode register */
    outp(VGA_GC_INDEX, 0x05);   /* GC Mode register */
    outp(VGA_GC_DATA, 0x40);    /* Bit 6=1 (256 color shift), Bit 4=0 (no O/E), Write/Read mode 0 */
    
    /* Step 4: Set GC Miscellaneous - A000 map, graphics mode */
    outp(VGA_GC_INDEX, 0x06);   /* GC Misc register */
    outp(VGA_GC_DATA, 0x05);    /* Bits 3:2=01 (A000-BFFF), Bit 1=0 (no O/E), Bit 0=1 (graphics) */
    
    /* Step 5: Disable doubleword mode AND count-by-4 in CRTC Underline */
    outp(VGA_CRTC_INDEX, 0x14); /* Underline Location */
    outp(VGA_CRTC_DATA, 0x00);  /* Bit 6=0 (no DW), Bit 5=0 (no count by 4) */
    
    /* Step 6: Enable byte mode in CRTC Mode Control */
    outp(VGA_CRTC_INDEX, 0x17); /* Mode Control */
    outp(VGA_CRTC_DATA, 0xE3);  /* Bit 6=1 (byte mode), enable sync, etc */
    
    /* Now clear screen with all planes enabled */
    outp(VGA_SEQ_INDEX, 0x02);  /* Map Mask */
    outp(VGA_SEQ_DATA, 0x0F);   /* All planes */
    
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 0;
    }
    
    /* Draw test: vertical bars, each plane a different color */
    /* In Mode X: address = y * 80 + (x / 4), plane = x % 4 */
    
    /* Fill entire screen with red via plane 0 */
    outp(VGA_SEQ_INDEX, 0x02);  /* Select Map Mask register */
    outp(VGA_SEQ_DATA, 0x01);   /* Plane 0 only */
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 4;  /* Red */
    }
    
    /* Fill plane 1 with green */
    outp(VGA_SEQ_INDEX, 0x02);  /* Re-select Map Mask register */
    outp(VGA_SEQ_DATA, 0x02);   /* Plane 1 */
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 2;  /* Green */
    }
    
    /* Fill plane 2 with blue */
    outp(VGA_SEQ_INDEX, 0x02);  /* Re-select Map Mask register */
    outp(VGA_SEQ_DATA, 0x04);   /* Plane 2 */
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 1;  /* Blue */
    }
    
    /* Fill plane 3 with yellow */
    outp(VGA_SEQ_INDEX, 0x02);  /* Re-select Map Mask register */
    outp(VGA_SEQ_DATA, 0x08);   /* Plane 3 */
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 14; /* Yellow */
    }
    
    /* Expected: vertical stripes of red, green, blue, yellow */
    /* Each stripe 1 pixel wide, repeating every 4 pixels */
    
    getch();
    
    /* Now test single pixel drawing */
    outp(VGA_SEQ_INDEX, 0x02);  /* Select Map Mask */
    outp(VGA_SEQ_DATA, 0x0F);   /* All planes */
    
    /* Clear to black */
    for (i = 0; i < 16000; i++) {
        g_vram[i] = 0;
    }
    
    /* Draw a white pixel at x=0, y=50 (plane 0) */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x01);
    g_vram[50 * 80 + 0] = 15;
    
    /* Draw a white pixel at x=1, y=50 (plane 1) */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x02);
    g_vram[50 * 80 + 0] = 15;
    
    /* Draw a white pixel at x=2, y=50 (plane 2) */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x04);
    g_vram[50 * 80 + 0] = 15;
    
    /* Draw a white pixel at x=3, y=50 (plane 3) */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x08);
    g_vram[50 * 80 + 0] = 15;
    
    /* Draw a white pixel at x=4, y=50 (plane 0, next byte) */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x01);
    g_vram[50 * 80 + 1] = 15;
    
    /* Expected: 5 white pixels in a row starting at x=0, y=50 */
    
    getch();
    
    /* Return to text mode */
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
    
    printf("Test complete.\n");
    printf("First screen: If Mode X is correct, you should have seen\n");
    printf("  4 vertical stripes (red, green, blue, yellow) 1px wide each.\n");
    printf("Second screen: 5 white pixels in a horizontal row.\n");
    printf("\n");
    printf("If you saw diagonal lines or scrambled display,\n");
    printf("Mode X is not properly configured.\n");
    
    return 0;
}
