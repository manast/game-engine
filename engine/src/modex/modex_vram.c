/**
 * @file modex_vram.c
 * @brief Mode X rectangle copies and uploads
 *
 * Kept apart from modex.c so that programs which only set the mode do not
 * link the sprite blitters these functions use.
 */
#include <dos.h>
#include <conio.h>
#include <string.h>
#include "retro/modex.h"
#include "retro/sprite_batch.h"
#include "retro/vga.h"

extern void modex_copy_rect_vram(uint16_t dest_offset,
                                 uint16_t src_offset,
                                 uint16_t width_bytes,
                                 uint16_t height_rows,
                                 uint16_t dest_stride,
                                 uint16_t src_stride);
#pragma aux modex_copy_rect_vram parm caller [] modify [ax bx cx dx si di es ds]

#define VGA_SEQ_RESET       0x00
#define VGA_SEQ_CLOCK       0x01
#define VGA_SEQ_MAP_MASK    0x02
#define VGA_SEQ_CHARMAP     0x03
#define VGA_SEQ_MEMORY      0x04
#define VGA_GC_INDEX        0x3CE
#define VGA_GC_DATA         0x3CF
#define VGA_GC_SET_RESET    0x00
#define VGA_GC_ENABLE_SR    0x01
#define VGA_GC_COLOR_CMP    0x02
#define VGA_GC_DATA_ROT     0x03
#define VGA_GC_READ_MAP     0x04
#define VGA_GC_MODE         0x05
#define VGA_GC_MISC         0x06
#define VGA_GC_COLOR_DONT   0x07
#define VGA_GC_BIT_MASK     0x08

static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

static void select_write_planes(uint8_t mask)
{
    outp(VGA_SEQ_INDEX, VGA_SEQ_MAP_MASK);
    outp(VGA_SEQ_DATA, mask);
}

static void select_read_plane(uint8_t plane)
{
    outp(VGA_GC_INDEX, VGA_GC_READ_MAP);
    outp(VGA_GC_DATA, plane);
}

/* ============================================================================
 * VRAM DIRECT ACCESS
 * ============================================================================ */

void retro_modex_vram_write(uint16_t dest_offset, uint8_t plane_mask,
                             const uint8_t *data, uint16_t count)
{
    select_write_planes(plane_mask);
    _fmemcpy(g_vram + dest_offset, data, count);
    select_write_planes(0x0F);
}

void retro_modex_vram_write_rect_planar(uint16_t dest_offset,
                                         const uint8_t *plane_major_data,
                                         uint16_t width_bytes,
                                         uint16_t height_rows,
                                         uint16_t dest_stride,
                                         uint16_t source_stride,
                                         uint16_t source_plane_stride)
{
    uint32_t source_span;
    uint16_t row;
    uint8_t plane;

    source_span = (uint32_t)source_stride * height_rows;
    if (!plane_major_data || !width_bytes || !height_rows ||
        width_bytes > source_stride ||
        source_span > source_plane_stride) return;

    if (source_stride == width_bytes &&
        source_span == source_plane_stride) {
        modex_restore_bg_ram_rect(
            dest_offset, (uint8_t __far *)plane_major_data,
            width_bytes, height_rows, dest_stride);
        return;
    }

    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x40);
    for (plane = 0; plane < 4; plane++) {
        const uint8_t *source = plane_major_data +
            (uint32_t)plane * source_plane_stride;

        select_write_planes((uint8_t)(1u << plane));
        for (row = 0; row < height_rows; row++) {
            _fmemcpy(g_vram + dest_offset + row * dest_stride,
                     source + row * source_stride, width_bytes);
        }
    }
    select_write_planes(0x0F);
}

void retro_modex_vram_read(uint16_t src_offset, uint8_t plane,
                            uint8_t *data, uint16_t count)
{
    select_read_plane(plane);
    _fmemcpy(data, g_vram + src_offset, count);
}

void retro_modex_vram_copy(uint16_t dest_offset, uint16_t src_offset,
                            uint16_t count)
{
    /* Use VGA latches for fast 4-plane copy */
    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x01);  /* Write Mode 1 */
    
    select_write_planes(0x0F);
    
    /* Read-modify-write: read loads latches, write copies them */
    while (count--) {
        volatile uint8_t temp = g_vram[src_offset++];
        g_vram[dest_offset++] = temp;
    }
    
    /* Back to Write Mode 0 */
    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x00);
}

void retro_modex_vram_copy_rect(uint16_t dest_offset,
                                uint16_t src_offset,
                                uint16_t width_bytes,
                                uint16_t height_rows,
                                uint16_t dest_stride,
                                uint16_t src_stride)
{
    if (!width_bytes || !height_rows) return;
    modex_copy_rect_vram(dest_offset, src_offset,
                         width_bytes, height_rows,
                         dest_stride, src_stride);
}

void retro_modex_vram_copy_rect_unpanned(uint16_t dest_offset,
                                         uint16_t src_offset,
                                         uint16_t width_bytes,
                                         uint16_t height_rows,
                                         uint16_t dest_stride,
                                         uint16_t src_stride,
                                         uint8_t pel_pan)
{
    uint16_t row;
    uint16_t column;
    uint8_t dest_plane;

    pel_pan &= 3;
    if (!pel_pan) {
        retro_modex_vram_copy_rect(
            dest_offset, src_offset, width_bytes, height_rows,
            dest_stride, src_stride);
        return;
    }
    if (!width_bytes || !height_rows) return;

    outp(VGA_GC_INDEX, VGA_GC_ENABLE_SR);
    outp(VGA_GC_DATA, 0x00);
    outp(VGA_GC_INDEX, VGA_GC_DATA_ROT);
    outp(VGA_GC_DATA, 0x00);
    outp(VGA_GC_INDEX, VGA_GC_BIT_MASK);
    outp(VGA_GC_DATA, 0xFF);
    outp(VGA_GC_INDEX, VGA_GC_MODE);
    outp(VGA_GC_DATA, 0x40);

    for (dest_plane = 0; dest_plane < 4; dest_plane++) {
        uint8_t source_pixel = (uint8_t)(dest_plane + pel_pan);
        uint8_t source_plane = (uint8_t)(source_pixel & 3);
        uint8_t source_byte = (uint8_t)(source_pixel >> 2);

        select_read_plane(source_plane);
        select_write_planes((uint8_t)(1u << dest_plane));
        for (row = 0; row < height_rows; row++) {
            uint16_t src = (uint16_t)(
                src_offset + row * src_stride + source_byte);
            uint16_t dest = (uint16_t)(
                dest_offset + row * dest_stride);

            for (column = 0; column < width_bytes; column++) {
                volatile uint8_t value = g_vram[src + column];
                g_vram[dest + column] = value;
            }
        }
    }

    select_read_plane(0);
    select_write_planes(0x0F);
}
