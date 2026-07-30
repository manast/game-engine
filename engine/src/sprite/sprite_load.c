/*
 * Retro Game Engine - Sprite Loading & Format Conversion
 * 
 * Converts sprites from disk planar format to strided RAM format.
 * See sprite_load.h for format documentation.
 */
#include <string.h>
#include "retro/sprite_load.h"

/*
 * Core conversion: one 16x16 quadrant (256 bytes) from planar to plane-major.
 * 
 * Output format: plane-major (4 groups of 4 contiguous bytes per row).
 *   Group 0 (plane 0): columns 0,4,8,12   offsets 0-3
 *   Group 1 (plane 1): columns 1,5,9,13   offsets 4-7
 *   Group 2 (plane 2): columns 2,6,10,14  offsets 8-11
 *   Group 3 (plane 3): columns 3,7,11,15  offsets 12-15
 *
 * This enables word reads (286) or dword reads (386) in the ASM blitter.
 * 
 * Planar byte j maps to:
 *   plane     = j / 64
 *   in_plane  = j % 64
 *   row       = in_plane / 4
 *   byte_col  = in_plane % 4
 *   column    = byte_col * 4 + plane
 *   pm_group  = column % 4   (= plane)
 *   pm_pos    = column / 4   (= byte_col)
 *   dst index = row * 16 + pm_group * 4 + pm_pos
 */
static void convert_quad(const uint8_t RETRO_FAR *src,
                          uint8_t RETRO_FAR *dst,
                          uint8_t palette_offset)
{
    uint16_t j;
    
    for (j = 0; j < 256; j++) {
        uint8_t pixel = src[j];
        uint8_t plane    = (uint8_t)(j >> 6);         /* j / 64 */
        uint8_t in_plane = (uint8_t)(j & 63);         /* j % 64 */
        uint8_t row      = (uint8_t)(in_plane >> 2);   /* in_plane / 4 */
        uint8_t byte_col = (uint8_t)(in_plane & 3);    /* in_plane % 4 */
        uint8_t col      = (uint8_t)((byte_col << 2) + plane);
        
        /* Plane-major offset: group by VGA plane, position within group */
        uint8_t pm_group = (uint8_t)(col & 3);         /* VGA plane 0-3 */
        uint8_t pm_pos   = (uint8_t)(col >> 2);        /* Column 0-3 within plane */
        
        /* Remap palette: color 0 stays transparent */
        if (pixel != 0 && palette_offset != 0) {
            pixel = (uint8_t)(pixel + palette_offset);
        }
        
        dst[row * 16 + pm_group * 4 + pm_pos] = pixel;
    }
}

/*--------------------------------------------------------------------------*/

void retro_sprite_planar_to_strided(const uint8_t RETRO_FAR *src,
                                     uint8_t RETRO_FAR *dst,
                                     uint16_t byte_count,
                                     uint8_t palette_offset)
{
    uint16_t offset = 0;
    
    while (offset < byte_count) {
        convert_quad(src + offset, dst + offset, palette_offset);
        offset += 256;
    }
}

/*--------------------------------------------------------------------------*/

void retro_sprite_load_frames(const uint8_t RETRO_FAR *src,
                               uint8_t RETRO_FAR *dst,
                               uint8_t quads_per_frame,
                               uint8_t frame_count,
                               uint8_t palette_offset)
{
    uint8_t frame, quad;
    
    /*
     * Disk layout:  src[frame][quad][256] — frame-major
     * Output layout: dst[quad][frame][256] — quad-major
     * 
     * This transposition puts all frames for one quad contiguous in memory,
     * which is what composite actors expect: base_ptr + frame * 256.
     */
    for (frame = 0; frame < frame_count; frame++) {
        for (quad = 0; quad < quads_per_frame; quad++) {
            uint16_t src_idx = ((uint16_t)frame * quads_per_frame + quad);
            uint16_t dst_idx = ((uint16_t)quad * frame_count + frame);
            
            convert_quad(src + (uint32_t)src_idx * 256,
                         dst + (uint32_t)dst_idx * 256,
                         palette_offset);
        }
    }
}

/*--------------------------------------------------------------------------*/

void retro_sprite_mirror_quads(const uint8_t RETRO_FAR *src,
                                uint8_t RETRO_FAR *dst,
                                uint8_t quad_count,
                                uint8_t cols)
{
    uint8_t i;
    uint8_t rows_of_quads = (uint8_t)(quad_count / cols);
    
    for (i = 0; i < quad_count; i++) {
        uint8_t qrow = (uint8_t)(i / cols);
        uint8_t qcol = (uint8_t)(i % cols);
        uint8_t src_quad;
        uint8_t row, col;
        
        /* Swap left ↔ right within same quad-row */
        uint8_t mirrored_qcol = (uint8_t)(cols - 1 - qcol);
        src_quad = (uint8_t)(qrow * cols + mirrored_qcol);
        
        /* Copy with horizontal pixel flip within quadrant (plane-major) */
        for (row = 0; row < 16; row++) {
            for (col = 0; col < 16; col++) {
                uint8_t src_col = (uint8_t)(15 - col);
                uint8_t dst_pm = (uint8_t)((col & 3) * 4 + (col >> 2));
                uint8_t src_pm = (uint8_t)((src_col & 3) * 4 + (src_col >> 2));
                dst[i * 256 + row * 16 + dst_pm] = 
                    src[src_quad * 256 + row * 16 + src_pm];
            }
        }
    }
}

/*--------------------------------------------------------------------------*/

void retro_sprite_mirror_32x32(const uint8_t RETRO_FAR *src,
                                uint8_t RETRO_FAR *dst)
{
    retro_sprite_mirror_quads(src, dst, 4, 2);
}

/*--------------------------------------------------------------------------*/

void retro_sprite_linear_to_plane_major(uint8_t RETRO_FAR *data,
                                         uint16_t byte_count)
{
    uint16_t offset;
    
    for (offset = 0; offset < byte_count; offset += 16) {
        uint8_t temp[16];
        uint8_t i;
        
        /* Copy row to temp */
        for (i = 0; i < 16; i++) {
            temp[i] = data[offset + i];
        }
        
        /* Reorder: linear pixel[col] → plane_major[(col%4)*4 + col/4] */
        for (i = 0; i < 16; i++) {
            data[offset + (i & 3) * 4 + (i >> 2)] = temp[i];
        }
    }
}
