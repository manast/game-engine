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
#include "retro/modex_band_scroller.h"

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
#ifdef __WATCOMC__
#pragma aux modex_blit_tile parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_row parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_column parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_tile_interleaved parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_row_interleaved parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_column_interleaved parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_tile_interleaved_no_mode parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_row_interleaved_no_mode parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_column_interleaved_no_mode parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_copy_tiles_packed_no_mode parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_copy_tiles_interleaved_no_mode parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_redraw_tiles parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_batch_redraw_tiles_quad parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_band_shift_batch parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_band_stream_edges_batch parm caller [] modify [ax bx cx dx si di es ds]
#endif

/* Descriptor-driven primitives used by retro_modex_band_scroller_apply(). */
void modex_band_shift_batch(
    const retro_modex_band_shift_desc_t __far *descriptors,
    uint16_t count, uint16_t screen_stride);

void modex_band_stream_edges_batch(
    const retro_modex_band_edge_desc_t __far *descriptors,
    uint16_t count, uint16_t screen_stride);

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

/* No-mode variant; caller must enable Write Mode 1 and all planes. */
void modex_blit_tile_interleaved_no_mode(uint16_t dest_offset,
                                         uint16_t src_offset,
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

/*
 * Copy a horizontal row of tiles from INTERLEAVED cache.
 *
 * Like modex_blit_row, but source tiles use screen stride (not packed).
 * Tiles advance left-to-right by 4 bytes each.
 *
 * @param dest_offset   VRAM offset for first tile position
 * @param tile_offsets  Far pointer to array of VRAM offsets for source tiles
 * @param num_tiles     Number of tiles to draw
 * @param stride        Bytes per scanline (same for source AND destination)
 */
void modex_blit_row_interleaved(uint16_t dest_offset,
                                const uint16_t __far *tile_offsets,
                                uint16_t num_tiles,
                                uint16_t stride);

/* No-mode variant; caller must enable Write Mode 1 and all planes. */
void modex_blit_row_interleaved_no_mode(
    uint16_t dest_offset,
    const uint16_t __far *tile_offsets,
    uint16_t num_tiles,
    uint16_t stride);

/*
 * Copy a vertical column of tiles from INTERLEAVED cache.
 *
 * Like modex_blit_column, but source tiles use screen stride (not packed).
 * Tiles advance top-to-bottom by (stride × 16) bytes each.
 *
 * @param dest_offset   VRAM offset for first tile position
 * @param tile_offsets  Far pointer to array of VRAM offsets for source tiles
 * @param num_tiles     Number of tiles to draw
 * @param stride        Bytes per scanline (same for source AND destination)
 */
void modex_blit_column_interleaved(uint16_t dest_offset,
                                   const uint16_t __far *tile_offsets,
                                   uint16_t num_tiles,
                                   uint16_t stride);

/* No-mode variant; caller must enable Write Mode 1 and all planes. */
void modex_blit_column_interleaved_no_mode(
    uint16_t dest_offset,
    const uint16_t __far *tile_offsets,
    uint16_t num_tiles,
    uint16_t stride);

typedef struct {
    uint16_t dest_vram;
    uint16_t src_vram;
} modex_tile_copy_desc_t;

/* Copy scattered tiles from a packed VRAM cache in one caller-owned session. */
void modex_batch_copy_tiles_packed_no_mode(
    const modex_tile_copy_desc_t __far *descriptors,
    uint16_t count,
    uint16_t dest_stride);

/*
 * Copy scattered 16x16 tiles from an interleaved VRAM cache.
 *
 * PRE-CONDITION: Write Mode 1 and all four planes must already be enabled.
 * The routine performs no VGA register writes. Each 16-row copy is fully
 * unrolled; descriptors, count, and stride adjustment stay register-resident.
 */
void modex_batch_copy_tiles_interleaved_no_mode(
    const modex_tile_copy_desc_t __far *descriptors,
    uint16_t count,
    uint16_t stride);

/*
 * BATCH TILE REDRAW FOR SPRITE ERASURE (REPLACES SAVE/RESTORE)
 *
 * This is ~4x faster than save_bg + restore_bg because it eliminates
 * ALL VRAM reads. VGA VRAM reads are 4-10x slower than writes!
 *
 * Instead of: save_bg (read+write) → restore_bg (read+write) → draw_sprite
 * Do:         redraw_tiles (write only!) → draw_sprite
 *
 * Descriptor format (8 bytes per sprite):
 *   word: screen_dest    - Where to draw tile 1 on screen
 *   word: tile_src       - Tile 1 cache address
 *   word: screen_dest2   - Tile 2 dest (or 0xFFFF if not needed)
 *   word: tile_src2      - Tile 2 source
 *
 * @param descriptors   Far pointer to descriptor array
 * @param count         Number of sprites to erase
 * @param stride        Screen stride (bytes per scanline)
 */
void modex_batch_redraw_tiles(
    const uint16_t __far *descriptors,
    uint16_t count,
    uint16_t stride);

/*
 * QUAD TILE REDRAW - For sprites spanning 2×2 tiles.
 *
 * Descriptor format (16 bytes per sprite):
 *   word[4]: screen_dest[4]  - 4 tile destinations (row-major)
 *   word[4]: tile_src[4]     - 4 tile sources (0xFFFF to skip)
 *
 * @param descriptors   Far pointer to descriptor array
 * @param count         Number of sprites to erase
 * @param stride        Screen stride
 */
void modex_batch_redraw_tiles_quad(
    const uint16_t __far *descriptors,
    uint16_t count,
    uint16_t stride);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_MODEX_BLIT_H */
