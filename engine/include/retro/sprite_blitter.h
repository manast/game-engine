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
#pragma aux retro_fast_opaque_blit_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_vram_save_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_vram_restore_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_vram_masked_blit_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_vram_masked_blit_batch parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_sprite_batch_update parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_vram_opaque_blit_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_vram_tile_fill_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_vram_tile_copy_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_vram_tile_copy_packed parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_vram_tile_copy_row parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux retro_vram_tile_copy_column parm caller [] modify [ax bx cx dx si di es ds]
#endif

/**
 * Fast masked blit using interleaved sprite data format.
 * @param dest_offset  VRAM offset for top-left of sprite
 * @param sprite_data  Far pointer to 256-byte interleaved sprite data
 */
void retro_fast_masked_blit(uint16_t dest_offset, 
                            const uint8_t RETRO_FAR *sprite_data);

/**
 * Fast opaque blit from RAM to VRAM (no masking).
 * For benchmark comparison with VRAM-cached tiles.
 * @param dest_offset  VRAM offset for top-left of tile
 * @param tile_data    Far pointer to 128-byte opaque tile data
 *                     Format: [pix0, pix1] x 16 rows x 4 planes
 */
void retro_fast_opaque_blit_16x16(uint16_t dest_offset, 
                                   const uint8_t RETRO_FAR *tile_data);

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
 * VRAM-TO-VRAM BLITTERS - Source in VRAM cache, no far pointer overhead
 * ============================================================================
 *
 * These blitters expect sprite/tile data to be pre-uploaded to VRAM cache
 * (offsets 0x2000+). Both source and destination are 16-bit offsets within
 * segment A000h, eliminating far pointer overhead entirely.
 *
 * Use retro_vram_masked_blit_16x16 for sprites with transparency.
 * Use retro_vram_opaque_blit_16x16 for solid tiles (2x faster, no masking).
 */

/**
 * Masked blit from VRAM cache to screen.
 * Source must be in interleaved format (256 bytes).
 * @param dest_offset  Screen offset (0x0000 - 0x1F3F)
 * @param src_offset   VRAM cache offset (0x2000+, interleaved format)
 */
void retro_vram_masked_blit_16x16(uint16_t dest_offset, uint16_t src_offset);

/**
 * BATCH masked blit - render multiple sprites with only 4 plane switches total!
 * 
 * For N sprites, this saves (4N - 4) plane switches compared to calling
 * retro_vram_masked_blit_16x16() N times. Each plane switch costs ~15 cycles.
 * 
 * Example: 10 sprites = 36 saved plane switches = ~540 cycles saved!
 * 
 * @param dest_offsets  Far pointer to array of screen offsets (one per sprite)
 * @param src_offsets   Far pointer to array of VRAM cache offsets (one per sprite)
 * @param count         Number of sprites to render
 * @param stride        Screen stride (e.g., 40, 42, 84 for different scroll modes)
 */
void retro_vram_masked_blit_batch(const uint16_t __far *dest_offsets,
                                   const uint16_t __far *src_offsets,
                                   uint16_t count,
                                   uint16_t stride);


/* ============================================================================
 * SPRITE BATCH UPDATE - Full render cycle with minimal plane switches
 * ============================================================================
 *
 * Complete sprite update cycle (restore → save → render) for multiple sprites
 * with only 4 plane switches total, regardless of sprite count!
 *
 * Traditional approach (per sprite):   12N plane switches for N sprites
 * Batch approach:                       4 plane switches total
 *
 * For 10 sprites: 120 → 4 plane switches = 96.7% reduction!
 */

/**
 * Sprite batch entry - one per sprite in the update batch.
 * 
 * Supports pixel-perfect positioning: when shift != 0, the sprite
 * spans 3 bytes horizontally instead of 2.
 */
typedef struct {
    uint16_t old_screen_offset;    /**< Previous position (for background restore) */
    uint16_t new_screen_offset;    /**< New position (for save + render) */
    uint16_t sprite_offset;        /**< VRAM cache offset (interleaved 256-byte data) */
    uint16_t scratch_offset;       /**< Background save buffer (48 bytes for shifted) */
    uint8_t  shift;                /**< Horizontal shift 0-7 (x & 7) */
    uint8_t  flags;                /**< BATCH_FLAG_SKIP_RESTORE, etc. */
} retro_sprite_batch_entry_t;

/**
 * Complete sprite update cycle with minimal plane switches.
 * 
 * Performs three phases:
 *   1. Restore ALL backgrounds (Write Mode 1 - all planes at once)
 *   2. Save ALL new backgrounds (Write Mode 1 - all planes at once)  
 *   3. Render ALL sprites (Write Mode 0 - 4 plane passes, batched)
 *
 * Only 4 plane switches total, regardless of sprite count!
 *
 * @param sprites  Far pointer to array of sprite batch entries
 * @param count    Number of sprites (entries in array)
 * @param stride   Screen stride (e.g., 40, 42, 84 for different scroll modes)
 */
void retro_sprite_batch_update(const retro_sprite_batch_entry_t __far *sprites,
                               uint16_t count,
                               uint16_t stride);


/**
 * @deprecated Use retro_vram_tile_copy_packed() instead - it's 2.2x faster!
 * 
 * Opaque blit from VRAM cache to screen (no masking).
 * Uses Write Mode 0 with 4 plane passes - SLOW (340 ticks).
 * 
 * retro_vram_tile_copy_packed() uses Write Mode 1 (153 ticks) which copies
 * all 4 planes simultaneously via VGA latches.
 * 
 * @param dest_offset  Screen offset (0x0000 - 0x1F3F)
 * @param src_offset   VRAM cache offset (0x2000+, opaque format)
 */
void retro_vram_opaque_blit_16x16(uint16_t dest_offset, uint16_t src_offset);


/* ============================================================================
 * TILE FILL - Solid color fill using VGA Set/Reset
 * ============================================================================
 *
 * For hardware scrolling, new tiles are often solid colors.
 * Using VGA Set/Reset + rep stosb is the fastest way to fill.
 * All 4 planes are written simultaneously.
 */

/**
 * Fill a 16x16 tile with a solid color.
 * Uses VGA Set/Reset for maximum speed - all planes filled at once.
 * Ideal for drawing background tiles during hardware scrolling.
 * @param dest_offset  Screen/VRAM offset for top-left of tile
 * @param color        4-bit color index (0x00 - 0x0F)
 * @param stride       Bytes per row (e.g., 40 for 320px, 42 for 336px virtual)
 */
void retro_vram_tile_fill_16x16(uint16_t dest_offset, uint8_t color, uint16_t stride);

/**
 * Copy a 16x16 tile from VRAM cache to screen using Write Mode 1.
 * All 4 planes copied simultaneously via VGA latches - fastest opaque tile blit.
 * Use this for background tiles during hardware scrolling.
 * @param dest_offset  Screen offset for top-left of tile
 * @param src_offset   VRAM cache offset (tile data, packed or with stride)
 * @param src_stride   Bytes per row in source (2 for packed tiles)
 * @param dst_stride   Bytes per row on screen (e.g., 40 or 42)
 */
void retro_vram_tile_copy_16x16(uint16_t dest_offset, uint16_t src_offset,
                                uint16_t src_stride, uint16_t dst_stride);

/**
 * Copy a 16x16 tile from VRAM cache (packed) to screen using Write Mode 1.
 * OPTIMIZED: Assumes src_stride=2 (packed tiles), saving ~20 cycles.
 * Use this for standard packed tile caches during hardware scrolling.
 * @param dest_offset  Screen offset for top-left of tile
 * @param src_offset   VRAM cache offset (packed: 2 bytes per row)
 * @param dst_stride   Bytes per row on screen (e.g., 40, 42, 84)
 */
void retro_vram_tile_copy_packed(uint16_t dest_offset, uint16_t src_offset,
                                 uint16_t dst_stride);

/**
 * Copy a horizontal row of tiles from VRAM cache to screen.
 * VGA setup happens ONCE, then tight loop for all tiles - saves ~60 cycles per tile!
 * Use for scrolling: draw entire new column/row in one call.
 * @param dest_offset   Screen offset for first tile in row
 * @param tile_offsets  Far pointer to array of VRAM cache offsets (one per tile)
 * @param tile_count    Number of tiles in row (e.g., 21 for 320px screen)
 * @param src_stride    Bytes per row in source (2 for packed tiles)
 * @param dst_stride    Bytes per row on screen (e.g., 40, 42, or 80)
 */
void retro_vram_tile_copy_row(uint16_t dest_offset, 
                              const uint16_t __far *tile_offsets,
                              uint16_t tile_count,
                              uint16_t src_stride, 
                              uint16_t dst_stride);

/**
 * Copy a vertical column of tiles from VRAM cache to screen.
 * VGA setup happens ONCE, then tight loop for all tiles - saves ~60 cycles per tile!
 * After each tile, dest advances by dst_stride * 16 (one tile height).
 * @param dest_offset   Screen offset for first tile in column
 * @param tile_offsets  Far pointer to array of VRAM cache offsets (one per tile)
 * @param tile_count    Number of tiles in column (e.g., 13 for 200px screen)
 * @param src_stride    Bytes per row in source (2 for packed tiles)
 * @param dst_stride    Bytes per row on screen (e.g., 40, 42, or 80)
 */
void retro_vram_tile_copy_column(uint16_t dest_offset,
                                 const uint16_t __far *tile_offsets,
                                 uint16_t tile_count,
                                 uint16_t src_stride,
                                 uint16_t dst_stride);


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
