/**
 * @file line_scroll.h
 * @brief Per-line scrolling from system RAM: floors, water, raster waves
 *
 * Every screen line is copied from its own source row at its own pixel
 * offset. That gives perspective floors, rippling reflections and any other
 * per-line effect, at 32 bits per write and one-pixel precision.
 *
 * Source rows are planar: plane_pitch bytes of plane 0, then plane 1, 2, 3.
 * For a repeating texture W pixels wide, make plane_pitch at least
 * W / 4 + RETRO_LINE_BYTES + 1 and repeat the texture into the extra bytes.
 * Then keep x in 0..W-1.
 *
 * Lines are drawn at a dword address, before any fine scroll. On a page shown
 * from a later byte, or with a pel pan, start each line that many pixels
 * earlier. A retro_ring_t gives both: RETRO_RING_LINES() and `lead`.
 */

#ifndef RETRO_LINE_SCROLL_H
#define RETRO_LINE_SCROLL_H

#include <stdint.h>

#if !defined(__WATCOMC__) && !defined(__far)
#define __far
#endif

typedef struct {
    const uint8_t __far *row;       /**< Plane 0 of the source row */
    uint16_t plane_pitch;           /**< Bytes from one plane to the next */
    uint16_t x;                     /**< First source pixel shown */
} retro_line_t;

/** A line is 21 cells of 4 bytes, 16 pixels each. */
#define RETRO_LINE_CELLS     21
#define RETRO_LINE_BYTES     (RETRO_LINE_CELLS * 4)
#define RETRO_LINE_ALL_CELLS 0x1FFFFFUL

/**
 * Draw lines at dest_vram, which must be a multiple of 4, as must be the
 * stride: every 32-bit write is then aligned, also at the 64 KB wrap.
 *
 * With `cells`, only the cells whose bit is set in cells[row] are drawn. That
 * is for lines that mostly keep their place in a scrolling page. A null
 * pointer draws whole lines. Leaves all planes enabled. Not reentrant.
 */
void modex_draw_lines(const retro_line_t __far *lines,
                      const uint32_t __far *cells, uint16_t rows,
                      uint16_t dest_vram, uint16_t stride);

#ifdef __WATCOMC__
#pragma aux modex_draw_lines parm caller [] modify [ax bx cx dx si di es]
#endif

#endif /* RETRO_LINE_SCROLL_H */
