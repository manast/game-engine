#ifndef RETRO_VGA_H
#define RETRO_VGA_H

#include "retro/base_types.h"

/*
 * VGA hardware constants and helper routines.
 * Targets 16-color planar modes with support for hardware scrolling.
 */

#define VGA_SEQ_INDEX       0x03C4
#define VGA_SEQ_DATA        0x03C5
#define VGA_SEQ_MAP_MASK    0x02    /* Sequencer Map Mask register index */
#define VGA_GRAPH_INDEX     0x03CE
#define VGA_GRAPH_DATA      0x03CF
#define VGA_CRTC_INDEX      0x03D4
#define VGA_CRTC_DATA       0x03D5
#define VGA_INPUT_STATUS_1  0x03DA
#define VGA_AC_INDEX        0x03C0  /* Attribute Controller index */
#define VGA_AC_DATA         0x03C1  /* Attribute Controller data (read only) */

#define VGA_SEGMENT         0xA000
#define VGA_VRAM_SIZE       (256UL * 1024UL)

/* Video mode identifiers */
#define VGA_MODE_TEXT       0x03
#define VGA_MODE_12H        0x12    /* 640x480x16 */
#define VGA_MODE_0DH        0x0D    /* 320x200x16 */

/* Set a standard BIOS video mode */
void retro_vga_set_mode(uint8_t mode);

/* Wait for vertical retrace (avoids tearing) */
void retro_vga_wait_vsync(void);

/* Set the display start address for hardware scrolling.
 * offset is in bytes from the start of VRAM. */
void retro_vga_set_display_start(uint16_t offset);

/* Page flip with correct CRTC latching timing.
 * Sets the display start address and waits for the VGA to actually latch it.
 * The VGA latches start address at the BEGINNING of vsync, so:
 * 1. Wait for current vsync
 * 2. Set CRTC registers
 * 3. Wait for vsync to end
 * 4. Wait for NEXT vsync start (NOW the flip is complete)
 * Returns after the flip is truly complete - safe to draw to the old page. */
void retro_vga_flip_to_page(uint16_t start_addr);

/* Set horizontal pixel pan (0-7 for 16-color planar modes only).
 * For Mode X (256-color), use retro_vga_set_pel_pan_modex() instead. */
void retro_vga_set_pixel_pan(uint8_t pixels);

/* Set horizontal pixel pan for Mode X (256-color).
 * pel_pan is 0-3 pixel offset. Hardware transform is applied internally
 * so all callers just pass logical pixel offset 0-3. */
void retro_vga_set_pel_pan_modex(uint8_t pel_pan);

/* Atomically set display start and pixel pan during VBLANK.
 * This avoids tearing by waiting for hblank between register writes.
 * For 16-color planar modes; pel_pan is 0-7. */
void retro_vga_set_scroll(uint16_t start_addr, uint8_t pel_pan);

/* Atomically set display start and pixel pan for Mode X (256-color).
 * pel_pan is 0-3 pixel offset. Hardware transform is applied internally. */
void retro_vga_set_scroll_modex(uint16_t start_addr, uint8_t pel_pan);

/* Clear the visible screen to a given 4-bit color index */
void retro_vga_clear_screen(uint8_t color_index);

/* Set up a tweaked 320x240 mode based on mode 12h (16 colors, planar) */
void retro_vga_set_mode_320x240_16(void);

/* Copy a planar rectangle entirely within VRAM (source/destination both in A000). */
void retro_vga_copy_rect_vram(uint16_t src_offset,
							  uint16_t dst_offset,
							  uint16_t width_bytes,
							  uint16_t height_lines,
							  uint16_t src_stride_bytes,
							  uint16_t dst_stride_bytes);

#endif /* RETRO_VGA_H */
