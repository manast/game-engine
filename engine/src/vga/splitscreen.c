/*
 * splitscreen.c - VGA hardware split screen implementation
 *
 * Programs the VGA Line Compare register (10 bits) spread across:
 *   - CRTC 0x18: bits 7-0  (Line Compare low byte)
 *   - CRTC 0x07: bit 4     (Line Compare bit 8)
 *   - CRTC 0x09: bit 6     (Line Compare bit 9)
 *
 * Also configures Attribute Controller register 0x10 bit 5 to reset
 * Pel Panning at the split line (so HUD is always pixel-aligned).
 */

#include <conio.h>
#include "retro/vga.h"
#include "retro/splitscreen.h"

void retro_splitscreen_set(uint16_t pixel_row, uint8_t double_scan)
{
    uint16_t scanline;
    uint8_t  lc_low, overflow_reg, max_scanline_reg;

    /* Line Compare is inclusive: address 0 takes effect after the compared
     * scanline. Program the last game scanline so pixel_row is the first HUD
     * row. In double-scan modes each logical pixel row occupies two scanlines. */
    if (pixel_row == 0) {
        scanline = 0;
    } else if (double_scan) {
        scanline = (pixel_row << 1) - 1;
    } else {
        scanline = pixel_row - 1;
    }

    /* --- CRTC 0x18: Line Compare low 8 bits --- */
    lc_low = (uint8_t)(scanline & 0xFF);
    outp(VGA_CRTC_INDEX, 0x18);
    outp(VGA_CRTC_DATA, lc_low);

    /* --- CRTC 0x07 (Overflow register): bit 4 = Line Compare bit 8 --- */
    outp(VGA_CRTC_INDEX, 0x07);
    overflow_reg = inp(VGA_CRTC_DATA);
    if (scanline & 0x100) {
        overflow_reg |= 0x10;       /* Set bit 4 */
    } else {
        overflow_reg &= ~0x10;      /* Clear bit 4 */
    }
    outp(VGA_CRTC_INDEX, 0x07);
    outp(VGA_CRTC_DATA, overflow_reg);

    /* --- CRTC 0x09 (Max Scanline): bit 6 = Line Compare bit 9 --- */
    outp(VGA_CRTC_INDEX, 0x09);
    max_scanline_reg = inp(VGA_CRTC_DATA);
    if (scanline & 0x200) {
        max_scanline_reg |= 0x40;   /* Set bit 6 */
    } else {
        max_scanline_reg &= ~0x40;  /* Clear bit 6 */
    }
    outp(VGA_CRTC_INDEX, 0x09);
    outp(VGA_CRTC_DATA, max_scanline_reg);

    /* --- Enable Pel Panning reset at split line ---
     * Attribute Controller register 0x10 (Mode Control), bit 5.
     * When set, Pel Panning resets to 0 below the split line,
     * ensuring the HUD is always pixel-aligned.
     *
     * AC access: read Input Status 1 to reset flip-flop, then
     * write index (with bit 5 set to keep display enabled),
     * then write data.
     */
    {
        uint8_t ac_mode;

        /* Reset AC flip-flop */
        inp(VGA_INPUT_STATUS_1);

        /* Read current AC Mode Control register (index 0x10) */
        outp(VGA_AC_INDEX, 0x10 | 0x20);  /* 0x20 keeps palette RAM active */
        ac_mode = inp(VGA_AC_DATA);

        /* Set bit 5: Pixel Panning Compatibility */
        ac_mode |= 0x20;

        /* Reset flip-flop again and write back */
        inp(VGA_INPUT_STATUS_1);
        outp(VGA_AC_INDEX, 0x10 | 0x20);
        outp(VGA_AC_INDEX, ac_mode);       /* AC data goes to same port */
    }
}

void retro_splitscreen_disable(void)
{
    uint8_t overflow_reg, max_scanline_reg;

    /* Set Line Compare to 0x3FF (above visible area = no split) */

    /* CRTC 0x18: low 8 bits = 0xFF */
    outp(VGA_CRTC_INDEX, 0x18);
    outp(VGA_CRTC_DATA, 0xFF);

    /* CRTC 0x07 bit 4 = 1 (bit 8 of 0x3FF) */
    outp(VGA_CRTC_INDEX, 0x07);
    overflow_reg = inp(VGA_CRTC_DATA);
    overflow_reg |= 0x10;
    outp(VGA_CRTC_INDEX, 0x07);
    outp(VGA_CRTC_DATA, overflow_reg);

    /* CRTC 0x09 bit 6 = 1 (bit 9 of 0x3FF) */
    outp(VGA_CRTC_INDEX, 0x09);
    max_scanline_reg = inp(VGA_CRTC_DATA);
    max_scanline_reg |= 0x40;
    outp(VGA_CRTC_INDEX, 0x09);
    outp(VGA_CRTC_DATA, max_scanline_reg);
}
