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
 * W / 4 + columns + 1 and repeat the texture into the extra bytes. Then keep
 * x in 0..W-1.
 *
 * Lines are drawn at a byte address, before any fine scroll. On a page shown
 * with a pel pan of 0-3, start each line that many pixels earlier. Otherwise
 * the pan is added on top and the line jumps back every fourth pixel.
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

/**
 * Draw `rows` lines of `columns` bytes at dest_vram. Leaves all planes
 * enabled. The stride must be a multiple of 4: every aligned 32-bit write is
 * then safe at the 64 KB wrap too.
 */
void modex_draw_lines(const retro_line_t __far *lines, uint16_t rows,
                      uint16_t dest_vram, uint16_t stride, uint16_t columns);

#ifdef __WATCOMC__
#pragma aux modex_draw_lines parm caller [] modify [ax bx cx dx si di es]
#endif

#endif /* RETRO_LINE_SCROLL_H */
