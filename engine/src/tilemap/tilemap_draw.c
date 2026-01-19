/**
 * @file tilemap_draw.c
 * @brief High-level tilemap drawing (delegates to mode-specific functions)
 */

#include <stdlib.h>  /* for NULL */
#include <dos.h>
#include <conio.h>
#include "tilemap_internal.h"
#include "retro/vga.h"
#include "retro/sprite_blitter.h"

/* ============================================================================
 * FULL SCREEN DRAW (initial only)
 * ========================================================================= */

/**
 * @brief Draw full visible screen (initial fill only)
 *
 * Delegates to mode-specific fill_buffer function which:
 * 1. Draws all visible tiles
 * 2. Sets up buffer tracking state
 * 3. Handles mirroring (horizontal mode)
 */
void retro_tilemap_draw_full(retro_tilemap_t *tilemap)
{
    if (tilemap == NULL) {
        return;
    }
    
    /* Calculate starting map position from current scroll */
    tilemap->first_map_col = tilemap->scroll_x / 16;
    tilemap->first_map_row = tilemap->scroll_y / 16;
    
    /* Set tile scroll offsets (pixel remainder within first tile) */
    tilemap->tile_scroll_x = (uint8_t)(tilemap->scroll_x & 0x0F);
    tilemap->tile_scroll_y = (uint8_t)(tilemap->scroll_y & 0x0F);
    
    /* Delegate to mode-specific buffer fill */
    if (tilemap->mode == RETRO_SCROLL_MODE_HORIZONTAL) {
        tilemap_fill_buffer(tilemap, tilemap->first_map_col, tilemap->first_map_row);
    } else {
        /* TODO: tilemap_fill_buffer_vertical() */
    }
}

/* ============================================================================
 * SINGLE TILE REDRAW (for dirty tile systems)
 * ========================================================================= */

/**
 * @brief Redraw a tile at a screen tile position
 *
 * Converts screen tile coordinates to buffer coordinates, looks up the
 * world map tile, and redraws it. Handles the circular buffer math internally.
 */
void retro_tilemap_redraw_tile(
    retro_tilemap_t *tilemap,
    uint8_t screen_tx,
    uint8_t screen_ty)
{
    int16_t world_col, world_row;
    uint8_t buf_col;
    uint8_t tile_idx;
    uint16_t vram_row;
    uint16_t dest_offset;
    const uint16_t __far *single_tile_ptr;
    uint16_t src_stride;
    
    if (tilemap == NULL) {
        return;
    }
    
    /* Bounds check */
    if (screen_tx >= TILEMAP_TILES_X || screen_ty >= TILEMAP_TILES_Y) {
        return;
    }
    
    /* Convert screen tile to world tile */
    world_col = tilemap->first_map_col + screen_tx;
    world_row = tilemap->first_map_row + screen_ty;
    
    /* Calculate buffer column (circular) */
    buf_col = (tilemap->buf_col_0 + screen_tx) % TILEMAP_TILES_X;
    
    /* Fetch tile graphics */
    tile_idx = tilemap_get_map_tile(tilemap, world_col, world_row);
    if (tilemap->tile_offsets[tile_idx] == 0xFFFF) {
        return;  /* Tile not loaded in cache yet */
    }
    single_tile_ptr = (const uint16_t __far *)(tilemap->tile_offsets + tile_idx);
    
    /* Calculate VRAM destination */
    vram_row = tilemap->buf_pixel_row + (uint16_t)screen_ty * TILEMAP_TILE_SIZE;
    dest_offset = vram_row * tilemap->stride + (uint16_t)buf_col * 2;
    
    /* Vertical mode stores cached tiles with the full stride (right-side cache) */
    src_stride = (tilemap->mode == RETRO_SCROLL_MODE_VERTICAL)
        ? tilemap->stride
        : 2;  /* Horizontal cache is tightly packed (2 bytes per row) */
    retro_vram_tile_copy_row(dest_offset, single_tile_ptr, 1, src_stride, tilemap->stride);
    
    if (tilemap->mode == RETRO_SCROLL_MODE_HORIZONTAL) {
        tilemap_mirror_column_tile_row(buf_col, vram_row);
    }
}
