/*============================================================================
 * RETRO GAME ENGINE - VRAM Cache Allocator (Strided Mode)
 *
 * Simple shelf allocator for the Mode X strided cache region (columns 96-255).
 * Allocates rectangles in VRAM cache space using (columns, rows).
 *
 * This avoids manual cache math for sprites/scratch in vertical scrollers.
 *============================================================================*/
#ifndef RETRO_VRAM_CACHE_H
#define RETRO_VRAM_CACHE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VRAM_CACHE_INVALID 0xFFFF

typedef struct {
    uint16_t stride;        /* Screen stride (bytes per row) */
    uint16_t start_col;     /* First cache column (inclusive) */
    uint16_t end_col;       /* End cache column (exclusive) */
    uint16_t start_row;     /* First cache row (inclusive) */
    uint16_t max_rows;      /* Maximum rows in buffer (e.g., 256) */

    uint16_t cur_row;       /* Current shelf row */
    uint16_t cur_col;       /* Current column in shelf */
    uint16_t row_height;    /* Max height of current shelf */
} retro_vram_cache_t;

/* Packed (linear) allocator for horizontal scroll mode */
typedef struct {
    uint16_t base;          /* Base VRAM offset */
    uint16_t end;           /* End VRAM offset (exclusive) */
    uint16_t next;          /* Next free offset */
} retro_vram_cache_packed_t;

/**
 * Initialize a strided VRAM cache allocator.
 *
 * @param cache       Cache allocator state
 * @param stride      Screen stride (bytes per row)
 * @param start_col   First cache column (inclusive)
 * @param end_col     End cache column (exclusive)
 * @param max_rows    Max rows (typically 256 for vertical mode)
 */
void retro_vram_cache_init(retro_vram_cache_t *cache,
                           uint16_t stride,
                           uint16_t start_col,
                           uint16_t end_col,
                           uint16_t max_rows);

/**
 * Initialize a strided cache region with explicit row bounds.
 *
 * Use this when top rows are reserved for a split-screen HUD or another
 * fixed VRAM surface. The legacy init function is equivalent to start_row=0.
 */
void retro_vram_cache_init_region(retro_vram_cache_t *cache,
                                  uint16_t stride,
                                  uint16_t start_col,
                                  uint16_t end_col,
                                  uint16_t start_row,
                                  uint16_t end_row);

/**
 * Reset the allocator to the initial empty state.
 */
void retro_vram_cache_reset(retro_vram_cache_t *cache);

/**
 * Allocate a rectangle in cache space.
 *
 * @param cols   Width in columns (bytes per row)
 * @param rows   Height in rows
 * @return       VRAM offset for the top-left corner, or VRAM_CACHE_INVALID
 */
uint16_t retro_vram_cache_alloc(retro_vram_cache_t *cache,
                                uint8_t cols,
                                uint8_t rows);

/**
 * Initialize a packed (linear) VRAM cache allocator.
 *
 * @param cache   Packed allocator state
 * @param base    Base VRAM offset
 * @param end     End VRAM offset (exclusive)
 */
void retro_vram_cache_packed_init(retro_vram_cache_packed_t *cache,
                                  uint16_t base,
                                  uint16_t end);

/**
 * Reset packed allocator to base.
 */
void retro_vram_cache_packed_reset(retro_vram_cache_packed_t *cache);

/**
 * Allocate a linear block in packed VRAM cache.
 *
 * @param bytes  Size in bytes
 * @return       VRAM offset for the block, or VRAM_CACHE_INVALID
 */
uint16_t retro_vram_cache_packed_alloc(retro_vram_cache_packed_t *cache,
                                       uint16_t bytes);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_VRAM_CACHE_H */
