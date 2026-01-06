/**
 * Shared definitions for the low-level planar blitter.
 */
#ifndef RETRO_SPRITE_BLITTER_H
#define RETRO_SPRITE_BLITTER_H

#include "retro/base_types.h"
#include "retro/sprite_cache.h"

/* ============================================================================
 * LEGACY BLITTER - Separate mask and plane data
 * ============================================================================ */

typedef struct RetroSpriteBlitCommand {
    uint16_t width_bytes;
    uint16_t height_lines;
    uint16_t dest_stride_bytes;
    uint16_t dest_segment;
    uint16_t dest_offset;
    const uint8_t RETRO_FAR *mask;
    const uint8_t RETRO_FAR *planes[RETRO_SPRITE_MAX_PLANES];
} RetroSpriteBlitCommand;

#if defined(__WATCOMC__)
#pragma aux retro_sprite_masked_blit_planar parm caller [] modify [ax bx cx dx si di es]
#endif
void retro_sprite_masked_blit_planar(const RetroSpriteBlitCommand *cmd);


/* ============================================================================
 * FAST BLITTER - Interleaved format for minimal overhead
 * ============================================================================
 *
 * Interleaved sprite format (256 bytes total for 16x16 sprite):
 *   Plane 0: 64 bytes = [mask0, pix0, mask1, pix1] x 16 rows
 *   Plane 1: 64 bytes
 *   Plane 2: 64 bytes
 *   Plane 3: 64 bytes
 *
 * This format allows the inner loop to use lodsb for both mask and pixel,
 * eliminating segment switches and memory pointer reloads.
 *
 * Performance: ~5 instructions per byte vs ~15+ in legacy blitter.
 */

#if defined(__WATCOMC__)
#pragma aux retro_fast_masked_blit parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_vram_save_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_vram_restore_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#endif

/**
 * Fast masked blit using interleaved sprite data format.
 * @param dest_offset  VRAM offset for top-left of sprite
 * @param sprite_data  Far pointer to 256-byte interleaved sprite data
 */
void retro_fast_masked_blit(uint16_t dest_offset, 
                            const uint8_t RETRO_FAR *sprite_data);

/**
 * Save 16x16 background from screen to scratch buffer using Write Mode 1.
 * All 4 planes copied simultaneously via VGA latches.
 * @param screen_offset   Source offset (visible screen, SCREEN_STRIDE between rows)
 * @param scratch_offset  Destination offset (packed, 32 bytes total)
 */
void retro_vram_save_16x16(uint16_t screen_offset, uint16_t scratch_offset);

/**
 * Restore 16x16 background from scratch buffer to screen using Write Mode 1.
 * @param scratch_offset  Source offset (packed, 32 bytes)
 * @param screen_offset   Destination offset (visible screen)
 */
void retro_vram_restore_16x16(uint16_t scratch_offset, uint16_t screen_offset);


/* ============================================================================
 * SPRITE DATA CONVERSION
 * ============================================================================ */

/**
 * Convert separate mask+planes to interleaved format.
 * Output is 256 bytes: [plane0:64][plane1:64][plane2:64][plane3:64]
 * Each plane: [mask0,pix0,mask1,pix1] x 16 rows
 *
 * @param mask     32-byte mask (2 bytes x 16 rows)
 * @param planes   4 plane pointers, each 32 bytes (2 bytes x 16 rows)
 * @param out      Output buffer (256 bytes minimum)
 */
void retro_sprite_interleave(const uint8_t RETRO_FAR *mask,
                             const uint8_t RETRO_FAR *planes[4],
                             uint8_t RETRO_FAR *out);

#endif /* RETRO_SPRITE_BLITTER_H */
