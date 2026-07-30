/*
 * Retro Game Engine - Sprite Loading & Format Conversion
 * 
 * Converts sprites from disk planar format to strided RAM format suitable
 * for the sprite batch renderer. Provides palette remapping and horizontal
 * mirroring for multi-quadrant sprites.
 * 
 * DISK FORMAT (planar, per 16x16 quadrant):
 *   256 bytes = [plane0:64][plane1:64][plane2:64][plane3:64]
 *   Each plane: 16 rows × 4 bytes = 64 bytes
 *   Pixel position: plane * 64 + row * 4 + byte_col
 *   Screen column: byte_col * 4 + plane
 * 
 * RAM FORMAT (plane-major, per 16x16 quadrant):
 *   256 bytes = 16 rows × 16 columns (reordered for fast VGA blitting)
 *   Each row: 4 groups of 4 contiguous bytes, one group per VGA plane.
 *   Group 0 (plane 0): pixels 0,4,8,12   Group 1 (plane 1): pixels 1,5,9,13
 *   Group 2 (plane 2): pixels 2,6,10,14  Group 3 (plane 3): pixels 3,7,11,15
 *   Enables 286 word reads (2 pixels) or 386 dword reads (4 pixels at once).
 * 
 * SPRITE SIZES:
 *   16x16 = 1 quadrant (256 bytes)
 *   32x32 = 4 quadrants (1024 bytes) in TL, TR, BL, BR order
 *   Arbitrarily sized sprites composed of N quadrants
 * 
 * Usage:
 *   // Single 16x16 sprite (bullet)
 *   retro_sprite_planar_to_strided(src, dst, 256, 0);
 * 
 *   // 32x32 sprite with palette remap
 *   retro_sprite_planar_to_strided(src, dst, 1024, PLAYER_BANK_START);
 * 
 *   // Multi-frame: src has frame_count * quads * 256 bytes
 *   retro_sprite_load_frames(src, dst_array, 4, 8, BANK_START);
 * 
 *   // Horizontal mirror of a 4-quad sprite
 *   retro_sprite_mirror_quads(src_quads, dst_quads, 4);
 */
#ifndef RETRO_SPRITE_LOAD_H
#define RETRO_SPRITE_LOAD_H

#include <stdint.h>
#include "retro/base_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * SINGLE-QUADRANT CONVERSION
 *============================================================================*/

/**
 * Convert sprite data from disk planar format to strided RAM format.
 * 
 * Handles one or more contiguous 16x16 quadrants. Each quadrant is 256 bytes
 * in both formats. Applies optional palette remapping (color 0 preserved as
 * transparent).
 * 
 * @param src           Source data in planar format (far pointer)
 * @param dst           Destination buffer in strided format (far pointer)
 * @param byte_count    Total bytes to convert (256 per quadrant)
 * @param palette_offset  Added to non-zero pixels (0 = no remap)
 */
void retro_sprite_planar_to_strided(const uint8_t RETRO_FAR *src,
                                     uint8_t RETRO_FAR *dst,
                                     uint16_t byte_count,
                                     uint8_t palette_offset);

/*============================================================================
 * MULTI-FRAME LOADING
 *============================================================================*/

/**
 * Convert multi-frame, multi-quadrant sprite data from planar to strided.
 * 
 * Disk layout: frames are stored sequentially, each frame has quads_per_frame
 * quadrants in TL, TR, BL, BR order (256 bytes each).
 * 
 * Output layout: dst[quad][frame][256] — quad-first so frames are contiguous
 * per quadrant. This matches what composite actors expect: base pointer per
 * quad, then frame * 256 to index animation frames.
 * 
 * @param src               Source data in planar format (far pointer)
 * @param dst               Destination: flat buffer addressed as [quad][frame][256]
 * @param quads_per_frame   Quadrants per frame (e.g., 4 for 32x32)
 * @param frame_count       Number of animation frames
 * @param palette_offset    Added to non-zero pixels (0 = no remap)
 */
void retro_sprite_load_frames(const uint8_t RETRO_FAR *src,
                               uint8_t RETRO_FAR *dst,
                               uint8_t quads_per_frame,
                               uint8_t frame_count,
                               uint8_t palette_offset);

/*============================================================================
 * HORIZONTAL MIRRORING
 *============================================================================*/

/**
 * Create a horizontally mirrored copy of a multi-quadrant sprite.
 * 
 * For a 32x32 sprite (4 quadrants):
 *   Original:  [0=TL][1=TR]    Mirrored:  [1'=TL][0'=TR]
 *              [2=BL][3=BR]               [3'=BL][2'=BR]
 * 
 * Left-right quadrant pairs are swapped AND pixels within each quadrant
 * are horizontally flipped (column 0 <-> column 15).
 * 
 * Supports any grid of quadrants (2-wide):
 *   quad_count=2: [L][R] -> [R'][L']
 *   quad_count=4: 2x2 grid (as above)
 *   quad_count=6: 2x3 grid, etc.
 * 
 * @param src           Source quadrants (far pointer), 256 bytes each
 * @param dst           Destination quadrants (far pointer), 256 bytes each  
 * @param quad_count    Number of quadrants (must be even)
 * @param cols          Quadrant columns (2 for 32x32, must be 2)
 */
void retro_sprite_mirror_quads(const uint8_t RETRO_FAR *src,
                                uint8_t RETRO_FAR *dst,
                                uint8_t quad_count,
                                uint8_t cols);

/**
 * Convenience: mirror a 32x32 sprite (4 quadrants, 2 columns).
 * Equivalent to retro_sprite_mirror_quads(src, dst, 4, 2).
 */
void retro_sprite_mirror_32x32(const uint8_t RETRO_FAR *src,
                                uint8_t RETRO_FAR *dst);

/*============================================================================
 * IN-PLACE FORMAT CONVERSION
 *============================================================================*/

/**
 * Reorder linear-strided sprite data to plane-major layout in-place.
 * 
 * Use this for sprites built inline (e.g., procedurally generated) rather
 * than loaded from disk (disk sprites are converted to plane-major
 * automatically by retro_sprite_planar_to_strided).
 * 
 * Linear format:  pixels 0,1,2,3,4,5,...,15 sequentially per row
 * Plane-major:    [p0_cols][p1_cols][p2_cols][p3_cols] per row
 *                 where pN_cols = columns 0,4,8,12 for plane N
 * 
 * Operates on 16-byte rows. byte_count must be a multiple of 16.
 * 
 * @param data          Sprite data buffer (modified in-place, far pointer)
 * @param byte_count    Total bytes to reorder (typically 256 per 16x16 quadrant)
 */
void retro_sprite_linear_to_plane_major(uint8_t RETRO_FAR *data,
                                         uint16_t byte_count);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_SPRITE_LOAD_H */
