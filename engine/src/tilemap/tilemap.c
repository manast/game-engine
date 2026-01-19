/**
 * @file tilemap.c
 * @brief Core tilemap implementation with automatic mode selection
 */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <dos.h>
#include <conio.h>
#include "tilemap_internal.h"
#include "retro/vga.h"

/* ============================================================================
 * HELPER FUNCTIONS
 * ========================================================================= */

void tilemap_calculate_layout(
    retro_scroll_mode_t mode,
    uint16_t *out_stride,
    uint16_t *out_cache_offset,
    uint16_t *out_cache_capacity)
{
    if (mode == RETRO_SCROLL_MODE_HORIZONTAL) {
        *out_stride = 84;  /* 42 words = 84 bytes for mirroring technique */
        *out_cache_offset = 0xF000;  /* Same as tile_demo */
        *out_cache_capacity = (0x10000 - 0xF000) / 32;  /* 128 tiles */
    } else {
        *out_stride = 80;
        *out_cache_offset = 48;  /* Right side of screen, row 0 */
        *out_cache_capacity = 204;  /* 32 bytes × 819 rows / 128 */
    }
}

static void tilemap_configure_crtc_stride(uint16_t stride)
{
    uint8_t offset_value = (uint8_t)(stride / 2);  /* CRTC Offset is in words */
    
    /* Set CRTC Offset register (index 0x13) */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, offset_value);
}

/* ============================================================================
 * TILEMAP LIFECYCLE
 * ========================================================================= */

retro_tilemap_error_t retro_tilemap_create(
    const retro_tilemap_config_t *config,
    retro_tilemap_t **out_tilemap)
{
    retro_tilemap_validate_result_t validation;
    retro_tilemap_error_t err;
    retro_tilemap_t *tilemap;
    uint32_t cache_bytes;
    uint16_t tiles_to_upload;
    uint16_t i;
    
    if (config == NULL || out_tilemap == NULL) {
        return RETRO_TILEMAP_ERROR_INVALID_PARAMS;
    }
    
    if (config->tile_size != 16) {
        return RETRO_TILEMAP_ERROR_INVALID_PARAMS;  /* Only 16×16 supported */
    }
    
    /* Validate dimensions and select mode */
    err = retro_tilemap_validate(
        config->map_width,
        config->map_height,
        config->tile_cache_size,
        &validation
    );
    
    if (err != RETRO_TILEMAP_OK || !validation.is_compatible) {
        return err;
    }
    
    /* Allocate tilemap structure */
    tilemap = (retro_tilemap_t *)malloc(sizeof(retro_tilemap_t));
    if (tilemap == NULL) {
        return RETRO_TILEMAP_ERROR_OUT_OF_MEMORY;
    }
    
    memset(tilemap, 0, sizeof(retro_tilemap_t));
    
    /* Initialize basic properties */
    tilemap->mode = validation.recommended_mode;
    tilemap->map_width = config->map_width;
    tilemap->map_height = config->map_height;
    tilemap->tile_size = config->tile_size;
    tilemap->map_data = config->map_data;
    
    /* Calculate layout based on mode */
    tilemap_calculate_layout(
        tilemap->mode,
        &tilemap->stride,
        &tilemap->cache_offset,
        &tilemap->cache_size
    );
    
    /* For now, always use default cache offset (user override disabled) */
    /* TODO: Re-enable user cache size adjustment with proper validation */
    (void)cache_bytes;
    
    /* Initialize tile offsets (0xFFFF = not loaded) */
    for (i = 0; i < 256; i++) {
        tilemap->tile_offsets[i] = 0xFFFF;
    }
    
    /* Calculate visible tile dimensions */
    if (tilemap->mode == RETRO_SCROLL_MODE_HORIZONTAL) {
        tilemap->tiles_x = TILEMAP_TILES_X;  /* 21 (20 visible + 1 slack) */
        tilemap->tiles_y = TILEMAP_TILES_Y;  /* 14 (13 visible + 1 slack) */
    } else {
        tilemap->tiles_x = 24;  /* 384 pixels / 16 (includes horizontal slack) */
        tilemap->tiles_y = TILEMAP_TILES_Y;  /* 14 */
    }
    
    /* Configure VGA CRTC for correct stride */
    tilemap_configure_crtc_stride(tilemap->stride);
    
    /* Upload initial tile graphics to cache if provided */
    if (config->tile_data != NULL && config->tile_cache_size > 0) {
        /* Upload the number of tiles specified by the user */
        tiles_to_upload = config->tile_cache_size;
        if (tiles_to_upload > tilemap->cache_size) {
            tiles_to_upload = tilemap->cache_size;
        }
        if (tiles_to_upload > 256) {
            tiles_to_upload = 256;
        }
        for (i = 0; i < tiles_to_upload; i++) {
            retro_tilemap_upload_tile(tilemap, (uint8_t)i, 
                                     config->tile_data + (i * 128));
        }
    }
    
    /* Initialize scroll state */
    tilemap->scroll_x = 0;
    tilemap->scroll_y = 0;
    tilemap->last_scroll_x = 0;
    tilemap->last_scroll_y = 0;
    tilemap->tile_scroll_x = 0;
    tilemap->tile_scroll_y = 0;
    tilemap->buf_col_0 = 0;
    tilemap->buf_pixel_row = 0;
    tilemap->first_map_col = 0;
    tilemap->first_map_row = 0;
    
    *out_tilemap = tilemap;
    return RETRO_TILEMAP_OK;
}

void retro_tilemap_destroy(retro_tilemap_t *tilemap)
{
    if (tilemap != NULL) {
        free(tilemap);
    }
}

/* ============================================================================
 * QUERY FUNCTIONS
 * ========================================================================= */

retro_scroll_mode_t retro_tilemap_get_mode(const retro_tilemap_t *tilemap)
{
    return tilemap ? tilemap->mode : RETRO_SCROLL_MODE_HORIZONTAL;
}

uint16_t retro_tilemap_get_stride(const retro_tilemap_t *tilemap)
{
    return tilemap ? tilemap->stride : 42;
}

uint16_t retro_tilemap_get_cache_offset(const retro_tilemap_t *tilemap)
{
    return tilemap ? tilemap->cache_offset : 0xFC00;
}

uint16_t retro_tilemap_get_cache_capacity(const retro_tilemap_t *tilemap)
{
    return tilemap ? tilemap->cache_size : 0;
}

uint16_t retro_tilemap_get_tile_offset(
    const retro_tilemap_t *tilemap,
    uint8_t tile_index)
{
    if (tilemap == NULL) {
        return 0xFFFF;
    }
    return tilemap->tile_offsets[tile_index];
}

/* ============================================================================
 * DEBUG INFO
 * ========================================================================= */

int retro_tilemap_get_info(
    const retro_tilemap_t *tilemap,
    char *buffer,
    size_t buffer_size)
{
    (void)buffer_size;  /* Not used - sprintf doesn't have size limit */
    
    if (tilemap == NULL || buffer == NULL || buffer_size == 0) {
        return 0;
    }
    
    return sprintf(buffer,
        "Mode: %s, Stride: %u, Cache: 0x%04X (%u tiles), "
        "Map: %ux%u tiles, Scroll: (%d, %d)",
        retro_tilemap_get_mode_name(tilemap->mode),
        tilemap->stride,
        tilemap->cache_offset,
        tilemap->cache_size,
        tilemap->map_width,
        tilemap->map_height,
        tilemap->scroll_x,
        tilemap->scroll_y
    );
}
