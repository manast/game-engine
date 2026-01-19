/*============================================================================
 * RETRO GAME ENGINE - Mode X Sprite Cache Implementation
 *============================================================================*/

#include "retro/modex_cache.h"
#include "retro/modex_sprite_blit.h"
#include <conio.h>
#include <string.h>

/* VGA registers */
#define VGA_SEQ_INDEX    0x3C4
#define VGA_SEQ_DATA     0x3C5
#define VGA_MAP_MASK     0x02

/* VRAM pointer */
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

void retro_modex_cache_init(retro_modex_cache_t *cache,
                             uint16_t sprite_base,
                             uint16_t scratch_base,
                             uint16_t stride,
                             uint8_t mode)
{
    cache->sprite_base = sprite_base;
    cache->scratch_base = scratch_base;
    cache->stride = stride;
    cache->mode = mode;
    
    cache->sprite_count = 0;
    cache->scratch_count = 0;
    cache->next_sprite = 0;
    cache->next_scratch = 0;
}

void retro_modex_cache_clear(retro_modex_cache_t *cache)
{
    cache->sprite_count = 0;
    cache->scratch_count = 0;
    cache->next_sprite = 0;
    cache->next_scratch = 0;
}

/*============================================================================
 * SPRITE ALLOCATION
 *============================================================================*/

uint16_t retro_modex_cache_alloc_sprite(retro_modex_cache_t *cache)
{
    uint16_t offset;
    uint16_t spacing;
    
    if (cache->sprite_count >= RETRO_MODEX_CACHE_MAX_SLOTS) {
        return 0xFFFF;  /* Cache full */
    }
    
    /* Calculate spacing based on mode */
    if (cache->mode == RETRO_MODEX_CACHE_STRIDED) {
        /* Strided: sprites share same vertical cache rows
         * Each sprite row is 20 bytes, stored at stride intervals
         * Sprites must be spaced 20 bytes horizontally */
        spacing = RETRO_MODEX_SPRITE_ROW_BYTES;  /* 20 bytes */
    } else {
        /* Packed: each sprite is contiguous in memory */
        spacing = RETRO_MODEX_SPRITE_PACKED_SIZE;  /* 320 bytes */
    }
    
    offset = cache->sprite_base + cache->next_sprite;
    cache->sprite_offsets[cache->sprite_count] = offset;
    cache->sprite_count++;
    cache->next_sprite += spacing;
    
    return offset;
}

uint16_t retro_modex_cache_alloc_scratch(retro_modex_cache_t *cache)
{
    uint16_t offset;
    uint16_t spacing;
    
    if (cache->scratch_count >= RETRO_MODEX_CACHE_MAX_SLOTS) {
        return 0xFFFF;  /* Cache full */
    }
    
    /* Calculate spacing based on mode */
    if (cache->mode == RETRO_MODEX_CACHE_STRIDED) {
        /* Strided: scratch rows at stride intervals
         * Each row is 4 bytes, need 16 rows
         * But rows are spread across stride, so just need 4 bytes spacing */
        spacing = RETRO_MODEX_SCRATCH_ROW_BYTES;  /* 4 bytes */
    } else {
        /* Packed: each scratch is contiguous */
        spacing = RETRO_MODEX_SCRATCH_PACKED_SIZE;  /* 64 bytes */
    }
    
    offset = cache->scratch_base + cache->next_scratch;
    cache->scratch_offsets[cache->scratch_count] = offset;
    cache->scratch_count++;
    cache->next_scratch += spacing;
    
    return offset;
}

/*============================================================================
 * SPRITE UPLOAD
 *============================================================================*/

void retro_modex_cache_upload_16x16(retro_modex_cache_t *cache,
                                     uint16_t vram_offset,
                                     const uint8_t sprite[16][16],
                                     uint8_t transparent)
{
    if (cache->mode == RETRO_MODEX_CACHE_STRIDED) {
        /* Use strided upload function */
        modex_upload_sprite_16x16_strided(vram_offset, sprite, transparent, cache->stride);
    } else {
        /* Use packed upload function */
        modex_upload_sprite_16x16(vram_offset, sprite, transparent);
    }
}

/*============================================================================
 * QUERY FUNCTIONS
 *============================================================================*/

uint16_t retro_modex_cache_get_stride(retro_modex_cache_t *cache)
{
    return cache->stride;
}

uint8_t retro_modex_cache_is_strided(retro_modex_cache_t *cache)
{
    return cache->mode == RETRO_MODEX_CACHE_STRIDED;
}

uint8_t retro_modex_cache_get_sprite_count(retro_modex_cache_t *cache)
{
    return cache->sprite_count;
}

uint8_t retro_modex_cache_get_scratch_count(retro_modex_cache_t *cache)
{
    return cache->scratch_count;
}
