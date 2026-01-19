/*
 * Mode X VRAM Blitter API
 * 
 * Fast VRAM-to-VRAM tile copy routines using Write Mode 1.
 * Uses VGA latch registers to copy all 4 planes simultaneously.
 *
 * Implementation: engine/asm/modex/tile_blit.asm
 *
 * Mode X tile format:
 * - 16×16 tiles, packed (4 bytes/row = 64 bytes total)
 * - Stored in VRAM cache, blitted using Write Mode 1
 * 
 * IMPORTANT: These functions use movsb (not movsw) because
 * Write Mode 1 requires byte-by-byte copying for correct
 * latch behavior in 256-color mode.
 */
#ifndef RETRO_MODEX_BLIT_H
#define RETRO_MODEX_BLIT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Mode X constants */
#define MODEX_STRIDE            80      /* Standard: 320 / 4 planes */
#define MODEX_STRIDE_MIRRORED   168     /* With horizontal mirroring (84+84) */
#define MODEX_TILE_BYTES        4       /* 16 pixels / 4 planes per row */
#define MODEX_TILE_SIZE         64      /* 4 bytes × 16 rows */

/* 
 * Pragma aux declarations for Watcom - forces stack-based calling.
 * MUST match the symbol names exported by tile_blit.asm.
 */
#pragma aux modex_blit_tile parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_row parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_column parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_tile_interleaved parm caller [] modify [ax bx cx dx si di es ds]

/*
 * Copy a 16×16 tile from VRAM cache to screen using Write Mode 1.
 * 
 * Source tiles must be packed (4 bytes/row, no gaps).
 * Destination can have any stride (e.g., 80 for standard, 168 for mirrored).
 *
 * @param dest_offset   VRAM offset for destination (screen position)
 * @param src_offset    VRAM offset for source (tile cache)
 * @param dst_stride    Bytes per scanline in destination buffer
 */
void modex_blit_tile(uint16_t dest_offset, uint16_t src_offset,
                     uint16_t dst_stride);

/*
 * Copy a 16×16 tile from INTERLEAVED VRAM cache to screen.
 * 
 * Source tiles use the SAME stride as the screen (interleaved cache).
 * Both source and destination advance by stride per row.
 * Used when stride >= 256 for wide-stride vertical scrollers.
 *
 * @param dest_offset   VRAM offset for destination (screen position)
 * @param src_offset    VRAM offset for source (interleaved tile cache)
 * @param stride        Bytes per scanline (same for source AND destination)
 */
void modex_blit_tile_interleaved(uint16_t dest_offset, uint16_t src_offset,
                                 uint16_t stride);

/*
 * Copy a horizontal row of tiles (for vertical scrolling new rows).
 *
 * Efficiently draws multiple tiles horizontally with single VGA setup.
 * Tiles advance left-to-right by 4 bytes each.
 *
 * @param dest_offset   VRAM offset for first tile position
 * @param tile_offsets  Far pointer to array of VRAM offsets for source tiles
 * @param num_tiles     Number of tiles to draw
 * @param dst_stride    Bytes per scanline in destination buffer
 */
void modex_blit_row(uint16_t dest_offset,
                    const uint16_t __far *tile_offsets,
                    uint16_t num_tiles,
                    uint16_t dst_stride);

/*
 * Copy a vertical column of tiles (for horizontal scrolling new columns).
 *
 * Efficiently draws multiple tiles vertically with single VGA setup.
 * Tiles advance top-to-bottom by (stride × 16) bytes each.
 *
 * @param dest_offset   VRAM offset for first tile position
 * @param tile_offsets  Far pointer to array of VRAM offsets for source tiles
 * @param num_tiles     Number of tiles to draw
 * @param dst_stride    Bytes per scanline in destination buffer
 */
void modex_blit_column(uint16_t dest_offset,
                       const uint16_t __far *tile_offsets,
                       uint16_t num_tiles,
                       uint16_t dst_stride);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_MODEX_BLIT_H */
