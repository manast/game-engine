/*============================================================================
 * RETRO GAME ENGINE - VRAM Cache Allocator (Strided Mode)
 *============================================================================*/

#include "retro/vram_cache.h"

void retro_vram_cache_init(retro_vram_cache_t *cache,
                           uint16_t stride,
                           uint16_t start_col,
                           uint16_t end_col,
                           uint16_t max_rows)
{
    retro_vram_cache_init_region(cache, stride, start_col, end_col,
                                 0, max_rows);
}

void retro_vram_cache_init_region(retro_vram_cache_t *cache,
                                  uint16_t stride,
                                  uint16_t start_col,
                                  uint16_t end_col,
                                  uint16_t start_row,
                                  uint16_t end_row)
{
    if (!cache) return;

    cache->stride = stride;
    cache->start_col = start_col;
    cache->end_col = end_col;
    cache->start_row = start_row;
    cache->max_rows = end_row;

    cache->cur_row = start_row;
    cache->cur_col = start_col;
    cache->row_height = 0;
}

void retro_vram_cache_reset(retro_vram_cache_t *cache)
{
    if (!cache) return;

    cache->cur_row = cache->start_row;
    cache->cur_col = cache->start_col;
    cache->row_height = 0;
}

uint16_t retro_vram_cache_alloc(retro_vram_cache_t *cache,
                                uint8_t cols,
                                uint8_t rows)
{
    uint16_t available_cols;

    if (!cache || cols == 0 || rows == 0) {
        return VRAM_CACHE_INVALID;
    }

    available_cols = (uint16_t)(cache->end_col - cache->start_col);
    if (cols > available_cols) {
        return VRAM_CACHE_INVALID;
    }

    /* Move to next shelf if not enough horizontal space */
    if ((uint16_t)(cache->cur_col + cols) > cache->end_col) {
        cache->cur_row = (uint16_t)(cache->cur_row + cache->row_height);
        cache->cur_col = cache->start_col;
        cache->row_height = 0;
    }

    /* Check vertical space */
    if ((uint16_t)(cache->cur_row + rows) > cache->max_rows) {
        return VRAM_CACHE_INVALID;
    }

    /* Allocate at current position */
    {
        uint16_t offset = (uint16_t)(cache->cur_row * cache->stride + cache->cur_col);
        cache->cur_col = (uint16_t)(cache->cur_col + cols);
        if (rows > cache->row_height) {
            cache->row_height = rows;
        }
        return offset;
    }
}

void retro_vram_cache_packed_init(retro_vram_cache_packed_t *cache,
                                  uint16_t base,
                                  uint16_t end)
{
    if (!cache) return;

    cache->base = base;
    cache->end = end;
    cache->next = base;
}

void retro_vram_cache_packed_reset(retro_vram_cache_packed_t *cache)
{
    if (!cache) return;

    cache->next = cache->base;
}

uint16_t retro_vram_cache_packed_alloc(retro_vram_cache_packed_t *cache,
                                       uint16_t bytes)
{
    uint16_t offset;

    if (!cache || bytes == 0) {
        return VRAM_CACHE_INVALID;
    }

    if (cache->next + bytes > cache->end) {
        return VRAM_CACHE_INVALID;
    }

    offset = cache->next;
    cache->next = (uint16_t)(cache->next + bytes);
    return offset;
}
