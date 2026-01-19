/**
 * @file tilemap_validate.c
 * @brief Tilemap dimension validation and mode selection logic
 */

#include <stdio.h>
#include <string.h>
#include "tilemap_internal.h"

/* ============================================================================
 * VALIDATION IMPLEMENTATION
 * ========================================================================= */

retro_tilemap_error_t retro_tilemap_validate(
    uint16_t width,
    uint16_t height,
    uint16_t tile_cache_size,
    retro_tilemap_validate_result_t *result)
{
    if (result == NULL) {
        return RETRO_TILEMAP_ERROR_INVALID_PARAMS;
    }
    
    /* Initialize result */
    result->is_compatible = false;
    result->recommended_mode = RETRO_SCROLL_MODE_HORIZONTAL;
    result->max_cache_tiles = 0;
    result->max_vertical_tiles = 0;
    result->error_message[0] = '\0';
    
    /* Rule 1: Both dimensions small → either mode works (prefer horizontal) */
    if (width <= 24 && height <= 48) {
        result->is_compatible = true;
        result->recommended_mode = RETRO_SCROLL_MODE_HORIZONTAL;
        result->max_cache_tiles = tile_cache_size > 0 ? tile_cache_size : 128;
        result->max_vertical_tiles = 48;
        strcpy(result->error_message, "Compatible with both modes (horizontal preferred)");
        return RETRO_TILEMAP_OK;
    }
    
    /* Rule 2: Narrow and tall → vertical mode */
    if (width <= 24 && height > 48) {
        result->is_compatible = true;
        result->recommended_mode = RETRO_SCROLL_MODE_VERTICAL;
        result->max_cache_tiles = 204;  /* ~26KB cache */
        result->max_vertical_tiles = 0xFFFF;  /* unlimited */
        strcpy(result->error_message, "Vertical scroller mode (80-byte stride)");
        return RETRO_TILEMAP_OK;
    }
    
    /* Rule 3: Wide and short → horizontal mode */
    if (width > 24 && height <= 48) {
        /* Calculate max cache based on vertical limit */
        uint16_t cache_size;
        uint32_t cache_bytes;
        uint16_t cache_start;
        uint16_t vertical_capacity;
        
        cache_size = tile_cache_size > 0 ? tile_cache_size : 128;
        cache_bytes = (uint32_t)cache_size * 128;  /* 128 bytes per tile */
        cache_start = (uint16_t)(0x10000UL - cache_bytes);
        
        /* Vertical capacity = (cache_start - 8000) / 42 / 16 */
        vertical_capacity = (cache_start - 8000) / 42 / 16;
        
        if (vertical_capacity < height) {
            result->is_compatible = false;
            sprintf(result->error_message,
                    "Height %u exceeds vertical capacity %u with %u-tile cache. "
                    "Reduce cache size or map height.",
                    height, vertical_capacity, cache_size);
            return RETRO_TILEMAP_ERROR_INCOMPATIBLE_DIM;
        }
        
        result->is_compatible = true;
        result->recommended_mode = RETRO_SCROLL_MODE_HORIZONTAL;
        result->max_cache_tiles = cache_size;
        result->max_vertical_tiles = vertical_capacity;
        strcpy(result->error_message, "Horizontal scroller mode (42-byte stride)");
        return RETRO_TILEMAP_OK;
    }
    
    /* Rule 4: Both dimensions large → incompatible */
    result->is_compatible = false;
    sprintf(result->error_message,
            "Tilemap dimensions incompatible with VGA Mode 0Dh. "
            "Width %u > 24 AND height %u > 48. "
            "Use width <= 24 OR height <= 48.",
            width, height);
    return RETRO_TILEMAP_ERROR_INCOMPATIBLE_DIM;
}

const char *retro_tilemap_get_mode_name(retro_scroll_mode_t mode)
{
    switch (mode) {
    case RETRO_SCROLL_MODE_HORIZONTAL:
        return "HORIZONTAL";
    case RETRO_SCROLL_MODE_VERTICAL:
        return "VERTICAL";
    default:
        return "UNKNOWN";
    }
}

void retro_tilemap_print_validation_rules(void)
{
    printf("=== Tilemap Validation Rules ===\n");
    printf("\nHORIZONTAL MODE (42-byte stride):\n");
    printf("  - Map width: Unlimited (circular buffer)\n");
    printf("  - Map height: ≤ 48-85 tiles (depends on cache size)\n");
    printf("  - Cache location: Top of VRAM (0xFC00+)\n");
    printf("  - Best for: Platformers, action games\n");
    printf("\nVERTICAL MODE (80-byte stride):\n");
    printf("  - Map width: ≤ 24 tiles (384 pixels)\n");
    printf("  - Map height: Unlimited (natural 64KB wrap)\n");
    printf("  - Cache location: Right side (bytes 48-79)\n");
    printf("  - Best for: Shoot 'em ups, vertical scrollers\n");
    printf("\nCOMPATIBILITY:\n");
    printf("  - Both modes work: width ≤ 24 AND height ≤ 48\n");
    printf("  - INCOMPATIBLE: width > 24 AND height > 48\n");
    printf("=================================\n");
}
