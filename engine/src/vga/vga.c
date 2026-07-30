#include <dos.h>
#include <conio.h>
#include <i86.h>
#include <string.h>

#include "retro/vga.h"

/*
 * Mode X pel pan hardware transform.
 * Converts logical pixel offset (0-3) to the VGA AC register value.
 * Currently identity (0-3). Change to (x << 1) if VGA hardware requires
 * doubled values (0,2,4,6) — this is the SINGLE place to change.
 */
#define MODEX_PEL_PAN_HW(x)  ((uint8_t)((x) & 0x03))

static void retro_vga_internal_prepare_linear_write(void)
{
    outp(VGA_GRAPH_INDEX, 0x05);
    outp(VGA_GRAPH_DATA, 0x00);
    outp(VGA_GRAPH_INDEX, 0x03);
    outp(VGA_GRAPH_DATA, 0x00);
    outp(VGA_GRAPH_INDEX, 0x08);
    outp(VGA_GRAPH_DATA, 0xFF);
}

static void retro_vga_internal_select_plane(uint8_t plane)
{
    uint8_t mask = (uint8_t)(1u << (plane & 3));
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, mask);
    outp(VGA_GRAPH_INDEX, 0x04);
    outp(VGA_GRAPH_DATA, plane & 3);
}

void retro_vga_set_mode(uint8_t mode)
{
    union REGS regs;
    regs.h.ah = 0x00;
    regs.h.al = mode;
    int86(0x10, &regs, &regs);
}

void retro_vga_wait_vsync(void)
{
    /* Wait until not in vertical retrace */
    while ((inp(VGA_INPUT_STATUS_1) & 0x08) != 0) { }
    /* Wait until in vertical retrace */
    while ((inp(VGA_INPUT_STATUS_1) & 0x08) == 0) { }
}

void retro_vga_set_display_start(uint16_t offset)
{
    /* Disable interrupts for atomic CRTC update */
    _disable();

    /* High byte of start address -> CRTC register 0x0C */
    outp(VGA_CRTC_INDEX, 0x0C);
    outp(VGA_CRTC_DATA, (uint8_t)(offset >> 8));

    /* Low byte of start address -> CRTC register 0x0D */
    outp(VGA_CRTC_INDEX, 0x0D);
    outp(VGA_CRTC_DATA, (uint8_t)(offset & 0xFF));

    _enable();
}

void retro_vga_flip_to_page(uint16_t start_addr)
{
    /* Queue the start address while the current page is still displayed. The
     * CRTC latches it at the beginning of the next vertical retrace. */
    retro_vga_set_display_start(start_addr);

    /* Return at that retrace, after the queued page has become visible. */
    retro_vga_wait_vsync();
}

void retro_vga_set_scroll(uint16_t start_addr, uint8_t pel_pan)
{
    /*
     * Atomically set both start address and pixel pan during VBLANK.
     * The VGA latches start address at start of each scanline, so we must
     * update both bytes while the beam is in horizontal or vertical retrace.
     * 
     * We write: high byte, wait for hblank, low byte, then pel pan.
     */
    _disable();
    
    /* Write high byte first */
    outp(VGA_CRTC_INDEX, 0x0C);
    outp(VGA_CRTC_DATA, (uint8_t)(start_addr >> 8));
    
    /* Wait for horizontal retrace to ensure safe window */
    while ((inp(VGA_INPUT_STATUS_1) & 0x01) != 0) { } /* Wait until not in hblank */
    while ((inp(VGA_INPUT_STATUS_1) & 0x01) == 0) { } /* Wait until in hblank */
    
    /* Now write low byte during hblank */
    outp(VGA_CRTC_INDEX, 0x0D);
    outp(VGA_CRTC_DATA, (uint8_t)(start_addr & 0xFF));
    
    /* Set pixel pan (Attribute Controller index 0x13) */
    inp(VGA_INPUT_STATUS_1);  /* Reset flip-flop */
    outp(0x03C0, 0x13 | 0x20);
    outp(0x03C0, pel_pan & 0x07);
    
    _enable();
}

void retro_vga_set_scroll_modex(uint16_t start_addr, uint8_t pel_pan)
{
    /*
     * Mode X scroll: set start address + pel pan atomically during HBLANK.
     * pel_pan is 0-3 logical pixel offset; MODEX_PEL_PAN_HW applies
     * any hardware-specific transform.
     */
    _disable();

    /* Write high byte first */
    outp(VGA_CRTC_INDEX, 0x0C);
    outp(VGA_CRTC_DATA, (uint8_t)(start_addr >> 8));

    /* Wait for horizontal retrace */
    while ((inp(VGA_INPUT_STATUS_1) & 0x01) != 0) { }
    while ((inp(VGA_INPUT_STATUS_1) & 0x01) == 0) { }

    /* Write low byte */
    outp(VGA_CRTC_INDEX, 0x0D);
    outp(VGA_CRTC_DATA, (uint8_t)(start_addr & 0xFF));

    /* Set pixel pan (Attribute Controller index 0x13) */
    inp(VGA_INPUT_STATUS_1);  /* Reset flip-flop */
    outp(0x03C0, 0x13 | 0x20);
    outp(0x03C0, MODEX_PEL_PAN_HW(pel_pan));

    _enable();
}

void retro_vga_set_pel_pan_modex(uint8_t pel_pan)
{
    /* Set Mode X horizontal pixel pan (AC index 0x13).
     * pel_pan is 0-3 logical pixel offset. */
    inp(VGA_INPUT_STATUS_1);  /* Reset flip-flop */
    outp(0x03C0, 0x13 | 0x20);  /* Index 0x13, keep palette enabled */
    outp(0x03C0, MODEX_PEL_PAN_HW(pel_pan));
}

void retro_vga_set_pixel_pan(uint8_t pixels)
{
    /* Horizontal Pixel Panning Register (Attribute Controller index 0x13) */
    /* Must read Input Status 1 first to reset flip-flop */
    inp(VGA_INPUT_STATUS_1);
    outp(0x03C0, 0x13 | 0x20);  /* Index 0x13, keep palette enabled */
    outp(0x03C0, pixels & 0x07);
}

void retro_vga_clear_screen(uint8_t color_index)
{
    uint8_t RETRO_FAR *vram = (uint8_t RETRO_FAR *)0xA0000000UL;
    uint16_t i;

    /* Enable all planes for writing */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);

    /* Set up Set/Reset to fill with color */
    outp(VGA_GRAPH_INDEX, 0x00);  /* Set/Reset Register */
    outp(VGA_GRAPH_DATA, color_index & 0x0F);

    outp(VGA_GRAPH_INDEX, 0x01);  /* Enable Set/Reset */
    outp(VGA_GRAPH_DATA, 0x0F);

    outp(VGA_GRAPH_INDEX, 0x08);  /* Bit Mask */
    outp(VGA_GRAPH_DATA, 0xFF);

    /* Write to all VRAM (256KB = 65536 bytes per pass, but visible ~38KB for 640x480) */
    for (i = 0; i < 38400U; ++i) {
        vram[i] = 0xFF;
    }

    /* Disable Set/Reset */
    outp(VGA_GRAPH_INDEX, 0x01);
    outp(VGA_GRAPH_DATA, 0x00);
}

void retro_vga_set_mode_320x240_16(void)
{
    /*
     * Start with mode 12h (640x480x16) and tweak CRTC for 320x240.
     * This is a simplified approach; production code would program
     * all CRTC registers precisely for the desired timing.
     */
    retro_vga_set_mode(VGA_MODE_12H);

    /* For now, just set mode 12h and rely on logical width = 40 bytes.
     * A full 320x240 tweak requires more CRTC programming.
     * TODO: Add full CRTC timing setup for true 320x240 low-res mode.
     */
}

void retro_vga_copy_rect_vram(uint16_t src_offset,
                              uint16_t dst_offset,
                              uint16_t width_bytes,
                              uint16_t height_lines,
                              uint16_t src_stride_bytes,
                              uint16_t dst_stride_bytes)
{
    uint8_t plane;
    uint16_t row;
    uint8_t RETRO_FAR *vram = (uint8_t RETRO_FAR *)0xA0000000UL;

    if (width_bytes == 0 || height_lines == 0) {
        return;
    }

    retro_vga_internal_prepare_linear_write();

    for (plane = 0; plane < 4; ++plane) {
        retro_vga_internal_select_plane(plane);
        for (row = 0; row < height_lines; ++row) {
            uint16_t src_off = src_offset + (uint16_t)(row * src_stride_bytes);
            uint16_t dst_off = dst_offset + (uint16_t)(row * dst_stride_bytes);
            _fmemcpy(vram + dst_off, vram + src_off, width_bytes);
        }
    }
}
