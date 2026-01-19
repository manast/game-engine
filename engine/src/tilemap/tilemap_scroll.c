/**
 * @file tilemap_scroll.c
 * @brief Scroll position management and VBLANK application
 */

#include <dos.h>
#include <conio.h>
#include "tilemap_internal.h"
#include "retro/vga.h"

/* ============================================================================
 * HELPER FUNCTIONS
 * ========================================================================= */

/**
 * @brief Get map tile index at position (with boundary check)
 */
uint8_t tilemap_get_map_tile(
    const retro_tilemap_t *tilemap,
    int16_t col,
    int16_t row)
{
    /* Bounds check - return tile 0 for out of bounds */
    if (col < 0 || col >= (int16_t)tilemap->map_width ||
        row < 0 || row >= (int16_t)tilemap->map_height) {
        return 0;
    }
    
    return tilemap->map_data[row * tilemap->map_width + col];
}

/* ============================================================================
 * MAP DATA ACCESS (PUBLIC API)
 * ========================================================================= */

uint8_t retro_tilemap_get_tile(
    const retro_tilemap_t *tilemap,
    uint16_t col,
    uint16_t row)
{
    if (tilemap == NULL) {
        return 0;
    }
    
    /* Wrap coordinates for infinite scrolling */
    col = col % tilemap->map_width;
    row = row % tilemap->map_height;
    
    return tilemap->map_data[row * tilemap->map_width + col];
}

/* ============================================================================
 * SCROLL POSITION MANAGEMENT
 * ========================================================================= */

retro_tilemap_error_t retro_tilemap_set_scroll(
    retro_tilemap_t *tilemap,
    int16_t scroll_x,
    int16_t scroll_y)
{
    if (tilemap == NULL) {
        return RETRO_TILEMAP_ERROR_INVALID_PARAMS;
    }
    
    tilemap->scroll_x = scroll_x;
    tilemap->scroll_y = scroll_y;
    
    return RETRO_TILEMAP_OK;
}

void retro_tilemap_get_scroll(
    const retro_tilemap_t *tilemap,
    int16_t *out_x,
    int16_t *out_y)
{
    if (tilemap == NULL) {
        return;
    }
    
    if (out_x != NULL) {
        *out_x = tilemap->scroll_x;
    }
    if (out_y != NULL) {
        *out_y = tilemap->scroll_y;
    }
}

/* ============================================================================
 * CRTC SCROLL APPLICATION (VBLANK only!)
 * ========================================================================= */

/**
 * @brief Calculate VGA start address from current scroll state (horizontal mode)
 */
uint16_t tilemap_get_start_addr(const retro_tilemap_t *tilemap)
{
    uint16_t buf_byte_x, buf_pixel_row_y;
    uint16_t fine_x = tilemap->tile_scroll_x;
    uint16_t fine_y = tilemap->tile_scroll_y;
    
    /* Byte offset: buf_col_0 * 2 + byte portion of fine_x (0-1) */
    buf_byte_x = (uint16_t)tilemap->buf_col_0 * 2 + (fine_x >> 3);
    
    /* Pixel row: buf_pixel_row + fine_y */
    buf_pixel_row_y = tilemap->buf_pixel_row + fine_y;
    
    /* Start address = row * stride + byte offset */
    return buf_pixel_row_y * tilemap->stride + buf_byte_x;
}

/**
 * @brief Calculate pel pan value from current scroll state (horizontal mode)
 */
uint8_t tilemap_get_pel_pan(const retro_tilemap_t *tilemap)
{
    return (uint8_t)(tilemap->tile_scroll_x & 0x07);
}

void retro_tilemap_begin_overlay(
    retro_tilemap_t *tilemap,
    retro_tilemap_overlay_view_t *view)
{
    if (tilemap == NULL || view == NULL) {
        return;
    }
    view->start_addr = tilemap_get_start_addr(tilemap);
    view->stride = tilemap->stride;
    view->pel_pan = tilemap_get_pel_pan(tilemap);
    view->fine_x = tilemap->tile_scroll_x;
    view->fine_y = tilemap->tile_scroll_y;
}

/* Public wrapper for internal function */
uint16_t retro_tilemap_get_start_addr(const retro_tilemap_t *tilemap)
{
    if (tilemap == NULL) {
        return 0;
    }
    return tilemap_get_start_addr(tilemap);
}

/* Get first visible map tile coordinates */
void retro_tilemap_get_first_tile(
    const retro_tilemap_t *tilemap,
    int16_t *out_col,
    int16_t *out_row)
{
    if (tilemap == NULL) {
        if (out_col) *out_col = 0;
        if (out_row) *out_row = 0;
        return;
    }
    if (out_col) *out_col = tilemap->first_map_col;
    if (out_row) *out_row = tilemap->first_map_row;
}

void retro_tilemap_apply_scroll(retro_tilemap_t *tilemap)
{
    uint16_t start_addr;
    uint8_t pel_pan;
    
    if (tilemap == NULL) {
        return;
    }
    
    /* Calculate CRTC Start Address and Pel Pan */
    start_addr = tilemap_get_start_addr(tilemap);
    pel_pan = tilemap_get_pel_pan(tilemap);
    
    /* Use the properly synchronized VGA scroll function */
    /* This handles interrupt disable, hblank sync, and atomic update */
    retro_vga_set_scroll(start_addr, pel_pan);
}

/* ============================================================================
 * UPDATE DISPATCH
 * ========================================================================= */

retro_tilemap_error_t retro_tilemap_update(retro_tilemap_t *tilemap)
{
    if (tilemap == NULL) {
        return RETRO_TILEMAP_ERROR_INVALID_PARAMS;
    }
    
    /* Delegate to mode-specific update function */
    if (tilemap->mode == RETRO_SCROLL_MODE_HORIZONTAL) {
        tilemap_update_scroll(tilemap);
    } else {
        /* TODO: tilemap_update_scroll_vertical(tilemap); */
    }
    
    return RETRO_TILEMAP_OK;
}
