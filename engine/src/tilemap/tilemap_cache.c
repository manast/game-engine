/**
 * @file tilemap_cache.c
 * @brief Tile cache management and upload
 */

#include <string.h>
#include <dos.h>
#include <conio.h>
#include "tilemap_internal.h"
#include "retro/vga.h"

/* VGA segment */
#define VGA_SEGMENT 0xA000

/* ============================================================================
 * CACHE ADDRESS CALCULATION
 * ========================================================================= */

static uint16_t calculate_cache_tile_offset_horizontal(
    const retro_tilemap_t *tilemap,
    uint8_t tile_index)
{
    /* Horizontal mode: sequential layout at top of VRAM */
    /* Each tile is 32 bytes (2 bytes/row × 16 rows) - all planes overlap */
    /* Write Mode 1 reads/writes all 4 planes at once from same address */
    return tilemap->cache_offset + ((uint16_t)tile_index * 32);
}

static uint16_t calculate_cache_tile_offset_vertical(
    const retro_tilemap_t *tilemap,
    uint8_t tile_index)
{
    /* Vertical mode: 2D grid in right side of screen (bytes 48-79) */
    /* 32 bytes per scanline for cache */
    /* 16 pixels = 2 bytes per plane, so 16x16 tile = 2 bytes wide, 16 rows */
    /* Each row can hold: 32 bytes / 2 bytes = 16 tiles */
    /* Each tile spans 16 scanlines */
    
    uint8_t tile_row = tile_index / 16;  /* 0-15 */
    uint8_t tile_col = tile_index % 16;  /* 0-15 */
    
    uint16_t row_offset = (uint16_t)tile_row * 16 * tilemap->stride;
    uint16_t col_offset = 48 + ((uint16_t)tile_col * 2);
    
    return row_offset + col_offset;
}

uint16_t tilemap_calculate_cache_offset(
    const retro_tilemap_t *tilemap,
    uint8_t tile_index)
{
    if (tilemap->mode == RETRO_SCROLL_MODE_HORIZONTAL) {
        return calculate_cache_tile_offset_horizontal(tilemap, tile_index);
    } else {
        return calculate_cache_tile_offset_vertical(tilemap, tile_index);
    }
}

/* ============================================================================
 * TILE UPLOAD
 * ========================================================================= */

retro_tilemap_error_t retro_tilemap_upload_tile(
    retro_tilemap_t *tilemap,
    uint8_t tile_index,
    const uint8_t *tile_data)
{
    uint16_t cache_offset;
    uint8_t __far *vram;
    uint8_t plane, row;
    const uint8_t *plane_data;
    uint16_t dest_offset;
    
    if (tilemap == NULL || tile_data == NULL) {
        return RETRO_TILEMAP_ERROR_INVALID_PARAMS;
    }
    
    /* Calculate VRAM destination offset */
    cache_offset = tilemap_calculate_cache_offset(tilemap, tile_index);
    
    /* Upload tile data plane-by-plane */
    /* Tile format: [plane0_32bytes][plane1_32bytes][plane2_32bytes][plane3_32bytes] */
    /* Each plane: 2 bytes per row × 16 rows = 32 bytes */
    
    vram = (uint8_t __far *)MK_FP(VGA_SEGMENT, 0);
    
    for (plane = 0; plane < 4; plane++) {
        /* Select plane via Map Mask register */
        outp(VGA_SEQ_INDEX, VGA_SEQ_MAP_MASK);
        outp(VGA_SEQ_DATA, 1 << plane);
        
        plane_data = tile_data + (plane * 32);
        dest_offset = cache_offset;
        
        if (tilemap->mode == RETRO_SCROLL_MODE_HORIZONTAL) {
            /* Horizontal: sequential, stride = 1 per row */
            for (row = 0; row < 16; row++) {
                vram[dest_offset + 0] = plane_data[row * 2 + 0];
                vram[dest_offset + 1] = plane_data[row * 2 + 1];
                dest_offset += 2;
            }
        } else {
            /* Vertical: 2D grid, stride = tilemap->stride per row */
            for (row = 0; row < 16; row++) {
                vram[dest_offset + 0] = plane_data[row * 2 + 0];
                vram[dest_offset + 1] = plane_data[row * 2 + 1];
                dest_offset += tilemap->stride;
            }
        }
    }
    
    /* Restore all planes */
    outp(VGA_SEQ_INDEX, VGA_SEQ_MAP_MASK);
    outp(VGA_SEQ_DATA, 0x0F);
    
    /* Mark tile as loaded */
    tilemap->tile_offsets[tile_index] = cache_offset;
    
    return RETRO_TILEMAP_OK;
}

retro_tilemap_error_t retro_tilemap_upload_tiles_batch(
    retro_tilemap_t *tilemap,
    uint8_t start_index,
    uint8_t count,
    const uint8_t *tile_data)
{
    uint8_t i;
    retro_tilemap_error_t err;
    
    if (tilemap == NULL || tile_data == NULL || count == 0) {
        return RETRO_TILEMAP_ERROR_INVALID_PARAMS;
    }
    
    for (i = 0; i < count; i++) {
        err = retro_tilemap_upload_tile(
            tilemap,
            start_index + i,
            tile_data + (i * 128)
        );
        if (err != RETRO_TILEMAP_OK) {
            return err;
        }
    }
    
    return RETRO_TILEMAP_OK;
}

/* ============================================================================
 * CACHE EVICTION (Future: LRU, manual zone management)
 * ========================================================================= */

retro_tilemap_error_t retro_tilemap_evict_tile(
    retro_tilemap_t *tilemap,
    uint8_t tile_index)
{
    if (tilemap == NULL) {
        return RETRO_TILEMAP_ERROR_INVALID_PARAMS;
    }
    
    /* Mark as not loaded */
    tilemap->tile_offsets[tile_index] = 0xFFFF;
    
    return RETRO_TILEMAP_OK;
}

void retro_tilemap_evict_all(retro_tilemap_t *tilemap)
{
    int i;
    
    if (tilemap == NULL) {
        return;
    }
    
    for (i = 0; i < 256; i++) {
        tilemap->tile_offsets[i] = 0xFFFF;
    }
}

/* ============================================================================
 * TILE FORMAT CONVERSION
 * ========================================================================= */

void retro_tilemap_convert_tile(
    const uint8_t tile[16][16],
    uint8_t *dest)
{
    uint8_t row, col, plane, byte_idx, bit_idx;
    
    /* Clear output buffer (128 bytes) */
    for (byte_idx = 0; byte_idx < 128; byte_idx++) {
        dest[byte_idx] = 0;
    }
    
    /* Convert each plane */
    for (plane = 0; plane < 4; plane++) {
        uint8_t *plane_data = dest + plane * 32;  /* 32 bytes per plane */
        
        for (row = 0; row < 16; row++) {
            for (col = 0; col < 16; col++) {
                uint8_t color = tile[row][col];
                byte_idx = row * 2 + (col / 8);   /* 2 bytes per row */
                bit_idx = 7 - (col % 8);          /* MSB first */
                
                if (color & (1 << plane)) {
                    plane_data[byte_idx] |= (uint8_t)(1 << bit_idx);
                }
            }
        }
    }
}

/* Internal alias for tilemap module */
void tilemap_convert_to_planar(
    const uint8_t tile[16][16],
    uint8_t planes[4][32])
{
    retro_tilemap_convert_tile(tile, (uint8_t *)planes);
}
