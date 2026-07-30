/*
 * Sprite data conversion utilities.
 * Converts between different sprite data formats for optimal blitting.
 */
#include <string.h>
#include "retro/sprite_blitter.h"

/* Forward declaration - full declaration in sprite_batch.h */
uint16_t sprite_encode_rle(const uint8_t RETRO_FAR *src, 
                           uint8_t RETRO_FAR *dst,
                           uint8_t transp);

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


/*
 * Convert a raw 16×16 sprite to RLE format.
 *
 * RLE format per row: [16-bit mask][visible pixels only, in order]
 * - Bit N of mask = 1 means pixel N is visible
 * - Only visible pixels are stored after mask, in order 0..15
 *
 * Input: 256 bytes (16 rows × 16 pixels, row-major)
 * Output: 32-288 bytes depending on transparency
 *   Best case (empty): 16 rows × 2 bytes = 32 bytes
 *   Worst case (full): 16 rows × 18 bytes = 288 bytes
 *
 * @param src       Source sprite data (256 bytes, row-major)
 * @param dst       Destination buffer (must be at least 288 bytes)
 * @param transp    Transparent color index (typically 0)
 * @return          Size of RLE data in bytes
 */
uint16_t sprite_encode_rle(const uint8_t RETRO_FAR *src, 
                           uint8_t RETRO_FAR *dst,
                           uint8_t transp)
{
    uint8_t RETRO_FAR *out = dst;
    uint16_t row;
    
    for (row = 0; row < 16; row++) {
        const uint8_t RETRO_FAR *row_src = src + (row * 16);
        uint16_t mask = 0;
        uint8_t visible_pixels[16];
        uint8_t visible_count = 0;
        uint8_t col;
        
        /* First pass: build mask and collect visible pixels */
        for (col = 0; col < 16; col++) {
            uint8_t pixel = row_src[col];
            if (pixel != transp) {
                mask |= (1U << col);
                visible_pixels[visible_count++] = pixel;
            }
        }
        
        /* Write mask (little-endian) */
        *out++ = (uint8_t)(mask & 0xFF);
        *out++ = (uint8_t)(mask >> 8);
        
        /* Write visible pixels */
        for (col = 0; col < visible_count; col++) {
            *out++ = visible_pixels[col];
        }
    }
    
    return (uint16_t)(out - dst);
}


/*
 * Convert a raw 16×16 sprite to MASKED format.
 *
 * MASKED FORMAT (288 bytes, fixed size):
 *   Bytes 0-31:   16 rows × 2-byte visibility masks
 *   Bytes 32-287: 16 rows × 16 pixels (raw sprite data copied)
 *
 * Unlike RLE which has variable size, MASKED format is always 288 bytes.
 * This makes array allocation and offset calculations simpler.
 *
 * @param src       Source sprite data (256 bytes, row-major)
 * @param dst       Destination buffer (must be exactly 288 bytes)
 * @param transp    Transparent color index (typically 0)
 * @return          Always 288
 */
uint16_t sprite_encode_masked(const uint8_t RETRO_FAR *src,
                               uint8_t RETRO_FAR *dst,
                               uint8_t transp)
{
    uint8_t RETRO_FAR *mask_ptr = dst;          /* Bytes 0-31: masks */
    uint8_t RETRO_FAR *plane_ptr[4];            /* Bytes 32-287: planar pixels */
    uint16_t row;
    uint8_t plane;
    
    /* Set up plane pointers: 64 bytes per plane after 32-byte mask header */
    for (plane = 0; plane < 4; plane++) {
        plane_ptr[plane] = dst + 32 + (plane * 64);
    }
    
    for (row = 0; row < 16; row++) {
        const uint8_t RETRO_FAR *row_src = src + (row * 16);
        uint8_t plane_masks[4] = {0, 0, 0, 0};
        uint8_t col;
        
        /* For each pixel, determine which plane it belongs to and build mask */
        for (col = 0; col < 16; col++) {
            uint8_t pixel = row_src[col];
            uint8_t p = col & 3;              /* Plane 0-3 */
            uint8_t byte_idx = col >> 2;      /* Byte within plane 0-3 */
            
            /* Write pixel to planar position */
            plane_ptr[p][row * 4 + byte_idx] = pixel;
            
            /* Set mask bit if not transparent */
            if (pixel != transp) {
                plane_masks[p] |= (1 << byte_idx);
            }
        }
        
        /* Write masks: [plane0|plane1] [plane2|plane3] as nibbles */
        *mask_ptr++ = (plane_masks[1] << 4) | plane_masks[0];
        *mask_ptr++ = (plane_masks[3] << 4) | plane_masks[2];
    }
    
    return 288;  /* Fixed size: 32 mask + 256 planar pixels */
}


/*
 * Convert a raw 16×16 sprite to MASKED386 format (optimized for 386+).
 *
 * MASKED386 FORMAT (320 bytes, fixed size):
 *   Bytes 0-15:   Plane 0 masks (16 rows, 1 byte each, low nibble)
 *   Bytes 16-31:  Plane 1 masks
 *   Bytes 32-47:  Plane 2 masks
 *   Bytes 48-63:  Plane 3 masks
 *   Bytes 64-319: Planar pixel data (4 planes × 64 bytes)
 *
 * The mask layout enables 32-bit loads to check 4 consecutive rows at once:
 *   mov eax, [si]         ; Load 4 row masks
 *   cmp eax, 0x0F0F0F0F   ; All solid?
 *   cmp eax, 0x00000000   ; All transparent?
 *
 * @param src       Source sprite data (256 bytes, row-major)
 * @param dst       Destination buffer (must be exactly 320 bytes)
 * @param transp    Transparent color index (typically 0)
 * @return          Always 320
 */
uint16_t sprite_encode_masked386(const uint8_t RETRO_FAR *src,
                                  uint8_t RETRO_FAR *dst,
                                  uint8_t transp)
{
    uint8_t RETRO_FAR *mask_ptr[4];   /* Bytes 0-63: masks per plane */
    uint8_t RETRO_FAR *plane_ptr[4];  /* Bytes 64-319: planar pixels */
    uint16_t row;
    uint8_t plane;
    
    /* Set up mask pointers: 16 bytes per plane */
    for (plane = 0; plane < 4; plane++) {
        mask_ptr[plane] = dst + (plane * 16);
    }
    
    /* Set up plane pixel pointers: 64 bytes per plane after 64-byte mask header */
    for (plane = 0; plane < 4; plane++) {
        plane_ptr[plane] = dst + 64 + (plane * 64);
    }
    
    for (row = 0; row < 16; row++) {
        const uint8_t RETRO_FAR *row_src = src + (row * 16);
        uint8_t plane_masks[4] = {0, 0, 0, 0};
        uint8_t col;
        
        /* For each pixel, determine which plane it belongs to and build mask */
        for (col = 0; col < 16; col++) {
            uint8_t pixel = row_src[col];
            uint8_t p = col & 3;              /* Plane 0-3 */
            uint8_t byte_idx = col >> 2;      /* Byte within plane 0-3 */
            
            /* Write pixel to planar position */
            plane_ptr[p][row * 4 + byte_idx] = pixel;
            
            /* Set mask bit if not transparent */
            if (pixel != transp) {
                plane_masks[p] |= (1 << byte_idx);
            }
        }
        
        /* Write one mask byte per plane (low nibble only) */
        for (plane = 0; plane < 4; plane++) {
            mask_ptr[plane][row] = plane_masks[plane];
        }
    }
    
    return 320;  /* Fixed size: 64 mask + 256 planar pixels */
}
