/*
 * Mode X Tile Blitter - C declarations for ASM routines
 * 
 * Optimized tile rendering for Mode X hardware scrolling.
 * Uses Write Mode 1 for fast all-plane VRAM-to-VRAM copies.
 */
#ifndef RETRO_MODEX_TILE_H
#define RETRO_MODEX_TILE_H

#include <stdint.h>

/* ============================================================================
 * ASM FUNCTION CALLING CONVENTIONS
 * 
 * These pragma aux declarations ensure proper stack-based calling convention
 * for assembly routines in large memory model.
 * ============================================================================ */

#pragma aux modex_tile_copy_16x16 parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_tile_copy_column parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_tile_copy_row parm caller [] modify [ax bx cx dx si di es ds]

/* ============================================================================
 * TILE COPY FUNCTIONS
 * 
 * These use Write Mode 1 for maximum speed - one read+write copies all 4 planes.
 * Tiles must be pre-arranged in VRAM cache with correct planar layout.
 * ============================================================================ */

/**
 * Copy a single 16×16 opaque tile from VRAM cache to screen.
 * 
 * Uses Write Mode 1 (latch copy) for all 4 planes at once.
 * Tile in cache must be in planar format (64 bytes per plane).
 * 
 * @param dest_offset   Screen VRAM offset (must be 4-pixel aligned!)
 * @param src_offset    Cache VRAM offset (tile data location)
 * @param stride        Screen stride (80 for standard, 160 for mirrored)
 */
void modex_tile_copy_16x16(uint16_t dest_offset, uint16_t src_offset,
                           uint16_t stride);

/**
 * Copy a vertical column of tiles from VRAM cache to screen.
 * 
 * Optimized for scrolling: VGA mode only set once for entire column.
 * Much faster than calling modex_tile_copy_16x16 in a loop!
 * 
 * @param dest_offset   Screen offset for first (top) tile
 * @param tile_offsets  Array of VRAM cache offsets for each tile
 * @param tile_count    Number of tiles in column (e.g., 13-14 for 200-224 pixels)
 * @param stride        Screen stride
 */
void modex_tile_copy_column(uint16_t dest_offset,
                            const uint16_t __far *tile_offsets,
                            uint16_t tile_count,
                            uint16_t stride);

/**
 * Copy a horizontal row of tiles from VRAM cache to screen.
 * 
 * Optimized for initial buffer fill or row streaming.
 * 
 * @param dest_offset   Screen offset for first (left) tile
 * @param tile_offsets  Array of VRAM cache offsets for each tile
 * @param tile_count    Number of tiles in row (e.g., 20-21 for 320 pixels)
 * @param stride        Screen stride
 */
void modex_tile_copy_row(uint16_t dest_offset,
                         const uint16_t __far *tile_offsets,
                         uint16_t tile_count,
                         uint16_t stride);

/* ============================================================================
 * TILE CACHE MANAGEMENT
 * 
 * Tiles must be converted from linear format to Mode X planar format
 * before being stored in VRAM cache.
 * ============================================================================ */

/**
 * Convert a 16×16 linear tile to Mode X planar format for VRAM cache.
 * 
 * Linear input: 256 bytes (row-major, 16 bytes per row)
 * Planar output: 256 bytes (4 planes × 64 bytes each)
 * 
 * Plane N contains pixels at columns where (col % 4) == N.
 * 
 * @param linear_data   Source: 256 bytes linear pixel data
 * @param planar_data   Dest: 256 bytes planar output
 */
void modex_tile_to_planar(const uint8_t *linear_data, uint8_t *planar_data);

/**
 * Upload a linear tile to VRAM cache at specified offset.
 * 
 * Converts to planar format and uploads in one operation.
 * 
 * @param linear_data   Source: 256 bytes linear pixel data
 * @param cache_offset  Destination VRAM offset in cache region
 */
void modex_tile_upload(const uint8_t *linear_data, uint16_t cache_offset);

#endif /* RETRO_MODEX_TILE_H */
