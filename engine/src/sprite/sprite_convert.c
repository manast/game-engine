/*
 * Sprite data conversion utilities.
 * Converts between different sprite data formats for optimal blitting.
 */
#include <string.h>
#include "retro/sprite_blitter.h"

/*
 * Convert separate mask+planes to interleaved format.
 *
 * Input format (legacy):
 *   mask[32]    = 2 bytes x 16 rows
 *   plane[i][32] = 2 bytes x 16 rows per plane
 *
 * Output format (interleaved):
 *   For each plane (64 bytes):
 *     For each row (4 bytes):
 *       [mask_byte0, pixel_byte0, mask_byte1, pixel_byte1]
 *   Total: 256 bytes
 *
 * This format allows the blitter to use lodsb for sequential
 * mask and pixel bytes without segment switches.
 */
void retro_sprite_interleave(const uint8_t RETRO_FAR *mask,
                             const uint8_t RETRO_FAR *planes[4],
                             uint8_t RETRO_FAR *out)
{
    uint8_t plane, row;
    uint8_t RETRO_FAR *dst = out;
    
    for (plane = 0; plane < 4; plane++) {
        const uint8_t RETRO_FAR *plane_data = planes[plane];
        
        for (row = 0; row < 16; row++) {
            uint16_t mask_idx = row * 2;
            
            /* Byte 0: mask, pixel */
            *dst++ = mask[mask_idx];
            *dst++ = plane_data ? plane_data[mask_idx] : 0;
            
            /* Byte 1: mask, pixel */
            *dst++ = mask[mask_idx + 1];
            *dst++ = plane_data ? plane_data[mask_idx + 1] : 0;
        }
    }
}
