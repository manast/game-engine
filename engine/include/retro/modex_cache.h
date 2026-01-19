/*============================================================================
 * RETRO GAME ENGINE - Mode X Sprite Cache Manager
 * 
 * Manages sprite storage in VRAM cache with automatic spacing and allocation.
 * Specifically designed for Mode X strided/interleaved cache architecture.
 * 
 * Features:
 *   - Automatic spacing calculation for different sprite sizes
 *   - Both strided (vertical scroll) and packed (horizontal scroll) modes
 *   - Background scratch area allocation
 *   - Cache capacity tracking
 * 
 * Usage:
 *   1. Call retro_modex_cache_init() with VRAM base address and mode
 *   2. Use retro_modex_cache_alloc_sprite() to get slot for each sprite
 *   3. Use retro_modex_cache_upload_16x16() to upload sprite data
 *   4. Use the returned addresses for blitting
 *============================================================================*/
#ifndef RETRO_MODEX_CACHE_H
#define RETRO_MODEX_CACHE_H

#include <stdint.h>

/*============================================================================
 * CONSTANTS
 *============================================================================*/

/* Maximum sprites/scratch in cache */
#define RETRO_MODEX_CACHE_MAX_SLOTS   32

/* Cache storage modes */
#define RETRO_MODEX_CACHE_PACKED      0   /* Horizontal scroll: packed rows */
#define RETRO_MODEX_CACHE_STRIDED     1   /* Vertical scroll: strided rows */

/*============================================================================
 * TYPES
 *============================================================================*/

/* Mode X sprite cache manager state */
typedef struct {
    uint16_t sprite_base;    /* VRAM base address for sprites */
    uint16_t scratch_base;   /* VRAM base address for background saves */
    uint16_t stride;         /* Screen stride (for strided mode) */
    uint8_t  mode;           /* PACKED or STRIDED */
    
    /* Allocation tracking */
    uint16_t sprite_offsets[RETRO_MODEX_CACHE_MAX_SLOTS];
    uint16_t scratch_offsets[RETRO_MODEX_CACHE_MAX_SLOTS];
    uint8_t  sprite_count;
    uint8_t  scratch_count;
    
    /* Next available offsets (relative to base) */
    uint16_t next_sprite;
    uint16_t next_scratch;
} retro_modex_cache_t;

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

/**
 * Initialize the Mode X sprite cache manager.
 * 
 * @param cache        Cache manager state
 * @param sprite_base  VRAM base address for sprite data
 * @param scratch_base VRAM base address for background saves
 * @param stride       Screen stride (e.g., 256 for vertical scroll mode)
 * @param mode         RETRO_MODEX_CACHE_PACKED or STRIDED
 */
void retro_modex_cache_init(retro_modex_cache_t *cache,
                             uint16_t sprite_base,
                             uint16_t scratch_base,
                             uint16_t stride,
                             uint8_t mode);

/**
 * Clear all allocations (reset cache to empty).
 * 
 * @param cache  Cache manager state
 */
void retro_modex_cache_clear(retro_modex_cache_t *cache);

/*============================================================================
 * SPRITE ALLOCATION
 *============================================================================*/

/**
 * Allocate a 16x16 sprite slot in the cache.
 * Returns the VRAM offset for uploading and blitting.
 * 
 * Sprites are automatically spaced correctly:
 * - STRIDED mode: 20 bytes apart (mask+pixels for one row)
 * - PACKED mode: 320 bytes apart (full sprite)
 * 
 * @param cache  Cache manager state
 * @return       VRAM offset, or 0xFFFF if cache full
 */
uint16_t retro_modex_cache_alloc_sprite(retro_modex_cache_t *cache);

/**
 * Allocate a 16x16 background scratch slot.
 * Used for saving/restoring sprite backgrounds.
 * 
 * Scratch slots are automatically spaced:
 * - STRIDED mode: 4 bytes apart (16 pixels / 4 planes)
 * - PACKED mode: 64 bytes apart (4 bytes × 16 rows)
 * 
 * @param cache  Cache manager state
 * @return       VRAM offset for scratch area, or 0xFFFF if full
 */
uint16_t retro_modex_cache_alloc_scratch(retro_modex_cache_t *cache);

/*============================================================================
 * SPRITE UPLOAD
 *============================================================================*/

/**
 * Upload a 16x16 sprite to an allocated cache slot.
 * Automatically uses correct format for cache mode (strided vs packed).
 * 
 * @param cache        Cache manager state
 * @param vram_offset  Slot offset from alloc_sprite()
 * @param sprite_data  16x16 pixel array (row-major, 0=transparent)
 * @param transparent  Transparent color index (usually 0)
 */
void retro_modex_cache_upload_16x16(retro_modex_cache_t *cache,
                                     uint16_t vram_offset,
                                     const uint8_t sprite[16][16],
                                     uint8_t transparent);

/*============================================================================
 * QUERY FUNCTIONS
 *============================================================================*/

/**
 * Get the screen stride (for blitter functions).
 * 
 * @param cache  Cache manager state
 * @return       Screen stride in bytes
 */
uint16_t retro_modex_cache_get_stride(retro_modex_cache_t *cache);

/**
 * Check if cache is using strided mode.
 * 
 * @param cache  Cache manager state
 * @return       1 if strided, 0 if packed
 */
uint8_t retro_modex_cache_is_strided(retro_modex_cache_t *cache);

/**
 * Get number of allocated sprite slots.
 * 
 * @param cache  Cache manager state
 * @return       Number of sprites in cache
 */
uint8_t retro_modex_cache_get_sprite_count(retro_modex_cache_t *cache);

/**
 * Get number of allocated scratch slots.
 * 
 * @param cache  Cache manager state
 * @return       Number of scratch slots allocated
 */
uint8_t retro_modex_cache_get_scratch_count(retro_modex_cache_t *cache);

/*============================================================================
 * SPACING CONSTANTS (for reference/manual use)
 *============================================================================*/

/* 16x16 sprite row size: 4 columns × 5 bytes (mask + 4 pixels) = 20 bytes */
#define RETRO_MODEX_SPRITE_ROW_BYTES    20

/* 16x16 sprite full size (packed mode): 20 bytes × 16 rows = 320 bytes */
#define RETRO_MODEX_SPRITE_PACKED_SIZE  320

/* 16x16 background save row size: 4 bytes (16 pixels / 4 planes) */
#define RETRO_MODEX_SCRATCH_ROW_BYTES   4

/* 16x16 background save full size (packed): 4 bytes × 16 rows = 64 bytes */
#define RETRO_MODEX_SCRATCH_PACKED_SIZE 64

#endif /* RETRO_MODEX_CACHE_H */
